# 08 · Interior streaming architecture

Observed today (VERIFIED 2026-11-26): `ATricityBuildingInterior` loads `L_INT_<id>` when the focus is within its load radius (observed
load at 4–22 m) and unloads beyond its unload radius (observed > 60 m). These are observations, not tuned optima.

## Lifecycle (to implement in `ATricityBuildingInterior`, C++)
`Unloaded → Requested → Loading → Ready → Occupied → EligibleForUnload → Unloaded`
- **Requested**: any profile's request radius entered (or teleport target / mission demand).
- **Ready**: level visible **and** structural collision present (B) — entrance unlocks only now (door leaf/blocking volume until Ready).
- **Occupied**: a player/relevant NPC is inside the `usable_boundary` volume, or an active mission holds the building. Never unloads.
- **EligibleForUnload**: outside the release radius for a hold time (hysteresis), not occupied, no mission hold.

## Profiles (data, per building class)
| Profile | Request radius | Release radius | Hold (s) | Notes |
|---|---|---|---|---|
| pedestrian | 25 m | 60 m | 10 | default |
| vehicle | speed-predicted look-ahead (5 s × speed, ≤ 120 m) | 90 m | 10 | pre-loads before the car stops |
| occupied | — | — | ∞ while occupied | |
| mission-critical | mission start | mission end + 30 s | — | |
| teleport | at teleport target before fade-in | normal | — | fade until Ready |
| multiplayer | per client, server holds union of client demands | | | server never unloads a building any client occupies |
Numbers are starting values to be measured (doc 15), not facts.

## Windows while unloaded
Exterior glazing uses `M_Arch_Glass` with an interior proxy (dim emissive + per-profile curtain tint / cubemap) so unloaded interiors
do not read as black holes; switches to clear glass when `Ready`. No interior geometry is loaded for this.
