import math
import os
import subprocess
import sys
import tempfile

import h5py

OPENMC = os.environ.get("OPENMC_EXE", "/tmp/openmc/build/bin/openmc")
TIME_CASE = os.environ.get("KEFF_TIME_CASE", os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "build", "time_case"))
DATA = os.environ.get("KEFF_TEST_DATA", "/tmp/nd/v71/h5_files")


def openmc_run(components, density, half, table, energy, particle, t_end, bins, pulse_end, particles, batches):
    with tempfile.TemporaryDirectory() as d:
        nuc = "".join(f'    <nuclide name="{n}" ao="{v}"/>\n' for n, v in components)
        sab = f'    <sab name="{table}"/>\n' if table != "none" else ""
        open(os.path.join(d, "materials.xml"), "w").write(
            f'<?xml version="1.0"?>\n<materials>\n  <material id="1">\n    <density value="{density}" units="atom/b-cm"/>\n{nuc}{sab}  </material>\n</materials>\n'
        )
        planes = [("x-plane", -half), ("x-plane", half), ("y-plane", -half), ("y-plane", half), ("z-plane", -half), ("z-plane", half)]
        surf = "".join(f'  <surface id="{i + 1}" type="{t}" coeffs="{v}" boundary="vacuum"/>\n' for i, (t, v) in enumerate(planes))
        open(os.path.join(d, "geometry.xml"), "w").write(
            f'<?xml version="1.0"?>\n<geometry>\n  <cell id="1" material="1" region="1 -2 3 -4 5 -6"/>\n{surf}</geometry>\n'
        )
        open(os.path.join(d, "settings.xml"), "w").write(
            f'<?xml version="1.0"?>\n<settings>\n  <run_mode>fixed source</run_mode>\n  <particles>{particles}</particles>\n  <batches>{batches}</batches>\n'
            f'  <photon_transport>{"true" if particle == "photon" else "false"}</photon_transport>\n  <electron_treatment>led</electron_treatment>\n'
            f'  <source particle="{particle}" strength="1.0">\n    <space type="point">\n      <parameters>0 0 0</parameters>\n    </space>\n'
            f'    <energy type="discrete">\n      <parameters>{energy} 1.0</parameters>\n    </energy>\n'
            f'    <time type="uniform">\n      <parameters>0 {pulse_end}</parameters>\n    </time>\n  </source>\n</settings>\n'
        )
        edges = " ".join(f"{t_end * k / bins:.10g}" for k in range(bins + 1))
        tallies = f'  <filter id="1" type="time">\n    <bins>{edges}</bins>\n  </filter>\n'
        tallies += '  <filter id="2" type="cell">\n    <bins>1</bins>\n  </filter>\n'
        tallies += f'  <filter id="3" type="particle">\n    <bins>{particle}</bins>\n  </filter>\n'
        tallies += '  <filter id="4" type="energy">\n    <bins>0 0.4</bins>\n  </filter>\n'
        tallies += '  <tally id="1">\n    <filters>2 1 3</filters>\n    <scores>flux</scores>\n  </tally>\n'
        tallies += '  <tally id="2">\n    <filters>2 1 3 4</filters>\n    <scores>flux</scores>\n  </tally>\n'
        open(os.path.join(d, "tallies.xml"), "w").write(f'<?xml version="1.0"?>\n<tallies>\n{tallies}</tallies>\n')
        env = dict(os.environ)
        env["OPENMC_CROSS_SECTIONS"] = os.path.join(DATA, "cross_sections.xml")
        proc = subprocess.run([OPENMC], cwd=d, env=env, capture_output=True, text=True)
        if proc.returncode != 0:
            print(proc.stdout[-2000:], proc.stderr[-2000:])
            sys.exit(1)
        out = {"all": [], "thermal": []}
        with h5py.File(os.path.join(d, f"statepoint.{batches}.h5")) as sp:
            n = sp["n_realizations"][()]
            for name, tid in (("all", 1), ("thermal", 2)):
                r = sp[f"tallies/tally {tid}/results"][:].reshape(bins, 2)
                for k in range(bins):
                    m = r[k][0] / n
                    out[name].append((m, math.sqrt(max(r[k][1] / n - m * m, 0.0) / (n - 1))))
        return out


def keff_run(components, density, half, table, energy, particle, t_end, bins, pulse_end, particles, runs):
    composition = ",".join(f"{n}:{v}" for n, v in components)
    cmd = [TIME_CASE, DATA, composition, str(density), str(half), table, str(energy), str(particles), str(runs), str(t_end), str(bins), str(pulse_end), particle]
    out = subprocess.run(cmd, capture_output=True, text=True)
    if out.returncode != 0:
        print(out.stdout, out.stderr)
        sys.exit(1)
    res = {"all": [], "thermal": []}
    for line in out.stdout.splitlines():
        name, k, m, e = line.split()
        res[name].append((float(m), float(e)))
    return res


def compare(label, components, density, half, table, energy, particle, t_end, bins, pulse_end, omc_particles=20000, omc_batches=20, keff_particles=20000, keff_runs=20):
    ref = openmc_run(components, density, half, table, energy, particle, t_end, bins, pulse_end, omc_particles, omc_batches)
    got = keff_run(components, density, half, table, energy, particle, t_end, bins, pulse_end, keff_particles, keff_runs)
    print(f"\n{label}")
    worst = 0.0
    for name in ("all", "thermal"):
        print(f"  {name} flux per time bin (track length per source particle, cm)")
        print(f"  {'bin':>4s} {'OpenMC':>22s} {'KEFF':>22s} {'diff/sigma':>11s}")
        for k in range(bins):
            a, ea = ref[name][k]
            b, eb = got[name][k]
            sigma = math.hypot(ea, eb)
            z = (b - a) / sigma if sigma > 0 else 0.0
            if a > 0 or b > 0:
                worst = max(worst, abs(z))
            print(f"  {k:4d} {a:12.5g} +- {ea:7.2g} {b:12.5g} +- {eb:7.2g} {z:11.2f}")
    print(f"  largest deviation {worst:.2f} sigma")
    return worst


def main():
    water = [("H1", 0.0668), ("O16", 0.0334)]
    cases = [
        ("Water cube, 15 cm half-width, bound hydrogen, 1 MeV neutron pulse", water, 0.1002, 15.0, "c_H_in_H2O", 1.0e6, "neutron", 4.0e-4, 20, 1.0e-9),
        ("Water cube, 15 cm half-width, free-gas hydrogen, 1 MeV neutron pulse", water, 0.1002, 15.0, "none", 1.0e6, "neutron", 4.0e-4, 20, 1.0e-9),
        ("Water cube, 20 cm half-width, 1 MeV photon pulse", water, 0.1002, 20.0, "none", 1.0e6, "photon", 4.0e-9, 20, 1.0e-12),
    ]
    fuel = [("H1", 0.0668), ("O16", 0.0334), ("U235", 0.00004)]
    heavy = {"omc_particles": 10000, "omc_batches": 40, "keff_particles": 10000, "keff_runs": 40}
    multiplying = [
        ("Subcritical U235-water cube (k about 0.8), 1 MeV neutron pulse, prompt die-away over 2 ms", fuel, 0.10024, 20.0, "c_H_in_H2O", 1.0e6, "neutron", 2.0e-3, 20, 1.0e-9, {}),
        ("Subcritical U235-water cube (k about 0.8), 1 MeV neutron pulse, delayed-neutron tail over 5 s", fuel, 0.10024, 20.0, "c_H_in_H2O", 1.0e6, "neutron", 5.0, 10, 1.0e-9, heavy),
    ]
    pick = sys.argv[1] if len(sys.argv) > 1 else ""
    worst = 0.0
    for c in cases:
        if pick in c[0]:
            worst = max(worst, compare(*c))
    for c in multiplying:
        if pick in c[0]:
            worst = max(worst, compare(*c[:-1], **c[-1]))
    print(f"\nlargest deviation over all cases: {worst:.2f} sigma")


main()
