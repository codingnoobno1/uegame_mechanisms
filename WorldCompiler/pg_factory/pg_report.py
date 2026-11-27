"""Summarise PG in-game view runs: REPORT.md, results.json, contact sheets.

  python pg_report.py <run_dir>
Reads <run_dir>/<group>/raw_results.json written by UTricityDriveTestSubsystem views mode.
"""
import json
import os
import sys

try:
    from PIL import Image, ImageDraw
except ImportError:      # contact sheets are optional
    Image = None


def load(run_dir):
    out = {}
    for g in sorted(os.listdir(run_dir)):
        p = os.path.join(run_dir, g, "raw_results.json")
        if os.path.isfile(p):
            with open(p, encoding="utf-8") as f:
                out[g] = json.load(f)
    return out


def row(view):
    s = view.get("stats", {})
    lods = view.get("pg_mesh_lods", [])
    ext = [l for l in lods if l["mesh"] == "SM_PG001_Exterior"]
    lod = "/".join(str(l["lod"]) for l in ext) if ext else "-"
    inter = view.get("interiors", [])
    loaded = sum(1 for i in inter if i["loaded"])
    return {"view": view["name"], "distance_m": round(view.get("distance_m", 0), 1),
            "fps": round(s.get("avg_fps", 0), 1), "frame_ms_p50": round(s.get("frame_ms_p50", 0), 2),
            "gpu_ms_p50": round(s.get("gpu_ms_p50", 0), 2), "game_ms_p50": round(s.get("game_ms_p50", 0), 2),
            "render_ms_p50": round(s.get("render_ms_p50", 0), 2), "draw_calls": round(s.get("draw_calls_avg", 0)),
            "triangles": round(s.get("triangles_avg", 0)), "ram_mb": round(s.get("process_ram_mb", 0)),
            "vram_mb": round(s.get("dxgi_vram_used_mb", 0)), "texpool_mb": round(s.get("tex_pool_used_mb", 0)),
            "exterior_lod": lod, "exterior_screen_size": round(ext[0]["screen_size"], 3) if ext else None,
            "exterior_lod_tris": ext[0]["lod_triangles"] if ext else None,
            "interiors_loaded": "%d/%d" % (loaded, len(inter)), "actors": view.get("actor_count"),
            "visible_primitives": view.get("visible_primitive_components"), "instances": view.get("instance_count")}


def sheet(run_dir, group, views):
    if Image is None:
        return None
    shots = os.path.join(run_dir, group, "shots")
    files = [(v["name"], os.path.join(shots, "view_%02d_%s.png" % (i, v["name"]))) for i, v in enumerate(views)]
    files = [(n, f) for n, f in files if os.path.isfile(f)]
    if not files:
        return None
    w, h, cols = 480, 270, 4
    rows = (len(files) + cols - 1) // cols
    img = Image.new("RGB", (w * cols, h * rows), (255, 255, 255))
    d = ImageDraw.Draw(img)
    for i, (n, f) in enumerate(files):
        x, y = (i % cols) * w, (i // cols) * h
        img.paste(Image.open(f).convert("RGB").resize((w, h)), (x, y))
        d.text((x + 6, y + 6), n, fill=(255, 255, 0))
    out = os.path.join(run_dir, "%s_contact_sheet.png" % group)
    img.save(out)
    return out


def main(run_dir):
    data = load(run_dir)
    res, md = {}, ["# PG_001 in-game verification (%s)" % os.path.basename(run_dir), ""]
    for g, raw in data.items():
        views = raw.get("views", [])
        rows = [row(v) for v in views]
        res[g] = {"environment": raw.get("environment", {}), "views": rows, "complete": raw.get("complete", False),
                  "contact_sheet": sheet(run_dir, g, views)}
        env = raw.get("environment", {})
        md += ["## %s" % g, "", "map `%s`, viewport %s, GPU %s, RHI %s, complete=%s" % (
            env.get("map"), env.get("viewport"), env.get("gpu_adapter"), env.get("rhi"), raw.get("complete")), ""]
        cols = ["view", "distance_m", "fps", "frame_ms_p50", "gpu_ms_p50", "draw_calls", "triangles", "exterior_lod",
                "exterior_screen_size", "interiors_loaded", "ram_mb", "vram_mb", "texpool_mb", "actors", "visible_primitives",
                "instances"]
        md.append("| " + " | ".join(cols) + " |")
        md.append("|" + "---|" * len(cols))
        for r in rows:
            md.append("| " + " | ".join(str(r[c]) for c in cols) + " |")
        md.append("")
    with open(os.path.join(run_dir, "results.json"), "w", encoding="utf-8") as f:
        json.dump(res, f, indent=1)
    with open(os.path.join(run_dir, "REPORT.md"), "w", encoding="utf-8") as f:
        f.write("\n".join(md))
    print("\n".join(md))


if __name__ == "__main__":
    main(sys.argv[1])
