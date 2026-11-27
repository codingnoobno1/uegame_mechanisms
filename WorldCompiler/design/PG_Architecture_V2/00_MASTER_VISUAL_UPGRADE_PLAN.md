# 00 · Master visual upgrade plan — Premium PG and building separation V2

Goal: a beautiful, playable, independently streamable and upgradable, geographically exact PG that becomes the standard for Tricity
buildings — without losing what is already verified (identities, contracts, packages, deterministic generation, validate-before-promote,
deterministic shader archives, independent patches).

## Order (approved boundaries)
1. **Finish approved milestones**: Shipping patch installation (doc 14) and V5 HLOD s1–s7 (EvolvableOpenWorld doc 30) — scripts ready,
   waiting for the shared Unreal lock (Antigravity's RoadLab benchmark held it while these docs were written).
2. **Offline, in parallel (done now)**: reference analysis (01), audit (02), separation (03), contract (04), factory (05), asset reuse (06),
   gaps (07), streaming (08), LOD/HLOD (09), lighting (10), camera (11), profiles (12), dependency graph (13), validation plans (14–17).
3. **Premium PG reference** (isolated, doc 18):
   a. `arch_kit`: `inner_faces` off for buildings with interiors; `build_structure` / `build_finishing` split; neighbourhood split.
   b. Master materials (doc 07) + MIs; FaçadeFactory, CeilingFactory, FloorFinishFactory, Door/Window assemblies, Kitchen, Bathroom,
      Wardrobe, StaircaseFinish, Electrical, RooftopUtility, Neighbourhood, LightingProfile.
   c. Contract schema v2 fields (room functions, assemblies, finish offsets) — PG contract version stays 1 unless an aperture changes.
   d. `ATricityBuildingInterior` lifecycle + profiles (C++), interior exposure volume, camera modes (C++).
   e. Build in `EOW_PremiumLab`; validate after reload; captures; runtime tests; patch matrix; performance.
4. **Stop at the premium PG approval gate** (doc 18).

## Key findings driving the work (doc 01/02)
- Separation plumbing is complete and verified at package level, but structure/finishing are one mesh, exterior paint covers interior
  wall faces (red corridor), neighbourhood elements sit inside the exterior mesh, and there are no doors/ceilings/finishes/kitchen/bath.
- Lighting: blown-out corridor + black rooms + red mission light on the façade; camera clipping in the corridor.
- The project already owns most needed assets (PG kit, Megascans marble/slate/teak, FreeFurniturePack modern set) — new geometry is
  mostly procedural; no purchases needed so far.

## Restrictions honoured
UE 5.3.2 only; no External Data Layers; no monolithic interior+exterior mesh; interiors not permanently loaded; mission actors not baked;
no furniture in HLOD; master map untouched; no mass rebuild; footprints, contracts, overrides, determinism, validate-before-promote and
checkpoints preserved; Road Solver V3 untouched (driveway portals coordinated through the change registry); shared Unreal lock respected.
