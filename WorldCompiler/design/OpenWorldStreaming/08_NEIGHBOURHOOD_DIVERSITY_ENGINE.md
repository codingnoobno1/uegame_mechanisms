# 08 · Neighbourhood diversity engine (diversity without chaos)

## 1. Principle
Keep the real Mohali grid, plot rhythm and gaps. Vary **appearance** through correlated parameters:
- **Block level** (shared by neighbours): palette family (8), age band (3), weathering bias.
- **Building level:** palette variant (3), balcony type (open rail / solid parapet / recessed / none), parapet (plain / jaali / steel rail), mumty when stairs allow, water tanks, solar heaters, front AC count, gate + boundary wall (detached only), ground-floor use (shopfront / stilt parking / residential), signage (commercial only), occupancy or construction stage.

All values are deterministic hashes of **stable building and block IDs**, so the same input gives the same city. All are FICTIONAL visual parameters. **No forced random heights:** floors come from the archetype range, and buildings with DSM relief ≥ 15 m would be flagged for review (none found).

## 2. Attached-row rules
- Shared-wall alignment comes from TMA party walls.
- `side_windows_allowed = false` on party-wall buildings.
- Detached-only site assets (gates, side setbacks) are never placed on attached buildings.
- Balcony types are limited to non-projecting options on attached categories.

## 3. Repetition checks (fix 9, executed)
| Check | Rule | Result |
|---|---|---|
| Party-wall rows | max consecutive identical facade signature (category, floors, palette family, variant, balcony) | **2** (limit 3) |
| **Street visibility graph** | nodes = 1,197 allocated buildings; edges (4,100) = same street within 60 m chainage (both sides) **or** different streets within 35 m (junction/corner) | max identical **co-visible** component **3** before and after correction; **0 failures** (limit 3) |
| Block category mix | mean Shannon entropy per allocated block | **1.11 bits** |
| Floors (fictional) | distribution | 0: 43 (construction), 1: 401, 2: 421, 3: 252, 4: 74, 5: 4, 6: 2 |
| Construction stages | adjacent plots never share a stage | 3:7, 4:3, 5:4, 6:6, 7:7, 8:8, 9:8 |

The correction loop changes palette variant or balcony on the 4th and later member of any identical co-visible component (≤ 8 iterations).

**Proposed acceptance values** (60 m / 35 m / ≤ 3) need playtest confirmation.

## 4. Material variation without unique textures
Palette family and variant drive MI parameters on shared facade masters and trim sheets (11). There are no per-building textures.
