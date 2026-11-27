"""Summarise Phase 3A runtime results (views + scenarios) into REPORT.md / summary.json + contact sheet.
  .venv/Scripts/python.exe ows_arch/ows_report.py <run_dir>
"""
import glob
import json
import os
import sys

run = sys.argv[1]
out = {"views": [], "scenarios": []}
lines = ["# Phase 3A runtime results: %s" % os.path.basename(run), ""]
for raw in sorted(glob.glob(os.path.join(run, "**", "raw_results.json"), recursive=True)):
    d = json.load(open(raw))
    env = d.get("environment", {})
    lines.append("## %s (%s)" % (d.get("label"), os.path.relpath(raw, run)))
    lines.append("complete=%s  env=%s" % (d.get("complete"), json.dumps({k: env.get(k) for k in ("rhi", "gpu", "resolution", "map", "game_mode") if k in env})))
    lines.append("")
    if d.get("views"):
        lines.append("| view | dist m | GPU p50 ms | frame p95 / p99 / max ms | draws | tris | RAM MB | VRAM MB | tex pool MB | OWS LODs (mesh:lod) |")
        lines.append("|---|---|---|---|---|---|---|---|---|---|")
        for v in d["views"]:
            st = v.get("stats", {})
            lods = [(m["mesh"].replace("SM_OWS_", "").replace("SM_OWSC_", "C"), m["lod"], m.get("num_lods")) for m in (v.get("pg_mesh_lods") or [])]
            sel = [l for l in lods if not l[0].startswith(("Ctx", "Ground", "Park", "SM_"))]
            lines.append("| %s | %.0f | %.2f | %.1f / %.1f / %.1f | %.0f | %.0f | %.0f | %.0f | %.0f | %s |" % (
                v["name"], v.get("distance_m", 0), st.get("gpu_ms_p50", 0), st.get("frame_ms_p95", 0), st.get("frame_ms_p99", 0), st.get("frame_ms_max", 0),
                st.get("draw_calls_avg", 0), st.get("triangles_avg", 0), st.get("process_ram_mb", 0), st.get("dxgi_vram_used_mb", 0), st.get("tex_pool_used_mb", 0),
                " ".join("%s:%d/%s" % l for l in sel[:6])))
            out["views"].append({"name": v["name"], "stats": st, "lods": lods})
    for sc in d.get("scenarios") or []:
        f = sc.get("frame") or sc.get("stats") or {}
        keep = {k: sc.get(k) for k in ("name", "path_points", "path_idx_reached", "path_done_t", "frames", "stream_teleports", "chassis_hits_total",
                                       "max_speed_kph", "fell_through", "max_hitch_ms", "hitches_over_33ms", "hitches_over_50ms")}
        keep["frame"] = {k: v for k, v in (sc.get("frame") or {}).items() if any(t in k for t in ("frame_ms", "gpu_ms", "hitch", "fps"))}
        out["scenarios"].append(keep)
        lines.append("### scenario %s" % sc.get("name"))
        lines.append("```")
        lines.append(json.dumps(keep, indent=1)[:3000])
        lines.append("```")
json.dump(out, open(os.path.join(run, "summary.json"), "w"), indent=1)
open(os.path.join(run, "REPORT.md"), "w", encoding="utf-8").write("\n".join(lines))
try:
    from PIL import Image
    shots = sorted(glob.glob(os.path.join(run, "**", "shots", "*.png"), recursive=True))
    if shots:
        w, h, cols = 480, 270, 4
        rows = (len(shots) + cols - 1) // cols
        sheet = Image.new("RGB", (w * cols, h * rows), (255, 255, 255))
        for i, f in enumerate(shots):
            sheet.paste(Image.open(f).convert("RGB").resize((w, h)), ((i % cols) * w, (i // cols) * h))
        sheet.save(os.path.join(run, "contact_sheet.png"))
except Exception as ex:  # noqa
    print("contact sheet skipped", ex)
print("\n".join(lines[:60]))
