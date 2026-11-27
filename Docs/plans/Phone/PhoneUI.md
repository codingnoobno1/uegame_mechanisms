# Phone — In-Game Tricity Smartphone Interface (Milestone C11)

- Implemented as modular Slate/CommonUI widgets (`UTricityPhoneSubsystem` on `PhoneOverlay` layer) — **NOT** a static baked phone screen image.
- **11 Required Applications:** `Contacts`, `Dialer`, `Calls`, `Recent Calls`, `Messages`, `Map` (routes to `FullScreenMap` via event bus), `Missions`, `Vehicle Info`, `Player Profile`, `Accommodation (PG)`, `Settings`.
- Supports open/close slide animation, walking while open (auto-stows during combat/high-speed driving > 40 km/h), incoming/outgoing call banners, mute, speaker toggle, connection & reconnect badges.
