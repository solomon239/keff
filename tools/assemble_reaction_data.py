import json
import re
import sys
from pathlib import Path

cache = Path(sys.argv[1]) / "cache"
out = Path(sys.argv[2])
for name, energies in (("alpha", [0.25 * i for i in range(1, 49)]), ("proton", [0.5 * i for i in range(1, 41)])):
    targets = {}
    for f in sorted(cache.glob(name + "_*.json")):
        key = f.stem[len(name) + 1:]
        targets[key] = json.load(open(f))
    json.dump({"projectile": name, "energy": energies, "targets": targets}, open(out / ("reactions_%s.json" % name), "w"), separators=(",", ":"))
    zs = sorted({re.match(r"[A-Za-z]+", k).group(0) for k in targets})
    print(name, len(targets), "isotopes of", len(zs), "elements")
