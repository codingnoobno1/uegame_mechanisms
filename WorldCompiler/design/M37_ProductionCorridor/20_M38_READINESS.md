# 20 — M3.8 readiness

**Recommendation:** M3.8 can start after the user approves the M3.7 gate **and** the M3.7 game-session checks (perf + drives) have been run and reviewed. M3.8 itself has not been started.

## Ready (verified in M3.7)
| Capability | Evidence |
|---|---|
| Multi-window V4 corridor from real OSM geography with unique IDs, alias handling and IRC-correct section transitions | 11, 15 (0 duplicate lanes, 206 dashes exact) |
| Landscape Engine V2 with exact "never above paving" guarantee | 06 (0 penetrations in 7.6 M samples) |
| Data-driven vegetation grammar with exact exclusion and world-anchored determinism | 04, 15 (0 instances on paving, incremental locality) |
| Building context from real footprints with facade grammars | 09 |
| Sector connection interface records at every window end | 11, `sector_interfaces.json` |
| Generation manifest, dependency graph, rollback | `M37_GENERATION_MANIFEST.json` |

## Must decide / do first in M3.8
1. **Junction model** (still the largest gap): kerb returns, median noses/openings, splitter islands, roundabout circulatory geometry and markings (IRC stop/give-way/arrows/hatching already in the registry), lane connectivity across the node. First targets: the sector-road crossing (A-s 2621–2743) and Tribune Chowk — both have exact interface records.
2. **Game-session validation of M3.7** (needs the user's OK): perf views + 30/60/100 km/h drives with the prepared specs; act on the HISM component count if CPU-bound (cell 128 m).
3. **World Partition conversion** of the corridor: cells/data layers from the ownership units; HLOD for buildings and trees only (exclude ground/road tiles — V5 finding); V4 road chunk LODs.
4. **Real assets**: species trees, hedge kit, flowering shrubs, clean asphalt scan, streetlight photometry, user's site photos (requests filed).
5. **Night lighting in game**: verify the local exposure floor with the real environment director; decide whether a per-map exposure profile belongs in `TricityEnvironmentSubsystem` (C++, needs regression analysis).
6. Decide whether the shared HISM helper's forced-LOD fallback should be removed (affects other maps).

## Not to start without approval
Corridor-wide propagation beyond Purv Marg, regeneration of the 881-road network, any change to Tricity Master / FreeRoam / EXP01 / M3.6 maps, the C++ GeoWorld plugin rewrite.
