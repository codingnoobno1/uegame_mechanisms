"""Create the Content/Tricity_UT folder tree from config/tricity_regions.json.

Layout:  Content/Tricity_UT/<City>/Sectors/<Sector>/<template folders>
         Content/Tricity_UT/<City>/FamousSpots/<Spot>/<template folders>
         Content/Tricity_UT/<City>/Corridors/<Corridor>/<template folders>

Idempotent and additive: it only creates missing folders, never deletes.
Unreal's Content Browser shows empty folders, so no placeholder assets are needed.

    python create_content_folders.py            # create
    python create_content_folders.py --dry-run  # just print
"""
import argparse
import json
from pathlib import Path

HERE = Path(__file__).resolve().parent
PROJECT = HERE.parent
KIND_DIR = {"sector": "Sectors", "spot": "FamousSpots", "corridor": "Corridors"}


def planned_folders(cfg):
    root = cfg["content_root"]
    assert root.startswith("/Game/"), "content_root must be under /Game/"
    base = PROJECT / "Content" / root[len("/Game/"):]
    out = [base / s for s in cfg["shared_folders"]]
    for city in cfg["cities"]:
        cdir = base / city["folder"]
        for kind_dir in KIND_DIR.values():
            out.append(cdir / kind_dir)
        for place in city["places"]:
            pdir = cdir / KIND_DIR[place["kind"]] / place["id"]
            out.append(pdir)
            out += [pdir / sub for sub in cfg["folder_templates"][place["kind"]]]
    return base, out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--config", default=str(HERE / "config" / "tricity_regions.json"))
    ap.add_argument("--dry-run", action="store_true")
    args = ap.parse_args()

    cfg = json.loads(Path(args.config).read_text(encoding="utf-8"))
    base, folders = planned_folders(cfg)
    created = 0
    for f in folders:
        if not f.exists():
            created += 1
            if not args.dry_run:
                f.mkdir(parents=True, exist_ok=True)
        if args.dry_run:
            print(f.relative_to(PROJECT))
    print(f"{len(folders)} folders planned under {base.relative_to(PROJECT)}, "
          f"{created} {'would be ' if args.dry_run else ''}created")


if __name__ == "__main__":
    main()
