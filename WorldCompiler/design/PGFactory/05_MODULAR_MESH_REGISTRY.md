# 05 · Modular mesh registry

Machine-readable registry: `manifests/pg_001_mesh_manifest.json`. It lists the kit (name, category, pivot, description, triangles per LOD, material slots, size and Unreal path), the group meshes (LOD triangles, screen sizes, slots per LOD), the interactive leaves, the furniture, the lights and the scale figures.

## 1. Conventions (all kit pieces)

| Convention | Rule |
|---|---|
| Naming | `SM_PG_<Name>` for kit pieces, `SM_PG001_<Group>` for building group meshes, `SM_PG_DoorLeaf_<style>_<w>x<h>` / `SM_PG_Gate_*_<w>x<h>` for leaves (cm) |
| Units | metres in code, Unreal centimetres (× 100) |
| Pivots | Windows and ventilators: opening centre at sill level on the wall centre line, exterior = −Y. Doors: frame at the opening centre and floor; leaves at the hinge edge, extending along +X. Wall-mounted fixtures: back-centre-bottom, facing −Y. Railings: start point, running along +X. Roof items: base centre. |
| Normals | flat per face (every face has its own vertices); cylinders smooth on the sides |
| UV0 | world-scale box projection, **1 UV = 1 m**, so tiling PBR materials need no per-asset UV work |
| Material slots | named by purpose, e.g. `ExtPaint_White`, `Metal_MSBlack`, `Glass`. A material swap keeps the geometry. |
| Collision | complex-as-simple, double-sided (doors, stairs, railings, balconies and walls are all walkable or blocking as built) |
| Nanite | off: Android-compatible, with explicit LOD chains instead |
| Generation | deterministic Python (`pg_factory/pg_001.py`), rebuilt by `build_pg_001_ue.py`; nothing hand-placed |

## 2. Kit pieces (42)

| Mesh | Category | Triangles per LOD | Size m (x × y × z) | Material slots | Description |
|---|---|---|---|---|---|
| `SM_PG_Window_Alu` | Windows | 360/144/12 | 1.30 x 0.19 x 1.38 | Aluminium, Glass, Metal_MSBlack, Granite | 2-track aluminium sliding window, two glazed sashes, exterior MS grill, granite drip sill |
| `SM_PG_Ventilator` | Windows | 108/60 | 0.60 x 0.13 x 0.45 | Aluminium, Glass, Metal_MSBlack | bathroom ventilator: frame, three frosted louvres, two MS bars |
| `SM_PG_DoorFrame` | Doors | 36 | 0.90 x 0.10 x 2.10 | Wood | timber door frame (chaukhat) 70 x 100 mm |
| `SM_PG_DoorLeaf` | Doors | 84 | 0.76 x 0.10 x 2.01 | Wood, Steel | door leaves: wood flush/panelled, glazed, PVC, steel, MS grill |
| `SM_PG_Railing_MS` | Railings | 408/132/48 | 1.01 x 0.06 x 1.00 | Metal_MSBlack | black MS balcony railing: posts, top/bottom rails, balusters, diamond lattice band |
| `SM_PG_Chajja` | Sunshades | 12 | 1.50 x 0.45 x 0.08 | ExtPaint_White | RCC chajja sunshade, 450 mm projection, sloped top |
| `SM_PG_WaterTank_1000L` | Roof | 492/110/42 | 1.42 x 1.13 x 1.41 | Plastic_Black, Plastic_White | 1000 L black polyethylene overhead tank with ribs, dome, lid, outlet |
| `SM_PG_SolarHeater` | Roof | 480/156 | 2.00 x 1.77 x 1.56 | Glass, Steel | evacuated-tube solar water heater: 15 tubes, tank, frame |
| `SM_PG_DishAntenna` | Roof | 120/64 | 0.64 x 0.59 x 1.04 | Steel, Plastic_White, Plastic_Black | DTH dish on a short mast |
| `SM_PG_AC_Outdoor` | Utilities | 188/28/12 | 1.08 x 0.41 x 0.91 | Plastic_White, Metal_MSBlack, Steel | split AC outdoor condenser with fan grille and wall brackets |
| `SM_PG_WindowAC` | Utilities | 24 | 0.66 x 0.70 x 0.43 | Plastic_White, Metal_MSBlack | window air conditioner (alternative to split) |
| `SM_PG_AC_Indoor` | Fixtures | 24 | 0.90 x 0.23 x 0.30 | Plastic_White, Plastic_Black | split AC indoor unit |
| `SM_PG_CeilingFan` | Fixtures | 156 | 1.01 x 1.16 x 0.42 | Plastic_White | 3-blade ceiling fan with downrod |
| `SM_PG_TubeLight` | Fixtures | 36 | 1.22 x 0.05 x 0.04 | Plastic_White, Glass | LED batten tube light |
| `SM_PG_SwitchBoard` | Fixtures | 84 | 0.24 x 0.04 x 0.13 | Plastic_White, Plastic_Black | modular switch board with 6 switches |
| `SM_PG_Geyser` | Fixtures | 104 | 0.35 x 0.36 x 0.80 | Plastic_White, Steel | 15 L storage water heater with pipes |
| `SM_PG_WashBasin` | Fixtures | 82 | 0.50 x 0.42 x 1.45 | Ceramic, Steel, Glass | wall-hung wash basin, pillar tap, mirror |
| `SM_PG_ShowerSet` | Fixtures | 100 | 0.16 x 0.38 x 1.52 | Steel | shower head, mixer, bucket tap |
| `SM_PG_ExhaustFan` | Fixtures | 72 | 0.32 x 0.06 x 0.32 | Plastic_White | exhaust fan for the bathroom ventilator |
| `SM_PG_KitchenStove` | Kitchen | 92 | 0.70 x 0.44 x 0.12 | Steel, Plastic_Black | 2-burner steel gas stove |
| `SM_PG_LPGCylinder` | Kitchen | 152 | 0.30 x 0.31 x 0.77 | Paint_Red, Steel | 14.2 kg domestic LPG cylinder |
| `SM_PG_Fridge` | Kitchen | 36 | 0.60 x 0.68 x 1.55 | Plastic_White, Steel, Plastic_Black | single-door refrigerator |
| `SM_PG_ROPurifier` | Kitchen | 48 | 0.36 x 0.28 x 0.50 | Plastic_White, Plastic_Black, Steel | wall-mounted RO water purifier |
| `SM_PG_Microwave` | Kitchen | 24 | 0.50 x 0.36 x 0.28 | Plastic_Black, Glass | microwave oven |
| `SM_PG_WashingMachine` | Utilities | 76 | 0.60 x 0.60 x 0.85 | Plastic_White, Steel, Glass | front-load washing machine |
| `SM_PG_ShoeRack` | Furniture | 96 | 0.80 x 0.30 x 0.80 | Steel | steel 4-tier shoe rack |
| `SM_PG_NoticeBoard` | Furniture | 24 | 0.90 x 0.03 x 0.60 | Wood, Fabric | pin-up notice board |
| `SM_PG_FireExtinguisher` | Fixtures | 76 | 0.15 x 0.18 x 0.53 | Paint_Red, Plastic_Black, Steel | ABC fire extinguisher on wall bracket |
| `SM_PG_Curtain` | Furniture | 120 | 1.60 x 0.05 x 1.71 | Steel, Fabric | window curtain with rod |
| `SM_PG_ReceptionCounter` | Furniture | 48 | 1.86 x 1.48 x 1.04 | Wood, Granite | reception counter with granite top |
| `SM_PG_WallShelf` | Furniture | 12 | 1.00 x 0.30 x 0.03 | Wood | wall shelf (kitchen / study) |
| `SM_PG_Ladder` | Roof | 336 | 0.44 x 0.12 x 3.50 | Steel | MS cat ladder |
| `SM_PG_MeterBox` | Utilities | 48 | 0.50 x 0.18 x 1.20 | Steel, Glass, Plastic_Black | electricity meter box (PSPCL style, generic) |
| `SM_PG_ElectricPole` | Utilities | 120/24 | 1.60 x 0.28 x 9.00 | Concrete, Steel, Ceramic | 9 m RCC street pole with cross arm and insulators |
| `SM_PG_Signboard` | Signage | 72 | 2.46 x 0.17 x 0.81 | Metal_MSBlack, Signboard | PG name board on MS frame (texture slot 'Signboard') |
| `SM_PG_Gate_Sliding` | Gates | 980/272 | 3.60 x 0.11 x 1.65 | Metal_MSBlack, Steel | MS sliding gate with spear bars |
| `SM_PG_Gate_Pedestrian` | Gates | 356 | 1.00 x 0.11 x 1.65 | Metal_MSBlack, Steel | MS pedestrian wicket gate |
| `SM_PG_GatePillar` | Gates | 60/24 | 0.55 x 0.55 x 2.17 | ExtPaint_Accent, Granite, Metal_MSBlack, Glass | plastered gate pillar with granite cap and lamp |
| `SM_PG_Scooter` | Vehicles | 144 | 0.70 x 1.68 x 1.05 | Rubber, Plastic_White, Fabric, Steel | scooter placeholder (proportions of a 110 cc Indian scooter) |
| `SM_PG_Motorcycle` | Vehicles | 156 | 0.76 x 1.96 x 0.98 | Rubber, Steel, Plastic_Black, Fabric | commuter motorcycle placeholder |
| `SM_PG_DownPipe` | Utilities | 236/28 | 0.13 x 0.33 x 9.99 | Plastic_White | 110 mm PVC rainwater down pipe with shoe and clamps |
| `SM_PG_Canopy` | Site | 324/96 | 9.60 x 4.45 x 2.79 | Metal_MSBlack, TinSheet | MS frame parking canopy with corrugated sheet |

The parametric pieces (Window_Alu, Railing_MS, Chajja, DoorFrame, DoorLeaf, Curtain, WallShelf, Ladder, Signboard, gates, DownPipe, Canopy) are stored with default parameters. The building groups use the exact sizes, generated from the same functions.

## 3. Building group meshes

| Mesh | LOD triangles | LOD screen sizes | Contains |
|---|---|---|---|
| `SM_PG001_Exterior` | 28,588 / 11,068 / 1,788 / 708 | 1.0 / 0.41 / 0.15 / 0.05 | Plinth, external walls with openings, slabs with stair holes, floor bands, balconies + railings, elevation frame, parapet + coping + spouts, terrace finish, mumty + door frame + chajja, tanks + piers, ladder, solar heater, dish, clotheslines, AC outdoor units, down pipes, entrance steps, windows, external door frames and chajjas |
| `SM_PG001_Site` | 2,484 / 768 / 276 | 1.0 / 0.3 / 0.08 | Paver court, boundary walls + coping, front low wall + MS railing, gate pillars + lamps, sliding track, canopy, PG signboard on the canopy fascia, parking marks, meter box, street pole + service drop |
| `SM_PG001_Interior` | 12,428 | 1.0 | Partitions with door frames, 3 dog-leg stairs + handrails + well rails, bath floors and dado tiles, kitchen platform + sink, and fixtures (fans, battens, switch boards, AC indoor units, geysers, basins, showers, exhausts, shoe racks, extinguishers, notice boards, curtains, reception counter, washing machines, stove, LPG, fridge, RO, microwave, shelves) |

The interior lives only in the streamed level `Maps/PG001_Interior` (09). Exterior and site are 2 static mesh actors per building, about 15 + 12 material sections at LOD0.

## 4. Separate actors (only where gameplay needs independent state)

28 leaves, each a separate `StaticMeshActor` with its own collision, ready for an interaction component later:
- 16 room doors
- 9 bath and utility doors
- the main door and its grill door
- the mumty steel door
- the sliding gate and the wicket

## 5. Not separate actors (by design)

Windows, grills, railings, chajjas, tanks, AC units, pipes, fans, lights, fixtures and signboards are merged into the group meshes. Furniture from existing assets goes into HISM batches (`ATricityPropInstancer`), one component per mesh, with cull distances of 30–45 m. Until the C++ is compiled, the build falls back to plain actors and says so in `manifests/last_build_log.txt`.
