# 12 — Chandigarh Traffic Light and Sector Sign Factory (R11)

**Machine-Readable Schema:** [`traffic_signal_schema.json`](traffic_signal_schema.json)

---

## 1. Empirical Evidence & Placement Policy

Raw OSM mapping of traffic control in Tricity is sparse (`4` `highway=traffic_signals` nodes in Mohali 82A, `2` in Chandigarh Sukhna). Therefore, traffic signal placement uses a **two-tier deterministic rule**:
1. **Verified OSM Signal Nodes:** Every mapped `highway=traffic_signals` node generates a signalized junction (`JF03`/`JF05`).
2. **Functional Junction-Class Rule:** Signalization is also assigned to major `V2 × V2` (`RC04`) and `V2 × V3` (`RC04 × RC06`) non-roundabout 4-way junctions and selected high-volume Chandigarh chowks (mirroring Chandigarh's real ICCC/ATCS light points). Traffic lights are **NEVER** placed at arbitrary spline intervals.

---

## 2. Decoupled Traffic Signal Architecture (Zero Per-Bulb Ticking Actors)

```mermaid
flowchart LR
    CTRL["AJunctionTrafficController (1 per Signalized Junction, Server Authoritative)"]
    CTRL -->|"CustomPrimitiveData (AspectState + Countdown)"| VIS["Shared Modular Signal Meshes (Cantilever Pole + 3-Aspect Head + Ped Head + LED Timer)"]
    CTRL -->|"Query: IsLaneProceedAllowed(LaneId)"| TRF["ZoneGraph / Traffic & Pedestrian Simulation"]
    CTRL -->|"12-byte Event-Driven RepState (On Phase Change)"| NET["UTricityReplicationGraph (TricityNetwork)"]
```

- **Strict Separation of 8 Concerns:**
  1. **Visual Mesh:** Shared modular meshes (`RT_Signal_Pole_Cantilever_Modular`, `RT_Signal_Head_3Aspect_DynamicMI`, `RT_Pedestrian_Signal_Head`, `RT_Countdown_LED_Module`, `RT_Junction_Control_Cabinet`), upgrading the existing static `SM_Realism_TrafficSignal`.
  2. **Light Material State:** Single shared material reading **`CustomPrimitiveData`** float slots (`Slot 0 = AspectState [0:Red, 1:Amber, 2:Green, 3:NightFlash]`, `Slot 1 = CountdownSeconds [0..99]`) — **zero** unique `MID` allocations per bulb and **zero** per-bulb `Tick()` overhead!
  3. **Junction Controller:** One lightweight `AJunctionTrafficController` per signalized junction updates phase transitions via a single low-frequency `1 Hz` countdown timer (dormant outside `350 m` player relevance).
  4. **Signal Groups & Lane Association:** Each approach leg maps to a `SignalGroupId` referencing exact incoming `lane_id`s and `stop_line` chainage coordinates.
  5. **Pedestrian Phases:** Dedicated walk/don't-walk phases (`14–16 s`) synchronized with orthogonal vehicle red intervals and linked directly to pedestrian crossing graph edges (`R18`).
  6. **Countdown Displays:** Two-digit LED shader flipbook driven from `CustomPrimitiveData[1]`, replicating Chandigarh's signature digital countdown timers.
  7. **Network Replication:** Compact `12-byte` struct (`JunctionId: uint16`, `ActivePhaseIdx: uint8`, `PhaseStartServerSec: float`, `CyclePresetId: uint8`, `bNightFlash: bool`) replicated **only on phase change** through `UTricityReplicationGraph` (`TricityNetwork`) — zero per-frame RPCs!
  8. **Honest Timing Provenance:** All signal cycle durations (`32–42 s` green, `4 s` amber, `2–3 s` all-red, `23:00–05:00` flashing amber caution mode) are explicitly tagged **`FICTIONAL_GAME_CONFIGURATION`** (not claimed as official Chandigarh Traffic Police live ATCS plans).

---

## 3. Data-Driven Chandigarh Sector Direction Sign Factory

Chandigarh's emerald-green **IRC:67** rectangular direction boards are a signature visual landmark—but baking unique textures per sector would waste hundreds of megabytes of VRAM and block incremental updates.

- **3 Reusable Physical Frames (`RT_Sector_Board_Green_DataDriven`):**
  1. Overhead V2 / PR-7 Portal Gantry (`9.5 m` span, `5.5 m` clearance)
  2. Twin-Post V2 / V3 Advance Direction Board (`2.4 × 1.5 m`, `2.2 m` clear height per IRC:67)
  3. Single-Post Sector Entrance / Roundabout Exit Sign (`1.4 × 0.9 m`)
- **Graph-Derived Content (Zero Random Sector Numbers!):**
  - At compile time, for every approach leg entering a junction, the compiler inspects the **actual outgoing roads** (`Straight`, `Left`, `Right`) and resolves **real destination sector polygons / named Margs / landmarks** (`Sector 17`, `Sukhna Lake`, `Panchkula`, `Mohali Sector 82A`, `Airport Rd`) from `sector_grammar_registry.json` and `landmark_coordinate_registry.json`.
  - Sign text renders dynamically onto a lightweight shared `UTextureRenderTarget2D` atlas or `UTextRenderComponent` over the single reusable `MAT_Sign_RetroReflective_Green` (`#0E5A36`) substrate—so renaming a corridor or activating a new sector automatically updates every approaching direction board with zero manual texture work!
