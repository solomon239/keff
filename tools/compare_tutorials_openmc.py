import json
import math
import os
import subprocess
import sys
import tempfile

import h5py

OPENMC = os.environ.get("OPENMC_EXE", "/tmp/openmc/build/bin/openmc")
DATA = os.environ.get("KEFF_TEST_DATA", "/tmp/nd/v71/h5_files")
HERE = os.path.dirname(os.path.abspath(__file__))
RUNNER = os.environ.get("KEFF_P6_RUN", os.path.join(HERE, "..", "build", "tutorial_run"))
MARGIN = 50.0


class Builder:
    def __init__(self):
        self.surfaces = []
        self.cache = {}
        self.cells = []

    def surface(self, kind, coeffs, boundary=None):
        key = (kind, tuple(round(c, 9) for c in coeffs), boundary)
        if key not in self.cache:
            self.surfaces.append((len(self.surfaces) + 1, kind, coeffs, boundary))
            self.cache[key] = len(self.surfaces)
        return self.cache[key]


def solids(body, offset):
    out = []
    holes = []
    kids = body.get("children", [])
    if body["kind"] == 1:
        for c in kids:
            if c["material"]["hole"]:
                holes.append(c)
            else:
                out.append(c)
    else:
        out.append(body)
    return out, holes


def region_of(b, solid, offset):
    x, y, z = solid["position"]
    x += offset[0]
    y += offset[1]
    z += offset[2]
    prim = solid["primitive"]
    p = solid["params"]
    if prim == "sphere":
        s = b.surface("sphere", (x, y, z + p[0], p[0]))
        return "-%d" % s, (x - p[0], y - p[0], z, x + p[0], y + p[0], z + 2 * p[0])
    if prim == "cylinder":
        c = b.surface("z-cylinder", (x, y, p[0]))
        lo = b.surface("z-plane", (z,))
        hi = b.surface("z-plane", (z + p[1],))
        return "-%d +%d -%d" % (c, lo, hi), (x - p[0], y - p[0], z, x + p[0], y + p[0], z + p[1])
    if prim == "tube":
        co = b.surface("z-cylinder", (x, y, p[0]))
        ci = b.surface("z-cylinder", (x, y, p[1]))
        lo = b.surface("z-plane", (z,))
        hi = b.surface("z-plane", (z + p[2],))
        return "-%d +%d +%d -%d" % (co, ci, lo, hi), (x - p[0], y - p[0], z, x + p[0], y + p[0], z + p[2])
    raise SystemExit("unsupported primitive " + prim)


def build(project, mats, fraction, directory, particles, batches, inactive):
    b = Builder()
    by_name = {m["name"]: m for m in mats}
    used = {}
    cells = []
    lo = [1e30] * 3
    hi = [-1e30] * 3
    regions = []

    def grow(box, offset_free=True):
        for i in range(3):
            lo[i] = min(lo[i], box[i])
            hi[i] = max(hi[i], box[3 + i])

    for body in project["bodies"]:
        offset = [0.0, 0.0, 0.0]
        travel = [0.0, 0.0, 0.0]
        if body["motions"]:
            m = body["motions"][0]
            travel = m["delta"]
            offset = [fraction * d for d in m["delta"]]
        parts, holes = solids(body, offset)
        if body["kind"] == 1 and holes:
            terms = []
            for s in parts:
                r, box = region_of(b, s, offset)
                terms.append("(" + r + ")")
                grow(box)
            holeterms = []
            for h in holes:
                r, box = region_of(b, h, offset)
                holeterms.append("~(" + r + ")")
            region = "(" + " | ".join(terms) + ") " + " ".join(holeterms)
            cells.append((body["name"], region))
            regions.append(region)
            continue
        for s in parts:
            r, box = region_of(b, s, offset)
            grow(box)
            if travel != [0.0, 0.0, 0.0]:
                r2, box2 = region_of(b, s, [d for d in travel])
                grow(box2)
            name = s["name"]
            cells.append((name if body["kind"] == 0 else body["name"] if False else name, r))
            regions.append(r)
    x0, y0, z0 = lo[0] - MARGIN, lo[1] - MARGIN, lo[2] - MARGIN
    x1, y1, z1 = hi[0] + MARGIN, hi[1] + MARGIN, hi[2] + MARGIN
    size = max(hi[i] - lo[i] for i in range(3))
    margin = max(MARGIN, 0.25 * size)
    x0, y0, z0 = lo[0] - margin, lo[1] - margin, lo[2] - margin
    x1, y1, z1 = hi[0] + margin, hi[1] + margin, hi[2] + margin
    sx0 = b.surface("x-plane", (x0,), "vacuum")
    sx1 = b.surface("x-plane", (x1,), "vacuum")
    sy0 = b.surface("y-plane", (y0,), "vacuum")
    sy1 = b.surface("y-plane", (y1,), "vacuum")
    sz0 = b.surface("z-plane", (z0,), "vacuum")
    sz1 = b.surface("z-plane", (z1,), "vacuum")
    world = "+%d -%d +%d -%d +%d -%d" % (sx0, sx1, sy0, sy1, sz0, sz1)
    matid = {}

    def mat_id(name):
        if name not in matid:
            matid[name] = len(matid) + 1
        return matid[name]

    cell_lines = []
    cid = 0
    bank_material = {}
    for body in project["bodies"]:
        if body["kind"] == 1:
            bank_material[body["name"]] = body["material"]
    names = {}
    flat = []
    for body in project["bodies"]:
        if body["kind"] == 1:
            for c in body["children"]:
                if not c["material"]["hole"]:
                    flat.append((c["name"], body["name"]))
        else:
            flat.append((body["name"], body["name"]))
    group_has_hole = {body["name"]: any(c["material"]["hole"] for c in body["children"]) for body in project["bodies"] if body["kind"] == 1}
    for name, region in cells:
        cid += 1
        owner = name
        if name in by_name:
            m = name
        else:
            m = name
        cell_lines.append('  <cell id="%d" material="%d" region="%s"/>\n' % (cid, mat_id(m), region))
    complement = " ".join("~(" + r + ")" for r in regions)
    cid += 1
    cell_lines.append('  <cell id="%d" material="%d" region="%s %s"/>\n' % (cid, mat_id("background"), world, complement))
    geometry = '<?xml version="1.0"?>\n<geometry>\n' + "".join(cell_lines)
    for sid, kind, coeffs, boundary in b.surfaces:
        extra = ' boundary="%s"' % boundary if boundary else ""
        geometry += '  <surface id="%d" type="%s" coeffs="%s"%s/>\n' % (sid, kind, " ".join(repr(c) for c in coeffs), extra)
    geometry += "</geometry>\n"
    materials = '<?xml version="1.0"?>\n<materials>\n'
    for name, mid in matid.items():
        m = by_name.get(name)
        if m is None:
            raise SystemExit("no material for " + name)
        materials += '  <material id="%d">\n    <density value="%r" units="atom/b-cm"/>\n' % (mid, m["atomDensity"])
        for n in m["nuclides"]:
            materials += '    <nuclide name="%s" ao="%r"/>\n' % (n["name"], n["ao"])
        for nuc, table in m["thermal"].items():
            materials += '    <sab name="%s"/>\n' % table
        materials += "  </material>\n"
    materials += "</materials>\n"
    cx = 0.5 * (lo[0] + hi[0])
    cy = 0.5 * (lo[1] + hi[1])
    span = min(5.0, 0.2 * size)
    settings = ('<?xml version="1.0"?>\n<settings>\n  <run_mode>eigenvalue</run_mode>\n  <particles>%d</particles>\n  <batches>%d</batches>\n  <inactive>%d</inactive>\n'
                '  <source>\n    <space type="box">\n      <parameters>%r %r %r %r %r %r</parameters>\n      <only_fissionable>true</only_fissionable>\n    </space>\n  </source>\n</settings>\n') % (
        particles, batches, inactive, cx - span, cy - span, lo[2] + 0.25 * (hi[2] - lo[2]) if project["title"].startswith("Small") else (lo[2] + hi[2]) / 2 - span, cx + span, cy + span,
        (lo[2] + 0.75 * (hi[2] - lo[2])) if project["title"].startswith("Small") else (lo[2] + hi[2]) / 2 + span)
    for fname, text in (("geometry.xml", geometry), ("materials.xml", materials), ("settings.xml", settings)):
        with open(os.path.join(directory, fname), "w") as handle:
            handle.write(text)


def run_openmc(project, mats, fraction, particles, batches, inactive):
    with tempfile.TemporaryDirectory() as d:
        build(project, mats, fraction, d, particles, batches, inactive)
        env = dict(os.environ)
        env["OPENMC_CROSS_SECTIONS"] = os.path.join(DATA, "cross_sections.xml")
        proc = subprocess.run([OPENMC], cwd=d, env=env, capture_output=True, text=True)
        if proc.returncode != 0:
            print(proc.stdout[-3000:], proc.stderr[-2000:])
            sys.exit(1)
        with h5py.File(os.path.join(d, "statepoint.%d.h5" % batches)) as sp:
            k = sp["k_combined"][:]
            return float(k[0]), float(k[1])


def main():
    kfs, summary, particles, batches, inactive = sys.argv[1], sys.argv[2], int(sys.argv[3]), int(sys.argv[4]), int(sys.argv[5])
    steps = [int(s) for s in sys.argv[6:]]
    project = json.load(open(kfs))
    mats = json.loads(subprocess.run([RUNNER, DATA, kfs, "x", "materials"], capture_output=True, text=True).stdout)
    keff = json.load(open(summary))
    result = []
    if keff["steps"]:
        count = len(keff["steps"])
        for i in steps or range(count):
            fraction = (i + 0.5) / count
            ko, so = run_openmc(project, mats, fraction, particles, batches, inactive)
            kk = keff["steps"][i]["k"]
            sk = keff["steps"][i]["sigma"]
            sigma = (kk - ko) / math.hypot(so, sk)
            result.append({"step": i, "fraction": fraction, "openmc": [ko, so], "keff": [kk, sk], "difference_pcm": (kk - ko) * 1e5, "sigma": sigma})
    else:
        ko, so = run_openmc(project, mats, 0.0, particles, batches, inactive)
        kk, sk = keff["kCombined"]
        sigma = (kk - ko) / math.hypot(so, sk)
        result.append({"openmc": [ko, so], "keff": [kk, sk], "difference_pcm": (kk - ko) * 1e5, "sigma": sigma})
    print(json.dumps(result, indent=1))


if __name__ == "__main__":
    main()
