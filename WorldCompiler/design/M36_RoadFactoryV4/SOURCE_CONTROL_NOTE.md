# M3.6 Source-control note

**Status: resolved. C++ is tracked.**

| Question | Finding (verified with `git ls-files`, `git config core.ignorecase`) |
|---|---|
| Is `Source/` tracked? | Yes. The repository `.gitignore` is a whitelist that admits `source/` (lowercase). With `core.ignorecase=true` on Windows this matches the on-disk `Source/` folder. 44 files under `source/` are tracked (C++ sources, headers, Build.cs). |
| Why did M3.5 say "untracked"? | The audit grepped `git ls-files` output case-sensitively for `Source/`; git stores the paths as `source/...`. The M3.5 docs 00 and 15 are corrected. |
| Local C++ work before M3.6 | The EXP01 sector streaming subsystem (`TricitySectorStreaming.*`) and the EXP01 radar-region edit were on disk but uncommitted. They were committed as a baseline (commit `f16a1a0`) before any M3.6 change, so nothing local was overwritten. |
| Other agents' files | Files modified by other agents (some WorldCompiler scripts and `TricityMultiplayerTests.cpp`) were left unstaged and untouched. |
| M3.6 C++ changes | None. M3.6 is Python (offline factory) plus editor Python (map build), and needs no engine-module change. |

Branch: `feat/m36-road-factory-v4`. Commits: f16a1a0 (C++ baseline), 1e53b44 (offline factory), and the M3.6 Unreal/pilot commit.
