# Tricity Phase 3E — Equipment, Vehicle & Phone Interfaces (E17)

**Implementations:**
- Equipment & Gameplay HUD + Vehicle-Only HUD: [`TricityUI_MainMenuAndHud.cpp`](file:///D:/uegame/amityhorror/Staging/Phase3C_Plugins/TricityNetwork/Source/TricityNetwork/Private/TricityUI_MainMenuAndHud.cpp)
- Smartphone Overlay: [`TricityUI_PhoneAndMultiplayer.cpp`](file:///D:/uegame/amityhorror/Staging/Phase3C_Plugins/TricityNetwork/Source/TricityNetwork/Private/TricityUI_PhoneAndMultiplayer.cpp)

## 1. Equipment & Interaction HUD (`GameplayHUD`)
- Top-right frosted player status pill (`DisplayHandle`, Level, Health bar, INR currency, Reputation, Net Mode & Ping ms).
- Bottom-right equipped item pill displaying active weapon (`UNARMED` / `VEKTOR P9` / `TACTICAL MACHETE`), magazine & reserve count (`AMMO 12 / 60` or `MELEE · INF`), and quick-select `[1]` / `[2]` hints.
- Bottom-center contextual interaction prompt pill (visible ONLY when an interactable pickup or vehicle is in range, showing `[E] Pick up ...`, `[E] Enter Vehicle (Driver)`, or `Driver Seat Occupied`).

## 2. Hard-Gated Vehicle HUD (`VehicleHUD`)
- Displays speed (`KM/H`), current gear, occupant count, durability bar, and `[E] EXIT` hint.
- Strictly enforced by `UTricityUIManagerSubsystem::SetLayerVisible(VehicleHUD, ...)` — guaranteed hidden on foot and in architectural camera labs.

## 3. Smartphone Overlay (`PhoneOverlay` — `[P]`)
- Matches User Reference Image 2 smartphone layout (`18:47 · TRICITY/// · 5G HD`).
- Includes `Home/Contacts` (click-to-call), `Calls` (`Connected` status, active endpoint, `Test Handoff (Safe Rollback)`, red `HANG UP`), `Msgs` (inbox + live offline NPC scripted reply), and bottom Gateway/Companion status line.
