import math
import os
import subprocess
import sys
import tempfile

import h5py

OPENMC = os.environ.get("OPENMC_EXE", "/tmp/openmc/build/bin/openmc")
KEFF_CASE = os.environ.get("KEFF_PHOTON_CASE", os.path.join(os.path.dirname(__file__), "..", "build", "photon_case"))
DATA = os.environ.get("KEFF_TEST_DATA", "/tmp/nd/v71/h5_files")


def openmc_inputs(workdir, nuclides, density, half, energy, particles, batches, treatment):
    edges = [1000.0, 0.1 * energy, 0.5 * energy, 0.9 * energy, 1.0001 * energy]
    mat = "".join(f'    <nuclide name="{n}" ao="{a}"/>\n' for n, a in nuclides)
    open(os.path.join(workdir, "materials.xml"), "w").write(
        f'<?xml version="1.0"?>\n<materials>\n  <material id="1">\n    <density value="{density}" units="g/cm3"/>\n{mat}  </material>\n</materials>\n'
    )
    planes = [("x-plane", "x0", -half), ("x-plane", "x0", half), ("y-plane", "y0", -half), ("y-plane", "y0", half), ("z-plane", "z0", -half), ("z-plane", "z0", half)]
    surf = "".join(f'  <surface id="{i + 1}" type="{t}" coeffs="{v}" boundary="vacuum"/>\n' for i, (t, _, v) in enumerate(planes))
    open(os.path.join(workdir, "geometry.xml"), "w").write(
        f'<?xml version="1.0"?>\n<geometry>\n  <cell id="1" material="1" region="1 -2 3 -4 5 -6"/>\n{surf}</geometry>\n'
    )
    open(os.path.join(workdir, "settings.xml"), "w").write(
        f'<?xml version="1.0"?>\n<settings>\n  <run_mode>fixed source</run_mode>\n  <particles>{particles}</particles>\n  <batches>{batches}</batches>\n'
        f'  <photon_transport>true</photon_transport>\n  <electron_treatment>{treatment}</electron_treatment>\n'
        f'  <source particle="photon" strength="1.0">\n    <space type="point">\n      <parameters>0 0 0</parameters>\n    </space>\n'
        f'    <energy type="discrete">\n      <parameters>{energy} 1.0</parameters>\n    </energy>\n  </source>\n</settings>\n'
    )
    tallies = ""
    for g in range(4):
        tallies += (
            f'  <filter id="{g + 1}" type="energy">\n    <bins>{edges[g]} {edges[g + 1]}</bins>\n  </filter>\n'
        )
    tallies += '  <filter id="12" type="surface">\n    <bins>1 2 3 4 5 6</bins>\n  </filter>\n'
    tallies += f'  <filter id="13" type="energyfunction">\n    <energy>0 {1.5 * energy}</energy>\n    <y>0 {1.5 * energy}</y>\n  </filter>\n'
    tallies += '  <tally id="6">\n    <filters>12 10 13</filters>\n    <scores>current</scores>\n  </tally>\n'
    tallies += '  <filter id="10" type="particle">\n    <bins>photon</bins>\n  </filter>\n'
    tallies += '  <filter id="11" type="cell">\n    <bins>1</bins>\n  </filter>\n'
    for g in range(4):
        tallies += (
            f'  <tally id="{g + 1}">\n    <filters>11 10 {g + 1}</filters>\n    <scores>flux</scores>\n  </tally>\n'
        )
    open(os.path.join(workdir, "tallies.xml"), "w").write(f'<?xml version="1.0"?>\n<tallies>\n{tallies}</tallies>\n')


def run_openmc(nuclides, density, half, energy, particles, batches, treatment):
    with tempfile.TemporaryDirectory() as workdir:
        openmc_inputs(workdir, nuclides, density, half, energy, particles, batches, treatment)
        env = dict(os.environ)
        env["OPENMC_CROSS_SECTIONS"] = os.path.join(DATA, "cross_sections.xml")
        proc = subprocess.run([OPENMC], cwd=workdir, env=env, capture_output=True, text=True)
        if proc.returncode != 0:
            print(proc.stdout[-2000:], proc.stderr[-2000:])
            sys.exit(1)
        with h5py.File(os.path.join(workdir, f"statepoint.{batches}.h5")) as sp:
            result = {}
            n = sp["n_realizations"][()]
            glob = sp["global_tallies"][:]
            mean = glob[3][1] / n
            result["leakage"] = (mean, math.sqrt(max(glob[3][2] / n - mean * mean, 0.0) / (n - 1)))
            rows = sp["tallies/tally 6/results"][:].reshape(-1, 2)
            leak_energy = sum(abs(r[0]) for r in rows) / n
            variance = sum(max(r[1] / n - (r[0] / n) ** 2, 0.0) / (n - 1) for r in rows)
            result["leakenergy"] = (leak_energy, math.sqrt(variance))
            result["deposit"] = (energy - leak_energy, math.sqrt(variance))
            for g in range(4):
                r = sp[f"tallies/tally {g + 1}/results"][:].reshape(-1, 2)[0]
                m = r[0] / n
                result[f"group{g}"] = (m, math.sqrt(max(r[1] / n - m * m, 0.0) / (n - 1)))
            return result


def run_keff(composition, density, half, energy, particles, runs, treatment):
    out = subprocess.run([KEFF_CASE, DATA, composition, str(density), str(half), str(energy), str(particles), str(runs), treatment], capture_output=True, text=True)
    if out.returncode != 0:
        print(out.stdout, out.stderr)
        sys.exit(1)
    result = {}
    for line in out.stdout.splitlines():
        name, mean, err = line.split()
        result[name] = (float(mean), float(err))
    return result


def compare(label, nuclides, density, half, energy, treatment="led", omc_particles=50000, omc_batches=20, keff_particles=100000, keff_runs=8):
    composition = ",".join(f"{n}:{a}" for n, a in nuclides)
    ref = run_openmc(nuclides, density, half, energy, omc_particles, omc_batches, treatment)
    got = run_keff(composition, density, half, energy, keff_particles, keff_runs, treatment)
    print(f"\n{label} [electrons: {treatment}]")
    print(f"  {'quantity':10s} {'OpenMC':>26s} {'KEFF':>26s} {'diff/sigma':>11s}")
    worst = 0.0
    for key in ["leakage", "group0", "group1", "group2", "group3", "leakenergy", "deposit"]:
        a, ea = ref[key]
        b, eb = got[key]
        sigma = math.hypot(ea, eb)
        z = (b - a) / sigma if sigma > 0 else 0.0
        worst = max(worst, abs(z))
        print(f"  {key:10s} {a:14.6g} +- {ea:8.2g} {b:14.6g} +- {eb:8.2g} {z:11.2f}")
    return worst


def main():
    cases = [
        ("Water cube, 20 cm half-width, 1 MeV", [("H1", 2.0), ("O16", 1.0)], 1.0, 20.0, 1.0e6),
        ("Water cube, 20 cm half-width, 100 keV", [("H1", 2.0), ("O16", 1.0)], 1.0, 20.0, 1.0e5),
        ("Uranium cube, 0.15 cm half-width, 200 keV (photoelectric, fluorescence)", [("U238", 1.0)], 19.0, 0.15, 2.0e5),
        ("Uranium cube, 5 cm half-width, 10 MeV (pair production, annihilation)", [("U238", 1.0)], 19.0, 5.0, 1.0e7),
        ("Uranium cube, 1 cm half-width, 1 MeV, thick-target bremsstrahlung", [("U238", 1.0)], 19.0, 1.0, 1.0e6, "ttb"),
        ("Uranium cube, 5 cm half-width, 10 MeV, thick-target bremsstrahlung", [("U238", 1.0)], 19.0, 5.0, 1.0e7, "ttb"),
        ("Water cube, 20 cm half-width, 10 MeV, thick-target bremsstrahlung", [("H1", 2.0), ("O16", 1.0)], 1.0, 20.0, 1.0e7, "ttb"),
    ]
    worst = 0.0
    pick = sys.argv[1] if len(sys.argv) > 1 else ""
    for case in cases:
        if pick not in case[0]:
            continue
        worst = max(worst, compare(*case))
    print(f"\nlargest deviation: {worst:.2f} sigma")


main()
