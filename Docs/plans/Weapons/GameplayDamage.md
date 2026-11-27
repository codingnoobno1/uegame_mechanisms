# Weapons — Abstract Ammunition, Cooldowns & Gameplay Damage

- Consumes abstract game ammunition from `UTricityInventoryComponent` on reload (`AmmoItemId`), enforces strict server-side `FireCooldownSec`, applies standard `UGameplayStatics::ApplyPointDamage` / gameplay damage events, and emits `Tricity.Event.Weapon.Fired` & `Impact` tags for `TricityAudio` and VFX.
