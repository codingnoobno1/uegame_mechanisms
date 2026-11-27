# Phone — 10-State Authoritative Call Lifecycle

- Exact shared state machine across Unreal `TricityPhone`, Go `TricityGateway`, and Flutter `TricityCompanion`:
  `Created → Ringing → Accepted → Connecting → Connected ↔ Reconnecting → Ended` (plus terminal states `Rejected`, `Missed`, `Failed`).
- Transitions are authoritative on `TricityGateway`, idempotent (duplicate `accept`/`end` returns current state safely), and prevent simultaneous conflicting acceptance across multiple paired devices.
