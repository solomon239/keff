import sys

import h5py
import numpy as np


def copy_attrs(src, dst):
    for key, value in src.attrs.items():
        dst.attrs[key] = value


def copy_group(src, dst):
    copy_attrs(src, dst)
    for name, item in src.items():
        if isinstance(item, h5py.Group):
            copy_group(item, dst.create_group(name))
        else:
            data = item[()]
            if item.dtype == np.bool_:
                data = np.asarray(data, dtype=np.uint8)
            ds = dst.create_dataset(name, data=data)
            copy_attrs(item, ds)


def main():
    source, target = sys.argv[1], sys.argv[2]
    with h5py.File(source, "r") as src, h5py.File(target, "w", libver="earliest") as dst:
        copy_group(src, dst)


main()
