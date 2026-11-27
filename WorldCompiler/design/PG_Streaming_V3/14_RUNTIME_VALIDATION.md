# 14 · Runtime validation (window visibility tests A–H) — pending the lab

Harness: `UTricityDriveTestSubsystem` specs (views / walk / drive; works in packaged builds) + `run_pkg_test.ps1` (packaged) and
`run_ows_test.ps1` (editor `-game`). Direct Unreal screenshots (`FScreenshotRequest`), never phone recordings.
| Test | Procedure | Pass condition |
|---|---|---|
| A | park the Chaos vehicle at the lab parking spot; walk in; view from bedroom window | the same vehicle visible through the window (screenshot outside + inside) |
| B | move the vehicle (scripted drive) while the camera views from the window | position changes between frames |
| C | change time of day inside (`TricityEnvironmentSubsystem` profile) | sun direction/colour consistent outside and through the window; daylight patch moves on the floor |
| D | walk bedroom → balcony door → balcony | no map change, no teleport; streamer stays Occupied |
| E | exit; drive to 80 m | proxies visible after `UnloadRequested`, no hole or pop |
| F | beyond 70 m + 10 s | state Unloaded, exterior unchanged, memory drops |
| G | return | reload at identical transform (furniture positions compared) |
| H | listen server + client: A inside, B outside | both see each other; each client's interior state independent |
Required screenshots (approval boundary): same parked vehicle from (1) outside the PG, (2) inside a bedroom through the window,
(3) the balcony, (4) outside after exiting.
Known issue to clear first: in the patched B1 install the views spec ended during its second view (doc 16).
