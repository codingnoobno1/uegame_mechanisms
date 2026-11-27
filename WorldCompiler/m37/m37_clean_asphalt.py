"""M3.7D clean asphalt texture set (offline, deterministic).

Source: Epic AutomotiveBridgeScene `T_Asphalt_Cracked_{A,N,R,AO}` (8192^2 scan, no painted markings; Epic sample content,
usable in UE projects). It carries filled cracks everywhere, which the M3.7 brief rules out ("no random cracks everywhere").
This step removes the cracks and writes a marking-free, crack-free 4096^2 set (cracks/repairs are added back only by rule,
via the road material's sparse patch/wear masks, never baked):
  1. area-downsample 8192 -> 4096 (normals re-normalised);
  2. crack mask = bright high-pass pixels that belong to LONG connected structures (cracks), not aggregate specks;
  3. masked pixels are refilled from the same scan rolled by fixed offsets (tile-safe: np.roll wraps), feathered;
  4. the same mask/fill is applied to normal, roughness and AO so the channels stay registered;
  5. verification: the detector is re-run on the result (target 0 long bright structures) + a straight-line paint detector.
Input : D:/uegame/amityhorror_build/M37/tex_export/T_Asphalt_Cracked_*.png (exported by m37/probe_assets_ue.py)
Output: D:/uegame/amityhorror_build/M37/textures/T_M37_AsphaltClean_{D,N,ORM}.png + WorldCompiler/m37/data/M37_CLEAN_ASPHALT.json
"""
import hashlib
import json
from pathlib import Path

import numpy as np
from PIL import Image
from scipy import ndimage as ndi

Image.MAX_IMAGE_PIXELS = None
SRC = Path(r"D:/uegame/amityhorror_build/M37/tex_export")
OUT = Path(r"D:/uegame/amityhorror_build/M37/textures")
REP = Path(__file__).resolve().parent / "data/M37_CLEAN_ASPHALT.json"
N = 4096
STRONG_T = 6.0       # band-pass (sigma 3 - sigma 16) threshold for crack seeds (8-bit luminance units)
WEAK_T = 2.5         # hysteresis growth threshold
LONG_PX = 60         # a component whose bbox exceeds this (at 4K) is a crack, not an aggregate speck
BAND = (2.5, 18.0, 0.85)   # attenuated band (px sigma lo, hi, fraction) for the remaining hairline cracks
OFFSETS = [(1371, 911), (2203, -1517), (-977, 2551), (601, -2833), (-1789, -1203), (3001, 1777), (-2477, 389), (1109, 3203)]


def load(name, mode):
    im = Image.open(SRC / (name + ".png")).convert(mode)
    return im.resize((N, N), Image.BOX)


def _long(c, L):
    lab, n = ndi.label(c)
    keep = np.zeros(n + 1, bool)
    for i, s in enumerate(ndi.find_objects(lab), start=1):
        if max(s[0].stop - s[0].start, s[1].stop - s[1].start) > L:
            keep[i] = True
    return keep[lab], int(keep.sum())


def crack_mask(rgb):
    """hysteresis: strong seeds = long components of band-pass > STRONG_T; grown into connected band-pass > WEAK_T."""
    lum = rgb[..., 0] * 0.3 + rgb[..., 1] * 0.59 + rgb[..., 2] * 0.11
    bp = ndi.gaussian_filter(lum, 3.0, mode="wrap") - ndi.gaussian_filter(lum, 16.0, mode="wrap")
    strong, n = _long(bp > STRONG_T, LONG_PX)
    lab, _ = ndi.label(bp > WEAK_T)
    ids = np.unique(lab[strong]); ids = ids[ids > 0]
    keep = np.zeros(lab.max() + 1, bool); keep[ids] = True
    m = keep[lab] | _long(bp > WEAK_T, 90)[0]
    return m, n, lum


def attenuate_band(ch, s_lo, s_hi, k):
    """frequency separation: remove fraction k of the [s_lo, s_hi] px band (crack width scale), keep fine aggregate + macro tone."""
    if ch.ndim == 3:
        return np.stack([attenuate_band(ch[..., i], s_lo, s_hi, k) for i in range(ch.shape[-1])], axis=-1)
    band = ndi.gaussian_filter(ch, s_lo, mode="wrap") - ndi.gaussian_filter(ch, s_hi, mode="wrap")
    return ch - k * band


def paint_lines(lum):
    """straight bright stripes (painted markings): row/column means of the high-pass image over long runs."""
    bg = ndi.gaussian_filter(lum, 24.0, mode="wrap")
    hp = ndi.gaussian_filter(lum - bg, 3.0, mode="wrap")
    return float(max(np.abs(hp.mean(axis=0)).max(), np.abs(hp.mean(axis=1)).max()))


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    A = np.asarray(load("T_Asphalt_Cracked_A", "RGB"), dtype=np.float32)
    Nn = np.asarray(load("T_Asphalt_Cracked_N", "RGB"), dtype=np.float32)
    R = np.asarray(load("T_Asphalt_Cracked_R", "L"), dtype=np.float32)
    AO = np.asarray(load("T_Asphalt_Cracked_AO", "L"), dtype=np.float32)
    m0, n0, lum0 = crack_mask(A)
    mask = ndi.binary_dilation(m0, iterations=4)
    rep = {"source": "Epic AutomotiveBridgeScene T_Asphalt_Cracked_{A,N,R,AO} 8192^2 (Epic sample content, UE-project licence)",
           "size": N, "params": {"strong_t": STRONG_T, "weak_t": WEAK_T, "long_px": LONG_PX, "band": BAND, "offsets": OFFSETS},
           "before": {"crack_components": n0, "crack_pixel_fraction": round(float(m0.mean()), 5), "paint_line_score": round(paint_lines(lum0), 3)}}
    out = [A.copy(), Nn.copy(), R.copy(), AO.copy()]
    todo = mask.copy()
    for dy, dx in OFFSETS:
        if not todo.any():
            break
        src_ok = ~np.roll(mask, (dy, dx), axis=(0, 1))
        take = todo & src_ok
        for k, ch in enumerate((A, Nn, R, AO)):
            rolled = np.roll(ch, (dy, dx), axis=(0, 1))
            out[k][take] = rolled[take]
        todo &= ~take
    # feather the seam between original and refill (2 px)
    alpha = ndi.gaussian_filter(mask.astype(np.float32), 1.5, mode="wrap")
    for k, ch in enumerate((A, Nn, R, AO)):
        a = alpha[..., None] if ch.ndim == 3 else alpha
        hard = out[k]
        out[k] = ch * (1 - a) + hard * a
        out[k][mask] = hard[mask]
    A2, N2, R2, AO2 = (attenuate_band(c, *BAND) for c in out)
    # renormalise normals
    v = N2 / 127.5 - 1.0
    v /= np.maximum(1e-6, np.linalg.norm(v, axis=-1, keepdims=True))
    N2 = (v + 1.0) * 127.5
    m1, n1, lum1 = crack_mask(A2)
    rep["after"] = {"crack_components": n1, "crack_pixel_fraction": round(float(m1.mean()), 5), "paint_line_score": round(paint_lines(lum1), 3),
                    "unfilled_pixels": int(todo.sum())}
    rep["albedo_mean_srgb"] = [round(float(x), 2) for x in A2.reshape(-1, 3).mean(0)]
    files = {}
    for name, arr, mode in (("T_M37_AsphaltClean_D", A2, "RGB"), ("T_M37_AsphaltClean_N", N2, "RGB")):
        Image.fromarray(np.clip(arr + 0.5, 0, 255).astype(np.uint8), mode).save(OUT / (name + ".png"))
        files[name] = str(OUT / (name + ".png"))
    orm = np.stack([AO2, R2, np.zeros_like(R2)], axis=-1)
    Image.fromarray(np.clip(orm + 0.5, 0, 255).astype(np.uint8), "RGB").save(OUT / "T_M37_AsphaltClean_ORM.png")
    files["T_M37_AsphaltClean_ORM"] = str(OUT / "T_M37_AsphaltClean_ORM.png")
    rep["outputs"] = {k: {"path": v, "sha256": hashlib.sha256(Path(v).read_bytes()).hexdigest()} for k, v in files.items()}
    Image.fromarray(np.clip(A2[1024:2048, 1024:2048] + 0.5, 0, 255).astype(np.uint8)).save(OUT / "preview_clean_crop.jpg", quality=88)
    Image.fromarray(np.clip(A2 + 0.5, 0, 255).astype(np.uint8)).resize((1024, 1024)).save(OUT / "preview_clean_full.jpg", quality=88)
    REP.parent.mkdir(parents=True, exist_ok=True)
    REP.write_text(json.dumps(rep, indent=1), encoding="utf-8")
    print(json.dumps({k: rep[k] for k in ("before", "after")}))


if __name__ == "__main__":
    main()
