"""Contact sheets + metrics tables for a Phase 3A verification run (run_verification.ps1 output).
usage: verify_report.py <run_dir>   e.g. Saved/TricityCaptures/OWS_Phase3A/verify_01"""
import csv
import glob
import json
import os
import sys

from PIL import Image, ImageDraw

RUN = sys.argv[1]
OUT = os.path.join(RUN, "report")
os.makedirs(OUT, exist_ok=True)
STAT_KEYS = ["frame_ms_avg", "frame_ms_p95", "frame_ms_p99", "game_ms_avg", "render_ms_avg", "gpu_ms_avg", "gpu_ms_p95"]


def load(path):
    try:
        return json.load(open(path))
    except Exception as e:  # noqa: BLE001
        print("!! cannot read", path, e)
        return None


def view_rows(res, tag):
    rows = []
    for v in res.get("views", []):
        s = v.get("stats", {}) or {}
        last = (v.get("samples") or [{}])[-1] if isinstance(v.get("samples"), list) else {}
        row = {"run": tag, "view": v.get("name"), "dist_m": round(v.get("distance_m", 0) or 0, 1)}
        for k in STAT_KEYS:
            row[k] = round(s.get(k, float("nan")), 2) if k in s else ""
        for k in ("avg_fps", "draw_calls_avg", "draw_calls_max", "triangles_avg", "process_ram_mb", "dxgi_vram_used_mb", "tex_pool_used_mb"):
            x = s.get(k, "")
            row[k] = round(x, 1) if isinstance(x, (int, float)) else x
        row["actors"] = v.get("actor_count", "")
        row["visible_prims"] = v.get("visible_primitive_components", "")
        hist, tris = {}, 0
        for m in v.get("pg_mesh_lods") or []:
            if str(m.get("mesh", "")).startswith(("SM_OWS_", "SM_OWSC_")) and (m.get("num_lods") or 0) > 1:
                hist[m["lod"]] = hist.get(m["lod"], 0) + 1
                tris += m.get("lod_triangles") or 0
        row["bldg_lod_hist"] = " ".join("L%d:%d" % (k, hist[k]) for k in sorted(hist))
        row["bldg_tris"] = tris
        rows.append(row)
    return rows


def sheet(rows_of_paths, labels, col_labels, out, w=480):
    h = int(w * 9 / 16)
    W = w * len(col_labels) + 260
    H = (h + 6) * len(rows_of_paths) + 30
    img = Image.new("RGB", (W, H), (24, 24, 24))
    d = ImageDraw.Draw(img)
    for j, c in enumerate(col_labels):
        d.text((260 + j * w + 8, 8), c, fill=(255, 220, 120))
    for i, (paths, lab) in enumerate(zip(rows_of_paths, labels)):
        y = 30 + i * (h + 6)
        d.text((8, y + h // 2 - 6), lab[:38], fill=(230, 230, 230))
        for j, p in enumerate(paths):
            if p and os.path.exists(p):
                img.paste(Image.open(p).convert("RGB").resize((w, h)), (260 + j * w, y))
            else:
                d.text((260 + j * w + 8, y + 8), "missing", fill=(255, 80, 80))
    img.save(out)
    print("sheet", out, img.size)


# ---- LOD lab: one row per view, columns = forced LOD 0..3
all_rows = []
lod_names = sorted(os.path.basename(p) for p in glob.glob(os.path.join(RUN, "lodlab_force0", "shots", "*.png")))
for lod in range(4):
    r = load(os.path.join(RUN, "lodlab_force%d" % lod, "raw_results.json"))
    if r:
        all_rows += view_rows(r, "lodlab_force%d" % lod)
groups = {}
for n in lod_names:
    fam = n.split("_", 2)[2].rsplit("_", 2)[0] if n.count("_") > 3 else n
    groups.setdefault(fam, []).append(n)
for fam, names in groups.items():
    sheet([[os.path.join(RUN, "lodlab_force%d" % l, "shots", n) for l in range(4)] for n in names],
          [n[8:-4] for n in names], ["LOD0", "LOD1", "LOD2", "LOD3"], os.path.join(OUT, "lod_%s.jpg" % fam), w=400)

# ---- street / walk / pilot views / drive
for sub in ("street", "walk", "pilot_views", "drive"):
    d = os.path.join(RUN, "specs", sub)
    r = load(os.path.join(d, "raw_results.json"))
    if r:
        all_rows += view_rows(r, sub)
    shots = sorted(glob.glob(os.path.join(d, "shots", "*.png")))
    for k in range(0, len(shots), 12):
        chunk = shots[k:k + 12]
        sheet([chunk[i:i + 3] for i in range(0, len(chunk), 3)], ["" for _ in range(0, len(chunk), 3)],
              [os.path.basename(p)[:44] for p in chunk[:3]], os.path.join(OUT, "%s_%02d.jpg" % (sub, k // 12)), w=520)

def evaluate_routes():
    """Drive pass = path_completed AND completion time > 0 AND run time >= 60 % of route length at target speed AND
    travelled >= 90 % of route length AND >= 95 % of checkpoints passed. Walk pass = character ends inside the target footprint.
    Results older than their spec, or not marked complete, are rejected as stale."""
    import math
    from shapely.geometry import Point, Polygon
    rows = []
    P = json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "design", "OpenWorldStreaming", "phase3a", "pilot_prepared.json")))
    fps = {r["id"]: Polygon(r["footprint_enu"]) for r in P["buildings"]}
    for sub, spec_name in (("drive", "spec_drive.json"), ("walk", "spec_walk.json")):
        rp, sp = os.path.join(RUN, "specs", sub, "raw_results.json"), os.path.join(RUN, "specs", spec_name)
        if not (os.path.exists(rp) and os.path.exists(sp)):
            continue
        res, spec = load(rp), load(sp)
        stale = (os.path.getmtime(rp) < os.path.getmtime(sp)) or not res.get("complete")
        specs = {s["name"]: s for s in spec["scenarios"]}
        for sc in res.get("scenarios", []):
            s = specs.get(sc["name"], {})
            run = [x for x in sc.get("samples", []) if x.get("phase") == "run"]
            loc = lambda x: x.get("pawn_loc") or x["loc"]  # noqa: E731
            trav = sum(math.dist(loc(a)[:2], loc(b)[:2]) for a, b in zip(run, run[1:])) / 100.0
            elapsed = (run[-1]["t"] - run[0]["t"]) if len(run) > 1 else 0.0
            row = {"run": sub, "scenario": sc["name"], "stale_results": stale, "travelled_m": round(trav, 1), "elapsed_s": round(elapsed, 1)}
            if sub == "drive":
                pts = [s["start"][:2]] + [p[:2] for p in s.get("path", [])]
                L = sum(math.dist(a, b) for a, b in zip(pts, pts[1:])) / 100.0
                kph = max((p[2] for p in s.get("path", [])), default=1.0)
                n = max(1, sc.get("path_points", len(pts) - 1) - 1)
                prog = (sc.get("path_idx_reached") or 0) / n
                done_t = sc.get("path_done_t") or 0.0
                min_t = 0.6 * L / (kph / 3.6)
                row.update(route_m=round(L, 1), checkpoints=round(prog, 3), path_done_t=round(done_t, 1), min_time_s=round(min_t, 1),
                           collisions=sc.get("total_chassis_hits"))
                row["pass"] = bool(sc.get("path_completed")) and done_t > 0 and elapsed >= min_t and trav >= 0.9 * L and prog >= 0.95 and not stale
            else:
                end = loc(run[-1]) if run else None
                fp = fps.get(s.get("building_id"))
                inside = bool(end and fp is not None and fp.contains(Point(end[0] / 100.0, -end[1] / 100.0)))
                st = loc(run[0]) if run else None
                start_ok = bool(st and math.dist(st[:2], s["start"][:2]) < 300)      # within 3 m of the spec start
                row.update(start_at_spec=start_ok, ended_inside=inside)
                row["pass"] = inside and start_ok and elapsed > 0 and not stale
            rows.append(row)
    if rows:
        keys = []
        for r in rows:
            keys += [k for k in r if k not in keys]
        with open(os.path.join(OUT, "route_results.csv"), "w", newline="") as f:
            w = csv.DictWriter(f, fieldnames=keys)
            w.writeheader()
            w.writerows(rows)
        for r in rows:
            print("ROUTE", "PASS" if r["pass"] else "FAIL", json.dumps(r))


evaluate_routes()

with open(os.path.join(OUT, "view_metrics.csv"), "w", newline="") as f:
    keys = list(all_rows[0].keys()) if all_rows else ["run"]
    w = csv.DictWriter(f, fieldnames=keys, extrasaction="ignore")
    w.writeheader()
    w.writerows(all_rows)
print("rows", len(all_rows))
