# UI — Main Menu Redesign (Milestone C5)

- **Audit of Existing `UAmityStartMenu` (`2,141` lines):** Monolithic horror-themed Slate screen with `Play/Maps/Graphics/Benchmark` tabs only, ticking every frame via `UTickableWorldSubsystem`, mixing dev map picker with player flow.
- **Redesigned Tricity Main Menu (`TricityUI`):**
  - Screens: **Splash Screen** → **Main Menu** (`Continue`, `New Game`, `Free Roam`, `Online Mode [Disabled — Coming Soon]`, `Load Game`, `Settings`, `Credits`, `Exit`) + reusable **Confirmation Dialogs** (`ModalDialog` layer).
  - Visuals: Original widescreen Tricity artwork carousel (`Content/Tricity_UT/UI/Concepts/`) with zero baked interactive text, overlaid by crisp transparent `T_Tricity_Logo_Transparent.png` and styled interactive buttons.
  - Developer lab map launcher moved cleanly to the `DebugLayer` (`F10` / CLI flag), keeping the player-facing Main Menu clean and AAA-structured.
