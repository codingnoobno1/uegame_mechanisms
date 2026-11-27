# Testing — Runtime Regression & Backup/SCM Strategy (Milestone C18)

- **Source Control Strategy:** Initialize local Git repository with `.gitignore` excluding `Binaries/`, `Intermediate/`, `Saved/`, `DerivedDataCache/`, and `Content/` binary packs (`75.73 GB`); track `Source/`, `Staging/`, `Plugins/*/Source/`, `WorldCompiler/` scripts & JSON registries, `docs/`, `Servers/`, `Apps/` in Git; evaluate Perforce (Helix Core) or Git LFS for curated `.uasset`/`.umap` binaries under `Content/Tricity_UT/`.
- **Crash Recovery & Backups:** Snapshot `amityhorror.uproject`, `Config/`, and `Source/` before every plugin enable/compile batch; maintain `UNREAL_EXCLUSIVE.lock` and SHA-256 baseline manifests.
- **Runtime Regression:** Retain 15/15 Sukhna drive tests + Phase 3B Two-Tile seam tests + Milestone C19 16-step `Tricity_GameplayLab` integration script.
