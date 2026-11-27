# 21 — Independent Road Upgrade Architecture & Quality Progression (R20 / R21)

**Machine-Readable Manifests:** [`road_upgrade_manifest.json`](road_upgrade_manifest.json) · [`road_quality_registry.json`](road_quality_registry.json)

---

## 1. Component-Level Versionable Road Schema (R20)

Every stable road (`RD_OSM_<wid>`) and chainage upgrade unit (`RD_OSM_<wid>_S<nnn>`) tracks **15 independently versionable layers** via SHA-256 content hashes (extending `tricity/incremental_compiler.py` and Claude's `world_asset_version_schema.json`):

```
Road ID (RD_OSM_<wid>_S<nnn>)
├── geographical_alignment   (v1.0, OSM centerline + pinned junction/portal coords)
├── cross_section_profile    (v1.0, RC01..RC16 modular metric widths & tapers)
├── asphalt_geometry         (v1.0, 252 m merged visual mesh)
├── asphalt_material         (v1.0, MI_* + MPC_TricityEnvironment binding)
├── marking_layout           (v1.0, NO_COLLISION LHT striping & stop lines)
├── median                   (v1.0, curbed/planted divider geometry)
├── kerbs                    (v1.0, +7 cm beveled 11.31° mountable kerbs)
├── pavements                (v1.0, footpaths, V8 cycle tracks, dropped ramps)
├── vegetation               (v1.0, NO_COLLISION HISM tree/hedge instances)
├── streetlights             (v1.0, HISM lamp pole instances)
├── traffic_control          (v1.0, junction signal controller & IRC:67 boards)
├── collision                (v1.0, decoupled 252 m Chaos TriMesh actor)
├── navigation               (v1.0, lanes_3d / ZoneGraph / ped / cycle / parking)
├── hlod                     (v1.0, RLOD2 L1 & RLOD3 L2 proxy chunks)
└── version_manifest         (v1.0, owner, locked_manual, rollback_hashes)
```

---

## 2. Explicit Dependency Invalidation Matrix

| Changed Component | Rebuilt Scope | Explicitly NOT Rebuilt (Zero Cascade!) |
|---|---|---|
| `asphalt_material` | Material Instance binding only (`< 5 s`) | Zero mesh, zero collision, zero terrain, zero buildings |
| `marking_layout` | Local `252 m` marking mesh chunk | Zero asphalt, zero collision, zero terrain, zero buildings |
| `vegetation` (median/verge) | Local `252 m` `FoliageGrid` HISM chunk | Zero road mesh, zero collision, zero nav, zero buildings |
| `streetlights` / street furniture | Local `252 m` prop HISM chunk | Zero road mesh, zero collision, zero nav |
| `traffic_control` | Owning `AJunctionTrafficController` + local sign/signal props + lane signal ref | Zero road asphalt, zero collision, zero adjacent streets |
| `kerbs` / `pavements` (same total width) | Local `252 m` kerb/pavement mesh + local `CollisionGrid` + ped graph | Zero terrain, zero buildings, zero neighboring cells |
| `geographical_alignment`, `cross_section_profile` (width), or elevation | Local `252 m` road mesh + `CollisionGrid` + Pass 2A terrain corridor + `lanes_3d`/`ZoneGraph` + `HLOD L1` + **Claude foundation handoff event (`road_grading_and_collision.json`)** for adjacent plots within `half_width + 10 m` | Distant tiles, untouched sectors, unrelated building interiors (`/INT`) |

---

## 3. Manual Edit Protection (`locked_manual`)

Aligned with Claude Phase 4A Request #7 (`WorldCompiler/ChangeTracking/change_registry.jsonl`):
- Any hand-polished Hero segment or custom Q7 junction (e.g., Sector 17 Plaza, Matka Chowk, Tribune Chowk) sets `locked_manual: true` per component (`e.g., vegetation: locked, asphalt_material: unlocked`).
- Procedural regenerators inspect `change_registry.jsonl` + SHA-256 ledgers and **automatically skip** locked components unless `--force-unlock-segment` is explicitly supplied, backing up prior binaries into `Compiled_v2/.rollback/` via existing WAL snapshots.

---

## 4. Road & Sector Quality Progression Registry (`Q0`–`Q7`, Independent of Runtime LOD) (R21)

Runtime LOD (`RLOD0–4`) controls *camera-distance simplification*; **Quality Maturity (`Q0–Q7`)** tracks *production craftsmanship* across 8 independent dimensions (`geometry`, `materials`, `traffic_control`, `pavements`, `landscaping`, `buildings`, `population`, `gameplay`) so the team can **upgrade one road segment, junction, or market block per day**:

| Level | Milestone Definition | Current Audited Tricity Baseline |
|---|---|---|
| **Q0** | Geographical OSM alignment & 16-class taxonomy only | Amity→Sukhna corridor (`30` tiles) & `301` planned backbone tiles |
| **Q1** | Basic drivable road mesh + terrain grounding | Live `Tricity_Master` legacy flat Roads V2 (`625` meshes) |
| **Q2** | Stabilized 3D profiles, roundabouts, beveled kerbs & verified Chaos collision | Offline `Compiled_v2/mohali_82a_amity` (`0` buried verts, `6%` max art grade) & `Tricity_SukhnaLake_Stab` |
| **Q3** | Weathered PBR asphalt, LHT markings & `MPC_TricityEnvironment` wetness | `Tricity_EnvironmentLab` (asphalt/wetness/puddles verified across 6 climates) |
| **Q4** | Realistic B&W kerbs, pavements, V8 cycle tracks, drainage & regional shoulders | `Tricity_SukhnaLake_Realism` pavements & kerbs |
| **Q5** | Complete streetscape (Chandigarh lamps, trees, IRC:67 boards, bus bays, decals) | `Tricity_SukhnaLake_Realism` (`42,848` veg + `3,861` props @ `160.9 FPS`) |
| **Q6** | Traffic AI, pedestrian/cycle networks & dynamic `AJunctionTrafficController` | *Target for Phase 4B Road Lab → Sector 82A → Corridor rollout* |
| **Q7** | Landmark / mission-hero polish with handcrafted storytelling & night lighting | *Target for Sector 17, Sukhna Lakefront, Amity Gate 1, Tribune Chowk* |
