# External Plugins & Open-Source Reference Integrations

This folder isolates third-party / course-derived UE 5.3 plugins separately from first-party `Unreal/Plugins/Tricity*` modules so licensing, upgrades, and branch merges stay clean.

## Included Separate Plugins

### 1. `MultiplayerSessions` (Steam Online Sessions)
- **Origin:** Stephen Ulibarri (`DruidMech/MultiplayerCourseMenuSystem`, UE5 C++ Multiplayer Shooter Udemy course companion plugin).
- **What it provides:** Self-contained `UMultiplayerSessionsSubsystem` (`CreateSession`, `FindSessions`, `JoinSession`, `DestroySession`, `StartSession`) + `UMenu` Blueprint host/join UI built on `OnlineSubsystem` + `OnlineSubsystemSteam`.
- **How to enable in `D:\uegame\amityhorror`:**
  1. Copy `Unreal/ExternalPlugins/MultiplayerSessions/` into `D:\uegame\amityhorror\Plugins\MultiplayerSessions\`.
  2. Enable `OnlineSubsystemSteam` and `MultiplayerSessions` in `amityhorror.uproject`.
  3. Apply `Unreal/Config/Steam/DefaultEngine_Steam_DevTemplate.ini` to `Config/DefaultEngine.ini` (`SteamDevAppId=480` for dev testing over Steam; replace with your real Steam App ID for Shipping).
  4. Regenerate Visual Studio project files and compile `amityhorrorEditor` + `amityhorror`.

## Clean-Room Cherry-Picked Patterns (Integrated Directly into First-Party `Tricity*` Plugins)

Rather than importing full incompatible `.uproject` frameworks (which conflict with existing GameModes and UE 5.3.2 APIs), specific mechanics were clean-room adapted into `Unreal/Plugins/TricityWeapons` and `Unreal/Plugins/TricityNetwork`:

| Pattern | Reference Inspiration | Where Integrated in Tricity |
|---|---|---|
| Dynamic Crosshair Spread (velocity, airborne, ADS shrink, target tint) | Stephen Ulibarri Blaster (`Unreal Engine 5 C++ Multiplayer Shooter`) | `TricityWeapons` (`FTricityCrosshairState`) + `TricityNetwork` (`STricityGameplayHudLayer`) |
| Smooth ADS Zoom FOV + Over-the-Shoulder Offset + Recoil Impulse | Blaster / Lyra Shooter patterns | `TricityNetwork` (`ATricityMultiplayerCharacter`, `ATricityMultiplayerPlayerController` RMB) |
| Replicated Projectile Bullet / Tracer Actor (`UProjectileMovementComponent`) | Blaster `AProjectile` / `AdvancedShooter` | `TricityWeapons` (`ATricityProjectile`) + `UTricityEquipmentManagerComponent` |
| Replicated Aim Pitch (`AimOffsetPitch`) for Upper-Body Aim Offsets | Blaster / ALS / Lyra | `ATricityMultiplayerCharacter::GetAimOffsetPitch()` |
| Clean-Room Lyra ItemDef / FastArray / Layered Slate UI | Epic Lyra Starter Game | `TricityInventory`, `TricityWeapons`, `TricityUI` (see `Docs/plans/Multiplayer/LyraIntegration.md`) |

## External Prerequisites Not Committed Here
- **Epic CitySample plugins** (`CitySampleMassCrowd`, `RuleProcessor`, `Traffic`): remain in the local UE project only (third-party Epic sample license).
- **Epic Free Animation Packs** (`Lyra Starter Game` anims, `Game Animation Sample`): install via Fab / Epic Games Launcher into `Content/` and retarget onto `SKM_Manny`.
