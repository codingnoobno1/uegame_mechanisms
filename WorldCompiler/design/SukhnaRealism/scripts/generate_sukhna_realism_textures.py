"""Generate custom high-resolution civic textures & PBR plaza tiles for Sukhna Lake Level 2 Realism.

All civic signage uses authentic Chandigarh graphic design inspired by real reference photography
WITHOUT copying third-party trademarked brand logos verbatim (per 10_SIGNBOARDS_AND_BRANDING.md).
"""
import math
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

OUT_DIR = Path(r"D:\uegame\amityhorror\WorldCompiler\design\SukhnaRealism\textures")
OUT_DIR.mkdir(parents=True, exist_ok=True)


def _font(size: int, bold: bool = True):
    candidates = [
        r"C:\Windows\Fonts\segoeuib.ttf" if bold else r"C:\Windows\Fonts\segoeui.ttf",
        r"C:\Windows\Fonts\arialbd.ttf" if bold else r"C:\Windows\Fonts\arial.ttf",
    ]
    for c in candidates:
        if Path(c).exists():
            return ImageFont.truetype(c, size)
    return ImageFont.load_default()


def _add_subtle_grain(img: Image.Image, sigma: float = 5.0, seed: int = 42) -> Image.Image:
    rng = np.random.default_rng(seed)
    arr = np.asarray(img, dtype=np.float32)
    noise = rng.normal(0.0, sigma, size=arr.shape).astype(np.float32)
    out = np.clip(arr + noise, 0, 255).astype(np.uint8)
    return Image.fromarray(out)


def make_kerb_bw():
    """Photo 2 exact match: weathered Chandigarh alternating black-and-white painted concrete kerb."""
    w, h = 1024, 256
    img = Image.new("RGB", (w, h), (222, 220, 214))
    dr = ImageDraw.Draw(img)
    # 4 alternating blocks across U (2 white, 2 matte charcoal black) so tiling looks crisp at 1.2m/pair
    bw = w // 4
    for i in range(4):
        x0, x1 = i * bw, (i + 1) * bw
        col = (224, 222, 216) if (i % 2 == 0) else (34, 36, 40)
        dr.rectangle((x0, 0, x1, h), fill=col)
        # Subtle mortar joint seam between precast concrete kerb blocks
        dr.rectangle((x0, 0, x0 + 5, h), fill=(108, 104, 98))
    # Subtle road-dust gradient along bottom edge
    arr = np.asarray(img, dtype=np.float32)
    y_grad = np.linspace(0.0, 1.0, h)[:, None, None]
    dust = np.array([154.0, 146.0, 134.0], dtype=np.float32)[None, None, :]
    blend = np.clip((y_grad - 0.55) / 0.45, 0.0, 1.0) * 0.28
    arr = arr * (1.0 - blend) + dust * blend
    out = _add_subtle_grain(Image.fromarray(arr.astype(np.uint8)), sigma=6.5, seed=101)
    out.save(OUT_DIR / "T_Realism_Kerb_BW.png")


def make_entrance_monolith():
    """Photo 3 exact match: vertical dark weathered corten/chocolate-metal Sukhna Lake directory sign."""
    w, h = 1024, 1536
    # Dark warm weathered bronze-brown steel panel
    img = Image.new("RGB", (w, h), (66, 38, 24))
    arr = np.asarray(img, dtype=np.float32)
    rng = np.random.default_rng(202)
    # Subtle vertical brushed-metal / weathered patina streaks
    streak = rng.normal(0.0, 7.0, size=(1, w, 1)).astype(np.float32)
    blotch = rng.normal(0.0, 5.0, size=(h, w, 3)).astype(np.float32)
    arr = np.clip(arr + streak + blotch, 0, 255).astype(np.uint8)
    img = Image.fromarray(arr).filter(ImageFilter.GaussianBlur(radius=0.6))
    dr = ImageDraw.Draw(img)

    # Left decorative jaali / lattice side accent bar (inspired by Photo 3 silhouette)
    dr.rectangle((0, 0, 185, h), fill=(36, 36, 38))
    for y in range(40, h - 40, 68):
        for x in range(28, 160, 44):
            dr.ellipse((x, y, x + 26, y + 42), outline=(140, 136, 128), width=4)

    # Outer metal frame bezel
    dr.rectangle((185, 0, 200, h), fill=(26, 24, 22))
    dr.rectangle((w - 18, 0, w, h), fill=(26, 24, 22))
    dr.rectangle((185, 0, w, 24), fill=(26, 24, 22))

    # Top gold civic emblem crest (original geometric lotus/wave icon — NOT trademarked logo!)
    cx, cy = 600, 140
    dr.ellipse((cx - 56, cy - 56, cx + 56, cy + 56), outline=(228, 178, 72), width=6)
    dr.polygon([(cx, cy - 38), (cx + 30, cy + 16), (cx - 30, cy + 16)], fill=(228, 178, 72))
    dr.line([(cx - 42, cy + 28), (cx + 42, cy + 28)], fill=(228, 178, 72), width=5)
    dr.text((cx, 232), "CHANDIGARH LAKEFRONT", fill=(234, 198, 118), font=_font(34, True), anchor="mm")

    # Iconic crisp white horizontal header band: "SUKHNA LAKE" (Photo 3!)
    dr.rectangle((215, 290, w - 45, 415), fill=(242, 242, 238))
    dr.text((600, 353), "SUKHNA LAKE", fill=(28, 30, 34), font=_font(76, True), anchor="mm")

    # Clean white facility directory lines (legible at 15m!)
    items = [
        "•  BOATING & JETTIES",
        "•  LAKEVIEW CAFETERIA",
        "•  FOOD COURT & KIOSKS",
        "•  PROMENADE WALKWAY",
        "•  HERITAGE TREE COURT",
        "•  CHANDIGARH LAKE CLUB",
        "•  GARDEN OF SILENCE",
        "•  VISITOR PARKING",
    ]
    f_item = _font(42, True)
    y_cur = 495
    for line in items:
        dr.text((255, y_cur), line, fill=(244, 240, 232), font=f_item)
        dr.line([(255, y_cur + 72), (w - 65, y_cur + 72)], fill=(96, 62, 42), width=2)
        y_cur += 108

    dr.text((600, h - 68), "NO MOTORIZED BOATS  ·  KEEP LAKE CLEAN", fill=(216, 194, 152), font=_font(28, False), anchor="mm")
    img.save(OUT_DIR / "T_Realism_EntranceMonolith.png")


def make_chandigarh_map_sign():
    """Photo 2 exact match: vivid emerald-green Chandigarh Tourist Map signboard with white frame."""
    w, h = 1536, 1024
    img = Image.new("RGB", (w, h), (18, 128, 72))
    dr = ImageDraw.Draw(img)
    # Crisp thick white Chandigarh signboard border
    dr.rectangle((18, 18, w - 18, h - 18), outline=(245, 246, 242), width=22)
    # Top header banner
    dr.rectangle((40, 40, w - 40, 148), fill=(12, 98, 54))
    dr.text((w // 2, 94), "GUIDE MAP OF CHANDIGARH  ·  SUKHNA LAKE", fill=(250, 250, 246), font=_font(50, True), anchor="mm")

    # Stylized Sector Grid (SW) + Sukhna Lake (NE) matching the real Chandigarh map aesthetic in Photo 2!
    # Warm cream/yellow Chandigarh urban grid silhouette
    grid_poly = [(110, 420), (610, 220), (1050, 560), (540, 890)]
    dr.polygon(grid_poly, fill=(238, 224, 142), outline=(88, 92, 62))
    # Draw crisp Chandigarh sector gridlines
    for t in np.linspace(0.12, 0.88, 7):
        x0 = 110 + (610 - 110) * t
        y0 = 420 + (220 - 420) * t
        x1 = 540 + (1050 - 540) * t
        y1 = 890 + (560 - 890) * t
        dr.line([(x0, y0), (x1, y1)], fill=(140, 134, 88), width=4)
        ax0 = 110 + (540 - 110) * t
        ay0 = 420 + (890 - 420) * t
        ax1 = 610 + (1050 - 610) * t
        ay1 = 220 + (560 - 220) * t
        dr.line([(ax0, ay0), (ax1, ay1)], fill=(140, 134, 88), width=4)

    # Sukhna Lake blue silhouette in upper-right quadrant
    lake_poly = [(850, 255), (1020, 210), (1260, 250), (1375, 345), (1320, 445), (1120, 495), (935, 445), (835, 355)]
    dr.polygon(lake_poly, fill=(52, 152, 206), outline=(235, 246, 252))
    dr.text((1115, 345), "SUKHNA LAKE", fill=(252, 252, 252), font=_font(38, True), anchor="mm")

    # Highlight Sarovar Path / Uttar Marg approach in red-white
    dr.line([(480, 620), (845, 360)], fill=(214, 52, 46), width=10)
    dr.ellipse((828, 342, 868, 382), fill=(230, 36, 36), outline=(255, 255, 255), width=5)
    dr.rounded_rectangle((742, 404, 954, 444), radius=8, fill=(14, 88, 48), outline=(255, 246, 136), width=2)
    dr.text((848, 424), "YOU ARE HERE", fill=(255, 246, 136), font=_font(26, True), anchor="mm")

    # Legend box bottom-right
    dr.rectangle((1035, 585, w - 58, h - 75), fill=(14, 92, 52), outline=(235, 242, 236), width=4)
    leg = ["UTTAR MARG", "SAROVAR PATH", "LAKE CLUB · SEC 1", "BOATING & PROMENADE", "GARDEN OF SILENCE"]
    for i, txt in enumerate(leg):
        dr.text((1062, 616 + i * 64), f"▪  {txt}", fill=(246, 248, 244), font=_font(26, True))

    img = _add_subtle_grain(img, sigma=3.5, seed=303)
    img.save(OUT_DIR / "T_Realism_ChandigarhMapSign.png")


def make_direction_sign():
    """Indian IRC reflective blue-and-white Chandigarh direction sign."""
    w, h = 1024, 512
    img = Image.new("RGB", (w, h), (16, 76, 158))
    dr = ImageDraw.Draw(img)
    dr.rectangle((14, 14, w - 14, h - 14), outline=(244, 246, 248), width=14)
    dr.text((64, 72), "↑  SUKHNA LAKE ENTRANCE", fill=(250, 250, 250), font=_font(54, True))
    dr.line([(56, 165), (w - 56, 165)], fill=(192, 212, 240), width=4)
    dr.text((64, 208), "←  LAKE CLUB  ·  PARKING", fill=(244, 246, 250), font=_font(46, True))
    dr.line([(56, 298), (w - 56, 298)], fill=(192, 212, 240), width=4)
    dr.text((64, 342), "→  PROMENADE  ·  GARDEN OF SILENCE", fill=(244, 246, 250), font=_font(44, True))
    img = _add_subtle_grain(img, sigma=3.0, seed=404)
    img.save(OUT_DIR / "T_Realism_DirectionSign.png")


def make_parking_sign():
    w, h = 512, 768
    img = Image.new("RGB", (w, h), (18, 82, 164))
    dr = ImageDraw.Draw(img)
    dr.rectangle((14, 14, w - 14, h - 14), outline=(246, 246, 246), width=14)
    dr.rounded_rectangle((116, 68, 396, 348), radius=34, fill=(246, 246, 246))
    dr.text((256, 208), "P", fill=(18, 82, 164), font=_font(230, True), anchor="mm")
    dr.text((256, 435), "SUKHNA LAKE", fill=(250, 250, 250), font=_font(50, True), anchor="mm")
    dr.text((256, 505), "VISITOR PARKING", fill=(238, 242, 248), font=_font(42, True), anchor="mm")
    dr.line([(58, 570), (454, 570)], fill=(200, 218, 242), width=4)
    dr.text((256, 636), "PEDESTRIAN ZONE", fill=(255, 224, 110), font=_font(36, True), anchor="mm")
    dr.text((256, 686), "AHEAD", fill=(255, 224, 110), font=_font(36, True), anchor="mm")
    img.save(OUT_DIR / "T_Realism_ParkingSign.png")


def make_heritage_plaque():
    w, h = 1024, 512
    img = Image.new("RGB", (w, h), (58, 48, 38))
    dr = ImageDraw.Draw(img)
    dr.rectangle((16, 16, w - 16, h - 16), outline=(206, 178, 118), width=10)
    dr.rectangle((34, 34, w - 34, h - 34), outline=(146, 122, 82), width=3)
    dr.text((512, 118), "SUKHNA HERITAGE TREE GROVE", fill=(236, 206, 138), font=_font(52, True), anchor="mm")
    dr.line([(160, 174), (864, 174)], fill=(206, 178, 118), width=4)
    dr.text((512, 250), "PROTECTED MATURE TREES OF CHANDIGARH", fill=(242, 236, 222), font=_font(34, True), anchor="mm")
    dr.text((512, 318), "SHIVALIK FOOTHILL GREEN CORRIDOR  ·  EST. 1958", fill=(214, 206, 188), font=_font(30, False), anchor="mm")
    dr.text((512, 398), "PLEASE PRESERVE THIS LIVING HERITAGE", fill=(228, 198, 132), font=_font(28, True), anchor="mm")
    img = _add_subtle_grain(img, sigma=4.5, seed=505)
    img.save(OUT_DIR / "T_Realism_HeritagePlaque.png")


def make_plaza_grid_pbr():
    """Photo 3 exact match: brushed light-grey concrete plaza slabs divided by dark river-pebble cobblestone drainage channels!"""
    sz = 1024
    rng = np.random.default_rng(606)
    # Base light-grey concrete slab color with subtle mottled weathering
    base = np.full((sz, sz, 3), [176.0, 172.0, 164.0], dtype=np.float32)
    # Multi-scale slab mottling (broad weathering + fine concrete grit)
    coarse = rng.normal(0.0, 12.0, size=(32, 32, 1)).astype(np.float32)
    c_img = Image.fromarray(np.clip(coarse[:, :, 0] + 128, 0, 255).astype(np.uint8)).resize((sz, sz), Image.Resampling.BICUBIC)
    mottle = (np.asarray(c_img, dtype=np.float32) - 128.0)[:, :, None] * 0.75
    fine = rng.normal(0.0, 5.5, size=(sz, sz, 1)).astype(np.float32)
    arr = np.clip(base + mottle + fine, 0, 255)

    # Heightmap for normal & roughness generation
    hmap = np.full((sz, sz), 0.72, dtype=np.float32)
    rough = np.full((sz, sz), 0.68, dtype=np.float32)

    img = Image.fromarray(arr.astype(np.uint8))
    dr = ImageDraw.Draw(img)
    h_img = Image.fromarray((hmap * 255).astype(np.uint8))
    hdr = ImageDraw.Draw(h_img)

    # 2 x 2 large concrete bays per tile (each bay ~2.1 m with crisp expansion groove + 1 prominent river-pebble strip along U=0 & V=0!)
    # Secondary hairline expansion joints at half-tile
    for pos in (sz // 2,):
        dr.rectangle((pos - 3, 0, pos + 3, sz), fill=(116, 112, 106))
        dr.rectangle((0, pos - 3, sz, pos + 3), fill=(116, 112, 106))
        hdr.rectangle((pos - 3, 0, pos + 3, sz), fill=95)
        hdr.rectangle((0, pos - 3, sz, pos + 3), fill=95)

    # Prominent inset river-pebble / cobble drainage strips along edges (matching Photo 3!)
    strip_w = 52
    # Vertical cobblestone strip along x in [0..strip_w]
    dr.rectangle((0, 0, strip_w, sz), fill=(86, 84, 80))
    hdr.rectangle((0, 0, strip_w, sz), fill=80)
    # Horizontal cobblestone strip along y in [0..strip_w]
    dr.rectangle((0, 0, sz, strip_w), fill=(86, 84, 80))
    hdr.rectangle((0, 0, sz, strip_w), fill=80)

    # Populate rounded dark/medium river cobbles inside strips
    for y in range(4, sz - 4, 18):
        for x in range(4, strip_w - 6, 16):
            rx = x + int(rng.integers(-2, 3))
            ry = y + int(rng.integers(-2, 3))
            v = int(rng.integers(98, 162))
            dr.ellipse((rx, ry, rx + 13, ry + 14), fill=(v, v - 2, v - 5), outline=(56, 54, 52))
            hdr.ellipse((rx, ry, rx + 13, ry + 14), fill=220)
    for x in range(strip_w, sz - 4, 18):
        for y in range(4, strip_w - 6, 16):
            rx = x + int(rng.integers(-2, 3))
            ry = y + int(rng.integers(-2, 3))
            v = int(rng.integers(98, 162))
            dr.ellipse((rx, ry, rx + 14, ry + 13), fill=(v, v - 2, v - 5), outline=(56, 54, 52))
            hdr.ellipse((rx, ry, rx + 14, ry + 13), fill=220)

    # Concrete curb borders framing the pebble strips
    dr.line([(strip_w, 0), (strip_w, sz)], fill=(122, 118, 112), width=3)
    dr.line([(0, strip_w), (sz, strip_w)], fill=(122, 118, 112), width=3)

    img.save(OUT_DIR / "T_Realism_PlazaGrid_Albedo.png")

    # Compute tangent-space Normal map from h_img
    hf = np.asarray(h_img.filter(ImageFilter.GaussianBlur(radius=1.0)), dtype=np.float32) / 255.0
    gy, gx = np.gradient(hf)
    strength = 4.2
    nx = -gx * strength
    ny = -gy * strength
    nz = np.ones_like(nx)
    nlen = np.sqrt(nx * nx + ny * ny + nz * nz) + 1e-6
    nmap = np.stack(((nx / nlen * 0.5 + 0.5), (ny / nlen * 0.5 + 0.5), (nz / nlen * 0.5 + 0.5)), axis=-1)
    Image.fromarray(np.clip(nmap * 255.0, 0, 255).astype(np.uint8)).save(OUT_DIR / "T_Realism_PlazaGrid_Normal.png")


def main():
    make_kerb_bw()
    make_entrance_monolith()
    make_chandigarh_map_sign()
    make_direction_sign()
    make_parking_sign()
    make_heritage_plaque()
    make_plaza_grid_pbr()
    print("Generated 8 Sukhna Realism custom textures in:", OUT_DIR)
    for p in sorted(OUT_DIR.glob("*.png")):
        im = Image.open(p)
        print(f"  {p.name:36s} {im.size[0]}x{im.size[1]} ({p.stat().st_size//1024} KB)")


if __name__ == "__main__":
    main()
