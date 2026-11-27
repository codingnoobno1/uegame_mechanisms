# 18 — Traffic Simulation Architecture (R17)

**Machine-Readable Contract:** [`traffic_simulation_contract.json`](traffic_simulation_contract.json)  
**Verified Baseline:** Zero AI traffic system currently exists in `Source/` or `Plugins/`; player Chaos vehicle physics (`SportsCar_Pawn`), `UTricityVehicleInteractionComponent` (13-state RHD/LHD door/seat FSM), and `UTricityReplicationGraph` (`100 m` spatial grid) are all verified live.

---

## 1. Stock UE 5.3.2 Compatibility Audit (Verified Directly on Disk)

Direct inspection of `C:\Program Files\Epic Games\UE_5.3\Engine\Plugins\` confirms:
- ✅ **Installed in Stock UE 5.3.2:** `ZoneGraph`, `ZoneGraphAnnotations`, `MassEntity`, `MassGameplay`, `MassAI`, `MassCrowd`, `ChaosVehiclesPlugin`.
- ❌ **NOT Installed in Stock UE 5.3.2:** **`MassTraffic` is NOT an Engine plugin**—it exists solely inside Epic's standalone *City Sample* project (under City Sample content license, requiring custom porting/maintenance).
- **Architectural Decision:** Do **NOT** take a brittle hard dependency on *City Sample*'s external `MassTraffic` plugin. Instead, build a lean, server-compatible **`TricityTraffic` C++ module** combining:
  1. **Stock UE 5.3.2 `ZoneGraph`** populated directly from WorldCompiler's proven LHT **`lanes_3d.json`** (`1,413` lanes in 82A, `2,676` in Sukhna) & junction Bezier connectors (`R10`).
  2. **Stock UE 5.3.2 `MassEntity` (or lightweight C++ ECS pool)** driving distant/nearby kinematic agents along ZoneGraph lanes with zero heavy per-car Blueprint overhead.
  3. **Seamless Promotion to Existing Chaos `AWheeledVehiclePawn`** (already integrated with `UTricityNetworkedVehicleComponent` and `UTricityVehicleInteractionComponent`) whenever a player collides with, nears, shoots, or hijacks a traffic car!

---

## 2. Five-Tier Multi-LOD Traffic Simulation Model

| Tier | Distance From Player | Representation & Physics | CPU Cost Target | Network Authority |
|---|---|---|---|---|
| **T0 — Abstract Regional** | `600 – 2,000 m` | Edge density scalars on road graph (zero meshes, zero entities) | `< 0.05 ms` | Server macro schedule |
| **T1 — Distant Visual** | `200 – 600 m` | `HISM` low-poly Indian vehicle shells (hatchback, sedan, SUV, scooter, auto-rickshaw, truck, CTU bus) sliding smoothly along `lanes_3d` / `ZoneGraph` splines (emissive headlights/taillights at dusk/night) | `< 0.25 ms` for `250` vehicles | Deterministic client / coarse server seed |
| **T2 — Nearby Kinematic** | `40 – 200 m` | Kinematic vehicle agents with 4-wheel ground-normal raycast, wheel spin, turn-signal blinks, lane-change checks, spacing follower (IDM-style), and hard junction signal/give-way compliance | `< 0.60 ms` for `45` vehicles | Server replicated (`10–15 Hz` via `UTricityReplicationGraph`) |
| **T3 — Interactive Chaos** | `0 – 40 m` *(promoted on interaction/impact)* | Full `AWheeledVehiclePawn` + `UChaosWheeledVehicleMovementComponent` + `UTricityVehicleInteractionComponent` + wet traction hook (`TricityEnvironmentSubsystem`) | Capped at `6–10` active Chaos NPCs + player cars | Server authoritative (`25–30 Hz`) |
| **T4 — Mission / Hero** | Any | Mission-owned Chaos vehicles exempt from despawn culling | Mission budgeted | Server authoritative |

---

## 3. Contextual Traffic Density & Signal Integration

- **Class-Gated Density Multipliers** (ensuring residential V6 lanes NEVER experience highway traffic!):
  - `RC01 Expressway` (`1.00×`) · `RC03 Mohali PR-7` (`0.95×`) · `RC04 Chd V2` (`0.85×`) · `RC06 Chd V3` (`0.65×`) · `RC07 V4 Market` (`0.55×`, high parking turnover) · `RC09 V5 Collector` (`0.35×`) · `RC10 V6 Residential` (`0.12×`) · `RC11 Narrow Lane` (`0.04×`) · `RC15 Sukhna/V7` (`0.00×`, strictly zero motor traffic!).
- **Dynamic Multipliers:** Modulated cleanly by **Time of Day** (morning `08:30–10:30` & evening `17:30–20:00` peaks on V2/PR-7/IT City; quiet `01:00–05:00` night), **Region** (trucks/tempos boosted in Industrial Area `RC12`, CTU buses on V2/V3, scooters/motorcycles high in Mohali 82A PG zones), **Weather** (`ActiveMonsoonRain` and `WinterFog` lower speed by `25–35%` and switch headlights ON automatically), and **Missions**.
- **Signal & Roundabout Coupling:** Every T2/T3 agent approaching a stop-line queries `AJunctionTrafficController::IsLaneProceedAllowed(LaneId)` (`12_TRAFFIC_LIGHT_AND_SIGN_SYSTEM.md`), and at all `268` LHT roundabouts (`JF06`) yields cleanly to clockwise circulatory traffic approaching from the **right**!
- **Player Vehicle Preservation:** Player-owned cars and `TricityVehicleEnterExit` / `TricityVehicleInteraction` remain 100% untouched; any hijacked T2 traffic car seamlessly promotes in-place into a full Chaos vehicle before the door-open animation finishes.
