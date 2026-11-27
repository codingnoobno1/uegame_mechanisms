# EXP01 Asset Contract (v1.0.0)

Shared contract between **Antigravity** (makes images: facade textures, signboards, elevations, sector visuals)
and **Claude** (imports them into Unreal: geometry, materials, streaming, collision). Antigravity never writes
into Unreal `Content/`; Claude never generates the artwork. This file is the only interface.

Exchange root: `D:\uegame\TricityAssetExchange\` (outside Unreal Content)

| Folder | Who writes | What |
|---|---|---|
| `incoming/<batch_id>/` | Antigravity | image files of one batch |
| `manifests/<batch_id>.json` | Antigravity | one manifest per batch (schema below) |
| `schema/` | Claude | `exp01_asset_manifest.schema.json` (the rules) |
| `rejected/<batch_id>.txt` | Claude importer | why an asset failed validation |
| `imported_log/<batch_id>.json` | Claude importer | asset_id → Unreal asset path |

A batch is "ready" when its manifest exists. Write images first, manifest last.

## 1. Asset IDs
`<prefix>_<name>_v<NN>` — lowercase, digits, underscores. Example `fac_mkt_coaching_bay_v01`.
Prefixes: `fac` facade atlas, `mat` tileable material set, `sgn` signboard, `elv` building elevation,
`imp` impostor, `sky` skyline card, `tree` tree silhouette, `prop` prop reference.
IDs are unique across all batches. A changed image gets a new `vNN`, never overwrite the old one.

## 2. Files
- Name: `<asset_id>_<channel>.png` (PNG, 8-bit; `height` may be 16-bit).
- Size: power of two per side, 256–4096 (e.g. 1024×2048). Max 4096.
- Channels:
  - `basecolor` — sRGB, **no baked lighting, shadows or AO**, no sky reflections.
  - `normal` — DirectX convention (green down), linear.
  - `orm` — packed R=AO, G=Roughness, B=Metallic, linear.
  - `opacity` — only for signboards / cut-outs; or alpha in basecolor (say which in `notes`).
  - `emissive` — optional (lit signboards, shop interiors at night).
- Facade images are **orthographic, straight-on**, 0° pitch, unless `view_angle` says otherwise.

## 3. Content rules
- No roads, parked cars, people, poles or trees in front of facades (they block parallax and look fake when 3D).
- No real brand names/logos unless the user approved it; set `source.contains_real_brand`.
- Scale must be real: give `dimensions_m` (width × height of what the image shows). One floor ≈ 3.0–3.5 m.
- Consistent daylight-neutral color so near/mid/far versions match.

## 4. Manifest fields (per asset)
`asset_id`, `category`, `variant_ids`, `dimensions_m` {width, height, depth, tile_repeat_m},
`textures` {channel: path}, `resolution_px` [w, h], `atlas` {cols, rows, cell_meaning},
`view_angle` {type, yaw_deg, pitch_deg}, `material_channels`, `pivot` (bottom_center default),
`orientation` {up "+Z", facing "-Y"}, `source` {tool, prompt_ref, reference_images, license, contains_real_brand},
`intended_lod` [stage_a_far | stage_b_mid | stage_c_near], `notes`.
Full rules: `schema/exp01_asset_manifest.schema.json`. Example: `manifests/example_batch.json`.

## 5. Sector frontage variants (variant_ids)
`coaching_market`, `electronics_market` (EXP-01 builds these two first), `residential_plotted`,
`upscale_frontage`, `aged_commercial`, `roundabout_commercial`.

## 6. What the importer checks (rejects to `rejected/`)
Manifest valid against schema · files exist · sizes match `resolution_px` and are power of two ·
channel count fits (normal RGB, orm RGB, opacity single or alpha) · filename matches asset_id ·
asset_id not already imported · no missing required field.

## 7. What Claude does with them
Textures → `/Game/Tricity_UT/Shared/Exchange/<category>/<asset_id>/`, material instances of the shared
master materials, facade card meshes where needed. Never embedded in the EXP01 map.
Until assets arrive, Claude uses temporary materials — engineering does not wait for art.

Change log: v1.0.0 (2026-11-27) first version.
