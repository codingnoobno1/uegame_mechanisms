# 08 · LOD and HLOD strategy (far-distance rendering)

The existing plans were read before implementing:
- `TerrainSystem/13_WORLD_PARTITION_STREAMING.md`: MainGrid 128 m cells / 384 m loading range; planned `HLOD0_Urban` layer at 256 m cells; HLOD to 1.5 km on Windows and 600 m on Android; exclude kerbs, markings and small props.
- `TerrainSystem/14_WINDOWS_ANDROID_PERFORMANCE.md`: non-Nanite, explicit LOD chains; 8K texture caps.

PG_001 plugs into that plan. It does not create a parallel system.

## 1. Representation tiers (VERIFIED: geometry, triangles and screen sizes in the Unreal assets)

| Tier | What it keeps | Exterior triangles | Screen size (switch) | ≈ distance at 70° FOV* |
|---|---|---|---|---|
| **LOD0** | full architecture: wall openings with reveals, 2-sash aluminium windows with glass, grills, sills, glazed doors, railing balusters + lattice, tanks with ribs, AC grilles, down pipes, clotheslines, cables | 28,588 | 1.0 | 0–40 m |
| **LOD1** | the same openings and silhouette; windows = frame + 1 pane + grill outline; railings = posts, rails, 1/3 of the balusters, a flat lattice band; tanks 10-sided; AC = box + grille disc | 11,068 | 0.41 | 40–110 m |
| **LOD2** | low-poly shell: solid walls with glass/door quads proud of the face, balcony slabs + panel railings, parapet, mumty, 6-sided tanks, AC boxes | 1,788 | 0.15 | 110–330 m |
| **LOD3 (HLOD-equivalent far proxy)** | massing: block + parapet ring, the 3 balcony bands with dark railing strips, elevation-frame fins, mumty, tank block, glass quads for the facade rhythm | 708 | 0.05 | 330 m+ |

\* `screen size ≈ 1.43 · R / d` with bounds radius R ≈ 11.5 m, which is the same rule the engine uses (`ComputeBoundsScreenRadiusSquared`).

- **Silhouette consistency (VERIFIED):** every tier keeps the balcony bands, the elevation frame, the parapet height, the mumty and the tanks at the same positions (`build_exterior` / `far_proxy` in `pg_001.py`). The editor distance series (`images/distance_contact_sheet.png`, 5 m–1 km) shows no shape change, only a loss of detail.
- **Popping control:** each switch drops detail inside an existing silhouette (no geometry appears or vanishes at the outline), and transitions happen below 41% screen height.
- **Optional later:** dithered LOD transitions (`bDitheredLODTransition` on the materials) once the PBR materials exist.
- **Site mesh:** LOD0 2,484 → LOD1 768 → LOD2 276 (screen sizes 1.0 / 0.3 / 0.08). The gate bars and railing balusters thin out first.

## 2. Draw calls

| Tier | Draw calls per PG | Basis |
|---|---|---|
| LOD0 | ≈ 15 exterior + 12 site sections | one section per material slot |
| LOD2 | 10 + 4 | |
| LOD3 | 7 + 4 | |

- **Repeated buildings:** the instancing strategy is **HISM per group mesh** (`ATricityPropInstancer`), giving one draw per section across all instances at the same LOD. That is the 10/50/100 test (11).
- **Interior:** not drawn beyond 45–60 m; it is unloaded (09).

## 3. HLOD in the production World Partition map (PLANNED, after the terrain agent's M7 migration)

- **Actors:** each placed PG = `SM_PG001_Exterior` + `SM_PG001_Site` actors with `HLODLayer = HLOD0_Urban`, using the terrain plan's layer: MeshMerge or Simplified, 256 m cells, 1.5 km Windows / 600 m Android.
- **Excluded from HLOD** (`bIncludeInHLOD = false`): door and gate leaves, the interior streamer, scale figures, parked vehicles.
- **Interiors:** never part of HLOD (09).
- **Material atlas:** HLOD MeshMerge **bakes a single atlas material**, which is the brief's "baked or shared material atlases". Until then LOD3 uses the shared slot materials (7 sections).
- **Builder:** the headless HLOD build command is already documented in TerrainSystem/13 (`WorldPartitionHLODsBuilder`).
- **Stale template HLODs:** the 49 stale template HLODs in Tricity_Master must be purged first; that is the terrain agent's watch-item, not done here.

## 4. Quick-loading temporary textures (brief: "temporary textures which load quick")

- **Current state:** the PG uses **no textures**, only constant-colour material instances. Nothing to stream; first paint is instant.
- **When PBR arrives:**
  - All PG textures go into a `PGFactory` texture group with `MaxLODSize` 2048 (Windows) and 512 (Android).
  - Streaming mips stay on, so a building appears with low mips first and sharpens. This is the engine's normal behaviour; no custom loader needed.
  - LOD2 and LOD3 use slot materials whose base colour constants match the texture averages, so far buildings never wait for textures.

## 5. Android (from the earlier Android setup; INFERRED until measured on the phone)

| Item | Plan |
|---|---|
| Building meshes | non-Nanite with an explicit LOD chain, ready for the mobile renderer |
| LOD bias | `r.StaticMeshLODDistanceScale` 1.5–2 in `Android_Low` (switches tiers earlier) |
| Interior furniture | reused furniture is about 340k triangles per loaded interior (02), too heavy for a mid-range phone. Generate light kit beds and chairs (about 500 triangles each), or keep `bAllowCPUAccess`-free LOD1s of the existing meshes (needs editing marketplace assets, so not done). |
| HLOD range | 600 m (terrain plan) |
