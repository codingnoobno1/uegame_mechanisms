# Map — Waypoints, Mission Markers & POI Search

- Supports 1 player custom waypoint + unlimited mission/landmark/vehicle markers stored in `UTricityMapDataSubsystem` and persisted in `UTricitySaveGame`.
- Custom waypoint placement checks `playable_bounds.json` and snaps to nearest playable road node (displaying an honest "Outside Playable Area" warning when clicking uncompiled Tricity sectors).
