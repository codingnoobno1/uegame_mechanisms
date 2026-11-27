"""Seed the component version registry (Phase 4A step 1, data only - no Unreal).

Inputs (read-only): Phase 3A manifest + validate report, Content files (SHA-256 on disk), aperture contracts,
PG_001 assets, shared materials, Compiled_v2 terrain manifest (Antigravity, recorded as external references).
Outputs: ../registry/version_registry.json, ../registry/change_registry.jsonl (append-only; one seed event).
Schema: ../contracts/world_asset_version_schema.json
"""
import glob
import hashlib
import json
import os
import time

HERE = os.path.dirname(os.path.abspath(__file__))
EOW = os.path.dirname(HERE)
WC = os.path.dirname(os.path.dirname(EOW))
PROJ = os.path.dirname(WC)
CONTENT = os.path.join(PROJ, "Content")
BATCH = os.path.join(PROJ, "Saved", "TricityCaptures", "OWS_Phase3A", "batches")
REG = os.path.join(EOW, "registry")
APC = os.path.join(REG, "aperture_contracts")
P3A = os.path.join(WC, "design", "OpenWorldStreaming", "phase3a")
NOW = time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime())
J = lambda p: json.load(open(p, encoding="utf-8"))  # noqa: E731


def game_to_file(path):
    return os.path.join(CONTENT, path[len("/Game/"):].replace("/", os.sep) + ".uasset")


def sha_file(p):
    return hashlib.sha256(open(p, "rb").read()).hexdigest() if os.path.exists(p) else None


def folder_assets(rel):
    out = []
    for f in sorted(glob.glob(os.path.join(CONTENT, rel, "**", "*.u*"), recursive=True)):
        out.append({"path": "/Game/" + os.path.relpath(f, CONTENT).replace(os.sep, "/").rsplit(".", 1)[0], "file_sha256": sha_file(f)})
    return out


man = J(os.path.join(BATCH, "manifest.json"))["assets"]
val = J(os.path.join(BATCH, "validate_report.json"))
passed = {v["id"]: v for v in val.get("validated", []) if v.get("pass")}
pil = J(os.path.join(P3A, "pilot_prepared.json"))
con = J(os.path.join(P3A, "construction_prepared.json"))
enter = {v: k for k, v in pil["enterable"].items()}
apc = {c["building_id"]: c for c in (J(f) for f in glob.glob(os.path.join(APC, "*.json")) if not f.endswith("contracts_report.json"))}

comps = []


def add(**kw):
    kw.setdefault("released_in", None)
    kw.setdefault("locked_manual", False)
    kw.setdefault("seeded_utc", NOW)
    comps.append(kw)


# shared material packages (Claude-owned)
add(component_id="MAT/OWS_Facade", kind="material_pkg", version="1.0", owner="claude_architecture",
    asset_paths=[a["path"] for a in folder_assets("Tricity_UT/OWS_Phase3A/Materials") if "FacadeFar" not in a["path"] and "Atlas" not in a["path"]],
    content_hash=None, evidence="56 MIs on M_OWS_Facade (Phase 3A batch 1, VERIFIED)")
far = [a for a in folder_assets("Tricity_UT/OWS_Phase3A/Materials") if "FacadeFar" in a["path"] or "Atlas" in a["path"]]
add(component_id="MAT/OWS_FacadeFar", kind="material_pkg", version="1.0", owner="claude_architecture", asset_paths=[a["path"] for a in far],
    rollback_asset_hashes={a["path"]: a["file_sha256"] for a in far}, content_hash=sha_file(os.path.join(P3A, "OWS_FacadeAtlas.png")),
    evidence="atlas + M_OWS_FacadeFar_v2 + MI_OWS_FacadeFar; far LODs validated 2026-11-26 (run ows-20261126-005753-val)")

# Phase 3A buildings
recs = [(r, "Pilot", "OWS") for r in pil["buildings"]] + [(r, "Construction", "OWSC") for r in con["buildings"]]
for r, folder, prefix in recs:
    bid = r["id"]
    short = bid.replace("ovt_", "").split("-")[0].replace("osm_way_", "")
    path = "/Game/Tricity_UT/OWS_Phase3A/Buildings/%s/SM_%s_%s" % (folder, prefix, short)
    m = man.get(path, {})
    fsha = sha_file(game_to_file(path))
    ok = bid in passed or (m.get("validate_run_id") is not None)
    c_ = apc.get(bid)
    int_mesh = "/Game/Tricity_UT/OWS_Phase3A/Interiors/SM_INT_%s" % short
    int_lvl = "/Game/Tricity_UT/OWS_Phase3A/Interiors/L_INT_%s" % short
    extracted = bid in enter and os.path.exists(game_to_file(int_mesh)) and os.path.exists(game_to_file(int_lvl).replace(".uasset", ".umap"))
    # version = <aperture contract major>.<minor>: an extracted shell is a new minor of its contract major
    ext_ver = ("%d.1" % (c_ or {}).get("version", 1)) if extracted else ("1.0" if ok else "0.1")
    add(component_id=bid + "/EXT", kind="exterior", version=ext_ver, owner="claude_architecture",
        asset_paths=[path] if fsha else [], content_hash=m.get("hash"), file_sha256=fsha,
        depends_on=[{"component_id": "MAT/OWS_Facade", "min_version": "1.0"}, {"component_id": "MAT/OWS_FacadeFar", "min_version": "1.0"}],
        status=("validated_promoted" if ok else ("built_unvalidated" if fsha else "missing")),
        evidence=("stage " + m.get("stage_run_id", "?") + " / validate " + m.get("validate_run_id", "?")) if ok else "Phase 3A rebuild v2 (2026-11-25), not individually validated",
        rollback_asset_hashes={path: fsha} if fsha else {})
    if bid in enter:
        c = apc.get(bid)
        cv = str((c or {}).get("version", 1))
        add(component_id=bid + "/APC", kind="aperture_contract", version=cv, owner="claude_architecture",
            asset_paths=["WorldCompiler/design/EvolvableOpenWorld/registry/aperture_contracts/%s.json" % bid],
            content_hash=c["exterior_envelope_hash"] if c else None, status="generated_validated" if c and c["validation"]["pass"] else "missing",
            history=(c or {}).get("history", []), evidence="ows_arch/aperture_compiler.py from arch_kit.Building.openings")
        if extracted:
            files = [int_mesh, int_lvl]
            add(component_id=bid + "/INT", kind="interior", version="1.0", owner="claude_architecture", asset_paths=files,
                rollback_asset_hashes={int_mesh: sha_file(game_to_file(int_mesh)), int_lvl: sha_file(game_to_file(int_lvl).replace(".uasset", ".umap"))},
                depends_on=[{"component_id": bid + "/APC", "min_version": cv}], status="separate_interior_level",
                evidence="extracted 2026-11-26: stage/validate/promote (6/6 pass) + walk test inside PASS; streamed by ATricityBuildingInterior")
        else:
            add(component_id=bid + "/INT", kind="interior", version="0.1", owner="claude_architecture", asset_paths=[path],
                depends_on=[{"component_id": bid + "/APC", "min_version": "1"}], status="embedded_in_exterior_lod0",
                migration="interior_extraction (doc 24): move Interior/Floor/Stair sections to L_INT_%s" % short,
                evidence="validate report lists MI_OWS_Interior/Floor/Stair sections in LOD0")

# PG_001 archetype (shell + kit + interior level)
pg_shell = folder_assets("Tricity_UT/Buildings/PG/PG_001")
pg_kit = folder_assets("Tricity_UT/Buildings/PG/Kit")
pg_int = [a for a in folder_assets("Tricity_UT/Buildings/PG/Maps") if "Interior" in a["path"]]
pg_mat = folder_assets("Tricity_UT/Buildings/PG/Materials")
c = apc.get("ARCH_PG_001")
add(component_id="ARCH_PG_001/APC", kind="aperture_contract", version="1", owner="claude_architecture",
    asset_paths=["WorldCompiler/design/EvolvableOpenWorld/registry/aperture_contracts/ARCH_PG_001.json"],
    content_hash=c["exterior_envelope_hash"] if c else None, status="generated_validated" if c and c["validation"]["pass"] else "missing")
add(component_id="ARCH_PG_001/EXT", kind="exterior", version="1.0", owner="claude_architecture", asset_paths=[a["path"] for a in pg_shell],
    rollback_asset_hashes={a["path"]: a["file_sha256"] for a in pg_shell}, depends_on=[{"component_id": "ARCH_PG_001/APC", "min_version": "1"},
                                                                                       {"component_id": "KIT/PG", "min_version": "1.0"}],
    status="built_verified_pgfactory", evidence="PGFactory runs (LOD, streaming, 100-PG HISM) 2026-11-24/25")
add(component_id="ARCH_PG_001/INT", kind="interior", version="1.0", owner="claude_architecture", asset_paths=[a["path"] for a in pg_int],
    rollback_asset_hashes={a["path"]: a["file_sha256"] for a in pg_int}, depends_on=[{"component_id": "ARCH_PG_001/APC", "min_version": "1"},
                                                                                     {"component_id": "KIT/PG", "min_version": "1.0"}],
    status="separate_interior_level", evidence="ATricityBuildingInterior loads PG001_Interior at the building transform (VERIFIED)")
add(component_id="KIT/PG", kind="furniture_pkg", version="1.0", owner="claude_architecture", asset_paths=[a["path"] for a in pg_kit + pg_mat],
    rollback_asset_hashes={a["path"]: a["file_sha256"] for a in pg_kit + pg_mat}, status="shared_kit")

# data-only components introduced by the upgrade demo: furniture packages, exterior overrides, mission levels
for fp in sorted(glob.glob(os.path.join(REG, "furniture", "*.json"))):
    pk = J(fp)
    add(component_id="%s/FURN" % pk["building_id"], kind="furniture_pkg", version="%d.0" % pk["package_version"], owner="claude_architecture",
        asset_paths=[os.path.relpath(fp, PROJ).replace("\\", "/")], content_hash=hashlib.sha256(open(fp, "rb").read()).hexdigest(),
        depends_on=[{"component_id": pk["building_id"] + "/APC", "min_version": str(pk["requires_aperture_contract"])}, {"component_id": pk["building_id"] + "/INT", "min_version": "1.0"}],
        status="applied_in_interior_level", evidence="%d items; doc 11 clearance rules" % len(pk["items"]))
for op in sorted(glob.glob(os.path.join(REG, "overrides", "*.json"))):
    ov = json.load(open(op, encoding="utf-8-sig"))
    add(component_id="%s/OVR" % ov["building_id"], kind="exterior_override", version="%s.0" % ov.get("version", 1), owner="claude_architecture",
        asset_paths=[os.path.relpath(op, PROJ).replace("\\", "/")], content_hash=hashlib.sha256(open(op, "rb").read()).hexdigest(),
        status="applied_at_build", evidence=ov.get("reason"), fields=ov.get("fields"))
for mp in sorted(glob.glob(os.path.join(CONTENT, "Tricity_UT", "OWS_Phase3A", "Missions", "*.umap"))):
    gp = "/Game/" + os.path.relpath(mp, CONTENT).replace(os.sep, "/").rsplit(".", 1)[0]
    add(component_id="MISSION/" + os.path.basename(mp).rsplit(".", 1)[0], kind="mission", version="1.0", owner="claude_architecture",
        asset_paths=[gp], rollback_asset_hashes={gp: sha_file(mp)}, status="mission_level_streamed", evidence="upgrade demo v4")

# Antigravity terrain components (external references - owner is Antigravity; Claude never edits them)
tm = J(os.path.join(WC, "WorldData", "Compiled_v2", "mohali_82a_amity", "terrain_manifest.json"))
for comp in tm.get("components", []):
    add(component_id="TERRAIN/mohali_82a_amity/C%02d_%02d" % (comp["cx"], comp["cy"]), kind="terrain", version=tm.get("generator_version", "?"),
        owner="antigravity_geography", content_hash=comp.get("height_sha256"), weight_hash=comp.get("weight_sha256"),
        locked_manual=bool(comp.get("locked_manual")), status="external_reference", asset_paths=[])

# user's hand-built Amity content (locked: generators must never overwrite)
for rel in ("newmaps",):
    if os.path.isdir(os.path.join(CONTENT, rel)):
        add(component_id="USER/amity_" + rel, kind="manual_content", version="user", owner="user_manual", locked_manual=True,
            asset_paths=["/Game/%s/**" % rel], status="locked_manual", evidence="user's hand-built Amity campus/horror levels")

counts = {}
for c_ in comps:
    counts[c_["kind"] + ":" + c_.get("status", "")] = counts.get(c_["kind"] + ":" + c_.get("status", ""), 0) + 1
os.makedirs(REG, exist_ok=True)
json.dump({"schema": "tricity-world-asset-version-registry-v1", "seeded_utc": NOW, "seeded_by": "claude_architecture (Phase 4A step 1)",
           "inputs": {"phase3a_manifest": os.path.relpath(os.path.join(BATCH, "manifest.json"), PROJ), "validate_run_id": val.get("run_id")},
           "counts": counts, "components": comps}, open(os.path.join(REG, "version_registry.json"), "w", encoding="utf-8"), indent=1)
cr = os.path.join(REG, "change_registry.jsonl")
already_seeded = os.path.exists(cr) and any('"registry_seed"' in line for line in open(cr, encoding="utf-8"))
with open(cr, "a", encoding="utf-8") as f:
    if already_seeded:      # re-runs refresh the registry; changes themselves are logged by the change that made them
        f = open(os.devnull, "w")
    f.write(json.dumps({"utc": NOW, "agent": "claude_architecture", "component_id": "*", "change_type": "registry_seed",
                        "files_touched": ["registry/version_registry.json", "registry/aperture_contracts/*.json"], "versions": None,
                        "dirty_set": [], "lock_run_id": None, "status": "done",
                        "note": "data-only seed; no Unreal, no asset changes"}) + "\n")
for k in sorted(counts):
    print("%-45s %d" % (k, counts[k]))
print("components:", len(comps))
