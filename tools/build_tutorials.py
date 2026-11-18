import json
import math
import os
import re
import sys
import xml.etree.ElementTree as ET

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import tutorial_results

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
REPO = os.path.abspath(os.path.join(ROOT, ".."))
TEMPLATES = os.path.join(ROOT, "tutorials", "templates")
EXPECTED = os.path.join(ROOT, "tutorials", "expected")
SOLUTIONS = os.path.join(ROOT, "tutorials", "solutions")
OUT = os.path.join(ROOT, "resources", "data", "tutorials")
DOCS = os.path.join(REPO, "docs", "tutorials")
ORDER = ["smr", "critical", "shield", "decay", "rutherford"]
PLACEHOLDER = re.compile(r"\{\{\s*([A-Za-z0-9_.]+)\s*(?:\|\s*([^}]+?))?\s*\}\}")


def lookup(values, path):
    cur = values
    for part in path.split("."):
        if isinstance(cur, list):
            cur = cur[int(part)]
        else:
            cur = cur[part]
    return cur


def fill(text, values, where):
    def sub(match):
        try:
            value = lookup(values, match.group(1))
        except (KeyError, IndexError, ValueError):
            raise SystemExit("%s: no expected value for {{%s}}" % (where, match.group(1)))
        spec = match.group(2)
        return format(value, spec) if spec else str(value)

    return PLACEHOLDER.sub(sub, text)


def render_value(obj, values, where):
    if isinstance(obj, str):
        whole = PLACEHOLDER.fullmatch(obj.strip())
        if whole and not whole.group(2):
            try:
                value = lookup(values, whole.group(1))
            except (KeyError, IndexError, ValueError):
                raise SystemExit("%s: no expected value for {{%s}}" % (where, whole.group(1)))
            if isinstance(value, (int, float)):
                return value
        return fill(obj, values, where)
    if isinstance(obj, list):
        return [render_value(v, values, where) for v in obj]
    if isinstance(obj, dict):
        return {k: render_value(v, values, where) for k, v in obj.items()}
    return obj


def load_json(path):
    with open(path) as f:
        return json.load(f)


def count_bodies(bodies, counter):
    for b in bodies:
        counter[b["name"]] = counter.get(b["name"], 0) + 1
        count_bodies(b.get("children", []), counter)
    return counter


def derive_smr(summary_path, kfs_path, openmc_path):
    summary = load_json(summary_path)
    project = load_json(kfs_path)
    counts = count_bodies(project["bodies"], {})
    steps = summary["steps"]
    k = [s["k"] for s in steps]
    sigma = [s["sigma"] for s in steps]
    t0 = project["settings"]["t_start"]
    t1 = project["settings"]["t_end"]
    delta = 0.0
    for b in project["bodies"]:
        for m in b.get("motions", []):
            delta = max(delta, abs(m["delta"][2]))
    rod_cm = [delta * (s["time"] - t0) / (t1 - t0) for s in steps]
    crit = None
    for i in range(len(k) - 1):
        if k[i] < 1.0 <= k[i + 1]:
            crit = rod_cm[i] + (1.0 - k[i]) / (k[i + 1] - k[i]) * (rod_cm[i + 1] - rod_cm[i])
            break
    if crit is None:
        raise SystemExit("the SMR curve does not cross k = 1")
    out = {
        "k": k,
        "sigma": sigma,
        "rod_cm": rod_cm,
        "crit_cm": crit,
        "fuel_pins": counts["Fuel pin"],
        "rods": counts["Rod"],
        "seconds": summary["seconds"],
        "minutes_run": max(1, round(summary["seconds"] / 60.0)),
        "histories_m": summary["histories"] / 1e6,
        "openmc": [],
    }
    if openmc_path and os.path.exists(openmc_path) and os.path.getsize(openmc_path) > 0:
        cmp = load_json(openmc_path)
        out["openmc"] = cmp
        parts = ["with the rods withdrawn by %.0f cm KEFF gave k = %.4f and OpenMC %.4f, a difference of %+.1f sigma" % (rod_cm[c["step"]], c["keff"][0], c["openmc"][0], c["sigma"]) for c in cmp]
        out["openmc_summary"] = "; ".join(parts) + "."
        out["openmc_max_sigma"] = max(abs(c["sigma"]) for c in cmp)
    else:
        out["openmc_summary"] = "not done for this model, so the k values above are not checked against another code. The same KEFF engine agreed with OpenMC within statistics on a bare and a reflected uranium sphere."
        out["openmc_max_sigma"] = float("nan")
    return out


def optional(path):
    return load_json(path) if os.path.exists(path) else None


def derive_critical(d):
    bare = load_json(os.path.join(d, "critical_bare_summary.json"))
    low = load_json(os.path.join(d, "critical_R8.5_summary.json"))
    high = load_json(os.path.join(d, "critical_R9.0_summary.json"))
    k, sigma = bare["kCombined"]
    estimators = [bare["kCollision"], bare["kAbsorption"], bare["kTracklength"]]
    spread = max(abs(a[0] - b[0]) / math.hypot(a[1], b[1]) for a in estimators for b in estimators)
    entropy = bare["entropy"]
    inactive = bare["inactive"]
    active_mean = sum(entropy[inactive:]) / len(entropy[inactive:])
    spread_active = math.sqrt(sum((e - active_mean) ** 2 for e in entropy[inactive:]) / len(entropy[inactive:]))
    settled = next(i + 1 for i, e in enumerate(entropy) if abs(e - active_mean) < 3 * spread_active)
    r_low, r_high = 8.5, 9.0
    slope = (high["kCombined"][0] - low["kCombined"][0]) / (r_high - r_low)
    r_crit = r_low + (1.0 - low["kCombined"][0]) / slope
    out = {
        "k": k,
        "sigma": sigma,
        "sigma_pcm": sigma * 1e5,
        "k_col": bare["kCollision"][0],
        "k_abs": bare["kAbsorption"][0],
        "k_trk": bare["kTracklength"][0],
        "est_spread_sigma": spread,
        "entropy_first": entropy[0],
        "entropy_settled": settled,
        "margin": inactive / settled,
        "entropy_active": active_mean,
        "k_low": low["kCombined"][0],
        "sigma_low": low["kCombined"][1],
        "k_high": high["kCombined"][0],
        "sigma_high": high["kCombined"][1],
        "slope": slope,
        "r_crit": r_crit,
        "diff_ref_pcm": (k - 1.0) * 1e5,
        "seconds": bare["seconds"],
    }
    bo = optional(os.path.join(d, "critical_bare_openmc.json"))
    rs = optional(os.path.join(d, "critical_reflected_summary.json"))
    ro = optional(os.path.join(d, "critical_reflected_openmc.json"))
    if not (bo and rs and ro):
        raise SystemExit("critical needs the OpenMC comparisons and the reflected summary")
    out["openmc_k"], out["openmc_sigma"] = bo[0]["openmc"]
    out["openmc_diff_sigma"] = bo[0]["sigma"]
    out["openmc_diff_pcm"] = bo[0]["difference_pcm"]
    out["refl_k"], out["refl_sigma"] = ro[0]["keff"]
    out["refl_openmc_k"], out["refl_openmc_sigma"] = ro[0]["openmc"]
    out["refl_diff_sigma"] = ro[0]["sigma"]
    out["openmc_summary"] = "for the bare sphere KEFF minus OpenMC is %+.1f sigma (%+.0f pcm), for the beryllium-reflected sphere %+.2f sigma (%+.0f pcm)." % (bo[0]["sigma"], bo[0]["difference_pcm"], ro[0]["sigma"], ro[0]["difference_pcm"])
    return out


def chain_nuclide(name):
    path = os.path.join(ROOT, "resources", "data", "p3", "decay_chain.xml")
    for node in ET.parse(path).getroot().iter("nuclide"):
        if node.get("name") == name:
            branches = {d.get("target"): float(d.get("branching_ratio")) for d in node.iter("decay")}
            return float(node.get("half_life")), branches
    raise SystemExit("%s is not in the chain file" % name)


def layer_series(files, name):
    runs = []
    for path in files:
        t = tutorial_results.tally(tutorial_results.load(path), name)
        runs.append([tutorial_results.integral(t, layer=i)[0] for i in range(t["nt"])])
    n = len(runs)
    series = []
    for i in range(len(runs[0])):
        column = [r[i] for r in runs]
        mean = sum(column) / n
        var = sum((c - mean) ** 2 for c in column) / (n - 1) / n
        series.append((mean, var))
    return series


def derive_decay(d):
    files = [os.path.join(d, "decay_seed%d.kfr" % i) for i in range(1, 6)]
    results = tutorial_results.load(files[0])
    half_mo, branches = chain_nuclide("Mo99")
    half_tc, _ = chain_nuclide("Tc99_m1")
    branch = branches["Tc99_m1"]
    l1 = math.log(2.0) / half_mo
    l2 = math.log(2.0) / half_tc
    t_lo = tutorial_results.tally(results, "Mo-99 window")["time_lo"]
    t_hi = tutorial_results.tally(results, "Mo-99 window")["time_hi"]
    n = tutorial_results.tally(results, "Mo-99 window")["nt"]
    dt = (t_hi - t_lo) / n

    def mean_mo(a, b):
        return (math.exp(-l1 * a) - math.exp(-l1 * b)) / (l1 * (b - a))

    def mean_tc(a, b):
        def prim(t):
            return -math.exp(-l1 * t) / l1 + math.exp(-l2 * t) / l2

        return branch * l1 / (l2 - l1) * (prim(b) - prim(a)) / (b - a)

    centres = [t_lo + (i + 0.5) * dt for i in range(n)]
    mo = layer_series(files, "Mo-99 window")
    tc = layer_series(files, "Tc-99m window")
    xs = centres
    ys = [math.log(v) for v, _ in mo]
    ws = [(v / math.sqrt(var)) ** 2 for v, var in mo]
    sw = sum(ws)
    mx = sum(w * x for w, x in zip(ws, xs)) / sw
    my = sum(w * y for w, y in zip(ws, ys)) / sw
    sxx = sum(w * (x - mx) ** 2 for w, x in zip(ws, xs))
    slope = sum(w * (x - mx) * (y - my) for w, x, y in zip(ws, xs, ys)) / sxx
    slope_sigma = 1.0 / math.sqrt(sxx)
    half_fit = math.log(2.0) / -slope
    half_fit_sigma = half_fit * slope_sigma / -slope
    ana_tc = [mean_tc(t_lo + i * dt, t_lo + (i + 1) * dt) for i in range(n)]
    ana_mo = [mean_mo(t_lo + i * dt, t_lo + (i + 1) * dt) for i in range(n)]
    num = sum(v * a / var for (v, var), a in zip(tc, ana_tc))
    den = sum(a * a / var for (_, var), a in zip(tc, ana_tc))
    scale = num / den
    chi2 = sum(((v - scale * a) ** 2) / var for (v, var), a in zip(tc, ana_tc))
    saa = sum(a * a / var for (_, var), a in zip(tc, ana_tc))
    sbb = sum(b * b / var for (_, var), b in zip(tc, ana_mo))
    sab = sum(a * b / var for (_, var), a, b in zip(tc, ana_tc, ana_mo))
    sya = sum(v * a / var for (v, var), a in zip(tc, ana_tc))
    syb = sum(v * b / var for (v, var), b in zip(tc, ana_mo))
    det = saa * sbb - sab * sab
    comp_a = (sya * sbb - syb * sab) / det
    comp_b = (syb * saa - sya * sab) / det
    chi2_two = sum(((v - comp_a * a - comp_b * b) ** 2) / var for (v, var), a, b in zip(tc, ana_tc, ana_mo))
    num = sum(v * a / var for (v, var), a in zip(mo, ana_mo))
    den = sum(a * a / var for (_, var), a in zip(mo, ana_mo))
    scale_mo = num / den
    chi2_mo = sum(((v - scale_mo * a) ** 2) / var for (v, var), a in zip(mo, ana_mo))
    peak_keff = max(range(n), key=lambda i: tc[i][0])
    peak_ana = max(range(n), key=lambda i: ana_tc[i])
    t_max = math.log(l2 / l1) / (l2 - l1)
    one_half = int(round((half_mo / dt) - 0.5))
    return {
        "half_mo_h": half_mo / 3600.0,
        "half_mo_h10": 10.0 * half_mo / 3600.0,
        "half_tc_h": half_tc / 3600.0,
        "branch_pct": branch * 100.0,
        "t_max_h": t_max / 3600.0,
        "step_h": dt / 3600.0,
        "end_h": t_hi / 3600.0,
        "steps": n,
        "half_fit_h": half_fit / 3600.0,
        "half_fit_sigma_h": half_fit_sigma / 3600.0,
        "half_fit_diff_sigma": (half_fit - half_mo) / half_fit_sigma,
        "chi2_tc": chi2,
        "chi2_tc_per_n": chi2 / n,
        "chi2_two_per_n": chi2_two / (n - 1),
        "mo_in_tc_pct": 100.0 * comp_b * ana_mo[peak_ana] / (comp_a * ana_tc[peak_ana] + comp_b * ana_mo[peak_ana]),
        "chi2_mo": chi2_mo,
        "chi2_mo_per_n": chi2_mo / n,
        "peak_keff_h": centres[peak_keff] / 3600.0,
        "peak_ana_h": centres[peak_ana] / 3600.0,
        "ratio_mo_end": mo[-1][0] / mo[0][0],
        "ratio_mo_end_ana": ana_mo[-1] / ana_mo[0],
        "late_ratio_tc_mo": (tc[-1][0] / scale) / (mo[-1][0] / scale_mo),
        "late_ratio_ana": ana_tc[-1] / ana_mo[-1],
        "half_step": one_half,
        "mo_half_ratio": mo[one_half][0] / mo[0][0],
        "mo_half_ratio_ana": ana_mo[one_half] / ana_mo[0],
        "seconds": results["seconds"],
        "seeds": len(files),
    }


def rutherford_back_fraction(energy_mev, thickness_cm, density, z_target, a_target, m_alpha=4.001506179, z_alpha=2):
    e2 = 1.439964547
    mass_ratio = m_alpha / a_target
    e_cm = energy_mev * a_target / (m_alpha + a_target)
    a = z_alpha * z_target * e2 / (4.0 * e_cm) * 1e-13
    theta0 = math.acos(-mass_ratio)
    sigma = 4.0 * math.pi * a * a * (1.0 / math.sin(theta0 / 2.0) ** 2 - 1.0)
    n = density * 6.02214076e23 / a_target
    return n * thickness_cm * sigma, sigma


def shell_voxels(results):
    t = tutorial_results.tally(results, "Energy deposited")
    mean, sd = tutorial_results.fields(t)
    nx, ny, nz = t["nx"], t["ny"], t["nz"]
    step = [(t["hi"][a] - t["lo"][a]) / (nx, ny, nz)[a] for a in range(3)]
    voxels = []
    for ix in range(nx):
        for iy in range(ny):
            for iz in range(nz):
                x = t["lo"][0] + (ix + 0.5) * step[0]
                y = t["lo"][1] + (iy + 0.5) * step[1]
                z = t["lo"][2] + (iz + 0.5) * step[2]
                rr = math.sqrt(x * x + y * y + z * z)
                if 5.5 < rr < 6.0:
                    i = (ix * ny + iy) * nz + iz
                    voxels.append((math.degrees(math.atan2(math.hypot(x, y), z)), mean[i], sd[i], iy, z))
    return voxels, ny // 2


def derive_rutherford(d):
    results = tutorial_results.load(os.path.join(d, "rutherford.kfr"))
    kfs = load_json(os.path.join(d, "rutherford.kfs"))
    n_hist = results["histories"]
    frac, sigma = rutherford_back_fraction(5.486, 2e-4, 19.32, 79, 196.9665)
    voxels, mid = shell_voxels(results)
    plane = [v for v in voxels if v[3] == mid]

    def mean_in(lo, hi):
        sel = [v[1] for v in plane if lo <= v[0] < hi]
        return sum(sel) / len(sel), len(sel)

    def analytic_mean(lo, hi):
        pts = [lo + (hi - lo) * (i + 0.5) / 200.0 for i in range(200)]
        return sum(1.0 / math.sin(math.radians(a) / 2.0) ** 4 for a in pts) / len(pts)

    near, n_near = mean_in(1.0, 3.0)
    far, n_far = mean_in(18.0, 22.0)
    back = [v for v in voxels if v[4] < 0.0]
    tally = tutorial_results.tally(results, "Energy deposited")
    mean_all, _ = tutorial_results.fields(tally)
    nx, ny, nz = tally["nx"], tally["ny"], tally["nz"]
    dz = (tally["hi"][2] - tally["lo"][2]) / nz
    back_all = 0
    for ix in range(nx):
        for iy in range(ny):
            for iz in range(nz):
                x = tally["lo"][0] + (ix + 0.5) * (tally["hi"][0] - tally["lo"][0]) / nx
                y = tally["lo"][1] + (iy + 0.5) * (tally["hi"][1] - tally["lo"][1]) / ny
                z = tally["lo"][2] + (iz + 0.5) * dz
                if z < -0.45 and math.sqrt(x * x + y * y + z * z) > 5.0 and mean_all[(ix * ny + iy) * nz + iz] > 0.0:
                    back_all += 1
    total = sum(v[1] for v in voxels)
    back_sum = sum(v[1] for v in back)
    off = os.path.join(d, "rutherford_off.kfr")
    if not os.path.exists(off):
        raise SystemExit("rutherford needs the run with large-angle scattering off")
    off_results = tutorial_results.load(off)
    off_tally = tutorial_results.tally(off_results, "Energy deposited")
    off_mean, _ = tutorial_results.fields(off_tally)
    onx, ony, onz = off_tally["nx"], off_tally["ny"], off_tally["nz"]
    off_back = 0
    for ix in range(onx):
        for iy in range(ony):
            for iz in range(onz):
                x = off_tally["lo"][0] + (ix + 0.5) * (off_tally["hi"][0] - off_tally["lo"][0]) / onx
                y = off_tally["lo"][1] + (iy + 0.5) * (off_tally["hi"][1] - off_tally["lo"][1]) / ony
                z = off_tally["lo"][2] + (iz + 0.5) * (off_tally["hi"][2] - off_tally["lo"][2]) / onz
                if z < -0.45 and math.sqrt(x * x + y * y + z * z) > 5.0 and off_mean[(ix * ony + iy) * onz + iz] > 0.0:
                    off_back += 1
    spacing = (196.9665 / (19.32 * 6.02214076e23)) ** (1.0 / 3.0)
    return {
        "deposit_sum": sum(tutorial_results.fields(tutorial_results.tally(results, "Energy deposited"))[0]),
        "deposit_sum_sigma": 0.02 * sum(tutorial_results.fields(tutorial_results.tally(results, "Energy deposited"))[0]),
        "off_back_voxels": off_back,
        "atoms_layers": 2e-4 / spacing,
        "n_back_sigma": math.sqrt(frac * n_hist),
        "p_back": frac,
        "p_back_pct": frac * 100.0,
        "one_in": 1.0 / frac,
        "n_hist": n_hist,
        "n_back": frac * n_hist,
        "sigma_back_barn": sigma / 1e-24,
        "foil_um": kfs["bodies"][1]["params"][2] * 1e4,
        "near_value": near,
        "far_value": far,
        "ratio_measured": near / far,
        "ratio_lo": analytic_mean(0.0001, 4.0) / analytic_mean(16.5, 23.5),
        "ratio_analytic": analytic_mean(1.0, 3.0) / analytic_mean(18.0, 22.0),
        "back_voxels": back_all,
        "back_fraction": back_sum / total,
        "seconds": results["seconds"],
        "minutes_run": max(1, round(results["seconds"] / 60.0)),
        "particles_total_k": n_hist / 1000.0,
    }


def photons_per_decay(name):
    path = os.path.join(ROOT, "resources", "data", "p3", "decay_chain.xml")
    for node in ET.parse(path).getroot().iter("nuclide"):
        if node.get("name") == name:
            for src in node.iter("source"):
                if src.get("particle") == "photon":
                    values = [float(v) for v in src.find("parameters").text.split()]
                    rate = sum(values[len(values) // 2:])
                    return rate * float(node.get("half_life")) / math.log(2.0)
    raise SystemExit("no photon source for %s" % name)


def shield_point(path, point=(0.0, 0.0, 190.0)):
    results = tutorial_results.load(path)
    t = tutorial_results.tally(results, "Dose")
    mean, sd = tutorial_results.value_at(t, point)
    rel = sd / mean
    seconds = results["seconds"]
    return {"mean": mean, "rel": rel, "seconds": seconds, "fom": 1.0 / (rel * rel * seconds)}


def shield_group(d, tag):
    runs = [shield_point(os.path.join(d, "shield_%s_s%d.kfr" % (tag, i))) for i in (1, 2, 3)]
    foms = [r["fom"] for r in runs]
    mean_fom = sum(foms) / len(foms)
    spread = math.sqrt(sum((f - mean_fom) ** 2 for f in foms) / (len(foms) - 1))
    return {
        "fom": mean_fom,
        "spread_pct": 100.0 * spread / mean_fom,
        "rel": sum(r["rel"] for r in runs) / len(runs),
        "seconds": sum(r["seconds"] for r in runs) / len(runs),
        "mean": sum(r["mean"] for r in runs) / len(runs),
        "mean_sigma": math.sqrt(sum((r["mean"] - sum(q["mean"] for q in runs) / len(runs)) ** 2 for r in runs) / (len(runs) - 1) / len(runs)),
    }


def derive_shield(d):
    a = shield_group(d, "analog")
    b = shield_group(d, "sb")
    w = shield_point(os.path.join(d, "shield_ww.kfr"))
    kfs_ww = load_json(os.path.join(d, "shield_ww.kfs"))
    histories_ww = kfs_ww["settings"]["particles"] * kfs_ww["settings"]["batches"]
    kfs_a = load_json(os.path.join(d, "shield_analog.kfs"))
    histories_a = kfs_a["settings"]["particles"] * kfs_a["settings"]["batches"]
    cone = (1.0 - math.cos(math.radians(40.0))) / 2.0
    per_hist_a = a["seconds"] / histories_a
    per_hist_w = w["seconds"] / histories_ww
    return {
        "seeds": 3,
        "rel_analog": a["rel"],
        "rel_analog_pct": a["rel"] * 100.0,
        "seconds_analog": a["seconds"],
        "fom_analog": a["fom"],
        "fom_analog_spread_pct": a["spread_pct"],
        "mean_analog": a["mean"],
        "rel_sb": b["rel"],
        "seconds_sb": b["seconds"],
        "fom_sb": b["fom"],
        "fom_sb_spread_pct": b["spread_pct"],
        "mean_sb": b["mean"],
        "mean_sb_sigma": b["mean_sigma"],
        "gain": b["fom"] / a["fom"],
        "rel_ww": w["rel"],
        "seconds_ww": w["seconds"],
        "fom_ww": w["fom"],
        "ww_cost": per_hist_w / per_hist_a,
        "ww_vs_analog": "lower than" if w["fom"] < a["fom"] else "higher than",
        "cone_solid_pct": cone * 100.0,
        "cone_boost": 0.5 / cone,
        "photons_per_decay": photons_per_decay("Co60"),
    }


def cmd_expected(args):
    kind, directory = args[0], args[1]
    if kind == "smr":
        values = derive_smr(os.path.join(directory, "smr_summary.json"), os.path.join(directory, "smr.kfs"), os.path.join(directory, "smr_openmc.json"))
    elif kind == "critical":
        values = derive_critical(directory)
    elif kind == "decay":
        values = derive_decay(directory)
    elif kind == "shield":
        values = derive_shield(directory)
    elif kind == "rutherford":
        values = derive_rutherford(directory)
    else:
        raise SystemExit("unknown tutorial %s" % kind)
    os.makedirs(EXPECTED, exist_ok=True)
    with open(os.path.join(EXPECTED, kind + ".json"), "w") as f:
        json.dump(values, f, indent=1)
        f.write("\n")


def markdown(t, screenshots):
    titles = {"students": "Students", "public": "General audience", "researchers": "Researchers"}
    md = ["# " + t["title"], "", "*%s, about %d minutes. Needs: %s*" % (titles[t["audience"]], t["minutes"], t["data"]), "", t["summary"], "", "## Objectives", ""]
    md += ["- " + g for g in t["goals"]]
    if t.get("background"):
        md += ["", "## Background", "", t["background"]]
    md += ["", "## Steps", ""]
    for n, s in enumerate(t["steps"], 1):
        md += ["### %d. %s" % (n, s["title"]), ""]
        if s.get("predict"):
            md += ["**Prediction:** " + s["predict"], ""]
        md += [s["instruction"], ""]
        shot = "%s_%02d.png" % (t["id"], n)
        if shot in screenshots:
            md += ["![%s](screenshots/%s)" % (s["title"], shot), ""]
        md += ["*Why:* " + s["why"], ""]
        if s.get("hint"):
            md += ["*Hint:* " + s["hint"], ""]
    if t.get("questions"):
        md += ["## Review Questions", ""]
        md += ["%d. %s" % (i, q["question"]) for i, q in enumerate(t["questions"], 1)]
        md += ["", "### Answers", ""]
        md += ["%d. %s" % (i, q["answer"]) for i, q in enumerate(t["questions"], 1)]
        md += [""]
    if t.get("glossary"):
        md += ["## Glossary", ""]
        md += ["- **%s**: %s" % (g["term"], g["text"]) for g in t["glossary"]]
        md += [""]
    if t.get("caveats"):
        md += ["## Caveats", "", t["caveats"], ""]
    return "\n".join(md)


def cmd_render(args):
    os.makedirs(OUT, exist_ok=True)
    os.makedirs(os.path.join(OUT, "solutions"), exist_ok=True)
    os.makedirs(DOCS, exist_ok=True)
    shots = set(os.listdir(os.path.join(DOCS, "screenshots"))) if os.path.isdir(os.path.join(DOCS, "screenshots")) else set()
    done = []
    chosen = [a for a in args if a in ORDER] or ORDER
    for tid in chosen:
        template = os.path.join(TEMPLATES, tid + ".json")
        if not os.path.exists(template):
            continue
        expected = os.path.join(EXPECTED, tid + ".json")
        values = {tid: load_json(expected)} if os.path.exists(expected) else {}
        t = render_value(load_json(template), values, tid)
        with open(os.path.join(OUT, tid + ".json"), "w") as f:
            json.dump(t, f, indent=1, ensure_ascii=False)
            f.write("\n")
        with open(os.path.join(DOCS, tid + ".md"), "w") as f:
            f.write(markdown(t, shots))
        done.append(tid)
    with open(os.path.join(OUT, "index.json"), "w") as f:
        json.dump(done, f)
        f.write("\n")
    files = ["index.json"] + [d + ".json" for d in done]
    solutions = sorted(os.listdir(os.path.join(OUT, "solutions")))
    lines = ["<RCC>", '    <qresource prefix="/">']
    for name in files:
        lines.append('        <file alias="tutorials/%s">../data/tutorials/%s</file>' % (name, name))
    for name in solutions:
        lines.append('        <file alias="tutorials/solutions/%s">../data/tutorials/solutions/%s</file>' % (name, name))
    lines += ["    </qresource>", "</RCC>", ""]
    with open(os.path.join(ROOT, "resources", "packages", "p6.qrc"), "w") as f:
        f.write("\n".join(lines))
    print("rendered", ", ".join(done))


def main():
    cmd = sys.argv[1]
    if cmd == "expected":
        cmd_expected(sys.argv[2:])
    elif cmd == "render":
        cmd_render(sys.argv[2:])
    else:
        raise SystemExit("usage: build_tutorials.py expected KIND DIR | render")


if __name__ == "__main__":
    main()
