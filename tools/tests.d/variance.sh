set -u
build="${BUILD_DIR:-build}"
if [ -x "$build/ui_variance" ]; then xvfb-run -a -s "-screen 0 1700x1000x24" "$build/ui_variance" /tmp/variance_test_setup 2>&1 | grep -E "FAIL|VARIANCE UI"; fi
if [ -z "${DATA71:-}" ] || [ ! -d "$DATA71" ]; then echo "VARIANCE transport regression skipped (no data)"; exit 0; fi
here="$(cd "$(dirname "$0")/.." && pwd)"
jeff="${DATAJEFF:-/tmp/nd/jeff/h5_files}"
wmp="${DATAWMP:-/tmp/wmpdata}"
synth=""
if [ -d "$jeff" ]; then
  synth="$build/variance_synth"
  rm -rf "$synth"; mkdir -p "$synth/neutron"
  for f in "$DATA71"/neutron/*.h5; do b="$(basename "$f")"; case "$b" in H1.h5|O16.h5|U235.h5|U238.h5|c_H_in_H2O.h5) ;; *) ln -sf "$f" "$synth/neutron/$b" ;; esac; done
  ln -sfn "$DATA71/photon" "$synth/photon"; cp "$DATA71/cross_sections.xml" "$synth/cross_sections.xml"
  python3 -I "$here/make_synthetic_temperature.py" "$DATA71" "$synth" --nuclides H1 O16 U235 U238 --temperatures 600 --cut 1000 >/dev/null
  cp "$jeff/c_H_in_H2O.h5" "$synth/neutron/c_H_in_H2O.h5"
  if [ ! -f "$wmp/092238.h5" ]; then mkdir -p "$wmp"; curl -sS -m 120 -L -o "$wmp/092238.h5" https://media.githubusercontent.com/media/mit-crpg/WMP_Library/master/WMP_Library/092238.h5 || true; fi
  if [ -f "$wmp/092238.h5" ] && [ "$(stat -c %s "$wmp/092238.h5")" -gt 100000 ]; then python3 "$here/make_synthetic_0k.py" "$synth/neutron/U238.h5" U238 "$wmp/092238.h5" >/dev/null 2>&1 || true; fi
fi
python3 -I - "$build/variance_case" "$DATA71" "$synth" <<'PY'
import math, subprocess, sys
exe, data, synth = sys.argv[1], sys.argv[2], sys.argv[3]
def run(kind, _data=None, **kw):
    out = subprocess.run([exe, _data or data, kind] + [f"{k}={v}" for k, v in kw.items()], capture_output=True, text=True).stdout
    r = {"axis": []}
    for line in out.splitlines():
        p = line.split()
        if not p: continue
        if p[0] == "kcombined": r["k"] = (float(p[1]), float(p[2]))
        if p[0] == "axis": r["axis"].append((float(p[2]), float(p[3])))
        if p[0] == "tally": r["cur"] = " ".join(p[1:-3])
        if p[0] == "tallysum": r.setdefault("sum", {})[r["cur"]] = float(p[1])
        if p[0] == "warning": r.setdefault("warn", []).append(line)
        if p[0] in ("model", "run"): r["err"] = line
    return r
fail = 0
base = dict(composition="H1:0.0668,O16:0.0334,U235:0.00012", density=0.10052, radius=35, thermal="c_H_in_H2O", particles=4000, batches=60, inactive=15)
a = run("k", **base, seed=1)["k"]
b = run("k", **base, seed=2, survival=1)["k"]
s = abs(a[0] - b[0]) / math.hypot(a[1], b[1])
print(f"survival biasing k {b[0]:.5f} vs analog {a[0]:.5f}: {s:.2f} sigma")
if s > 3.5: print("FAIL survival biasing changes k"); fail = 1
slab = dict(composition="H1:0.0668,O16:0.0334", density=0.1002, thickness=50, particles=4000, batches=20, resolution=8)
a = run("slab", **slab, seed=1)["axis"]
b = run("slab", **slab, seed=2, survival=1, ww=1, wwnz=20)["axis"]
worst = 0
for (m1, e1), (m2, e2) in list(zip(a, b))[:5]:
    worst = max(worst, abs(m1 - m2) / math.hypot(e1, e2))
print(f"weight windows + survival slab flux, worst of 5 bins: {worst:.2f} sigma")
if worst > 4.0: print("FAIL weight windows change the flux"); fail = 1
c = run("slab", **slab, seed=3, angle="iso", sourcebias=1, biasfraction=0.7, sourcex=0.0, sourcey=0.0)["axis"]
d = run("slab", **slab, seed=4, angle="iso", sourcex=0.0, sourcey=0.0)["axis"]
worst = max(abs(m1 - m2) / math.hypot(e1, e2) for (m1, e1), (m2, e2) in list(zip(c, d))[:3])
print(f"source biasing slab flux, worst of 3 bins: {worst:.2f} sigma")
if worst > 4.0: print("FAIL source biasing changes the flux"); fail = 1
ww = dict(slab, ww=1, wwnz=20, wwlower=",".join(f"{0.3 * math.exp(-(2.5 * (i + 0.5)) / 6.0):.6g}" for i in range(20)))
e = run("slab", **ww, seed=5)["axis"]
f = run("slab", **ww, seed=6, wwckptsurf=1)["axis"]
worst = max(abs(m1 - m2) / math.hypot(e1, e2) for (m1, e1), (m2, e2) in list(zip(a, e))[:5])
worst2 = max(abs(m1 - m2) / math.hypot(e1, e2) for (m1, e1), (m2, e2) in list(zip(a, f))[:5])
print(f"fixed weight windows vs analog: collision checkpoint {worst:.2f} sigma, with surface checkpoint {worst2:.2f} sigma")
if worst > 4.0 or worst2 > 4.0: print("FAIL fixed-bound weight windows change the flux"); fail = 1
ph = run("slab", **slab, seed=8, photons=1)
n0 = run("slab", **slab, seed=8)
if ph.get("sum", {}).get("photon flux", 0.0) <= 0.0 or ph["sum"].get("photon heating", 0.0) <= 0.0:
    print("FAIL neutron-induced photons produce no photon flux or heating"); fail = 1
else:
    print(f"neutron-induced photons: photon flux sum {ph['sum']['photon flux']:.4g}, photon heating sum {ph['sum']['photon heating']:.4g}")
worst = max(abs(m1 - m2) / math.hypot(e1, e2) for (m1, e1), (m2, e2) in list(zip(n0["axis"], ph["axis"]))[:5])
if worst > 4.0: print("FAIL photon production changes the neutron flux"); fail = 1
if synth:
    tb = dict(composition="H1:0.0668,O16:0.0334,U235:0.00012", density=0.10052, radius=35, thermal="c_H_in_H2O", particles=3000, batches=40, inactive=10, seed=3)
    n600 = run("k", synth, **tb, temp=624, tempmethod="nearest", temptol=30)
    i600 = run("k", synth, **tb, temp=624, tempmethod="interpolation", temptol=30)
    print(f"nearest 624 K k {n600['k'][0]:.5f}, interpolation 624 K k {i600['k'][0]:.5f}")
    sg = abs(n600["k"][0] - i600["k"][0]) / math.hypot(n600["k"][1], i600["k"][1])
    print(f"nearest vs interpolation at 624 K: {sg:.2f} sigma")
    if sg > 4: print("FAIL interpolation at a library temperature differs from nearest"); fail = 1
    k450 = run("k", synth, **tb, temp=450, tempmethod="interpolation")
    k294 = run("k", synth, **tb, temp=294, tempmethod="interpolation")
    print(f"k at 294 K {k294['k'][0]:.5f}, 450 K {k450['k'][0]:.5f}, 624 K {i600['k'][0]:.5f}")
    if not (k294["k"][0] > k450["k"][0] > i600["k"][0]): print("FAIL k is not monotonic in temperature"); fail = 1
    lt = dict(tb, composition="H1:0.045,O16:0.0335,U235:0.0007,U238:0.0158", density=0.0950, radius=40, seed=4)
    d0 = run("k", synth, **lt, temp=600, tempmethod="nearest", temptol=30)
    d1 = run("k", synth, **lt, temp=600, tempmethod="nearest", temptol=30, dbrc=1, dbrcnuclides="U238")
    if "err" in d1:
        print("DBRC regression skipped (no 0 K data):", d1["err"])
    else:
        print(f"DBRC off k {d0['k'][0]:.5f}, on k {d1['k'][0]:.5f}")
        if d0["k"] == d1["k"]: print("FAIL DBRC does not change the run"); fail = 1
print("VARIANCE TRANSPORT PASSED" if not fail else "VARIANCE TRANSPORT FAILED")
sys.exit(fail)
PY
