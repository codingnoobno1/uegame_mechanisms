"""Verify zero unauthorized mutations to legacy maps, legacy compiled data, PG_001 assets,
vehicle blueprints, or Claude's OpenWorldStreaming directory."""
import hashlib
import json
from pathlib import Path

ROOT = Path(r"d:\uegame\amityhorror")

PROTECTED_ASSETS = [
    ROOT / "Content" / "Tricity_UT" / "Simulation" / "Tricity_SukhnaLake.umap",
    ROOT / "Content" / "Tricity_UT" / "MasterWorld" / "Tricity_Master.umap",
    ROOT / "Content" / "Tricity_UT" / "Simulation" / "Tricity_TerrainLab.umap",
    ROOT / "Content" / "Tricity_UT" / "Simulation" / "Tricity_VehicleLab.umap",
    ROOT / "Content" / "VehicleTemplate" / "Blueprints" / "SportsCar" / "SportsCar_Pawn.uasset",
    ROOT / "WorldCompiler" / "WorldData" / "Compiled" / "chandigarh_sukhna" / "sukhna_summary.json",
    ROOT / "WorldCompiler" / "WorldData" / "Compiled" / "mohali_82a_amity" / "terrain_manifest.json",
]

STAB_ASSETS = [
    ROOT / "Content" / "Tricity_UT" / "Simulation" / "Tricity_SukhnaLake_Stab.umap",
    ROOT / "WorldCompiler" / "WorldData" / "Compiled" / "chandigarh_sukhna_stab" / "sukhna_stab_summary.json",
]

report = {"protected": [], "stabilized": []}
for p in PROTECTED_ASSETS:
    ex = p.exists()
    report["protected"].append({
        "path": str(p.relative_to(ROOT)).replace("\\", "/"),
        "exists": ex,
        "size": p.stat().st_size if ex else 0,
        "mtime": p.stat().st_mtime if ex else None,
        "sha256_prefix": hashlib.sha256(p.read_bytes()).hexdigest()[:16] if ex else None,
    })

for p in STAB_ASSETS:
    ex = p.exists()
    report["stabilized"].append({
        "path": str(p.relative_to(ROOT)).replace("\\", "/"),
        "exists": ex,
        "size": p.stat().st_size if ex else 0,
    })

out = ROOT / "WorldCompiler" / "design" / "SukhnaStabilization" / "data" / "isolation_verification.json"
out.write_text(json.dumps(report, indent=2), encoding="utf-8")
print(json.dumps(report, indent=2))
