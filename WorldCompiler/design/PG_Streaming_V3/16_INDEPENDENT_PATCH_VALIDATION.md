# 16 · Independent patch validation

Package-level (raw changed cooked files, NOT downloadable sizes): interior-only 103,848 B · exterior-only 716,256 B · mission-only
110,086 B · identical re-cook 0 files (deterministic shader archives). Identical Shipping cooks R1 = R1b: IoStore containers byte-identical.

**Actual installed patch (VERIFIED 2026-11-26)** — interior lighting package v2 against Shipping release B1:
| Item | Value |
|---|---|
| cooked files changed | `L_INT_749b7532.umap` 5,251 B, `.uexp` 8,236 B, `AssetRegistry.bin` 1,424,808 B (+ not-shipped metadata) |
| shader archives | unchanged (canonical hashes identical) |
| UAT patch containers | `_0_P.pak` 185,268 · `_0_P.ucas` 163,856 · `_0_P.utoc` 469 → **349,593 B** |
| install | copied onto a copy of `Installed/B1_pristine`; pristine unchanged (0/70 files) |
| run | 3 patched runs: run 1 ended during view 2 (no log in Shipping); reruns complete all 5 views; unpatched B1 completes all 5 → intermittent, not reproduced, to keep watching |
| patch effect in game | same bedroom camera: mean luma 113.2 (B1) → **154.2** (B1+P2), warmer light; corridor 143 → 157 (already overexposed — profiles needed) — `runtime/B1_vs_P2_lighting.jpg` |
| rollback | `_P` files removed (kept in `P2/removed_patch_files`): install = pristine B1 (0/70 files differ); same camera luma back to **113.2** — VERIFIED |
Finding: the project-wide `AssetRegistry.bin` (1.4 MB raw) dominates small patches. Measured, not suppressed; a later optimisation
could chunk the asset registry per region chunk (doc 19 chunk plan) — not done.
Premium PG matrix (to run after the lab): interior finishing · furniture · lighting · exterior material · exterior geometry · mission ·
neighbourhood · HLOD — each with changed/unchanged sources (SHA-256), contract version, component versions, dependent rebuilds, cooked
diff, actual container sizes, shader archive change, HLOD clusters, install and rollback results.
