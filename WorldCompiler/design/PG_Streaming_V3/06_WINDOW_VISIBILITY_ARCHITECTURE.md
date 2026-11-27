# 06 · Window visibility architecture (the real world through real openings)

Because interiors stream **in place**, the outside — roads, parked and moving cars, neighbours, trees, weather, sun — is the same world
the player stands in. Nothing is duplicated. Conditions:
1. **The opening is an opening.** Exterior glazing = `GlassClear` (translucent, double-sided, no opaque shadow), doc 04. The old opaque
   `Glass` was a black panel from outside and invisible (culled) from inside.
2. **No interior geometry closes it.** Finishing linings stop at the reveal; furniture keeps window clearance.
3. **The surroundings stay loaded.** The WP streaming source is the player controller indoors and outdoors. With the RoadLab grid
   (128 m cells, 768 m range) everything within ~768 m stays loaded at its normal LOD/HLOD. For maps with short ranges the fallback is a
   `UWorldPartitionStreamingSourceComponent` on the building, enabled only while Occupied (proposed; to be measured, not assumed).
4. **Daylight.** One world sun/sky; translucent glass casts no opaque shadow, so sunlight enters through windows; interiors add only
   local lights and a bounded post-process volume — no second sun.
5. **Real time.** Moving cars are the same actors, so the view updates live (tests A/B, doc 14).
Not used for loaded interiors: SceneCapture, static images, fake backgrounds.
