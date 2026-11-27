# Tricity Shared Change Tracking (`change_registry.jsonl`)

Append-only JSON Lines ledger shared between **Antigravity** (Roads, Terrain, Hydrology, Streaming) and **Claude** (Buildings, Interiors, Architecture).

## Rules
1. Never truncate or rewrite existing lines — append only.
2. Every offline compiler run, schema change, manual override lock/unlock, or contract bump must append a single JSON object containing `timestamp_utc`, `agent`, `milestone`, `action`, `domain`, `target_paths`, `contract_version`, and `sha256` (where applicable).
3. Respect `locked_manual: true` entries across both agents.
