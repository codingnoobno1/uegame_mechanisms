# 19 · Approval gate (Phase 2.5 → Phase 3)

**Status: STOPPED for approval.** No production asset, map, config, HLOD, mesh, material or code was changed (see `NON_MUTATION_VERIFICATION.md`).

## Verified project status
- `Tricity_Master`: WP, MainGrid 256 m / 768 m, 3,416 external actors, greybox cubes, **49 stale template HLODs**, no Tricity HLOD.
- PG_001 LOD chain works (28.6k → 0.7k tris).
- Interior streaming works but is per-building, camera-based and not budgeted.
- The 200/500/1,000 m "zoomed" contact-sheet tiles were digital ×3/×6/×10 crops.
- The dark shadows and ground speckle come from the editor capture path, not from in-game rendering.
- Not a git repo.
- D: has 15 GB free.

## Findings summary
- **GTA SA (01):** 50 m detail + 200 m LOD sectors; LOD kept until HD ready; velocity-shifted collision/IPL prefetch; LoadScene for teleport; 2 I/O channels; LRU budget.
- **Repos (02):**
  - gta-reversed: no licence, reference only.
  - openSA: MIT, reference.
  - Avatarchik/opensa: AGPL, concepts only.
  - meshoptimizer: MIT v1.3, the only candidate dependency (offline, optional).
  - gta-sa-cpp: MIT, reference.
- **UE native first (03):** WP grids, HLOD layers incl. ParentLayer and MeshApproximate, streaming sources with velocity, debug cvars all verified in 5.3 headers. RuntimeHashSet is gated, so treat it as experimental.
- **Geography (05):**
  - 75.8 % of land is unclassified and stays unbuilt.
  - Sizes form a continuum: 107 templates at 80 % fill would be needed for 80 % coverage, and **~30 PG sizes** for 80 % of PG-eligible lots.
  - Therefore: a **parametric bay kit on exact polygons + a few fixed templates**, not 100 PG variants.
- **Allocation (07):** 73 PGs at the experimental 30 % cap (range 56–84 across caps); 865 exact-polygon buildings; every non-tagged use is fictional.

## Decisions requested
| ID | Decision | Recommendation |
|---|---|---|
| G1 | Version control before Phase 3 (git init on the project, excluding Content binaries via LFS or ignore) | approve |
| G2 | Pilot location | **(50, −550)–(300, −300) ENU m**; alternate (500, 550)–(750, 800) after the Marbella pin is resolved |
| G3 | Pilot construction stage: explicitly FICTIONAL stage on one plot **or** satellite construction window (−1,000, −600)–(−750, −350) | fictional stage + label |
| G4 | Building representation: parametric bay kit on exact polygons + 6 fixed templates; exact-polygon massing as fallback | approve |
| G5 | PG share knob for the pilot (none / 0.45 / **0.30** / 0.15) | 0.30, experimental |
| G6 | WP + HLOD experiment on the pilot map only: MainGrid 128/384, TerrainGrid 256/768, HLOD L0 (Instancing first), L1 later, skyline layer | approve for the pilot only |
| G7 | C++: InteriorStreamingSubsystem + WP telemetry (additive) | approve |
| G8 | Texture plan: shared facade masters + trim sheets; pool sweep benchmark | approve |
| G9 | Landmarks: confirm Marbella GH-3 parcel; confirm "Falcon" = JLPL Falcon View | user input |
| G10 | Industrial zone: keep the 194-building PG exclusion despite low evidence? | keep conservatively, re-check later |
| G11 | Dependency installs (meshoptimizer, ortools): not needed now | defer |
| G12 | Delete the 49 stale template HLODs: only in Tricity_Master migration (P3.10), not now | defer |

## Risks
- Unresolved landmark pins.
- Fictional uses read as real (mitigated by labels).
- Disk space.
- 16 GB RAM with concurrent agents' editors.
- HLOD approximation filling streets.
- Interior state loss.
- Android budgets unmeasured.
- TMA/consumer convention drift (yaw +90°, wing_count unpopulated).

## Exact files expected to change in Phase 3
See 18 (new pilot map + new folders, new kit assets, 1 new C++ subsystem + additive edits to `TricityBuildingInterior.*` / `TricityDriveTest.*`, new WorldCompiler script). **Rollback:** delete new assets and maps; C++ changes behind a cvar plus file backups.

**Please approve or amend G1–G12.**
