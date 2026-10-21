import math
import os
import re
import subprocess
import sys
import tempfile

import h5py
import numpy as np

OPENMC = os.environ.get("OPENMC_EXE", "/tmp/openmc/build/bin/openmc")
P2_CASE = os.environ.get("KEFF_P2_CASE", os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "build", "variance_case"))
DATA = os.environ.get("KEFF_TEST_DATA", "/tmp/nd/v71/h5_files")

WATER = [("H1", 0.0668), ("O16", 0.0334)]


def comp_string(components):
    return ",".join(f"{n}:{v}" for n, v in components)


def run_keff(kind, **options):
    args = [P2_CASE, DATA, kind] + [f"{k}={v}" for k, v in options.items()]
    out = subprocess.run(args, capture_output=True, text=True)
    if out.returncode != 0:
        print(out.stdout, out.stderr)
        sys.exit(1)
    result = {"axis": {}, "text": out.stdout}
    current = None
    for line in out.stdout.splitlines():
        parts = line.split()
        if not parts:
            continue
        if parts[0] == "tally":
            current = " ".join(parts[1:-3])
            result["axis"][current] = []
        elif parts[0] == "axis":
            result["axis"][current].append((float(parts[2]), float(parts[3])))
        elif parts[0] == "mesh":
            result.setdefault("mesh", {})[current] = [int(x) for x in parts[1:4]] + [float(x) for x in parts[4:10]]
        elif parts[0] == "tallysum":
            result.setdefault("tallysum", {})[current] = float(parts[1])
        elif parts[0] == "seconds":
            result["seconds"] = float(parts[1])
        elif parts[0] in ("kcombined", "leakage"):
            result[parts[0]] = (float(parts[1]), float(parts[2]))
    return result


def materials_xml(components, table):
    total = sum(v for _, v in components)
    nuc = "".join(f'    <nuclide name="{n}" ao="{v}"/>\n' for n, v in components)
    sab = f'    <sab name="{table}"/>\n' if table and table != "none" else ""
    return f'<?xml version="1.0"?>\n<materials>\n  <material id="1">\n    <density value="{total}" units="atom/b-cm"/>\n{nuc}{sab}  </material>\n</materials>\n'


def run_openmc(directory, statepoint):
    env = dict(os.environ)
    env["OPENMC_CROSS_SECTIONS"] = os.path.join(DATA, "cross_sections.xml")
    proc = subprocess.run([OPENMC], cwd=directory, env=env, capture_output=True, text=True)
    if proc.returncode != 0:
        print(proc.stdout[-700:], proc.stderr[-700:])
        sys.exit(1)
    return h5py.File(os.path.join(directory, statepoint), "r")


def openmc_k(components, radius, table, particles, batches, inactive, survival, extra_settings=""):
    with tempfile.TemporaryDirectory() as d:
        open(os.path.join(d, "materials.xml"), "w").write(materials_xml(components, table))
        open(os.path.join(d, "geometry.xml"), "w").write(
            f'<?xml version="1.0"?>\n<geometry>\n  <cell id="1" material="1" region="-1"/>\n  <surface id="1" type="sphere" coeffs="0 0 0 {radius}" boundary="vacuum"/>\n</geometry>\n'
        )
        surv = "  <survival_biasing>true</survival_biasing>\n  <cutoff><weight>0.25</weight><weight_avg>1.0</weight_avg></cutoff>\n" if survival else ""
        open(os.path.join(d, "settings.xml"), "w").write(
            f'<?xml version="1.0"?>\n<settings>\n  <run_mode>eigenvalue</run_mode>\n  <particles>{particles}</particles>\n  <batches>{batches}</batches>\n  <inactive>{inactive}</inactive>\n{surv}{extra_settings}'
            f'  <source>\n    <space type="point">\n      <parameters>0 0 0</parameters>\n    </space>\n  </source>\n</settings>\n'
        )
        with run_openmc(d, f"statepoint.{batches}.h5") as sp:
            k = sp["k_combined"][:]
            return float(k[0]), float(k[1])


def slab_geometry(half, thick):
    return (
        '<?xml version="1.0"?>\n<geometry>\n  <cell id="1" material="1" region="1 -2 3 -4 5 -6"/>\n'
        f'  <surface id="1" type="x-plane" coeffs="{-half}" boundary="vacuum"/>\n  <surface id="2" type="x-plane" coeffs="{half}" boundary="vacuum"/>\n'
        f'  <surface id="3" type="y-plane" coeffs="{-half}" boundary="vacuum"/>\n  <surface id="4" type="y-plane" coeffs="{half}" boundary="vacuum"/>\n'
        f'  <surface id="5" type="z-plane" coeffs="0" boundary="vacuum"/>\n  <surface id="6" type="z-plane" coeffs="{thick}" boundary="vacuum"/>\n</geometry>\n'
    )


def openmc_slab(components, half, thick, energy, particles, batches, mesh, extra_settings="", extra_after=""):
    nx, ny, nz, lx, ly, lz, ux, uy, uz = mesh
    with tempfile.TemporaryDirectory() as d:
        open(os.path.join(d, "materials.xml"), "w").write(materials_xml(components, "none"))
        open(os.path.join(d, "geometry.xml"), "w").write(slab_geometry(half, thick))
        open(os.path.join(d, "settings.xml"), "w").write(
            '<?xml version="1.0"?>\n<settings>\n  <run_mode>fixed source</run_mode>\n'
            f"  <particles>{particles}</particles>\n  <batches>{batches}</batches>\n{extra_settings}"
            f'  <source particle="neutron" strength="1.0">\n    <space type="point"><parameters>3.75 3.75 0.001</parameters></space>\n    <angle type="monodirectional"><reference_uvw>0 0 1</reference_uvw></angle>\n'
            f'    <energy type="discrete"><parameters>{energy * 1e6} 1.0</parameters></energy>\n  </source>\n'
            f'  <mesh id="1"><dimension>{nx} {ny} {nz}</dimension><lower_left>{lx} {ly} {lz}</lower_left><upper_right>{ux} {uy} {uz}</upper_right></mesh>\n{extra_after}</settings>\n'
        )
        open(os.path.join(d, "tallies.xml"), "w").write(
            '<?xml version="1.0"?>\n<tallies>\n  <filter id="1" type="mesh"><bins>1</bins></filter>\n  <tally id="1"><filters>1</filters><scores>flux</scores></tally>\n</tallies>\n'
        )
        with run_openmc(d, f"statepoint.{batches}.h5") as sp:
            mean = sp["tallies/tally 1/results"][:, 0, 0] / batches
            sumsq = sp["tallies/tally 1/results"][:, 0, 1]
            m = sp["tallies/tally 1/results"][:, 0, 0] / batches
            var = (sumsq / batches - m * m) / (batches - 1)
            sd = np.sqrt(np.maximum(var, 0.0))
            mean = mean.reshape(nz, ny, nx)
            sd = sd.reshape(nz, ny, nx)
            return [(float(mean[k, ny // 2, nx // 2]), float(sd[k, ny // 2, nx // 2])) for k in range(nz)]


def report(label, a, ea, b, eb):
    sigma = math.hypot(ea, eb)
    print(f"{label:58s} A {a:.6g} +- {ea:.3g}  B {b:.6g} +- {eb:.3g}  diff {(b - a) / a * 100:+7.3f} %  {(b - a) / sigma:+5.2f} sigma", flush=True)
    return (b - a) / sigma


def case_survival():
    comp = WATER + [("U235", 0.00012)]
    particles, batches, inactive = 20000, 120, 30
    results = {}
    for survival in (0, 1):
        results[("openmc", survival)] = openmc_k(comp, 35.0, "c_H_in_H2O", particles, batches, inactive, survival)
        r = run_keff("k", composition=comp_string(comp), density=sum(v for _, v in comp), radius=35, thermal="c_H_in_H2O", particles=particles, batches=batches, inactive=inactive, survival=survival, seed=21)
        results[("keff", survival)] = r["kcombined"]
    worst = 0.0
    for survival in (0, 1):
        tag = "survival biasing" if survival else "analog"
        a, ea = results[("openmc", survival)]
        b, eb = results[("keff", survival)]
        worst = max(worst, abs(report(f"k, bound H water + U235, {tag}: OpenMC vs KEFF", a, ea, b, eb)))
    a, ea = results[("keff", 0)]
    b, eb = results[("keff", 1)]
    worst = max(worst, abs(report("k, KEFF survival biasing vs KEFF analog", a, ea, b, eb)))
    a, ea = results[("openmc", 0)]
    b, eb = results[("openmc", 1)]
    report("k, OpenMC survival biasing vs OpenMC analog", a, ea, b, eb)
    print(f"largest deviation: {worst:.2f} sigma")


def case_slab_agreement():
    thick, half, energy = float(os.environ.get("P2_THICK", 40)), 30.0, 14.0
    particles, batches = int(os.environ.get("P2_PARTICLES", 20000)), int(os.environ.get("P2_BATCHES", 40))
    r = run_keff("slab", composition=comp_string(WATER), density=0.1002, thickness=thick, half=half, energy=energy, particles=particles, batches=batches, resolution=8, seed=5)
    key = "flux"
    mesh = r["mesh"][key]
    o = openmc_slab(WATER, half, thick, energy, particles, batches, mesh)
    k = r["axis"][key]
    worst = 0.0
    for i, ((a, ea), (b, eb)) in enumerate(zip(o, k)):
        worst = max(worst, abs(report(f"slab analog flux, z bin {i}: OpenMC vs KEFF", a, ea, b, eb)))
    print(f"largest deviation: {worst:.2f} sigma")


def fom(mean, err, seconds):
    rel = err / mean
    return 1.0 / (rel * rel * seconds)


def case_slab_vr():
    thick, half, energy = float(os.environ.get("P2_THICK", 60)), 30.0, 14.0
    particles, batches = int(os.environ.get("P2_PARTICLES", 20000)), int(os.environ.get("P2_BATCHES", 40))
    base = dict(composition=comp_string(WATER), density=0.1002, thickness=thick, half=half, energy=energy, particles=particles, batches=batches, resolution=8, seed=5)
    analog = run_keff("slab", **base)
    vr = run_keff("slab", **{**base, "seed": 6}, survival=1, ww=1, wwnx=1, wwny=1, wwnz=int(os.environ.get("P2_WWNZ", 30)), wwgroups=int(os.environ.get("P2_WWGROUPS", 1)), wwsplit=10, wwupper=5, wwsurvival=3, wwinterval=1, wwrealizations=int(os.environ.get("P2_REAL", 5)))
    ra, rb = analog["axis"]["flux"], vr["axis"]["flux"]
    print(f"analog: {analog['seconds']:.1f} s, VR: {vr['seconds']:.1f} s")
    for i, ((a, ea), (b, eb)) in enumerate(zip(ra, rb)):
        if a <= 0 or b <= 0:
            print(f"z bin {i}: analog {a:.4g} +- {ea:.3g} VR {b:.4g} +- {eb:.3g}")
            continue
        s = report(f"slab flux, z bin {i}: analog vs weight windows + survival", a, ea, b, eb)
        fa, fb = fom(a, ea, analog["seconds"]) if ea > 0 else float("nan"), fom(b, eb, vr["seconds"]) if eb > 0 else float("nan")
        print(f"      figure of merit analog {fa:.4g} VR {fb:.4g} ratio {fb / fa if fa == fa and fa > 0 else float('nan'):.3g}", flush=True)


def case_ww_fixed():
    thick, half, energy = 60.0, 30.0, 14.0
    particles, batches = int(os.environ.get("P2_PARTICLES", 20000)), int(os.environ.get("P2_BATCHES", 40))
    nz = 30
    lower = [0.3 * math.exp(-(thick / nz * (i + 0.5)) / 6.0) for i in range(nz)]
    lower_s = ",".join(f"{x:.9g}" for x in lower)
    base = dict(composition=comp_string(WATER), density=0.1002, thickness=thick, half=half, energy=energy, particles=particles, batches=batches, resolution=8)
    r = run_keff("slab", **base, seed=5)
    mesh = r["mesh"]["flux"]
    analog = openmc_slab(WATER, half, thick, energy, particles, batches, mesh)
    for surf in (0, 1):
        k = run_keff("slab", **base, seed=7, ww=1, wwnx=1, wwny=1, wwnz=nz, wwgroups=1, wwlower=lower_s, wwupper=5, wwsurvival=3, wwsplit=10, wwckptsurf=surf)["axis"]["flux"]
        upper_s = " ".join(f"{x * 5:.9g}" for x in lower)
        xml = (
            f'  <mesh id="2"><dimension>1 1 {nz}</dimension><lower_left>{-half} {-half} 0</lower_left><upper_right>{half} {half} {thick}</upper_right></mesh>\n'
            f'  <weight_windows id="1"><mesh>2</mesh><particle_type>neutron</particle_type><energy_bounds>0.0 2.0e7</energy_bounds><lower_ww_bounds>{" ".join(f"{x:.9g}" for x in lower)}</lower_ww_bounds>'
            f'<upper_ww_bounds>{upper_s}</upper_ww_bounds><survival_ratio>3.0</survival_ratio><max_lower_bound_ratio>1.0</max_lower_bound_ratio><max_split>10</max_split><weight_cutoff>1e-38</weight_cutoff></weight_windows>\n'
            f'  <weight_windows_on>true</weight_windows_on>\n  <weight_window_checkpoints><surface>{"true" if surf else "false"}</surface><collision>true</collision></weight_window_checkpoints>\n'
        )
        o = openmc_slab(WATER, half, thick, energy, particles, batches, mesh, "", xml)
        worst_ww, worst_an = 0.0, 0.0
        for i, ((a, ea), (b, eb), (c, ec)) in enumerate(zip(o, k, analog)):
            if a <= 0 or b <= 0:
                continue
            worst_ww = max(worst_ww, abs(report(f"surface checkpoint {surf}, z bin {i}: OpenMC WW vs KEFF WW", a, ea, b, eb)))
            worst_an = max(worst_an, abs((b - c) / math.hypot(eb, ec)))
        print(f"surface checkpoint {surf}: largest |sigma| OpenMC WW vs KEFF WW {worst_ww:.2f}; KEFF WW vs OpenMC analog {worst_an:.2f}", flush=True)


def openmc_slab_photons(components, half, thick, energy, particles, batches, mesh):
    nx, ny, nz, lx, ly, lz, ux, uy, uz = mesh
    with tempfile.TemporaryDirectory() as d:
        open(os.path.join(d, "materials.xml"), "w").write(materials_xml(components, "none"))
        open(os.path.join(d, "geometry.xml"), "w").write(slab_geometry(half, thick))
        open(os.path.join(d, "settings.xml"), "w").write(
            '<?xml version="1.0"?>\n<settings>\n  <run_mode>fixed source</run_mode>\n  <photon_transport>true</photon_transport>\n'
            f"  <particles>{particles}</particles>\n  <batches>{batches}</batches>\n"
            f'  <source particle="neutron" strength="1.0">\n    <space type="point"><parameters>3.75 3.75 0.001</parameters></space>\n    <angle type="monodirectional"><reference_uvw>0 0 1</reference_uvw></angle>\n'
            f'    <energy type="discrete"><parameters>{energy * 1e6} 1.0</parameters></energy>\n  </source>\n'
            f'  <mesh id="1"><dimension>{nx} {ny} {nz}</dimension><lower_left>{lx} {ly} {lz}</lower_left><upper_right>{ux} {uy} {uz}</upper_right></mesh>\n</settings>\n'
        )
        open(os.path.join(d, "tallies.xml"), "w").write(
            '<?xml version="1.0"?>\n<tallies>\n  <filter id="1" type="mesh"><bins>1</bins></filter>\n  <filter id="2" type="particle"><bins>photon</bins></filter>\n'
            '  <filter id="3" type="particle"><bins>neutron</bins></filter>\n'
            '  <tally id="1"><filters>1 2</filters><scores>flux</scores></tally>\n  <tally id="2"><filters>1 2</filters><scores>heating</scores></tally>\n'
            '  <tally id="3"><filters>1 3</filters><scores>flux</scores></tally>\n</tallies>\n'
        )
        out = {}
        with run_openmc(d, f"statepoint.{batches}.h5") as sp:
            for tid, name in ((1, "photon flux"), (2, "photon heating"), (3, "flux")):
                res = sp[f"tallies/tally {tid}/results"]
                m = res[:, 0, 0] / batches
                var = (res[:, 0, 1] / batches - m * m) / (batches - 1)
                sd = np.sqrt(np.maximum(var, 0.0))
                m = m.reshape(nz, ny, nx)
                sd = sd.reshape(nz, ny, nx)
                out[name] = [(float(m[k, ny // 2, nx // 2]), float(sd[k, ny // 2, nx // 2])) for k in range(nz)]
        return out


def case_photons():
    thick, half, energy = float(os.environ.get("P2_THICK", 30)), 30.0, 14.0
    particles, batches = int(os.environ.get("P2_PARTICLES", 20000)), int(os.environ.get("P2_BATCHES", 40))
    comp = WATER + [("U238", 0.0003)] if os.environ.get("P2_PHOTON_U") else WATER
    r = run_keff("slab", composition=comp_string(comp), density=sum(v for _, v in comp), thickness=thick, half=half, energy=energy, particles=particles, batches=batches, resolution=8, seed=5, photons=1)
    mesh = r["mesh"]["flux"]
    o = openmc_slab_photons(comp, half, thick, energy, particles, batches, mesh)
    for name in ("flux", "photon flux", "photon heating"):
        worst = 0.0
        ka = r["axis"][name]
        for i, ((a, ea), (b, eb)) in enumerate(zip(o[name], ka)):
            if a <= 0 or b <= 0:
                continue
            worst = max(worst, abs(report(f"{name}, z bin {i}: OpenMC vs KEFF", a, ea, b, eb)))
        print(f"{name}: largest |sigma| {worst:.2f}; sum OpenMC {sum(x[0] for x in o[name]):.6g} KEFF {sum(x[0] for x in ka):.6g}", flush=True)


LEU = [("H1", 0.045), ("O16", 0.0335), ("U235", 0.0007), ("U238", 0.0158)]
HEU = [("U235", 0.045), ("U238", 0.0025)]
DILUTE = WATER + [("U235", 0.00012)]


def temperature_settings(temp, method, tolerance=10.0):
    return f"  <temperature_default>{temp}</temperature_default>\n  <temperature_method>{method}</temperature_method>\n  <temperature_tolerance>{tolerance}</temperature_tolerance>\n"


def keff_k(comp, radius, table, particles, batches, inactive, seed, **extra):
    r = run_keff("k", composition=comp_string(comp), density=sum(v for _, v in comp), radius=radius, thermal=table, particles=particles, batches=batches, inactive=inactive, seed=seed, **extra)
    return r["kcombined"]


def case_temperature():
    particles, batches, inactive = 10000, 150, 40
    cases = [
        ("water+U235 sphere, S(a,b) interpolation 424/474 K, nuclides 294/600 K", DILUTE, 35.0, "c_H_in_H2O", 450, "interpolation"),
        ("water+U235 sphere, nearest at 624 K, tolerance 30 K (S(a,b) 624 K, nuclides 600 K)", DILUTE, 35.0, "c_H_in_H2O", 624, "nearest"),
        ("LEU-water sphere, interpolation at 750 K (600/900 K)", LEU, 40.0, "c_H_in_H2O", 750, "interpolation"),
        ("LEU-water sphere, interpolation at 1000 K (900/1200 K)", LEU, 40.0, "c_H_in_H2O", 1000, "interpolation"),
        ("HEU bare sphere, interpolation at 750 K", HEU, 8.7, "none", 750, "interpolation"),
    ]
    worst = 0.0
    for label, comp, radius, table, temp, method in cases:
        tol = 30.0 if method == "nearest" else 10.0
        a, ea = openmc_k(comp, radius, table, particles, batches, inactive, 0, temperature_settings(temp, method, tol))
        b, eb = keff_k(comp, radius, table, particles, batches, inactive, 31, temp=temp, tempmethod=method, temptol=tol)
        worst = max(worst, abs(report(f"k {label}", a, ea, b, eb)))
    print(f"worst |sigma| {worst:.2f}")


def case_temperature_span():
    particles, batches, inactive = 10000, 150, 40
    for temp in (294, 450, 600, 750, 900, 1200):
        for tag, comp, radius, table in (("LEU", LEU, 40.0, "c_H_in_H2O"), ("dilute", DILUTE, 35.0, "c_H_in_H2O")):
            b, eb = keff_k(comp, radius, table, particles, batches, inactive, 31, temp=temp, tempmethod="interpolation")
            print(f"keff {tag} T={temp} K  k {b:.5f} +- {eb:.5f}", flush=True)


DBRC_SETTINGS = "  <resonance_scattering>\n    <enable>true</enable>\n    <method>dbrc</method>\n    <energy_min>0.01</energy_min>\n    <energy_max>1000.0</energy_max>\n    <nuclides>U238</nuclides>\n  </resonance_scattering>\n"


def case_dbrc():
    particles, batches, inactive = 20000, 200, 50
    results = {}
    for temp in (624, 900):
        for dbrc in (0, 1):
            extra = temperature_settings(temp, "nearest", 120.0) + (DBRC_SETTINGS if dbrc else "")
            results[("openmc", temp, dbrc)] = openmc_k(LEU, 40.0, "c_H_in_H2O", particles, batches, inactive, 0, extra)
            results[("keff", temp, dbrc)] = keff_k(LEU, 40.0, "c_H_in_H2O", particles, batches, inactive, 41, temp=temp, tempmethod="nearest", temptol=120.0, dbrc=dbrc, dbrcnuclides="U238")
    worst = 0.0
    for temp in (624, 900):
        for dbrc in (0, 1):
            a, ea = results[("openmc", temp, dbrc)]
            b, eb = results[("keff", temp, dbrc)]
            worst = max(worst, abs(report(f"k LEU-water {temp} K DBRC {'on' if dbrc else 'off'}: OpenMC vs KEFF", a, ea, b, eb)))
        for code in ("openmc", "keff"):
            a, ea = results[(code, temp, 0)]
            b, eb = results[(code, temp, 1)]
            print(f"   {code} {temp} K: DBRC effect {(b - a) * 1e5:+.0f} pcm +- {math.hypot(ea, eb) * 1e5:.0f} pcm", flush=True)
    print(f"worst |sigma| {worst:.2f}")


def case_urr():
    particles, batches, inactive = 20000, 150, 40
    comp = [("H1", 0.012), ("O16", 0.0335), ("U235", 0.001), ("U238", 0.0158)]
    for label, extra in (("URR probability tables on", ""), ("URR probability tables off", "  <ptables>false</ptables>\n")):
        a, ea = openmc_k(comp, 30.0, "c_H_in_H2O", particles, batches, inactive, 0, extra)
        print(f"openmc {label}: k {a:.5f} +- {ea:.5f}", flush=True)
    a, ea = openmc_k(comp, 30.0, "c_H_in_H2O", particles, batches, inactive, 0)
    b, eb = keff_k(comp, 30.0, "c_H_in_H2O", particles, batches, inactive, 51)
    report("k low-moderation UO2-water, URR on: OpenMC vs KEFF", a, ea, b, eb)


if __name__ == "__main__":
    cmd = sys.argv[1] if len(sys.argv) > 1 else "survival"
    {"survival": case_survival, "slab": case_slab_agreement, "slabvr": case_slab_vr, "temperature": case_temperature, "span": case_temperature_span, "dbrc": case_dbrc, "urr": case_urr, "wwfixed": case_ww_fixed, "photons": case_photons}[cmd]()
