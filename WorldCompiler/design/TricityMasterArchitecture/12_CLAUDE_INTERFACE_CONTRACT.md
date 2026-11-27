# 12 · Cross-Agent Interface Contract (Geographical Compiler ↔ Claude Rendering Architecture)

**Machine-Readable Schema:** [rendering_interface_schema.json](file:///d:/uegame/amityhorror/WorldCompiler/design/TricityMasterArchitecture/rendering_interface_schema.json)  
**Contract Version:** `tricity-geo-render-interface-v1` (`v1.0.0`, SemVer)  
**Claude's Workspace (Untouched):** `WorldCompiler/design/OpenWorldStreaming/`

---

## 1. Strict Domain Separation Matrix

| Responsibility Domain | **Geographical Compiler (This Architecture)** | **Architectural & Rendering Engine (Claude)** |
|---|---|---|
| **Coordinate System & Transforms** | **OWNS** (`EPSG:32643`, Amity Origin, `WorldFrame`, `1 m = 100 uu`, ENU→UE transforms) | **READ-ONLY CONSUMER** — must never silently shift, stretch, or re-project geographical coordinates |
| **Terrain & Elevation Seams** | **OWNS** (`252 m`/`1,008 m` lattice, Copernicus DEM, bare-earth DSM filter, halo grading, `u16` seam contract) | **READ-ONLY CONSUMER** — owns Landscape LOD distances, RVT/material complexity, and shader budgets |
| **Tile Ownership & Incremental Sync** | **OWNS** (offline `MT_*` compilation, ownership tags, WAL journals, manual-actor protection) | **INDEPENDENT** — owns UE World Partition runtime grids, streaming cell sizes, loading ranges, and HLOD layers |
| **Roads & Navigation Topology** | **OWNS** (global OSM ways/nodes, widths, lanes, junctions, roundabouts, 3D profiles, portal stitching) | **READ-ONLY CONSUMER** — owns asphalt/kerb PBR materials, road mesh LODs, and decal layering |
| **Buildings & Land-Use Evidence** | **OWNS** (M1 exact polygons, holes, wings, exact non-stretched eligibility, party-wall status, OSM confidence) | **OWNS** (final archetype choice within `eligible_templates_exact`, facade diversity, PG counts, materials, interior streaming) |
| **Landmarks & Urban Context** | **OWNS** (verified coordinates, tile ownership, parcel bounds, source/status confidence) | **OWNS** (hero skyline silhouettes, landmark mesh fidelity, distant impostor/HLOD rendering) |
| **Performance & Platform Budgets** | **FORBIDDEN FROM HARDCODING** (never embeds draw-call caps, texture pool MB, or LOD screen sizes) | **OWNS** (PC 60 fps / Android 30 fps budgets, texture streaming pools, PSO pre-caching, benchmarks) |

---

## 2. Hard Cross-Agent Invariants

1. **Coordinate Immutability:** Claude's rendering/architecture pipeline MUST NOT silently alter corrected geographical building footprints, road centerlines, junction coordinates, or terrain heights. Any geometric exception requires a versioned override entry in `landmark_overrides.json` / `terrain_override_registry.json`.
2. **Exact Containment Gate:** Any structural template assigned to `building_id` by Claude MUST be a member of `building_spatial_eligibility.json::buildings[id].eligible_templates_exact`. Stretching a template outside its containing polygon is strictly prohibited.
3. **Zero Hardcoded Rendering Budgets in Geo Compiler:** `global_tile_registry.json` and `geographical_coverage_map.json` declare purely geographical Coverage Levels (`A`, `B`, `C`)—never UE streaming radii, LOD screen sizes, or VRAM limits.
4. **File & Directory Isolation:** The geographical compiler writes strictly to `WorldCompiler/design/TricityMasterArchitecture/` (planning) and future `WorldData/Compiled_v2/` + `WorldData/SyncState/`; it NEVER modifies `WorldCompiler/design/OpenWorldStreaming/`.

---

## 3. Versioned Registry Exchange Protocol

### Producer Outputs (Geographical Compiler → Claude, `READ_ONLY`)
| Registry File | Schema Version | Primary Purpose for Claude |
|---|---|---|
| [global_tile_registry.json](file:///d:/uegame/amityhorror/WorldCompiler/design/TricityMasterArchitecture/global_tile_registry.json) | `tricity-global-tile-registry-v1` | Tile bounds, neighbors, Coverage A/B/C tags |
| [region_registry.json](file:///d:/uegame/amityhorror/WorldCompiler/design/TricityMasterArchitecture/region_registry.json) | `tricity-region-registry-v1` | Active & planned region extents + sync checksums |
| [terrain_boundary_contract.json](file:///d:/uegame/amityhorror/WorldCompiler/design/TricityMasterArchitecture/terrain_boundary_contract.json) | `tricity-terrain-boundary-contract-v1` | Global datum, `u16` step, unified `ALandscape` proxy contract |
| [road_boundary_connections.json](file:///d:/uegame/amityhorror/WorldCompiler/design/TricityMasterArchitecture/road_boundary_connections.json) | `tricity-road-boundary-connections-v1` | Cross-tile road portals & OSRM corridor routes |
| [geographical_coverage_map.json](file:///d:/uegame/amityhorror/WorldCompiler/design/TricityMasterArchitecture/geographical_coverage_map.json) | `tricity-geographical-coverage-map-v1` | Per-tile Coverage A/B/C tier matrix (`360` tiles) |
| [landmark_coordinate_registry.json](file:///d:/uegame/amityhorror/WorldCompiler/design/TricityMasterArchitecture/landmark_coordinate_registry.json) | `tricity-landmark-registry-v1` | Skyline & hero landmark transforms + confidence flags |
| [building_spatial_eligibility.json](file:///d:/uegame/amityhorror/WorldCompiler/design/TricityMasterArchitecture/building_spatial_eligibility.json) | `tricity-building-spatial-eligibility-v1` | Exact polygons, party-wall status, `eligible_templates_exact` |
| [compiler_ownership_schema.json](file:///d:/uegame/amityhorror/WorldCompiler/design/TricityMasterArchitecture/compiler_ownership_schema.json) | `tricity-compiler-ownership-schema-v1` | Mandatory actor tags so Claude's HLOD/streaming passes preserve ownership |

### Expected Consumer Responses (Claude → Sync Pipeline, Future Phase 3)
1. **`architectural_allocation_plan.json`:** Maps each `building_id` → `{chosen_template_id ∈ eligible_templates_exact, facade_style_id, handing, storey_count, interior_tier}` (resolving the final Sector 82A mix of houses, limited PGs, SCOs, shops, industrial offices, and construction shells).
2. **`runtime_streaming_profile.json`:** Maps Coverage Levels `{A, B, C}` → `{wp_runtime_grid_name, loading_range_m, hlod_layer_asset, max_draw_calls, max_vram_mb}` so `sync_tricity_master.py` attaches Claude's chosen Runtime Grid & Data Layer metadata cleanly without hardcoding it.

### Schema Migration Policy (SemVer)
- **MAJOR (`v1` → `v2`):** Field removal, rename, or coordinate-convention change — requires dual-schema reader support during transition and explicit sign-off from both agents.
- **MINOR (`v1.0` → `v1.1`):** Additive optional fields only — backward-compatible with existing readers.
- **PATCH (`v1.0.0` → `v1.0.1`):** Precision refinements or metadata corrections without structural changes.
