# 10 — Road Material and Texture Factory (R9)

**Machine-Readable Registry:** [`road_material_registry.json`](road_material_registry.json)  
**Restriction:** Planning & prompt specification only—zero production materials modified during Phase 4B.

---

## 1. Reuse-First Material Stack (Live UE 5.3.2 + Phase 3B Offline Approved)

Tricity already possesses a battle-tested, LWC-safe, weather-reactive shader architecture that we **preserve 100%**:

1. **Global Weather Driver (`MPC_TricityEnvironment`):** Live `11` scalar + `4` vector parameters (`RoadWetness`, `PuddleIntensity`, `RainIntensity`, `RainRippleTime`, `SurfaceDust`, `WindIntensity`, etc.) proven at `+1.30 ms` worst-case monsoon GPU cost and `0` shader-compile hitches.
2. **Live Weather Master (`M_TricitySurface_Weather` — `131` VS / `496` PS / `8` samplers):** Drives `8` live Megascans-backed instances (`MI_Env_Asphalt`, `MI_Env_Kerb`, `MI_Env_Pavement`, `MI_Env_Footpath`, `MI_Env_RoadMarking`, `MI_Env_Grass`, `MI_Env_Soil`, `MI_Env_BuildingPlaster`) with 3D simplex macro anti-tiling, dust deposition, porous wet darkening, dynamic puddle masks (`Roughness = 0.025`), and animated rain ripples.
3. **Live Chandigarh Custom Material:** `MI_Realism_Kerb_BW` (`T_Realism_Kerb_BW`) in `SukhnaLakeRealismAssets`.
4. **Antigravity Phase 3B Offline PBR Library (`WorldCompiler/AssetPipeline/Approved/`, `22` sets / `66` maps — pending UE import once lock clears):** Directly covers `road_asphalt_weathered_grey`, `road_asphalt_patched_urban`, `pave_kerb_chandigarh_bw`, `pave_concrete_slabs`, `pave_sukhna_cobblestone`, `terr_construction_dirt`, `terr_green_lawn`, `terr_dry_punjabi_grass`, and `terr_shivalik_forest_floor` (provenance recorded honestly as `PROCEDURAL_PBR_SYNTHESIS_V1` + `DERIVED_ESTIMATED_PBR_CHANNELS`).
5. **Known Import Defect Flagged for Cleanup:** `5` textures in `AutomotiveBridgeScene` (`T_Road_02_R/AO`, `T_Curb_R/AO`, `T_PaintedLineCracked_R`) have `sRGB=true` + `TC_DEFAULT` and must be switched to Linear/Masks before any decal or curb reuse.

---

## 2. Anti-Tiling & World-Scale Mapping Contract

- **World-Scale Chainage UVs:** Asphalt tiles at `6.0–8.0 m`, kerbs at `2.0 m`, pavements at `2.0–2.5 m`, shoulders at `3.0–4.0 m`.
- **Two-Frequency Macro Breakup:** Every `M_Tricity_Road` instance layers a `35 m` low-frequency world-position noise tint (`±8%` albedo + `±0.09` roughness variation) and a `120 m` subtle aggregate weathering gradient so straight 1.2 km Chandigarh boulevards never exhibit visible "tile wallpaper" from elevated or highway cameras.
- **Channel Packing Standard:** `T_<id>_D` (sRGB BC7), `T_<id>_N` (DirectX -Y BC5 normal), `T_<id>_ORM` (Linear BC7: `R=AO`, `G=Roughness`, `B=Metallic`). Every procedurally derived N/ORM map records `provenance: "DERIVED_ESTIMATED_PBR_CHANNELS"` in `road_material_registry.json`.

---

## 3. Seamless Texture Generation Prompts for Identified Material Gaps (15 Targets)

All prompts target **100% tileable top-down orthographic PBR albedo textures** (zero text, zero perspective, neutral flat overcast studio lighting so shadows don't bake into albedo; Normal and ORM maps derived via height-to-normal + calibrated roughness LUT and marked `DERIVED_ESTIMATED_PBR_CHANNELS`):

1. **Fresh Highway Asphalt (`MAT_Asphalt_Fresh_Highway`, `6.0 m` tile):** *"Seamless tileable top-down orthographic PBR albedo texture of fresh dark-charcoal Indian highway bitumen asphalt, fine crushed aggregate grain, subtle roller compaction sheen, zero cracks, flat even overcast lighting, zero text or markings, 2K square."*
2. **Aged Chandigarh Asphalt (`road_asphalt_weathered_grey` upgrade, `6.0 m`):** *"Seamless tileable top-down PBR albedo texture of sun-weathered medium-grey Chandigarh arterial asphalt, exposed pale stone aggregate, faint longitudinal tire-track darkening, micro hairline fissures, flat overcast lighting, no markings."*
3. **Patched Urban Asphalt (`road_asphalt_patched_urban` upgrade, `6.0 m`):** *"Seamless tileable top-down PBR albedo texture of Indian urban asphalt with subtle darker bituminous patch repairs, slight dusty aggregate near edges, grounded realism without loud repetitive blobs, flat overcast lighting."*
4. **Faded Lane Markings (`MAT_Marking_Faded_Indian`, `4.0 m` alpha strip):** *"Seamless tileable top-down orthographic texture of weathered thermoplastic white and warm-yellow Indian road lane paint on transparent/black mask, chipped edges, tire-scuff abrasion, flat lighting."*
5. **Concrete Kerbs (`MI_Env_Kerb` companion, `2.0 m`):** *"Seamless tileable orthographic PBR albedo texture of weathered precast Indian roadside concrete kerb blocks with mortar joints, light monsoon staining and subtle chipped arris, flat overcast lighting."*
6. **Black-and-White Painted Kerbs (`pave_kerb_chandigarh_bw` upgrade, `2.0 m`):** *"Seamless tileable orthographic PBR albedo texture of Chandigarh alternating matte-black and warm off-white lime-painted concrete kerb blocks, subtle dust splash near bottom edge and realistic paint wear on concrete grain, flat lighting."*
7. **Interlocking Paving Blocks (`MAT_Paver_Interlocking_RedGrey`, `2.0 m`):** *"Seamless tileable top-down PBR albedo texture of Chandigarh/Mohali zigzag interlocking concrete paver blocks in muted terracotta-red and weathered concrete-grey with fine sand joints, flat overcast lighting."*
8. **Concrete Pavement (`pave_concrete_slabs` upgrade, `2.5 m`):** *"Seamless tileable top-down PBR albedo texture of modular Chandigarh concrete sidewalk slabs (`60×60 cm` joints), fine broom finish, subtle leaf/rain discoloration and dust in seams, flat overcast lighting."*
9. **Dusty Road Shoulders (`MAT_Shoulder_Dusty_Punjabi`, `4.0 m`):** *"Seamless tileable top-down PBR albedo texture of compacted North-Indian Punjabi sandy-loam roadside shoulder, fine beige-ochre dust, scattered small pebbles and sparse dry grass tufts, flat overcast lighting."*
10. **Exposed Soil (`terr_construction_dirt` companion, `3.0 m`):** *"Seamless tileable top-down PBR albedo texture of dry excavated Mohali construction plot soil, clumped alluvial clay-loam, faint tire ruts and tiny brick grit, flat overcast lighting."*
11. **Drainage Concrete (`MAT_Drainage_Concrete_Stained`, `2.0 m`):** *"Seamless tileable top-down PBR albedo texture of cast-in-place urban stormwater gutter concrete, dark damp sediment streak along trough, aggregate pitting, flat overcast lighting."*
12. **Highway Guardrails (`MAT_Guardrail_Galvanized_Weathered`, `2.0 m`):** *"Seamless tileable orthographic PBR albedo texture of weathered galvanized W-beam highway steel guardrail, subtle zinc spangle patina, light road dust and bolted lap seam, flat overcast lighting."*
13. **Weathered Metal Poles (`MAT_Pole_Metal_Weathered_BW`, `1.0 m`):** *"Seamless tileable orthographic PBR albedo texture of weathered painted tubular streetlamp steel pole, muted grey-silver galvanized upper coat with subtle rust pitting near base flange, flat overcast lighting."*
14. **Boundary Brick Walls (`MAT_Boundary_Brick_Punjabi_Aged`, `3.0 m`):** *"Seamless tileable orthographic PBR albedo texture of traditional Chandigarh/Punjab kiln-fired red-ochre exposed clay brick boundary wall, recessed cement mortar joints, light monsoon efflorescence, flat overcast lighting."*
15. **Painted Sector Signs (`MAT_Sign_RetroReflective_Green`, `1.0 m` blank substrate):** *"Seamless tileable orthographic PBR albedo texture of Indian IRC:67 emerald-green retro-reflective prismatic highway signboard sheeting (#0E5A36) with subtle micro-honeycomb sheen and light dust wear, completely blank with zero text or symbols."*

---

## 4. Selective Geographically-Appropriate Decal Layer

Reusing existing `Megascans/Decals` (`11` road decals) + `AutomotiveBridgeScene` (`23` decals, after sRGB fix), localized decals are placed strictly by **regional & class rules** (zero spam!):
- **Oil marks & tire braking wear:** Only at junction stop-lines (`-15 m` to `0 m` chainage), bus bays, and Industrial Area (`RC12`) aprons.
- **Road repairs & cracks:** Higher density in Mohali Sector 82A (`RC13`) & Industrial Area (`RC12`); minimal on Chandigarh V2 ceremonial boulevards (`RC04`).
- **Dust edge accumulation:** Active along Mohali developing shoulders & Shivalik foothill transitions; suppressed on kerbed V2/V3 boulevards.
- **Water accumulation masks:** Driven dynamically by `MPC_TricityEnvironment::PuddleIntensity` localized to low-slope basins and outer kerb gutters.
