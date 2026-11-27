"""Package M3.7 evidence into design/M37_ProductionCorridor/evidence/ (JPEG; *.jpg is git-ignored -> local only).
    python -I m37/m37_evidence.py
Sets: before_m36_pilot (M3.6 pilot map, same cameras), slice_v1_review (first slice pass, defects found), slice_final, corridor_final,
look-dev contact sheets, and before|after side-by-sides for the same camera (M3.6 pilot vs M3.7 slice)."""
import os
import shutil
from pathlib import Path

from PIL import Image, ImageDraw

SRC = Path(r"D:/uegame/amityhorror_build/M37/captures")
DST = Path(__file__).resolve().parents[1] / "design/M37_ProductionCorridor/evidence"
SETS = {"before_m36_pilot": "before_m36_pilot", "slice_v1_review": "slice_v1", "slice_final": "slice_final2", "corridor_final": "corridor_final2"}


def sheet(folder, out):
    names = sorted(f for f in os.listdir(folder) if f.endswith(".png"))
    rows = (len(names) + 3) // 4
    S = Image.new("RGB", (4 * 480, rows * 290), (0, 0, 0)); dr = ImageDraw.Draw(S)
    for k, n in enumerate(names):
        im = Image.open(folder / n).convert("RGB").resize((480, 270)); x, y = (k % 4) * 480, (k // 4) * 290
        S.paste(im, (x, y)); dr.text((x + 4, y + 272), n, fill=(255, 255, 0))
    S.save(out, quality=85)


def main():
    DST.mkdir(parents=True, exist_ok=True)
    for name, src in SETS.items():
        d = DST / name
        d.mkdir(exist_ok=True)
        for f in sorted((SRC / src).glob("*.png")):
            Image.open(f).convert("RGB").save(d / (f.stem + ".jpg"), quality=90)
        if (SRC / src / "captures.json").exists():
            shutil.copy(SRC / src / "captures.json", d / "captures.json")
        sheet(SRC / src, DST / ("sheet_%s.jpg" % name))
    cmp = DST / "before_after_m36_vs_m37_slice"
    cmp.mkdir(exist_ok=True)
    for f in sorted((SRC / "before_m36_pilot").glob("*.png")):
        b = SRC / SETS["slice_final"] / f.name
        if not b.exists():
            continue
        im = Image.new("RGB", (1920, 560), (0, 0, 0)); dr = ImageDraw.Draw(im)
        im.paste(Image.open(f).convert("RGB").resize((960, 540)), (0, 20)); im.paste(Image.open(b).convert("RGB").resize((960, 540)), (960, 20))
        dr.text((6, 3), "BEFORE: M3.6 pilot (LV_RoadFactoryV4_Pilot)", fill=(255, 255, 0)); dr.text((966, 3), "AFTER: M3.7 calibration slice (same camera)", fill=(255, 255, 0))
        im.save(cmp / (f.stem + ".jpg"), quality=88)
    lk = Path(r"D:/uegame/amityhorror_build/M37/lookdev")
    for s in lk.glob("_sheet*.jpg"):
        shutil.copy(s, DST / ("lookdev_asset_audit%s" % s.name[6:]))
    print("evidence ->", DST)


if __name__ == "__main__":
    main()
