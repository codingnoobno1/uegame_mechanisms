# 01 · GTA V and large open-world research → principles for Tricity

Labels: **[DOC]** stated in a public page read this phase (URL given) · **[COMM]** community reverse-engineering documentation ·
**[USER]** the user's own observation · **[INF]** our inference · **[PROP]** proposed Tricity implementation · **[ENG]** verified in the installed UE 5.3.2 source/headers.
We have no access to Rockstar's engine; nothing here is a claim about its implementation beyond what the cited pages say.
No Rockstar geometry, textures or code is used or proposed.

Sources read this phase: CodeWalker README <https://github.com/dexyfex/CodeWalker>, Sollumz README <https://github.com/Sollumz/Sollumz>,
Cfx.re asset manual part 4 <https://docs.fivem.net/docs/assets-manual/beginner-series/part-4/> and part 6 (LODs)
<https://docs.fivem.net/docs/assets-manual/beginner-series/part-6/>. Epic's documentation host refused every connection this phase
(14 attempts, ECONNRESET), so UE facts come from the installed engine source **[ENG]** and the 5.3 pages read in Phase 2.5
(`OpenWorldStreaming/03_UE53_COMPATIBILITY_MATRIX.md`). The GTA San Andreas study is in `OpenWorldStreaming/01_GTA_SAN_ANDREAS_TECHNICAL_RESEARCH.md` and is not repeated.

## 1. What the public material says (GTA V formats, as used by the modding community)
| Concept | Statement | Label |
|---|---|---|
| Placement vs definition | "Archetypes define objects that are placeable, and Entities define where those objects are placed to make up the world." `.ytyp` = group of archetypes; `.ymap` = map data with entities. | [COMM] CodeWalker |
| LOD hierarchy lives in placement data | "The EntityData contained within the MapData (.ymap) files forms the LOD hierarchy." Roots are "a small number of large models"; each level splits into smaller, more detailed objects; "up to 6 levels of detail". | [COMM] CodeWalker |
| Selection rule | the viewer recurses from the roots and switches to the children when the camera is closer than the LOD distance | [COMM] CodeWalker |
| Parent/child fields | entity fields `LodLevel` (e.g. `LODTYPES_DEPTH_HD`, `LODTYPES_DEPTH_LOD`), `LodDist`, `ChildLodDist`, `ParentIndex`, `NumChildren`, flag "LOD in Parent Map"; a LOD parent sits at the same position as its HD child and its `ChildLodDist` equals the child's `LodDist` | [COMM] Cfx part 6 |
| Highest detail | `ORPHANHD` is the highest LOD | [COMM] CodeWalker |
| Drawables | `.ydr` drawable "up to 4 LODs of a model"; `.ydd` drawable dictionary; `.yft` fragment (drawable + physics metadata); `.ytd` texture dictionary | [COMM] CodeWalker |
| Collision is separate | `.ybn` bounds hold collision; "The collision mesh data for the world is stored in Bounds files." | [COMM] CodeWalker |
| Not covered by the pages read | interior MLO rooms/portals/entity sets, streaming extents, DLC `content.xml`/`setup2.xml`, `.ynv` navmesh | — (left UNVERIFIED; not used as evidence) |
| Distant mountains look simplified | the user saw lightweight distant representations in the archives | [USER] — consistent with the LOD-root description above [INF] |

## 2. Why these systems scale (inference)
1. **Identity ≠ geometry** [INF]: an archetype is defined once and placed many times; a placement record can change without touching
   the model and vice versa → independent updates of *where* and *what*.
2. **Hierarchy in placement data** [INF]: low-detail parents represent groups of children; swapping is a distance rule on the parent.
   The far world costs a few large draws, which is exactly the draw-call problem measured in Phase 3A (102 buildings at LOD3 still ≈1,500 draws).
3. **Collision and visuals are separate files** [COMM→INF]: gameplay can load collision for a place without its detailed visuals and
   the reverse; graphics settings never change physics.
4. **Update packs override data files** [INF, UNVERIFIED for GTA V]: content added later replaces or adds placement/definition files
   rather than rebuilding the world.

## 3. Translation to UE 5.3.2 (proposed)
| GTA V concept | UE 5.3.2 equivalent | Status in the installed engine |
|---|---|---|
| Archetype (definition) | Static mesh / Blueprint class + **Tricity BuildingDefinition data** (registry) | [ENG] standard |
| Entity (placement) | WP external actor (One File Per Actor) referencing the definition | [ENG] OFPA in use by `Tricity_Master` (3,416 external actors, Phase 2.5 audit) |
| HD/LOD/SLOD parents | per-mesh LOD0–3 + **WP HLOD layers** with `ParentLayer` (Instancing / MeshMerge / MeshSimplify / MeshApproximate / Custom) | [ENG] `HLODLayer.h` enum; HLOD actor carries `GetHLODHash()` |
| Super-low regional roots | **R0/R1 proxies**: non-spatially-loaded (`bIsSpatiallyLoaded = false`) actors or a top HLOD layer | [ENG] property exists |
| Separate collision (.ybn) | separate collision representation + streaming sources that target specific grids (`EStreamingSourceTargetBehavior` Include/Exclude grids) | [ENG] |
| Interior (MLO) | **dynamic interior level** loaded at the building transform (`ULevelStreamingDynamic::LoadLevelInstanceBySoftObjectPtr`) — already used by PG_001 via `ATricityBuildingInterior` | [ENG] + VERIFIED in PGFactory runs |
| DLC override packs | release chunks (Primary Asset Label `ChunkId`), pak/IoStore, `-generatepatch`, BuildPatchTool | [ENG] `PrimaryAssetLabel.h`, `BuildPatchTool.exe` present |

## 4. What we will NOT copy
- No per-window live portals (MLO-style room/portal visibility is unnecessary for PGs whose interiors stream in place).
- No six-level hierarchy everywhere: small buildings stop at R3–R5 (doc 08).
- No Rockstar file formats, assets or tools in the pipeline. CodeWalker/Sollumz are studied as format documentation only.
