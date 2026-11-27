# Tricity Phase 3E — Production UI Style Guide (E14–E15)

Derived directly from the user's three Tricity visual identity reference images (Main Menu, In-Game HUD + Smartphone + Inventory/Weapons, and Loading Screen), delivering modern open-world polish with original Chandigarh/Mohali identity and zero proprietary Rockstar/GTA assets or branding.

## 1. Visual Identity Tokens (`TricityUIStyle.h`)
| Token | Hex / RGBA | Role |
|---|---|---|
| `ObsidianGlass` | `#0E1015` @ 88% alpha | Primary frosted translucent HUD pills, left menu slabs, inventory & multiplayer overlays |
| `ObsidianSolid` | `#0A0C10` @ 96% alpha | Smartphone bezel, full-screen map base, loading backdrops |
| `ObsidianCard` | `#15181F` @ 86% alpha | Equipped loadout slots, backpack item cards, player roster rows |
| `ChandigarhGold` | `#F4B800` | Active menu slab highlight (`>`), XP/health progress fill, capacity bar, loading bar, active tab, map route |
| `TricolorSlash` | `#FF9933` / `#F7F9FB` / `#138808` | Slanted `///` motif beside bold-italic `TRICITY` wordmark |
| `Rarity.Common` | `#7B8494` | Common consumables & standard ammo |
| `Rarity.Uncommon` | `#2ECC71` | Tactical Machete, Energy Drink, Binoculars, Connected status |
| `Rarity.Rare` | `#2D8CFF` | Vektor P9, Medkit, Lockpick Kit, Repair Kit |
| `Rarity.Epic` | `#9B59B6` | Encrypted Data Drive |
| `Rarity.Key` | `#F4B800` | PG Room 101 Key, Garage Key, Amity Campus ID |
| `StatusDanger` | `#E74C3C` | Hang Up, Disconnect, Occupied Driver Seat alerts |

## 2. Independent UI Layers (No Monolithic God-Widget)
| Z-Order | Layer (`ETricityUILayer`) | Owning Widget | Input Mode | Dedicated Server |
|---:|---|---|---|---|
| 10 | `GameplayHUD` | `STricityGameplayHudLayer` | GameOnly | Excluded (`#if !UE_SERVER`) |
| 20 | `VehicleHUD` | `STricityVehicleHudLayer` (hard-gated to driving only!) | GameOnly | Excluded |
| 30 | `PhoneOverlay` | `STricityPhoneOverlayLayer` | GameAndUI | Excluded |
| 35 | `InventoryOverlay` | `STricityInventoryOverlayLayer` | GameAndUI | Excluded |
| 40 | `FullScreenMap` | `STricityFullScreenMapLayer` | GameAndUI | Excluded |
| 50 | `PauseMenu` | `STricityMainMenuLayer` | GameAndUI | Excluded |
| 60 | `ModalDialog` | `STricityMultiplayerOverlayLayer` | GameAndUI | Excluded |
| 90 | `LoadingScreen` | `STricityLoadingScreenWidget` + `MoviePlayer` | Transition Only | Excluded |

## 3. Performance & Android Readiness Rules
- Zero per-frame Slate property bindings on HUD counters: low-frequency `RegisterActiveTimer` (`0.15s`–`0.5s`) and delegate updates only.
- Cached PNG-to-`UTexture2D` brush registry (`FTricityRuntimeTextureCache`) prevents repeated disk reads or texture thrashing.
- No continuous secondary `SceneCapture2D` for minimap or full-screen map (both share real compiled OSM/DEM `MapTiles`).
- Flexible `SOverlay` / `SHorizontalBox` / `SVerticalBox` anchoring prepares clean scaling for desktop 16:9, ultrawide, and future Android aspect ratios.
