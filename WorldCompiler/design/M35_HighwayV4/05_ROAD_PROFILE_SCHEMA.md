# 05 — Road Profile Schema (three independent layers)

Core decision (from the brief, adopted): **geography, appearance and roadside environment are three separately versioned systems.** Changing asphalt, markings, kerbs or vegetation of an archetype re-renders every compatible segment without touching the geographic network.

```
Geography (registry, doc 03)      → centreline, Z, chainage, lanes, junctions, lane graph
        │ references profile_id + seed
Profile (this doc)                → cross-section, kerbs, camber, marking rules, collision/nav/LOD policy
        │ references appearance_id + environment_id
Appearance (materials/markings)    → material instances, marking materials, decal sets, weathering
Environment (roadside grammar 08) → trees, lights, furniture, signage, setbacks
```

## Profile record (proposed JSON, versioned `road-profile-v4`)
| Group | Fields |
|---|---|
| identity | profile_id, version, archetype, applicable classes (RC01–RC16), provenance (doc 02 ref ids + confidence) |
| lanes | per direction: count, widths[], turn permissions defaults; divided bool |
| cross-section bands (ordered from centre out) | median {type, width, kerb_id, surface, planting}, carriageway {crown/camber %, superelevation rule}, shoulder {width, surface}, gutter/drain {width, depth, grate spacing}, kerb {kerb_id}, footpath {width, surface, height}, cycle track {width, surface}, verge {width}, service road {offset, profile_id} |
| kerb catalogue (kerb_id) | height, face shape (barrier / mountable / semi-mountable), top width, paint scheme (none / black-white / yellow-black, block length), drivable flag |
| camber | crown % (default 2.0 per config), cross-fall direction, max superelevation, transition length |
| marking rules | ref to doc 06 rule set by class and speed |
| collision policy | which bands collide, simple vs complex, kerb collision fidelity, seam overlap |
| navigation policy | lane graph emission, speed, turn restrictions, pedestrian/cycle graph |
| LOD policy | band merge per LOD, marking cull distance, decal cull |
| appearance_id / environment_id | links |
| variation | allowed ranges (kerb paint age, patch density, wear) + seed source (segment id) |

## Transitions (between profiles)
Transition record: from_profile, to_profile, chainage start/end, curve (C1 Hermite, min 20 m — from existing `transition_rules`), per-band interpolation rule (width lerp, kerb swap point, median nose shape), marking behaviour (taper hatch, lane-drop arrows). Covers 4↔6 lanes, divided↔undivided, service-road merge/diverge, highway→sector entrance flare, roundabout approach flare, turn-lane widening, bus bay, bridge ramp.

## Variation without inconsistency
Seeded per segment id; ranges defined per profile; never changes widths/lane counts (those are geography). Only wear, patching, paint age, prop jitter.

## Dependencies / open questions
- Profile numbers must come from doc 02 grade A/B references before they are "approved".
- Whether to keep RC01–RC16 as the class taxonomy (recommended: yes, as defaults).
- Superelevation needs Z from a better DEM on curves (risk: GLO-30 noise).
