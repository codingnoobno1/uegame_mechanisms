# 03 · Geographical Conflict Root-Cause Investigation & Resolution

**Machine-Readable Registry:** `corrected_compiled/mohali_82a_amity/conflict_resolution_registry.json`  
**Visualization:** [03_conflict_resolution_before_after.png](file:///d:/uegame/amityhorror/WorldCompiler/design/ArchitectureCapacity/visualizations/03_conflict_resolution_before_after.png)

---

## 1. Root-Cause Investigation of Road Conflicts (`134` Source + `2` OBB-Only = `136` Audited)

Phase 1 revealed that `102` built Unreal boxes overlapped carriageways (`1,016.26 m²`) because `road_geometry.carriageway_conflicts()` tested only whether a building's **centroid** fell inside `road_width / 2`, catching just `22` of `134` polygon overlaps.

In Phase 2, every building polygon was intersected against (a) the exact `roads_v2` asphalt triangle mesh, (b) buffered road centrelines at `1.00×` compiled width, and (c) reduced estimated-width sensitivity corridors at `0.75×` (`-25%`) and `0.60×` (`-40%`) for all roads carrying `"width"` in `estimated`.

### Key Investigative Findings
1. **100% (`134 / 134`) of road-overlapping buildings front roads with ESTIMATED class-default widths** (`123` `residential` at `6.0 m`, `8` `service` at `4.0 m`, `2` `tertiary` at `7.5 m`, `1` `construction` at `6.0 m` — zero surveyed OSM `width` tags).
2. **Road-width sensitivity test (`134` source conflicts):**
   - `7` conflicts (`134 − 127`) vanish when testing buffered centrelines alone — they are caused strictly by `roads_v2`'s **`+1.0 m` junction fan patches** spilling onto corner buildings!
   - Reducing estimated default road widths by `-15%` (`5.1 m` residential) resolves `21` additional conflicts (`106` remain); reducing by `-25%` (`4.5 m` residential) resolves `42` (`85` remain).
   - Even at `-40%` (`3.6 m` narrow lane), **`61` footprints STILL overlap the carriageway** (including `22` where `≥ 50%` of footprint area lies on the road), proving genuine **ML-imagery vs OSM-road positional misalignment** or demolished/unbuilt structures.
3. **OBB box inflation accounts for `2` conflicts (`ovt_63d235ba` & `ovt_dc78a06b`):** Both source polygons sit completely clear of asphalt (`0.0 m²` source overlap) and were pushed onto the street solely by OBB rectangularization.

### Five-Tier Polygon-Based Road Conflict Resolution (Zero Blind Deletions!)

| Resolution Tier | Root Cause | Total Footprints | Outside Amity Zone | M1 Action (Non-Destructive) |
|---|---|---:|---:|---|
| **`clear`** | No carriageway overlap (`≤ 0.5 m²`) | `1,234` | `1,148` | Cleared for candidate build (`candidate_build_clean`) |
| **`resolved_by_exact_polygon`** | OBB box inflation only (`0.0 m²` source overlap) | **`2`** | **`2`** | **Automatically resolved** by exact polygon extrusion (`candidate_build_clean`) |
| **`junction_fan_sensitive_review`** | `roads_v2` `+1.0 m` junction fan patch only | **`7`** | **`7`** | Preserved intact; flagged `candidate_build_flag_road_width_review` (fix junction fan radius before altering building) |
| **`width_sensitive_review`** | Clears at `0.75×` default road width OR `< 5%` corner graze | **`46`** | **`40`** | Preserved intact; flagged `candidate_build_flag_road_width_review` (audit street width vs imagery; do NOT shrink building!) |
| **`partial_misalignment_quarantined`** | `5–50%` on carriageway even at `0.75×` road width | **`58`** | **`53`** | Preserved intact in registry; quarantined (`quarantined_pending_alignment_survey`) until road/building registration is surveyed |
| **`severe_carriageway_obstruction`** | Centroid on carriageway OR `≥ 50%` footprint on asphalt | **`23`** | **`19`** | Preserved intact in registry; suppressed (`suppressed_severe_road_conflict`) |

**Net Effect on Candidate Build:** Live carriageway obstructions drop from **`102` unflagged boxes (`1,016.3 m²`)** to **`0` severe/misaligned obstructions**, with the `47` minor width/junction-sensitive edge cases explicitly flagged for targeted road-width review rather than blindly deleted or shrunk!

---

## 2. Root-Cause Investigation & Resolution of Building-to-Building Overlaps

### Root Cause
- **Phase 1 Generated Box Overlaps (`144` pairs, `1,778.17 m²`):** **`70` pairs (`1,660.65 m²` = `93.4%` of overlap area!)** were purely artifacts of single-OBB rectangularization spilling into neighbouring buildings. Switching to exact polygon extrusion eliminates all `70` box-induced collisions immediately.
- **Phase 1 Source Footprint Overlaps (`74` pairs, `117.52 m²`):** Inspection proved **`73` of `74` pairs are `Google Open Buildings ↔ Google Open Buildings`** and **`1` pair is `Microsoft ML ↔ Microsoft ML`** (`0` Google-vs-Microsoft pairs). Breakdown by fraction of the smaller footprint:
  - `56` pairs (`75.7%`): tiny attached party-wall grazing slivers (`< 5%` of smaller building)
  - `17` pairs (`23.0%`): moderate edge overlaps (`5–25%`)
  - `1` pair (`1.4%`): partial overlap `35.1%` (`ovt_20fb3b49` `16.9 m²` vs `ovt_fb3a1c6a` `25.8 m²`, `5.94 m²` overlap)
  - `0` pairs: true duplicates (`≥ 60%`)

### Resolution Algorithm: Symmetric Party-Wall Bisection (`resolve_building_overlaps`)
Rather than deleting either building or shrinking one building asymmetrically:
1. For every overlapping pair `(A, B)` with `Area(A ∩ B) > 0.01 m²`, compute the directional vector separating their non-overlapping interiors `A \ B` and `B \ A`.
2. Construct the straight dividing plane perpendicular to that separation vector passing through the centroid of the shared lens `L = A ∩ B`.
3. Trim `A` by `(L ∩ halfplane_B)` (+ `2 mm` seam tolerance) and `B` by `(L ∩ halfplane_A)` (+ `2 mm` seam tolerance), splitting the shared overlap lens symmetrically (~50/50) into a clean straight party wall!
4. Preserve both original untouched `source_footprint_mm` rings and both stable IDs, and flag the single `35.1%` pair (`ovt_20fb3b49` / `ovt_fb3a1c6a`) with `resolution = symmetric_party_wall_bisection_review`.

### Verified Post-Correction Result
- **`75`** iterative symmetric splits applied across `4` passes.
- **Post-correction building-to-building overlaps (`> 0.01 m²`):** **`0` pairs (`0.0000 m²`)**, independently re-verified via `STRtree` across all `1,370` rounded `0.001 m` polygons in `test_03`!
- **Buildings deleted:** **`0`**.
