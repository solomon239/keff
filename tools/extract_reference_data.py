import ast
import json
import re
import sys
from collections import Counter
from pathlib import Path

openmc_root = Path(sys.argv[1])
out_dir = Path(sys.argv[2])
out_dir.mkdir(parents=True, exist_ok=True)
data_dir = openmc_root / "openmc" / "data"

source = (data_dir / "data.py").read_text()
match = re.search(r"^NATURAL_ABUNDANCE\s*=\s*(\{.*?\n\})", source, re.S | re.M)
abundance = ast.literal_eval(match.group(1))
(out_dir / "natural_abundances.json").write_text(json.dumps(abundance, indent=1))

masses = {}
elements = {}
with open(data_dir / "mass_1.mas20.txt") as handle:
    for line in handle.readlines()[36:]:
        try:
            symbol = line[20:22].strip()
            mass_number = int(line[16:19])
            atomic_number = int(line[11:14])
            mass = float(line[106:109]) + 1e-6 * float(line[110:116] + "." + line[117:123])
        except ValueError:
            continue
        masses[f"{symbol}{mass_number}"] = mass
        if symbol and symbol != "n":
            elements[symbol] = atomic_number
(out_dir / "atomic_masses.json").write_text(json.dumps(masses))
(out_dir / "elements.json").write_text(json.dumps(elements))

library = json.loads((data_dir / "material_libraries" / "pnnl_v2.json").read_text())
raw = library["materials"]
prefix_count = Counter(name.split(",")[0].strip() for name in raw if "," in name)
presets = []
for name, entry in sorted(raw.items()):
    head = name.split(",")[0].strip()
    category = head if "," in name and prefix_count[head] >= 3 else "Compounds and Mixtures"
    presets.append(
        {
            "name": name,
            "category": category,
            "density": entry["density"],
            "elements": entry.get("elements", {}),
            "nuclides": entry.get("nuclides", {}),
        }
    )
(out_dir / "material_presets.json").write_text(json.dumps(presets, indent=1))

half_lives = json.loads((data_dir / "half_life.json").read_text())
(out_dir / "half_life.json").write_text(json.dumps(half_lives))

import shutil

(out_dir / "icrp116").mkdir(exist_ok=True)
for name in ("neutrons.txt", "photons.txt"):
    shutil.copyfile(data_dir / "dose" / "icrp116" / name, out_dir / "icrp116" / name)

print(len(abundance), len(masses), len(elements), len(presets), len(half_lives))
