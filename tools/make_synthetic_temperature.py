import argparse
import os
import shutil
import sys

import h5py
import numpy as np

KB = 8.617333262e-5
GL_X, GL_W = np.polynomial.legendre.leggauss(6)


def broaden(energy, values, a, e_min, e_cut):
    n = len(energy)
    s_nodes = np.sqrt(energy)
    out = values.copy()
    width = 6.0 / np.sqrt(a)
    targets = np.nonzero((energy >= e_min) & (energy <= e_cut))[0]
    sqa = np.sqrt(a)
    for i in targets:
        u = s_nodes[i]
        lo_s = max(u - width, 0.0)
        hi_s = u + width
        j0 = max(np.searchsorted(s_nodes, lo_s) - 1, 0)
        j1 = min(np.searchsorted(s_nodes, hi_s), n - 1)
        edges = s_nodes[j0 : j1 + 1].copy()
        if len(edges) < 2:
            continue
        pieces = np.maximum(np.ceil(np.diff(edges) * sqa / 0.5).astype(int), 1)
        starts = np.repeat(edges[:-1], pieces)
        stops = np.repeat(edges[1:], pieces)
        frac = np.concatenate([np.arange(p) / p for p in pieces])
        inv = np.repeat(1.0 / pieces, pieces)
        a_s = starts + (stops - starts) * frac
        b_s = a_s + (stops - starts) * inv
        mid = 0.5 * (a_s + b_s)
        half = 0.5 * (b_s - a_s)
        s = mid[:, None] + half[:, None] * GL_X[None, :]
        w = half[:, None] * GL_W[None, :]
        e = s * s
        idx = np.clip(np.searchsorted(energy, e) - 1, 0, n - 2)
        f = (e - energy[idx]) / (energy[idx + 1] - energy[idx])
        f = np.clip(f, 0.0, 1.0)
        kern = np.exp(-a * (u - s) ** 2) - np.exp(-a * (u + s) ** 2)
        wt = (w * s * s * kern).ravel()
        sig = (1.0 - f) * values[:, idx] + f * values[:, idx + 1] if values.ndim == 2 else None
        out[:, i] = (sig.reshape(values.shape[0], -1) * wt[None, :]).sum(axis=1) * sqa / (np.sqrt(np.pi) * u * u)
    return out


def process(src, dst, name, temperatures, e_cut, e_min):
    shutil.copyfile(src, dst)
    with h5py.File(dst, "r+") as f:
        g = f[name]
        base_key = list(g["kTs"].keys())[0]
        base_kt = float(g["kTs"][base_key][()])
        base_t = base_kt / KB
        energy = g["energy"][base_key][()]
        rx_names = [k for k in g["reactions"].keys() if k.startswith("reaction_")]
        arrays = []
        thresholds = []
        for rn in rx_names:
            ds = g["reactions"][rn][base_key]["xs"]
            th = int(ds.attrs["threshold_idx"])
            full = np.zeros(len(energy))
            full[th : th + ds.shape[0]] = ds[()]
            arrays.append(full)
            thresholds.append(th)
        mat = np.array(arrays)
        for t in temperatures:
            if t <= base_t + 1.0:
                continue
            a = (float(g.attrs["atomic_weight_ratio"]) / (KB * (t - base_t)))
            res = broaden(energy, mat, a, e_min, e_cut)
            key = f"{int(round(t))}K"
            g["kTs"].create_dataset(key, data=t * KB)
            g["energy"].create_dataset(key, data=energy)
            for rn, full, th in zip(rx_names, res, thresholds):
                tg = g["reactions"][rn].create_group(key)
                ds = tg.create_dataset("xs", data=full[th:])
                ds.attrs["threshold_idx"] = th
            if "urr" in g and base_key in g["urr"]:
                g["urr"].copy(base_key, key)
            print(name, key, flush=True)


def main():
    p = argparse.ArgumentParser()
    p.add_argument("source_dir")
    p.add_argument("output_dir")
    p.add_argument("--nuclides", nargs="+", required=True)
    p.add_argument("--temperatures", nargs="+", type=float, default=[600.0, 900.0, 1200.0])
    p.add_argument("--cut", type=float, default=3.0e4)
    p.add_argument("--emin", type=float, default=1.0e-4)
    args = p.parse_args()
    neutron = os.path.join(args.output_dir, "neutron")
    os.makedirs(neutron, exist_ok=True)
    for n in args.nuclides:
        process(os.path.join(args.source_dir, "neutron", n + ".h5"), os.path.join(neutron, n + ".h5"), n, args.temperatures, args.cut, args.emin)


if __name__ == "__main__":
    sys.exit(main())
