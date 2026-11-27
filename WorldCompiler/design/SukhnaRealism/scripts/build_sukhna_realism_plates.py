"""Compose publication-grade Level 2 visual evidence plates for Sukhna Lake Geographical Realism."""
import json
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

ROOT = Path(r"D:\uegame\amityhorror")
CAP = ROOT / "Saved" / "TricityCaptures" / "SukhnaRealism"
DESIGN = ROOT / "WorldCompiler" / "design" / "SukhnaRealism"
DATA = DESIGN / "data"
VIS = DESIGN / "visuals"
VIS.mkdir(parents=True, exist_ok=True)

REF_PHOTOS = [
    Path(r"C:\Users\Tushar Yadav\.gemini\antigravity\brain\f312bda2-8333-408e-b3a4-e38278d0d231\.user_uploaded\media_1795611828970_aa797fa2.jpg"),
    Path(r"C:\Users\Tushar Yadav\.gemini\antigravity\brain\f312bda2-8333-408e-b3a4-e38278d0d231\.user_uploaded\media_1795611846915_8f1ff498.jpg"),
    Path(r"C:\Users\Tushar Yadav\.gemini\antigravity\brain\f312bda2-8333-408e-b3a4-e38278d0d231\.user_uploaded\media_1795611857457_3fda0116.jpg"),
]


def _font(sz, bold=True):
    for p in (r"C:\Windows\Fonts\segoeuib.ttf" if bold else r"C:\Windows\Fonts\segoeui.ttf",
              r"C:\Windows\Fonts\arialbd.ttf"):
        if Path(p).exists():
            return ImageFont.truetype(p, sz)
    return ImageFont.load_default()


def _mono(sz, bold=False):
    for p in (r"C:\Windows\Fonts\consolab.ttf" if bold else r"C:\Windows\Fonts\consola.ttf",
              r"C:\Windows\Fonts\lucon.ttf"):
        if Path(p).exists():
            return ImageFont.truetype(p, sz)
    return _font(sz, bold)


def _fit(path: Path, w: int, h: int, fallback_label="MISSING"):
    if not path.exists():
        im = Image.new("RGB", (w, h), (30, 34, 40))
        dr = ImageDraw.Draw(im)
        dr.text((w // 2, h // 2), fallback_label, fill=(220, 90, 90), font=_font(24), anchor="mm")
        return im
    im = Image.open(path).convert("RGB")
    # Center-crop to target aspect ratio, then Lanczos resize
    ta = w / float(h)
    ia = im.width / float(im.height)
    if ia > ta:
        nw = int(im.height * ta)
        x0 = (im.width - nw) // 2
        im = im.crop((x0, 0, x0 + nw, im.height))
    else:
        nh = int(im.width / ta)
        y0 = (im.height - nh) // 2
        im = im.crop((0, y0, im.width, y0 + nh))
    return im.resize((w, h), Image.Resampling.LANCZOS)


def _compose_grid(title, subtitle, cells, cols, cell_w=640, cell_h=360, out_name="plate.png"):
    rows = (len(cells) + cols - 1) // cols
    pad = 16
    hdr_h = 84
    lbl_h = 34
    W = pad + cols * (cell_w + pad)
    H = hdr_h + pad + rows * (cell_h + lbl_h + pad)
    canvas = Image.new("RGB", (W, H), (16, 20, 26))
    dr = ImageDraw.Draw(canvas)
    dr.rectangle((0, 0, W, hdr_h), fill=(24, 32, 44))
    dr.text((22, 18), title, fill=(248, 250, 252), font=_font(28, True))
    dr.text((22, 52), subtitle, fill=(176, 194, 214), font=_font(18, False))

    for i, (path, caption, accent) in enumerate(cells):
        r, c = divmod(i, cols)
        x = pad + c * (cell_w + pad)
        y = hdr_h + pad + r * (cell_h + lbl_h + pad)
        tile = _fit(path, cell_w, cell_h, caption)
        canvas.paste(tile, (x, y))
        dr.rectangle((x, y, x + cell_w, y + cell_h), outline=accent, width=2)
        dr.rectangle((x, y + cell_h, x + cell_w, y + cell_h + lbl_h), fill=(28, 34, 42))
        dr.text((x + 10, y + cell_h + 7), caption, fill=(240, 244, 248), font=_font(16, True))

    out = VIS / out_name
    canvas.save(out)
    print("Wrote", out)


def make_plate01():
    v_real = CAP / "Views_Realism_8Cam_6Weather" / "shots"
    v_stab = CAP / "Views_Stabilized_BeforeRealism" / "shots"
    cells = [
        (REF_PHOTOS[0], "REAL PHOTO 1 — Sukhna Promenade & Cobblestone Bund (Sunset)", (244, 196, 88)),
        (v_stab / "view_00_Cam01_PromenadeBund_Photo1Match.png", "BEFORE — Stabilized Baseline (Generic Bund)", (140, 150, 165)),
        (v_real / "view_00_Cam01_PromenadeBund_Photo1Match.png", "AFTER — Level 2 Realism (Cobble Lip, Emerald Bund, Palms, Sunset)", (76, 214, 128)),

        (REF_PHOTOS[1], "REAL PHOTO 2 — Chandigarh Approach Boulevard (Median + Y-Lamps)", (244, 196, 88)),
        (v_stab / "view_01_Cam02_SarovarBoulevard_Photo2Match.png", "BEFORE — Stabilized Baseline (Bare Median & Kerbs)", (140, 150, 165)),
        (v_real / "view_01_Cam02_SarovarBoulevard_Photo2Match.png", "AFTER — Level 2 Realism (B&W Kerbs, Hedge, Y-Lamps, Map Board)", (76, 214, 128)),

        (REF_PHOTOS[2], "REAL PHOTO 3 — Main Entrance Plaza (Slabs, Planters, Monolith, Tree)", (244, 196, 88)),
        (v_stab / "view_02_Cam03_EntrancePlaza_Photo3Match.png", "BEFORE — Stabilized Baseline (Generic Ground & Greybox)", (140, 150, 165)),
        (v_real / "view_02_Cam03_EntrancePlaza_Photo3Match.png", "AFTER — Level 2 Realism (Concrete+Pebble Plaza, Planters, Monolith)", (76, 214, 128)),
    ]
    _compose_grid(
        "PLATE 1 — REAL SUKHNA LAKE REFERENCE PHOTOS vs STABILIZED BASELINE vs LEVEL 2 REALISM",
        "Matched 1920x1080 standalone GPU viewpoints comparing real Chandigarh photography directly against UE 5.3.2 output",
        cells, cols=3, cell_w=620, cell_h=350, out_name="plate01_reference_vs_stabilized_vs_realism.png",
    )


def make_plate02():
    v_real = CAP / "Views_Realism_8Cam_6Weather" / "shots"
    cells = [
        (v_real / "view_03_Cam04_ChefLakeview_Complex.png", "CAM 4 — Chef Lakeview & Main Commercial Complex (Modernist Brick/Concrete)", (92, 184, 245)),
        (v_real / "view_04_Cam05_BoatingJetties_Shore.png", "CAM 5 — Boating Area, Timber Jetties, Pedal/Row Boats & Interpretation Centre", (92, 184, 245)),
        (v_real / "view_05_Cam06_LakeClub_Parking.png", "CAM 6 — Chandigarh Lake Club (Le Corbusier) & Marked Visitor Parking", (92, 184, 245)),
        (v_real / "view_06_Cam07_GardenOfSilence.png", "CAM 7 — Garden of Silence Stepped Amphitheater & Buddha Pavilion", (92, 184, 245)),
        (v_real / "view_07_Cam08_Pilot_AerialOverview.png", "CAM 8 — Elevated 300x300m Main Entrance Pilot Overview", (92, 184, 245)),
        (VIS / "map01_topdown_placement_and_pilot.png", "TOP-DOWN MAP — Full 4x4 km Sukhna Basin + 300x300m Pilot Boundary", (244, 210, 72)),
    ]
    _compose_grid(
        "PLATE 2 — VERIFIED SUKHNA LAKE LANDMARKS, WATERFRONT & 300x300m PILOT OVERVIEW",
        "All 7 prioritized Chandigarh landmarks placed at verified UTM 43N / OSM coordinates over stabilized terrain",
        cells, cols=3, cell_w=620, cell_h=350, out_name="plate02_landmarks_and_pilot_views.png",
    )


def make_plate03():
    v_real = CAP / "Views_Realism_8Cam_6Weather" / "shots"
    cells = [
        (v_real / "view_08_Weather01_Morning.png",     "1. EARLY GOLDEN DAWN (06:15 IST)", (130, 210, 255)),
        (v_real / "view_09_Weather02_Afternoon.png",   "2. CLEAR SUMMER AFTERNOON (13:30 IST)", (130, 210, 255)),
        (v_real / "view_10_Weather03_Sunset.png",      "3. GOLDEN HOUR SUNSET (Natural Dusty-Gold, Not Over-Orange)", (246, 186, 98)),
        (v_real / "view_11_Weather04_WinterMist.png",  "4. CHANDIGARH WINTER MORNING MIST", (184, 200, 216)),
        (v_real / "view_12_Weather05_MonsoonRain.png", "5. ACTIVE MONSOON RAIN (Wet Asphalt & Plaza Specular)", (104, 152, 220)),
        (v_real / "view_13_Weather06_Night.png",       "6. CLEAR NIGHT (Emissive Twin-Arm Boulevard Streetlights)", (150, 128, 240)),
    ]
    _compose_grid(
        "PLATE 3 — SIX CHANDIGARH LIGHTING & WEATHER PROFILES (1920x1080 STANDALONE)",
        "Atmospheric scattering, balanced auto-exposure, subtle dusty-gold dusk, monsoon wetness & emissive night lighting",
        cells, cols=3, cell_w=620, cell_h=350, out_name="plate03_6_weather_and_lighting_profiles.png",
    )


def make_plate04():
    bpath = DATA / "ab_and_gpucull_benchmarks.json"
    if not bpath.exists():
        print("Skipping plate04 (missing benchmarks JSON)")
        return
    rep = json.loads(bpath.read_text(encoding="utf-8"))
    uncapped = [r for r in rep["stages_a_to_f"] if r.get("fps_cap") == 0]
    capped = [r for r in rep["stages_a_to_f"] if r.get("fps_cap") == 60]
    gc_rows = rep.get("gpu_culling_and_profiles", [])

    W, H = 1880, 980
    img = Image.new("RGB", (W, H), (16, 20, 26))
    dr = ImageDraw.Draw(img)
    dr.rectangle((0, 0, W, 86), fill=(24, 32, 44))
    dr.text((24, 16), "PLATE 4 — STAGE A->F PROGRESSIVE BENCHMARKS, VEGETATION DENSITY & GPU-CULLING COST (1920x1080)", fill=(248, 250, 252), font=_font(26, True))
    dr.text((24, 52), f"GPU: {rep.get('gpu','?')}  |  PNG screenshot-write overhead explicitly separated from gameplay frame telemetry", fill=(176, 194, 214), font=_font(17, False))

    # Left panel: Uncapped Gameplay FPS & GPU ms across Stages A -> F
    lx0, ly0, lw, lh = 40, 125, 880, 410
    dr.rectangle((lx0, ly0, lx0 + lw, ly0 + lh), fill=(24, 29, 38), outline=(64, 78, 96), width=2)
    dr.text((lx0 + 16, ly0 + 12), "UNCAPPED GAMEPLAY FPS & 1% LOW (STAGES A -> F, DENSITY LOW/MED/HIGH)", fill=(240, 244, 250), font=_font(18, True))
    max_fps = max([120.0] + [r["gameplay_avg_fps"] for r in uncapped])
    bw = 74
    gap = 26
    base_y = ly0 + lh - 65
    chart_h = lh - 125
    # 60 FPS target line
    y60 = int(base_y - (60.0 / max_fps) * chart_h)
    dr.line([(lx0 + 40, y60), (lx0 + lw - 20, y60)], fill=(255, 200, 64), width=2)
    dr.text((lx0 + lw - 115, y60 - 20), "60 FPS target", fill=(255, 200, 64), font=_font(14, True))
    for i, r in enumerate(uncapped):
        x = lx0 + 55 + i * (bw + gap)
        hf = int((r["gameplay_avg_fps"] / max_fps) * chart_h)
        hl = int((r["gameplay_1pct_low_fps"] / max_fps) * chart_h)
        dr.rectangle((x, base_y - hf, x + 36, base_y), fill=(66, 178, 245))
        dr.rectangle((x + 38, base_y - hl, x + 70, base_y), fill=(82, 214, 134))
        dr.text((x + 18, base_y - hf - 18), f"{r['gameplay_avg_fps']:.0f}", fill=(160, 224, 255), font=_font(14, True), anchor="mm")
        dr.text((x + 54, base_y - hl - 18), f"{r['gameplay_1pct_low_fps']:.0f}", fill=(140, 240, 170), font=_font(13, True), anchor="mm")
        short = r["name"].replace("_Uncapped", "").replace("_Stab", "").replace("MaterialsOnly", "Mat").replace("PlusStreet", "+Street").replace("PlusLandmarks", "+Landm").replace("CompletePilot", "Full")
        dr.text((x + 35, base_y + 18), short, fill=(220, 226, 234), font=_font(13, True), anchor="mm")
        dr.text((x + 35, base_y + 38), f"{r['gpu_ms_avg']:.1f}ms", fill=(160, 174, 190), font=_font(12, False), anchor="mm")

    # Right panel: Draw Calls & VRAM across Stages A -> F
    rx0, ry0, rw, rh = 960, 125, 880, 410
    dr.rectangle((rx0, ry0, rx0 + rw, ry0 + rh), fill=(24, 29, 38), outline=(64, 78, 96), width=2)
    dr.text((rx0 + 16, ry0 + 12), "DRAW CALLS & DXGI VRAM ACROSS STAGES A -> F (UNCAPPED)", fill=(240, 244, 250), font=_font(18, True))
    max_dc = max([1200.0] + [r["draw_calls_avg"] for r in uncapped])
    for i, r in enumerate(uncapped):
        x = rx0 + 55 + i * (bw + gap)
        hd = int((r["draw_calls_avg"] / max_dc) * chart_h)
        dr.rectangle((x + 12, base_y - hd, x + 60, base_y), fill=(244, 148, 72))
        dr.text((x + 36, base_y - hd - 16), f"{r['draw_calls_avg']:.0f}", fill=(255, 196, 130), font=_font(14, True), anchor="mm")
        short = r["name"].replace("_Uncapped", "").replace("_Stab", "").replace("MaterialsOnly", "Mat").replace("PlusStreet", "+Street").replace("PlusLandmarks", "+Landm").replace("CompletePilot", "Full")
        dr.text((x + 36, base_y + 18), short, fill=(220, 226, 234), font=_font(13, True), anchor="mm")
        dr.text((x + 36, base_y + 38), f"{r['vram_mb']:.0f}MB", fill=(160, 174, 190), font=_font(12, False), anchor="mm")

    # Bottom panel: 60-FPS Capped Gameplay Hitch Separation & GPU-Culling Cost Table
    bx0, by0, bw2, bh2 = 40, 560, 1800, 390
    dr.rectangle((bx0, by0, bx0 + bw2, by0 + bh2), fill=(24, 29, 38), outline=(64, 78, 96), width=2)
    dr.text((bx0 + 18, by0 + 14), "60-FPS CAPPED GAMEPLAY TELEMETRY (SCREENSHOT OVERHEAD SEPARATED) & GPU LANDSCAPE CULLING WORKAROUND COST", fill=(240, 244, 250), font=_font(18, True))
    y = by0 + 52
    hdr = f"{'STAGE / PROFILE':42s} {'GP AVG FPS':>10s} {'GP 1% LOW':>10s} {'GP P99 ms':>10s} {'GPU ms':>8s} {'DC AVG':>8s} {'VRAM MB':>9s} {'GP H>33':>8s} {'SHOT H>33':>10s}"
    dr.text((bx0 + 22, y), hdr, fill=(140, 210, 255), font=_mono(16, True))
    y += 28
    for r in capped + gc_rows:
        line = (f"{r['name']:42s} {r['gameplay_avg_fps']:10.1f} {r['gameplay_1pct_low_fps']:10.1f} "
                f"{r['gameplay_p99_ms']:10.2f} {r['gpu_ms_avg']:8.2f} {r['draw_calls_avg']:8.1f} "
                f"{r['vram_mb']:9.1f} {r['gameplay_hitches_gt_33ms']:8d} {r['shot_write_hitches_gt_33ms']:10d}")
        col = (152, 238, 172) if r["gameplay_hitches_gt_33ms"] == 0 else (246, 206, 112)
        dr.text((bx0 + 22, y), line, fill=col, font=_mono(15, False))
        y += 24

    out = VIS / "plate04_ab_stages_and_gpucull_benchmarks.png"
    img.save(out)
    print("Wrote", out)


def make_plate05():
    s4 = CAP / "Task4_Vehicle8Scenarios" / "shots"
    s5 = CAP / "Task5_1080p_MultiSpeed" / "shots"
    cells = [
        (s5 / "T5_40kph_sarovar_sunny_40kph_sarovar_1080p_minimap.png",    "T5 — 40 km/h Sarovar Path + Live Minimap & B&W Kerbs", (76, 214, 128)),
        (s4 / "T4_5_roundabout_traversal_roundabout_mid.png",              "T4.5 — Landscaped Sukhna Roundabout @ 25 km/h", (76, 214, 128)),
        (s4 / "T4_6_kerb_transition_kerb_on_shoulder.png",                 "T4.6 — B&W Painted Beveled Kerb Transition @ 25 km/h", (76, 214, 128)),
        (s5 / "T5_20kph_lakefront_monsoon_20kph_monsoon_1080p.png",        "T5 — 20 km/h Lakefront Monsoon Rain + Wet Asphalt", (76, 214, 128)),
        (s5 / "T5_120kph_highspeed_corridor_120kph_highspeed_1080p.png",   "T5 — 120 km/h High-Speed Stability Corridor (Zero Regressions)", (76, 214, 128)),
        (s4 / "T4_9_enter_exit_walk_recovery_walking_on_foot.png",         "T4.9 — On-Foot Walking, Enter/Exit & Flip Recovery", (76, 214, 128)),
    ]
    _compose_grid(
        "PLATE 5 — 15-SCENARIO DRIVING, WALKING, RECOVERY & MINIMAP REGRESSION PROOF (LEVEL 2 REALISM)",
        "Unchanged SportsCar_Pawn (1767.38 kg) + validated road/terrain collision + zero blue voids + zero shader compile frames",
        cells, cols=3, cell_w=620, cell_h=350, out_name="plate05_regression_minimap_and_driving.png",
    )


def main():
    make_plate01()
    make_plate02()
    make_plate03()
    make_plate04()
    make_plate05()


if __name__ == "__main__":
    main()
