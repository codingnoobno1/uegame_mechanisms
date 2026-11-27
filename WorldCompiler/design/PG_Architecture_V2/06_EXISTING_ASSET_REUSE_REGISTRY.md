# 06 · Existing asset reuse registry (audited 2026-11-26, `Content/`)

Counts = `.uasset` files on disk. "Use" = proposed role in the premium PG. Nothing here is purchased; all are already in the project.
Searched and **not found**: a "Phase 3B PBR" material folder, a `SharedEnvironment` folder, a `Fab` folder — the plan's names do not
exist under those names; the closest equivalents are listed.

| Source | Count | Reusable items (VERIFIED by name) | Use |
|---|---|---|---|
| `Tricity_UT/Buildings/PG/Kit` | 65 meshes | door leaves (glazed 90/100, grill, main 100, PVC 75, steel 100, wood 90) + frame; gates (sliding 360×150, pedestrian 100×150, pillar); railing MS; roof (water tank 1000 L, solar heater, dish, ladder); utilities (AC outdoor, down pipe, meter box, electric pole, window AC, washing machine); fixtures (ceiling fan, tube light, switch board, wash basin, shower set, geyser, exhaust fan, indoor AC, fire extinguisher); kitchen (stove, fridge, microwave, RO purifier, LPG cylinder); furniture (curtain, wall shelf, shoe rack, notice board, reception counter); chajja, canopy, ventilator, aluminium window; scooter, motorcycle | D fixtures, A utilities/rooftop, H gates, B/D doors |
| `Tricity_UT/Buildings/PG/Materials` | 28 MIs | MI_PG_Ceramic, FloorTile, BathTile, Granite, Wood, Steel, Aluminium, Glass, IntPaint, ExtPaint_White/Accent, Paver, TerraceFinish, Concrete, Fabric, Plastic_Black/White | starting MIs for C/A/H |
| `FreeFurniturePack` | 44 meshes, 52 materials, 92 textures | Modern_Bed_1/2, Bed_Drawer, Bed_Table, Modern_Cupboard (+ sliding door), Modern_Table, Modern_Office_chair, Modern_Chair_1, Modern_Sofa_1/2, Coffee_Table, TV, Toilet, Bathtub, Table_Lamp, Bed lamps, Picture | D bedrooms/drawing room/bath (replace military bed + classic cupboard) |
| `Megascans/Surfaces` | 55 surfaces | Patterned_Marble_Tiles ×3, Travertino_Giallo_Marble, Slate_Floor_Tiles, Old_Ceramic_Tiles, Stained_Patterned_Floor, Teak_Veneer, Wooden_Floor ×3, Curated_Stone_Facade, Concrete_Pavement ×2, Concrete_Slabs_With_Pebbles | C floors/bath walls/laminate, A stone cladding, H paving |
| `Megascans/3D_Assets` | — | pavestone combiner sets (red, grey), concrete curbs | H paving/kerbs |
| `Megascans_2K` / `Megascans_4K` | 448 / 448 | terrain/grass/soil/rocks (outdoor) | H garden only; 2K variants preferred |
| `StarterContent/Materials` | 47 | M_Rock_Marble_Polished, M_Metal_Chrome, M_Metal_Brushed_Nickel, M_Metal_Steel, M_Glass, M_Wood_Floor_Walnut_Polished, M_Wood_Walnut, M_Concrete_Tiles, M_Ceramic_Tile_Checker | reference/fallback; master materials will be our own |
| `ModularBuildingSet` | 316 | US brick shopfronts | **not used** (style mismatch) |
| `Megascans/Decals` | — | (to inspect) | weathering/stains in C/A |

## Reuse rules
- Shared kit/material assets are referenced by path; never duplicated per building.
- Texture budget: Megascans 2K maps (or 1K for small fixtures); no unique 4K per room/building.
- New master materials (doc 07) wrap these textures so the per-building data is MI parameters only.
