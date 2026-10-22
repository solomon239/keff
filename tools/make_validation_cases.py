import argparse
import json
import math
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
OPENMC = os.environ.get("OPENMC_EXE", "/tmp/openmc/build/bin/openmc")
BUILD = os.environ.get("BUILD_DIR", os.path.join(HERE, "..", "build"))
DATA = os.environ.get("KEFF_P5_DATA", "/tmp/nd/verification/h5_files")


def mat(nuclides, sab=()):
    return {"nuclides": list(nuclides), "sab": list(sab)}


def scaled(parts, total):
    s = sum(v for _, v in parts)
    return [(n, v * total / s) for n, v in parts]


VOID = mat([("H1", 1e-12)])
WATER = mat([("H1", 0.0668), ("O16", 0.0334)], [("H1", "c_H_in_H2O")])
GRAPHITE = mat([("C12", 0.0851)], [("C12", "c_Graphite")])
POLY = mat([("H1", 0.0796), ("C12", 0.0398)], [("H1", "c_H_in_CH2")])
BERYLLIUM = mat([("Be9", 0.1236)], [("Be9", "c_Be")])
HEU = mat([("U235", 0.0450), ("U238", 0.0027), ("U234", 0.00049)])
ZR_ABUNDANCE = [("Zr90", 51.45), ("Zr91", 11.22), ("Zr92", 17.15), ("Zr94", 17.38), ("Zr96", 2.80)]
UZRH = mat([("U235", 0.0008), ("U238", 0.0030), ("H1", 0.0568)] + scaled(ZR_ABUNDANCE, 0.0355), [("H1", "c_H_in_ZrH")])
UCH2 = mat([("U235", 0.0003), ("H1", 0.0796), ("C12", 0.0398)], [("H1", "c_H_in_CH2")])
URAN4 = mat([("U235", 0.00190), ("U238", 0.04500)])


def sphere(name, material, r, center=(0, 0, 0)):
    return {"shape": "sphere", "name": name, "material": material, "r": r, "center": list(center)}


def shell(name, material, r_in, r_out):
    return {"shape": "shell", "name": name, "material": material, "r_in": r_in, "r_out": r_out, "center": [0, 0, 0]}


def cuboid(name, material, size, center):
    return {"shape": "cuboid", "name": name, "material": material, "size": list(size), "center": list(center)}


def cylinder(name, material, r, h, center):
    return {"shape": "cylinder", "name": name, "material": material, "r": r, "h": h, "center": list(center)}


def tally(name, score, particles=("Neutron",), groups=1, mt=18, dose="ISO"):
    return {"name": name, "score": score, "particles": list(particles), "groups": groups, "mt": mt, "dose": dose}


def source(energy, particle="Neutron", position=(0, 0, 0), strength=1.0):
    return {"energy": energy, "particle": particle, "position": list(position), "strength": strength}


def rods(material, n, pitch, r, h):
    out = []
    for i in range(n):
        for j in range(n):
            x = (i - (n - 1) / 2) * pitch
            y = (j - (n - 1) / 2) * pitch
            out.append(cylinder(f"Rod {i} {j}", material, r, h, (x, y, -h / 2)))
    return out


def tally_set(extra=()):
    return [
        tally("groups", "flux", groups=4),
        tally("total", "total"),
        tally("capture", "capture"),
        tally("ngamma", "reaction", mt=102),
        tally("elastic", "reaction", mt=2),
        tally("heating", "heating"),
        tally("dose", "dose"),
    ] + list(extra)


def cases():
    out = {}

    def fixed(key, title, bodies, sources, tallies, particles=20000, background=VOID):
        out[key] = {"title": title, "mode": "fixed", "background": background, "bodies": bodies, "sources": sources,
                    "tallies": tallies, "particles": particles, "runs": 10}

    def eigen(key, title, bodies, background=VOID, particles=10000, batches=120, inactive=30):
        out[key] = {"title": title, "mode": "eigenvalue", "background": background, "bodies": bodies, "sources": [],
                    "tallies": [], "particles": particles, "batches": batches, "inactive": inactive, "runs": 1}

    fixed("water", "Water sphere R=15 cm, 2 MeV point source", [sphere("S", WATER, 15.0)], [source(2e6)], tally_set())
    fixed("graphite", "Graphite sphere R=30 cm, 2 MeV point source", [sphere("S", GRAPHITE, 30.0)], [source(2e6)], tally_set())
    fixed("fissile", "HEU sphere R=5 cm (subcritical), 2 MeV point source", [sphere("S", HEU, 5.0)], [source(2e6)],
          tally_set([tally("fission", "fission"), tally("nufission", "nu-fission"), tally("n2n", "reaction", mt=16)]))
    fixed("iron_urr", "HEU sphere R=5 cm, 20 keV point source (unresolved range)", [sphere("S", HEU, 5.0)], [source(2e4)],
          [tally("flux", "flux"), tally("capture", "capture"), tally("ngamma", "reaction", mt=102), tally("elastic", "reaction", mt=2),
           tally("fission", "fission"), tally("absorption", "absorption")])
    fixed("beryllium", "Beryllium sphere R=10 cm (c_Be), 14 MeV point source", [sphere("S", BERYLLIUM, 10.0)], [source(14e6)],
          [tally("groups", "flux", groups=4), tally("n2n", "reaction", mt=16), tally("elastic", "reaction", mt=2),
           tally("heating", "heating")])
    both = ("Neutron", "Photon")
    fixed("mixed", "Water sphere R=15 cm, equal 2 MeV neutron and 1 MeV photon point sources", [sphere("S", WATER, 15.0)],
          [source(2e6, "Neutron", strength=1.0), source(1e6, "Photon", strength=1.0)],
          [tally("flux", "flux", both), tally("dose", "dose", both), tally("doseAP", "dose", both, dose="AP")])
    lead = mat([("Pb208", 0.0330)])
    fixed("shield", "Photon shield: water sphere R=10 cm inside lead shell 10-13 cm, 1 MeV photons",
          [sphere("Core", WATER, 10.0), shell("Lead", lead, 10.0, 13.0)], [source(1e6, "Photon")],
          [tally("flux", "flux", ("Photon",)), tally("groups", "flux", ("Photon",), groups=4), tally("dose", "dose", ("Photon",)),
           tally("total", "total", ("Photon",))], particles=50000)
    fixed("multiply", "Fixed-source multiplication: 5x5 uranium rods in water, 2 MeV source between rods",
          rods(URAN4, 5, 3.0, 0.9, 30.0), [source(2e6, position=(1.5, 1.5, 0.0))],
          [tally("flux", "flux"), tally("fission", "fission"), tally("capture", "capture")], particles=5000, background=WATER)
    eigen("lattice", "6x6 lattice of 4 percent uranium metal rods (copied bodies), water reflected", rods(URAN4, 6, 2.8, 0.7, 30.0),
          background=WATER)
    eigen("be_reflected", "HEU sphere R=6 cm with 4 cm beryllium reflector (c_Be)",
          [sphere("Fuel", HEU, 6.0), shell("Reflector", BERYLLIUM, 6.0, 10.0)])
    eigen("graphite_reflected", "HEU sphere R=7 cm with 10 cm graphite reflector",
          [sphere("Fuel", HEU, 7.0), shell("Reflector", GRAPHITE, 7.0, 17.0)])
    eigen("poly", "U235 in polyethylene sphere R=22 cm (c_H_in_CH2)", [sphere("Fuel", UCH2, 22.0)])
    eigen("zrh", "Uranium zirconium hydride sphere R=18 cm (c_H_in_ZrH)", [sphere("Fuel", UZRH, 18.0)])
    eigen("water_reflected", "HEU sphere R=6.5 cm in water", [sphere("Fuel", HEU, 6.5)], background=WATER)
    return out


def keff_material(m):
    if m is None:
        raise ValueError("no material")
    return {"hole": False, "preset": "", "input": "isotopes", "percent_mode": "atom",
            "components": [{"species": n, "percent": v} for n, v in m["nuclides"]], "formula": "",
            "density": sum(v for _, v in m["nuclides"]), "density_unit": "atom/b-cm",
            "thermal": [{"nuclide": n, "table": t} for n, t in m["sab"]]}


def keff_body(i, kind, primitive, params, position, material, name, children=()):
    return {"id": i, "kind": kind, "name": name, "auto_name": False, "visible": True, "primitive": primitive,
            "params": (list(params) + [0, 0, 0, 0])[:4], "position": list(position), "euler": [0, 0, 0], "mirror": [1, 1, 1],
            "pivot": [0, 0, 0], "material": material, "source": {"enabled": False}, "motions": [], "children": list(children)}


def keff_project(case):
    bodies = []
    next_id = 1
    for b in case["bodies"]:
        m = keff_material(b["material"])
        c = b["center"]
        if b["shape"] == "sphere":
            bodies.append(keff_body(next_id, 0, "sphere", [b["r"]], [c[0], c[1], c[2] - b["r"]], m, b["name"]))
        elif b["shape"] == "cuboid":
            bodies.append(keff_body(next_id, 0, "cuboid", b["size"], [c[0], c[1], c[2]], m, b["name"]))
        elif b["shape"] == "cylinder":
            bodies.append(keff_body(next_id, 0, "cylinder", [b["r"], b["h"]], c, m, b["name"]))
        elif b["shape"] == "shell":
            hole = dict(keff_material(VOID), hole=True)
            outer = keff_body(next_id + 1, 0, "sphere", [b["r_out"]], [c[0], c[1], c[2] - b["r_out"]], m, "outer")
            inner = keff_body(next_id + 2, 0, "sphere", [b["r_in"]], [c[0], c[1], c[2] - b["r_in"]], hole, "inner")
            bodies.append(keff_body(next_id, 1, "cuboid", [0], [0, 0, 0], m, b["name"], [outer, inner]))
            next_id += 2
        next_id += 1
    for s in case["sources"]:
        body = keff_body(next_id, 2, "cuboid", [0], s["position"], keff_material(VOID), "Source %d" % next_id)
        body["source"] = {"enabled": True, "particle": 0 if s["particle"] == "Neutron" else 3, "intensity": s["strength"],
                          "angle": 0, "direction": [0, 0, 1], "spectrum": 0, "energy_mev": s["energy"] * 1e-6}
        bodies.append(body)
        next_id += 1
    tallies = [{"name": t["name"], "score": t["score"], "particles": t["particles"], "e_min": 1e-5, "e_max": 2e7,
                "resolution": 4, "energy_groups": t["groups"], "dose_geometry": t["dose"], "reaction_mt": t["mt"],
                "component": 2} for t in case["tallies"]]
    eigen = case["mode"] == "eigenvalue"
    settings = {"particles": case["particles"], "batches": case.get("batches", 1), "inactive": case.get("inactive", 0),
                "t_start": 0, "t_end": 1, "steps": 1, "brems": True, "seed": 11}
    return {"format": "KEFF Simulation", "version": 1, "title": case["title"], "mode": "eigenvalue" if eigen else "steady",
            "next_id": next_id, "settings": settings, "background": keff_material(case["background"]), "tallies": tallies,
            "bodies": bodies}


def write(path, text):
    with open(path, "w") as f:
        f.write(text)


def openmc_inputs(case, folder, keff, particle, particles, batches):
    materials = [case["background"]] + [b["material"] for b in case["bodies"]]
    xml = ['<?xml version="1.0"?>', "<materials>"]
    for i, m in enumerate(materials):
        xml.append(f'<material id="{i + 1}"><density value="{sum(v for _, v in m["nuclides"])!r}" units="atom/b-cm"/>')
        xml += [f'<nuclide name="{n}" ao="{v!r}"/>' for n, v in m["nuclides"]]
        xml += [f'<sab name="{t}"/>' for _, t in m["sab"]]
        xml.append("</material>")
    xml.append("</materials>")
    write(os.path.join(folder, "materials.xml"), "\n".join(xml))

    surfaces = []

    def surf(kind, coeffs, boundary=""):
        sid = len(surfaces) + 1
        b = f' boundary="{boundary}"' if boundary else ""
        surfaces.append(f'<surface id="{sid}" type="{kind}" coeffs="{" ".join(repr(float(v)) for v in coeffs)}"{b}/>')
        return sid

    regions = []
    for b in case["bodies"]:
        c = b["center"]
        if b["shape"] == "sphere":
            regions.append(f"-{surf('sphere', c + [b['r']])}")
        elif b["shape"] == "shell":
            a = surf("sphere", c + [b["r_in"]])
            o = surf("sphere", c + [b["r_out"]])
            regions.append(f"{a} -{o}")
        elif b["shape"] == "cylinder":
            cyl = surf("z-cylinder", [c[0], c[1], b["r"]])
            z0 = surf("z-plane", [c[2]])
            z1 = surf("z-plane", [c[2] + b["h"]])
            regions.append(f"-{cyl} {z0} -{z1}")
        else:
            w, d, h = b["size"]
            ids = [surf("x-plane", [c[0] - w / 2]), surf("x-plane", [c[0] + w / 2]), surf("y-plane", [c[1] - d / 2]),
                   surf("y-plane", [c[1] + d / 2]), surf("z-plane", [c[2]]), surf("z-plane", [c[2] + h])]
            regions.append(f"{ids[0]} -{ids[1]} {ids[2]} -{ids[3]} {ids[4]} -{ids[5]}")
    walls = []
    for axis, name in enumerate(("x-plane", "y-plane", "z-plane")):
        walls.append(surf(name, [keff["world_lo"][axis]], "vacuum"))
        walls.append(surf(name, [keff["world_hi"][axis]], "vacuum"))
    xml = ['<?xml version="1.0"?>', "<geometry>"]
    for i, region in enumerate(regions):
        xml.append(f'<cell id="{i + 1}" material="{i + 2}" region="{region}"/>')
    box = f"{walls[0]} -{walls[1]} {walls[2]} -{walls[3]} {walls[4]} -{walls[5]}"
    outside = " ".join(f"~({r})" for r in regions)
    xml.append(f'<cell id="{len(regions) + 1}" material="1" region="{box} {outside}"/>')
    xml += surfaces
    xml.append("</geometry>")
    write(os.path.join(folder, "geometry.xml"), "\n".join(xml))

    eigen = case["mode"] == "eigenvalue"
    xml = ['<?xml version="1.0"?>', "<settings>", f"<run_mode>{'eigenvalue' if eigen else 'fixed source'}</run_mode>",
           f"<particles>{particles}</particles>", f"<batches>{batches}</batches>"]
    if eigen:
        xml.append(f"<inactive>{case['inactive']}</inactive>")
        xml.append('<source><space type="point"><parameters>0 0 0</parameters></space></source>')
    else:
        for s in case["sources"]:
            if s["particle"] != particle:
                continue
            xml.append(f'<source particle="{particle.lower()}"><space type="point"><parameters>{" ".join(map(str, s["position"]))}</parameters></space>'
                       f'<energy type="discrete"><parameters>{s["energy"]} 1.0</parameters></energy></source>')
    if particle == "Photon":
        xml += ["<photon_transport>true</photon_transport>", "<electron_treatment>ttb</electron_treatment>"]
    xml.append("</settings>")
    write(os.path.join(folder, "settings.xml"), "\n".join(xml))


def dose_filters(particle, geometry):
    import numpy as np
    column = ["AP", "PA", "LLAT", "RLAT", "ROT", "ISO"].index(geometry)
    path = os.path.join(HERE, "..", "resources", "data", "icrp116", particle.lower() + "s.txt")
    rows = []
    header = False
    for line in open(path):
        parts = line.split()
        if not parts:
            continue
        if not header:
            header = parts[0].startswith("Energy")
            continue
        rows.append([float(v) for v in parts[:7]])
    data = np.array(rows)
    return data[:, 0] * 1e6, data[:, column + 1]


def tally_xml(case, folder, keff, particle, interpolation):
    lo, hi = keff["mesh_lo"], keff["mesh_hi"]
    filters = [f'<filter id="1" type="mesh"><bins>1</bins></filter>']
    tallies = []
    layout = []
    kind = {"flux": "flux", "total": "total", "capture": "(n,gamma)", "heating": "heating", "dose": "flux",
            "fission": "fission", "nu-fission": "nu-fission", "absorption": "absorption"}
    reaction = {102: "(n,gamma)", 2: "elastic", 16: "(n,2n)"}
    nf = 2
    nt = 1
    for t in case["tallies"]:
        if particle not in t["particles"]:
            continue
        score = reaction[t["mt"]] if t["score"] == "reaction" else kind[t["score"]]
        base = ["1"]
        filters.append(f'<filter id="{nf}" type="particle"><bins>{particle.lower()}</bins></filter>')
        base.append(str(nf))
        nf += 1
        variants = []
        if t["score"] == "dose":
            energy, value = dose_filters(particle, t["dose"])
            for tag, interp in (("", interpolation), ("#linlin", "linear-linear")):
                filters.append(f'<filter id="{nf}" type="energyfunction"><energy>{" ".join(map(repr, map(float, energy)))}</energy>'
                               f'<y>{" ".join(map(repr, map(float, value)))}</y><interpolation>{interp}</interpolation></filter>')
                variants.append((tag, base + [str(nf)], 1))
                nf += 1
        elif t["groups"] > 1:
            n = t["groups"]
            edges = [1e-5 * (2e7 / 1e-5) ** (g / n) for g in range(n)] + [2e7]
            filters.append(f'<filter id="{nf}" type="energy"><bins>{" ".join(map(repr, edges))}</bins></filter>')
            variants.append(("", base + [str(nf)], n))
            variants.append(("#all", base, 1))
            nf += 1
        else:
            variants.append(("", base, 1))
        for tag, ids, bins in variants:
            tallies.append(f'<tally id="{nt}"><filters>{" ".join(ids)}</filters><scores>{score}</scores></tally>')
            layout.append((nt, t["name"] + "|" + particle + tag, bins))
            nt += 1
    mesh = (f'<mesh id="1"><dimension>1 1 1</dimension><lower_left>{" ".join(map(repr, lo))}</lower_left>'
            f'<upper_right>{" ".join(map(repr, hi))}</upper_right></mesh>')
    filters[0] = '<filter id="1" type="mesh"><bins>1</bins></filter>'
    write(os.path.join(folder, "tallies.xml"), "\n".join(['<?xml version="1.0"?>', "<tallies>", mesh] + filters + tallies + ["</tallies>"]))
    return layout


def read_statepoint(path, layout, case):
    import h5py
    out = {"tallies": {}}
    with h5py.File(path) as sp:
        for tid, key, bins in layout:
            group = sp[f"tallies/tally {tid}"]
            n = int(group["n_realizations"][()])
            res = group["results"][:]
            values = []
            for b in range(bins):
                total, square = res[b, 0, -2], res[b, 0, -1]
                mean = total / n
                values.append([mean, math.sqrt(max(0.0, (square / n - mean * mean) / (n - 1)))])
            out["tallies"][key] = values
        g = sp["global_tallies"][:]
        n = int(sp["n_realizations"][()])
        row = g[3]
        values = [row[name] for name in row.dtype.names] if row.dtype.names else list(row)
        total, square = values[-2], values[-1]
        mean = total / n
        out["leakage"] = [mean, math.sqrt(max(0.0, (square / n - mean * mean) / (n - 1)))]
        if case["mode"] == "eigenvalue":
            out["k"] = [float(sp["k_combined"][0]), float(sp["k_combined"][1])]
    return out


def run_keff(case, folder, scale):
    path = os.path.join(folder, "case.kfs")
    scaled_case = dict(case, particles=max(100, int(case["particles"] * scale)))
    write(path, json.dumps(keff_project(scaled_case), indent=1))
    proc = subprocess.run([os.path.join(BUILD, "verification_case"), DATA, path, str(case["runs"])], capture_output=True, text=True)
    if proc.returncode != 0:
        raise RuntimeError(proc.stdout + proc.stderr)
    return json.loads(proc.stdout.strip().splitlines()[-1])


def run_openmc(case, folder, keff, scale, interpolation="log-log"):
    particles = max(100, int(case["particles"] * scale))
    present = sorted({s["particle"] for s in case["sources"]}) or ["Neutron"]
    strength = {p: sum(s["strength"] for s in case["sources"] if s["particle"] == p) for p in present}
    total = sum(strength.values()) or 1.0
    merged = {"tallies": {}}
    for particle in present:
        sub = os.path.join(folder, "openmc_" + particle)
        os.makedirs(sub, exist_ok=True)
        batches = case.get("batches", case["runs"])
        n = particles if case["mode"] == "eigenvalue" else max(100, int(particles * (strength[particle] / total)))
        openmc_inputs(case, sub, keff, particle, n, batches)
        layout = tally_xml(case, sub, keff, particle, interpolation) if case["tallies"] else []
        env = dict(os.environ, OPENMC_CROSS_SECTIONS=os.path.join(DATA, "cross_sections.xml"))
        proc = subprocess.run([OPENMC], cwd=sub, env=env, capture_output=True, text=True)
        if proc.returncode != 0:
            raise RuntimeError(proc.stdout[-3000:] + proc.stderr[-3000:])
        res = read_statepoint(os.path.join(sub, f"statepoint.{batches}.h5"), layout, case)
        weight = strength[particle] / total if case["sources"] else 1.0
        for key, values in res["tallies"].items():
            merged["tallies"][key] = [[m * weight, s * weight] for m, s in values]
        previous = merged.get("leakage", [0.0, 0.0])
        merged["leakage"] = [previous[0] + weight * res["leakage"][0], math.hypot(previous[1], weight * res["leakage"][1])]
        if "k" in res:
            merged["k"] = res["k"]
    return merged


def rows_for(key, case, keff, reference):
    rows = []

    def add(label, a, b):
        sigma = math.hypot(a[1], b[1])
        z = (a[0] - b[0]) / sigma if sigma > 0 else 0.0
        rel = (a[0] / b[0] - 1.0) * 100 if b[0] else 0.0
        rows.append({"case": key, "quantity": label, "keff": a, "openmc": b, "percent": rel, "sigma": z})

    if case["mode"] == "eigenvalue":
        add("k-effective", keff["k"], reference["k"])
    add("leakage", keff["leakage"], reference["leakage"])
    for t in case["tallies"]:
        present = [p for p in t["particles"]]
        for particle in present:
            name = t["name"] + "|" + particle
            if name not in keff["tallies"]:
                continue
            values = keff["tallies"][name]
            if t["groups"] > 1:
                for g in range(t["groups"]):
                    add(f"{t['name']} {particle} group {g + 1}", values[g], reference["tallies"][name][g])
                add(f"{t['name']} {particle} all energies", values[t["groups"]], reference["tallies"][name + "#all"][0])
            else:
                add(f"{t['name']} {particle}", values[0], reference["tallies"][name][0])
                if t["score"] == "dose":
                    add(f"{t['name']} {particle} (OpenMC linear-linear)", values[0], reference["tallies"][name + "#linlin"][0])
    return rows


def export_reference(folder, name, case, reference, particles_scale):
    os.makedirs(folder, exist_ok=True)
    runs = case["runs"]
    small = dict(case, particles=max(100, int(case["particles"] * particles_scale)))
    if case["mode"] == "eigenvalue":
        small = dict(small, batches=60, inactive=20)
    write(os.path.join(folder, name + ".kfs"), json.dumps(keff_project(small), separators=(",", ":")))
    path = os.path.join(folder, "reference.json")
    store = json.load(open(path)) if os.path.exists(path) else {"cases": {}}
    commit = subprocess.run(["git", "-C", os.path.dirname(os.path.dirname(os.path.dirname(OPENMC))), "rev-parse", "HEAD"],
                            capture_output=True, text=True).stdout.strip()
    store["openmc_commit"] = commit
    entry = {"runs": runs, "leakage": reference["leakage"], "tallies": {}}
    if "k" in reference:
        entry["k"] = reference["k"]
    for t in case["tallies"]:
        for particle in t["particles"]:
            key = t["name"] + "|" + particle
            if key in reference["tallies"] and t["groups"] == 1:
                entry["tallies"][key] = reference["tallies"][key]
    store["cases"][name] = entry
    write(path, json.dumps(store, indent=1))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("names", nargs="*")
    ap.add_argument("--work", default="/tmp/work/p5cases")
    ap.add_argument("--scale", type=float, default=1.0)
    ap.add_argument("--keff-only", action="store_true")
    ap.add_argument("--reuse-openmc", action="store_true")
    ap.add_argument("--export-reference")
    ap.add_argument("--export-scale", type=float, default=0.5)
    args = ap.parse_args()
    table = cases()
    for key in args.names or table:
        case = table[key]
        folder = os.path.join(args.work, key)
        os.makedirs(folder, exist_ok=True)
        keff = run_keff(case, folder, args.scale)
        write(os.path.join(folder, "keff.json"), json.dumps(keff))
        if args.keff_only:
            print(key, json.dumps(keff))
            continue
        cached = os.path.join(folder, "openmc.json")
        if args.reuse_openmc and os.path.exists(cached):
            reference = json.load(open(cached))
        else:
            reference = run_openmc(case, folder, keff, args.scale)
            write(cached, json.dumps(reference))
        rows = rows_for(key, case, keff, reference)
        write(os.path.join(folder, "rows.json"), json.dumps(rows))
        if args.export_reference:
            export_reference(args.export_reference, key, case, reference, args.export_scale)
        print(f"== {key}: {case['title']}  (KEFF {keff['seconds']:.0f} s)")
        for r in rows:
            print(f"{r['quantity']:48s} KEFF {r['keff'][0]:.6g} +- {r['keff'][1]:.2g}  OpenMC {r['openmc'][0]:.6g} +- {r['openmc'][1]:.2g}  {r['percent']:+.3f}%  {r['sigma']:+.2f} sigma")
        sys.stdout.flush()


if __name__ == "__main__":
    main()
