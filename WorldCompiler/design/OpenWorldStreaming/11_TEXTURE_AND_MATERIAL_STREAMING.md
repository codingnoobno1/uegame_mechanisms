# 11 · Texture and material streaming

## 1. Audit (VERIFIED, filesystem + config)
- `Content/`: 12,123 assets, 82.31 GB. 3,544 `T_*` texture assets total 51.43 GB.
- **Largest packs:** Megascans 41.4 GB (610 T_*), EuropeanBeech 7.4, Scene_RoadsideConstruction 4.8, Megascans_4K 3.9, TMBackyardPack2 3.3, STF 3.2, AutomotiveBridgeScene 2.1.
- Useful Megascans surfaces already present: Concrete_Pavement ×2, Curated_Stone_Facade, Old_Ceramic_Tiles, Patterned_Marble_Tiles ×3, Slate_Floor_Tiles, Travertino_Giallo_Marble, Wooden_Floor ×3, plus road decals (lines, asphalt patch).
- **Tricity buildings use no textures** (constant-colour MIs).
- **Texture pool:** Windows 3,584 / Medium 3,072 / High 3,584 / Cinematic 4,608 / Android_Low 512 MB, on an **8 GB RTX 4060**.
- **Licences:** Megascans and Marketplace packs fall under Fab/Epic content terms for UE use. Per-asset verification is still needed before shipping.

## 2. Strategy (PROPOSED)
- **Source priority:** existing assets → Megascans in project → licensed free packs → custom.
- **Shared masters:**
  - `M_Facade_Master`: trim-sheet UVs, palette parameters, window emissive mask, optional dithered LOD.
  - `M_Facade_Far`: no normal map, baked windows and balconies, 1–2 samplers. Used from LOD2 and in HLOD.
  - `M_Construction_Master`.
- **Variation** comes from MI parameters fed by `architectural_allocation_plan.json` (palette family and variant). **No unique 4K per building.**
- **Resolution classes (benchmark, not mandate):** landmark hero 4K (≤ 6 sets), common facade trim 2K, props 1K, HLOD L0 atlas 1K/cell, L1 512, Android ≤ 512 via texture-group LOD bias.
- **SVT** is assessed separately: Runtime Virtual Textures for landscape/road blending only after measuring memory and visuals. It is not used for buildings in Phase 3.

## 3. Measurements before adopting
- `stat streaming`: over-budget MB on routes R1–R3.
- `r.Streaming.PoolSize` sweep 2,048 / 3,072 / 3,584 while Lumen and VSM run.
- `memreport -full` texture section.
- Required Texture Resolution view mode on facades.

The budget file is `registries/texture_budget_plan.json`.
