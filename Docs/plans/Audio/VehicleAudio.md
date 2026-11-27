# Audio — Chaos Vehicle Audio Integration

- Hooks directly into existing `AWheeledVehiclePawn` / `UChaosWheeledVehicleMovementComponent` telemetry (`EngineRPM`, `Throttle`, `Brake`, `CurrentGear`, `SpeedKmh`, `WheelSlip`).
- Drives MetaSound multi-RPM engine loop blending, gear-shift transients, dry/wet tyre roll & skid sounds, door open/close events, collision impact intensity scaling, and an interior cabin low-pass filter (`LPF 2.4 kHz`) when the player camera is inside the cabin.
