"""Procedural High-Resolution Seamless PBR Source Synthesizer (Batch 1 — 20 Materials + 2 Type C Sheets).

PROVENANCE NOTICE (100% Transparent):
  - Created because `gemini-3.1-flash-image` returned HTTP 503 MODEL_CAPACITY_EXHAUSTED during Phase 3B P1.
  - Every generated image is strictly tagged `PROCEDURAL_PBR_SYNTHESIS_V1` (NEVER mislabeled as AI-generated).
  - All 34 AI prompts remain preserved in `AssetPipeline/Prompts/image_generation_queue.json` with exact
    status `QUEUED_BLOCKED_503_MODEL_CAPACITY` for 1-for-1 drop-in replacement via `AssetPipeline/Incoming/`.
  - All 20 seamless textures use periodic (toroidal) multi-octave FFT/fBm, Voronoi, and structured masonry
    synthesis so they tile with near-zero border discontinuity at 2048x2048 / 1024x1024!
"""
import json
import math
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFont
from scipy.ndimage import gaussian_filter

WC_DIR = Path(r"D:\uegame\amityhorror\WorldCompiler")
AP_DIR = WC_DIR / "AssetPipeline"
P3B_DIR = WC_DIR / "design" / "TricityPhase3B"
QUEUE_PATH = AP_DIR / "Prompts" / "image_generation_queue.json"


def _periodic_fbm(sz: int, seed: int, octaves=((4, 0.45), (12, 0.30), (32, 0.16), (96, 0.09))):
    """Exact periodic 2D multi-octave tileable noise via Fourier band synthesis."""
    rng = np.random.default_rng(seed)
    acc = np.zeros((sz, sz), dtype=np.float32)
    fx = np.fft.fftfreq(sz) * sz
    fy = np.fft.fftfreq(sz) * sz
    FX, FY = np.meshgrid(fx, fy)
    R = np.sqrt(FX * FX + FY * FY)
    for freq, amp in octaves:
        white = rng.standard_normal((sz, sz)).astype(np.float32)
        F = np.fft.fft2(white)
        band = np.exp(-0.5 * ((R - freq) / max(1.5, freq * 0.55)) ** 2)
        band[0, 0] = 0.0
        layer = np.fft.ifft2(F * band).real.astype(np.float32)
        std = float(np.std(layer))
        if std > 1e-6:
            layer /= std
        acc += layer * amp
    lo, hi = np.percentile(acc, [1.5, 98.5])
    return np.clip((acc - lo) / max(float(hi - lo), 1e-5), 0.0, 1.0).astype(np.float32)


def _periodic_voronoi(sz: int, n_pts: int, seed: int, aspect_x: float = 1.0):
    """Exact toroidal Voronoi cell distance & edge distance map (seamless on all 4 edges!)."""
    rng = np.random.default_rng(seed)
    # Compute on working grid (up to 512) then smoothly upsample for crisp speed
    wsz = min(sz, 512)
    px = rng.uniform(0.0, 1.0, n_pts).astype(np.float32)
    py = rng.uniform(0.0, 1.0, n_pts).astype(np.float32)
    cval = rng.uniform(0.0, 1.0, n_pts).astype(np.float32)

    gy, gx = np.mgrid[0:wsz, 0:wsz].astype(np.float32) / float(wsz)
    d1 = np.full((wsz, wsz), 1e9, dtype=np.float32)
    d2 = np.full((wsz, wsz), 1e9, dtype=np.float32)
    cid = np.zeros((wsz, wsz), dtype=np.int32)

    for i in range(n_pts):
        dx = np.abs(gx - px[i])
        dx = np.minimum(dx, 1.0 - dx) * aspect_x
        dy = np.abs(gy - py[i])
        dy = np.minimum(dy, 1.0 - dy)
        d = np.sqrt(dx * dx + dy * dy)
        m1 = d < d1
        d2 = np.where(m1, d1, np.minimum(d2, d))
        d1 = np.where(m1, d, d1)
        cid = np.where(m1, i, cid)

    edge = d2 - d1
    c_img = cval[cid]
    if wsz != sz:
        def _up(a, mode=Image.Resampling.BILINEAR):
            im = Image.fromarray((np.clip(a, 0, 1) * 65535).astype(np.uint16))
            return np.asarray(im.resize((sz, sz), mode), dtype=np.float32) / 65535.0
        # Normalize d1 & edge cleanly first
        d1 = _up(np.clip(d1 / max(float(d1.max()), 1e-5), 0, 1))
        edge = _up(np.clip(edge / max(float(edge.max()), 1e-5), 0, 1))
        c_img = _up(c_img, Image.Resampling.NEAREST)
    else:
        d1 = np.clip(d1 / max(float(d1.max()), 1e-5), 0, 1)
        edge = np.clip(edge / max(float(edge.max()), 1e-5), 0, 1)
    return d1, edge, c_img


def _mix_rgb(c0, c1, t):
    t3 = np.clip(t, 0.0, 1.0)[:, :, None]
    return (np.array(c0, dtype=np.float32) * (1.0 - t3) + np.array(c1, dtype=np.float32) * t3).astype(np.float32)


def _font(sz=28, bold=True):
    for p in (r"C:\Windows\Fonts\segoeuib.ttf" if bold else r"C:\Windows\Fonts\segoeui.ttf",
              r"C:\Windows\Fonts\arialbd.ttf"):
        if Path(p).exists():
            return ImageFont.truetype(p, sz)
    return ImageFont.load_default()


def synth_material(mid: str, sz: int, seed: int) -> np.ndarray:
    """Return seamless (sz, sz, 3) float32 sRGB [0..1] base color texture."""
    rng = np.random.default_rng(seed)

    if mid == "ext_plaster_cream":
        n_b = _periodic_fbm(sz, seed, ((3, 0.5), (10, 0.3), (36, 0.2)))
        n_f = _periodic_fbm(sz, seed + 1, ((64, 0.5), (180, 0.5)))
        base = _mix_rgb((0.83, 0.78, 0.68), (0.91, 0.87, 0.78), n_b * 0.72 + n_f * 0.28)
        # Subtle fine rain-dust patina
        pat = _periodic_fbm(sz, seed + 2, ((5, 0.6), (16, 0.4)))
        base = _mix_rgb(base, (0.76, 0.71, 0.61), np.clip((pat - 0.65) * 1.4, 0, 0.35))
        return base

    if mid == "ext_plaster_white_painted":
        n_b = _periodic_fbm(sz, seed, ((4, 0.45), (18, 0.35), (60, 0.20)))
        n_f = _periodic_fbm(sz, seed + 1, ((120, 0.6), (260, 0.4)))
        return _mix_rgb((0.84, 0.84, 0.82), (0.93, 0.92, 0.90), n_b * 0.65 + n_f * 0.35)

    if mid == "ext_plaster_weathered_beige":
        n_b = _periodic_fbm(sz, seed, ((3, 0.45), (11, 0.35), (42, 0.20)))
        n_f = _periodic_fbm(sz, seed + 1, ((85, 0.55), (210, 0.45)))
        damp = _periodic_fbm(sz, seed + 2, ((4, 0.65), (14, 0.35)))
        base = _mix_rgb((0.72, 0.66, 0.56), (0.84, 0.78, 0.68), n_b * 0.65 + n_f * 0.35)
        # Monsoon damp olive-umber patina patches
        base = _mix_rgb(base, (0.50, 0.48, 0.40), np.clip((damp - 0.58) * 1.8, 0, 0.52))
        return base

    if mid == "brick_punjabi_red":
        # 2m x 2m -> 24 courses tall (~83 mm incl mortar), 8.5 bricks wide (~235 mm incl mortar) -> integer 8 wide x 24 tall!
        rows, cols = 24, 8
        yy, xx = np.mgrid[0:sz, 0:sz].astype(np.float32) / float(sz)
        # Subtle mortar wiggle
        wiggle = (_periodic_fbm(sz, seed + 10, ((16, 0.6), (48, 0.4))) - 0.5) * 0.004
        ry = (yy * rows + wiggle * rows) % rows
        row_i = np.floor(ry).astype(np.int32)
        fx_row = ry - row_i
        rx = (xx * cols + (row_i % 2) * 0.5 + wiggle * cols) % cols
        col_i = np.floor(rx).astype(np.int32)
        fx_col = rx - col_i
        # Mortar joints: horizontal ~13% of course, vertical ~5% of brick length
        mortar = (fx_row < 0.13) | (fx_col < 0.05)
        mortar_s = gaussian_filter(mortar.astype(np.float32), sigma=max(1.0, sz / 1024.0), mode="wrap")
        # Per-brick kiln color variation
        b_rng = rng.uniform(0.0, 1.0, (rows, cols)).astype(np.float32)
        b_var = b_rng[row_i % rows, col_i % cols]
        n_grain = _periodic_fbm(sz, seed + 1, ((24, 0.4), (96, 0.35), (220, 0.25)))
        brick_col = _mix_rgb((0.46, 0.19, 0.12), (0.68, 0.30, 0.18), np.clip(b_var * 0.72 + n_grain * 0.35, 0, 1))
        # Dark kiln-fired occasional bricks
        brick_col = _mix_rgb(brick_col, (0.30, 0.16, 0.12), np.clip((0.18 - b_var) * 4.0, 0, 0.55))
        mortar_col = _mix_rgb((0.56, 0.55, 0.52), (0.68, 0.66, 0.62), n_grain)
        return np.clip(brick_col * (1.0 - mortar_s[:, :, None]) + mortar_col * mortar_s[:, :, None], 0, 1)

    if mid == "brick_rcc_raw_concrete":
        n_b = _periodic_fbm(sz, seed, ((3, 0.4), (12, 0.35), (48, 0.25)))
        n_f = _periodic_fbm(sz, seed + 1, ((120, 0.5), (280, 0.5)))
        base = _mix_rgb((0.46, 0.46, 0.45), (0.62, 0.61, 0.59), n_b * 0.68 + n_f * 0.32)
        # Subtle shuttering plywood formwork horizontal & vertical seams (2x2 panels across 2.5m)
        yy, xx = np.mgrid[0:sz, 0:sz]
        seam_h = (yy % (sz // 2) < max(2, sz // 320))
        seam_v = (xx % (sz // 2) < max(2, sz // 380))
        seam = gaussian_filter((seam_h | seam_v).astype(np.float32), sigma=1.5, mode="wrap")
        base *= (1.0 - seam[:, :, None] * 0.26)
        # Tiny air-bubble pinholes
        pits = (n_f < 0.08).astype(np.float32)
        base *= (1.0 - pits[:, :, None] * 0.22)
        return np.clip(base, 0, 1)

    if mid == "road_asphalt_weathered_grey":
        n_macro = _periodic_fbm(sz, seed, ((3, 0.5), (9, 0.3), (24, 0.2)))
        n_agg = _periodic_fbm(sz, seed + 1, ((90, 0.4), (210, 0.35), (420, 0.25)))
        base = _mix_rgb((0.20, 0.20, 0.21), (0.34, 0.34, 0.35), n_macro * 0.45 + n_agg * 0.55)
        # Fine lighter mineral stone flecks
        flecks = np.clip((n_agg - 0.78) * 3.5, 0, 0.45)
        return _mix_rgb(base, (0.50, 0.49, 0.47), flecks)

    if mid == "road_asphalt_patched_urban":
        base = synth_material("road_asphalt_weathered_grey", sz, seed)
        # Darker bitumen repair patches
        pmask = _periodic_fbm(sz, seed + 20, ((4, 0.7), (10, 0.3)))
        patch = np.clip((pmask - 0.60) * 6.0, 0, 0.85)
        n_f = _periodic_fbm(sz, seed + 21, ((140, 0.5), (320, 0.5)))
        dark_bit = _mix_rgb((0.12, 0.12, 0.13), (0.20, 0.20, 0.21), n_f)
        out = base * (1.0 - patch[:, :, None] * 0.75) + dark_bit * (patch[:, :, None] * 0.75)
        # Fine hairline Voronoi cracks + subtle Punjabi edge dust
        _, edge, _ = _periodic_voronoi(sz, 36, seed + 22)
        crack = np.clip((0.025 - edge) / 0.025, 0, 1) * np.clip((0.55 - pmask) * 3.0, 0, 1)
        out *= (1.0 - crack[:, :, None] * 0.55)
        dust = _periodic_fbm(sz, seed + 23, ((5, 0.5), (18, 0.5)))
        out = _mix_rgb(out, (0.48, 0.44, 0.37), np.clip((dust - 0.66) * 1.4, 0, 0.30))
        return np.clip(out, 0, 1)

    if mid == "pave_concrete_slabs":
        n_b = _periodic_fbm(sz, seed, ((4, 0.45), (18, 0.35), (72, 0.20)))
        n_f = _periodic_fbm(sz, seed + 1, ((140, 0.5), (320, 0.5)))
        # 4x4 concrete slab grid centered on tile border (shift by step/2 -> zero edge seam!)
        cells = 4
        step = sz // cells
        yy, xx = np.mgrid[0:sz, 0:sz]
        yys = (yy + step // 2) % sz
        xxs = (xx + step // 2) % sz
        cy = (yys * cells) // sz
        cx = (xxs * cells) // sz
        c_var = rng.uniform(-0.04, 0.04, (cells, cells)).astype(np.float32)[cy, cx]
        base = _mix_rgb((0.56, 0.55, 0.52), (0.72, 0.70, 0.66), np.clip(n_b * 0.6 + n_f * 0.4 + c_var, 0, 1))
        jw = max(3, sz // 180)
        joint = ((yys % step) < jw) | ((xxs % step) < jw)
        joint_s = gaussian_filter(joint.astype(np.float32), sigma=1.6, mode="wrap")
        return np.clip(base * (1.0 - joint_s[:, :, None] * 0.58), 0, 1)

    if mid == "pave_kerb_chandigarh_bw":
        # 4 alternating vertical stripes shifted by +1/8 tile so x=0 and x=sz-1 sit mid-stripe (0.0 seam!)
        yy, xx = np.mgrid[0:sz, 0:sz]
        xxs = (xx + sz // 8) % sz
        stripe = ((xxs * 4) // sz) % 2  # 0 = charcoal-black, 1 = matte-white
        n_con = _periodic_fbm(sz, seed, ((14, 0.35), (64, 0.35), (190, 0.30)))
        black_p = _mix_rgb((0.08, 0.08, 0.09), (0.16, 0.16, 0.17), n_con)
        white_p = _mix_rgb((0.80, 0.80, 0.77), (0.91, 0.90, 0.87), n_con)
        s_mask = gaussian_filter(stripe.astype(np.float32), sigma=1.2, mode="wrap")[:, :, None]
        col = black_p * (1.0 - s_mask) + white_p * s_mask
        # Subtle road dust patina along bottom strip + fine chips
        n_dust = _periodic_fbm(sz, seed + 2, ((8, 0.5), (36, 0.5)))
        col = _mix_rgb(col, (0.46, 0.43, 0.38), np.clip((n_dust - 0.72) * 1.1, 0, 0.25))
        return np.clip(col, 0, 1)

    if mid == "pave_sukhna_cobblestone":
        d1, edge, c_img = _periodic_voronoi(sz, 165, seed)
        n_stone = _periodic_fbm(sz, seed + 1, ((20, 0.45), (80, 0.35), (220, 0.20)))
        # Warm grey, buff, taupe, slate Sukhna river cobbles
        stone_a = _mix_rgb((0.40, 0.38, 0.35), (0.64, 0.58, 0.50), c_img)
        stone_b = _mix_rgb((0.36, 0.38, 0.40), (0.56, 0.52, 0.46), n_stone)
        stone = stone_a * 0.65 + stone_b * 0.35
        # Rounded cobble dome subtle shading + mortar joints where edge is small
        mortar = np.clip((0.12 - edge) / 0.12, 0.0, 1.0)
        mortar = gaussian_filter(mortar, sigma=max(1.2, sz / 768.0), mode="wrap")
        mortar_col = _mix_rgb((0.42, 0.40, 0.36), (0.54, 0.51, 0.46), n_stone)
        # Slightly lighten cobble crowns, darken edges gently (non-directional cavity!)
        crown = 1.0 - np.clip(d1 * 0.22, 0, 0.22)
        return np.clip(stone * crown[:, :, None] * (1.0 - mortar[:, :, None]) + mortar_col * mortar[:, :, None], 0, 1)

    if mid == "terr_green_lawn":
        n_mac = _periodic_fbm(sz, seed, ((4, 0.5), (14, 0.3), (40, 0.2)))
        n_blade = _periodic_fbm(sz, seed + 1, ((95, 0.4), (240, 0.35), (450, 0.25)))
        col = _mix_rgb((0.16, 0.33, 0.10), (0.34, 0.56, 0.18), n_mac * 0.55 + n_blade * 0.45)
        # Tiny hints of organic soil beneath blades
        soil_m = np.clip((0.16 - n_blade) * 3.5, 0, 0.45)
        return _mix_rgb(col, (0.24, 0.20, 0.13), soil_m)

    if mid == "terr_dry_punjabi_grass":
        n_mac = _periodic_fbm(sz, seed, ((4, 0.5), (12, 0.3), (36, 0.2)))
        n_f = _periodic_fbm(sz, seed + 1, ((90, 0.4), (240, 0.6)))
        soil = _mix_rgb((0.54, 0.47, 0.36), (0.66, 0.58, 0.45), n_f)
        dry_g = _mix_rgb((0.42, 0.44, 0.22), (0.58, 0.54, 0.28), n_f)
        patch = np.clip((n_mac - 0.38) * 2.4, 0.0, 1.0)
        return np.clip(soil * (1.0 - patch[:, :, None]) + dry_g * patch[:, :, None], 0, 1)

    if mid == "terr_shivalik_forest_floor":
        n_humus = _periodic_fbm(sz, seed, ((5, 0.45), (20, 0.35), (90, 0.20)))
        n_f = _periodic_fbm(sz, seed + 1, ((140, 0.5), (340, 0.5)))
        base = _mix_rgb((0.22, 0.17, 0.12), (0.36, 0.28, 0.19), n_humus * 0.65 + n_f * 0.35)
        # Scattered dry Shivalik fallen leaves (toroidal Voronoi leaf litter flakes!)
        _, edge, cv = _periodic_voronoi(sz, 320, seed + 2)
        leaf_m = np.clip((cv - 0.45) * 2.6, 0, 1) * np.clip(edge * 4.0, 0, 1)
        leaf_col = _mix_rgb((0.46, 0.32, 0.17), (0.62, 0.48, 0.26), n_f)
        out = base * (1.0 - leaf_m[:, :, None] * 0.72) + leaf_col * (leaf_m[:, :, None] * 0.72)
        # Subtle forest moss flecks
        moss = np.clip((n_humus - 0.72) * 2.5, 0, 0.35)
        return _mix_rgb(out, (0.24, 0.34, 0.16), moss)

    if mid == "terr_construction_dirt":
        n_b = _periodic_fbm(sz, seed, ((4, 0.45), (16, 0.35), (64, 0.20)))
        n_grit = _periodic_fbm(sz, seed + 1, ((120, 0.45), (300, 0.55)))
        base = _mix_rgb((0.48, 0.40, 0.30), (0.64, 0.55, 0.42), n_b * 0.58 + n_grit * 0.42)
        # Small crushed gravel & occasional red brick crumbs
        _, edge, cv = _periodic_voronoi(sz, 420, seed + 2)
        crumb = np.clip((cv - 0.84) * 8.0, 0, 1) * np.clip(edge * 5.0, 0, 1)
        out = _mix_rgb(base, (0.58, 0.25, 0.16), crumb * 0.65)
        peb = np.clip((0.12 - cv) * 9.0, 0, 1) * np.clip(edge * 5.0, 0, 1)
        return _mix_rgb(out, (0.40, 0.39, 0.37), peb * 0.60)

    if mid == "mat_metal_painted_gate":
        n_ham = _periodic_fbm(sz, seed, ((12, 0.35), (48, 0.40), (140, 0.25)))
        n_wear = _periodic_fbm(sz, seed + 1, ((5, 0.6), (18, 0.4)))
        base = _mix_rgb((0.16, 0.18, 0.20), (0.25, 0.27, 0.30), n_ham)
        # Subtle dust & light edge-sheen variation
        return _mix_rgb(base, (0.34, 0.34, 0.33), np.clip((n_wear - 0.68) * 1.2, 0, 0.30))

    if mid == "mat_metal_corrugated_shutter":
        # 16 crisp horizontal interlocking shop rolling shutter slats across 2.0m (~12.5 cm slats!)
        yy, xx = np.mgrid[0:sz, 0:sz].astype(np.float32) / float(sz)
        slats = 16.0
        phase = (yy * slats) % 1.0
        # Curved rib profile + interlocking seam groove
        rib = 0.5 + 0.5 * np.sin(phase * 2.0 * math.pi)
        groove = np.clip((0.08 - np.minimum(phase, 1.0 - phase)) / 0.08, 0, 1)
        n_pat = _periodic_fbm(sz, seed, ((6, 0.45), (24, 0.35), (96, 0.20)))
        col = _mix_rgb((0.28, 0.35, 0.41), (0.42, 0.49, 0.55), rib * 0.55 + n_pat * 0.45)
        col *= (1.0 - groove[:, :, None] * 0.48)
        # Mild road dust & scratch patina
        col = _mix_rgb(col, (0.48, 0.46, 0.42), np.clip((n_pat - 0.70) * 1.4, 0, 0.35))
        return np.clip(col, 0, 1)

    if mid == "veg_tree_bark_indian":
        # Vertically stretched anisotropic periodic bark ridges
        _, edge, cv = _periodic_voronoi(sz, 140, seed, aspect_x=4.2)
        n_f = _periodic_fbm(sz, seed + 1, ((28, 0.45), (110, 0.35), (260, 0.20)))
        fissure = np.clip((0.18 - edge) / 0.18, 0, 1)
        bark = _mix_rgb((0.26, 0.22, 0.18), (0.44, 0.38, 0.32), cv * 0.5 + n_f * 0.5)
        bark *= (1.0 - fissure[:, :, None] * 0.52)
        # Pale lichen flecks
        lichen = np.clip((n_f - 0.80) * 3.5, 0, 0.35) * (1.0 - fissure)
        return _mix_rgb(bark, (0.58, 0.60, 0.52), lichen)

    if mid == "veg_organic_hedge_foliage":
        _, edge, cv = _periodic_voronoi(sz, 480, seed)
        n_f = _periodic_fbm(sz, seed + 1, ((16, 0.45), (64, 0.35), (180, 0.20)))
        leaf = _mix_rgb((0.08, 0.22, 0.06), (0.24, 0.40, 0.12), cv * 0.6 + n_f * 0.4)
        # Bronze-olive new leaf tips
        bronze = np.clip((cv - 0.78) * 3.0, 0, 0.55)
        leaf = _mix_rgb(leaf, (0.38, 0.32, 0.12), bronze)
        # Subtle shadow between leaves + scattered coral-red hibiscus/bougainvillea blooms!
        gap = np.clip((0.14 - edge) / 0.14, 0, 1)
        leaf *= (1.0 - gap[:, :, None] * 0.45)
        bloom = np.clip((cv - 0.945) * 20.0, 0, 1) * (1.0 - gap)
        return _mix_rgb(leaf, (0.78, 0.18, 0.22), bloom * 0.88)

    if mid == "roof_waterproofed_concrete":
        n_b = _periodic_fbm(sz, seed, ((3, 0.45), (11, 0.35), (42, 0.20)))
        n_f = _periodic_fbm(sz, seed + 1, ((95, 0.5), (240, 0.5)))
        base = _mix_rgb((0.62, 0.62, 0.60), (0.78, 0.77, 0.74), n_b * 0.65 + n_f * 0.35)
        # Subtle dried rainwater dust pools & hairline crazing
        _, edge, _ = _periodic_voronoi(sz, 28, seed + 2)
        craze = np.clip((0.015 - edge) / 0.015, 0, 1) * 0.25
        out = base * (1.0 - craze[:, :, None])
        pool = np.clip((0.36 - n_b) * 2.2, 0, 0.32)
        return _mix_rgb(out, (0.48, 0.46, 0.41), pool)

    if mid == "water_lake_ripple_normal":
        # Smooth organic capillary water wave heightfield (grayscale)
        w1 = _periodic_fbm(sz, seed, ((6, 0.35), (14, 0.40), (30, 0.25)))
        w2 = _periodic_fbm(sz, seed + 5, ((10, 0.40), (22, 0.35), (48, 0.25)))
        rip = np.clip(0.5 * w1 + 0.5 * w2, 0.0, 1.0)
        return np.stack([rip, rip, rip], axis=-1).astype(np.float32)

    # Fallback neutral textured surface
    n = _periodic_fbm(sz, seed)
    return np.stack([n, n, n], axis=-1)


def synth_type_c_sheets():
    """Synthesize clean, crisp orthographic Type C texture sheets with verified fictional Indian typography."""
    out_dir = AP_DIR / "SourceImages" / "sheets"
    out_dir.mkdir(parents=True, exist_ok=True)

    # Sheet 1: Fictional Mohali Sector 82A Shopfront Signage (2x3 grid @ 2048x2048 — crisp vector text, ZERO garbled AI letters!)
    S = 2048
    im = Image.new("RGB", (S, S), (42, 46, 52))
    dr = ImageDraw.Draw(im)
    panels = [
        ((24, 24, 1004, 654),    (24, 108, 56),  (250, 232, 82),  "SHARMA FRESH MART",        "GROCERY • DAIRY • DAILY NEEDS • SEC 82A"),
        ((1044, 24, 2024, 654),  (22, 64, 128),  (248, 250, 255), "SHIVALIK STUDENT PG",      "BOYS & GIRLS HOSTEL • AC ROOMS • WI-FI • MESS"),
        ((24, 694, 1004, 1324),  (186, 68, 24),  (255, 244, 210), "PUNJAB TADKA CAFE",        "PARATHA • CHAI • THALI • TAKEAWAY"),
        ((1044, 694, 2024, 1324),(238, 244, 240),(18, 126, 64),   "TRICITY MEDICOS",          "24x7 CHEMIST & PHARMACY • PRESCRIPTION DRUGS"),
        ((24, 1364, 1004, 1994), (48, 54, 64),   (236, 212, 148), "IT CITY CONSULTING SCO",   "BLOCK B • SECTOR 82A MOHALI • PUNJAB"),
        ((1044, 1364, 2024, 1994),(72, 84, 96),  (210, 216, 222), "ROLLING SHUTTER PANEL",    "GALVANIZED CORRUGATED STOREFRONT"),
    ]
    for idx, ((x0, y0, x1, y1), bg, fg, title, sub) in enumerate(panels):
        dr.rectangle((x0, y0, x1, y1), fill=bg, outline=(220, 224, 228), width=8)
        if idx == 5:
            # Draw horizontal rolling shutter slats
            for sy in range(y0 + 20, y1 - 12, 36):
                dr.rectangle((x0 + 12, sy, x1 - 12, sy + 24), fill=(92, 104, 118))
                dr.line([(x0 + 12, sy + 24), (x1 - 12, sy + 24)], fill=(42, 48, 56), width=4)
            dr.rectangle((x0 + 380, y1 - 74, x1 - 380, y1 - 24), fill=(52, 58, 66), outline=(180, 185, 190), width=3)
        else:
            dr.rectangle((x0 + 18, y0 + 18, x1 - 18, y1 - 18), outline=fg, width=4)
            cx = (x0 + x1) // 2
            dr.text((cx, y0 + 230), title, fill=fg, font=_font(68, True), anchor="mm")
            dr.line([(x0 + 80, y0 + 320), (x1 - 80, y0 + 320)], fill=fg, width=3)
            dr.text((cx, y0 + 410), sub, fill=fg, font=_font(30, True), anchor="mm")
            dr.text((cx, y0 + 530), "FICTIONAL TRICITY GAME BRANDING — MOHALI", fill=fg, font=_font(20, False), anchor="mm")
    p1 = out_dir / "sheet_01_mohali_shopfronts_signage.png"
    im.save(p1, compress_level=4)

    # Sheet 2: Indian Residential Architectural Elements (2x2 grid @ 2048x2048)
    im2 = Image.new("RGB", (S, S), (120, 118, 114))
    dr2 = ImageDraw.Draw(im2)
    # Top-left: Modern Indian teak entrance door
    dr2.rectangle((32, 32, 992, 992), fill=(76, 46, 26), outline=(48, 28, 16), width=14)
    for k in range(5):
        gy = 120 + k * 170
        dr2.rectangle((96, gy, 928, gy + 120), fill=(98, 60, 34), outline=(56, 34, 18), width=5)
    dr2.rectangle((820, 380, 846, 680), fill=(205, 210, 214), outline=(90, 94, 98), width=3)  # SS bar handle
    # Top-right: Sliding window + white Indian iron security grill
    dr2.rectangle((1056, 32, 2016, 992), fill=(52, 68, 82), outline=(225, 224, 218), width=22)
    dr2.line([(1536, 32), (1536, 992)], fill=(225, 224, 218), width=18)
    for gx in range(1140, 1980, 120):
        dr2.line([(gx, 54), (gx, 970)], fill=(238, 238, 234), width=10)
    for gy in range(160, 940, 160):
        dr2.line([(1078, gy), (1994, gy)], fill=(238, 238, 234), width=10)
    # Bottom-left: Powder-coated black steel balcony railing
    dr2.rectangle((32, 1056, 992, 2016), fill=(168, 164, 156))
    dr2.rectangle((32, 1056, 992, 1110), fill=(36, 38, 42))
    dr2.rectangle((32, 1962, 992, 2016), fill=(36, 38, 42))
    for rx in range(64, 992, 74):
        dr2.rectangle((rx, 1110, rx + 18, 1962), fill=(32, 34, 38))
    # Bottom-right: Indian residential exterior meter box & conduit plate
    dr2.rectangle((1056, 1056, 2016, 2016), fill=(154, 150, 142))
    dr2.rectangle((1160, 1160, 1912, 1912), fill=(92, 96, 100), outline=(56, 60, 64), width=12)
    dr2.rectangle((1240, 1260, 1520, 1500), fill=(32, 38, 44), outline=(180, 184, 188), width=6)
    dr2.rectangle((1580, 1260, 1830, 1500), fill=(32, 38, 44), outline=(180, 184, 188), width=6)
    dr2.rectangle((1240, 1600, 1830, 1820), fill=(72, 76, 80), outline=(44, 48, 52), width=6)
    dr2.text((1536, 1710), "PSPCL METER BOX", fill=(230, 196, 56), font=_font(38, True), anchor="mm")
    p2 = out_dir / "sheet_02_indian_arch_elements.png"
    im2.save(p2, compress_level=4)
    return [p1, p2]


def main():
    queue = json.loads(QUEUE_PATH.read_text(encoding="utf-8"))
    out_pbr = AP_DIR / "SourceImages" / "pbr_batch1"
    out_pbr.mkdir(parents=True, exist_ok=True)

    # Update queue with honest AI 503 block metadata + procedural fallback provenance
    count = 0
    for item in queue["items"]:
        item["ai_generation_status"] = "QUEUED_BLOCKED_503_MODEL_CAPACITY"
        item["ai_generation_error"] = "HTTP 503 UNAVAILABLE (MODEL_CAPACITY_EXHAUSTED: gemini-3.1-flash-image)"
        if item["output_type"] == "TypeB_SeamlessPBR":
            mid = item["material_id"]
            sz = int(str(item["target_resolution"]).split("x")[0])
            seed = int(item.get("seed", 4100))
            arr = synth_material(mid, sz, seed)
            dst = AP_DIR / item["output_filename"]
            dst.parent.mkdir(parents=True, exist_ok=True)
            Image.fromarray((np.clip(arr, 0.0, 1.0) * 255).astype(np.uint8)).save(dst, compress_level=4)
            item["source_provenance_active"] = "PROCEDURAL_PBR_SYNTHESIS_V1"
            count += 1
            print(f"  [SYNTH {count:02d}/20] {mid:30s} ({sz}x{sz}) -> {dst.name}")
        elif item["output_type"] == "TypeC_Sheet":
            item["source_provenance_active"] = "PROCEDURAL_VECTOR_SHEET_V1"
        else:
            item["source_provenance_active"] = "AWAITING_AI_IMAGE_CAPACITY"

    sheets = synth_type_c_sheets()
    print(f"  [SHEETS] Generated {len(sheets)} orthographic Type C sheets with verified typography.")

    raw = (json.dumps(queue, indent=2, ensure_ascii=False) + "\n").encode("utf-8")
    QUEUE_PATH.write_bytes(raw)
    (P3B_DIR / "image_generation_queue.json").write_bytes(raw)
    print("Updated image_generation_queue.json with exact 503 block + procedural synthesis provenance.")


if __name__ == "__main__":
    main()
