# M3.7 Readiness report

**Recommendation:** M3.7 can start once you approve the gate. The factory core works and is proven on two real segments and three synthetic ones. Most open items concern art, junctions and streaming; the geometry core itself is in place.

## Ready (verified in M3.6)
| Capability | Evidence |
|---|---|
| Same compiler and profile generate any junction-free OSM one-way pair without manual mesh work | Himalaya Marg proof (`REUSABILITY_REPORT.json`) |
| Profile change regenerates geometry; road, lane and chunk IDs stay stable | Footpath 2.0→2.5 m and cross-fall 2.5→2.0 %: hash changed, IDs unchanged |
| Deterministic output | Content SHA identical across two runs for all 5 segments |
| Chunk seams, UV continuity, dash phase | 0.0 mm seam deviation, 0 UV jump, 0 phase breaks |
| IRC:35 marking registry | 33 markings, 3 application rules, user-supplied values cross-checked |
| Road-aligned UV material system with wear, dust, patches, age and MPC weather | `M_RoadV4_Surface` + 7 MIs, in-game captures |
| Splice into legacy v3 | Camber runoff + pinned ends: steps ≤ 5.2 mm, all 4 wheels in contact at 30/60/100 km/h |
| Unreal build from compiled data (lock-safe, isolated folders) | `build_m36_pilot_ue.py` (pilot + lab modes), about 75 s per map |

## Must decide or do first in M3.7
1. **Junction model.** Topology, plus how lanes, markings and kerb returns terminate at nodes. This is the largest missing piece (doc 07 of M3.5).
2. **Clean asphalt texture.** Replace `Fine_Road_vgdlejpew` (baked paint) for v4. Decide whether the v3 corridor gets the same fix before regeneration.
3. **Streaming.** Put v4 chunks into World Partition grids with HLOD. Build the LOD1/LOD2 rules already written in the profile.
4. **Mobile material permutation.** Get the surface shader under about 250 PS instructions for Android.
5. **Interface contract with legacy roads.** Formalise the runoff/pin/clip approach as a data contract, or schedule full regeneration so it becomes unnecessary.
6. **Site photos** (user-owned) for kerb paint, hedge, footpath and lamp. They lift the confidence C items.

## Not to start without approval
- Regenerating the 881 corridor roads or any change to `LV_Tricity_FreeRoam_Arcade` or Tricity Master.
- Any C++ change. M3.6 needed none. The streaming subsystem from EXP01 is tracked (`source/`), so it can be modified safely when needed.
