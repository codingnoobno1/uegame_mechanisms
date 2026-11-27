# 00 — M3.5 Executive Plan: Tricity Highway Corridor V4 (planning only)

Date 2026-11-27 · status **awaiting approval** · nothing implemented, no builds/tests run in this phase.
Labels: VERIFIED (source/data checked) · CLAIM (earlier report) · INFERRED · UNVERIFIED.

## 1. What exists (detail: 01)
- VERIFIED corridor (M3.1–M3.3): 881 classified roads, 1,495 active edges, 565 visual / 548 collision chunks, 165 bridges, 61,468 RefKit-rule HISM props, 8,341 decals, edge-level nav graph (3,055 edges), single EPSG:32643 origin at Amity 82A, 4 WP grids, packaged M35/FreeRoam builds.
- VERIFIED RefKit (M3.4): 4 kits with real OSM ids, but **lab geometry is synthetic** (250 m sine bays); corridor uses RefKit **only for props**. Lab FPS 262–293 is real but not representative (≤183 draw calls).
- Design docs RoadArchitecture 00–25 + registries; sector grammar and signals are **data/schema only**.
- EXP01: measured predictive sector streaming, baked distant stages, asset importer (157 Exchange assets).

## 2. What EXP01 skipped
Factory-built sector roads (used raster rectangles), junction record for the entrance (hand ramp over the kerb), lane/nav connection, IRC-based markings, kerb returns, separate sector road unit (Level Instance).

## 3. Why road quality is poor (root causes)
1. v3 marking emitter: one universal 3.0/4.5 m × 0.12 m rhythm, no symbols/zebra/arrows/channelisation/yellow/double lines.
2. Flat surfaces: configured 2 % crossfall never implemented; single 7 cm mountable kerb everywhere; no gutters.
3. World-aligned UVs → diagonal grain/kerb stripes on rotated roads.
4. Placeholder roadside: bollard/bush/low-poly palm dominated props; grey OBB box buildings beside the road.
5. Better RefKit grammar never propagated to real geometry.

## 4. Reuse vs improve (matrix in 01)
Reuse: geography (OSM, classifier, DEM grading, bridges, junction trims), chunking + 4 streams, collision, chainage prop rules, nav export, EXP01 streaming/anchors/importer, Exchange assets.
Improve/replace: marking engine, cross-section sweep (camber/gutter/kerb catalogue), chainage UVs, transitions, junction records, environment grammar, HLOD, lane graph shipping.

## 5. Highway Corridor Factory V4 (docs 04–08)
Three independently versioned systems: **Geography registry → Profile (cross-section, kerbs, camber, marking rules, collision/nav/LOD policy) → Appearance + Environment grammar.** One engine = v3 geometry sweep + RefKit appearance/prop rules; transitions by C1 Hermite tapers; markings as swept mesh ribbons + symbol/wear decals with a dedicated paint material; deterministic per-segment variation.

## 6. First production pilot (13)
Purv Marg × Tribune Chowk, ~1 km, in the EXP01 frame: carriageway, median, roundabout, sector entrance (EXP01), context buildings, GPS route.

## 7. Sector connectivity (09)
Sector Connection contract (lanes, Z, cross-slope, ownership of the seam, nav link, anchor). Sector roads + buildings authored as **one Level Instance per sector**, runtime residency via EXP01 anchor + data layers; corridor owns junction patches.

## 8. 400 km² scalability (10–11)
Near/mid/far/skyline layers, WP grids + HLOD (currently unused), predictive loading with route look-ahead, baked 3D proxies (no photo walls as substitutes), budgets in 14.

## 9. Roadmap + gates (17)
M3.6 slice → M3.7 pilot → M3.8 junction/entrance → M3.9 sector LI → M3.10 corridor → M4.x regions; each behind an explicit approval gate.

## Blocking open items before M3.6
- IRC:35-2015 dimension tables (scanned PDF; needs OCR/manual reading).
- Reference catalog grade ≥ B for Purv Marg + Tribune Chowk (licensable photos: Mapillary/own; Street View study-only).
- ~~Decision on tracking `Source/` C++ in git.~~ Resolved in M3.6: already tracked as `source/` (case-insensitive whitelist).
- OSM quality audit of Tribune Chowk.
