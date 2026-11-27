# 04 · Floor plans

The plans are generated from the same wall and opening data that builds the meshes, so they cannot drift from the geometry: `pg_factory/pg_001.py → floor_plan_svg()`.
- Ground floor: `images/floor_plan_G.svg`
- Typical upper floor (F1 = F2): `images/floor_plan_F.svg`

Legend: black = walls (230 ext / 115 int); blue = window; light blue = ventilator; brown = door; gap = open passage; dashed = plot boundary.

## Ground floor (road side first)

| Band (depth from the building front) | West half (x 0.23–3.135) | Centre (x 3.25–4.75) | East half (x 4.865–7.77) |
|---|---|---|---|
| Front 0.23–4.23 | Owner office (door from reception) | Reception (main door at the centre, 1.0 wide) | Reception (sofa, counter) |
| Middle 4.345–8.985 | Staircase (open access from the dining side) | Mess / dining (3.0 m wide opening to reception) | Mess / dining (2 tables × 6) |
| Rear 9.1–13.77 | Kitchen (L counter, sink under the window, stove, LPG, fridge, RO) | Utility / wash (2 washing machines, basin, rear door to the 1 m service strip) | Room G01 + attached bath (1.5 × 2.2) |

- **Front court:** 5 m deep. One car parks nose-in under the canopy; three 2-wheelers park on the other side.
- **Gates:** 3.6 m sliding gate (car) and a 1.0 m wicket.
- **Boundary walls:** sides and rear 1.8 m; front is a 0.6 m wall plus 0.8 m MS railing.

## Typical upper floor

| Band | West | Corridor (1.5 m) | East |
|---|---|---|---|
| Balcony (−1.1–0) | full-width balcony, accessed from Room 01, the corridor-end door and Room 02 |  |  |
| Front 0.23–4.23 | Room 01 (2 beds, study table, cupboard) | shoe rack | Room 02 (mirror of Room 01) |
| Middle 4.345–8.985 | Staircase (floor landing opens to the corridor) | fire extinguisher, notice board | Bath A / Bath B (WC, basin + mirror, shower, geyser, bucket, exhaust) |
| Rear 9.1–13.77 | Room 03 (2 beds, 2 study tables, cupboard) | shoe rack | Room 04 (mirror) |

- **Doors:** rooms 0.9 m, swinging into the room. Baths 0.75 m, swinging into the bath. Balcony doors open outwards.
- **Terrace (9.75):** reached through the mumty door. It has 2 tanks on the mumty roof with a cat ladder, a solar water heater, a DTH dish and clotheslines, plus a front terrace over the F2 balcony line with an MS railing.

## Verified in Unreal (clay renders, `Saved/TricityCaptures/PGFactory/clay/`)

| View | What it shows |
|---|---|
| `corridor.png` | 1.5 m corridor, all doors swung into their rooms (fixed this session: they first blocked the corridor) |
| `typical_bedroom.png` | Room 01: 2 single steel beds, cupboard, study table and chair, window with grill |
| `staircase.png` | dog-leg flights, mid landing, MS handrails |
| `ground_floor_interior.png` | reception → mess with 2 × 6 seating, open passage to utility, rear door |
| `bathroom.png` | dado tiles to 2.1 m, WC, bucket, exhaust fan in the ventilator |
| `rooftop.png` | mumty, tanks, solar heater, clotheslines, Manny for scale |

**PENDING:** a walk-through with the playable character, to check that a human can climb the stairs and pass the doors. Collision is complex-as-simple on all PG meshes, but the human test needs the in-game run (11).
