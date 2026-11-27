# Audio — 10-Surface Physical Material Footsteps

- AnimNotify / locomotion step hook queries `FHitResult::PhysMaterial` → maps to `ETricityAudioSurface` (`Asphalt`, `Concrete`, `Tiles`, `Grass`, `Soil`, `Mud`, `Gravel`, `Wood`, `Metal`, `ShallowWater`).
- Selects non-repeating variation (`>= 4` clips per surface, randomized pitch `0.94–1.06`, velocity-scaled gain, wet monsoon layer boost when `MPC.RoadWetness > 0.4`).
