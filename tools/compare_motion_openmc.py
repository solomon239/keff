import math
import os
import subprocess
import sys
import tempfile

import h5py

OPENMC = os.environ.get("OPENMC_EXE", "/tmp/openmc/build/bin/openmc")
CASE = os.environ.get("KEFF_MOTION_CASE", os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "build", "motion_case"))
DATA = os.environ.get("KEFF_TEST_DATA", "/tmp/nd/v71/h5_files")

R = 8.741
FUEL = [("U235", 0.04479), ("U238", 0.002498), ("U234", 0.000463)]
SLAB = [("U238", 0.0478)]
HALF = 6.0
YZ = 30.0


def openmc_run(slab_x, particles, batches, inactive):
    with tempfile.TemporaryDirectory() as d:
        def mat(i, comps):
            total = sum(v for _, v in comps)
            nuc = "".join(f'    <nuclide name="{n}" ao="{v}"/>\n' for n, v in comps)
            return f'  <material id="{i}">\n    <density value="{total}" units="atom/b-cm"/>\n{nuc}  </material>\n'
        open(os.path.join(d, "materials.xml"), "w").write(f'<?xml version="1.0"?>\n<materials>\n{mat(1, FUEL)}{mat(2, SLAB)}</materials>\n')
        x0, x1 = slab_x - HALF, slab_x + HALF
        surf = [
            f'<surface id="1" type="sphere" coeffs="0 0 0 {R}"/>',
            f'<surface id="2" type="x-plane" coeffs="{x0}"/>',
            f'<surface id="3" type="x-plane" coeffs="{x1}"/>',
            f'<surface id="4" type="y-plane" coeffs="{-YZ}"/>',
            f'<surface id="5" type="y-plane" coeffs="{YZ}"/>',
            f'<surface id="6" type="z-plane" coeffs="{-YZ}"/>',
            f'<surface id="7" type="z-plane" coeffs="{YZ}"/>',
            '<surface id="8" type="x-plane" coeffs="-200" boundary="vacuum"/>',
            '<surface id="9" type="x-plane" coeffs="200" boundary="vacuum"/>',
            '<surface id="10" type="y-plane" coeffs="-200" boundary="vacuum"/>',
            '<surface id="11" type="y-plane" coeffs="200" boundary="vacuum"/>',
            '<surface id="12" type="z-plane" coeffs="-200" boundary="vacuum"/>',
            '<surface id="13" type="z-plane" coeffs="200" boundary="vacuum"/>',
        ]
        cells = [
            '<cell id="1" material="1" region="-1"/>',
            '<cell id="2" material="2" region="2 -3 4 -5 6 -7"/>',
            '<cell id="3" material="void" region="8 -9 10 -11 12 -13 1 ~(2 -3 4 -5 6 -7)"/>',
        ]
        open(os.path.join(d, "geometry.xml"), "w").write('<?xml version="1.0"?>\n<geometry>\n  ' + "\n  ".join(cells + surf) + "\n</geometry>\n")
        open(os.path.join(d, "settings.xml"), "w").write(
            f'<?xml version="1.0"?>\n<settings>\n  <run_mode>eigenvalue</run_mode>\n  <particles>{particles}</particles>\n  <batches>{batches}</batches>\n  <inactive>{inactive}</inactive>\n'
            '  <source>\n    <space type="point">\n      <parameters>0 0 0</parameters>\n    </space>\n  </source>\n</settings>\n'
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


def keff_moving(steps, start, delta, t_end, particles, batches, inactive, seed):
    out = subprocess.run([CASE, DATA, str(particles), str(batches), str(inactive), str(seed), str(steps), str(start), str(delta), str(t_end), "1"], capture_output=True, text=True)
    if out.returncode != 0:
        print(out.stdout, out.stderr)
        sys.exit(1)
    rows = []
    for line in out.stdout.splitlines():
        p = line.split()
        if p[0] == "kstep":
            rows.append((float(p[2]), float(p[3]), float(p[4])))
    return rows


def main():
    particles = int(sys.argv[1]) if len(sys.argv) > 1 else 20000
    batches = int(sys.argv[2]) if len(sys.argv) > 2 else 120
    inactive = int(sys.argv[3]) if len(sys.argv) > 3 else 30
    steps, start, delta, t_end = 5, 44.0, -30.0, 5.0
    rows = keff_moving(steps, start, delta, t_end, particles, batches, inactive, 21)
    worst = 0.0
    for i, (t, k, e) in enumerate(rows):
        x = start + delta * t / t_end
        a, ea = openmc_run(x, particles, batches, inactive)
        sigma = math.hypot(e, ea)
        worst = max(worst, abs(k - a) / sigma)
        print(f"step {i} slab centre x = {x:5.1f} cm  OpenMC {a:.5f} +- {ea:.5f}  KEFF {k:.5f} +- {e:.5f}  diff {(k - a) * 1e5:+6.0f} pcm  {(k - a) / sigma:+5.2f} sigma")
    print(f"largest deviation: {worst:.2f} sigma")


main()
