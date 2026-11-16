import json
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

PARTICLES = ["n", "p", "d", "t", "h", "a"]
COLUMN = {"n": 2, "p": 3, "d": 4, "t": 5, "h": 6, "a": 7}
SYMBOLS = "H He Li Be B C N O F Ne Na Mg Al Si P S Cl Ar K Ca Sc Ti V Cr Mn Fe Co Ni Cu Zn Ga Ge As Se Br Kr Rb Sr Y Zr Nb Mo Tc Ru Rh Pd Ag Cd In Sn Sb Te I Xe Cs Ba La Ce Pr Nd Pm Sm Eu Gd Tb Dy Ho Er Tm Yb Lu Hf Ta W Re Os Ir Pt Au Hg Tl Pb Bi Po At Rn Fr Ra Ac Th Pa U".split()
QUANTILES = 16
GAMMA_QUANTILES = 12


def read_table(path):
    rows = []
    for line in Path(path).read_text().splitlines():
        if line.startswith("#") or not line.strip():
            continue
        rows.append([float(x) for x in line.split()])
    return rows


def header_value(path, key):
    for line in Path(path).read_text().splitlines():
        if key in line:
            return float(line.split(":")[1])
    return None


def quantiles(rows, column, count):
    e = [r[0] for r in rows]
    s = [max(r[column], 0.0) for r in rows]
    cum = [0.0]
    for i in range(1, len(e)):
        cum.append(cum[-1] + 0.5 * (s[i] + s[i - 1]) * (e[i] - e[i - 1]))
    total = cum[-1]
    if total <= 0.0:
        return None, 0.0
    out = []
    for k in range(count):
        target = (k + 0.5) / count * total
        j = 1
        while j < len(cum) - 1 and cum[j] < target:
            j += 1
        span = cum[j] - cum[j - 1]
        f = 0.0 if span <= 0 else (target - cum[j - 1]) / span
        out.append(float("%.4g" % (e[j - 1] + f * (e[j] - e[j - 1]))))
    return out, total


def run(talys, structure, work, projectile, symbol, mass, energies):
    work.mkdir(parents=True, exist_ok=True)
    (work / "energies.txt").write_text("\n".join("%.3f" % e for e in energies) + "\n")
    (work / "input").write_text("projectile %s\nelement %s\nmass %d\nenergy energies.txt\noutspectra y\nchannels y\n" % (projectile, symbol.lower(), mass))
    env = dict(os.environ, TALYS_DIR=structure)
    with open(work / "input") as fin, open(work / "output", "w") as fout:
        subprocess.run([talys], stdin=fin, stdout=fout, stderr=subprocess.STDOUT, cwd=work, env=env, check=True)


def collect(work, energies):
    channels = []
    ne = {round(r[0], 3): r[1] for r in read_table(work / "nonelastic.tot")}
    for xsfile in sorted(work.glob("xs[0-9][0-9][0-9][0-9][0-9][0-9].tot")):
        code = xsfile.name[2:8]
        xs = {round(r[0], 3): r[1] for r in read_table(xsfile)}
        sigma = [xs.get(round(e, 3), 0.0) for e in energies]
        if max(sigma) <= 0.0 or max(sigma) < 1.0e-3 * max(ne.values()):
            continue
        counts = {p: int(code[i]) for i, p in enumerate(PARTICLES)}
        spectra = {p: [] for p in PARTICLES if counts[p] > 0}
        q = None
        for e, sig in zip(energies, sigma):
            spfile = work / ("sp%sE%08.3f.tot" % (code, e))
            if not spfile.exists() or sig <= 0.0:
                for p in spectra:
                    spectra[p].append(None)
                continue
            if q is None:
                q = header_value(spfile, "Q-value")
            rows = read_table(spfile)
            for p in spectra:
                qs, total = quantiles(rows, COLUMN[p], QUANTILES)
                spectra[p].append(qs)
        channels.append({"code": code, "q": q, "xs": [float("%.4g" % s) for s in sigma], "spectra": spectra})
    gamma = []
    multiplicity = []
    for e in energies:
        gfile = work / ("gspec%08.3f.tot" % e)
        sigma = ne.get(round(e, 3), 0.0)
        if not gfile.exists() or sigma <= 0.0:
            gamma.append(None)
            multiplicity.append(0.0)
            continue
        gq, gtotal = quantiles(read_table(gfile), 1, GAMMA_QUANTILES)
        gamma.append(gq)
        multiplicity.append(float("%.4g" % (gtotal / sigma)))
    return {"nonelastic": [float("%.5g" % ne.get(round(e, 3), 0.0)) for e in energies], "channels": channels, "gamma": gamma, "gm": multiplicity}


def main(talys_dir, out_dir, only):
    talys = str(Path(talys_dir) / "bin" / "talys")
    structure = str(talys_dir)
    scratch = Path(out_dir) / "talys_work"
    for projectile, name, energies in (("a", "alpha", [0.25 * i for i in range(1, 49)]), ("p", "proton", [0.5 * i for i in range(1, 41)])):
        if only and name != only:
            continue
        result = {"projectile": name, "energy": energies, "targets": {}}
        for z in range(3, int(os.environ.get("P1_ZMAX", "92")) + 1):
            symbol = SYMBOLS[z - 1]
            abundance = Path(talys_dir) / "structure" / "abundance" / (symbol + ".abun")
            if not abundance.exists():
                continue
            for line in abundance.read_text().splitlines():
                parts = line.split()
                if len(parts) < 3 or float(parts[2]) <= 0.0 or int(parts[0]) != z:
                    continue
                mass = int(parts[1])
                work = scratch / ("%s_%s%d" % (name, symbol, mass))
                cache = Path(out_dir) / "cache" / ("%s_%s%d.json" % (name, symbol, mass))
                cache.parent.mkdir(parents=True, exist_ok=True)
                if cache.exists():
                    entry = json.load(open(cache))
                else:
                    run(talys, structure, work, projectile, symbol, mass, energies)
                    entry = collect(work, energies)
                    entry["abundance"] = float(parts[2])
                    json.dump(entry, open(cache, "w"), separators=(",", ":"))
                    shutil.rmtree(work)
                result["targets"]["%s%d" % (symbol, mass)] = entry
                print(name, symbol, mass, flush=True)
        json.dump(result, open(Path(out_dir) / ("reactions_%s.json" % name), "w"), separators=(",", ":"))


main(sys.argv[1], sys.argv[2], sys.argv[3] if len(sys.argv) > 3 else None)
