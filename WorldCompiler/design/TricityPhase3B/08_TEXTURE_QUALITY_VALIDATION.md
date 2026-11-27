# 08 — Texture Quality Validation & Automated QA (`22 / 22 PASS`)

- **Registry:** [`texture_validation_results.json`](file:///D:/uegame/amityhorror/WorldCompiler/design/TricityPhase3B/texture_validation_results.json) & [`generated_texture_manifest.json`](file:///D:/uegame/amityhorror/WorldCompiler/design/TricityPhase3B/generated_texture_manifest.json)
- **Processor & QA Engine:** [`pbr_processor.py`](file:///D:/uegame/amityhorror/WorldCompiler/AssetPipeline/Scripts/pbr_processor.py) (`v1.0.1`, SHA-256 + provenance-keyed incremental cache)
- **Visual Contact Sheet:** [`contact_sheet_batch1.png`](file:///D:/uegame/amityhorror/WorldCompiler/AssetPipeline/Previews/contact_sheet_batch1.png)
- **Per-Material 8-Panel QA Sheets:** `WorldCompiler/AssetPipeline/Previews/<material_id>_qa_sheet.png` (`22` sheets)

## 1. Automated Gate Thresholds & Physical Constraints

| Check | Automated Gate | Result (`Batch 1`) |
|---|---|---|
| Toroidal Border Seam RMS (`LR` & `TB`, seamless materials) | `<= 0.055` normalized RGB | **`20 / 20` PASS** (`max = 0.0474`) |
| Low-Frequency Illumination Gradient (baked lighting drift) | `<= 0.140` normalized luminance | **`20 / 20` PASS** (`max = 0.0047`) |
| Detail Preservation (anti-collapse check) | `std >= 0.012` | **`22 / 22` PASS** (`0.0176 .. 0.3523`) |
| DirectX Tangent Normal Unit-Length Error | `<= 0.020` | **`22 / 22` PASS** (`0.00000` max error) |
| Dielectric Enforcement (`Metallic == 0.0` on non-metals) | Exact `0.00` on all 18 dielectrics + 2 sheets | **`20 / 20` dielectrics verified**, `2 / 2` metals bounded (`0.72`, `0.78`) |
| Perceptual Duplicate Check (`64-bit dHash`) | Unique per material family | **`22 / 22` distinct hashes** |

## 2. Provenance Transparency (AI 503 Block vs Procedural Batch 1)

- All `34` curated prompts (`12` Type A concept plates, `20` Type B seamless PBR, `2` Type C trim/signage sheets) were authored in [`image_generation_queue.json`](file:///D:/uegame/amityhorror/WorldCompiler/design/TricityPhase3B/image_generation_queue.json).
- Live dispatch across `5` parallel `image-generator` workers (`26` prompts) returned **`HTTP 503 UNAVAILABLE (MODEL_CAPACITY_EXHAUSTED: gemini-3.1-flash-image)`**. Per Milestone 3, capacity errors were **not** retried in a loop and **never** mislabeled as AI-generated.
- All `20` Batch-1 seamless textures and `2` Batch-1 Type C orthographic sheets were synthesized deterministically by [`synthesize_procedural_pbr_batch1.py`](file:///D:/uegame/amityhorror/WorldCompiler/AssetPipeline/Scripts/synthesize_procedural_pbr_batch1.py) and explicitly tagged **`PROCEDURAL_PBR_SYNTHESIS_V1`** / **`PROCEDURAL_VECTOR_SHEET_V1`** with **`DERIVED_ESTIMATED_PBR_CHANNELS`** in both JSON manifests and Panel 8 of every QA preview sheet.
- When `gemini-3.1-flash-image` capacity recovers (or when real photographic/AI textures are dropped into `WorldCompiler/AssetPipeline/Incoming/`), `pbr_processor.py --watch` replaces any material 1-for-1 without changing UE material instance paths.

## 3. Real Automated Rejection & Remediation Proof

During the first Batch 1 QA run, `pbr_processor.py` automatically **REJECTED** `2 / 22` materials for exceeding the `0.055` border seam threshold:
1. **`pave_concrete_slabs`:** Initial seam RMS `0.090` — expansion groove landed on pixel column/row `0` opposite flat concrete at `2047`. Fixed via half-step periodic phase shift (`+step / 2`) → re-tested at **`LR 0.0088 / TB 0.0095` (PASS)**.
2. **`pave_kerb_chandigarh_bw`:** Initial seam RMS `0.235` — black/white municipal stripe boundary landed on pixel `0` opposite white paint at `2047`. Fixed via `1/8`-period phase alignment (`+sz / 8`) → re-tested at **`LR 0.0056 / TB 0.0062` (PASS)**.

On the re-run, `pbr_processor.py` automatically skipped all `20` unchanged passing materials (`[SKIP-UNCHANGED]`) and reprocessed only the `2` remediated assets, verifying incremental SHA-256 skip-unchanged execution end-to-end.

## 4. Complete Batch 1 Validation Table (`22 / 22 PASS`)

| Material ID | Category | Seam LR (After) | Seam TB (After) | Illum Grad (After) | Detail Std | Roughness Mean `[Min..Max]` | AO Mean | Metal Max | Verdict |
|---|---|---:|---:|---:|---:|---|---:|---:|:---:|
| `ext_plaster_cream` | `5.4_Plaster_Exteriors` | `0.0044` | `0.0028` | `0.0008` | `0.0612` | `0.851` `[0.80..0.94]` | `0.914` | `0.00` | **PASS** |
| `ext_plaster_white_painted` | `5.4_Plaster_Exteriors` | `0.0044` | `0.0040` | `0.0013` | `0.0176` | `0.830` `[0.76..0.92]` | `0.896` | `0.00` | **PASS** |
| `ext_plaster_weathered_beige` | `5.4_Plaster_Exteriors` | `0.0076` | `0.0041` | `0.0046` | `0.0776` | `0.886` `[0.84..0.98]` | `0.934` | `0.00` | **PASS** |
| `brick_punjabi_red` | `5.5_Brick_Construction` | `0.0326` | `0.0474` | `0.0011` | `0.1864` | `0.911` `[0.82..0.97]` | `0.895` | `0.00` | **PASS** |
| `brick_rcc_raw_concrete` | `5.5_Brick_Construction` | `0.0416` | `0.0415` | `0.0019` | `0.0349` | `0.823` `[0.78..0.94]` | `0.936` | `0.00` | **PASS** |
| `road_asphalt_weathered_grey` | `5.1_Roads` | `0.0215` | `0.0195` | `0.0005` | `0.0348` | `0.834` `[0.73..0.90]` | `0.913` | `0.00` | **PASS** |
| `road_asphalt_patched_urban` | `5.1_Roads` | `0.0232` | `0.0202` | `0.0025` | `0.0446` | `0.861` `[0.75..0.94]` | `0.924` | `0.00` | **PASS** |
| `pave_concrete_slabs` | `5.2_Pavements_Stone` | `0.0088` | `0.0095` | `0.0006` | `0.0732` | `0.789` `[0.76..0.92]` | `0.951` | `0.00` | **PASS** |
| `pave_kerb_chandigarh_bw` | `5.2_Pavements_Stone` | `0.0056` | `0.0062` | `0.0020` | `0.3523` | `0.847` `[0.78..0.94]` | `0.914` | `0.00` | **PASS** |
| `pave_sukhna_cobblestone` | `5.2_Pavements_Stone` | `0.0076` | `0.0086` | `0.0047` | `0.0443` | `0.796` `[0.71..0.90]` | `0.928` | `0.00` | **PASS** |
| `terr_green_lawn` | `5.3_Natural_Terrain` | `0.0153` | `0.0146` | `0.0010` | `0.1280` | `0.879` `[0.82..0.98]` | `0.909` | `0.00` | **PASS** |
| `terr_dry_punjabi_grass` | `5.3_Natural_Terrain` | `0.0140` | `0.0141` | `0.0019` | `0.1042` | `0.927` `[0.87..0.99]` | `0.881` | `0.00` | **PASS** |
| `terr_shivalik_forest_floor` | `5.3_Natural_Terrain` | `0.0084` | `0.0094` | `0.0026` | `0.0750` | `0.931` `[0.86..0.99]` | `0.939` | `0.00` | **PASS** |
| `terr_construction_dirt` | `5.3_Natural_Terrain` | `0.0097` | `0.0099` | `0.0007` | `0.0898` | `0.931` `[0.88..0.99]` | `0.912` | `0.00` | **PASS** |
| `mat_metal_painted_gate` | `5.6_Wood_Metals` | `0.0074` | `0.0075` | `0.0005` | `0.0282` | `0.513` `[0.42..0.62]` | `0.887` | `0.72` | **PASS** |
| `mat_metal_corrugated_shutter` | `5.6_Wood_Metals` | `0.0039` | `0.0368` | `0.0013` | `0.0716` | `0.516` `[0.45..0.68]` | `0.931` | `0.78` | **PASS** |
| `veg_tree_bark_indian` | `5.10_Vegetation` | `0.0142` | `0.0107` | `0.0020` | `0.0683` | `0.915` `[0.84..0.99]` | `0.928` | `0.00` | **PASS** |
| `veg_organic_hedge_foliage` | `5.10_Vegetation` | `0.0190` | `0.0136` | `0.0038` | `0.0946` | `0.718` `[0.63..0.82]` | `0.901` | `0.00` | **PASS** |
| `roof_waterproofed_concrete` | `5.7_Roofs_Rooftop` | `0.0115` | `0.0208` | `0.0020` | `0.0473` | `0.853` `[0.80..0.96]` | `0.916` | `0.00` | **PASS** |
| `water_lake_ripple_normal` | `5.8_Water_Shoreline` | `0.0180` | `0.0183` | `0.0005` | `0.1592` | `0.104` `[0.06..0.15]` | `0.943` | `0.00` | **PASS** |
| `sheet_01_mohali_shopfronts_signage` | `5.9_Shopfronts_Signage` | `0.0000` (sheet) | `0.0000` (sheet) | `0.1528` (sheet) | `0.2977` | `0.709` `[0.54..0.84]` | `0.940` | `0.00` | **PASS** |
| `sheet_02_indian_arch_elements` | `5.6_Wood_Metals` | `0.0000` (sheet) | `0.0000` (sheet) | `0.1189` (sheet) | `0.2123` | `0.722` `[0.54..0.84]` | `0.941` | `0.00` | **PASS** |

## 5. Direct Visual Inspection Summary

- Inspected [`contact_sheet_batch1.png`](file:///D:/uegame/amityhorror/WorldCompiler/AssetPipeline/Previews/contact_sheet_batch1.png), [`brick_punjabi_red_qa_sheet.png`](file:///D:/uegame/amityhorror/WorldCompiler/AssetPipeline/Previews/brick_punjabi_red_qa_sheet.png), [`pave_sukhna_cobblestone_qa_sheet.png`](file:///D:/uegame/amityhorror/WorldCompiler/AssetPipeline/Previews/pave_sukhna_cobblestone_qa_sheet.png), [`pave_kerb_chandigarh_bw_qa_sheet.png`](file:///D:/uegame/amityhorror/WorldCompiler/AssetPipeline/Previews/pave_kerb_chandigarh_bw_qa_sheet.png), and [`T_sheet_01_mohali_shopfronts_signage_D.png`](file:///D:/uegame/amityhorror/WorldCompiler/AssetPipeline/Approved/sheet_01_mohali_shopfronts_signage/T_sheet_01_mohali_shopfronts_signage_D.png).
- **Verified:** Crisp Indian kiln brick running-bond mortar relief (`3×3` tile shows zero visible border seam), rounded river-cobble normals on Sukhna bund, crisp non-seaming alternating Chandigarh B/W municipal kerbs, matte dielectric roughness across masonry/asphalt/soils (no wet-plastic specular sheen), and sharp fictional Punjabi/English commercial signage (`SHARMA GENERAL STORE`, `SECTOR 82A MEDICAL & CHEMIST`, `PUNJAB DAIRY & BAKERY`, `TRICITY HARDWARE & PAINTS`, `A1 CYCLE & AUTO REPAIR`, `MOHALI BOOK DEPOT & XEROX`) with zero garbled AI glyphs.
- **Approval State:** All `22` sets are promoted to `AssetPipeline/Approved/<id>/` with status **`APPROVED_OFFLINE_PENDING_UE_LAB`** (final in-engine lighting/distance sign-off occurs in `Tricity_MaterialLab` once `UNREAL_EXCLUSIVE.lock` is released).
