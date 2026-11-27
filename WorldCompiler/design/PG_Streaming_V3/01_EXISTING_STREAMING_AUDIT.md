# 01 · Existing streaming audit (code read 2026-11-26)

`source/amityhorror/TricityBuildingInterior.cpp` (original kept in `Saved/TricityBackups/2026-11-26_streamingV3/*.orig`):
| Aspect | Found (VERIFIED) | Consequence |
|---|---|---|
| placement | `ULevelStreamingDynamic::LoadLevelInstanceBySoftObjectPtr(this, InteriorLevel, GetActorLocation(), GetActorRotation())`; streamer spawned at `(x*100, -y*100, 0)`, interior mesh at the level origin | in place, origin applied once — correct |
| demand | `GetFirstPlayerController()` camera distance to `FocusPoint` | single-player only; a dedicated server has no camera → never loads server collision; listen server follows only the host |
| thresholds | `LoadRadius` 4500 / `UnloadRadius` 6000 cm (spawned values), immediate unload | no hold time; observed load 4–22 m, unload > 60 m |
| readiness | none — `IsLevelLoaded && IsLevelVisible` only | entry possible before collision exists |
| entrance | open doorway, no barrier | possible fall into an empty shell if loading fails |
| occupancy / mission | none | interior can unload with a player inside (camera > 60 m in third person is unlikely but possible via spectator/teleport) |
| window proxies | none | unloaded interiors look empty/dark |
| glass | `Glass` = opaque `M_OWS_Facade` instance, single outward face (`arch_kit._opening`) | from inside: an unglazed hole (world visible, no glass); from outside: black panel |
| jambs/sills | wall pieces skip their end faces (`s1/s3`) at openings | open wall cavity at every opening (light leak) |
| inner faces | `Plaster` slot = exterior palette | exterior paint indoors |
WP: interiors are level instances, not WP actors → never HLOD sources (correct). World streaming source = player controller, so the
surrounding cells stay loaded while indoors (doc 06).
