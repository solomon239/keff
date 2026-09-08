import math
import os
import subprocess
import sys
import tempfile

import h5py

OPENMC = os.environ.get("OPENMC_EXE", "/tmp/openmc/build/bin/openmc")
KEFF_CASE = os.environ.get("KEFF_K_CASE", os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "build", "keff_case"))
DATA = os.environ.get("KEFF_TEST_DATA", "/tmp/nd/v71/h5_files")

WATER = [("H1", 0.0668), ("O16", 0.0334)]


def openmc_run(components, radius, table, particles, batches, inactive, shape="sphere"):
    total = sum(v for _, v in components)
    with tempfile.TemporaryDirectory() as d:
        nuc = "".join(f'    <nuclide name="{n}" ao="{v}"/>\n' for n, v in components)
        sab = f'    <sab name="{table}"/>\n' if table != "none" else ""
        open(os.path.join(d, "materials.xml"), "w").write(
            f'<?xml version="1.0"?>\n<materials>\n  <material id="1">\n    <density value="{total}" units="atom/b-cm"/>\n{nuc}{sab}  </material>\n</materials>\n'
        )
        if shape == "cube":
            planes = [("x-plane", -radius), ("x-plane", radius), ("y-plane", -radius), ("y-plane", radius), ("z-plane", -radius), ("z-plane", radius)]
            surf = "".join(f'  <surface id="{i + 1}" type="{t}" coeffs="{v}" boundary="vacuum"/>\n' for i, (t, v) in enumerate(planes))
            geometry = f'<?xml version="1.0"?>\n<geometry>\n  <cell id="1" material="1" region="1 -2 3 -4 5 -6"/>\n{surf}</geometry>\n'
        else:
            geometry = f'<?xml version="1.0"?>\n<geometry>\n  <cell id="1" material="1" region="-1"/>\n  <surface id="1" type="sphere" coeffs="0 0 0 {radius}" boundary="vacuum"/>\n</geometry>\n'
        open(os.path.join(d, "geometry.xml"), "w").write(geometry)
        open(os.path.join(d, "settings.xml"), "w").write(
            f'<?xml version="1.0"?>\n<settings>\n  <run_mode>eigenvalue</run_mode>\n  <particles>{particles}</particles>\n  <batches>{batches}</batches>\n  <inactive>{inactive}</inactive>\n'
            f'  <source>\n    <space type="point">\n      <parameters>0 0 0</parameters>\n    </space>\n  </source>\n</settings>\n'
        )
        env = dict(os.environ)
        env["OPENMC_CROSS_SECTIONS"] = os.path.join(DATA, "cross_sections.xml")
        proc = subprocess.run([OPENMC], cwd=d, env=env, capture_output=True, text=True)
        if proc.returncode != 0:
            print(proc.stdout[-2000:], proc.stderr[-2000:])
            sys.exit(1)
        with h5py.File(os.path.join(d, f"statepoint.{batches}.h5")) as sp:
            k = sp["k_combined"][:]
            return float(k[0]), float(k[1])


def keff_run(components, radius, table, particles, batches, inactive, shape="sphere"):
    total = sum(v for _, v in components)
    composition = ",".join(f"{n}:{v}" for n, v in components)
    out = subprocess.run([KEFF_CASE, DATA, composition, str(total), str(radius), table, str(particles), str(batches), str(inactive), "11", shape], capture_output=True, text=True)
    if out.returncode != 0:
        print(out.stdout, out.stderr)
        sys.exit(1)
    for line in out.stdout.splitlines():
        parts = line.split()
        if parts[0] == "kcombined":
            return float(parts[1]), float(parts[2])
    sys.exit(1)


def compare(label, components, radius, table, particles=20000, batches=100, inactive=30, shape="sphere"):
    a, ea = openmc_run(components, radius, table, particles, batches, inactive, shape)
    b, eb = keff_run(components, radius, table, particles, batches, inactive, shape)
    sigma = math.hypot(ea, eb)
    print(f"{label:62s} OpenMC {a:.5f} +- {ea:.5f}  KEFF {b:.5f} +- {eb:.5f}  diff {(b - a) * 1e5:+6.0f} pcm  {(b - a) / sigma:+5.2f} sigma")
    return (b - a) / sigma


def main():
    pick = sys.argv[1] if len(sys.argv) > 1 else ""
    cases = [
        ("U235 0.00012 in water, R=35 cm, bound H (c_H_in_H2O)", WATER + [("U235", 0.00012)], 35.0, "c_H_in_H2O"),
        ("U235 0.00012 in water, R=35 cm, free-gas H", WATER + [("U235", 0.00012)], 35.0, "none"),
        ("U235 0.00004 in water, R=35 cm, bound H (c_H_in_H2O)", WATER + [("U235", 0.00004)], 35.0, "c_H_in_H2O"),
        ("U235 0.00004 in water, R=35 cm, free-gas H", WATER + [("U235", 0.00004)], 35.0, "none"),
        ("U235 0.00004 in water, cube of 20 cm half-width, bound H (c_H_in_H2O)", WATER + [("U235", 0.00004)], 20.0, "c_H_in_H2O", 20000, 100, 30, "cube"),
    ]
    worst = 0.0
    for case in cases:
        if pick in case[0]:
            worst = max(worst, abs(compare(*case)))
    print(f"largest deviation: {worst:.2f} sigma")


main()
