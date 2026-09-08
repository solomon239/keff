import sys

import h5py
import numpy as np


def tabulated(group, name, x, y):
    data = np.array([x, y], dtype=float)
    ds = group.create_dataset(name, data=data)
    ds.attrs["type"] = np.bytes_("Tabulated1D")
    ds.attrs["breakpoints"] = np.array([len(x)], dtype=np.int32)
    ds.attrs["interpolation"] = np.array([2], dtype=np.int32)
    return ds


def main():
    target = sys.argv[1]
    kt = 0.02585
    with h5py.File(target, "w", libver="earliest") as f:
        f.attrs["filetype"] = np.bytes_("data_thermal")
        f.attrs["version"] = np.array([3, 0], dtype=np.int32)
        g = f.create_group("c_Synthetic")
        g.attrs["atomic_weight_ratio"] = 0.999167
        g.attrs["energy_max"] = 5.0
        g.attrs["nuclides"] = np.array([b"H1"], dtype="S2")
        g.create_group("kTs").create_dataset("300K", data=kt)
        t = g.create_group("300K")

        elastic = t.create_group("elastic")
        xs = elastic.create_group("xs")
        xs.attrs["type"] = np.bytes_("Sum")
        xs.attrs["n"] = np.int32(2)
        coherent = xs.create_dataset("func_1", data=np.array([[0.01, 0.05, 0.2], [1.0, 3.0, 4.0]]))
        coherent.attrs["type"] = np.bytes_("CoherentElastic")
        incoherent = xs.create_dataset("func_2", data=np.array([20.0, 5.0]))
        incoherent.attrs["type"] = np.bytes_("IncoherentElastic")
        dist = elastic.create_group("distribution")
        dist.attrs["type"] = np.bytes_("mixed_elastic")
        inc = dist.create_group("incoherent")
        inc.attrs["type"] = np.bytes_("incoherent_elastic")
        inc.create_dataset("debye_waller", data=5.0)

        inelastic = t.create_group("inelastic")
        tabulated(inelastic, "xs", [1.0e-5, 5.0], [10.0, 10.0])
        d = inelastic.create_group("distribution")
        d.attrs["type"] = np.bytes_("incoherent_inelastic")
        grid = np.array([0.01, 1.0, 5.0])
        e = d.create_dataset("energy", data=grid)
        e.attrs["interpolation"] = np.array([3, 2], dtype=np.int32)
        columns = []
        mu_columns = []
        offsets = []
        mu_offset = 0
        mus = [-0.8, -0.2, 0.4, 0.9]
        for el in grid:
            offsets.append(len(columns))
            for point in range(2):
                columns.append([point * el, 1.0 / el, float(point), 1.0, float(mu_offset)])
                for k, m in enumerate(mus):
                    mu_columns.append([m, 0.25, 0.25 * (k + 1)])
                mu_offset += len(mus)
        eo = d.create_dataset("energy_out", data=np.array(columns).T)
        eo.attrs["offsets"] = np.array(offsets, dtype=np.int32)
        eo.attrs["interpolation"] = np.array([2, 2, 2], dtype=np.int32)
        eo.attrs["n_discrete_lines"] = np.array([0, 0, 0], dtype=np.int32)
        d.create_dataset("mu", data=np.array(mu_columns).T)


main()
