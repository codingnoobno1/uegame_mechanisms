# Tricity Taxi Missions

Reusable taxi mission flow for Unreal Engine 5.3. The runtime plugin depends on `TricityMobility`
for legal motor-lane routing and does not depend on Chaos Vehicles, the game's vehicle pawn, UI,
economy, or passenger animation systems.

## Integration

1. Ensure the world registers its `UTricityRoadGraphAsset` with `UTricityMobilitySubsystem`.
2. Add `UTricityTaxiVehicleComponent` to a vehicle actor, or implement
   `ITricityTaxiVehicleInterface` in the vehicle plugin. The interface supplies availability and
   speed, receives route waypoint updates, and receives passenger state changes.
3. Add `UTricityTaxiStopComponent` to curbside pickup and destination actors. Set unique stop IDs,
   names, radii, and pickup/dropoff permissions. Stops must be near legal motor lanes.
4. From Blueprint or C++, call `StartMission(Vehicle, Pickup, Destination, Error)` on the world
   `UTricityTaxiMissionSubsystem`. Follow `OnMissionChanged`; when state reaches
   `ReadyForPickup` or `ReadyForDropoff`, call `ConfirmStop` from the driver's interact action.
5. Use `ITricityTaxiVehicleInterface::OnTaxiRouteUpdated` to drive GPS guidance or a vehicle
   autopilot. `FTricityTaxiRoute` contains lane IDs and world-space waypoint positions in cm.

## Current boundaries

- Mission phases are server/authority-owned; the subsystem rejects client-side mission starts.
- Fare is reported on the mission snapshot only. An economy plugin can award `FinalFare` when the
  state becomes `Completed`.
- This framework does not spawn passengers, perform enter/exit animation, or create UI; those are
  deliberate integration points for future passenger, animation, phone, and economy plugins.
- Stops are assumed to be placed at safe curb pull-ins; route lanes guide the vehicle along the
  road graph but do not provide a curbside pull-in trajectory.
