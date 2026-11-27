# Rendering — 7 Verified Graphics Profiles & 19 Settings

| Setting (19 Total) | UE 5.3.2 CVar / API | Android Low | Android Med | Win Low | Win Med (Default) | Win High | Win Epic | Win Cinematic |
|---|---|---|---|---|---|---|---|---|
| 1. Display Resolution | `UGameUserSettings::SetScreenResolution` | Native | Native | `1280×720` | `1920×1080` | `1920×1080` | `1920×1080` | `2560×1440` |
| 2. Window Mode | `UGameUserSettings::SetFullscreenMode` | Fullscreen | Fullscreen | WindowedFull | WindowedFull | WindowedFull | WindowedFull | Fullscreen |
| 3. Frame-Rate Limit | `t.MaxFPS` / `SetFrameRateLimit` | `30` | `60` | `60` | `60` | `60` | `0` | `0` |
| 4. VSync | `r.VSync` | `0` | `0` | `0` | `0` | `0` | `0` | `1` |
| 5. Resolution Scale | `r.ScreenPercentage` | `65%` | `80%` | `75%` | `90%` | `100%` | `100%` | `100%` |
| 6. Anti-Aliasing | `r.AntiAliasingMethod` | `0` (Off) | `1` (FXAA) | `1` (FXAA) | `2` (TAA) | `4` (TSR) | `4` (TSR) | `4` (TSR) |
| 7. Texture Quality | `sg.TextureQuality` + `r.Streaming.PoolSize` | `0` (`512 MB`) | `1` (`1024 MB`) | `1` (`1536 MB`) | `2` (`2560 MB`) | `2` (`3584 MB`) | `3` (`4608 MB`) | `3` (`5120 MB`) |
| 8. View Distance | `sg.ViewDistanceQuality` | `0` | `1` | `1` | `2` | `2` | `3` | `3` |
| 9. Shadow Quality | `sg.ShadowQuality` + `r.Shadow.Virtual.Enable` | `0` (CSM) | `1` (CSM) | `0` (CSM) | `1` (CSM) | `2` (VSM) | `3` (VSM) | `3` (VSM) |
| 10. Foliage Quality | `sg.FoliageQuality` | `0` | `1` | `1` | `2` | `2` | `3` | `3` |
| 11. Effects Quality | `sg.EffectsQuality` | `0` | `1` | `0` | `1` | `2` | `3` | `3` |
| 12. Post-Processing | `sg.PostProcessQuality` | `0` | `1` | `0` | `1` | `2` | `3` | `3` |
| 13. Reflections | `r.ReflectionMethod` (`0/1/2`) | `0` (Env) | `2` (SSR) | `2` (SSR) | `2` (SSR) | `1` (Lumen) | `1` (Lumen) | `1` (Lumen) |
| 14. Global Illumination | `r.DynamicGlobalIlluminationMethod` (`0/1/2`) | `0` (Off) | `0` (Off) | `0` (Off) | `0` (Off) | `1` (Lumen) | `1` (Lumen) | `1` (Lumen) |
| 15. Water Quality | `r.Water.SingleLayer` + `tricity.WaterQuality` | `0` (Opaque) | `1` (Simple) | `1` (SLW Low) | `2` (SLW Med) | `2` (SLW Med) | `3` (SLW High) | `3` (SLW High) |
| 16. Motion Blur | `r.MotionBlurQuality` (`0..4`) | `0` | `0` | `0` | `0` | `2` | `3` | `4` |
| 17. Ambient Occlusion | `r.AmbientOcclusionLevels` (`0..3`) | `0` | `1` | `1` | `2` | `2` | `3` | `3` |
| 18. Volumetric Fog | `r.VolumetricFog` (`0/1`) | `0` | `0` | `0` | `0` | `1` | `1` | `1` |
| 19. Cloud Quality | `r.VolumetricCloud` + `r.VolumetricCloud.ViewRaySampleMaxCount` | `0` (Sky) | `0` (Sky) | `0` (Sky) | `1` (`64`) | `1` (`96`) | `1` (`128`) | `1` (`192`) |

Platform capability guard: Lumen GI/Reflections and VSM are hidden/clamped off on `Android ES3.1/Mobile` targets so no dead/broken options are ever exposed.
