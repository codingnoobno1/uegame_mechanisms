# Testing — Multi-Layer Automated Verification Strategy

1. **Offline Python Tests (`WorldCompiler/tests/`):** `68+` unit tests (geo, terrain, `Compiled_v2`, PBR pipeline, incremental lock, map tile/A* navigation).
2. **Native C++17 Domain Unit Tests (`Staging/Phase3C_Plugins/Tests/tricity_domain_tests.cpp`):** Compiled & executed directly via LLVM `clang++` — proves inventory pickup/split/capacity/invalid-ID/anti-duplication/concurrent-transfer/save-reload, weapon cooldown/reload/authority, adaptive rendering hysteresis, A* playable-bounds routing, and 10-state call lifecycle + handoff rollback!
3. **Flutter Companion Tests (`Apps/TricityCompanion/test/`):** Executed live via `flutter analyze` & `flutter test`.
4. **Go Gateway Tests (`Servers/TricityGateway/tests/gateway_test.go`):** Auth, pairing, call lifecycle, idempotency, race-free accept, handoff + rollback, WebSocket signaling, rate limit, AI NPC fallback (`go test ./...` once Go SDK installed).
5. **UE 5.3.2 Automation Tests (`Automation RunTests Tricity`):** Included in `Staging/Phase3C_Plugins/` and executed once `UNREAL_EXCLUSIVE.lock` is free.
