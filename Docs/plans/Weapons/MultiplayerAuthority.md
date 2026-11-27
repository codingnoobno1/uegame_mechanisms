# Weapons — Server-Authoritative Validation

- Clients request `Server_RequestFire` / `Server_RequestReload` / `Server_SetAiming`; server verifies equipped item validity, cooldown timestamp (`WorldTime >= NextFireTime`), magazine `> 0`, and line-of-sight range before decrementing ammo and dispatching damage + multicast visual/audio cues.
