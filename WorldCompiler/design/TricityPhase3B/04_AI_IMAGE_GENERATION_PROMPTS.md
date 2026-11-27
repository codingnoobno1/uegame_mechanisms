# 04 — AI Image Generation Prompt Factory & Queue Status (Milestones 3 & 6)

- **Prompt Factory Script:** [`prompt_factory.py`](file:///D:/uegame/amityhorror/WorldCompiler/AssetPipeline/Scripts/prompt_factory.py)
- **Machine-Readable Queue:** [`image_generation_queue.json`](file:///D:/uegame/amityhorror/WorldCompiler/design/TricityPhase3B/image_generation_queue.json) (mirrored in `WorldCompiler/AssetPipeline/Prompts/image_generation_queue.json`)

## 1. Transparent Status of AI Image Generation (`gemini-3.1-flash-image`)

Per Milestone 3 rules (*"Do not falsely report that images were generated"*):
- Five parallel `image-generator` subagent batches covering **26 priority images** (`20` Type B seamless PBR sources, `4` hero Type A environmental concepts, `2` Type C architectural/signage sheets) were executed during Phase 3B P1.
- Every `generate_image` call returned **`HTTP 503 Service Unavailable (MODEL_CAPACITY_EXHAUSTED)`** (`"No capacity available for model gemini-3.1-flash-image on the server"`, error `2010`).
- **Zero AI images were fabricated or falsely logged.** All 34 queue entries (`12` Type A concepts, `20` Type B seamless PBR sources, `2` Type C sheets) are preserved with exact `ai_generation_status = "QUEUED_BLOCKED_503_MODEL_CAPACITY"` and full reproducible specifications (`material_id`, `category`, `intended_physical_size_m`, `target_resolution`, `seamless_required`, `lighting_restrictions`, `required_maps`, `regional_appearance`, `weathering_level`, `seed`, `output_filename`, `pbr_profile`, and `prompt`).
- **Immediate Production Unblock:** While AI server capacity is unavailable, all 20 Batch 1 seamless PBR base textures and 2 crisp vector-typography Type C sheets were synthesized cleanly via [`synthesize_procedural_pbr_batch1.py`](file:///D:/uegame/amityhorror/WorldCompiler/AssetPipeline/Scripts/synthesize_procedural_pbr_batch1.py) and explicitly tagged **`PROCEDURAL_PBR_SYNTHESIS_V1` / `PROCEDURAL_VECTOR_SHEET_V1`**. Whenever AI images become available, dropping any `<material_id>_base.png` into `WorldCompiler/AssetPipeline/Incoming/` triggers `pbr_processor.py --watch` to swap the base color and incrementally rebuild DirectX normals, ORM, and QA sheets 1-for-1.

## 2. Queue Breakdown (`34` Entries Total)

| Output Type | Queued Count | Active Fallback | Provenance Policy |
|---|---:|---|---|
| **Type A — Visual Concepts** | `12` | `0` (awaiting AI capacity) | Visual direction ONLY — never used as geographical ground truth |
| **Type B — Seamless PBR Base Sources** | `20` | `20` (`PROCEDURAL_PBR_SYNTHESIS_V1`, 2K/1K) | Strictly shadowless, toroidal seamless, calibrated physical scale (`1.0–3.0 m`) |
| **Type C — Orthographic Sheets** | `2` | `2` (`PROCEDURAL_VECTOR_SHEET_V1`, 2K) | Verified fictional Mohali typography & residential elements; strictly isolated from Claude's `1024×1024` `OWS_FacadeAtlas.png` |
