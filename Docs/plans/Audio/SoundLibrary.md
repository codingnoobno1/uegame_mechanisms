# Audio — Organized Library Tree & Licensing Ledger

- Directory hierarchy created under `Content/Tricity_UT/Audio/` (`Ambience/*`, `Characters/*`, `Vehicles/*`, `Buildings/*`, `Shops`, `Water`, `Boats`, `Weapons`, `Horror`, `UI`, `Phone`, `Music`).
- Machine-readable catalog: [`Content/Tricity_UT/Audio/audio_library_registry.json`](file:///D:/uegame/amityhorror/Content/Tricity_UT/Audio/audio_library_registry.json).
- **Licensing Policy:** Only **`CC0`** (Kenney.nl, verified Freesound CC0, original synthesis) and **`CC-BY`** (with mandatory credit entry in `Credits` screen & registry) are permitted. **`CC-BY-NC`** and ripped proprietary audio are strictly banned.
- **Optimization:** Concurrency pools (`Footsteps=6`, `Vehicles=8`, `Ambience=6`, `UI=4`, `Weapons=8`), voice virtualization (`PlayWhenSilent` only for continuous loops), distance culling, lazy `TSoftObjectPtr<USoundBase>` loading.
