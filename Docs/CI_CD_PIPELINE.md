# Tricity Mechanisms CI/CD Pipeline

## What Runs Automatically on GitHub-Hosted Cloud Runners (Free Tier)

Every `push` (`main`, `feat/**`, `ci/**`, `fix/**`) and `pull_request` runs three automated jobs:

1. **C++17 Domain Kernel (`cpp17-domain-kernel`)** — Matrix on `ubuntu-latest` (`g++ -std=c++17 -Wall -Wextra -Werror`) and `windows-latest` (MSVC `cl /std:c++17 /W4 /WX`). Compiles and executes [`tests/cpp/test_tricity_domain_kernel.cpp`](../tests/cpp/test_tricity_domain_kernel.cpp) directly against `Unreal/Plugins/TricityCore/Source/TricityCore/Public/TricityDomainKernel.h` (Inventory anti-dupe/transfer, Adaptive Quality hysteresis, Weapon fire/reload authority, and 10-state Call Lifecycle + handoff).
2. **Unreal Descriptors, UHT Rules & Repo Hygiene (`unreal-uht-and-hygiene`)** — Runs [`scripts/ci_validate_unreal_repo.py`](../scripts/ci_validate_unreal_repo.py) across `amityhorror.uproject`, all 30 first-party `.uplugin` manifests, `ExternalPlugins/MultiplayerSessions`, every `Build.cs`, every `.h`/`.cpp` UHT `#include "*.generated.h"` ordering and RPC `_Implementation` match, delimiter balance, binary/size limits (`<= 2 MB`, no `.uasset`/`.umap`/`.dll`), and secret scanning.
3. **WorldCompiler Python Syntax & Unit Tests (`worldcompiler-python-tests`)** — Syntax-checks all Python modules under `WorldCompiler/` and runs the 7 self-contained `unittest` suites (`58` tests) that do not require gitignored `WorldData/` or external `AssetPipeline/` artifacts.

## Full Unreal Engine 5.3 UBT Compilation

Standard GitHub-hosted runners do **not** ship with Unreal Engine 5.3.2 (~35 GB licensed SDK). To run full Unreal Header Tool + UnrealBuildTool compilation directly from GitHub Actions:

1. In GitHub: **Settings -> Actions -> Runners -> New self-hosted runner (Windows x64)**.
2. Register your Windows dev machine with custom label `ue53` so its labels include `[self-hosted, windows, ue53]`.
3. Open **Actions -> Tricity Mechanisms CI/CD -> Run workflow** and enable **`run_ue53_ubt = true`**.

The job respects `D:\uegame\UNREAL_EXCLUSIVE.lock` automatically so it will never collide with a running Unreal Editor session.
