# 11 · Geographical and Generated-World Conflicts

**Machine-Readable Source:** [geographical_conflicts.json](file:///d:/uegame/amityhorror/WorldCompiler/design/SpatialMathematics/geographical_conflicts.json)  
**Visualization:** [11_road_building_conflicts.png](file:///d:/uegame/amityhorror/WorldCompiler/design/SpatialMathematics/visualizations/11_road_building_conflicts.png)

---

## 1. Conflict Inventory Summary

All spatial intersections were evaluated using exact projected polygon intersections (`Shapely 2.2.0` + `STRtree`) against the actual `roads_v2` horizontal mesh triangles (carriageway asphalt, arterial pavements, footpaths) and all building footprints / Unreal boxes.

| Conflict Category | Threshold | Count | Total Overlap Area (m²) | Status / Root Cause |
|---|---:|---:|---:|---|
| **Source Footprints overlapping Carriageway** | `> 0.5 m²` | **`134`** | `1,394.74` *(all `149`)* | `149` have any `> 0 m²` overlap; caused by ML-vs-OSM positional misalignment + class-default road widths |
| **Compiler Centroid Road-Conflict Flags** | centroid inside `hw` | **`22`** | — | `road_geometry.carriageway_conflicts()` tests **centroid only**, missing `112` polygon-edge encroachments |
| **Missed Carriageway Conflicts BUILT in Unreal** | `> 0.5 m²` | **`100`** | — | Of `112` footprints missed by centroid check, `12` fell in Amity zone and **`100` were spawned directly onto roads** |
| **UE Box Carriageway Conflicts (where source was clear)** | `> 0.5 m²` | **`2`** | `3.73` | `ovt_63d235ba` (`2.70 m²`, `IoU 0.791`) & `ovt_dc78a06b` (`1.03 m²`, `IoU 0.799`) pushed onto streets solely by OBB inflation |
| **Total Built Unreal Boxes Overlapping Carriageway** | `> 0.5 m²` | **`102`** | **`1,016.26`** | Live visual/collision defects in `Tricity_Master` (`100` missed source overlaps + `2` OBB-induced) |
| **Source Footprints overlapping Arterial Pavements** | `> 0.5 m²` | **`6`** | `41.46` | Buildings extending into `1.8 m` arterial sidewalks |
| **Source Footprints overlapping Footpaths** | `> 0.5 m²` | **`4`** | `21.93` | Footways clipping building corners |
| **Source Building-to-Building Overlapping Pairs** | `> 0.01 m²` | **`74` pairs** | **`117.52`** | Google Open Buildings vs Microsoft ML digitizing overlaps (`overture.py` only deduplicates Overture vs OSM) |
| **Generated UE Box-to-Box Overlapping Pairs** | `> 0.01 m²` | **`144` pairs** | **`1,778.17`** | **1.95× more pairs and 15.1× more overlap area** caused by OBB rectangularization spilling into neighbours |
| **Footprints Crossing Region Boundary (`[-1000, 1000]`)** | any overhang | **`19`** | — | Centroid inside `[-1000, 1000]` passed `keep(c)`, leaving polygon edges sticking outside the 2 × 2 km square |
| **Footprints Inside Amity Exclusion Zone (`r ≤ 230 m`)** | centroid `≤ 230 m` | **`101`** | `19,241.50` | Correctly suppressed from Unreal greybox (`3` also had compiler road-conflict flags) |
| **Tight Neighbourhood Proximity (`≤ 1.0 m` gap)** | `≤ 1.0 m` | **`462`** | — | `33.7%` of all footprints touch or sit within `1 m` of a neighbour (party-wall / row context) |

---

## 2. Why the Compiler Missed 100 Live Road Conflicts

In `WorldCompiler/tricity/road_geometry.py` (`carriageway_conflicts`, lines 455–477):
```python
p = bld["centroid"]
...
if _len(_sub(p, q)) < hw:
    hits[bld["id"]] = rid
```
Because a `15–25 m` deep building can shove **30–70 m²** of its front wing across a `6.0 m`-wide residential road while its **centroid** stays `4–8 m` behind the kerb, the centroid-only filter caught only **`22` of `134`** genuine carriageway overlaps (`16.4%` recall; `0` false positives — all `22` compiler flags also have true polygon overlap > 0.5 m²).

### Ten Largest Building-on-Carriageway Overlaps

| Rank | Building ID | Footprint Area (m²) | Source Overlap (m²) | UE Box Overlap (m²) | Compiler Flag | Nearest Road ID & Class |
|---:|---|---:|---:|---:|---|---|
| 1 | `ovt_e7a611a1-5e08-4e53-8105-9fe62273201e` | `377.8` | **`69.6`** | **`69.7`** *(BUILT)* | None | `osm_way_1102597734` (`service`) |
| 2 | `ovt_dca86354-96e5-4604-85f5-b54c266f880e` | `218.1` | **`44.3`** | **`44.4`** *(BUILT)* | None | `osm_way_1102521764` (`residential`) |
| 3 | `ovt_24dc4fbc-4df5-4385-a7f7-8b53d4ae6680` | `126.6` | `43.5` | Not built *(Amity)* | None | `osm_way_1229286556` (`service`) |
| 4 | `ovt_ba10353c-2dce-493c-ba8c-2cc0e249eefd` | `282.0` | `42.5` | Not built *(Amity)* | None | `osm_way_799125169` (`residential`) |
| 5 | `ovt_0a0d69be-92d8-4766-af2d-e336414c7d7e` | `233.1` | **`39.8`** | **`46.0`** *(BUILT)* | None | `osm_way_868319919` (`residential`) |
| 6 | `ovt_02ab06d1-6152-428c-9ebb-abaabf08c700` | `295.3` | **`37.4`** | **`37.3`** *(BUILT)* | None | `osm_way_1101625483` (`residential`) |
| 7 | `ovt_035245c5-ae85-4536-a3f5-31c821416ecb` | `349.1` | **`35.7`** | **`35.7`** *(BUILT)* | None | `osm_way_1101625483` (`residential`) |
| 8 | `ovt_b5d18800-e758-490b-bd18-9d64c91b2e58` | `400.2` | **`33.6`** | **`33.8`** *(BUILT)* | None | `osm_way_1102524823` (`residential`) |
| 9 | `ovt_877f7234-02a3-47f7-bcc3-175e962808e9` | `313.3` | **`28.4`** | **`28.7`** *(BUILT)* | None | `osm_way_799125178` (`residential`) |
| 10 | `ovt_bc55efd8-f901-481f-ae78-ea83fb6a7720` | `94.4` | **`28.4`** | **`28.4`** *(BUILT)* | None | `osm_way_929186949` (`residential`) |

**Contributing Factor — Estimated Road Widths:** Nearly all OSM ways in `mohali_82a_amity` lack an explicit `width` tag, so `generate_roads.py` applies class defaults (`residential = 6.0 m`, `tertiary = 7.5 m`, `primary = 12.0 m`). Part of the `134` overlaps may be caused by oversized default widths on narrow internal lanes rather than misplaced building footprints; both sources must be checked against imagery/survey before auto-deleting buildings in a future pass.

---

## 3. Building-to-Building Overlaps & Pipeline Gap

- `WorldCompiler/validate_world.py` passed `18/18` checks because its duplicate check (`generate_buildings.duplicates()`) only flags pairs whose centroids coincide within `0.5 m` AND whose areas match within `5%`.
- True polygon-intersection testing reveals **`74` overlapping source pairs (`117.52 m²`)** — primarily partial edge/wing overlaps in the merged Overture dataset — which OBB boxing escalates to **`144` colliding Unreal box pairs (`1,778.17 m²`)**.
- All individual conflict IDs and overlap areas are enumerated in `geographical_conflicts.json` for targeted resolution in future compiler passes (none modified during Phase 1).
