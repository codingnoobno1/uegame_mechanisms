# 04 · Aperture contract architecture (V2 extension of `registry/aperture_contracts`)

Existing (VERIFIED, `aperture_compiler.py`, contract v1 for the PG): `local_origin` (centroid ENU, Unreal cm, ground-floor finish z,
compiled terrain entrance data), `floors[]` (z, floor-to-floor, usable boundary, rooms with polygon + area), `apertures[]`,
`vertical_links[]`, `entries[]` (entry/exit transforms), `exterior_envelope_hash`, `collision_requirements`, `navigation_requirements`,
`history` (archived versions in `history/`).

## V2 additions (contract schema v2; existing v1 contracts stay valid — new fields optional)
| Field | Purpose | Who reads it |
|---|---|---|
| `apertures[].assembly` = {kind, leaf_width_m, leaf_height_m, swing, frame_depth_m} | door/window assembly sizes (from kit dimensions, not from video) | A, B, C, D |
| `finish_offsets` = {floor_finish_m: 0.01, ceiling_min_clear_m: 2.6, lining_m: 0.003} | lets C add layers without changing structure | C, collision |
| `rooms[].function` (drawing, kitchen, bedroom, bath, wash, stair, corridor, terrace) + `rooms[].wet` | drives factories and light profiles | C, D, E, F |
| `portals[]` = {id, aperture_id, interior_side_room, exterior_side: road/plot} | access portals for Road Solver V3 driveways (shared with Antigravity via the change registry) | H, Antigravity |
| `stair_connections[]` = {link_id, floor_from, floor_to, landing_polygon} | structure ↔ finishing ↔ exterior stair handshake | B, C, A (external stair) |
| `interior_transform` | explicit (currently implied = exterior origin) | `L_INT` placement |
| `streaming` = {profile, safe_entrance: door_closed_until_ready} | doc 08 | runtime |

## Versioning
- Envelope hash = exterior-visible aperture geometry (position, size, count), floor heights, entrance transforms.
- Finishing, furniture, lighting, mission changes never write the contract.
- An aperture change → contract version +1, previous version archived (`history/<id>_v<n>.json`), dependents invalidated per doc 13;
  rollback = restore the archived contract + rebuild dependents from their recorded versions.
- Footprints are never moved; if a design needs a different footprint it is an isolated reference design and needs explicit approval.
