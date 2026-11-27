# GitHub Repositories & Zero-Cost Commercial Asset Research (Tracks B & C)

**Project:** Tricity (`D:/uegame/amityhorror`)  
**Engine Target:** Unreal Engine **5.3.2** (LOCKED — zero UE 5.4+ dependencies)  
**Compliance Standard:** Strictly **$0 budget**, commercially usable licensing verified directly from `LICENSE` files / Epic Fab terms. **Zero code or binary `.uasset` copying from unlicensed (`NONE` / All Rights Reserved) repositories.**  
**Cross-Reference:** Verified against live GitHub API audit ([`GameplayArchitecture/02_GITHUB_REPOSITORY_RESEARCH.md`](file:///d:/uegame/amityhorror/GameplayArchitecture/02_GITHUB_REPOSITORY_RESEARCH.md)), [`ThirdPartyResearch/Licenses/LICENSES.md`](file:///d:/uegame/amityhorror/ThirdPartyResearch/Licenses/LICENSES.md), and local staging (`D:/uegame/vehicle-ref-research/`).

---

## 1. GitHub Repository Audit Matrix (Verified Licenses & UE 5.3.2 Compatibility)

| Repository | Domain | UE Version | Verified License | Multiplayer? | UE 5.3.2 Verdict | Allowed Role in Tricity |
|---|---|---|---|---:|---|---|
| **[Sixze/ALS-Refactored](https://github.com/Sixze/ALS-Refactored)** *(Branch **`4.13`**)* | 3P Locomotion, Overlays, Control Rig Hand/Foot IK, Root Motion | **UE 5.3.0** *(Branch `4.13`; note `main` is UE 5.8!)* | **MIT** *(C++ source; bundled ALS `.uasset`s carry UE EULA)* | **YES** | **PASS (Branch `4.13` ONLY)** | **PRIMARY MIT C++ REFERENCE** — Clean-room adapt `FAlsRigUnit_HandIkRetargeting`, `FAlsRigUnit_CalculatePoleVector`, and Linked Anim Layer overlay structure into `TricityAnimation`. Do NOT import whole plugin. |
| **[tranek/GASShooter](https://github.com/tranek/GASShooter)** & **[GASDocumentation](https://github.com/tranek/GASDocumentation)** | Multiplayer FPS/TPS Weapons, Equip/Reload Sync, Inventory | UE 4.27 / 5.x patterns | **MIT** | **YES** | Pattern-compatible | **MIT ARCHITECTURAL REFERENCE** — Reload/equip authority & lag-compensated hit validation reference. |
| **[dyanikoglu/ALS-Community](https://github.com/dyanikoglu/ALS-Community)** | 3P Locomotion & Replicated Overlays | UE 5.4 (`main`) | **MIT** *(C++)* | **YES** | Superseded by `ALS-Refactored 4.13` | Secondary reference only. |
| **[jiayaozhang/UE5-CPP-Shooter-Series](https://github.com/jiayaozhang/UE5-CPP-Shooter-Series)** | C++ 3P Shooter ADS, Recoil, Attachments | UE 5.0 | **MIT** | Limited | C++ portable | Light MIT ADS alignment math reference. |
| **[DeUsVault/Unreal-CommonVehicle](https://github.com/DeUsVault/Unreal-CommonVehicle)** | Chaos Vehicle + Enhanced Input C++ | UE 5.x | **MIT** (`LICENSE.txt` verified locally) | **NO** | Already surpassed by Tricity | Light reference only — Tricity's compiled `Plugins/TricityVehicleInteraction` + `UTricityNetworkedVehicleComponent` already exceeds its feature set. |
| **[coquigames/Drivable_Car](https://github.com/coquigames/Drivable_Car)** | Vehicle Enter/Exit BP prototype | **UE 4.22 (PhysX)** | **MIT** (`LICENSE` verified locally) | **NO** | **FAIL — Deprecated PhysX** | **REJECT** — PhysX `WheeledVehicle` removed in UE5; instant teleport; 0 door/character anims. |
| **[KishorePaul0205/Free-City](https://github.com/KishorePaul0205/Free-City---GTA-Inspired-Game-Mechanics-in-Unreal-Engine-5)** | GTA BP demo bundling City Sample Vehicles | UE 5.3 | MIT *(bundled Epic assets remain UE EULA)* | **NO** | Compatibility proof only | **DO NOT IMPORT MIRROR** — Confirms `CitySampleVehicles` runs on UE 5.3; acquire official pack via Epic Fab only. |
| **[KeremBerkY/LyraALS](https://github.com/KeremBerkY/LyraALS)** | Lyra + ALS BP mashup | UE 5.3 (LFS) | **`NONE` (All Rights Reserved)** | Unverified | **LEGALLY PROHIBITED** | **REJECT** — No license + redistributes Epic/Paragon assets via LFS. Acquire Lyra officially from Epic Fab. |
| **[DanialKama/ThirdPersonShooter](https://github.com/DanialKama/ThirdPersonShooter)** | Single-player UE 5.2 TPS (`2.6 GB`) | UE 5.2 | **`NONE` (All Rights Reserved)** | **NO** | **LEGALLY PROHIBITED** | **REJECT FOR IMPORT/COPY** — No license, single-player only, 2.6 GB unversioned binaries. |
| **[AsmundSchei/ThirdpersonShooter](https://github.com/AsmundSchei/ThirdpersonShooter)** | UE 4.25 BP demo (`1.16 GB`) | UE 4.25 | **`NONE` (All Rights Reserved)** | **NO** | **LEGALLY PROHIBITED** | **REJECT** — Re-uploads Epic `AnimStarterPack` without license. |
| **[Uncorv/UE5_Driving](https://github.com/Uncorv/UE5_Driving)** | Arcade checkpoint racer | **UE 5.7** | **`NONE` (All Rights Reserved)** | **NO** | **FAIL (UE 5.7 + No License)** | **REJECT** — Forward-incompatible UE 5.7, unlicensed, 0 character/door anims. |
| **[lorenzozanee/GTA6_Core_Logic](https://github.com/lorenzozanee/GTA6_Core_Logic_from_scratch)** | GTA BP demo | UE 5.3 (LFS) | **`NONE` (All Rights Reserved)** | **NO** | **LEGALLY PROHIBITED** | **REJECT** — Unlicensed LFS mirror. |
| **[TomLooman/ActionRoguelike](https://github.com/TomLooman/ActionRoguelike)** | Co-op C++ Multiplayer & Data Assets | UE 5.8 (`main`) | Educational / verify terms | **YES** | Incompatible `main` (5.8) | Conceptual reference only. |

---

## 2. Official Free Commercial Asset Packs (Verified UE 5.3.2 + Storage Budget)

**Verified Local Disk Headroom:** `C: 126.08 GB` · `D: 75.20 GB` · `F: 64.94 GB`.  
**Strict Staging Policy:** Stage all raw packs outside `Content/` inside `D:/uegame/GameplayResearch/`; migrate **only validated required assets** into `Content/Tricity_UT/`.

| Package / Platform | UE 5.3.2 Native? | License & Commercial Use | Staged Size | Migrated Size | Acquisition Priority & Scope |
|---|:---:|---|---:|---:|---|
| **Epic `Animation Starter Pack`** | **YES** (retarget via existing `RTG_UE4Manny_UE5Manny`) | Unreal Engine EULA (**$0**, commercial UE games OK) | `~500 MB` | `~90 MB` | **G1 FIRST** — 62 rifle/crouch/strafe/AimOffset/hit-react clips |
| **Deadghost Interactive `FPS Weapon Bundle` (UE 4.27)** | **YES** (resaves cleanly in UE 5.3.2 via empty staging project) | Fab / Epic Marketplace Standard License (**$0**, commercial OK) | `~300 MB` | `~140 MB` | **G1 FIRST** — Skeletal AR4, SMG, Shotgun, Pistol, Knife + attachments |
| **Adobe Mixamo** | **YES** (`IK_Mixamo -> IK_Mannequin`; add `root` bone for root-motion clips) | Adobe Mixamo Terms (**$0**, free commercial compiled-game use; no raw FBX redistribution) | `~25 MB` | `~20 MB` | **G1 FIRST** — Pickup, building door open, melee swings, flashlight, medkit, seated idle, bailout, Tier 1 car enter/exit |
| **Quaternius / KinemIQ Universal Animation Library** | **YES** (FBX retarget) | **CC0 1.0 Public Domain** (**$0**, zero attribution required) | `~30 MB` | `~10 MB` | **G1 OPTIONAL** — Clean CC0 driving/seated idle fallback |
| **Epic `City Sample Vehicles` (UE 5.3)** | **YES** (Native UE 5.3 Chaos!) | Unreal Engine EULA (**$0**, commercial UE games OK) | `~3.5 GB` | `~450 MB` *(1 hero sedan)* | **G2 PRIORITY** — Rigged interior, hinged doors, steering wheel, 4 seats, Chaos physics |
| **Epic `Lyra Starter Game` (UE 5.3)** | **YES** (Native `SK_Mannequin` — **0 retargeting!**) | Unreal Engine EULA (**$0**, commercial UE games OK) | `~4.5 GB` *(temp, delete after extract)* | `~300 MB` | **G4 PRIORITY** — Native UE5 Manny/Quinn `ALI_ItemAnimLayers` locomotion + Unarmed/Pistol/Rifle/Shotgun combat sets |
| **Epic `City Sample` (Full Project)** | YES (UE 5.3) | Unreal Engine EULA | **`~95–100 GB`** | `~35 MB` *(8 clips)* | **DEFERRED (Storage Blocker)** — Exceeds free space on `D:` and `F:`; replaced cleanly by Tier 1 Mixamo + `CR_Mannequin_Body` Sequencer! |
| **Epic `Game Animation Sample` (GASP)** | **NO — REQUIRES UE 5.4+** | Unreal Engine EULA | `~3 GB` | N/A | **HARD REJECT** — Violates UE 5.3.2 engine lock (Pose Search / Motion Matching schema incompatible with 5.3.2) |
| **Fab `Scene_RoadsideConstruction`** | **NO — UE 5.4+ (pkg v1012 > 5.3.2 max v1009)** | Fab Standard | Already flagged | `0 MB` | **HARD REJECT** — Unloadable in UE 5.3.2 |

---

## 3. Cumulative Storage & Legal Compliance Verdict

- **Total Paid Cost:** **`$0` / `₹0`**.
- **Peak Staging Disk Usage:** `< 5.0 GB` (leaves **`> 65 GB` free margin on `D:`**).
- **Production `Content/Tricity_UT/` Footprint:** `< 1.1 GB` migrated across G1–G4.
- **Unlicensed Assets or Code Included:** **`0`**.
- **UE 5.4+ Dependencies Introduced:** **`0`**.
