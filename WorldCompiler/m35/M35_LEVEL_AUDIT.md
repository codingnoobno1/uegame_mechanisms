# M35 Level Audit (Stage A, offline pass)

Source: package name tables + external-actor folders (no Unreal). Bounds, WorldFrame origin, collision and LOD detail are
marked `editor_probe_pending` and will be filled in by an editor probe. Nothing was deleted.

| Cat | Map | WP ext. actors | Landscape | Vehicle | Portal | Cooked now | Reason |
|---:|---|---:|:-:|:-:|:-:|:-:|---|
| 1 | `/Game/Tricity_UT/Simulation/Tricity_SukhnaLake_Realism` | 0 | Y |  |  |  | Sukhna destination environment (realism pass): reuse directly as destination content |
| 2 | `/Game/Tricity_UT/MasterWorld/Tricity_Master` | 3416 |  |  |  | Y | Geographical master greybox (Sector 82A); extract selected actors / spawn environment |
| 2 | `/Game/Tricity_UT/RoadLab/Maps/Tricity_RoadLab_252m_M30_LGS2_Src` | 0 | Y |  |  |  | Validated 252 m CollisionGrid + 504 m LGS2 proxy baseline: extract configuration/actors |
| 2 | `/Game/Tricity_UT/RoadLab/Maps/Tricity_RoadLab_252m_M30_LGS2_Src_WP` | 235 |  |  |  |  | Validated 252 m CollisionGrid + 504 m LGS2 proxy baseline: extract configuration/actors |
| 3 | `/Game/Tricity_UT/Buildings/PG/Maps/PG001_Interior` | 0 |  |  |  |  | Unclassified Tricity map: assets only until reviewed |
| 3 | `/Game/Tricity_UT/Buildings/PG/Maps/Tricity_PGLab` | 0 |  |  | Y |  | Unclassified Tricity map: assets only until reviewed |
| 3 | `/Game/Tricity_UT/Buildings/PG/Maps/Tricity_PGScale_010` | 0 |  |  | Y |  | Unclassified Tricity map: assets only until reviewed |
| 3 | `/Game/Tricity_UT/Buildings/PG/Maps/Tricity_PGScale_050` | 0 |  |  | Y |  | Unclassified Tricity map: assets only until reviewed |
| 3 | `/Game/Tricity_UT/Buildings/PG/Maps/Tricity_PGScale_100` | 0 |  |  | Y |  | Unclassified Tricity map: assets only until reviewed |
| 3 | `/Game/Tricity_UT/OWS_Phase3A/Maps/OWS_ConstructionSW` | 0 |  |  |  |  | OWS pilot content: reuse assets only |
| 3 | `/Game/Tricity_UT/OWS_Phase3A/Maps/OWS_LODLab` | 0 |  |  |  |  | OWS pilot content: reuse assets only |
| 3 | `/Game/Tricity_UT/OWS_Phase3A/Maps/OWS_PilotSouth_Src` | 0 |  |  | Y |  | OWS pilot content: reuse assets only |
| 3 | `/Game/Tricity_UT/OWS_Phase3A/Maps/OWS_RefStreet` | 0 |  |  | Y |  | OWS pilot content: reuse assets only |
| 3 | `/Game/Tricity_UT/OWS_Phase3A/Missions/L_MIS_749b7532_v1` | 0 |  |  |  |  | OWS pilot content: reuse assets only |
| 3 | `/Game/Tricity_UT/Simulation/Tricity_NetworkLab` | 0 |  | Y |  |  | Unclassified Tricity map: assets only until reviewed |
| 3 | `/Game/Tricity_UT/Simulation/Tricity_SukhnaLake` | 0 | Y |  |  |  | Sukhna variant: reuse assets only (realism map is the destination baseline) |
| 3 | `/Game/Tricity_UT/Simulation/Tricity_SukhnaLake_Stab` | 0 | Y |  |  |  | Sukhna variant: reuse assets only (realism map is the destination baseline) |
| 3 | `/Game/Tricity_UT/Simulation/Tricity_TerrainLab` | 0 | Y |  |  |  | Unclassified Tricity map: assets only until reviewed |
| 4 | `/Game/Tricity_UT/MaterialLibrary_India/MaterialLab/L_MaterialLab_India` | 0 |  |  |  |  | Material demonstration map: exclude |
| 4 | `/Game/Tricity_UT/RoadLab/Maps/Tricity_RefRoadLab` | 0 |  |  |  |  | RoadLab variant / synthetic endurance or grid test: exclude from packaged game |
| 4 | `/Game/Tricity_UT/RoadLab/Maps/Tricity_RoadLab_128m_Src` | 0 | Y |  |  |  | RoadLab variant / synthetic endurance or grid test: exclude from packaged game |
| 4 | `/Game/Tricity_UT/RoadLab/Maps/Tricity_RoadLab_128m_Src_WP` | 725 |  |  |  |  | RoadLab variant / synthetic endurance or grid test: exclude from packaged game |
| 4 | `/Game/Tricity_UT/RoadLab/Maps/Tricity_RoadLab_252m_M30_LGS1_Src` | 0 | Y |  |  |  | RoadLab variant / synthetic endurance or grid test: exclude from packaged game |
| 4 | `/Game/Tricity_UT/RoadLab/Maps/Tricity_RoadLab_252m_M30_LGS1_Src_WP` | 283 |  |  |  |  | RoadLab variant / synthetic endurance or grid test: exclude from packaged game |
| 4 | `/Game/Tricity_UT/RoadLab/Maps/Tricity_RoadLab_252m_M30_LGS4_Src` | 0 | Y |  |  |  | RoadLab variant / synthetic endurance or grid test: exclude from packaged game |
| 4 | `/Game/Tricity_UT/RoadLab/Maps/Tricity_RoadLab_252m_M30_LGS4_Src_WP` | 223 |  |  |  |  | RoadLab variant / synthetic endurance or grid test: exclude from packaged game |
| 4 | `/Game/Tricity_UT/RoadLab/Maps/Tricity_RoadLab_252m_Src` | 0 | Y |  |  |  | RoadLab variant / synthetic endurance or grid test: exclude from packaged game |
| 4 | `/Game/Tricity_UT/RoadLab/Maps/Tricity_RoadLab_252m_Src_WP` | 283 |  |  |  |  | RoadLab variant / synthetic endurance or grid test: exclude from packaged game |
| 4 | `/Game/Tricity_UT/RoadLab/Maps/Tricity_RoadLab_256m_Src` | 0 | Y |  |  |  | RoadLab variant / synthetic endurance or grid test: exclude from packaged game |
| 4 | `/Game/Tricity_UT/RoadLab/Maps/Tricity_RoadLab_256m_Src_WP` | 283 |  |  |  |  | RoadLab variant / synthetic endurance or grid test: exclude from packaged game |
| 4 | `/Game/Tricity_UT/RoadLab/Maps/Tricity_RoadLab_Endurance_252m_Src` | 0 | Y |  |  |  | RoadLab variant / synthetic endurance or grid test: exclude from packaged game |
| 4 | `/Game/Tricity_UT/RoadLab/Maps/Tricity_RoadLab_Endurance_252m_Src_WP` | 172 |  |  |  |  | RoadLab variant / synthetic endurance or grid test: exclude from packaged game |
| 4 | `/Game/newmaps/1stfloorclass` | 0 |  |  |  | Y | Original Amity Horror level (not part of the M35 open-world drive): exclude from M35 package |
| 4 | `/Game/newmaps/82roads` | 0 |  |  |  |  | Original Amity Horror level (not part of the M35 open-world drive): exclude from M35 package |
| 4 | `/Game/newmaps/HorrorBlock_GroundFloor` | 0 |  |  |  | Y | Original Amity Horror level (not part of the M35 open-world drive): exclude from M35 package |
| 4 | `/Game/newmaps/LIFT` | 0 |  |  |  | Y | Original Amity Horror level (not part of the M35 open-world drive): exclude from M35 package |
| 4 | `/Game/newmaps/SECTOR82` | 0 |  |  |  |  | Original Amity Horror level (not part of the M35 open-world drive): exclude from M35 package |
| 4 | `/Game/newmaps/basement2` | 0 |  |  |  |  | Original Amity Horror level (not part of the M35 open-world drive): exclude from M35 package |
| 4 | `/Game/newmaps/basementfight` | 0 |  |  |  |  | Original Amity Horror level (not part of the M35 open-world drive): exclude from M35 package |
| 4 | `/Game/newmaps/combact` | 0 | Y |  |  |  | Original Amity Horror level (not part of the M35 open-world drive): exclude from M35 package |
| 4 | `/Game/newmaps/combat2` | 0 |  |  |  |  | Original Amity Horror level (not part of the M35 open-world drive): exclude from M35 package |
| 4 | `/Game/newmaps/gfloor/GATE1` | 0 |  |  |  | Y | Original Amity Horror level (not part of the M35 open-world drive): exclude from M35 package |
| 4 | `/Game/newmaps/gfloor/gfloorinterior1` | 0 | Y |  |  | Y | Original Amity Horror level (not part of the M35 open-world drive): exclude from M35 package |
| 4 | `/Game/newmaps/gfloor/part1` | 0 |  |  |  | Y | Original Amity Horror level (not part of the M35 open-world drive): exclude from M35 package |
| 4 | `/Game/newmaps/gfloor/part2` | 0 |  |  |  | Y | Original Amity Horror level (not part of the M35 open-world drive): exclude from M35 package |
| 4 | `/Game/newmaps/hostlefloors` | 198 |  |  |  | Y | Original Amity Horror level (not part of the M35 open-world drive): exclude from M35 package |
| 4 | `/Game/newmaps/hotelinterior` | 0 |  |  |  |  | Original Amity Horror level (not part of the M35 open-world drive): exclude from M35 package |
| 4 | `/Game/newmaps/launge` | 0 |  |  |  |  | Original Amity Horror level (not part of the M35 open-world drive): exclude from M35 package |
| 4 | `/Game/newmaps/maiin_sector82` | 0 |  |  |  |  | Original Amity Horror level (not part of the M35 open-world drive): exclude from M35 package |
| 4 | `/Game/newmaps/residiencialblock/house` | 0 |  |  |  |  | Original Amity Horror level (not part of the M35 open-world drive): exclude from M35 package |
| 4 | `/Game/newmaps/residiencialblock/rb1` | 0 | Y |  |  |  | Original Amity Horror level (not part of the M35 open-world drive): exclude from M35 package |
| 5 | `/Game/Tricity_UT/GameplayLabs/G1/L_INT_EXP_PG_001` | 0 |  |  | Y |  | Experimental lab (portal / interiors / upgrade demo) |
| 5 | `/Game/Tricity_UT/GameplayLabs/Maps/LV_ExpandedInterior_G1` | 0 |  | Y | Y |  | Experimental lab (portal / interiors / upgrade demo) |
| 5 | `/Game/Tricity_UT/GameplayLabs/Maps/LV_ExpandedInterior_G1_WP` | 121 |  |  |  |  | Experimental lab (portal / interiors / upgrade demo) |
| 5 | `/Game/Tricity_UT/GameplayLabs/Maps/Tricity_GameplayLab` | 0 |  | Y |  |  | Experimental lab (portal / interiors / upgrade demo) |
| 5 | `/Game/Tricity_UT/OWS_Phase3A/Interiors/L_INT_499b775d` | 0 |  |  |  |  | Experimental lab (portal / interiors / upgrade demo) |
| 5 | `/Game/Tricity_UT/OWS_Phase3A/Interiors/L_INT_749b7532` | 0 |  |  |  |  | Experimental lab (portal / interiors / upgrade demo) |
| 5 | `/Game/Tricity_UT/OWS_Phase3A/Interiors/L_INT_97c9e83d` | 0 |  |  |  |  | Experimental lab (portal / interiors / upgrade demo) |
| 5 | `/Game/Tricity_UT/OWS_Phase3A/Maps/EOW_HLODLab` | 0 |  |  | Y |  | Experimental lab (portal / interiors / upgrade demo) |
| 5 | `/Game/Tricity_UT/OWS_Phase3A/Maps/EOW_HLODLab_WP` | 127 |  |  |  |  | Experimental lab (portal / interiors / upgrade demo) |
| 5 | `/Game/Tricity_UT/OWS_Phase3A/Maps/EOW_Lab` | 0 |  |  | Y |  | Experimental lab (portal / interiors / upgrade demo) |
| 5 | `/Game/Tricity_UT/Simulation/Tricity_EnvironmentLab` | 0 |  |  |  | Y | Test lab (vehicle / environment); reuse pawn + game mode classes only |
| 5 | `/Game/Tricity_UT/Simulation/Tricity_VehicleLab` | 0 |  |  |  | Y | Test lab (vehicle / environment); reuse pawn + game mode classes only |

Totals by category: 1=1, 2=3, 3=14, 4=33, 5=12

