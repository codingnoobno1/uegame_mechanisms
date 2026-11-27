# Tricity World Compiler

Offline, deterministic pipeline that turns open map data into a streamed
Unreal Engine 5.3 world for **Amity Horror → Tricity**. It downloads once,
compiles once and saves the result. The game never needs the internet.

```
extract_map.py ──► WorldData/Raw/          (untouched downloads + licence + SHA-256)
compile_region.py ─► WorldData/Compiled/   (buildings, road graph, land use, 128 m tiles, manifest)
validate_world.py ─► 12 integrity checks
build_ue_world.py ─► /Game/Tricity_UT/MasterWorld/Tricity_Master  (World Partition greybox)
```

The compiler needs no third-party packages and runs on desktop Python 3.9+ **and**
inside Unreal's embedded Python 3.9.7. The only exception is the Overture *download*,
which uses the official `overturemaps` CLI from an isolated `.venv`:

```powershell
python -m venv .venv
.venv\Scripts\python -m pip install overturemaps
```

## Commands

Run these from this folder.

```powershell
python create_content_folders.py                    # Content/Tricity_UT tree (266 folders, additive)
python extract_map.py --region mohali_82a_amity      # download OSM + Overture once (cached afterwards)
python extract_map.py --places                       # resolve sector / landmark coordinates
python compile_region.py --region mohali_82a_amity   # offline compile; only changed tiles rewritten
python validate_world.py --region mohali_82a_amity   # integrity checks (exit 1 on failure)
python -m unittest discover -s tests -t .            # 23 unit + pipeline tests
```

Unreal side (editor **closed**):

```powershell
& "C:\Program Files\Epic Games\UE_5.3\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "D:\uegame\amityhorror\amityhorror.uproject" -ExecutePythonScript="D:/uegame/amityhorror/WorldCompiler/build_ue_world.py" -unattended -nosplash -nullrhi
```

Or, with the editor open: **Tools → Execute Python Script…** → `build_ue_world.py`.
Re-running it deletes only actors labelled `TRC_*` and rebuilds them.

## Adding a sector or landmark

1. Add it to `config/tricity_regions.json` under its city's `places`
   (`kind`: `sector`, `spot` or `corridor`; optional `match` / `alt_queries`).
2. `python create_content_folders.py` and `python extract_map.py --places`.
3. To build it, add a `regions` entry (centre, `half_size_m`, `tile_size_m`) and
   run extract → compile → validate → build_ue_world.

No C++ changes are needed for new sectors.

## Coordinate system

| | |
|---|---|
| Input | WGS84 lat/lon |
| Projection | EPSG:32643, UTM zone 43N (implemented in `tricity/geo.py`, Krüger series to n⁴, sub-mm) |
| World origin | Amity University Punjab, 30.641744 N, 76.738906 E (from Amity's compliance report) |
| Local frame | metres, x = East, y = North, z = Up |
| Unreal | X = East, **Y = South**, Z = Up, 100 uu per metre (`X = x·100`, `Y = −y·100`) |
| Scale error | UTM point scale ≈ 0.99994 here, i.e. about 6 cm per km. Negligible. |

All three cities use this one origin. The furthest planned landmark (Mansa Devi
Temple) is 14.8 km away, which is well inside UE5's Large World Coordinates.

## Data and licences

* **OpenStreetMap** via API v0.6 `map` (bbox, chunked) and Nominatim.
  © OpenStreetMap contributors, **ODbL 1.0**. Attribution is required in the
  game credits, and derived *databases* must stay ODbL. Rendered game assets are
  "produced works" and are not restricted. Every raw file has a `.source.json`
  next to it recording the URL, time, licence and checksum.
* **Overture Maps buildings** (release 2026-11-18.0): conflated Google Open Buildings +
  Microsoft ML Buildings + OSM, ODbL 1.0. Saved as GeoJSON with a `.source.json`.
  Merge rule: OSM wins where the two overlap. Untagged ML footprints get a size-based
  class (`minor` < 30 m², `residential` ≤ 350 m², `unknown` above) plus seeded levels,
  all listed in each building's `estimated` field.
* Overpass/OSMnx was **not** used: the public Overpass servers timed out from this machine.
* **Google Maps is not used or scraped.** Google's ToS forbids deriving assets from it.

## Roads v2 (`tricity/road_geometry.py`)

Built offline from the validated road graph. Nothing is placed by hand.

| Step | What happens |
|---|---|
| Graph | OSM ways are split into edges at junction nodes (degree ≥ 3). Ids look like `osm_way_<id>:<startNode>-<endNode>`. |
| Splines | Centripetal Catmull-Rom through every surveyed OSM node (alignment preserved), sampled every ≤ 3 m on bends. Straight runs stay at 2 points. |
| Junctions | Each edge is trimmed back by (widest incident half-width + 1 m). One fan patch fills the junction, so carriageways don't overlap and nothing Z-fights. |
| Widths | OSM `width`/`lanes`, otherwise class defaults (primary 12 m/4 lanes, tertiary 7.5 m/2, residential 6 m/2, …). Defaults are listed per road in `estimated`. |
| Kerbs, pavements | Arterials only (primary/secondary/tertiary, edges ≥ 12 m): 0.25 m kerb at +18 cm plus a 1.8 m pavement at +15 cm. They stop 4 m short of junctions. |
| Markings | Dashed centre line (3 m line / 4.5 m gap), solid centre line on 4+ lanes, lane dividers, edge lines on arterials and slips, and stop lines on the **inbound (left) half** only. Roundabout approaches get dashed give-way lines instead. |
| Heights | footpath 0.02 · asphalt 0.03 · markings 0.05 · pavement 0.15 · kerb 0.18 m |
| Lanes | Left-hand traffic: forward lanes on the left of the way direction, lane 0 at the kerb. Junction links have no U-turns, left turns come from lane 0 and right turns from the outer lane (relaxed only if a lane would be stranded). Written to `lanes.json`. |
| Tiles | Triangles are binned by centroid into 128 m tiles under `roads_v2/T_*.json`. Neighbouring tiles share identical edge vertices. |
| Conflicts | Buildings whose centroid lies on a carriageway get `road_conflict` and are not built. |

In Unreal (`TRICITY_ROAD_MODE=mesh`, the default) each tile layer becomes a static mesh asset
under `…/Sector_82A/GeneratedAssets/RoadsV2/` (Nanite off, complex-as-simple collision on drivable
layers, none on markings). Each lane becomes a `SplineComponent` actor tagged `lane:<id>`,
`next:<id>`, `dir:`, `speed_kph:` and `drive:left`. Set `TRICITY_ROAD_MODE=greybox` to get the
v1 box roads back.

Previews: `python preview_region.py …` (whole region) and
`python preview_roads_v2.py --region … --center X Y --size M` (actual road triangles).

## Overrides (hand-built landmarks)

`config/landmark_overrides.json` holds exclusion zones and feature ids. Buildings
inside the `amity_campus` zone (r = 230 m around the origin) are flagged and never
greyboxed, so the hand-built Amity Horror campus can't be overwritten by regeneration.

## Layout

```
config/            tricity_regions.json (hierarchy, origin, regions), landmark_overrides.json
tricity/           geo, geom, validate_geodata, classify_features, overture,
                   generate_buildings, generate_roads, generate_landuse, generate_tiles
tests/             test_geo.py, test_pipeline.py
WorldData/Raw/     downloads (keep these, they are your offline copy)
WorldData/Compiled/<region>/  manifest.json, buildings.json, roads.json, landuse.json, tiles/
```
