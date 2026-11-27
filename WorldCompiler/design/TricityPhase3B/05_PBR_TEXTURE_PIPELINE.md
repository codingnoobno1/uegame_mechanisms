# 05 — Offline PBR Texture Processing Pipeline (Milestones 4 & 7)

- **Pipeline Directory:** `WorldCompiler/AssetPipeline/` (`Inventory/`, `Prompts/`, `Incoming/`, `SourceImages/`, `GeneratedMaps/`, `Processed/`, `Atlases/`, `Previews/`, `Approved/`, `Rejected/`, `Registries/`, `Scripts/`, `Logs/`)
- **Processor Script:** [`pbr_processor.py`](file:///D:/uegame/amityhorror/WorldCompiler/AssetPipeline/Scripts/pbr_processor.py) (`v1.0.0`)
- **Automated Tests:** [`test_phase3b_pipeline.py`](file:///D:/uegame/amityhorror/WorldCompiler/tests/test_phase3b_pipeline.py) (`4/4 PASS`)

## 1. Processing Stages & Physical Material Guarantees

1. **Write-Stable Incoming Watcher (`--watch`):** Polls `AssetPipeline/Incoming/` and requires identical `(file_size, mtime)` across consecutive ticks (`size > 1024 B`) before moving into `SourceImages/` — prevents processing partially written files.
2. **Validation & Duplicate Detection:** Enforces power-of-2 target resolutions (`2048×2048` / `1024×1024`), SHA-256 input hashing, 64-bit perceptual `dHash` duplicate checks, and incremental `SKIP-UNCHANGED` execution keyed by `sha256(source + processor_version + pbr_profile + resolution)`.
3. **Illumination Flattening & Toroidal Seam Analysis:** Measures raw left↔right and top↔bottom RGB border RMS + quadrant lighting drift; applies high-pass directional-light flattening (skipped on high-contrast painted B&W kerbs) and structure-preserving toroidal cosine-diamond feathering when raw seam RMS exceeds `0.025`.
4. **Physically Calibrated Multi-Channel Derivation (`DERIVED_ESTIMATED`):**
   - Never blindly maps raw brightness to surface height (uses multi-scale band-pass relief, with `ignore_albedo_paint=True` on `pave_kerb_chandigarh_bw` so black/white paint never carves fake concrete trenches!).
   - **DirectX Tangent-Space Normal (`_N.png`):** Periodic `wrap` Sobel gradients with DirectX green convention (`G = -dZ/dy`) and unit-length verification (`max_err < 0.005`).
   - **Dielectric Enforcement:** Strictly `Metallic = 0.0` for all plaster, brick, concrete, asphalt, cobblestone, soil, grass, bark, foliage, and water surfaces; calibrated metallic (`0.72–0.78`) strictly for `mat_metal_painted_gate` and `mat_metal_corrugated_shutter`.
   - **Packed Linear ORM (`_ORM.png`):** `R = Ambient Occlusion`, `G = Roughness`, `B = Metallic`.
5. **Explicit Staging (`Processed/` → `Approved/` or `Rejected/`):** Unapproved textures never enter `Content/`. Automated QA rejects any texture exceeding `seam_rms > 0.055`, `illum_grad > 0.14`, `detail_std < 0.012`, `normal_err > 0.02`, or dielectric metallic violation.

## 2. Mandatory UE 5.3.2 Texture Import Color-Space Policy

| Channel Suffix | sRGB | UE 5.3 Compression | Flip Green | Notes |
|---|---|---|---|---|
| `_D.png` (Base Color) | **True** | `TC_Default` | N/A | Shared tiling / streamed mips |
| `_N.png` (Normal DX) | **False** | `TC_Normalmap` | **False** | DirectX tangent-space pre-baked |
| `_ORM.png` (Packed ORM) | **False** | `TC_Masks` | N/A | `R=AO`, `G=Roughness`, `B=Metallic` |
| `_H.png` (Height) | **False** | `TC_Grayscale` | N/A | Linear height reference |
