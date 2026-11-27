# 03 · PG_001 dimensions (game dimensions, not surveyed, not construction drawings)

Source of truth: `WorldCompiler/pg_factory/pg_001.py` (constants and wall data). All values below are in metres.

## 1. Plot and massing

| Item | Value | Note |
|---|---|---|
| Plot | 10.0 × 20.0 | ≈ 239 sq yd, typical Mohali size range (01 §2) |
| Building footprint | 8.0 × 14.0 | as briefed |
| Setbacks | front 5.0, rear 1.0, sides 1.0 | 5 m front court for perpendicular car parking (a 4.6 m car fits) |
| Floors | G + 2 + terrace | as briefed |
| Floor levels (finished) | G 0.45 · F1 3.55 · F2 6.65 · terrace 9.75 | 0.45 plinth above the court, 0.05 above the road |
| Floor to floor | 3.10 | slab 0.15, clear wall height 2.95 |
| Parapet | 1.0 (top 10.75) | coping 0.05; rear and side parapets 115 mm thick |
| Mumty | over the stair core, roof slab at 12.50–12.65 | 0.3 roof upstand |
| Tanks | 2 × 1000 L, Ø1.10 × 1.35, on 0.15 brick piers | top ≈ 14.2 |
| Overall height | 10.75 parapet / 14.2 tank top | **INFERRED** within 11–13 m rules for this class (01) |

## 2. Walls, openings and circulation

| Item | Value |
|---|---|
| External walls | 230 mm (9" brick + plaster) |
| Internal walls | 115 mm (4.5") |
| Corridor (upper floors) | 1.50 clear, front to rear |
| Stair | dog-leg, 2 flights × 9 risers; riser 172 mm (3.1/18); tread 280; flight width 1.20; well 0.505; floor landing 1.20; mid landing 1.20 deep across the core |
| Stair core (clear) | 2.905 × 4.64 |
| Room doors | 0.9 × 2.1 timber chaukhat 70 × 100 + flush leaf |
| Bath doors | 0.75 × 2.1 PVC |
| Main door | 1.0 × 2.1 panelled wood + MS safety grill door |
| Balcony doors | 0.9 and 1.0 × 2.1, glazed, open outwards |
| Room windows | 1.2 or 1.5 × 1.35, sill 0.9; aluminium 2-track sliding, external grill, granite drip sill |
| Kitchen windows | 1.2 × 1.2, sill 1.05 (above the counter) |
| Bath ventilators | 0.6 × 0.45, sill 2.0, louvred + exhaust fan |
| Balcony | 1.1 projection, full width (−0.1 to 8.1), 0.15 slab + 0.3 edge drop beam, 1.0 MS railing |
| Chajja | 0.45 projection, 80 mm sloped, window width + 0.3, 0.12 above the lintel |

## 3. Rooms (clear dimensions)

| Floor | Room | Size | Area m² |
|---|---|---|---|
| G | Owner office | 2.905 × 4.00 | 11.6 |
| G | Reception | 4.52 × 4.00 | 18.1 |
| G | Mess / dining | 4.52 × 4.64 | 21.0 |
| G | Kitchen | 2.905 × 4.67 | 13.6 |
| G | Utility / wash passage | 1.50 × 4.67 | 7.0 |
| G | Room G01 (warden or guest) + attached bath 1.5 × 2.2 | 2.905 × 4.67 (L-shaped around the bath) | 10.3 net |
| F1/F2 | Room 01, Room 02 (front, balcony access) | 2.905 × 4.00 | 11.6 each |
| F1/F2 | Room 03, Room 04 (rear) | 2.905 × 4.67 | 13.6 each |
| F1/F2 | Bath A, Bath B (common) | 2.905 × 2.255 | 6.6 each |

Capacity: 8 upper rooms × 2 = 16 residents, plus the GF room. That makes 17 beds with double sharing, or about 24 with three beds in the rear rooms.

## 4. Deviation from the proposal (decision needed)

The brief asks for a standard double room of 3.3 × 3.6 m and a 1.5 m corridor in an 8 m footprint:

`0.23 + 3.3 + 0.115 + 1.5 + 0.115 + 3.3 + 0.23 = 8.79 m > 8.0 m`

Chosen: keep the 1.5 m corridor. Rooms are 2.905 m wide and made deeper (4.0 / 4.67 m), so the area stays close to or above 3.3 × 3.6 = 11.9 m² (front 11.6, rear 13.6). The alternatives are a 0.79 m corridor, which is unusable, or an 8.8 m footprint, which breaks the plot spec.

## 5. Units and frames

- **Plot space:** x 0..10 along the frontage, y 0..20 from the road edge, z up. Unreal = metres × 100.
- **Building space:** building origin = plot (1.0, 5.0). Road at y < 0.
- **Viewer's perspective:** standing on the road facing the building, plot x = 0 is on the viewer's **right**, because Unreal is left-handed. The SVG plans (04) are drawn with the road at the top, so they read the same way.
