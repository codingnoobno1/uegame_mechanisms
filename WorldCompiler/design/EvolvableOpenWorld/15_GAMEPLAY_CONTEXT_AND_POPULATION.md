# 15 · Gameplay context, population and time-dependent states (W16, W17)

## Context profiles (residency multipliers on the doc 14 defaults; no geometry is rebuilt on activation)
| Context | Exteriors | Interiors | Foliage | Population | Notes |
|---|---|---|---|---|---|
| high-speed driving | look-ahead ×1.5 forward, ×0.5 sideways | none | ×0.7 | traffic only | collision readiness priority |
| walking | default | prefetch on door approach | ×1.0 | pedestrians | |
| residential exploration | default | floors of the current building | ×1.0 | residents near player | |
| shopping | default | shop interiors in street | ×1.0 | shopkeepers | |
| office mission | default | mission zones only (e.g. HQ lobby + 2 floors) | ×1.0 | mission NPCs | Data Layer `Activated` |
| horror mission | reduced exterior range around site | mission interior | reduced | scripted | lighting profile swap |
| multiplayer | per-player sources (server: doc 16/20) | only occupied | — | server-budgeted | |
| cinematic | temporary higher LOD bias in shot volume | as scripted | as scripted | scripted | time-boxed |
| night exploration | default | lit-window states only (no geometry) | ×1.0 | fewer pedestrians | |
| forest exploration | n/a | n/a | ×1.3 detail, canopy HLOD beyond | wildlife | TerrainGrid priority |
Mission priority applies **only inside the mission's declared scope** (zones, cells), never region-wide.

## Population (independent of rendering)
| Tier | Representation | Simulated where |
|---|---|---|
| abstract residents / employees | counts per building from `PopulationProfile` (class + time of day) | everywhere, as numbers |
| nearby pedestrians | spawned actors | Activated cells, budget |
| interactive residents / shopkeepers | persistent identities (`<building_id>/NPC<nn>`) | when their building/room is loaded |
| mission characters | mission layer | mission scope |
| traffic | road graph spawns | TerrainGrid Activated cells |
Inputs: time of day, building class, population profile, shop operating state, office activity, weather, mission state. Identities persist across
streaming because they live in the world-state service by ID, not in level actors.

## Lightweight building states (no regeneration)
| State | Implementation |
|---|---|
| windows lit | per-instance custom data / material parameter on the facade (LOD0–3 and atlas emissive mask), keyed by aperture `light_state_key` |
| curtains open/closed | interior actor state (loaded) or parallax variant (not loaded) |
| shop shutters | shutter mesh visibility / animation on `…_Site` or exterior sub-mesh |
| doors | interactable state by aperture ID |
| signs | emissive parameter |
| occupancy | population profile count |
| construction status | stage index → different B7 asset version (already modelled as stages 0–9) |
Switching a PG's lights changes parameters only — never the PG's assets.
