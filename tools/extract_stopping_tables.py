import json
import re
import sys
from pathlib import Path


def numbers(text):
    return [float(x) for x in re.findall(r"[-+]?(?:\d+\.?\d*|\.\d+)(?:[eE][-+]?\d+)?(?=f?\b|f?[,}\s])", text.replace("f,", ",").replace("f}", "}"))]


def array_after(text, pattern):
    m = re.search(pattern, text)
    start = text.index("{", m.end())
    end = text.index("}", start)
    return numbers(text[start + 1:end])


def named_arrays(text):
    out = {}
    for m in re.finditer(r"static const G4(?:float|double)\s+(\w+)\[(\d+)\]\s*=\s*\{(.*?)\};", text, re.S):
        out[m.group(1)] = numbers(m.group(3))
    return out


def extract_ion(path, hdr, n_energy, names):
    text = Path(path).read_text()
    arrays = named_arrays(text)
    mapping = {}
    for m in re.finditer(r"else if \((\d+) == j\)\s*\{\s*AddData\((e\d+), mat\);|if \((\d+) == j\)\s*\{\s*AddData\((e\d+), mat\);", text):
        j = int(m.group(1) or m.group(3))
        mapping[j] = m.group(2) or m.group(4)
    t0 = array_after(hdr, r"static const G4double T0\[78\]\s*=")
    mats = {}
    for j, arr in mapping.items():
        values = arrays[arr]
        assert len(values) == n_energy, (path, j, len(values))
        mats[names[j]] = values
    return t0[:n_energy], mats


def main(g4, out):
    g4 = Path(g4)
    std = g4 / "source/processes/electromagnetic/standard"
    hdr = (std / "include/G4NISTStoppingData.hh").read_text()
    names = re.findall(r'"(G4_[^"]+)"', hdr[hdr.index("nameNIST"):hdr.index("molecularName")])
    assert len(names) == 74
    t_p, p = extract_ion(std / "src/G4PSTARStopping.cc", hdr, 60, names)
    t_a, a = extract_ion(std / "src/G4ASTARStopping.cc", hdr, 78, names)
    etext = (std / "src/G4ESTARStopping.cc").read_text()
    t_e = array_after(etext, r"static const G4double T0\[25\]\s*=")
    earr = named_arrays(etext)
    e = {}
    for m in re.finditer(r'name\[(\d+)\]\s*=\s*"([^"]+)";\s*static const G4double (e\d+)\[25\]', etext):
        e[m.group(2)] = earr[m.group(3)]
    Path(out).mkdir(parents=True, exist_ok=True)
    meta = {"unit_energy": "MeV", "unit_stopping": "MeV cm2/g", "source": "NIST PSTAR/ASTAR/ESTAR stopping powers (total for electrons) as tabulated in Geant4 11.x G4PSTARStopping, G4ASTARStopping, G4ESTARStopping"}
    json.dump({**meta, "particle": "proton", "energy": t_p, "materials": p}, open(Path(out) / "pstar.json", "w"), separators=(",", ":"))
    json.dump({**meta, "particle": "alpha", "energy": t_a, "materials": a}, open(Path(out) / "astar.json", "w"), separators=(",", ":"))
    json.dump({**meta, "particle": "electron", "energy": t_e, "materials": e}, open(Path(out) / "estar_total.json", "w"), separators=(",", ":"))
    ion = (g4 / "source/materials/src/G4IonisParamElm.cc").read_text()
    vf = array_after(ion, r"static const G4double vFermi\[92\]\s*=")
    assert len(vf) == 92
    json.dump({"source": "Geant4 G4IonisParamElm Fermi velocities (atomic units), index Z-1", "fermi_velocity": vf}, open(Path(out) / "ion_parameters.json", "w"), separators=(",", ":"))
    print(len(p), len(a), len(e), t_p[0], t_p[-1], t_a[-1], t_e[-1])


main(sys.argv[1], sys.argv[2])
