# 14 · Independent patch validation

## What is already measured (VERIFIED, raw changed files — not downloadable patch sizes)
| Change (2026-11-26 demo) | Cooked files changed | Raw changed bytes / Oodle pak of those files |
|---|---|---|
| interior furniture | `L_INT_749b7532.umap/.uexp`, `AssetRegistry.bin` | 103,848 |
| exterior override (rooftop/AC/palette) | `SM_OWS_749b7532.uasset/.uexp/.ubulk`, `AssetRegistry.bin` | 716,256 |
| mission layer | `L_MIS_…`, `EOW_Lab.umap/.uexp`, `AssetRegistry.bin` | 110,086 |
| identical re-cook | 0 (after shader canonicalisation) | 0 |
Shipping R1 vs R1b (identical Shipping cooks, IoStore): containers byte-identical; only cook metadata + staging-manifest timestamps differ (doc 30 §1.4).

## Actual installed patch (pending — Unreal lock held by Antigravity at the time of writing)
`ows_arch/run_patch_test.ps1`: lighting package v2 → UAT `-generatepatch -basedonreleaseversion=B1` (IoStore) → copy only the `*_P`
containers onto a copy of the untouched `Installed/B1_pristine` → snapshot proves the pristine install unchanged → run the patched
Shipping exe with interior view captures. Rollback = delete the `_P` files (pristine copy is the rollback target).

## Test matrix for the premium PG (each row records all columns below)
Interior finishing · furniture · lighting · exterior material · exterior geometry · mission · neighbourhood · HLOD.
Columns: changed source assets (SHA-256) · unchanged source assets · contract version · component versions · dependent rebuilds ·
cooked package differences · **actual compressed patch container size** (UAT `_P.utoc/.ucas/.pak`) · shader archive change (yes/no,
canonical hash) · `AssetRegistry.bin` change · HLOD clusters rebuilt · patch installation result · rollback result.
Required libraries and the asset registry are never excluded; a shader archive that genuinely changes ships in the patch.
