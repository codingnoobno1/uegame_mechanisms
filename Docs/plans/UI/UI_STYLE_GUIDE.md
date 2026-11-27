# Tricity UI Style Guide (Milestone C4)

- **Brand Identity:** Original **TRICITY** (`Chandigarh · Mohali · Panchkula`) warm-amber & teal-slate modern open-world visual language. Zero copied proprietary logos, characters, or layouts.
- **Color Tokens:**
  - Surface Primary: `#0D1117` (`90%` alpha) · Surface Elevated: `#161E2B` (`94%` alpha)
  - Accent Gold (Primary Focus / Chandigarh Sun): `#F2A838`
  - Accent Teal (Sukhna / Interactive / Online): `#38C4B2`
  - Semantic Alert / Horror / Danger: `#EC4C4C` · Confirm / Healthy: `#34D068`
  - Text Primary: `#F8FAFC` · Text Secondary: `#94A3B8` (WCAG AA `>= 4.5:1` contrast)
- **Typography:** Clean geometric sans (`Segoe UI` / `Inter` / `Roboto` equivalents in UE font asset); Title `48 pt Bold`, Section `24 pt SemiBold`, Body `16 pt`, HUD Data `18 pt Tabular`.
- **Spacing & Grid:** `8 px` base grid; outer HUD safe-zone margin `32 px` desktop (`24 dp` mobile); touch hit targets `>= 48 × 48 dp`.
- **Button States:** `T_UI_Button_Normal`, `T_UI_Button_Hover` (gold border + left accent bar), `T_UI_Button_Pressed` (filled gold); transition duration `120 ms` EaseOut.
- **Icon Dimensions:** `128 × 128` transparent PNG (`RGBA`), `12 px` internal safe padding, distinct shapes paired with colors for colorblind accessibility.
- **Animation Timings:** Panel fade/slide `160 ms`, phone slide-up `220 ms`, toast hold `3.5 s` (fade `180 ms`).
