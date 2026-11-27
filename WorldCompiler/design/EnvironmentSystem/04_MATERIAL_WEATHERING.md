# 04 — Scanned Material Enrichment & Weathering Shader Pipeline

## 1. Existing Asset Audit (Megascans & Marketplace)

`WorldCompiler/env_audit_existing.py` inspected 33 scanned textures across `/Game/Megascans/`, `/Game/Megascans_2K/`, and `/Game/AutomotiveBridgeScene/` (`Saved/TricityCaptures/EnvironmentLab/existing_audit.json`). **Zero replacement textures were synthesized** — every world surface in `Tricity_EnvironmentLab` uses authentic scanned Megascans 2K PBR maps.

### Critical Texture Import Defects Discovered in `AutomotiveBridgeScene`
While inspecting Marketplace candidates, we uncovered a major sRGB import bug in `AutomotiveBridgeScene`:
- `T_Road_02_R` (4096×4096), `T_Road_02_AO` (4096×4096), `T_Curb_R` (4096×4096), `T_Curb_AO` (4096×4096), and `T_PaintedLineCracked_R` (8192×1024) are imported with **`srgb = true` + `TC_DEFAULT`** instead of linear grayscale/masks, distorting PBR roughness/AO gamma AND consuming 4×–8× unnecessary VRAM.
- By contrast, the project's **Megascans 2K PBR sets** (`2048×2048`) all have clean linear (`srgb = false`) `TC_NORMALMAP` normal maps and `TC_MASKS` (`ORDp`) / `TC_GRAYSCALE` roughness maps. We therefore standardized all 8 lab surfaces on clean 2K Megascans sets.

---

## 2. Applied Surface Mapping & World-Space UV Scaling

All `RoadsV2` procedural static meshes and `Landuse` / `Building` blocks use world-space scale-exact tri-planar/Z-projected UVs:
$$\text{UV}_{\text{world}} = \frac{(P_x, P_y) + 0.7 \cdot P_z}{\text{TileMeters} \times 100.0}$$
This guarantees identical physical texel density across every road tile, kerb face, junction, sidewalk, and building wall with zero stretching.

| Material Instance | Target Geometry | Scanned Megascans Texture Set (2048×2048) | Tile Size | Dry Roughness | Wet Darken / Rough | Puddle Resp | Dust Resp |
|---|---|---|---:|---:|---:|---:|---:|
| `MI_Env_Asphalt` | `RoadsV2/*_asphalt` | `Megascans/Surfaces/Fine_Road_vgdlejpew` (`D`, `N`, `ORDp`) | **8.0 m** | 0.44–0.90 | 0.42× / 0.14 | **1.00** | 0.58 |
| `MI_Env_Kerb` | `RoadsV2/*_kerb` | `Megascans/Surfaces/Concrete_Pavement_wlrvaf3` (`D`, `N`, `ORDp`) | **2.0 m** | 0.50–0.92 | 0.52× / 0.22 | 0.12 | 0.62 |
| `MI_Env_Pavement` | `RoadsV2/*_pavement` | `Megascans/Surfaces/Concrete_Pavement_wfxjchj` (`D`, `N`, `ORDp`) | **2.0 m** | 0.45–0.90 | 0.48× / 0.18 | 0.65 | 0.58 |
| `MI_Env_Footpath` | `RoadsV2/*_footpath` | `Megascans/Surfaces/Gravel_Ground_vmgmafun` (`D`, `N`, `ORDp`) | **3.0 m** | 0.55–0.96 | 0.46× / 0.22 | 0.45 | 0.72 |
| `MI_Env_RoadMarking` | `RoadsV2/*_marking` | `Megascans/Decals/White_Road_Line_ve3laelcw` (`N`) + road wear `ORDp` | **2.0 m** | 0.38–0.74 | 0.78× / 0.14 | 0.35 | 0.40 |
| `MI_Env_Grass` | Ground + park parcels | `Megascans_2K/Surface/010_Grass_Cut_oeecI0` (`Albedo`, `Normal`, `Roughness`) | **2.5 m** | 0.58–0.95 | 0.58× / 0.28 | 0.10 | 0.32 |
| `MI_Env_Soil` | Road shoulders + dirt parcels | `Megascans_2K/Surface/08_Soil_Dirt_pjut220` (`Albedo`, `Normal`, `Roughness`) | **2.5 m** | 0.60–0.96 | 0.40× / 0.15 | 0.72 | **0.85** |
| `MI_Env_BuildingPlaster` | Sector 82A buildings | `Megascans/Surfaces/Concrete_Pavement_wlrvaf3` (`D`, `N`, `ORDp`) | **4.0 m** | 0.65–0.94 | 0.68× / 0.38 | 0.00 | 0.35 |

---

## 3. Master Weathering Shader (`M_TricitySurface_Weather`)

### UE 5.3 LWC Compiler Engineering Note
An initial prototype fed raw `MaterialExpressionWorldPosition` (`FLWCVector3` in UE 5.3 Large World Coordinates) into a `MaterialExpressionCustom` HLSL node, causing SM6 shader compilation failure and `WorldGridMaterial` checkerboard fallback. Rebuilding the entire graph using **100% native UE 5.3 LWC-safe Material Expression nodes** resolved compilation cleanly for both **PCD3D_SM6** and **Mobile ES3.1**.

### Verified Compiled Shader Statistics (D3D12 SM6, `build_lab_gpu.log`)
| Material Asset | Domain / Blend | Vertex Instr | Pixel Instr | Texture Samples | Purpose |
|---|---|---:|---:|---:|---|
| `M_TricitySurface_Weather` | Surface / Opaque / Lit | **131** | **496** | **8** | Master scanned PBR + macro variation + dust + wetness + puddles + animated rain ripples |
| `M_TricityHeadlightCone` | Surface / Additive / Unlit | **223** | **149** | **0** | Soft Fresnel + axial-fade volumetric headlight beams (works on Medium/Android & enhances High VolFog) |
| `M_TricityRainCurtain` | Surface / Translucent / Unlit | **287** | **197** | **1** | Camera-local dual-shell slanted monsoon rain streaks (`u_tiling=210, v_tiling=3.2`, MPC `RainIntensity`) |
| `M_TricityTyreSpray` | Surface / Translucent / Unlit | **287** | **237** | **1** | Rear-wheel rooster-tail spray mist cones (`SprayOpacity` driven by speed × wetness × puddles) |

### Weathering Pipeline Inside `M_TricitySurface_Weather`
1. **Macro Variation & Anti-Tiling:** Native 3D `NOISEFUNCTION_SIMPLEX_TEX` (`scale=0.00055, levels=3`) modulates albedo (`0.84..1.14×`) across ~18 m wavelengths to eliminate visible tiling along straight Mohali boulevards.
2. **Dry Summer Dust Layer:** Driven by `MPC.SurfaceDust * DustResponse * (1 - EffWetness)` — coats dry verges, kerbs, and asphalt shoulders in alluvial warm dust (`(0.56, 0.47, 0.34)`) and raises roughness (`+0.18`); automatically washes away as `RoadWetness` rises.
3. **Porous Wet Darkening & Film Gloss:** Porous asphalt, concrete, and soil darken physically (`WetDarkenFactor = 0.40–0.58`) via internal scattering as `EffWetness` increases, while roughness interpolates down to `WetRoughness = 0.14–0.22` and specular rises from `0.50 → 0.68`.
4. **Dynamic Non-Repeating Puddle Masks:** Thresholded from macro 3D simplex noise against `lerp(0.16, 0.68, MPC.PuddleIntensity)` gated by `PuddleResponse` (strong on asphalt `1.0` and soil `0.72`; weak on raised kerbs `0.12`; zero on vertical walls `0.0`). Inside puddles: roughness drops to **`0.025`** (mirror-like sky & vehicle reflections!), base color shifts toward `PuddleTintColor`, and dry asphalt normal flattens cleanly (`0.92` blend to water plane).
5. **Animated Rain Ripples:** World-space 3D simplex noise (`scale=0.055, levels=2`) sliced vertically by `MPC.RainRippleTime * 180` perturbs puddle normals proportional to `MPC.RainIntensity`. Automatically bypassed (`RainIntensity = 0`) on `AndroidLow`.

---

## 4. Vehicle Surface Wetness & Headlight Material Coupling
Without modifying `/Game/Vehicles/SportsCar/Materials/MI_SportsCar_Body`, `UTricityEnvironmentSubsystem` creates a runtime `UMaterialInstanceDynamic` on vehicle body slot 0 and modulates:
- `MetalPaintMetallic`: `0.75` (dry) → `0.96` (drenched) for rain-slicked clearcoat reflections.
- `HeadlightPower`: `0.0` (day) → `8.0 × HeadlightIntensityMultiplier` (overcast / monsoon / winter fog / golden hour).
