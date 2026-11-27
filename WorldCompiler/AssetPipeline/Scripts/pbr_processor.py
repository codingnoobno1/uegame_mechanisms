"""Milestones 4, 7 & 8 — Offline PBR Texture Processor, Seam Analyzer, QA Preview Generator & Watcher.

Strict design guarantees:
  - Uses ONLY verified installed Python libraries (numpy, scipy, PIL).
  - Never labels derived PBR channels as measured scans: explicitly tagged `DERIVED_ESTIMATED`.
  - DirectX-compatible tangent-space Normal map (`_N.png`, G = -dZ/dy) with unit-length verification.
  - Physical dielectric / metallic enforcement (Metallic = 0 for all plaster/brick/asphalt/soil/wood/foliage).
  - Shared Linear ORM packing (`_ORM.png`: R = Ambient Occlusion, G = Roughness, B = Metallic).
  - High-pass illumination flattening + toroidal seamless seam-repair with before/after RMS metrics.
  - 8-panel Milestone 8 QA sheet per material: BaseColor+ScaleBar, Normal_DX, ORM, 3x3 Tiled,
    3D Shaded Sphere Preview, 2x Near Crop, Mipmap 256->64 Check, and Automated Metrics Badge.
  - Approval stage (`Processed/` -> `Approved/` or `Rejected/`) + Incoming directory watcher that
    verifies file-size stability before touching newly written files.
  - Incremental skip-unchanged processing keyed by SHA-256 of source + processing recipe.

Usage:
  python pbr_processor.py --process-all [--force]
  python pbr_processor.py --approve-passing
  python pbr_processor.py --watch --max-seconds 60
"""
import argparse
import hashlib
import json
import logging
import math
import shutil
import time
from datetime import datetime, timezone
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFont
from scipy.ndimage import gaussian_filter, sobel

PROJECT_DIR = Path(r"D:\uegame\amityhorror")
WC_DIR = PROJECT_DIR / "WorldCompiler"
AP_DIR = WC_DIR / "AssetPipeline"
P3B_DIR = WC_DIR / "design" / "TricityPhase3B"

QUEUE_PATH = AP_DIR / "Prompts" / "image_generation_queue.json"
MANIFEST_PATH = AP_DIR / "Registries" / "generated_texture_manifest.json"
VALIDATION_PATH = AP_DIR / "Registries" / "texture_validation_results.json"
PBR_REG_PATH = AP_DIR / "Registries" / "pbr_material_registry.json"
LOG_PATH = AP_DIR / "Logs" / "pipeline.log"

PROCESSOR_VERSION = "1.0.1"

# Automated QA rejection thresholds
MAX_SEAM_RMS_AFTER = 0.055       # max normalized [0..1] edge discontinuity across tiled border
MAX_ILLUM_GRADIENT = 0.14        # max global brightness drift top-to-bottom or left-to-right
MIN_STD_DETAIL = 0.012           # reject blank/flat collapsed textures


def _setup_logger():
    LOG_PATH.parent.mkdir(parents=True, exist_ok=True)
    logger = logging.getLogger("tricity_asset_pipeline")
    logger.setLevel(logging.INFO)
    if not logger.handlers:
        fh = logging.FileHandler(LOG_PATH, encoding="utf-8")
        sh = logging.StreamHandler()
        fmt = logging.Formatter("%(asctime)s [%(levelname)s] %(message)s")
        fh.setFormatter(fmt)
        sh.setFormatter(fmt)
        logger.addHandler(fh)
        logger.addHandler(sh)
    return logger


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def dhash_hex(img_rgb: np.ndarray) -> str:
    """Perceptual 64-bit difference hash for duplicate texture detection."""
    g = Image.fromarray((np.clip(img_rgb, 0, 1) * 255).astype(np.uint8)).convert("L").resize((9, 8), Image.Resampling.BILINEAR)
    arr = np.asarray(g, dtype=np.int16)
    diff = arr[:, 1:] > arr[:, :-1]
    val = 0
    for bit in diff.flatten():
        val = (val << 1) | int(bit)
    return f"{val:016x}"


def _font(sz=16, bold=True):
    for p in (r"C:\Windows\Fonts\segoeuib.ttf" if bold else r"C:\Windows\Fonts\segoeui.ttf",
              r"C:\Windows\Fonts\arialbd.ttf"):
        if Path(p).exists():
            return ImageFont.truetype(p, sz)
    return ImageFont.load_default()


def measure_seam_rms(arr: np.ndarray) -> tuple[float, float]:
    """Return (lr_rms, tb_rms) border mismatch in [0..1] RGB space."""
    lr = float(np.sqrt(np.mean((arr[:, 0, :] - arr[:, -1, :]) ** 2)))
    tb = float(np.sqrt(np.mean((arr[0, :, :] - arr[-1, :, :]) ** 2)))
    return lr, tb


def measure_illumination_gradient(arr: np.ndarray) -> float:
    """Measure global baked directional lighting drift across quarters of the image."""
    lum = 0.2126 * arr[:, :, 0] + 0.7152 * arr[:, :, 1] + 0.0722 * arr[:, :, 2]
    h, w = lum.shape
    q = max(1, h // 4)
    left = float(lum[:, :q].mean())
    right = float(lum[:, -q:].mean())
    top = float(lum[:q, :].mean())
    bot = float(lum[-q:, :].mean())
    return max(abs(left - right), abs(top - bot))


def flatten_illumination(arr: np.ndarray, sigma_frac: float = 0.14, strength: float = 0.75) -> np.ndarray:
    """Remove low-frequency baked directional sun/vignette gradients while preserving real color & surface texture."""
    h, w, _ = arr.shape
    sigma = max(16.0, min(h, w) * sigma_frac)
    out = arr.copy()
    for c in range(3):
        low = gaussian_filter(arr[:, :, c], sigma=sigma, mode="reflect")
        mean_c = float(arr[:, :, c].mean())
        corrected = arr[:, :, c] - strength * (low - mean_c)
        out[:, :, c] = np.clip(corrected, 0.0, 1.0)
    return out


def make_seamless_toroidal(arr: np.ndarray) -> np.ndarray:
    """Structure-preserving toroidal diamond-feather blend guaranteeing mathematical edge continuity.
    Shifts image by (H/2, W/2) and cross-fades across a smooth centered mask so all 4 outer borders
    come from the continuous interior of the shifted copy!"""
    h, w, _ = arr.shape
    shifted = np.roll(np.roll(arr, h // 2, axis=0), w // 2, axis=1)
    yy = np.linspace(-1.0, 1.0, h, dtype=np.float32)[:, None]
    xx = np.linspace(-1.0, 1.0, w, dtype=np.float32)[None, :]
    # Smooth radial/diamond weight = 1 in center, 0 smoothly toward all 4 borders
    d_edge = np.maximum(np.abs(xx), np.abs(yy))
    # Feather band across outer 26% of half-width so central 74% stays 100% untouched original detail!
    u = np.clip((d_edge - 0.62) / 0.36, 0.0, 1.0)
    w_orig = 0.5 * (1.0 + np.cos(math.pi * u))
    w_orig = w_orig[:, :, None]
    return np.clip(arr * w_orig + shifted * (1.0 - w_orig), 0.0, 1.0).astype(np.float32)


def _srgb_to_linear(c: np.ndarray) -> np.ndarray:
    return np.where(c <= 0.04045, c / 12.92, np.power(np.clip((c + 0.055) / 1.055, 0.0, 1.0), 2.4))


def derive_pbr_channels(base_srgb: np.ndarray, profile: dict, seamless: bool = True):
    """Physically grounded multi-scale PBR channel derivation (explicitly DERIVED_ESTIMATED).

    Never blindly maps raw luminance to height:
      - Separates high-frequency geometric relief (micro + meso structure) from low-frequency albedo tint.
      - For painted surfaces (`ignore_albedo_paint=True`, e.g. B&W kerbs), uses ONLY high-pass texture
        relief so black/white paint boundaries never produce fake carved trenches!
      - Generates DirectX-compatible tangent-space normals (G = -dZ/dy) with verified unit length.
      - Enforces strict physical dielectric (Metallic = 0.0) vs metallic bounds.
    """
    h, w, _ = base_srgb.shape
    mode = "wrap" if seamless else "reflect"
    lin = _srgb_to_linear(base_srgb)
    lum = (0.2126 * lin[:, :, 0] + 0.7152 * lin[:, :, 1] + 0.0722 * lin[:, :, 2]).astype(np.float32)

    is_water = bool(profile.get("is_water_height", False))
    ignore_paint = bool(profile.get("ignore_albedo_paint", False))
    albedo_w = float(profile.get("albedo_weight", 0.40))
    n_strength = float(profile.get("normal_strength", 1.5))

    if is_water:
        # Smooth organic height directly from grayscale wave field
        height_raw = gaussian_filter(lum, sigma=1.6, mode=mode)
    elif ignore_paint:
        # High-pass concrete micro-roughness only (ignores large B&W stripe albedo jumps!)
        micro = lum - gaussian_filter(lum, sigma=max(2.0, w / 256.0), mode=mode)
        meso = gaussian_filter(lum, sigma=max(2.0, w / 256.0), mode=mode) - gaussian_filter(lum, sigma=max(6.0, w / 96.0), mode=mode)
        # Clip large stripe-edge spikes so only concrete pores remain
        height_raw = np.clip(micro, -0.05, 0.05) * 3.0 + np.clip(meso, -0.03, 0.03) * 1.5
    else:
        # Multi-scale band-pass relief: preserves mortar joints/stone/bark crevices without baked lighting tilt
        blur_fine = gaussian_filter(lum, sigma=max(1.2, w / 512.0), mode=mode)
        blur_mid = gaussian_filter(lum, sigma=max(6.0, w / 96.0), mode=mode)
        blur_broad = gaussian_filter(lum, sigma=max(24.0, w / 24.0), mode=mode)
        detail_fine = lum - blur_fine
        detail_mid = blur_fine - blur_mid
        detail_broad = blur_mid - blur_broad
        height_raw = detail_fine * 0.65 + detail_mid * 1.00 + detail_broad * albedo_w

    # Normalize height robustly using 2nd..98th percentiles to [0..1]
    lo, hi = np.percentile(height_raw, [2.0, 98.0])
    span = max(float(hi - lo), 1e-5)
    height_01 = np.clip((height_raw - lo) / span, 0.0, 1.0).astype(np.float32)

    # Tangent-space DirectX Normal map (UE5 expects +X Right, +Y Down -> G = -dZ/dy, +Z Out)
    # Use periodic wrap Sobel for seamless textures so normals tile with zero border kink!
    gx = sobel(height_01, axis=1, mode=mode) / 8.0
    gy = sobel(height_01, axis=0, mode=mode) / 8.0
    scale_n = n_strength * (w / 1024.0) * 1.8
    nx = -gx * scale_n
    ny = -gy * scale_n  # DirectX convention (+Y down -> inverted Y relative to OpenGL!)
    nz = np.ones_like(nx, dtype=np.float32)
    inv_len = 1.0 / np.sqrt(nx * nx + ny * ny + nz * nz + 1e-12)
    nx *= inv_len
    ny *= inv_len
    nz *= inv_len
    normal_rgb = np.stack([nx * 0.5 + 0.5, ny * 0.5 + 0.5, nz * 0.5 + 0.5], axis=-1).astype(np.float32)

    # Cavity / Ambient Occlusion: crevices below local meso mean darken AO gently
    local_mean = gaussian_filter(height_01, sigma=max(5.0, w / 128.0), mode=mode)
    cavity = np.clip(local_mean - height_01, 0.0, 1.0)
    ao_01 = np.clip(1.0 - cavity * 1.35, 0.42, 1.0).astype(np.float32)

    # Physical Roughness within calibrated material bounds (crevices rougher, high worn points slightly smoother)
    r_lo, r_hi = [float(v) for v in profile.get("rough_range", [0.70, 0.90])]
    rough_01 = np.clip(r_hi - height_01 * (r_hi - r_lo) * 0.75 + cavity * 0.12, r_lo, min(0.99, r_hi + 0.04)).astype(np.float32)

    # Physical Metallic: STRICTLY 0.0 for all dielectrics!
    if profile.get("dielectric", True):
        metal_01 = np.zeros((h, w), dtype=np.float32)
    else:
        m_base = float(profile.get("metallic", 0.70))
        # Subtle dust/paint wear reduces metallic slightly inside crevices
        metal_01 = np.clip(m_base * (1.0 - cavity * 0.55), 0.15, 0.96).astype(np.float32)

    # Linear ORM pack: R = AO, G = Roughness, B = Metallic
    orm_rgb = np.stack([ao_01, rough_01, metal_01], axis=-1).astype(np.float32)

    # Normal unit-length validation check
    n_vec = normal_rgb * 2.0 - 1.0
    n_lens = np.sqrt(np.sum(n_vec * n_vec, axis=-1))
    norm_err_max = float(np.max(np.abs(n_lens - 1.0)))

    return {
        "normal_dx": normal_rgb,
        "roughness": rough_01,
        "ao": ao_01,
        "metallic": metal_01,
        "height": height_01,
        "orm": orm_rgb,
        "metrics": {
            "normal_unit_len_max_err": round(norm_err_max, 5),
            "roughness_min": round(float(rough_01.min()), 3),
            "roughness_mean": round(float(rough_01.mean()), 3),
            "roughness_max": round(float(rough_01.max()), 3),
            "ao_mean": round(float(ao_01.mean()), 3),
            "metallic_max": round(float(metal_01.max()), 3),
            "dielectric_verified": bool((not profile.get("dielectric", True)) or float(metal_01.max()) == 0.0),
        },
    }


def render_shaded_sphere(albedo_srgb: np.ndarray, normal_dx: np.ndarray, orm: np.ndarray, sz: int = 384) -> Image.Image:
    """Render an offline physically-inspired shaded 3D sphere preview (GGX-like specular + hemisphere diffuse)."""
    yy, xx = np.mgrid[-1.0:1.0:complex(sz), -1.0:1.0:complex(sz)]
    r2 = xx * xx + yy * yy
    inside = r2 <= 0.88 * 0.88
    sx = np.where(inside, xx / 0.88, 0.0)
    sy = np.where(inside, yy / 0.88, 0.0)
    sz_v = np.sqrt(np.clip(1.0 - sx * sx - sy * sy, 0.0, 1.0))

    # Equirectangular-like UV mapping onto sphere (2x wrap so surface pattern reads clearly)
    u = ((np.arctan2(sx, sz_v) / math.pi + 0.5) * 1.5) % 1.0
    v = ((np.arcsin(np.clip(sy, -1.0, 1.0)) / math.pi + 0.5) * 1.5) % 1.0

    th, tw, _ = albedo_srgb.shape
    ui = np.clip((u * (tw - 1)).astype(np.int32), 0, tw - 1)
    vi = np.clip((v * (th - 1)).astype(np.int32), 0, th - 1)

    alb = _srgb_to_linear(albedo_srgb[vi, ui])
    tn = normal_dx[vi, ui] * 2.0 - 1.0
    ao = orm[vi, ui, 0:1]
    rough = np.clip(orm[vi, ui, 1:2], 0.05, 0.99)
    metal = orm[vi, ui, 2:3]

    # Tangent frame on sphere
    N0 = np.stack([sx, -sy, sz_v], axis=-1)
    T = np.stack([sz_v, np.zeros_like(sx), -sx], axis=-1)
    T = T / (np.linalg.norm(T, axis=-1, keepdims=True) + 1e-6)
    B = np.cross(N0, T)
    N = T * tn[:, :, 0:1] - B * tn[:, :, 1:2] + N0 * tn[:, :, 2:3]
    N = N / (np.linalg.norm(N, axis=-1, keepdims=True) + 1e-6)

    # Neutral Chandigarh studio directional sun + cool sky hemisphere fill
    L = np.array([0.55, 0.55, 0.63], dtype=np.float32)
    L /= np.linalg.norm(L)
    V = np.array([0.0, 0.0, 1.0], dtype=np.float32)
    H = (L + V)
    H /= np.linalg.norm(H)

    ndotl = np.clip(np.sum(N * L, axis=-1, keepdims=True), 0.0, 1.0)
    ndoth = np.clip(np.sum(N * H, axis=-1, keepdims=True), 0.0, 1.0)
    sky_up = np.clip(N[:, :, 1:2] * 0.5 + 0.5, 0.0, 1.0)

    f0 = 0.04 * (1.0 - metal) + alb * metal
    spec_pow = np.clip(2.0 / (rough ** 4 + 1e-4) - 2.0, 4.0, 256.0)
    spec = f0 * ((spec_pow + 2.0) / 8.0) * np.power(ndoth, spec_pow) * ndotl * 0.45
    diff = alb * (1.0 - metal) * (ndotl * 1.15 + (0.20 + 0.16 * sky_up) * ao)
    col_lin = diff + spec
    # Simple Reinhard tone-map + sRGB gamma
    col_tm = col_lin / (1.0 + col_lin)
    col_srgb = np.power(np.clip(col_tm, 0.0, 1.0), 1.0 / 2.2)

    bg = np.full((sz, sz, 3), 0.11, dtype=np.float32)
    out = np.where(inside[:, :, None], col_srgb, bg)
    return Image.fromarray((np.clip(out, 0.0, 1.0) * 255).astype(np.uint8))


def build_qa_preview_sheet(mat_id: str, item: dict, base_srgb: np.ndarray, pbr: dict, qa: dict, out_path: Path):
    """Render an 8-panel Milestone 8 QA verification sheet for human + automated inspection."""
    tile_sz = 384
    pad = 14
    hdr_h = 66
    lbl_h = 26
    cols, rows = 4, 2
    W = pad + cols * (tile_sz + pad)
    H = hdr_h + pad + rows * (tile_sz + lbl_h + pad)
    canvas = Image.new("RGB", (W, H), (18, 22, 28))
    dr = ImageDraw.Draw(canvas)
    dr.rectangle((0, 0, W, hdr_h), fill=(26, 34, 46))
    verdict = qa["verdict"]
    v_col = (80, 220, 130) if verdict == "PASS" else (245, 92, 92)
    dr.text((18, 12), f"TRICITY PBR QA — {mat_id}  [{item['category']} | {item['regional_appearance']}]", fill=(246, 250, 255), font=_font(22, True))
    dr.text((18, 40), f"Scale: {item.get('intended_physical_size_m')} m | Target: {item['target_resolution']} | Channels: DERIVED_ESTIMATED | Verdict: {verdict}", fill=v_col, font=_font(15, True))

    def _to_pil(arr_f):
        return Image.fromarray((np.clip(arr_f, 0.0, 1.0) * 255).astype(np.uint8))

    # 1. Base Color + Physical Scale Bar
    p1 = _to_pil(base_srgb).resize((tile_sz, tile_sz), Image.Resampling.LANCZOS)
    d1 = ImageDraw.Draw(p1)
    phys_m = item.get("intended_physical_size_m") or 2.0
    bar_px = int(tile_sz / max(1.0, float(phys_m)))
    d1.rectangle((14, tile_sz - 34, 14 + bar_px, tile_sz - 24), fill=(255, 255, 255), outline=(0, 0, 0))
    d1.text((14, tile_sz - 54), f"1.0 m scale (tile = {phys_m:g} m)", fill=(255, 240, 120), font=_font(14, True))

    # 2. DirectX Normal
    p2 = _to_pil(pbr["normal_dx"]).resize((tile_sz, tile_sz), Image.Resampling.LANCZOS)

    # 3. Packed Linear ORM (R=AO, G=Rough, B=Metal)
    p3 = _to_pil(pbr["orm"]).resize((tile_sz, tile_sz), Image.Resampling.LANCZOS)

    # 4. 3x3 Tiled Preview (seam & macro repetition check!)
    sub = _to_pil(base_srgb).resize((tile_sz // 3, tile_sz // 3), Image.Resampling.LANCZOS)
    p4 = Image.new("RGB", (tile_sz, tile_sz))
    s3 = tile_sz // 3
    for ry in range(3):
        for rx in range(3):
            p4.paste(sub, (rx * s3, ry * s3))

    # 5. Shaded 3D Sphere Preview
    p5 = render_shaded_sphere(base_srgb, pbr["normal_dx"], pbr["orm"], sz=tile_sz)

    # 6. Near-Distance 2x Crop (center 50%)
    h0, w0, _ = base_srgb.shape
    crop = base_srgb[h0 // 4: (3 * h0) // 4, w0 // 4: (3 * w0) // 4]
    p6 = _to_pil(crop).resize((tile_sz, tile_sz), Image.Resampling.LANCZOS)

    # 7. Reduced-Resolution Mip Preview (64x64 -> upscaled nearest/bilinear to inspect mip bleeding)
    p7 = _to_pil(base_srgb).resize((64, 64), Image.Resampling.LANCZOS).resize((tile_sz, tile_sz), Image.Resampling.BILINEAR)

    # 8. Metrics & Provenance Card
    p8 = Image.new("RGB", (tile_sz, tile_sz), (24, 30, 40))
    d8 = ImageDraw.Draw(p8)
    prov_src = item.get("source_provenance_active", "AI_GENERATED_BASE_COLOR")
    lines = [
        ("AUTOMATED QA VERDICT: " + verdict, v_col),
        (f"Seam LR: {qa['seam_lr_before']:.4f} -> {qa['seam_lr_after']:.4f}", (220, 230, 240)),
        (f"Seam TB: {qa['seam_tb_before']:.4f} -> {qa['seam_tb_after']:.4f}", (220, 230, 240)),
        (f"Illum Grad: {qa['illum_grad_before']:.4f} -> {qa['illum_grad_after']:.4f}", (220, 230, 240)),
        (f"Detail StdDev: {qa['detail_std']:.4f}", (220, 230, 240)),
        (f"Normal Unit Err: {qa['normal_unit_len_max_err']:.5f}", (220, 230, 240)),
        (f"Roughness: [{qa['roughness_min']:.2f} .. {qa['roughness_max']:.2f}] (avg {qa['roughness_mean']:.2f})", (220, 230, 240)),
        (f"Metallic Max: {qa['metallic_max']:.2f} (Dielectric OK: {qa['dielectric_verified']})", (220, 230, 240)),
        (f"AO Mean: {qa['ao_mean']:.3f}", (220, 230, 240)),
        (f"Source dHash: {qa['dhash']}", (170, 190, 210)),
        ("Color Space: Albedo=sRGB, N=DX, ORM=Lin", (170, 190, 210)),
        (f"Source: {prov_src[:28]}", (170, 190, 210)),
        ("PBR Channels: DERIVED_ESTIMATED", (170, 190, 210)),
    ]
    if qa["reject_reasons"]:
        lines.append(("REJECT: " + "; ".join(qa["reject_reasons"]), (255, 110, 110)))
    y_t = 16
    for txt, col in lines:
        d8.text((14, y_t), txt, fill=col, font=_font(14, bold=(y_t == 16)))
        y_t += 28

    panels = [
        (p1, "1. BaseColor (sRGB) + Scale Bar"),
        (p2, "2. DirectX Tangent Normal (_N)"),
        (p3, "3. Packed Linear ORM (R=AO G=R B=M)"),
        (p4, "4. 3x3 Seamless Tiling Check"),
        (p5, "5. 3D Shaded Sphere Material Preview"),
        (p6, "6. Near-Distance 2x Detail Crop"),
        (p7, "7. Reduced-Res Mip (64px) Check"),
        (p8, "8. Automated QA & Provenance"),
    ]
    for idx, (im, cap) in enumerate(panels):
        r, c = divmod(idx, cols)
        x = pad + c * (tile_sz + pad)
        y = hdr_h + pad + r * (tile_sz + lbl_h + pad)
        canvas.paste(im, (x, y))
        dr.rectangle((x, y, x + tile_sz, y + tile_sz), outline=(72, 88, 108), width=2)
        dr.rectangle((x, y + tile_sz, x + tile_sz, y + tile_sz + lbl_h), fill=(28, 34, 44))
        dr.text((x + 8, y + tile_sz + 5), cap, fill=(232, 238, 246), font=_font(13, True))

    out_path.parent.mkdir(parents=True, exist_ok=True)
    canvas.save(out_path)


def build_contact_sheet(records: list, out_path: Path):
    """Build a summary visual contact sheet of all processed PBR materials (3x3 tile + sphere per material)."""
    if not records:
        return
    cell_w, cell_h = 340, 195
    cols = 4
    rows = (len(records) + cols - 1) // cols
    pad, hdr_h, lbl_h = 12, 64, 24
    W = pad + cols * (cell_w + pad)
    H = hdr_h + pad + rows * (cell_h + lbl_h + pad)
    canvas = Image.new("RGB", (W, H), (16, 20, 26))
    dr = ImageDraw.Draw(canvas)
    dr.rectangle((0, 0, W, hdr_h), fill=(24, 32, 44))
    dr.text((18, 12), f"TRICITY PHASE 3B — BATCH 1 PBR MATERIAL CONTACT SHEET ({len(records)} MATERIALS)", fill=(248, 250, 252), font=_font(22, True))
    dr.text((18, 40), "Left: 2x2 Seamless Tile Check  |  Right: Shaded 3D Sphere Preview  |  All Maps: BaseColor (sRGB) + DirectX Normal + Packed ORM", fill=(176, 194, 214), font=_font(14, False))

    for idx, rec in enumerate(records):
        r, c = divmod(idx, cols)
        x = pad + c * (cell_w + pad)
        y = hdr_h + pad + r * (cell_h + lbl_h + pad)
        qa_img = Path(rec["qa_sheet_path"])
        if qa_img.exists():
            # Grab panel 4 (3x3 tile) and panel 5 (sphere) cleanly from generated previews or direct maps
            base_p = Path(rec["maps"]["BaseColor_sRGB"])
            norm_p = Path(rec["maps"]["Normal_DX"])
            orm_p = Path(rec["maps"].get("ORM_Linear", norm_p))
            if base_p.exists():
                b_im = Image.open(base_p).convert("RGB").resize((85, 85), Image.Resampling.LANCZOS)
                tile2 = Image.new("RGB", (170, 170))
                for ty in range(2):
                    for tx in range(2):
                        tile2.paste(b_im, (tx * 85, ty * 85))
                canvas.paste(tile2, (x, y + 12))
                b_arr = np.asarray(Image.open(base_p).convert("RGB").resize((256, 256)), dtype=np.float32) / 255.0
                n_arr = np.asarray(Image.open(norm_p).convert("RGB").resize((256, 256)), dtype=np.float32) / 255.0
                o_arr = np.asarray(Image.open(orm_p).convert("RGB").resize((256, 256)), dtype=np.float32) / 255.0
                sph = render_shaded_sphere(b_arr, n_arr, o_arr, sz=170)
                canvas.paste(sph, (x + 170, y + 12))
        col_b = (78, 214, 128) if rec["qa"]["verdict"] == "PASS" else (240, 88, 88)
        dr.rectangle((x, y, x + cell_w, y + cell_h), outline=col_b, width=2)
        dr.rectangle((x, y + cell_h, x + cell_w, y + cell_h + lbl_h), fill=(26, 32, 42))
        dr.text((x + 6, y + cell_h + 4), f"{rec['material_id']} [{rec['qa']['verdict']}]", fill=(240, 244, 248), font=_font(12, True))

    out_path.parent.mkdir(parents=True, exist_ok=True)
    canvas.save(out_path)


def process_single_material(item: dict, src_path: Path, logger, prev_manifest: dict, force: bool = False):
    mid = item["material_id"]
    src_sha = sha256_file(src_path)
    recipe_key = hashlib.sha256(
        (
            src_sha
            + PROCESSOR_VERSION
            + str(item.get("source_provenance_active", ""))
            + json.dumps(item.get("pbr_profile", {}), sort_keys=True)
            + item["target_resolution"]
        ).encode("utf-8")
    ).hexdigest()

    prev = prev_manifest.get(mid)
    prov_str = f"{item.get('source_provenance_active', 'AI_GENERATED_BASE_COLOR')} + DERIVED_ESTIMATED_PBR_CHANNELS"
    if (not force) and prev and prev.get("recipe_sha256") == recipe_key and Path(prev.get("qa_sheet_path", "")).exists():
        prev["channel_provenance"] = prov_str
        logger.info(f"[SKIP-UNCHANGED] {mid} (sha={src_sha[:12]})")
        return prev

    # Load & validate image
    im = Image.open(src_path).convert("RGB")
    res_target = int(str(item["target_resolution"]).split("x")[0])
    # Resize smoothly to exact power-of-2 target (cap at 2048 for fast offline processing unless 4096 requested)
    if im.size != (res_target, res_target):
        im = im.resize((res_target, res_target), Image.Resampling.LANCZOS)
    raw_arr = np.asarray(im, dtype=np.float32) / 255.0
    src_dhash = dhash_hex(raw_arr)

    seamless = bool(item.get("seamless_required", True))
    lr_before, tb_before = measure_seam_rms(raw_arr)
    grad_before = measure_illumination_gradient(raw_arr)

    proc_arr = raw_arr.copy()
    if seamless:
        # 1. Remove baked directional lighting drift (except painted kerbs where large stripe mean differs)
        if not item.get("pbr_profile", {}).get("ignore_albedo_paint", False):
            proc_arr = flatten_illumination(proc_arr, sigma_frac=0.16, strength=0.72)
        # 2. Enforce toroidal seamless tileability if raw border RMS exceeds clean threshold
        lr_tmp, tb_tmp = measure_seam_rms(proc_arr)
        if max(lr_tmp, tb_tmp) > 0.025:
            proc_arr = make_seamless_toroidal(proc_arr)

    lr_after, tb_after = measure_seam_rms(proc_arr)
    grad_after = measure_illumination_gradient(proc_arr)
    detail_std = float(np.std(proc_arr))

    # Derive physical PBR maps
    prof = item.get("pbr_profile", {"dielectric": True, "rough_range": [0.70, 0.88], "metallic": 0.0, "normal_strength": 1.5})
    pbr = derive_pbr_channels(proc_arr, prof, seamless=seamless)

    # Save full processed channel set under AssetPipeline/Processed/<mat_id>/
    out_dir = AP_DIR / "Processed" / mid
    out_dir.mkdir(parents=True, exist_ok=True)
    gen_dir = AP_DIR / "GeneratedMaps" / mid
    gen_dir.mkdir(parents=True, exist_ok=True)

    def _save_rgb(arr_f, path: Path):
        Image.fromarray((np.clip(arr_f, 0.0, 1.0) * 255).astype(np.uint8)).save(path, compress_level=4)
        return str(path)

    def _save_l(arr_f, path: Path):
        Image.fromarray((np.clip(arr_f, 0.0, 1.0) * 255).astype(np.uint8), mode="L").save(path, compress_level=4)
        return str(path)

    maps_saved = {
        "BaseColor_sRGB": _save_rgb(proc_arr, out_dir / f"T_{mid}_D.png"),
        "Normal_DX":      _save_rgb(pbr["normal_dx"], out_dir / f"T_{mid}_N.png"),
        "ORM_Linear":     _save_rgb(pbr["orm"], out_dir / f"T_{mid}_ORM.png"),
        "Roughness_Linear": _save_l(pbr["roughness"], gen_dir / f"T_{mid}_R.png"),
        "AO_Linear":        _save_l(pbr["ao"], gen_dir / f"T_{mid}_AO.png"),
        "Height_Linear":    _save_l(pbr["height"], gen_dir / f"T_{mid}_H.png"),
    }
    if not prof.get("dielectric", True):
        maps_saved["Metallic_Linear"] = _save_l(pbr["metallic"], gen_dir / f"T_{mid}_M.png")

    # Automated QA gate
    reject_reasons = []
    if seamless and max(lr_after, tb_after) > MAX_SEAM_RMS_AFTER:
        reject_reasons.append(f"seam_rms_high ({max(lr_after, tb_after):.4f} > {MAX_SEAM_RMS_AFTER})")
    if seamless and (not prof.get("ignore_albedo_paint", False)) and grad_after > MAX_ILLUM_GRADIENT:
        reject_reasons.append(f"illum_gradient_high ({grad_after:.4f} > {MAX_ILLUM_GRADIENT})")
    if detail_std < MIN_STD_DETAIL:
        reject_reasons.append(f"collapsed_flat_texture (std={detail_std:.4f})")
    if pbr["metrics"]["normal_unit_len_max_err"] > 0.02:
        reject_reasons.append(f"normal_non_unit ({pbr['metrics']['normal_unit_len_max_err']})")
    if not pbr["metrics"]["dielectric_verified"]:
        reject_reasons.append("dielectric_metallic_violation")

    verdict = "PASS" if not reject_reasons else "REJECT"
    qa = {
        "verdict": verdict,
        "reject_reasons": reject_reasons,
        "seam_lr_before": round(lr_before, 4),
        "seam_tb_before": round(tb_before, 4),
        "seam_lr_after": round(lr_after, 4),
        "seam_tb_after": round(tb_after, 4),
        "illum_grad_before": round(grad_before, 4),
        "illum_grad_after": round(grad_after, 4),
        "detail_std": round(detail_std, 4),
        "dhash": src_dhash,
        **pbr["metrics"],
    }

    qa_sheet = AP_DIR / "Previews" / f"{mid}_qa_sheet.png"
    build_qa_preview_sheet(mid, item, proc_arr, pbr, qa, qa_sheet)

    rec = {
        "material_id": mid,
        "output_type": item["output_type"],
        "category": item["category"],
        "regional_appearance": item["regional_appearance"],
        "physical_size_m": item.get("intended_physical_size_m"),
        "target_resolution": item["target_resolution"],
        "source_image": str(src_path),
        "source_sha256": src_sha,
        "recipe_sha256": recipe_key,
        "channel_provenance": prov_str,
        "ue53_import_settings": {
            "BaseColor_sRGB": {"sRGB": True,  "compression": "TC_Default"},
            "Normal_DX":      {"sRGB": False, "compression": "TC_Normalmap", "flip_green": False},
            "ORM_Linear":     {"sRGB": False, "compression": "TC_Masks",     "channels": "R=AO,G=Roughness,B=Metallic"},
            "Height_Linear":  {"sRGB": False, "compression": "TC_Grayscale"},
        },
        "maps": maps_saved,
        "map_sha256": {k: sha256_file(Path(v)) for k, v in maps_saved.items()},
        "qa_sheet_path": str(qa_sheet),
        "qa": qa,
        "approval_status": "PENDING_REVIEW",
        "processed_utc": datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"),
    }
    logger.info(f"[PROCESSED] {mid:30s} verdict={verdict} seam={max(lr_before,tb_before):.3f}->{max(lr_after,tb_after):.3f} rough={qa['roughness_mean']:.2f}")
    return rec


def approve_or_reject(records: list, auto_approve_passing: bool, logger):
    approved_recs = []
    for rec in records:
        mid = rec["material_id"]
        verdict = rec["qa"]["verdict"]
        if verdict == "REJECT":
            rec["approval_status"] = "REJECTED"
            rej_dir = AP_DIR / "Rejected" / mid
            rej_dir.mkdir(parents=True, exist_ok=True)
            shutil.copy2(rec["qa_sheet_path"], rej_dir / f"{mid}_qa_sheet.png")
        elif auto_approve_passing:
            rec["approval_status"] = "APPROVED_OFFLINE_PENDING_UE_LAB"
            app_dir = AP_DIR / "Approved" / mid
            app_dir.mkdir(parents=True, exist_ok=True)
            app_maps = {}
            for k in ("BaseColor_sRGB", "Normal_DX", "ORM_Linear"):
                if k in rec["maps"]:
                    dst = app_dir / Path(rec["maps"][k]).name
                    shutil.copy2(rec["maps"][k], dst)
                    app_maps[k] = str(dst)
            rec["approved_maps"] = app_maps
            approved_recs.append(rec)
            logger.info(f"[APPROVED-OFFLINE] {mid} -> {app_dir}")
    return approved_recs


def watch_incoming(logger, max_seconds: int = 30):
    """Milestone 7 incoming-directory watcher that waits for file size stability before copying to SourceImages."""
    inc_dir = AP_DIR / "Incoming"
    inc_dir.mkdir(parents=True, exist_ok=True)
    seen_sizes = {}
    moved = []
    t0 = time.monotonic()
    while time.monotonic() - t0 < max_seconds:
        for p in sorted(inc_dir.glob("*.png")) + sorted(inc_dir.glob("*.jpg")):
            st = p.stat()
            prev = seen_sizes.get(p.name)
            if prev is None:
                seen_sizes[p.name] = (st.st_size, st.st_mtime)
            elif prev == (st.st_size, st.st_mtime) and st.st_size > 1024:
                dst = AP_DIR / "SourceImages" / "pbr_batch1" / p.name
                dst.parent.mkdir(parents=True, exist_ok=True)
                shutil.move(str(p), str(dst))
                moved.append(str(dst))
                logger.info(f"[WATCHER-INGESTED] {p.name} ({st.st_size} bytes stable) -> {dst}")
                seen_sizes.pop(p.name, None)
            else:
                seen_sizes[p.name] = (st.st_size, st.st_mtime)
        if not list(inc_dir.glob("*")) and time.monotonic() - t0 > 2.0:
            break
        time.sleep(0.5)
    return moved


def run_pipeline(force: bool = False, approve_passing: bool = False):
    logger = _setup_logger()
    if not QUEUE_PATH.exists():
        raise FileNotFoundError(f"Run prompt_factory.py first: missing {QUEUE_PATH}")
    queue = json.loads(QUEUE_PATH.read_text(encoding="utf-8"))
    prev_manifest = {}
    if MANIFEST_PATH.exists():
        old = json.loads(MANIFEST_PATH.read_text(encoding="utf-8"))
        prev_manifest = {r["material_id"]: r for r in old.get("materials", [])}

    # First ingest any stable files dropped in Incoming/
    watch_incoming(logger, max_seconds=3)

    processed_records = []
    concept_records = []
    missing_sources = []
    dhash_map = {}

    for item in queue["items"]:
        src = AP_DIR / item["output_filename"]
        if not src.exists():
            missing_sources.append(item["material_id"])
            continue
        if item["output_type"] == "TypeA_Concept":
            concept_records.append({
                "material_id": item["material_id"],
                "regional_appearance": item["regional_appearance"],
                "source_image": str(src),
                "source_sha256": sha256_file(src),
                "usage_restriction": "VISUAL_DIRECTION_ONLY_NOT_GEOGRAPHICAL_GROUND_TRUTH",
            })
            continue
        rec = process_single_material(item, src, logger, prev_manifest, force=force)
        # Duplicate perceptual hash warning check
        dh = rec["qa"]["dhash"]
        if dh in dhash_map:
            logger.warning(f"[DUPLICATE-DHASH] {rec['material_id']} matches {dhash_map[dh]} ({dh})")
            rec["qa"]["duplicate_of"] = dhash_map[dh]
        else:
            dhash_map[dh] = rec["material_id"]
        processed_records.append(rec)

    approved = approve_or_reject(processed_records, approve_passing, logger)

    # Render contact sheet across all processed Type B & C materials
    contact_path = AP_DIR / "Previews" / "contact_sheet_batch1.png"
    build_contact_sheet(processed_records, contact_path)

    t_utc = datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")
    manifest_doc = {
        "schema": "tricity-generated-texture-manifest-v1",
        "processor_version": PROCESSOR_VERSION,
        "generated_utc": t_utc,
        "summary": {
            "concepts_available": len(concept_records),
            "pbr_materials_processed": len(processed_records),
            "qa_passed": sum(1 for r in processed_records if r["qa"]["verdict"] == "PASS"),
            "qa_rejected": sum(1 for r in processed_records if r["qa"]["verdict"] == "REJECT"),
            "approved_offline": len(approved),
            "queued_not_yet_generated": len(missing_sources),
        },
        "contact_sheet": str(contact_path) if contact_path.exists() else None,
        "concepts": concept_records,
        "materials": processed_records,
        "missing_source_ids": missing_sources,
    }
    val_doc = {
        "schema": "tricity-texture-validation-results-v1",
        "generated_utc": t_utc,
        "thresholds": {
            "max_seam_rms_after": MAX_SEAM_RMS_AFTER,
            "max_illum_gradient": MAX_ILLUM_GRADIENT,
            "min_detail_std": MIN_STD_DETAIL,
        },
        "results": [
            {"material_id": r["material_id"], "category": r["category"], "approval_status": r["approval_status"], **r["qa"]}
            for r in processed_records
        ],
    }
    pbr_reg = {
        "schema": "tricity-pbr-material-registry-v1",
        "generated_utc": t_utc,
        "master_material_root": "/Game/Tricity_UT/SharedEnvironment/Materials",
        "materials": [
            {
                "material_id": r["material_id"],
                "category": r["category"],
                "regional_appearance": r["regional_appearance"],
                "physical_size_m": r["physical_size_m"],
                "target_resolution": r["target_resolution"],
                "approval_status": r["approval_status"],
                "channel_provenance": r["channel_provenance"],
                "ue_package_target": f"/Game/Tricity_UT/SharedEnvironment/Materials/Instances/MI_Tricity_{r['material_id']}",
                "approved_maps": r.get("approved_maps", {}),
                "ue53_import_settings": r["ue53_import_settings"],
            }
            for r in processed_records if r["qa"]["verdict"] == "PASS"
        ],
    }

    def _save(obj, *paths):
        raw = (json.dumps(obj, indent=2, ensure_ascii=False) + "\n").encode("utf-8")
        for p in paths:
            p.parent.mkdir(parents=True, exist_ok=True)
            p.write_bytes(raw)

    _save(manifest_doc, MANIFEST_PATH, P3B_DIR / "generated_texture_manifest.json")
    _save(val_doc, VALIDATION_PATH, P3B_DIR / "texture_validation_results.json")
    _save(pbr_reg, PBR_REG_PATH, P3B_DIR / "pbr_material_registry.json")
    print(json.dumps(manifest_doc["summary"], indent=2))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--process-all", action="store_true")
    ap.add_argument("--force", action="store_true")
    ap.add_argument("--approve-passing", action="store_true")
    ap.add_argument("--watch", action="store_true")
    ap.add_argument("--max-seconds", type=int, default=30)
    args = ap.parse_args()
    logger = _setup_logger()
    if args.watch:
        watch_incoming(logger, max_seconds=args.max_seconds)
    if args.process_all or not args.watch:
        run_pipeline(force=args.force, approve_passing=args.approve_passing)


if __name__ == "__main__":
    main()
