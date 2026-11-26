import base64
import json
import struct
import sys


def load(path):
    with open(path) as handle:
        return json.load(handle)


def array(text):
    raw = base64.b64decode(text)
    return struct.unpack("<%dd" % (len(raw) // 8), raw)


def tally(results, name, particle=None):
    for t in results["tallies"]:
        if t["name"] == name and (particle is None or t["particle"] == particle):
            return t
    raise KeyError(name)


def fields(t):
    return array(t["mean"]), array(t["stdev"])


def voxel_index(t, point):
    n = (t["nx"], t["ny"], t["nz"])
    idx = []
    for axis in range(3):
        span = t["hi"][axis] - t["lo"][axis]
        i = int((point[axis] - t["lo"][axis]) / span * n[axis])
        idx.append(min(max(i, 0), n[axis] - 1))
    return (idx[0] * n[1] + idx[1]) * n[2] + idx[2]


def layer_size(t):
    slots = t["ne"] + 1 if t["ne"] > 1 else 1
    return t["nx"] * t["ny"] * t["nz"] * slots


def value_at(t, point, layer=0, slot=0):
    mean, sd = fields(t)
    voxels = t["nx"] * t["ny"] * t["nz"]
    base = layer * layer_size(t) + slot * voxels
    i = base + voxel_index(t, point)
    return mean[i], sd[i]


def integral(t, layer=0, slot=0):
    mean, sd = fields(t)
    voxels = t["nx"] * t["ny"] * t["nz"]
    base = layer * layer_size(t) + slot * voxels
    volume = 1.0
    for axis in range(3):
        volume *= (t["hi"][axis] - t["lo"][axis]) / (t["nx"], t["ny"], t["nz"])[axis]
    total = sum(mean[base:base + voxels]) * volume
    var = sum(s * s for s in sd[base:base + voxels]) * volume * volume
    return total, var ** 0.5


if __name__ == "__main__":
    r = load(sys.argv[1])
    for t in r["tallies"]:
        print(t["name"], t["particle"], t["nx"], t["ny"], t["nz"], t["nt"], integral(t))
