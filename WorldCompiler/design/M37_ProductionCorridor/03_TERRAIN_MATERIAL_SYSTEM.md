# 03 — Terrain material system

Master `/Game/Tricity_UT/Experiments/M37/Materials/M_M37_Landscape_V2`, instance `MI_M37_Landscape_V2`, layer infos `/Game/Tricity_UT/Experiments/M37/Landscape/Layers/*` (created with `UTricityTerrainEditorLibrary::CreateOrLoadLayerInfo`). Built by `build_m37_ue.py::landscape_material()` from `landscape_profile_m37_v1.json`; nothing in the shared `M_TricityLandscape_Master` changed.

| Layer | Textures (existing Megascans, UE licence) | Near / far tile | Role |
|---|---|---|---|
| GrassGreen | 010_Grass_Cut (2K) | 3 / 21 m | maintained verge, parks, median sides |
| GrassDry | 14_Grass_Wild (2K) | 3.5 / 23 m | dry season, unmaintained ground |
| Soil | 11_Soil (2K) | 3 / 19 m | bare patches, under paving |
| CompactDirt | 12_Soil_Hardened (2K) | 3 / 20 m | building aprons, foot traffic |
| Gravel | Gravel_Ground_vmgmafun | 2 / 14 m | legacy road shoulders |
| RoadsideDust | 01_Soil_Sand (2K) | 3 / 18 m | 0–1.2 m dust strip along every paved edge (sand only where justified: kerbside dust) |
| Rock | Rough_Rock_xffjccg | 4 / 25 m | slopes > 28° (none on this plain) |

Features: albedo/normal/roughness per layer; near/far blend on pixel depth 15–75 m (anti-tiling at distance); two-octave world-space macro tone variation (≈ 10–100 m scale, ±15 %); normal flattening with distance; `SeasonDryness` scalar warming/desaturating the green layer (shared with the grass colour choice); MPC wetness (darken ×0.55, roughness → 0.25) and dust tint; coherent variation comes from the procedural weightmaps (02), not from random per-pixel noise. Shared-wrap samplers (SM5 desktop; mobile sampler budget not addressed).

Weightmaps are generated per vertex (1 m) — fine enough for coherent patches and the dust strip, deliberately NOT used as the grass exclusion mask (04).

Compile stats (default permutation, editor): PS 255, VS 134, 5 samples. Per-component cost depends on the layers painted on that component (UE strips unused layers); not profiled per component. RVT was not introduced (no measurement to justify it).

Limitations: no displacement/height-blend between layers (weight blend only); disturbed-roadside-soil and wet-ground are expressed by dust/soil layers and the MPC rather than separate texture sets; no puddle placement from real low points.
