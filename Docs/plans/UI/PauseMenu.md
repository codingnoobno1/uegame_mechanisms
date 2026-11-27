# UI — Pause Menu

- Opens on `Esc` / `P` / Gamepad `Start` via `UTricityUIManagerSubsystem::PushLayer(ETricityUILayer::PauseMenu)`.
- Entries: `Resume`, `Full-Screen Map`, `Inventory`, `Phone`, `Save Game`, `Load Game`, `Settings`, `Return to Main Menu` (with confirmation dialog), `Exit to Desktop` (with confirmation dialog).
- Deterministically switches input mode to `GameAndUI` / `UIOnly` and restores exact previous focus when popped (never leaving cursor stuck or stealing WASD).
