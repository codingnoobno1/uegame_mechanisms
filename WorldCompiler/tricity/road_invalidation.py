"""Dependency-aware road layer invalidation, locked_manual preservation, and
shared append-only change registry (`WorldCompiler/ChangeTracking/change_registry.jsonl`).

Ownership unit:
  Chainage-based Road Upgrade Segments (`RD_OSM_<wid>_S<nnn>`, ~100-250 m between
  junctions) mapped deterministically to configurable runtime chunks (default 252 m).

Safeguards enforced:
  - #4: Preserve all locked_manual overrides byte-identically unless force_unlock=True.
  - #5: Deterministic SHA-256 hashing across all 15 upgradeable components.
  - #9: Dependency-aware invalidation (visual/material/marking/vegetation edits NEVER
        trigger collision, terrain grading, or building foundation cascades).
  - #10: Append-only JSONL audit logging to `WorldCompiler/ChangeTracking/change_registry.jsonl`.
"""
from __future__ import annotations

import hashlib
import json
import math
from collections import defaultdict
from datetime import datetime, timezone
from pathlib import Path
from typing import Any, Dict, List, Optional, Sequence, Tuple

HERE = Path(__file__).resolve().parent
WORLD_COMPILER_ROOT = HERE.parent
DEFAULT_CHANGE_REGISTRY = WORLD_COMPILER_ROOT / "ChangeTracking" / "change_registry.jsonl"
DEFAULT_CHANGE_README = WORLD_COMPILER_ROOT / "ChangeTracking" / "README.md"

UPGRADEABLE_COMPONENTS: Tuple[str, ...] = (
    "geographical_alignment",
    "cross_section_profile",
    "asphalt_geometry",
    "asphalt_material",
    "marking_layout",
    "median",
    "kerbs",
    "pavements",
    "vegetation",
    "streetlights",
    "traffic_control",
    "collision",
    "navigation",
    "hlod",
    "version_manifest",
)

# Exact dependency graph: changed component -> downstream invalidated layers
DEPENDENCY_GRAPH: Dict[str, List[str]] = {
    "asphalt_material": [
        "visual_material_binding",
    ],
    "marking_layout": [
        "visual_marking_chunk",
    ],
    "vegetation": [
        "roadside_anchors_vegetation_hism",
    ],
    "streetlights": [
        "roadside_anchors_lighting_hism",
    ],
    "traffic_control": [
        "junction_controller",
        "roadside_anchors_signals",
        "navigation_signal_refs",
    ],
    "median": [
        "visual_median_chunk",
        "roadside_anchors_vegetation_hism",
    ],
    "kerbs": [
        "visual_kerb_chunk",
        "collision_chunk",
    ],
    "pavements": [
        "visual_pavement_chunk",
        "collision_chunk",
        "navigation_ped_graph",
    ],
    "asphalt_geometry": [
        "visual_asphalt_chunk",
        "collision_chunk",
        "terrain_corridor_grading",
        "hlod",
        "claude_building_foundation_handoff",
    ],
    "cross_section_profile": [
        "asphalt_geometry",
        "visual_asphalt_chunk",
        "visual_kerb_chunk",
        "visual_pavement_chunk",
        "visual_marking_chunk",
        "collision_chunk",
        "terrain_corridor_grading",
        "navigation_lanes_3d",
        "navigation_ped_graph",
        "hlod",
        "claude_building_foundation_handoff",
    ],
    "geographical_alignment": [
        "asphalt_geometry",
        "visual_asphalt_chunk",
        "visual_kerb_chunk",
        "visual_pavement_chunk",
        "visual_marking_chunk",
        "collision_chunk",
        "terrain_corridor_grading",
        "navigation_lanes_3d",
        "navigation_ped_graph",
        "roadside_anchors_all",
        "hlod",
        "claude_building_foundation_handoff",
    ],
    "collision": [
        "collision_chunk",
    ],
    "navigation": [
        "navigation_lanes_3d",
        "navigation_ped_graph",
        "navigation_cycle_graph",
    ],
    "hlod": [
        "hlod",
    ],
    "version_manifest": [
        "manifest_metadata_only",
    ],
}


def _sha256_obj(obj: Any) -> str:
    raw = json.dumps(obj, sort_keys=True, separators=(",", ":")).encode("utf-8")
    return hashlib.sha256(raw).hexdigest()


def _chunk_id_for_xy(x: float, y: float, chunk_size_m: float) -> str:
    ix = int(math.floor(x / chunk_size_m))
    iy = int(math.floor(y / chunk_size_m))
    sz = int(round(chunk_size_m))
    sx = f"p{ix:04d}" if ix >= 0 else f"m{abs(ix):04d}"
    sy = f"p{iy:04d}" if iy >= 0 else f"m{abs(iy):04d}"
    return f"C{sz}_{sx}_{sy}"


def _macro_tile_for_xy(x: float, y: float, macro_tile_m: float = 1008.0) -> str:
    ix = int(math.floor(x / macro_tile_m))
    iy = int(math.floor(y / macro_tile_m))
    sx = f"p{ix:03d}" if ix >= 0 else f"m{abs(ix):03d}"
    sy = f"p{iy:03d}" if iy >= 0 else f"m{abs(iy):03d}"
    return f"MT_{sx}_{sy}"


def load_manual_overrides(path: Optional[Path]) -> Dict[str, Dict[str, Any]]:
    """Load optional locked_manual override registry keyed by stable_road_id or unit_id."""
    if path is None or not Path(path).exists():
        return {}
    doc = json.loads(Path(path).read_text(encoding="utf-8"))
    if isinstance(doc, dict) and "overrides" in doc:
        out: Dict[str, Dict[str, Any]] = {}
        for item in doc["overrides"]:
            key = item.get("unit_id") or item.get("stable_road_id") or item.get("road_id")
            if key:
                out[str(key)] = dict(item)
        return out
    return dict(doc) if isinstance(doc, dict) else {}


def build_road_upgrade_manifest(
    region_id: str,
    roads: Sequence[Dict[str, Any]],
    active_edges: Sequence[Dict[str, Any]],
    junctions: Sequence[Dict[str, Any]],
    prop_anchors: Sequence[Dict[str, Any]],
    chunk_size_m: float = 252.0,
    manual_overrides: Optional[Dict[str, Dict[str, Any]]] = None,
    compiler_version: str = "road_solver_v3.0.0",
) -> Dict[str, Any]:
    """Build deterministic chainage-based Road Upgrade Units (`RD_OSM_<wid>_S<nnn>`)
    with independent SHA-256 component hashes for dependency-aware invalidation."""
    manual_overrides = manual_overrides or {}

    # Index edges and prop anchors by road_id
    edges_by_road: Dict[str, List[Dict[str, Any]]] = defaultdict(list)
    for e in active_edges:
        edges_by_road[e["road"]["id"]].append(e)

    anchors_by_road: Dict[str, List[Dict[str, Any]]] = defaultdict(list)
    for a in prop_anchors:
        anchors_by_road[str(a.get("road_id", ""))].append(a)

    junc_by_node = {j["node"]: j for j in junctions}
    units: Dict[str, Dict[str, Any]] = {}

    for r in sorted(roads, key=lambda item: item["osm_way_id"]):
        rid = r["id"]
        stable_rid = r["stable_road_id"]
        r_edges = sorted(edges_by_road.get(rid, []), key=lambda e: e["id"])
        r_anchors = sorted(anchors_by_road.get(rid, []), key=lambda a: (a.get("channel", ""), a.get("chainage_m", 0.0)))

        # Non-vehicular ways without graph edges become a single upgrade unit S000
        if not r_edges:
            pts = r.get("points") or []
            if len(pts) < 2:
                continue
            unit_id = f"{stable_rid}_S000"
            chunks = sorted({_chunk_id_for_xy(p[0], p[1], chunk_size_m) for p in pts})
            mid = pts[len(pts) // 2]
            ov = manual_overrides.get(unit_id) or manual_overrides.get(stable_rid) or manual_overrides.get(rid) or {}
            locked = bool(r.get("locked_manual", False) or ov.get("locked_manual", False))
            comp_hashes = _compute_unit_component_hashes(
                road=r, pts_xyz=[(p[0], p[1], 0.0) for p in pts],
                is_bridge=bool(r.get("bridge", False)),
                anchors=r_anchors, touch_junctions=[], material_binding=ov.get("asphalt_material"),
                marking_override=ov.get("marking_layout"),
            )
            units[unit_id] = {
                "unit_id": unit_id,
                "road_id": rid,
                "stable_road_id": stable_rid,
                "osm_way_id": r["osm_way_id"],
                "road_class": r["road_class"],
                "kind": r["kind"],
                "chainage_start_m": 0.0,
                "chainage_end_m": round(float(r.get("length_m", 0.0)), 2),
                "length_m": round(float(r.get("length_m", 0.0)), 2),
                "owning_macro_tile": _macro_tile_for_xy(mid[0], mid[1]),
                "chunk_size_m": float(chunk_size_m),
                "chunks": chunks,
                "is_bridge": bool(r.get("bridge", False)),
                "locked_manual": locked,
                "quality_tier": ov.get("quality_tier", "Q2_V3_STABILIZED"),
                "component_hashes": comp_hashes,
            }
            continue

        # Split vehicular edges into deterministic 100-250 m chainage upgrade units
        seg_idx = 0
        way_s_offset = 0.0
        for e in r_edges:
            pts_xyz = e["pts_xyz"]
            cum = e["cum"]
            total_l = cum[-1]
            # Split long inter-junction edges into <= 250 m pieces (~150-220 m target)
            n_sub = max(1, int(math.ceil(total_l / 250.0)))
            sub_len = total_l / n_sub
            for k in range(n_sub):
                s0 = k * sub_len
                s1 = total_l if k == n_sub - 1 else (k + 1) * sub_len
                sub_pts = [
                    pts_xyz[i] for i in range(len(pts_xyz))
                    if (s0 - 1e-3) <= cum[i] <= (s1 + 1e-3)
                ]
                if not sub_pts:
                    sub_pts = [pts_xyz[0], pts_xyz[-1]]
                unit_id = f"{stable_rid}_S{seg_idx:03d}"
                seg_idx += 1
                chunks = sorted({_chunk_id_for_xy(p[0], p[1], chunk_size_m) for p in sub_pts})
                mid = sub_pts[len(sub_pts) // 2]
                sub_anchors = [
                    a for a in r_anchors
                    if (way_s_offset + s0 - 1.0) <= float(a.get("chainage_m", 0.0)) <= (way_s_offset + s1 + 1.0)
                ]
                touch_j = []
                if k == 0 and e["start"] in junc_by_node:
                    touch_j.append(junc_by_node[e["start"]])
                if k == n_sub - 1 and e["end"] in junc_by_node:
                    touch_j.append(junc_by_node[e["end"]])

                ov = manual_overrides.get(unit_id) or manual_overrides.get(stable_rid) or manual_overrides.get(rid) or {}
                locked = bool(r.get("locked_manual", False) or ov.get("locked_manual", False))
                has_br = bool(any(e.get("is_bridge_pt", [])) or r.get("bridge", False))
                comp_hashes = _compute_unit_component_hashes(
                    road=r, pts_xyz=sub_pts, is_bridge=has_br,
                    anchors=sub_anchors, touch_junctions=touch_j,
                    material_binding=ov.get("asphalt_material"),
                    marking_override=ov.get("marking_layout"),
                )
                units[unit_id] = {
                    "unit_id": unit_id,
                    "edge_id": e["id"],
                    "road_id": rid,
                    "stable_road_id": stable_rid,
                    "osm_way_id": r["osm_way_id"],
                    "road_class": r["road_class"],
                    "kind": r["kind"],
                    "chainage_start_m": round(way_s_offset + s0, 2),
                    "chainage_end_m": round(way_s_offset + s1, 2),
                    "length_m": round(s1 - s0, 2),
                    "owning_macro_tile": _macro_tile_for_xy(mid[0], mid[1]),
                    "chunk_size_m": float(chunk_size_m),
                    "chunks": chunks,
                    "is_bridge": has_br,
                    "locked_manual": locked,
                    "quality_tier": ov.get("quality_tier", "Q2_V3_STABILIZED"),
                    "component_hashes": comp_hashes,
                }
            way_s_offset += total_l

    manifest = {
        "schema": "tricity-road-upgrade-manifest-v3",
        "schema_version": "3.0.0",
        "compiler_version": compiler_version,
        "region_id": region_id,
        "chunk_size_m": float(chunk_size_m),
        "unit_count": len(units),
        "locked_manual_count": sum(1 for u in units.values() if u["locked_manual"]),
        "upgradeable_components": list(UPGRADEABLE_COMPONENTS),
        "dependency_graph": DEPENDENCY_GRAPH,
        "units": dict(sorted(units.items())),
    }
    manifest["manifest_sha256"] = _sha256_obj({k: v for k, v in manifest.items() if k != "manifest_sha256"})
    return manifest


def _compute_unit_component_hashes(
    road: Dict[str, Any],
    pts_xyz: Sequence[Tuple[float, float, float]],
    is_bridge: bool,
    anchors: Sequence[Dict[str, Any]],
    touch_junctions: Sequence[Dict[str, Any]],
    material_binding: Optional[str] = None,
    marking_override: Optional[str] = None,
) -> Dict[str, str]:
    cls_meta = road.get("class_meta") or {}
    pts_round = [[round(p[0], 3), round(p[1], 3), round(p[2], 3)] for p in pts_xyz]
    veg_a = [a for a in anchors if a.get("channel") in ("avenue_tree", "median_hedge", "sapling")]
    lit_a = [a for a in anchors if a.get("channel") in ("streetlight", "high_mast_lamp")]
    sig_a = [a for a in anchors if a.get("channel") in ("traffic_signal", "sector_sign", "regulatory_sign")]

    raw_components = {
        "geographical_alignment": {"nodes": road.get("nodes"), "pts_2d": [[p[0], p[1]] for p in pts_round]},
        "cross_section_profile": {
            "road_class": road["road_class"],
            "width_m": road["width_m"],
            "lanes": road["lanes"],
            "oneway": road["oneway"],
            "median_type": cls_meta.get("median_type"),
            "shoulder_type": cls_meta.get("shoulder_type"),
        },
        "asphalt_geometry": {"pts_3d": pts_round, "width_m": road["width_m"], "is_bridge": is_bridge},
        "asphalt_material": {
            "material_binding": material_binding or f"MI_Road_{road['road_class']}",
            "surface": road.get("surface"),
        },
        "marking_layout": {
            "override": marking_override,
            "edge_lines": cls_meta.get("has_edge_lines", False),
            "centre_marking": cls_meta.get("has_centre_marking", False),
            "stop_lines": cls_meta.get("has_stop_lines", False),
            "lanes": road["lanes"],
            "oneway": road["oneway"],
        },
        "median": {"median_type": cls_meta.get("median_type"), "oneway": road["oneway"]},
        "kerbs": {"is_kerbed": cls_meta.get("is_kerbed", False), "width_m": road["width_m"], "is_bridge": is_bridge},
        "pavements": {"footpath_available": cls_meta.get("footpath_available", False), "is_kerbed": cls_meta.get("is_kerbed", False)},
        "vegetation": veg_a,
        "streetlights": lit_a,
        "traffic_control": {
            "signals": sig_a,
            "junction_families": [j.get("family") for j in touch_junctions],
        },
        "collision": {"pts_3d": pts_round, "width_m": road["width_m"], "is_kerbed": cls_meta.get("is_kerbed", False), "is_bridge": is_bridge},
        "navigation": {
            "pts_3d": pts_round, "lanes": road["lanes"], "oneway": road["oneway"],
            "speed_kph": road.get("speed_kph", 30), "roundabout": road.get("roundabout", False),
        },
        "hlod": {"road_class": road["road_class"], "width_m": road["width_m"], "pts_2d": [[p[0], p[1]] for p in pts_round[::max(1, len(pts_round) // 4)]]},
    }
    hashes = {k: _sha256_obj(v) for k, v in raw_components.items()}
    hashes["version_manifest"] = _sha256_obj(hashes)
    return hashes


def compute_invalidation_plan(
    prev_manifest: Dict[str, Any],
    next_manifest: Dict[str, Any],
    force_unlock: bool = False,
) -> Dict[str, Any]:
    """Compare two Road Upgrade Manifests and emit the minimal dependency-aware
    invalidation plan while strictly honoring `locked_manual` overrides."""
    prev_units = prev_manifest.get("units", {})
    next_units = next_manifest.get("units", {})

    dirty_units: List[Dict[str, Any]] = []
    skipped_locked_units: List[str] = []
    invalidated_layers_by_chunk: Dict[str, set] = defaultdict(set)
    all_invalidated_layers: set = set()
    claude_handoff_chunks: set = set()
    claude_handoff_units: List[str] = []

    all_ids = sorted(set(prev_units.keys()) | set(next_units.keys()))
    for uid in all_ids:
        old_u = prev_units.get(uid)
        new_u = next_units.get(uid)
        if old_u is None:
            # Newly added segment
            dirty_comps = ["geographical_alignment", "cross_section_profile"]
            target_chunks = new_u["chunks"]
        elif new_u is None:
            if old_u.get("locked_manual") and not force_unlock:
                skipped_locked_units.append(uid)
                continue
            dirty_comps = ["geographical_alignment"]
            target_chunks = old_u["chunks"]
        else:
            old_h = old_u["component_hashes"]
            new_h = new_u["component_hashes"]
            dirty_comps = [
                c for c in UPGRADEABLE_COMPONENTS
                if c != "version_manifest" and old_h.get(c) != new_h.get(c)
            ]
            if not dirty_comps:
                continue
            if (old_u.get("locked_manual") or new_u.get("locked_manual")) and not force_unlock:
                skipped_locked_units.append(uid)
                continue
            target_chunks = sorted(set(old_u.get("chunks", [])) | set(new_u.get("chunks", [])))

        downstream: set = set()
        for c in dirty_comps:
            for layer in DEPENDENCY_GRAPH.get(c, []):
                downstream.add(layer)
        all_invalidated_layers.update(downstream)
        for cid in target_chunks:
            invalidated_layers_by_chunk[cid].update(downstream)
        if "claude_building_foundation_handoff" in downstream:
            claude_handoff_units.append(uid)
            claude_handoff_chunks.update(target_chunks)

        dirty_units.append({
            "unit_id": uid,
            "changed_components": dirty_comps,
            "invalidated_layers": sorted(downstream),
            "affected_chunks": target_chunks,
        })

    return {
        "schema": "tricity-road-invalidation-plan-v3",
        "schema_version": "3.0.0",
        "force_unlock": bool(force_unlock),
        "dirty_unit_count": len(dirty_units),
        "skipped_locked_manual_count": len(skipped_locked_units),
        "skipped_locked_manual_units": skipped_locked_units,
        "invalidated_layers_global": sorted(all_invalidated_layers),
        "collision_rebuild_required": "collision_chunk" in all_invalidated_layers,
        "terrain_regrade_required": "terrain_corridor_grading" in all_invalidated_layers,
        "claude_foundation_handoff_required": "claude_building_foundation_handoff" in all_invalidated_layers,
        "claude_handoff_affected_units": sorted(claude_handoff_units),
        "claude_handoff_affected_chunks": sorted(claude_handoff_chunks),
        "invalidated_layers_by_chunk": {
            cid: sorted(layers) for cid, layers in sorted(invalidated_layers_by_chunk.items())
        },
        "dirty_units": dirty_units,
    }


def apply_locked_manual_preservation(
    prev_manifest: Dict[str, Any],
    next_manifest: Dict[str, Any],
    force_unlock: bool = False,
) -> Tuple[Dict[str, Any], List[str]]:
    """Return a copy of `next_manifest` where every `locked_manual` unit present
    in `prev_manifest` is preserved unchanged unless `force_unlock=True`."""
    merged = json.loads(json.dumps(next_manifest))
    preserved: List[str] = []
    if force_unlock:
        return merged, preserved
    prev_units = prev_manifest.get("units", {})
    for uid, old_u in sorted(prev_units.items()):
        if old_u.get("locked_manual"):
            merged["units"][uid] = json.loads(json.dumps(old_u))
            preserved.append(uid)
    merged["unit_count"] = len(merged["units"])
    merged["locked_manual_count"] = sum(1 for u in merged["units"].values() if u.get("locked_manual"))
    merged["manifest_sha256"] = _sha256_obj({k: v for k, v in merged.items() if k != "manifest_sha256"})
    return merged, preserved


def ensure_change_registry(registry_path: Optional[Path] = None) -> Path:
    p = Path(registry_path) if registry_path is not None else DEFAULT_CHANGE_REGISTRY
    p.parent.mkdir(parents=True, exist_ok=True)
    if p == DEFAULT_CHANGE_REGISTRY and not DEFAULT_CHANGE_README.exists():
        DEFAULT_CHANGE_README.write_text(
            "# Tricity Shared Change Tracking (`change_registry.jsonl`)\n\n"
            "Append-only JSON Lines ledger shared between **Antigravity** (Roads, Terrain, Hydrology, Streaming) "
            "and **Claude** (Buildings, Interiors, Architecture).\n\n"
            "## Rules\n"
            "1. Never truncate or rewrite existing lines — append only.\n"
            "2. Every offline compiler run, schema change, manual override lock/unlock, or contract bump "
            "must append a single JSON object containing `timestamp_utc`, `agent`, `milestone`, `action`, "
            "`domain`, `target_paths`, `contract_version`, and `sha256` (where applicable).\n"
            "3. Respect `locked_manual: true` entries across both agents.\n",
            encoding="utf-8",
        )
    if not p.exists():
        p.write_text("", encoding="utf-8")
    return p


def append_change_registry(
    entry: Dict[str, Any],
    registry_path: Optional[Path] = None,
) -> Dict[str, Any]:
    """Append one validated JSONL record to the shared change registry."""
    p = ensure_change_registry(registry_path)
    rec = dict(entry)
    rec.setdefault("timestamp_utc", datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"))
    rec.setdefault("agent", "Antigravity")
    rec.setdefault("schema", "tricity-change-registry-entry-v1")
    line = json.dumps(rec, sort_keys=True, separators=(",", ":"))
    with p.open("a", encoding="utf-8") as fh:
        fh.write(line + "\n")
    return rec
