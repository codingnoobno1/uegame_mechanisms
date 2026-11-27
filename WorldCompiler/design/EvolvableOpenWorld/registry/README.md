# EvolvableOpenWorld registry (live data, not proposals)

| File | What | Regenerate with |
|---|---|---|
| `version_registry.json` | one entry per component (exterior, interior, aperture contract, kit, material package, terrain reference, locked user content) with version, status, owner, asset paths, content hash and on-disk SHA-256 | `scripts/build_version_registry.py` |
| `change_registry.jsonl` | append-only log of changes (who, what, dirty set, run id) — shared with Antigravity (doc 28) | append only; never rewrite lines |
| `aperture_contracts/*.json` | interior–exterior contracts: floors, rooms, apertures, vertical links, entries, envelope hash | `ows_arch/aperture_compiler.py` |
| `aperture_contracts/contracts_report.json` | per-contract summary + validation issues | same |

Rules: regenerate rather than hand-edit; a contract's `exterior_envelope_hash` changing means a coordinated exterior + interior change (doc 12);
components with `locked_manual: true` are never written by generators.
