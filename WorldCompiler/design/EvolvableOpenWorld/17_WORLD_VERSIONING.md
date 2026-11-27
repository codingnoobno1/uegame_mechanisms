# 17 · Continuous world upgrade architecture — versioning (W19)

Schema: `contracts/world_asset_version_schema.json`. Seed: the Phase 3A `manifest.json` already stores per asset a spec hash
(generator inputs + generator code fingerprint) and the file SHA-256; the version registry extends it with versions, dependencies and owners.

## Independently versioned components
geographical region · terrain component (252 m) · road segment · building exterior · building interior · floor · room layout · furniture package ·
material package · collision · navigation · HLOD cluster · mission content · population profile · aperture contract.

```
Building: ovt_749b7532-0bc9-4dd2-90f8-f2857340efa7   (enterable PG, Phase 3A)
  Exterior            1.0   (LOD chain validated 2026-11-26)
  Interior            1.0   (to be extracted from LOD0, doc 24)
  Aperture contract   1
  Collision           1.0
  Navigation          -
  Material            1.0
  Gameplay            -
```

## Seeded registry (Phase 4A step 1, 2026-11-26)
`registry/version_registry.json` (script `scripts/build_version_registry.py`), 183 components, file SHA-256 measured on disk:
10 exteriors `1.0 validated_promoted` (stage `ows-20261126-005753`, validate `…-val`) · 96 exteriors `0.1 built_unvalidated` ·
PG_001 exterior `1.0` + interior level `1.0` (separate level) + shared kit `KIT/PG` · 3 pilot interiors `0.1 embedded_in_exterior_lod0` (migration pending) ·
4 aperture contracts `1` · 2 material packages · 64 Antigravity terrain components as external references (height/weight hashes, `locked_manual` copied) ·
`USER/amity_newmaps` locked_manual. Append-only `registry/change_registry.jsonl` holds the seed event.

## Version semantics
- `major.minor`: **major** = contract-breaking (apertures, floor heights, entrances, IDs); **minor** = compatible.
- `content_hash` decides whether a rebuild is needed (unchanged inputs → no new version: the Phase 3A skip-unchanged rule).
- `locked_manual = true` → generators may read, never overwrite (user's Amity assets, approved hand edits).
- `depends_on` lists `component_id` + `min_version`; `released_in` links to the release manifest; `rollback_asset_hashes` keeps the previous files' hashes.

## What a furniture-only update does NOT change
geographic ID · exterior geometry/version · terrain · exterior HLOD · other buildings · aperture contract · save identities.
It changes: furniture package (or interior) version, the interior level, optionally interior lighting/nav, and one release chunk entry.
