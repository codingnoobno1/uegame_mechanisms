"""Validate Antigravity exchange batches against EXP01 asset contract v1.0.0 (stdlib only; reads PNG headers).
    python -I exp01_validate_exchange.py [batch_id ...]
-> D:/uegame/TricityAssetExchange/rejected/<batch>.txt for any rejected asset
-> WorldCompiler/exp01/EXP01_IMPORT_PLAN.json (validated assets + texture settings the UE importer applies)
Checks: required fields, id pattern + uniqueness (incl. previously imported), files exist, filename = <asset_id>_<channel>.png,
PNG size == resolution_px and power of two, channel count per map (normal/orm RGB, opacity grey or alpha), not 16-bit except height.
"""
import json
import os
import re
import struct
import sys
from pathlib import Path

EX = Path(r"D:\uegame\TricityAssetExchange")
OUT = Path(__file__).resolve().parent / "EXP01_IMPORT_PLAN.json"
ID_RE = re.compile(r"^(fac|mat|sgn|elv|imp|sky|tree|prop)_[a-z0-9]+(_[a-z0-9]+)*_v[0-9]{2}$")
REQ = ["asset_id", "category", "dimensions_m", "textures", "resolution_px", "view_angle", "pivot", "orientation", "source", "intended_lod"]
CHANNELS = {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}          # PNG colour type -> channel count (3 = palette)
# UE texture settings per channel (applied by exp01_import_ue.py)
SETTINGS = {"basecolor": {"srgb": True, "compression": "TC_DEFAULT", "lod_group": "TEXTUREGROUP_WORLD"},
            "normal": {"srgb": False, "compression": "TC_NORMALMAP", "lod_group": "TEXTUREGROUP_WORLD_NORMAL_MAP", "flip_green": False},
            "orm": {"srgb": False, "compression": "TC_MASKS", "lod_group": "TEXTUREGROUP_WORLD"},
            "opacity": {"srgb": False, "compression": "TC_GRAYSCALE", "lod_group": "TEXTUREGROUP_WORLD"},
            "emissive": {"srgb": True, "compression": "TC_DEFAULT", "lod_group": "TEXTUREGROUP_WORLD"},
            "height": None}                                 # not used by the EXP01 masters (recorded, not imported)


def png_info(p):
    with open(p, "rb") as f:
        h = f.read(33)
    if h[:8] != b"\x89PNG\r\n\x1a\n" or h[12:16] != b"IHDR":
        return None
    w, hh, depth, ctype = struct.unpack(">IIBB", h[16:26])
    return {"w": w, "h": hh, "depth": depth, "channels": CHANNELS.get(ctype, 0), "ctype": ctype}


def pow2(n): return n > 0 and (n & (n - 1)) == 0


def main(batches):
    imported = set()
    for f in (EX / "imported_log").glob("*.json"):
        try:
            imported |= set(json.loads(f.read_text(encoding="utf-8")).get("assets", {}).keys())
        except Exception:
            pass
    mans = sorted((EX / "manifests").glob("exp01_*.json"))
    if batches:
        mans = [m for m in mans if m.stem in batches]
    plan = {"schema": "exp01-import-plan-v1", "contract": "1.0.0", "batches": {}, "rejected": {}, "skipped_channels": []}
    seen = {}
    for mf in mans:
        m = json.loads(mf.read_text(encoding="utf-8"))
        bid = m.get("batch_id", mf.stem)
        errs_b, good = [], []
        if m.get("contract_version") != "1.0.0":
            errs_b.append("contract_version %r != 1.0.0" % m.get("contract_version"))
        for a in m.get("assets", []):
            aid = a.get("asset_id", "?"); errs = []
            for k in REQ:
                if k not in a:
                    errs.append("missing field " + k)
            if not ID_RE.match(aid):
                errs.append("bad asset_id pattern")
            if aid in seen:
                errs.append("duplicate asset_id (also in %s)" % seen[aid])
            if aid in imported and os.environ.get("EXP01_ALLOW_REIMPORT") != "1":
                errs.append("asset_id already imported earlier (new image needs a new vNN)")
            seen[aid] = bid
            res = a.get("resolution_px") or [0, 0]
            tex = {}
            for ch, rel in (a.get("textures") or {}).items():
                p = EX / rel
                if not p.exists():
                    errs.append("%s: file missing %s" % (ch, rel)); continue
                if p.name != "%s_%s.png" % (aid, ch):
                    errs.append("%s: filename %s != %s_%s.png" % (ch, p.name, aid, ch))
                info = png_info(p)
                if not info:
                    errs.append("%s: not a PNG" % ch); continue
                if [info["w"], info["h"]] != list(res):
                    errs.append("%s: size %dx%d != resolution_px %s" % (ch, info["w"], info["h"], res))
                if not (pow2(info["w"]) and pow2(info["h"])):
                    errs.append("%s: not power of two" % ch)
                if ch in ("normal", "orm") and info["channels"] < 3:
                    errs.append("%s: needs RGB, has %d channels" % (ch, info["channels"]))
                if ch == "opacity" and info["channels"] not in (1, 2, 4):
                    errs.append("opacity: expected grey/alpha, has %d channels" % info["channels"])
                if info["depth"] == 16 and ch != "height":
                    errs.append("%s: 16-bit only allowed for height" % ch)
                if SETTINGS.get(ch) is None:
                    plan["skipped_channels"].append("%s.%s" % (aid, ch)); continue
                tex[ch] = {"file": str(p), "w": info["w"], "h": info["h"], "channels": info["channels"], "settings": SETTINGS[ch]}
            if "basecolor" not in tex:
                errs.append("no basecolor")
            if errs:
                plan["rejected"].setdefault(bid, {})[aid] = errs
            else:
                good.append({"asset_id": aid, "category": a["category"], "variant_ids": a.get("variant_ids", []), "dimensions_m": a["dimensions_m"],
                             "atlas": a.get("atlas"), "textures": tex, "intended_lod": a.get("intended_lod"),
                             "contains_real_brand": (a.get("source") or {}).get("contains_real_brand"), "notes": (a.get("notes") or "")[:240]})
        if errs_b:
            plan["rejected"].setdefault(bid, {})["__batch__"] = errs_b
        plan["batches"][bid] = good
        rej = plan["rejected"].get(bid)
        rp = EX / "rejected" / (bid + ".txt")
        if rej:
            rp.write_text("\n".join("%s: %s" % (k, "; ".join(v)) for k, v in rej.items()) + "\n", encoding="utf-8")
        elif rp.exists():
            rp.unlink()
    atlas = EX / "incoming/exp01_m04_signboards/sgn_tricity_market_atlas_v01_uv_regions.json"
    if atlas.exists():
        plan["sign_atlas"] = json.loads(atlas.read_text(encoding="utf-8"))
    OUT.write_text(json.dumps(plan, indent=1), encoding="utf-8")
    n = sum(len(v) for v in plan["batches"].values()); r = sum(len(v) for v in plan["rejected"].values())
    print("validated %d assets in %d batches, rejected %d, skipped channels %d -> %s" % (n, len(plan["batches"]), r, len(plan["skipped_channels"]), OUT))
    for b, v in plan["rejected"].items():
        for k, e in v.items():
            print("  REJECT %s/%s: %s" % (b, k, "; ".join(e)))
    return 0 if r == 0 else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
