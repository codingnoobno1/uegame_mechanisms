# 09 · Exterior LOD and HLOD

| Level | Content | Built by | Status |
|---|---|---|---|
| BLOD0 | detailed exterior: cladding, assemblies, railings, utilities | arch_kit LOD0 + FaçadeFactory | LOD0 exists; façade modules to build |
| BLOD1 | standard exterior (frames, no small utilities) | arch_kit LOD1 | VERIFIED chain (Phase 3A) |
| BLOD2 | simplified, atlas façade | arch_kit LOD2 + facade atlas | VERIFIED |
| (BLOD3) | massing | arch_kit LOD3 | VERIFIED |
| HLOD L1 | local building cluster (64 m cells) | WP HLOD layer `HL_EOW_Bldg_L1` | V5 lab prepared, not yet run |
| HLOD L2 | regional (256 m) | `HL_EOW_Region_L2` | idem |
| skyline proxy | landmarks only | doc 07 of EvolvableOpenWorld | planned |
Interior availability is independent (doc 08). HLOD sources are exterior (A) and neighbourhood (H) actors only; interior levels, mission
levels and furniture are never HLOD sources (they are not actors of the WP map — VERIFIED by construction of the V5 lab).
Source-verified UE 5.3.2 behaviour: one HLOD actor per layer × cell; rebuild skipped when the CRC of layer + source components
(mesh, materials, textures, transforms) is unchanged. An exterior colour change therefore rebuilds the clusters containing that
building; measured in V5 (doc 14 / EvolvableOpenWorld doc 30).
