# 30 · V5 completion gate — evidence (approved plan of 2026-11-26)

Scope approved by the user: Phase 1 Shipping pipeline integration · Phase 2 V5 HLOD independence · Phase 3 runtime integration.
Engine stays 5.3.2. Labels: **VERIFIED** (measured here), **INFERRED**, **UNVERIFIED**. Evidence root: `D:/uegame/amityhorror_build/`.

## Phase 1 — Shipping pipeline

### 1.1 Rollback checkpoint (VERIFIED)
`Checkpoints/20261126_pre_shipping_split/`: previous Sukhna Shipping release (34 files), the project's `Saved/Cooked/Windows` (11,511 files),
the previous Shipping binaries and `build_windows_sukhna_shipping.ps1.orig` — 11,551 files, 4.74 GB. Rollback = copy back.
The previous release folder `Sukhna_Shipping/` was not modified; all new builds went to `ShippingPipeline/<tag>`.

### 1.2 Split pipeline (VERIFIED)
`WorldCompiler/build_windows_sukhna_shipping.ps1` — steps `compile, cook, canonicalize, stage, post`, selectable with `-Steps`; optional
`-CreateRelease <v>` / `-BasedOnRelease <v>` (`-createreleaseversion(root)`, `-generatepatch -basedonreleaseversion(root)`), `-NoIoStore`.
Release configuration unchanged: Shipping, `-pak -iostore -compressed -package -archive -nodebuginfo -prereqs`, `-noxgeshadercompile`,
RAM-safe compile. Stage runs the canonicalizer again as a guard (must report `unchanged`). Every run writes
`ShippingEvidence/<tag>/` (logs, canonicalize reports, cooked + package snapshots).

### 1.3 Shader archive tool hardening (VERIFIED)
`ows_arch/shader_archive_tool.py` (`verify`, `canonicalize`, `diff`):
- refuses unless engine `Build.version` = 5.3.2, archive version = 2, file name `ShaderArchive-<lib>-<fmt>-<fmt>` with fmt ∈ {PCD3D_SM5, PCD3D_SM6};
- strict parse (bounds, contiguous offsets, index/preload ranges, unique hashes, every shader referenced — the IoStore converter `check`s this);
- **format proof per file**: re-laying out in the original order must reproduce the original bytes exactly (passes on all 8 archives of the
  existing Sukhna cook and all demo cooks);
- after rewrite: identical shadermap hash set, shader hash set, code bytes/size/uncompressed size/frequency per shader, ordered shadermap members,
  index count, preload ranges covering exactly each shadermap's shaders, asset-info (`ShaderAssetInfo-*.assetinfo.json`, v2) references all
  resolvable, idempotent; Content and `Metadata/ShaderLibrarySource` copies must match before and after.
- refusal tests (file left untouched, non-zero exit): version 3 → refused; truncated → refused; `SF_VULKAN_SM5` → refused;
  asset-info hash missing from the archive → refused; Content/Metadata copies differ → refused; engine not 5.3.2 → refused.
- Runtime lookups are by hash (`FSerializedShaderArchive::FindShaderMap/FindShader` hash tables), so no package references an index.

### 1.4 Repeated identical Shipping cooks (VERIFIED)
R1 (`compile,cook,canonicalize,stage,post`, Sukhna Realism + Stab + EOW_Lab, `-CreateRelease R1`) and R1b (same, no changes in between):
| Compared | Changed | Explanation |
|---|---|---|
| cooked files (11,698) | 2: `Metadata/CookMetadata.ucookmeta`, `Metadata/CookedIniVersion.txt` | cook-session metadata; not staged/shipped |
| packaged files (70) | 2: `Manifest_UFSFiles_Win64.txt`, `Manifest_NonUFSFiles_Win64.txt` | staging manifests; paths identical (13,216 + 53), only timestamps differ; not read by the game |
| **IoStore containers** `amityhorror-Windows.ucas/.utoc/.pak`, `global.ucas/.utoc` | **0** | byte-identical |
Zero unexplained changes. IoStore: the UE 5.3 IoStore shader-archive conversion keeps the input order ("by index for determinism",
`FIoStoreShaderCodeArchive::CreateIoStoreShaderCodeArchiveHeader`), so canonical input gives byte-identical containers (VERIFIED by R1 = R1b).

### 1.5 Shipping executable launch (VERIFIED)
Baseline release **B1** (R1 + lab vehicle-spawn fix, `-CreateRelease B1`) copied to `Installed/B1_pristine` (never modified afterwards).
Shipping exe started with `-TricityStartMap=/Game/Tricity_UT/OWS_Phase3A/Maps/EOW_Lab`: car spawns beside the PG, player on foot with
"[E] Drive", PG exterior/interior/mission light render, 70–80 FPS Epic (RTX 4060), working set ≈ 1.0–1.2 GB
(`ShippingEvidence/runtime/B1_menu_t12.png`, `B1_lab_t10/t25.png`, `*_memory.csv`). Walking into the PG through the gate/door into a
furnished bedroom works. Found: top-right HUD overlap (perf overlay + TricityUI telemetry strip) — fixed in code, see Phase 3.

### 1.6 Patch installation onto an untouched baseline (VERIFIED build + install; runtime partly)
`ows_arch/run_patch_test.ps1`, 2026-11-26: interior lighting package v2 (interior-only) → Shipping pipeline with
`-generatepatch -basedonreleaseversion=B1` (IoStore, as the release):
| Item | Result |
|---|---|
| cooked files changed vs B1 | `L_INT_749b7532.umap/.uexp`, `AssetRegistry.bin` (+ cook metadata, not shipped) — exactly the predicted set; shader archives unchanged |
| **actual UAT patch containers** | `amityhorror-Windows_0_P.pak` 185,268 B · `_0_P.ucas` 163,856 B · `_0_P.utoc` 469 B = **349,593 B** |
| installation | the three `_P` files copied into `Installed/B1_plus_P2` (a copy of `B1_pristine`); `B1_pristine` snapshot before/after: 0 of 70 files changed |
| runtime | patched Shipping exe starts, loads EOW_Lab, both interior streamers load at 12 m, first view captured (`runtime/P2_tests/views/shots`); **the process ended during the second view** without completing the run — cause under investigation (same spec on unpatched B1 queued; Shipping has no log) |
| runtime effect | same bedroom camera mean luma 113.2 (B1) → 154.2 (patched); reruns complete all 5 views (run 1's early exit not reproduced) |
| rollback | `_P` files removed → install byte-identical to pristine (0/70) and luma back to 113.2 — VERIFIED |
Shipped raw changed bytes: `AssetRegistry.bin` 1,424,808 + level 13,487 = 1,438,295 B uncompressed; the patch containers compress this
to 349,593 B. The asset registry (whole-project file) dominates every content patch — raw changed-file sizes of the level alone
(13 KB) are not the downloadable size.

## Phase 2 — V5 HLOD independence
### Run 1 (2026-11-26, evidence `V5_HLOD/run1`, `ShippingEvidence/V5_run1`) — VERIFIED findings
Lab `EOW_HLODLab_WP`: PG + 29 existing neighbours (no rebuild), 57 road + 20 ground tiles, ±150 m, RoadLab 128 m grid pair,
HLOD package v1 (L1 MeshApproximate 64 m → parent L2 MeshApproximate 256 m); 41 HLOD actors (incl. the convert commandlet's
default Instanced/Merged layers for actors without a layer).
| Step | Our L1 rebuilt | Our L2 rebuilt | default-layer HLODs rewritten |
|---|---|---|---|
| s1 furniture / s2 lighting / s3 mission | 0 | 0 | 34 |
| s4 PG colour / s5 PG silhouette | 1 (PG cluster) | 1 (parent) | 34 |
| s6 HLOD-only (L2 → MeshSimplify) | 0 | all L2 | 34 |
| s7 one neighbour's colour | 1 (its cluster) | 1 | 34 |
→ **Building HLOD independence VERIFIED at HLOD-actor level**: interior/mission changes rebuild no building cluster; an exterior
change rebuilds exactly its own L1 cluster and the L2 parent (source-verified hash skip confirmed in practice).
Defects found in the method, fixed for run 2: (1) ground/road tiles in the default HLOD layers are rewritten on every build (noise:
~17 MB cooked changes even for interior edits) → excluded from HLOD in the lab (roads are Antigravity-owned with their own policy);
(2) `-createreleaseversion` combined with `-generatepatch` in one stage produced release metadata that made every later patch ≈ 379 MB
→ each step now stages a patch against the previous **full** release, then a separate full release. s1's valid patch vs H0: 3.98 MB
(dominated by the default-layer HLOD noise).
### Run 2 — in progress
Source-verified facts (UE 5.3.2): HLOD rebuild unit = one HLOD actor (per layer × cell); `FWorldPartitionHLODUtilities::BuildHLOD`
computes a CRC of the HLOD layer, min visible distance, ISM class and every source component (transform/settings, static mesh, materials,
used textures, `UHLODBuilder::ComputeHLODHash`) and skips the build when it equals the stored `HLODHash` ("doesn't need to be rebuilt");
`-RebuildHLODs` forces. Commandlet: `-run=WorldPartitionBuilderCommandlet -Builder=WorldPartitionHLODsBuilder` with `-SetupHLODs`,
`-BuildHLODs`, `-BuildHLODLayer=`, `-BuildSingleHLOD=`.

## Phase 3 — Runtime integration — *in progress*
- Lab vehicle spawn (VERIFIED fixed): start found by box-overlap probing outward from the door (`build_eow_lab`), 4 m out; Shipping run shows the car.
- HUD overlap (code fixed, not yet built): `AmityPerfBenchmark` overlay moved below the TricityUI telemetry strip.
