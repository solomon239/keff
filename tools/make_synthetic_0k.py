import argparse
import importlib.metadata as im
import os
import sys

import h5py
import numpy as np

_version = im.version
im.version = lambda name: "0.0" if name == "openmc" else _version(name)


def main():
    p = argparse.ArgumentParser()
    p.add_argument("nuclide_file")
    p.add_argument("nuclide")
    p.add_argument("multipole_file")
    p.add_argument("--openmc-source", default=os.environ.get("OPENMC_SRC", "/tmp/openmc"))
    p.add_argument("--temperature", type=float, default=0.01)
    p.add_argument("--spacing", type=float, default=2.0e-4)
    p.add_argument("--emin", type=float, default=1.0e-5)
    p.add_argument("--emax", type=float, default=2.0e4)
    args = p.parse_args()
    sys.path.insert(0, args.openmc_source)
    from openmc.data import WindowedMultipole

    wmp = WindowedMultipole.from_hdf5(args.multipole_file)
    n = int(np.ceil(np.log(args.emax / args.emin) / args.spacing)) + 1
    energy = args.emin * np.exp(args.spacing * np.arange(n))
    energy[-1] = min(energy[-1], args.emax * (1 - 1e-9))
    elastic = np.zeros(n)
    for start in range(0, n, 20000):
        block = energy[start : start + 20000]
        elastic[start : start + 20000] = wmp(block, args.temperature)[0]
    with h5py.File(args.nuclide_file, "r+") as f:
        g = f[args.nuclide]
        for path in ("energy/0K", "reactions/reaction_002/0K"):
            if path in g:
                del g[path]
        g["energy"].create_dataset("0K", data=energy)
        tg = g["reactions/reaction_002"].create_group("0K")
        ds = tg.create_dataset("xs", data=elastic)
        ds.attrs["threshold_idx"] = 0
    print(args.nuclide, "0K proxy", n, "points, elastic max", elastic.max())


if __name__ == "__main__":
    main()
