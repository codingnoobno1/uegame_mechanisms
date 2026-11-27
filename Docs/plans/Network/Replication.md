# Network — Unreal Gameplay Replication Rules

- Inventory uses `FFastArraySerializer` delta replication (`COND_OwnerOnly`); equipment & animation state replicate via lightweight `UPROPERTY(ReplicatedUsing=...)` structs; environment weather uses `FTricityReplicatedEnvironmentState`.
