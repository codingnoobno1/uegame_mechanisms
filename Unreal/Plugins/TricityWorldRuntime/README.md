# Tricity World Runtime

Runtime-only plugin for shared World Partition readiness checks. It deliberately does **not** own content generation, PCG placement, HLOD baking, or map migration.

## Readiness query

Use `UTricityWorldReadinessSubsystem::Evaluate` from a game/PIE world with:

- a stable feature ID;
- the required runtime Data Layer asset and minimum Data Layer/cell state;
- a world-space location, radius, and optional target-grid names;
- optional required actors and expected-actor collision traces.

The query fails closed if the world, World Partition, Data Layer manager/instance, spatial cells, required actors, or collision probes are missing/not ready. An empty grid list queries all grids intersecting the supplied spatial volume. It does not request streaming; the player and configured World Partition sources remain responsible for making cells resident.

Plugins can bind to `OnReadinessChanged`. It broadcasts only when a stable feature ID changes between a failure reason and ready, avoiding per-frame notification spam. Domain modules should depend on this plugin; this plugin must not depend on domain plugins.

## Current integration

The existing `UTricitySectorStreamingSubsystem` now uses this evaluator for the sector near-layer handoff. It probes a radius derived from `NearSwitchM` around the player camera and can restrict checks with `ATricitySectorAnchor::ReadinessTargetGrids`. The legacy actor remains a prototype; this integration does not yet gate vehicle movement, mission admission, or teleport release on collision probes.

`UTricityPredictiveStreamingSourceComponent` is an optional component for a player or vehicle pawn. Configure `TargetGrids` explicitly, add it to the pawn, and tune speed threshold, lead time, lead clamp, radius, and cone. It disables itself at low speed or with no target grids. Profile it with the actual grid names and packaged route before selecting final ranges.

## Verification boundary

UE 5.3.2 `amityhorrorEditor Win64 Development` build passed after the initial integration. No PIE/package runtime test has been performed yet. Continue with collision-probe integration, data/geography gates, and packaged streaming tests before treating this as launch-ready.
