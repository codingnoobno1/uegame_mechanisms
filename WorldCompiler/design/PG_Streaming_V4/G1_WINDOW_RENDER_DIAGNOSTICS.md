# G1 — Grey portal window: rendering pipeline diagnosis

Labels: **VERIFIED** (seen in a log, file or screenshot, with the path given), **INFERRED** (follows from verified facts),
**PENDING** (needs the V4.1 run). Evidence before the fix comes from run `D:/uegame/amityhorror_build/V4_G1/run_134413`.

## Summary

The window was never broken as a material or a render target. It showed a **live capture of the wrong thing**:
the capture's clip plane was silently ignored, because the project does not enable `r.AllowGlobalClipPlane`. The mapped
camera sits as far *behind* the exterior window as the player stands in front of the interior window (10.5 m in the run),
which is inside or behind the 8 × 10 m building. So the capture filmed the building's own pale plaster walls.

## Stage findings

| Stage | Check | Result | Evidence |
|---|---|---|---|
| W1 surface | Is the grey rectangle the portal surface? | **VERIFIED yes.** The rectangle in the wall aperture has a plaster grain, so it shows sampled texture, not a flat colour. | `walk/shots/G1_walk_in_window_out_G1_05_at_window.png` |
| W1 surface | Plane orientation | **INFERRED OK.** Plane faces +Z; pitch 90 turns the normal to −X, towards the viewer (anchor +X points away from the viewer). | `TricityPortal.cpp` BeginPlay |
| W2 binding | Material / MID / `PortalRT` | **PENDING** explicit log (added). INFERRED working, because the surface shows texture detail that changes with the view. | new BeginPlay log line |
| W3 capture | Capture runs | **VERIFIED.** 960 × 540 RGBA16f at 30 Hz; count rises 51 → 752 over 30 s. | `game_g1_walk.log` lines 1218–1252 |
| W3 capture | Camera position | **VERIFIED.** Player 10.48 m in front of the interior window → mapped camera at the same offset behind the exterior window. | same log, `cam(int-local) X=-1048` |
| W3 capture | Raw RT image | **PENDING.** `-TricityPortalDiag=<dir>` now dumps the raw render target to PNG with luminance mean/std, plus an exterior reference capture. | V4.1 run `diag/` |
| W4 material | Graph | **VERIFIED by source.** Unlit; ScreenPosition.ViewportUV → TextureSampleParameter2D `PortalRT` → Emissive. Matches the screen-space design. | `g1_lab_ue.py` `portal_material()` |
| W4 material | Compile errors | **VERIFIED none logged.** Searched the build and runtime logs for `M_TricityPortal` / failed compile. | `g1lab_g1-134209_134211.log`, `game_g1_walk.log` |
| W5 clip plane | Is it active? | **VERIFIED no.** `r.AllowGlobalClipPlane` is not set in any `Config/*.ini`. Without it `bEnableClipPlane` has no effect. **Root cause.** | `grep ClipPlane Config/*.ini` (no matches) |
| W6 streaming | Source ownership | **VERIFIED OK.** `ATricityExteriorStreamingSource` is spawned with `is_spatially_loaded = False`, so it can't unload itself; it enabled on transfer ("ENABLED (1 requests)"). | `g1_lab_ue.py`, log line 1211 |

## Fix (V4.1, `TricityPortal.cpp`)

The global clip plane was deliberately **not** enabled. It adds a vertex-shader cost to every material in the project, needs a
full shader rebuild and re-cook, and lives in a config file that Antigravity's builds share.

1. At BeginPlay the window reads `r.AllowGlobalClipPlane`. The clip plane is used only if it's actually available.
2. Otherwise:
   * **Exterior shell hidden from the capture.** Actors whose primitive bounds contain a point 60 cm behind the exterior window
     (inside the building) are added to `HiddenActors`. This is retried each second until the exterior cells are loaded, and the
     resolved actor names are logged.
   * **Per-frame custom near clip** (`bOverride_CustomNearClippingPlane`) set 2 cm in front of the nearest exterior-window corner
     along the mapped view axis, so nothing between the camera and the window survives in the window's screen region.
3. Diagnostics (only with `-TricityPortalDiag=<dir>`): material/MID/parameter binding log, raw render-target PNG dumps
   (captures 30, 120, 210, …) with luminance mean, std and max, and one *exterior reference* capture from a camera just
   outside the exterior window.

Known approximation, labelled: for strongly oblique views the near plane is perpendicular to the view axis, not coplanar with
the window. Anything other than the hidden shell between the camera and the window plane could still appear at the window's
edges. An oblique projection matrix (`bUseCustomProjectionMatrix`) is the exact follow-up, and is worth doing only if the
measured screenshots show such artefacts.

## Results after the fix (run `D:/uegame/amityhorror_build/V4_G1/run_v41_140506`)

| Check | Result | Evidence |
|---|---|---|
| Shell resolved | **VERIFIED.** `StaticMeshActor_108` was hidden from the capture once the exterior cells loaded. | `game_g1_walk_v2.log` |
| Raw render target | **VERIFIED: the real street.** The parked car, the moving traffic car, the road and the neighbouring buildings appear, filmed from the mapped camera. Luminance std 0.13–1.17 (it moves with the traffic and the view). | `diag/portal_rt_WIN_001_c0030.png` |
| Exterior reference | **VERIFIED.** An ordinary camera just outside the window shows the same scene. | `diag/portal_rt_WIN_001_exterior_reference.png` |
| Window in the player's view | **VERIFIED: live exterior pixels in the aperture.** Strafed right shows sky over a building roofline; strafed left shows sky and clouds only, so the content depends on the viewing position. | `walk_v2/shots/G1v2_parallax_right_vs_left.png` |

**Correction to the earlier W1 reading.** The large grey rectangle in the old `G1_05_at_window` shot (about 1,100 px wide) is
**not** the portal. It is the window-wall panel. At 10.5 m a 1.5 m aperture covers only about 140 px, and in that shot it sits
directly behind the third-person character. The old window was still showing the building's plaster (root cause above). The
character occluding the window is a test-camera issue, so the v3 walk re-centres and moves to about 3 m from the window for the close-up.

Why the close-up is needed: from 10.5 m away with the camera about 1 m up, rays through a 1.4 m aperture climb above the
parked car (6 m outside, at ground level). Seeing sky and rooftops there is the physically correct result, not a fault.

## Acceptance for this stage (PENDING, V4.1 run)

- RT dump std ≫ the pre-fix flat wall, and it visibly shows the street and the parked car.
- Window crop in the gameplay screenshot matches the RT dump region.
- Strafe-left and strafe-right shots show different occlusion of near versus far objects (parallax).
