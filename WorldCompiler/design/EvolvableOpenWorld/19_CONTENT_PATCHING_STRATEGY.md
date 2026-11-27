# 19 · World patching and distribution (W21)

Schema: `contracts/patch_impact_schema.json`. Planning only — no packaging or patch generation is authorised in this phase.
Release distribution is **Antigravity-owned**; this document states the architecture's requirements on it.

## Tools available in the installed UE 5.3.2 (VERIFIED present)
| Tool | Evidence | Use |
|---|---|---|
| UAT `BuildCookRun` with release versions (`-createreleaseversion`, `-basedonreleaseversion`, `-generatepatch`) | used for the 2026-11-25 Shipping build (UAT present); patch flags are standard UAT options (UNVERIFIED in this project) | base release + patch paks |
| Asset Manager `PrimaryAssetLabel` with `Rules.ChunkId`, `Priority`, `bLabelAssetsInMyDirectory` | [ENG] `PrimaryAssetLabel.h`, `AssetManagerTypes.h` | chunk assignment |
| Pak + IoStore | used in the Sukhna Shipping build (`-pak -iostore`) | container format |
| BuildPatchTool | `Engine/Binaries/Win64/BuildPatchTool.exe` present | binary-diff distribution (launcher-style) |
| Incremental cook (`-iterate`) | UAT option (UNVERIFIED here) | faster dev cooks |

## Chunk plan (proposed)
| Chunk | Content | Why |
|---|---|---|
| 0 base | engine, core plugins, shared materials, furniture/architecture **kits**, UI | changes rarely |
| 10 + region | per region: terrain + roads (e.g. `mohali_82a`) | geographic updates |
| 20 + region | exteriors + HLOD of the region | architecture updates |
| 30 + region | interiors of the region | interior updates (most frequent) |
| 40 | missions (data layers / mission levels) | gameplay releases |
| 50 | R0/R1 global backdrop + skyline | rarely changes |
Never one pak per building. A day's building update lands in the region's exterior or interior chunk; the patch contains only changed packages.

## Keeping patches small
- **Stable package paths**: never rename an asset after release; moves create redirectors — fix up redirectors only in a major release.
- **Package fan-out**: interiors reference shared kit assets by path; a new chair in one PG changes only that interior's level package.
- **OFPA**: each placed actor is its own package in development; cooked WP output reorganises actors into cell packages, so a single
  building change can change a **cell package** in the cooked build (larger than the actor) — INFERRED, to be measured on the pilot.
- **Removed assets**: tracked in the release manifest; patch deletes them; save migration handles references (doc 20).
- **Release metadata**: keep every shipped release's `Releases/<version>` folder (AssetRegistry + pak order) — required by `-basedonreleaseversion`.

## Measured (upgrade demo, 2026-11-26 — doc 27)
- Per-building updates are small: interior-only 104 KB, exterior-only 717 KB, mission layer 110 KB (Oodle pak of exactly the changed cooked files).
- ~~Blocker: the shared shader archives change on every cook (≈ 54 MB)~~ — **fixed 2026-11-26** (see "Deterministic shader archives" below).
  Re-measured with the fix: identical re-cook changes **0 files**; patches are the raw changed files with nothing excluded —
  interior-only 103,848 B, exterior-only 716,256 B, mission 110,086 B.

## Deterministic shader archives (cook-noise fix, VERIFIED 2026-11-26)
- **Cause (VERIFIED):** two cooks of identical content produce archives with the same 106 shadermaps, the same 1,717 (SM5) / 1,990 (SM6)
  shaders and byte-identical code — only the **order** differs. UE 5.3 appends shadermaps as async shader jobs finish
  (`FEditorShaderCodeArchive`, `ShaderCodeLibrary.cpp`). The packaging setting `bDeterministicShaderCodeOrder` is read into
  `bNeedsDeterministicOrder` but never used for ordering in 5.3.2 (source checked) — enabling it does nothing. The Global archive was already stable.
- **Fix:** `WorldCompiler/ows_arch/shader_archive_tool.py canonicalize <cooked project dir>` rewrites every `ShaderArchive-*.ushaderbytecode`
  (Content + `Metadata/ShaderLibrarySource`) in a fixed order: shadermaps by hash, each shader at its first use, member order and code bytes
  unchanged, offsets + preload ranges recomputed like `FSerializedShaderArchive::Finalize`. The writer reproduces the engine's own files
  byte-for-byte when given the original order; it re-reads its output and refuses to replace a file whose content would change.
- **Evidence:** archives from cooks v1b/v2/v3/v4 → one canonical hash each (SM5 `6965982b…`, SM6 `14a4ea18…`); cooked lab build run with
  canonical archives: libraries load (1,990 shaders), PG exterior + interior render, 60 FPS, no errors, same warning kinds as the original
  (`ows_arch/runtime_check_shaders.ps1`, evidence `EOW_Demo/evidence/runtime_*.png|log`); full demo re-run → v1b noise 0 files.
- **Pipeline rule:** cook → `canonicalize` → hash / stage / pak. A single BuildCookRun that cooks and paks in one call (e.g. the Sukhna Shipping
  script) must be split into `-cook` then `-skipcook -stage -pak` for the step to run in between (not yet done for release scripts).
- **Remaining (not noise):** a genuine shader change (new/edited material) still ships the whole archive (~61 MB). Options, UNVERIFIED here:
  per-chunk shader libraries (chunk assignment via `PrimaryAssetLabel`), or a shader patch library built by
  `UnrealEditor-Cmd -run=ShaderCodeLibraryTools <old Metadata> <new Metadata> <out>` (commandlet present in 5.3.2, holds only new shadermaps).
- UE 5.3 UAT: `-CookOutputDir` is honoured by the cook but ignored by staging; release/patch builds must use the default cook folder on a
  dedicated build machine/checkout (never the developer's play folder).

## Compatibility flags per release
`network_compatible` (collision/entrances unchanged), `save_migration` (none/auto/recovery), `server_update_required`.
Cosmetic exterior updates may stay compatible with older clients only if explicitly flagged.
