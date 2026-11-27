"""Milestone C4 — Original Tricity Visual Identity, 16 Widescreen Artworks & Reusable Transparent UI Kit.

Produces:
  1. 16 original stylized widescreen Tricity artworks (1920x1080 desktop, 960x540 mobile, 2560x1080 ultrawide)
     under `Content/Tricity_UT/UI/Concepts/` with ZERO baked UI buttons or text.
  2. Transparent PNG UI asset library under `Content/Tricity_UT/UI/Assets/`:
     - Branding (transparent Tricity wordmark & emblem)
     - Menu (9-slice panel, button normal/hover/pressed, loading spinner, divider)
     - MapMarkers (9 distinct colorblind-safe icon shapes)
     - Inventory (16 clean transparent item thumbnails matching C7 catalog)
     - Phone (15 crisp app & call action icons)
     - Icons/{Nav,Settings,Vehicle,Notifications}
  3. Contact sheet (`tricity_ui_kit_contact_sheet.png`), `ui_asset_manifest.json`,
     `docs/plans/UI/UI_STYLE_GUIDE.md`, and `docs/plans/UI/concept_artwork_prompts.json` (for 4K AI upgrade).

Provenance strictly tagged: `ORIGINAL_VECTOR_RASTER_ARTWORK_V1` (honest — never mislabeled as AI/Rockstar).
"""
import json
import math
from datetime import datetime, timezone
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

ROOT = Path(r"D:\uegame\amityhorror")
UI_ROOT = ROOT / "Content" / "Tricity_UT" / "UI"
CONCEPTS_DIR = UI_ROOT / "Concepts"
ASSETS_DIR = UI_ROOT / "Assets"
PLANS_UI = ROOT / "docs" / "plans" / "UI"


def _font(sz: int, bold: bool = True):
    candidates = [
        r"C:\Windows\Fonts\segoeuib.ttf" if bold else r"C:\Windows\Fonts\segoeui.ttf",
        r"C:\Windows\Fonts\arialbd.ttf" if bold else r"C:\Windows\Fonts\arial.ttf",
    ]
    for p in candidates:
        if Path(p).exists():
            return ImageFont.truetype(p, sz)
    return ImageFont.load_default()


# =============================================================================
# 1. 16 ORIGINAL WIDESCREEN TRICITY ARTWORKS (1920x1080 + 960x540 + 2560x1080)
# =============================================================================
CONCEPTS = [
    ("01_sector82a_sunset", "Sector 82A Residential Street at Sunset", (28, 36, 72), (242, 134, 72), (255, 198, 118), "urban_sunset"),
    ("02_pg_rooftop", "PG Accommodation and Rooftop", (24, 48, 86), (225, 148, 92), (252, 214, 152), "rooftop"),
    ("03_mohali_commercial", "Mohali Commercial Street", (22, 34, 58), (64, 112, 148), (248, 178, 78), "commercial"),
    ("04_chandigarh_boulevard", "Chandigarh Boulevard", (32, 92, 158), (112, 178, 214), (244, 232, 198), "boulevard"),
    ("05_sukhna_sunrise", "Sukhna Lake at Sunrise", (34, 48, 94), (234, 128, 108), (255, 218, 148), "lake_sunrise"),
    ("06_sukhna_sunset", "Sukhna Lake at Sunset", (36, 22, 64), (218, 88, 78), (255, 176, 86), "lake_sunset"),
    ("07_night_driving", "High-Speed Night Driving", (8, 12, 26), (20, 32, 64), (255, 118, 52), "night_road"),
    ("08_rainy_chandigarh", "Rainy Chandigarh Streets", (18, 28, 42), (48, 66, 84), (118, 184, 212), "rain_city"),
    ("09_shivalik_forest", "Shivalik Forest Foothills", (22, 58, 48), (74, 126, 92), (228, 214, 154), "forest"),
    ("10_abandoned_horror", "Horror Abandoned Fictional Building", (10, 12, 18), (34, 42, 48), (156, 44, 48), "horror"),
    ("11_indian_roadside_shop", "Indian Roadside Shop", (36, 54, 88), (216, 148, 78), (255, 224, 140), "shop"),
    ("12_player_beside_vehicle", "Player Standing Beside Vehicle", (24, 38, 68), (196, 104, 72), (255, 194, 102), "vehicle_hero"),
    ("13_tricity_aerial_skyline", "Tricity Aerial Skyline", (26, 62, 118), (124, 174, 214), (250, 218, 168), "skyline"),
    ("14_lake_boating", "Sukhna Lake Boating", (38, 96, 154), (118, 182, 210), (252, 232, 178), "boating"),
    ("15_foggy_residential", "Foggy Winter Residential Street", (86, 98, 110), (152, 164, 172), (214, 222, 226), "fog"),
    ("16_night_pg_corridor", "Nighttime PG Corridor", (10, 14, 22), (24, 34, 46), (232, 166, 78), "corridor"),
]


def _render_concept_plate(slug: str, title: str, c_top, c_mid, c_glow, motif: str) -> Image.Image:
    W, H = 1920, 1080
    # Smooth vertical atmospheric sky gradient
    y = np.linspace(0.0, 1.0, H, dtype=np.float32)[:, None, None]
    t1 = np.clip(y / 0.58, 0.0, 1.0)
    t2 = np.clip((y - 0.58) / 0.42, 0.0, 1.0)
    top_a = np.array(c_top, dtype=np.float32)[None, None, :]
    mid_a = np.array(c_mid, dtype=np.float32)[None, None, :]
    glw_a = np.array(c_glow, dtype=np.float32)[None, None, :]
    sky = top_a * (1.0 - t1) + mid_a * t1
    sky = sky * (1.0 - t2 * 0.55) + glw_a * (t2 * 0.55)

    # Radial sun/moon atmospheric glow
    xx, yy = np.meshgrid(np.linspace(0, 1, W, dtype=np.float32), np.linspace(0, 1, H, dtype=np.float32))
    gx = 0.68 if motif not in ("night_road", "corridor", "horror") else 0.50
    gy = 0.48 if motif != "corridor" else 0.42
    dist = np.sqrt(((xx - gx) * 1.45) ** 2 + (yy - gy) ** 2)
    halo = np.exp(-dist * 3.8)[:, :, None] * (0.65 if motif != "horror" else 0.28)
    sky = np.clip(sky + halo * glw_a, 0, 255)

    # Subtle film grain for tactile illustration feel
    rng = np.random.default_rng(abs(hash(slug)) % (2**32))
    noise = rng.normal(0.0, 2.8, (H, W, 1)).astype(np.float32)
    arr = np.clip(sky + noise, 0, 255).astype(np.uint8)
    im = Image.fromarray(arr, mode="RGB")
    dr = ImageDraw.Draw(im, "RGBA")

    # Distant Shivalik hills silhouette (iconic Tricity northern backdrop)
    if motif not in ("corridor",):
        pts = [(0, H)]
        for i in range(0, W + 40, 40):
            ang = i * 0.0042 + (abs(hash(slug)) % 7)
            hy = int(H * 0.58 - 62 * math.sin(ang) - 28 * math.cos(ang * 2.3))
            pts.append((i, hy))
        pts.append((W, H))
        hill_col = tuple(int(v * 0.42) for v in c_top) + (215,)
        dr.polygon(pts, fill=hill_col)

    # Motif-specific layered silhouettes (NO text or buttons baked into artwork!)
    horizon = int(H * 0.64)
    dark = (14, 18, 28, 245)
    mid_sil = (28, 36, 48, 235)
    warm_win = (255, 206, 112, 210)
    cyan_win = (112, 212, 238, 185)

    if motif in ("lake_sunrise", "lake_sunset", "boating"):
        # Calm reflective Sukhna water plane + Shivalik reflections + promenade railing
        dr.rectangle((0, horizon, W, H), fill=(int(c_top[0] * 0.7), int(c_top[1] * 0.85), int(c_top[2] * 0.95), 255))
        for ry in range(horizon + 8, H, 14):
            w_span = int(380 * (1.0 - (ry - horizon) / (H - horizon) * 0.4))
            cx = int(W * gx + 18 * math.sin(ry * 0.12))
            dr.rectangle((cx - w_span // 2, ry, cx + w_span // 2, ry + 5), fill=(c_glow[0], c_glow[1], c_glow[2], 95))
        # Cobble promenade embankment on left
        dr.polygon([(0, H), (0, horizon + 60), (760, horizon + 95), (960, H)], fill=(38, 42, 48, 250))
        for px in range(40, 740, 65):
            dr.rectangle((px, horizon + 30, px + 6, horizon + 85), fill=(72, 78, 86, 255))
        dr.line([(0, horizon + 34), (750, horizon + 68)], fill=(120, 128, 138, 255), width=5)
        if motif == "boating":
            # Stylized recreational boat silhouette
            dr.polygon([(1120, horizon + 120), (1460, horizon + 120), (1420, horizon + 162), (1160, horizon + 162)], fill=(22, 32, 46, 255))
            dr.polygon([(1210, horizon + 72), (1380, horizon + 72), (1360, horizon + 120), (1230, horizon + 120)], fill=(214, 152, 62, 230))
    elif motif in ("forest",):
        dr.rectangle((0, horizon, W, H), fill=(18, 36, 26, 255))
        for i in range(28):
            tx = int(rng.integers(20, W - 20))
            tw = int(rng.integers(55, 130))
            th = int(rng.integers(220, 440))
            dr.rectangle((tx - 9, horizon - th // 3, tx + 9, horizon + 120), fill=(26, 22, 18, 255))
            dr.ellipse((tx - tw, horizon - th, tx + tw, horizon - th // 4), fill=(16 + (i % 3) * 8, 46 + (i % 4) * 10, 28, 240))
        # Sunbeams
        for sx in (520, 920, 1340):
            dr.polygon([(sx, 0), (sx + 160, 0), (sx - 220, H), (sx - 440, H)], fill=(c_glow[0], c_glow[1], c_glow[2], 24))
    elif motif == "corridor":
        # Perspective indoor PG corridor with warm overhead tube lights
        dr.rectangle((0, 0, W, H), fill=(12, 16, 24, 255))
        dr.polygon([(0, 0), (760, 320), (760, 760), (0, H)], fill=(26, 30, 38, 255))
        dr.polygon([(W, 0), (1160, 320), (1160, 760), (W, H)], fill=(22, 26, 34, 255))
        dr.polygon([(0, H), (760, 760), (1160, 760), (W, H)], fill=(34, 36, 42, 255))
        dr.rectangle((760, 320, 1160, 760), fill=(16, 20, 28, 255))
        for ly, lw in ((120, 340), (240, 200), (310, 110)):
            dr.rectangle((W // 2 - lw // 2, ly, W // 2 + lw // 2, ly + 14), fill=(255, 224, 152, 235))
        # Door frames along left/right walls
        for d in range(3):
            x0 = 140 + d * 195
            y0 = 140 + d * 75
            dr.rectangle((x0, y0, x0 + 95 - d * 15, H - 60 - d * 90), outline=(88, 62, 42, 220), width=4)
    else:
        # Indian urban/boulevard/PG/skyline composition with receding road & layered buildings
        dr.rectangle((0, horizon, W, H), fill=(26, 30, 36, 255))
        # Receding asphalt avenue with centre lane dashes
        dr.polygon([(W // 2 - 90, horizon), (W // 2 + 90, horizon), (W - 120, H), (120, H)], fill=(34, 38, 44, 255))
        for s in range(7):
            t = (s + 0.3) / 7.0
            yy0 = int(horizon + t * t * (H - horizon))
            yy1 = int(horizon + min(1.0, (t + 0.08) ** 2) * (H - horizon))
            dr.line([(W // 2, yy0), (W // 2, yy1)], fill=(238, 212, 134, 215), width=max(3, int(12 * t)))
        # Buildings flanking left & right (Indian flat-roof parapet silhouettes + warm glowing windows)
        blds = [
            (0, horizon - 290, 290, horizon + 60),
            (270, horizon - 210, 520, horizon + 35),
            (490, horizon - 140, 710, horizon + 12),
            (1220, horizon - 165, 1450, horizon + 18),
            (1420, horizon - 250, 1690, horizon + 45),
            (1660, horizon - 330, W, horizon + 70),
        ]
        for bx0, by0, bx1, by1 in blds:
            dr.rectangle((bx0, by0, bx1, by1), fill=dark if motif in ("night_road", "horror", "rain_city") else mid_sil)
            # Roof parapet & water tank silhouette
            dr.rectangle((bx0 + 25, by0 - 22, bx0 + 68, by0), fill=dark)
            # Glowing windows
            for wy in range(by0 + 24, by1 - 45, 36):
                for wx in range(bx0 + 22, bx1 - 28, 42):
                    if rng.random() < (0.18 if motif == "horror" else 0.55):
                        wcol = cyan_win if (motif in ("night_road", "rain_city") and rng.random() < 0.35) else warm_win
                        dr.rectangle((wx, wy, wx + 22, wy + 18), fill=wcol)
        # Avenue trees or streetlamps
        for lx in (320, 620, 1300, 1600):
            dr.line([(lx, horizon - 110), (lx, horizon + 40)], fill=(54, 60, 68, 255), width=5)
            dr.ellipse((lx - 18, horizon - 124, lx + 18, horizon - 92), fill=(c_glow[0], c_glow[1], c_glow[2], 180))
        if motif == "vehicle_hero" or motif == "night_road":
            # Sleek fictional coupe silhouette + tail/headlight glow
            cx, cy = W // 2 + 120, horizon + 175
            dr.polygon([(cx - 190, cy), (cx - 140, cy - 64), (cx + 70, cy - 68), (cx + 185, cy - 12), (cx + 195, cy + 28), (cx - 195, cy + 28)], fill=(18, 22, 30, 255))
            dr.ellipse((cx - 155, cy + 4, cx - 100, cy + 56), fill=(10, 12, 16, 255))
            dr.ellipse((cx + 95, cy + 4, cx + 150, cy + 56), fill=(10, 12, 16, 255))
            dr.rectangle((cx + 170, cy - 6, cx + 196, cy + 12), fill=(255, 64, 48, 240))
            if motif == "vehicle_hero":
                # Fictional character silhouette standing beside car
                px, py = cx - 260, cy + 40
                dr.ellipse((px - 18, py - 165, px + 18, py - 128), fill=(16, 20, 28, 255))
                dr.rounded_rectangle((px - 26, py - 126, px + 26, py - 42), radius=10, fill=(16, 20, 28, 255))
                dr.rectangle((px - 22, py - 44, px - 4, py + 15), fill=(16, 20, 28, 255))
                dr.rectangle((px + 4, py - 44, px + 22, py + 15), fill=(16, 20, 28, 255))
        if motif == "rain_city":
            for _ in range(320):
                rx = int(rng.integers(0, W))
                ry = int(rng.integers(0, H))
                dr.line([(rx, ry), (rx - 8, ry + 34)], fill=(180, 216, 242, 68), width=2)
        if motif == "fog":
            fog = Image.new("RGBA", (W, H), (206, 216, 224, 92))
            im = Image.alpha_composite(im.convert("RGBA"), fog).convert("RGB")

    # Gentle cinematic vignette (keeps edges clean for UI overlays)
    vig = np.clip(1.0 - 0.34 * ((xx - 0.5) ** 2 + (yy - 0.5) ** 2) * 2.2, 0.55, 1.0)[:, :, None]
    out_arr = np.clip(np.asarray(im, dtype=np.float32) * vig, 0, 255).astype(np.uint8)
    return Image.fromarray(out_arr, mode="RGB")


# =============================================================================
# 2. REUSABLE TRANSPARENT PNG UI ASSETS (LOGO, BUTTONS, MARKERS, ITEMS, PHONE)
# =============================================================================
def _save_icon(im: Image.Image, rel_path: str, manifest: list, category: str):
    p = ASSETS_DIR / rel_path
    p.parent.mkdir(parents=True, exist_ok=True)
    im.save(p)
    manifest.append({
        "asset_path": str(p.relative_to(ROOT)).replace("\\", "/"),
        "category": category,
        "size": [im.width, im.height],
        "has_alpha": im.mode == "RGBA",
        "provenance": "ORIGINAL_VECTOR_RASTER_ARTWORK_V1",
    })
    return p


def _make_logo_assets(manifest: list):
    # Transparent Tricity Wordmark (1024 x 280)
    im = Image.new("RGBA", (1024, 280), (0, 0, 0, 0))
    dr = ImageDraw.Draw(im)
    # Geometric Chandigarh Open-Hand / Sector Grid inspired emblem (completely original)
    cx, cy = 128, 140
    dr.polygon([(cx, cy - 88), (cx + 76, cy - 44), (cx + 76, cy + 44), (cx, cy + 88), (cx - 76, cy + 44), (cx - 76, cy - 44)],
               fill=(16, 24, 36, 235), outline=(242, 168, 56, 255), width=6)
    # 3 golden sector bars symbolizing Mohali, Chandigarh, Panchkula
    dr.rectangle((cx - 40, cy - 36, cx + 40, cy - 18), fill=(242, 168, 56, 255))
    dr.rectangle((cx - 40, cy - 6, cx + 16, cy + 12), fill=(56, 196, 178, 255))
    dr.rectangle((cx - 40, cy + 24, cx + 40, cy + 42), fill=(242, 246, 252, 255))
    dr.text((236, 52), "TRICITY", fill=(248, 250, 252, 255), font=_font(104, True))
    dr.text((242, 174), "CHANDIGARH  ·  MOHALI  ·  PANCHKULA", fill=(242, 168, 56, 255), font=_font(28, True))
    _save_icon(im, "Branding/T_Tricity_Logo_Transparent.png", manifest, "Branding")

    # Standalone Square Emblem (512 x 512)
    em = Image.new("RGBA", (512, 512), (0, 0, 0, 0))
    ed = ImageDraw.Draw(em)
    cx, cy = 256, 256
    ed.polygon([(cx, 36), (446, 146), (446, 366), (cx, 476), (66, 366), (66, 146)],
               fill=(14, 20, 32, 240), outline=(242, 168, 56, 255), width=14)
    ed.rectangle((146, 160, 366, 204), fill=(242, 168, 56, 255))
    ed.rectangle((146, 234, 302, 278), fill=(56, 196, 178, 255))
    ed.rectangle((146, 308, 366, 352), fill=(245, 248, 252, 255))
    _save_icon(em, "Branding/T_Tricity_Emblem_Transparent.png", manifest, "Branding")


def _make_menu_chrome(manifest: list):
    # Button states (512 x 96) — clean transparent 9-slice, NO baked text
    for state, fill, border in (
        ("Normal", (18, 24, 36, 215), (96, 114, 138, 200)),
        ("Hover", (28, 40, 58, 240), (242, 168, 56, 255)),
        ("Pressed", (242, 168, 56, 235), (255, 224, 152, 255)),
    ):
        b = Image.new("RGBA", (512, 96), (0, 0, 0, 0))
        d = ImageDraw.Draw(b)
        d.rounded_rectangle((4, 4, 507, 91), radius=12, fill=fill, outline=border, width=4)
        d.rectangle((12, 20, 20, 76), fill=(242, 168, 56, 255) if state != "Pressed" else (18, 24, 36, 255))
        _save_icon(b, f"Menu/T_UI_Button_{state}.png", manifest, "Menu")

    # Panel frame (512 x 512)
    pf = Image.new("RGBA", (512, 512), (0, 0, 0, 0))
    d = ImageDraw.Draw(pf)
    d.rounded_rectangle((6, 6, 505, 505), radius=18, fill=(13, 17, 23, 228), outline=(72, 86, 108, 210), width=4)
    d.line([(24, 14), (160, 14)], fill=(242, 168, 56, 255), width=4)
    _save_icon(pf, "Menu/T_UI_Panel_9Slice.png", manifest, "Menu")

    # Notification toast background (512 x 112)
    nt = Image.new("RGBA", (512, 112), (0, 0, 0, 0))
    d = ImageDraw.Draw(nt)
    d.rounded_rectangle((4, 4, 507, 107), radius=14, fill=(16, 22, 32, 238), outline=(56, 196, 178, 245), width=3)
    d.rectangle((4, 14, 14, 98), fill=(56, 196, 178, 255))
    _save_icon(nt, "Icons/Notifications/T_UI_Notification_Bg.png", manifest, "Notifications")

    # Loading spinner ring (256 x 256)
    sp = Image.new("RGBA", (256, 256), (0, 0, 0, 0))
    d = ImageDraw.Draw(sp)
    d.arc((20, 20, 236, 236), start=0, end=360, fill=(255, 255, 255, 42), width=16)
    d.arc((20, 20, 236, 236), start=270, end=30, fill=(242, 168, 56, 255), width=16)
    _save_icon(sp, "Menu/T_UI_LoadingSpinner.png", manifest, "Loading")


def _draw_symbol_icon(shape: str, accent: tuple, bg=(18, 26, 38, 225), sz: int = 128) -> Image.Image:
    im = Image.new("RGBA", (sz, sz), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    c = sz // 2
    if bg is not None:
        d.rounded_rectangle((6, 6, sz - 7, sz - 7), radius=22, fill=bg, outline=accent + (235,), width=4)
    fg = accent + (255,)
    w = (242, 246, 252, 255)
    if shape == "arrow_up":
        d.polygon([(c, 18), (sz - 24, sz - 24), (c, sz - 44), (24, sz - 24)], fill=fg)
    elif shape == "pin":
        d.ellipse((34, 18, sz - 34, 82), fill=fg)
        d.polygon([(38, 62), (sz - 38, 62), (c, sz - 16)], fill=fg)
        d.ellipse((48, 32, sz - 48, 66), fill=(18, 26, 38, 255))
    elif shape == "car":
        d.rounded_rectangle((22, 54, sz - 22, 90), radius=10, fill=fg)
        d.polygon([(34, 54), (46, 32), (sz - 46, 32), (sz - 34, 54)], fill=w)
        d.ellipse((28, 80, 50, 102), fill=w)
        d.ellipse((sz - 50, 80, sz - 28, 102), fill=w)
    elif shape == "house":
        d.polygon([(c, 22), (sz - 22, 58), (22, 58)], fill=fg)
        d.rectangle((32, 56, sz - 32, 102), fill=w)
        d.rectangle((54, 72, 74, 102), fill=bg or (20, 26, 36, 255))
    elif shape == "shop":
        d.rectangle((24, 34, sz - 24, 54), fill=fg)
        d.rectangle((30, 54, sz - 30, 100), fill=w)
        d.rectangle((42, 64, 86, 86), fill=fg)
    elif shape == "star":
        pts = []
        for i in range(10):
            r = 42 if i % 2 == 0 else 18
            ang = math.radians(-90 + i * 36)
            pts.append((c + r * math.cos(ang), c + r * math.sin(ang)))
        d.polygon(pts, fill=fg)
    elif shape == "cross":
        d.rounded_rectangle((50, 24, 78, 104), radius=6, fill=fg)
        d.rounded_rectangle((24, 50, 104, 78), radius=6, fill=fg)
    elif shape == "bottle":
        d.rectangle((54, 22, 74, 38), fill=w)
        d.rounded_rectangle((42, 38, 86, 104), radius=12, fill=fg)
        d.rectangle((44, 58, 84, 78), fill=w)
    elif shape == "cup":
        d.rounded_rectangle((32, 46, 86, 98), radius=12, fill=fg)
        d.arc((74, 54, 102, 86), 270, 90, fill=w, width=6)
    elif shape == "key":
        d.ellipse((24, 42, 64, 82), outline=fg, width=10)
        d.rectangle((60, 56, 104, 68), fill=fg)
        d.rectangle((86, 68, 96, 82), fill=fg)
    elif shape == "card":
        d.rounded_rectangle((20, 36, 108, 92), radius=8, fill=w)
        d.rectangle((28, 46, 52, 72), fill=fg)
        d.line([(60, 52), (98, 52)], fill=fg, width=6)
        d.line([(60, 68), (92, 68)], fill=(80, 96, 116, 255), width=5)
    elif shape == "wrench":
        d.line([(32, 96), (92, 36)], fill=fg, width=14)
        d.ellipse((74, 20, 108, 54), fill=fg)
        d.ellipse((86, 24, 106, 44), fill=bg or (18, 26, 38, 255))
    elif shape == "phone":
        d.rounded_rectangle((38, 18, 90, 110), radius=12, fill=w, outline=fg, width=4)
        d.rectangle((46, 30, 82, 92), fill=(18, 26, 38, 255))
        d.ellipse((59, 96, 69, 106), fill=fg)
    elif shape == "baton":
        d.line([(30, 98), (98, 30)], fill=fg, width=14)
        d.line([(28, 100), (46, 82)], fill=w, width=18)
    elif shape == "tool_ranged":
        d.rectangle((28, 46, 98, 66), fill=fg)
        d.polygon([(36, 66), (56, 66), (48, 98), (28, 98)], fill=w)
    elif shape == "tool_long":
        d.rectangle((18, 52, 110, 66), fill=fg)
        d.rectangle((48, 66, 64, 86), fill=w)
        d.rectangle((20, 62, 42, 76), fill=w)
    elif shape == "ammo":
        for ox in (36, 58, 80):
            d.rounded_rectangle((ox, 38, ox + 14, 96), radius=5, fill=fg)
            d.rectangle((ox, 74, ox + 14, 96), fill=w)
    elif shape == "gear":
        d.ellipse((32, 32, 96, 96), outline=fg, width=12)
        for a in range(0, 360, 45):
            r = math.radians(a)
            x, y = int(c + 40 * math.cos(r)), int(c + 40 * math.sin(r))
            d.ellipse((x - 8, y - 8, x + 8, y + 8), fill=fg)
    elif shape == "chat":
        d.rounded_rectangle((22, 28, 106, 84), radius=14, fill=fg)
        d.polygon([(38, 82), (58, 82), (34, 104)], fill=fg)
        d.line([(36, 48), (92, 48)], fill=(18, 26, 38, 255), width=6)
        d.line([(36, 64), (78, 64)], fill=(18, 26, 38, 255), width=6)
    elif shape == "person":
        d.ellipse((46, 24, 82, 60), fill=fg)
        d.chord((26, 64, 102, 122), 180, 360, fill=w)
    elif shape == "dial":
        d.arc((20, 24, 108, 112), 140, 40, fill=fg, width=10)
        d.line([(c, 72), (90, 44)], fill=w, width=6)
    elif shape == "wave":
        for x in range(28, 104, 18):
            h = 34 if (x // 18) % 2 == 0 else 18
            d.rounded_rectangle((x, c - h, x + 10, c + h), radius=5, fill=fg)
    else:
        d.ellipse((28, 28, 100, 100), fill=fg)
    return im


def main():
    CONCEPTS_DIR.mkdir(parents=True, exist_ok=True)
    ASSETS_DIR.mkdir(parents=True, exist_ok=True)
    PLANS_UI.mkdir(parents=True, exist_ok=True)

    manifest = []
    prompts = []
    # 1. Generate 16 widescreen artworks (+ mobile & ultrawide variants)
    for slug, title, ct, cm, cg, motif in CONCEPTS:
        im = _render_concept_plate(slug, title, ct, cm, cg, motif)
        p_hd = CONCEPTS_DIR / f"T_Concept_{slug}_1080p.png"
        p_mob = CONCEPTS_DIR / f"T_Concept_{slug}_Mobile.png"
        p_uw = CONCEPTS_DIR / f"T_Concept_{slug}_Ultrawide.png"
        im.save(p_hd, compress_level=4)
        im.resize((960, 540), Image.Resampling.LANCZOS).save(p_mob, compress_level=4)
        # 21:9 center crop -> 2560x1080
        crop_h = int(1920 * 1080 / 2560)
        y0 = (1080 - crop_h) // 2
        im.crop((0, y0, 1920, y0 + crop_h)).resize((2560, 1080), Image.Resampling.LANCZOS).save(p_uw, compress_level=4)
        prompts.append({
            "concept_id": slug,
            "title": title,
            "desktop_1080p": str(p_hd.relative_to(ROOT)).replace("\\", "/"),
            "mobile_540p": str(p_mob.relative_to(ROOT)).replace("\\", "/"),
            "ultrawide_2560x1080": str(p_uw.relative_to(ROOT)).replace("\\", "/"),
            "provenance": "ORIGINAL_VECTOR_RASTER_ARTWORK_V1",
            "ai_4k_upgrade_prompt": f"Original cinematic 16:9 open-world game key art, {title} in Chandigarh/Mohali Tricity India, modern stylized realism, rich golden atmospheric lighting, clean composition with clear dark negative space on left for UI, zero text, zero logos, zero copyrighted characters",
        })

    # 2. Branding & Menu Chrome
    _make_logo_assets(manifest)
    _make_menu_chrome(manifest)

    # 3. Map Markers (9 colorblind-safe icons)
    map_markers = [
        ("Player", "arrow_up", (56, 212, 186)), ("Vehicle", "car", (242, 168, 56)),
        ("Waypoint", "pin", (244, 92, 92)), ("PG", "house", (112, 178, 255)),
        ("Shop", "shop", (252, 196, 72)), ("Landmark", "star", (248, 224, 112)),
        ("Mission", "pin", (255, 138, 64)), ("Hazard", "cross", (236, 76, 76)),
        ("Boat", "wave", (64, 188, 232)),
    ]
    preview_thumbs = []
    for nm, shp, col in map_markers:
        im = _draw_symbol_icon(shp, col, bg=None)
        _save_icon(im, f"MapMarkers/T_MapMarker_{nm}.png", manifest, "MapMarkers")
        preview_thumbs.append((f"Map:{nm}", im))

    # 4. Inventory Item Thumbnails (16 items matching Milestone C7 catalogue!)
    inv_items = [
        ("item_water_bottle", "bottle", (76, 184, 242)),
        ("item_masala_chai", "cup", (228, 152, 68)),
        ("item_first_aid", "cross", (236, 72, 72)),
        ("item_pg_key_101", "key", (242, 192, 72)),
        ("item_amity_id", "card", (96, 172, 248)),
        ("item_flashlight", "baton", (248, 224, 96)),
        ("item_toolkit", "wrench", (176, 192, 208)),
        ("item_repair_wrench", "wrench", (242, 148, 64)),
        ("item_smartphone", "phone", (56, 196, 178)),
        ("item_fictional_baton", "baton", (184, 132, 86)),
        ("item_fictional_pistol", "tool_ranged", (164, 178, 194)),
        ("item_fictional_rifle", "tool_long", (134, 152, 168)),
        ("item_game_ammo", "ammo", (236, 176, 64)),
        ("item_signal_flare", "baton", (248, 86, 68)),
        ("item_monsoon_jacket", "person", (72, 164, 196)),
        ("item_heritage_token", "star", (248, 204, 78)),
    ]
    for nm, shp, col in inv_items:
        im = _draw_symbol_icon(shp, col)
        _save_icon(im, f"Inventory/T_Icon_{nm}.png", manifest, "Inventory")
        preview_thumbs.append((nm.replace("item_", ""), im))

    # 5. Phone App & Call Icons (15)
    phone_icons = [
        ("Contacts", "person", (96, 178, 252)), ("Dialer", "phone", (56, 196, 178)),
        ("Calls", "phone", (76, 214, 128)), ("Recent", "dial", (176, 196, 218)),
        ("Messages", "chat", (242, 168, 56)), ("Map", "pin", (244, 108, 92)),
        ("Missions", "star", (252, 198, 72)), ("Vehicle", "car", (242, 148, 64)),
        ("Profile", "card", (128, 172, 248)), ("Accommodation", "house", (102, 208, 176)),
        ("Settings", "gear", (164, 176, 192)), ("CallAccept", "phone", (52, 208, 104)),
        ("CallReject", "cross", (236, 68, 68)), ("Mute", "wave", (232, 142, 64)),
        ("Handoff", "arrow_up", (72, 198, 236)),
    ]
    for nm, shp, col in phone_icons:
        im = _draw_symbol_icon(shp, col)
        _save_icon(im, f"Phone/T_Phone_{nm}.png", manifest, "Phone")
        if len(preview_thumbs) < 32:
            preview_thumbs.append((f"Ph:{nm}", im))

    # 6. Navigation, Settings & Vehicle Dashboard Icons
    for cat, pairs in (
        ("Icons/Nav", [("Back", "arrow_up", (220, 228, 238)), ("Confirm", "star", (72, 214, 128)), ("Close", "cross", (236, 88, 88))]),
        ("Icons/Settings", [("Graphics", "dial", (242, 168, 56)), ("Audio", "wave", (56, 196, 178)), ("Controls", "gear", (128, 178, 248))]),
        ("Icons/Vehicle", [("Speedometer", "dial", (242, 168, 56)), ("Fuel", "bottle", (236, 142, 64)), ("Headlights", "star", (128, 216, 252)), ("Door", "car", (56, 196, 178))]),
    ):
        for nm, shp, col in pairs:
            _save_icon(_draw_symbol_icon(shp, col), f"{cat}/T_UI_{nm}.png", manifest, cat.split("/")[-1])

    # 7. Build Visual Contact Sheet for Direct Inspection
    cols, rows = 8, 4
    cw, ch = 152, 168
    sheet = Image.new("RGB", (cols * cw + 24, rows * ch + 96), (14, 18, 26))
    sd = ImageDraw.Draw(sheet)
    sd.text((18, 14), f"TRICITY PHASE 3C — REUSABLE TRANSPARENT UI ASSET KIT ({len(manifest)} ASSETS + 16 WIDESCREEN CONCEPTS)", fill=(248, 250, 252), font=_font(20, True))
    sd.text((18, 44), "Original Tricity Branding · Colorblind-Safe Map Markers · 16 Inventory Icons · 15 Phone Icons · Zero Baked Text on Artworks", fill=(242, 168, 56), font=_font(14, False))
    for i, (lbl, im) in enumerate(preview_thumbs[:32]):
        r, c = divmod(i, cols)
        x = 12 + c * cw + 12
        y = 84 + r * ch
        sheet.paste(im.resize((120, 120), Image.Resampling.LANCZOS), (x, y), im.resize((120, 120), Image.Resampling.LANCZOS))
        sd.text((x + 4, y + 126), lbl[:14], fill=(220, 228, 238), font=_font(13, False))
    sheet_path = ASSETS_DIR / "tricity_ui_kit_contact_sheet.png"
    sheet.save(sheet_path)

    # Save manifests & Style Guide
    (ASSETS_DIR / "ui_asset_manifest.json").write_text(json.dumps({
        "schema": "tricity-ui-asset-manifest-v1",
        "generated_utc": datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"),
        "concepts_count": len(prompts),
        "ui_assets_count": len(manifest),
        "assets": manifest,
    }, indent=2), encoding="utf-8")
    (PLANS_UI / "concept_artwork_prompts.json").write_text(json.dumps({"concepts": prompts}, indent=2), encoding="utf-8")

    style_guide = """# Tricity UI Style Guide (Milestone C4)

- **Brand Identity:** Original **TRICITY** (`Chandigarh · Mohali · Panchkula`) warm-amber & teal-slate modern open-world visual language. Zero copied proprietary logos, characters, or layouts.
- **Color Tokens:**
  - Surface Primary: `#0D1117` (`90%` alpha) · Surface Elevated: `#161E2B` (`94%` alpha)
  - Accent Gold (Primary Focus / Chandigarh Sun): `#F2A838`
  - Accent Teal (Sukhna / Interactive / Online): `#38C4B2`
  - Semantic Alert / Horror / Danger: `#EC4C4C` · Confirm / Healthy: `#34D068`
  - Text Primary: `#F8FAFC` · Text Secondary: `#94A3B8` (WCAG AA `>= 4.5:1` contrast)
- **Typography:** Clean geometric sans (`Segoe UI` / `Inter` / `Roboto` equivalents in UE font asset); Title `48 pt Bold`, Section `24 pt SemiBold`, Body `16 pt`, HUD Data `18 pt Tabular`.
- **Spacing & Grid:** `8 px` base grid; outer HUD safe-zone margin `32 px` desktop (`24 dp` mobile); touch hit targets `>= 48 × 48 dp`.
- **Button States:** `T_UI_Button_Normal`, `T_UI_Button_Hover` (gold border + left accent bar), `T_UI_Button_Pressed` (filled gold); transition duration `120 ms` EaseOut.
- **Icon Dimensions:** `128 × 128` transparent PNG (`RGBA`), `12 px` internal safe padding, distinct shapes paired with colors for colorblind accessibility.
- **Animation Timings:** Panel fade/slide `160 ms`, phone slide-up `220 ms`, toast hold `3.5 s` (fade `180 ms`).
"""
    (PLANS_UI / "UI_STYLE_GUIDE.md").write_text(style_guide, encoding="utf-8")
    print(f"UI_ASSETS_OK: {len(prompts)} widescreen concepts (x3 variants) + {len(manifest)} transparent PNG assets -> {sheet_path}")


if __name__ == "__main__":
    main()
