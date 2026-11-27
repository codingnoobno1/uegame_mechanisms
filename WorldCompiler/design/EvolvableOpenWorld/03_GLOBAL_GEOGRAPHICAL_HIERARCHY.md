# 03 · Global geographical hierarchy (W2)

Contract: `contracts/world_hierarchy_schema.json`. The 1,008 m macro-tile lattice and its half-open ownership rules are kept **unchanged**
(Antigravity contract, `TricityMasterArchitecture/03_MACRO_TILE_LATTICE.md`). New levels sit *inside* or *beside* it; none replace it.

```
World (tricity)
  Region            region_registry.json  e.g. mohali_82a_amity, chandigarh_sukhna, corridor_amity_to_sukhna, shivalik_foothills (new, terrain-only)
    Sector          optional; city sector or named area (mohali_82a, chd_sector_17, sukhna_lake)
      MacroTile     MT_<x>_<y> 1,008 m (owner of everything by centroid/midpoint rule)
        Neighbourhood   NB_<macro>_<nn>: urban block cluster (urban_block_registry.json), unit for HLOD and daily work
          Street        osm_way_<id> road segment (midpoint rule)
            Plot        PLOT_<building_id> (1:1 with building until cadastral data exists - none today)
              Building  WorldCompiler stable ID (osm_way_*/ovt_*), landmarks LM_*
                Exterior / Interior / Floor / Room / InteractiveEntity   (only where the class needs them)
```

## Which levels each geography uses
| Geography | Uses | Skips |
|---|---|---|
| Urban residential (82A south) | all levels | Plot is derived only |
| Commercial (SCO rows, Bestech) | Region…Building, Floor for selected floors | Room except mission floors |
| Industrial (JLPL 82) | Region…Building (exterior-only) | Interior… |
| Sukhna Lake | Region, Sector, MacroTile, Neighbourhood (promenade, boating, garden zones), landmark buildings | Plot |
| Shivalik foothills / forest | Region, MacroTile (where on the lattice), **ForestSection** (252 m component) | Neighbourhood…Room |
| Intercity corridors / Airport Road | Region, MacroTile, Street | Neighbourhood optional |
| Roadside utility shed (B0) | …Building | Exterior is the whole building; no floors/rooms |
| Corporate headquarters (B5) | …Building, Exterior, Interior zones, Floor, Room for mission floors | — |

## Integration of the 1,008 m lattice with smaller units
- **252 m component quantum** (4 × 4 per macro tile) = terrain component and the default **ForestSection**/**development cell** for non-urban areas.
- **Neighbourhood** = block cluster; may straddle macro tiles; owned by the tile holding its centroid (same half-open rule).
- **Runtime streaming cells** (64–256 m) are *not* lattice levels (doc 04).
- Regions beyond the lattice (the Shivalik skyline ring) are allowed as **terrain-only regions** with R0/R1 representations but no ownership of gameplay content.

## Deterministic ownership
| Level | Rule |
|---|---|
| Building | macro tile containing the corrected centroid, half-open `[min,max)` (existing) |
| Road segment | macro tile of the segment midpoint (existing) |
| Junction | node position (existing) |
| Neighbourhood | tile of the cluster centroid; members keep their own tile |
| Interior/Floor/Room | parent building (never re-owned by geography) |
| Terrain seam | both tiles sample the identical global halo (existing) |
