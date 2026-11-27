"""Generate side-by-side Before vs After diagnostic & stabilization comparison plates (PNG)
for the Sukhna Lake Runtime Stabilization report."""
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

SAVED = Path(r"d:\uegame\amityhorror\Saved\TricityCaptures")
OUT_DIR = Path(r"d:\uegame\amityhorror\WorldCompiler\design\SukhnaStabilization\visuals")
OUT_DIR.mkdir(parents=True, exist_ok=True)


def _label_img(path, title, target_w=960, target_h=540):
    img = Image.open(path).convert("RGB").resize((target_w, target_h), Image.Resampling.LANCZOS)
    bar_h = 36
    canvas = Image.new("RGB", (target_w, target_h + bar_h), (18, 22, 28))
    canvas.paste(img, (0, bar_h))
    draw = ImageDraw.Draw(canvas)
    try:
        font = ImageFont.truetype("arial.ttf", 18)
    except Exception:
        font = ImageFont.load_default()
    draw.text((12, 8), title, fill=(242, 236, 218), font=font)
    return canvas


def make_grid(items, out_name, cols=2):
    tiles = []
    for p, title in items:
        if Path(p).exists():
            tiles.append(_label_img(p, title))
    if not tiles:
        print(f"[SKIP] {out_name}: no source images found")
        return
    tw, th = tiles[0].size
    rows = (len(tiles) + cols - 1) // cols
    grid = Image.new("RGB", (tw * cols, th * rows), (10, 12, 16))
    for i, t in enumerate(tiles):
        r, c = divmod(i, cols)
        grid.paste(t, (c * tw, r * th))
    out_p = OUT_DIR / out_name
    grid.save(out_p)
    print(f"Wrote {out_p} ({grid.size})")


def main():
    t1 = SAVED / "SukhnaStabilization" / "Task1_Diagnostics"
    t23 = SAVED / "SukhnaStabilization" / "Task2_3_StabilizedEditor"
    t5 = SAVED / "SukhnaStabilization" / "Task5_1080p_MultiSpeed" / "shots"
    base_d = SAVED / "SukhnaLakeDrive" / "shots"

    # Plate 1: Task 1 Root-Cause Isolation Proof (4 controlled tests)
    make_grid([
        (base_d / "SK1_sarovar_path_sunny_sukhna_sarovar_sunny_1.png", "BEFORE (-game): Blue-Grey Fog Void (Preparing Shaders 3,984)"),
        (t1 / "TestB_water_off_V3_complex_lake_over.png", "Task 1B (Water Disabled): Lakebed Only, Dry Land Unaffected"),
        (t1 / "TestC1_diag_mat_water_off_V1_sk1_sarovar_path.png", "Task 1C (Simple 1-Layer Diag Mat): 100% Continuous Terrain"),
        (t1 / "TestD2_collision_lit_V1_sk1_sarovar_path.png", "Task 1D (Collision Vis): +15cm Kerb Cliffs & Median Wedge"),
    ], "plate01_task1_rootcause_isolation.png", cols=2)

    # Plate 2: Before vs After Geometry & Collision Stabilization (Sarovar Path + Complex Overlook)
    make_grid([
        (t1 / "TestA_baseline_V1_sk1_sarovar_path.png", "BEFORE (Sarovar Path): Floating Pavement Wing & Median Clash"),
        (t23 / "AfterStab_Lit_V1_sk1_sarovar_path.png", "AFTER (Stabilized): Beveled +7cm Kerbs, 0 Median Clashes, 4-Layer Mat"),
        (t1 / "TestA_baseline_V3_complex_lake_over.png", "BEFORE (Complex): Giant OBB Cube Overhanging Road + Roof Trees"),
        (t23 / "AfterStab_Lit_V3_complex_lake_over.png", "AFTER (Stabilized): Exact Concave Extrusions, 0 Road Overhangs"),
    ], "plate02_before_after_geometry_fix.png", cols=2)

    # Plate 3: Before vs After Standalone -game Runtime (1080p + Fixed Minimap + Weather)
    make_grid([
        (base_d / "SK1_sarovar_path_sunny_sukhna_sarovar_sunny_1.png", "BEFORE (-game Sunny): Invisible Terrain, 3,984 Shaders, 110 Hitches"),
        (t5 / "T5_40kph_sarovar_sunny_40kph_sarovar_1080p_minimap.png", "AFTER (1080p -game 40 km/h): Solid Terrain, 0 Shader Compiles, Sukhna Minimap"),
        (base_d / "SK2_lakefront_monsoon_rain_sukhna_monsoon_rain.png", "BEFORE (-game Monsoon): White Fog Void, Floating Trees, 3,273 Shaders"),
        (t5 / "T5_20kph_lakefront_monsoon_20kph_monsoon_1080p.png", "AFTER (1080p -game Monsoon 20 km/h): Continuous Grounded Terrain & Trees"),
    ], "plate03_before_after_standalone_runtime.png", cols=2)

    # Plate 4: 1080p Multi-Speed Runtime Validation (Walk, 60, 80, 120 km/h)
    make_grid([
        (t5 / "T5_walk_speed_5kph_walk_sarovar_1080p_minimap.png", "1080p Walking (~5 km/h) + Safe Vehicle Exit + Sukhna Minimap"),
        (t5 / "T5_60kph_uttar_marg_golden_60kph_uttar_golden_1080p.png", "1080p 60 km/h Uttar Marg (Golden Hour, Multi-Tile Seam)"),
        (t5 / "T5_80kph_arterial_cruise_80kph_straight_1080p.png", "1080p 80 km/h Arterial Cruise"),
        (t5 / "T5_120kph_highspeed_corridor_120kph_highspeed_1080p.png", "1080p 120 km/h High-Speed Straight Corridor"),
    ], "plate04_task5_1080p_multispeed_validation.png", cols=2)

    # Plate 5: UE 5.3.2 LandscapeCulling LWC Bug Proof (WindowsMedium & AndroidLow ON vs OFF)
    gp = SAVED / "SukhnaStabilization" / "_gpu_cull_proof" / "shots"
    make_grid([
        (gp / "P1_T42_Medium_CullON_shot.png", "UE 5.3.2 GPU Culling ON (Sarovar Medium): 32.4% LWC Void"),
        (gp / "P2_T42_Medium_CullOFF_shot.png", "GPU Culling OFF (Sarovar Medium): 0.02% Void (100% Solid)"),
        (gp / "P3_T47_Medium_CullON_shot.png", "UE 5.3.2 GPU Culling ON (Lakefront Medium): 21.3% LWC Void"),
        (gp / "P4_T47_Medium_CullOFF_shot.png", "GPU Culling OFF (Lakefront Medium): 0.02% Void (100% Solid)"),
    ], "plate05_ue53_landscape_lwc_culling_proof.png", cols=2)


if __name__ == "__main__":
    main()
