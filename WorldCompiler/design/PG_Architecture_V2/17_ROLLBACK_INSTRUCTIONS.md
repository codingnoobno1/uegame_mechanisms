# 17 · Rollback instructions

| What | Checkpoint | Rollback |
|---|---|---|
| Shipping release + project cooked data before the pipeline split | `D:/uegame/amityhorror_build/Checkpoints/20261126_pre_shipping_split/` (11,551 files, 4.74 GB) | copy `Sukhna_Shipping/` and `Saved_Cooked_Windows/` back; restore `build_windows_sukhna_shipping.ps1.orig` |
| installed baseline for patch tests | `D:/uegame/amityhorror_build/Installed/B1_pristine` (never modified; snapshot `B1_pristine.snapshot.json`) | delete `*_P.*` containers from a patched copy, or re-copy the pristine folder |
| building assets (exterior/interior meshes) | stage → validate → promote keeps the previous production asset until promotion; manifest records the last validated run | re-run the batch for the previous component version from the registry (deterministic) |
| aperture contract | `registry/aperture_contracts/history/<id>_v<n>.json` | restore the archived version, rebuild dependents (doc 13) |
| furniture / lighting / finishing / HLOD / neighbourhood packages | `registry/<kind>/<id>_v<n>.json` (all versions kept) | rebuild the interior level / layers from the previous version |
| overrides | `registry/overrides/<id>.json` (version field; change registry records each value) | write the previous field values back, rebuild the exterior |
| premium PG reference | built under its own reference ID/map (doc 18); production pilot assets untouched | delete the reference assets/map |
The change registry is append-only; a rollback is itself a new recorded change.
