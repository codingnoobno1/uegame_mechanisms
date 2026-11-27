# 15 · Implementation Approval Gate & Explicit Sign-Off Checklist

**Current Mode:** **READ-ONLY PLANNING & VERIFICATION COMPLETE — STOPPED FOR EXPLICIT IMPLEMENTATION APPROVAL.**

No production Unreal maps (`Tricity_Master`, `Tricity_SukhnaLake`, `Tricity_TerrainLab`), `.uasset` meshes, Blueprints, `Config/*.ini`, terrain heightmaps, `build_ue_world.py`, `WorldData/Compiled/*`, `PG_001` assets, or Claude's `WorldCompiler/design/OpenWorldStreaming/` files have been created or modified.

---

## 1. Explicit Approval Requests Required Before Implementation Begins

Please confirm your decision on each of the following 6 items before any code, data extraction, or Unreal map creation starts:

1. **Global Lattice & Unified Landscape Standard (`S1`):**
   - Approve the **`252 m` component quantum / `1,008 × 1,008 m` macro-tile / `2,016 × 2,016 m` regional tile** lattice at `2.0 m/quad`, `ORIGIN_ELEV_EGM2008_M = 299.593 m`, `ZScale = 200.0`, and shared `128 m` halo grading on a **single unified `ALandscape`** in a brand-new `Tricity_Master_WP.umap` (keeping legacy `Tricity_Master` frozen).
2. **Region-Scoped Incremental Compiler (`S3`):**
   - Approve creating the new isolated `WorldCompiler/sync_tricity_master.py` implementing the 7-tag ownership model, 4-part manual-actor protection guard, `--dry-run`, `.sync.lock`, and WAL crash-recovery journals (leaving legacy `build_ue_world.py` untouched).
3. **Sukhna Lake Re-Snap Extent (`S4`):**
   - Approve re-snapping `chandigarh_sukhna` onto the **`5 × 5` macro-tile block (`X ∈ [5,040..10,080]`, `Y ∈ [9,072..14,112] m`)**—which cleanly captures Sukhna Lake + Rock Garden + Sector 1 edge—while leaving `/Game/Tricity_UT/Simulation/Tricity_SukhnaLake` frozen as the standalone regression map.
4. **First Amity → Sukhna Highway Corridor (`S5`):**
   - Approve extracting & compiling **OSRM Route 1's `14` missing tiles (`Airport Rd → Purv Marg → Chandi Path → Vigyan Path`, `17.38 km`)** at **Coverage A (Continuous Geographical Backbone)** first to achieve the earliest end-to-end drivable Amity-to-Sukhna connection, before expanding to Route 2 (`Himalaya/Uttar Marg`, `19.54 km`) and Coverage B urban sectors.
5. **Landmark Pin Verification (Section 9 — Before Any Skyline Placement):**
   - Confirm whether **"Falcon"** refers specifically to **JLPL Falcon View (Sector 66A, Airport Rd, ~2.0 km N of Amity)** or also a separate Sector 82A parcel.
   - Confirm exact parcel pin/polygon for **Marbella Grand (GHS-3, Sector 82A IT City)** to resolve the `1.36 km` discrepancy between local OSM `node/11892007743` (`30.6471, 76.7440` inside 82A) and Mapcarta (`30.6549, 76.7329` north of 82A).
   - Confirm **MCC (Mohali Citi Centre, Aerocity Blocks E & F)** target blocks along PR-7 Airport Road.
6. **Cross-Agent Handoff with Claude (`S6`):**
   - Approve publishing the `10` read-only JSON registries in `WorldCompiler/design/TricityMasterArchitecture/` under `tricity-geo-render-interface-v1` (`v1.0.0`) so Claude can build `architectural_allocation_plan.json` (final developing Sector 82A mix of houses, limited PGs, SCOs, shops, industrial offices, construction sites, parks) and `runtime_streaming_profile.json` (LOD/HLOD/WP runtime streaming) without duplicating geographical work.
