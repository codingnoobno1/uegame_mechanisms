#include "TricityInteriorSubsystem.h"

#include "Components/PrimitiveComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/Level.h"
#include "Engine/LevelStreamingDynamic.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GMADASectorStreamingSubsystem.h"
#include "Scalability.h"
#include "TricityBuildingRegistrySubsystem.h"
#include "TricityInteriorV3Settings.h"
#include "TricityLevelSanitizer.h"

namespace
{
	const FName NearReason(TEXT("near"));
	constexpr float PolicyInterval = 0.2f;
	constexpr float BudgetInterval = 1.0f;
	constexpr double FailedRetrySeconds = 5.0;
	constexpr int32 MaxAttempts = 3;
}

bool UTricityInteriorSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE) && Super::ShouldCreateSubsystem(Outer);
}

void UTricityInteriorSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Collection.InitializeDependency<UTricityBuildingRegistrySubsystem>();
	Super::Initialize(Collection);
	const UTricityInteriorV3Settings* Settings = UTricityInteriorV3Settings::Get();
	Budget.RamPressureFraction = Settings->RamPressureFraction;
	Budget.TextureSoftCapMB = Settings->TextureMemorySoftCapMB;
	VaultUsed.Init(false, FMath::Max(0, Settings->VaultSlots));
}

void UTricityInteriorSubsystem::Deinitialize()
{
	ReleaseEverything(TEXT("deinitialize"));
	if (Reservations)
	{
		Reservations->Shutdown();
		Reservations.Reset();
	}
	Super::Deinitialize();
}

void UTricityInteriorSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	Reservations = MakeUnique<FTricityExteriorReservations>(InWorld);
	bWorldStarted = true;
	bFeatureActive = UTricityInteriorV3Settings::IsFeatureEnabled();
}

TStatId UTricityInteriorSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UTricityInteriorSubsystem, STATGROUP_Tickables);
}

UTricityBuildingRegistrySubsystem* UTricityInteriorSubsystem::GetRegistry() const
{
	UWorld* World = GetWorld();
	return World ? World->GetSubsystem<UTricityBuildingRegistrySubsystem>() : nullptr;
}

void UTricityInteriorSubsystem::SyncFeatureFlag()
{
	const bool bWanted = UTricityInteriorV3Settings::IsFeatureEnabled();
	UTricityBuildingRegistrySubsystem* Registry = GetRegistry();
	if (Registry && Registry->IsFeatureActive() != bWanted)
	{
		Registry->SetFeatureActive(bWanted);
	}
	if (bFeatureActive && !bWanted)
	{
		ReleaseEverything(TEXT("feature_disabled"));
	}
	bFeatureActive = bWanted;
}

void UTricityInteriorSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	SyncFeatureFlag();
	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	if (bFeatureActive)
	{
		if (UTricityBuildingRegistrySubsystem* Registry = GetRegistry())
		{
			if (Registry->NeedsGMADAClassification())
			{
				Registry->RefreshGMADAClassification();
			}
		}
		BudgetAccumulator += DeltaTime;
		if (BudgetAccumulator >= BudgetInterval)
		{
			BudgetAccumulator = 0.f;
			TickBudget();
		}
		PolicyAccumulator += DeltaTime;
		if (PolicyAccumulator >= PolicyInterval)
		{
			PolicyAccumulator = 0.f;
			TickPolicy();
		}
	}
	// Instances keep advancing while disabled so releases complete.
	TickInstances(Now);

	if (bDebugDraw)
	{
		DebugAccumulator += DeltaTime;
		if (DebugAccumulator >= 0.2f)
		{
			DebugAccumulator = 0.f;
			DrawDebug();
		}
	}
}

void UTricityInteriorSubsystem::TickBudget()
{
	bool bExternal = false;
	if (const UGMADASectorStreamingSubsystem* Sectors = GetWorld()->GetSubsystem<UGMADASectorStreamingSubsystem>())
	{
		bExternal = Sectors->IsActive() && Sectors->GetBudget().IsUnderPressure();
	}
	if (Budget.Observe(FTricityInteriorBudget::SampleNow(bExternal)))
	{
		const FTricityInteriorBudget::FSample& S = Budget.GetLast();
		UE_LOG(LogTricityInteriorV3, Display, TEXT("[TIV3] memory pressure %s (RAM %.0f %%, textures %.0f MB, GMADA %d)"),
			Budget.IsUnderPressure() ? TEXT("ON: prepared units dropped") : TEXT("off"), S.UsedPhysicalFraction * 100.0, S.TextureMB, S.bExternalPressure ? 1 : 0);
	}
}

void UTricityInteriorSubsystem::TickPolicy()
{
	UWorld* World = GetWorld();
	UTricityBuildingRegistrySubsystem* Registry = GetRegistry();
	if (!World || !Registry)
	{
		return;
	}
	const UTricityInteriorV3Settings* Settings = UTricityInteriorV3Settings::Get();
	const FTricityInteriorV3QualityBudget Quality = Settings->GetQualityBudget(Scalability::GetQualityLevels().ViewDistanceQuality);

	// Viewers: every player pawn this machine knows (server: all; client: its own).
	TArray<FVector> Viewers;
	TArray<FName> ViewerIds;
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* PC = It->Get();
		const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
		if (Pawn)
		{
			Viewers.Add(Pawn->GetActorLocation());
			ViewerIds.Add(Pawn->GetFName());
		}
	}

	TArray<const FTricityResolvedBuilding*> Buildings;
	Registry->GetBuildings(Buildings, true);
	TSet<FName> Wanted;
	for (const FTricityResolvedBuilding* Building : Buildings)
	{
		if (Building->Spec.Mode != ETricityInteriorMode::Hybrid && Building->Spec.Mode != ETricityInteriorMode::Physical)
		{
			continue;
		}
		for (int32 v = 0; v < Viewers.Num(); ++v)
		{
			FTricityFloorPolicyInput Input;
			Input.ViewerInBuilding = Building->World.InverseTransformPosition(Viewers[v]);
			const FName FloorKey(*FString::Printf(TEXT("%s|%s"), *Building->Spec.BuildingId.ToString(), *ViewerIds[v].ToString()));
			const int32* PreviousFloor = ViewerFloors.Find(FloorKey);
			Input.PreviousFloor = PreviousFloor ? *PreviousFloor : -1;
			Input.MaxPrepared = Quality.MaxPreparedUnits;
			Input.NearbyFloors = FMath::Min(Quality.NearbyDetailedFloors, Building->Spec.Streaming.NearbyDetailedFloors);
			Input.HysteresisCm = Settings->FloorHysteresisCm;
			Input.bUnderPressure = Budget.IsUnderPressure();
			for (const FTricityResolvedUnit& Unit : Building->Units)
			{
				if (ActiveHolds.IsHeld(TricityInteriorV3::MakeInstanceKey(Building->Spec.BuildingId, Unit.UnitId, ETricityUnitPlacement::Physical)))
				{
					Input.ActiveUnits.Add(Unit.UnitId);
				}
			}
			const FTricityFloorPolicyResult Result = FTricityFloorPolicy::Select(*Building, Input);
			if (Result.bInsideFootprint)
			{
				ViewerFloors.Add(FloorKey, Result.CurrentFloor);
			}
			else
			{
				ViewerFloors.Remove(FloorKey);
			}
			for (const FName& UnitId : Result.Prepared)
			{
				const FName Key = TricityInteriorV3::MakeInstanceKey(Building->Spec.BuildingId, UnitId, ETricityUnitPlacement::Physical);
				Wanted.Add(Key);
				if (!PreparedHolds.HasReason(Key, NearReason))
				{
					AddHold(Building->Spec.BuildingId, UnitId, ETricityUnitPlacement::Physical, NearReason, ETricityHoldKind::Prepared);
				}
			}
		}
	}
	TArray<FName> Held;
	PreparedHolds.GetKeys(Held);
	for (const FName& Key : Held)
	{
		if (!Wanted.Contains(Key))
		{
			PreparedHolds.Remove(Key, NearReason);
		}
	}
}

bool UTricityInteriorSubsystem::AddHold(FName BuildingId, FName UnitId, ETricityUnitPlacement Placement, FName Reason, ETricityHoldKind Kind)
{
	UTricityBuildingRegistrySubsystem* Registry = GetRegistry();
	const FTricityResolvedBuilding* Building = Registry ? Registry->FindBuilding(BuildingId) : nullptr;
	const FTricityResolvedUnit* Unit = Building ? Building->FindUnit(UnitId) : nullptr;
	if (!bFeatureActive || !Building || !Building->bActive || !Unit || Reason.IsNone())
	{
		UE_LOG(LogTricityInteriorV3, Warning, TEXT("[TIV3] hold %s/%s (%s) refused: %s"), *BuildingId.ToString(), *UnitId.ToString(), *Reason.ToString(),
			!bFeatureActive ? TEXT("feature off") : !Building ? TEXT("unknown building") : !Building->bActive ? *Building->InactiveReason : TEXT("unknown unit"));
		return false;
	}
	if (Placement == ETricityUnitPlacement::Remote && !UTricityInteriorV3Settings::Get()->bVaultConfigured)
	{
		UE_LOG(LogTricityInteriorV3, Warning, TEXT("[TIV3] remote hold %s/%s refused: vault not configured"), *BuildingId.ToString(), *UnitId.ToString());
		return false;
	}
	const FName Key = TricityInteriorV3::MakeInstanceKey(BuildingId, UnitId, Placement);
	(Kind == ETricityHoldKind::Active ? ActiveHolds : PreparedHolds).Add(Key, Reason);
	EnsureInstance(Key, *Building, *Unit, Placement);
	if (FTricityUnitInstance* Instance = Instances.Find(Key))
	{
		Instance->NoHoldSince = -1.0;
	}
	return true;
}

void UTricityInteriorSubsystem::RemoveHold(FName BuildingId, FName UnitId, ETricityUnitPlacement Placement, FName Reason, ETricityHoldKind Kind)
{
	const FName Key = TricityInteriorV3::MakeInstanceKey(BuildingId, UnitId, Placement);
	(Kind == ETricityHoldKind::Active ? ActiveHolds : PreparedHolds).Remove(Key, Reason);
}

int32 UTricityInteriorSubsystem::RemoveActiveReason(FName Reason)
{
	return ActiveHolds.RemoveReason(Reason);
}

void UTricityInteriorSubsystem::EnsureInstance(FName Key, const FTricityResolvedBuilding& Building, const FTricityResolvedUnit& Unit, ETricityUnitPlacement Placement)
{
	if (Instances.Contains(Key))
	{
		return;
	}
	FTricityUnitInstance Instance;
	Instance.Key = Key;
	Instance.BuildingId = Building.Spec.BuildingId;
	Instance.UnitId = Unit.UnitId;
	Instance.TemplateId = Unit.TemplateId;
	Instance.TemplateRevision = Unit.TemplateRevision;
	Instance.Placement = Placement;
	Instance.Transform = Unit.PhysicalWorld;
	Instances.Add(Key, Instance);
}

int32 UTricityInteriorSubsystem::CountPreparedLoading() const
{
	int32 Count = 0;
	for (const TPair<FName, FTricityUnitInstance>& Pair : Instances)
	{
		if (!ActiveHolds.IsHeld(Pair.Key) && Pair.Value.State != ETricityUnitState::Unloaded && Pair.Value.State != ETricityUnitState::Releasing)
		{
			++Count;
		}
	}
	return Count;
}

void UTricityInteriorSubsystem::TickInstances(double Now)
{
	UTricityBuildingRegistrySubsystem* Registry = GetRegistry();
	const UTricityInteriorV3Settings* Settings = UTricityInteriorV3Settings::Get();
	const int32 PreparedLimit = Budget.IsUnderPressure() ? 0 : Settings->GetQualityBudget(Scalability::GetQualityLevels().ViewDistanceQuality).MaxPreparedUnits;
	int32 PreparedLive = CountPreparedLoading();

	TArray<FName> ToRemove;
	for (TPair<FName, FTricityUnitInstance>& Pair : Instances)
	{
		FTricityUnitInstance& I = Pair.Value;
		const bool bActiveHeld = ActiveHolds.IsHeld(I.Key);
		const bool bHeld = bActiveHeld || PreparedHolds.IsHeld(I.Key);
		const FTricityResolvedBuilding* Building = Registry ? Registry->FindBuilding(I.BuildingId) : nullptr;
		const float UnloadDelay = Building ? Building->Spec.Streaming.UnloadDelaySeconds : 10.f;

		switch (I.State)
		{
		case ETricityUnitState::Unloaded:
			if (!bHeld)
			{
				ToRemove.Add(I.Key);
			}
			else if (bActiveHeld || PreparedLive < PreparedLimit)
			{
				if (!bActiveHeld) { ++PreparedLive; }
				StartLoad(I, Now);
			}
			break;

		case ETricityUnitState::Loading:
			if (!I.Streaming)
			{
				SetState(I, ETricityUnitState::Failed);
				I.FailedAt = Now;
			}
			else if (I.Streaming->GetLoadedLevel() && I.Streaming->IsLevelVisible())
			{
				I.Sanitized = FTricityLevelSanitizer::Sanitize(I.Streaming->GetLoadedLevel(), I.Key.ToString());
				SetState(I, ETricityUnitState::Loaded);
			}
			else if (Now - I.RequestedAt > Settings->UnitLoadTimeoutSeconds)
			{
				UE_LOG(LogTricityInteriorV3, Error, TEXT("[TIV3] %s load timed out after %.1f s"), *I.Key.ToString(), Now - I.RequestedAt);
				I.Streaming->SetIsRequestingUnloadAndRemoval(true);
				I.Streaming = nullptr;
				I.FailedAt = Now;
				SetState(I, ETricityUnitState::Failed);
			}
			break;

		case ETricityUnitState::Loaded:
			if (IsCollisionReady(I))
			{
				I.ReadySeconds = Now - I.RequestedAt;
				I.Attempts = 0;
				if (I.Placement == ETricityUnitPlacement::Physical)
				{
					ApplyProxies(I, true);
					ProbeOpenings(I);
				}
				SetState(I, ETricityUnitState::Ready);
			}
			else if (Now - I.RequestedAt > Settings->UnitLoadTimeoutSeconds)
			{
				UE_LOG(LogTricityInteriorV3, Error, TEXT("[TIV3] %s collision never became ready"), *I.Key.ToString());
				StartRelease(I);
				I.FailedAt = Now;
			}
			break;

		case ETricityUnitState::Ready:
			break;

		case ETricityUnitState::Releasing:
			if (!I.Streaming || !I.Streaming->GetLoadedLevel())
			{
				I.Streaming = nullptr;
				FreeVaultSlot(I.VaultSlot);
				I.VaultSlot = -1;
				if (bHeld && I.Attempts < MaxAttempts)
				{
					SetState(I, ETricityUnitState::Unloaded); // held again while leaving: load anew
				}
				else if (bHeld)
				{
					I.FailedAt = Now;
					SetState(I, ETricityUnitState::Failed); // repeated failures: stop retrying while held
				}
				else
				{
					SetState(I, ETricityUnitState::Unloaded);
					ToRemove.Add(I.Key);
				}
			}
			break;

		case ETricityUnitState::Failed:
			if (!bHeld)
			{
				ToRemove.Add(I.Key);
			}
			else if (I.Attempts < MaxAttempts && Now - I.FailedAt > FailedRetrySeconds)
			{
				SetState(I, ETricityUnitState::Unloaded);
			}
			break;
		}

		// Release after the delay once nothing holds the unit.
		if (!bHeld && (I.State == ETricityUnitState::Loading || I.State == ETricityUnitState::Loaded || I.State == ETricityUnitState::Ready))
		{
			if (I.NoHoldSince < 0.0)
			{
				I.NoHoldSince = Now;
			}
			else if (Now - I.NoHoldSince >= UnloadDelay)
			{
				StartRelease(I);
			}
		}
		else if (bHeld)
		{
			I.NoHoldSince = -1.0;
		}
	}
	for (const FName& Key : ToRemove)
	{
		if (const FTricityUnitInstance* I = Instances.Find(Key))
		{
			FreeVaultSlot(I->VaultSlot);
		}
		Instances.Remove(Key);
	}
}

void UTricityInteriorSubsystem::StartLoad(FTricityUnitInstance& I, double Now)
{
	UTricityBuildingRegistrySubsystem* Registry = GetRegistry();
	const FTricityResolvedBuilding* Building = Registry ? Registry->FindBuilding(I.BuildingId) : nullptr;
	const FTricityResolvedUnit* Unit = Building ? Building->FindUnit(I.UnitId) : nullptr;
	const FTricityUnitTemplateSpec* Template = Building && Unit ? Building->FindTemplate(Unit->TemplateId) : nullptr;
	++I.Attempts;
	I.RequestedAt = Now;
	if (!Template || Template->Level.IsNull())
	{
		I.FailedAt = Now;
		SetState(I, ETricityUnitState::Failed);
		return;
	}
	if (I.Placement == ETricityUnitPlacement::Physical)
	{
		I.Transform = Unit->PhysicalWorld;
	}
	else
	{
		I.VaultSlot = AllocVaultSlot();
		if (I.VaultSlot < 0)
		{
			UE_LOG(LogTricityInteriorV3, Error, TEXT("[TIV3] %s: no free vault slot"), *I.Key.ToString());
			I.FailedAt = Now;
			SetState(I, ETricityUnitState::Failed);
			return;
		}
		I.Transform = GetVaultSlotTransform(I.VaultSlot);
	}
	bool bOk = false;
	const FString Name = FString::Printf(TEXT("TIV3_%s_%s_%s_%d"), *I.BuildingId.ToString(), *I.UnitId.ToString(), TricityInteriorV3::ToString(I.Placement), ++LoadSerial);
	I.Streaming = ULevelStreamingDynamic::LoadLevelInstanceBySoftObjectPtr(this, Template->Level, I.Transform, bOk, Name);
	if (!bOk || !I.Streaming)
	{
		I.Streaming = nullptr;
		I.FailedAt = Now;
		FreeVaultSlot(I.VaultSlot);
		I.VaultSlot = -1;
		SetState(I, ETricityUnitState::Failed);
		return;
	}
	UE_LOG(LogTricityInteriorV3, Display, TEXT("[TIV3] load %s (%s) at %s attempt %d"), *I.Key.ToString(), *Template->Level.ToSoftObjectPath().ToString(), *I.Transform.GetLocation().ToCompactString(), I.Attempts);
	SetState(I, ETricityUnitState::Loading);
}

void UTricityInteriorSubsystem::StartRelease(FTricityUnitInstance& I)
{
	ApplyProxies(I, false);
	if (I.Streaming)
	{
		I.Streaming->SetIsRequestingUnloadAndRemoval(true);
	}
	I.NoHoldSince = -1.0;
	SetState(I, ETricityUnitState::Releasing);
}

void UTricityInteriorSubsystem::SetState(FTricityUnitInstance& I, ETricityUnitState NewState)
{
	if (I.State == NewState)
	{
		return;
	}
	const ETricityUnitState Old = I.State;
	I.State = NewState;
	UE_LOG(LogTricityInteriorV3, Display, TEXT("[TIV3] unit %s %s -> %s%s"), *I.Key.ToString(), TricityInteriorV3::ToString(Old), TricityInteriorV3::ToString(NewState),
		NewState == ETricityUnitState::Ready ? *FString::Printf(TEXT(" in %.2f s (sanitized %d)"), I.ReadySeconds, I.Sanitized) : TEXT(""));
	OnUnitStateChanged.Broadcast(I.BuildingId, I.UnitId, I.Placement, NewState);
}

bool UTricityInteriorSubsystem::IsCollisionReady(const FTricityUnitInstance& I) const
{
	// Same rule as ATricityBuildingInterior::IsCollisionReady: every colliding primitive has its physics state.
	const ULevel* Level = I.Streaming ? I.Streaming->GetLoadedLevel() : nullptr;
	if (!Level)
	{
		return false;
	}
	for (const AActor* A : Level->Actors)
	{
		if (!A)
		{
			continue;
		}
		TInlineComponentArray<UPrimitiveComponent*> Prims(A);
		for (const UPrimitiveComponent* C : Prims)
		{
			if (C && C->IsRegistered() && C->IsCollisionEnabled() && !C->IsPhysicsStateCreated())
			{
				return false;
			}
		}
	}
	return true;
}

void UTricityInteriorSubsystem::ApplyProxies(FTricityUnitInstance& I, bool bHide)
{
	if (!bHide)
	{
		for (const FTricityHiddenProxy& P : I.HiddenProxies)
		{
			if (USceneComponent* C = P.Component.Get())
			{
				C->SetVisibility(P.bWasVisible);
				if (UPrimitiveComponent* Prim = Cast<UPrimitiveComponent>(C); Prim && P.bHadCollision)
				{
					Prim->SetCollisionEnabled(static_cast<ECollisionEnabled::Type>(P.PreviousCollision));
				}
			}
		}
		I.HiddenProxies.Reset();
		return;
	}
	UTricityBuildingRegistrySubsystem* Registry = GetRegistry();
	const FTricityResolvedBuilding* Building = Registry ? Registry->FindBuilding(I.BuildingId) : nullptr;
	if (!Building || Building->Spec.ShellKind != ETricityShellKind::ProxyFill || !I.HiddenProxies.IsEmpty())
	{
		return;
	}
	// One scan per unit-ready event (rare): components or actors tagged "<prefix>.<UnitId>".
	const FName Tag(*FString::Printf(TEXT("%s.%s"), *Building->Spec.ProxyTagPrefix, *I.UnitId.ToString()));
	const FBox Area = Building->Spec.FootprintLocalCm.ExpandBy(500.f).TransformBy(Building->World);
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		AActor* Actor = *It;
		if (!Actor || !Area.IsInsideOrOn(Actor->GetActorLocation()))
		{
			continue;
		}
		const bool bActorTagged = Actor->Tags.Contains(Tag);
		TInlineComponentArray<USceneComponent*> Components(Actor);
		for (USceneComponent* C : Components)
		{
			if (!C || !(bActorTagged || C->ComponentHasTag(Tag)))
			{
				continue;
			}
			FTricityHiddenProxy P;
			P.Component = C;
			P.bWasVisible = C->IsVisible();
			if (UPrimitiveComponent* Prim = Cast<UPrimitiveComponent>(C))
			{
				P.bHadCollision = true;
				P.PreviousCollision = static_cast<uint8>(Prim->GetCollisionEnabled());
				Prim->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			}
			C->SetVisibility(false);
			I.HiddenProxies.Add(P);
		}
	}
	UE_LOG(LogTricityInteriorV3, Display, TEXT("[TIV3] %s: hid %d facade proxy components (%s)"), *I.Key.ToString(), I.HiddenProxies.Num(), *Tag.ToString());
}

void UTricityInteriorSubsystem::ProbeOpenings(FTricityUnitInstance& I)
{
	I.MissingOpeningFloors.Reset();
	UTricityBuildingRegistrySubsystem* Registry = GetRegistry();
	const FTricityResolvedBuilding* Building = Registry ? Registry->FindBuilding(I.BuildingId) : nullptr;
	const FTricityUnitTemplateSpec* Template = Building ? Building->FindTemplate(I.TemplateId) : nullptr;
	if (!Template)
	{
		return;
	}
	for (const FTricityOpeningSpec& O : Template->Openings)
	{
		if (!TricityInteriorV3::IsTraversableExterior(O))
		{
			continue;
		}
		const FVector Top = I.Transform.TransformPosition(O.CenterLocalCm + FVector(0.f, 0.f, O.ExtentCm.Z));
		FHitResult Hit;
		FString Reason;
		if (!FTricityExteriorReservations::ProbeFloor(GetWorld(), Top, O.ExtentCm.Z * 2.f + 100.f, nullptr, Hit, Reason))
		{
			I.MissingOpeningFloors.Add(O.OpeningId);
			UE_LOG(LogTricityInteriorV3, Warning, TEXT("[TIV3] %s opening %s (%s): no walkable floor (%s)"), *I.Key.ToString(), *O.OpeningId.ToString(), TricityInteriorV3::ToString(O.Type), *Reason);
		}
	}
}

int32 UTricityInteriorSubsystem::AllocVaultSlot()
{
	for (int32 i = 0; i < VaultUsed.Num(); ++i)
	{
		if (!VaultUsed[i])
		{
			VaultUsed[i] = true;
			return i;
		}
	}
	return -1;
}

void UTricityInteriorSubsystem::FreeVaultSlot(int32 Slot)
{
	if (VaultUsed.IsValidIndex(Slot))
	{
		VaultUsed[Slot] = false;
	}
}

FTransform UTricityInteriorSubsystem::GetVaultSlotTransform(int32 Slot) const
{
	const UTricityInteriorV3Settings* Settings = UTricityInteriorV3Settings::Get();
	return FTransform(FRotator::ZeroRotator, Settings->VaultOriginCm + FVector(Settings->VaultSpacingCm * Slot, 0.f, 0.f));
}

ETricityUnitState UTricityInteriorSubsystem::GetUnitState(FName BuildingId, FName UnitId, ETricityUnitPlacement Placement) const
{
	const FTricityUnitInstance* I = FindInstance(BuildingId, UnitId, Placement);
	return I ? I->State : ETricityUnitState::Unloaded;
}

const FTricityUnitInstance* UTricityInteriorSubsystem::FindInstance(FName BuildingId, FName UnitId, ETricityUnitPlacement Placement) const
{
	return Instances.Find(TricityInteriorV3::MakeInstanceKey(BuildingId, UnitId, Placement));
}

bool UTricityInteriorSubsystem::GetUnitTransform(FName BuildingId, FName UnitId, ETricityUnitPlacement Placement, FTransform& OutTransform) const
{
	if (Placement == ETricityUnitPlacement::Remote)
	{
		const FTricityUnitInstance* I = FindInstance(BuildingId, UnitId, Placement);
		if (!I || I->VaultSlot < 0)
		{
			return false;
		}
		OutTransform = I->Transform;
		return true;
	}
	const UTricityBuildingRegistrySubsystem* Registry = GetRegistry();
	const FTricityResolvedBuilding* Building = Registry ? Registry->FindBuilding(BuildingId) : nullptr;
	const FTricityResolvedUnit* Unit = Building && Building->bWorldValid ? Building->FindUnit(UnitId) : nullptr;
	if (!Unit)
	{
		return false;
	}
	OutTransform = Unit->PhysicalWorld;
	return true;
}

bool UTricityInteriorSubsystem::FindLoadedUnitAt(const FVector& WorldPosition, FTricityUnitHit& OutHit, bool bReadyOnly) const
{
	const UTricityBuildingRegistrySubsystem* Registry = GetRegistry();
	if (!Registry)
	{
		return false;
	}
	bool bFound = false;
	for (const TPair<FName, FTricityUnitInstance>& Pair : Instances)
	{
		const FTricityUnitInstance& I = Pair.Value;
		if (I.State != ETricityUnitState::Ready && (bReadyOnly || I.State != ETricityUnitState::Loaded))
		{
			continue;
		}
		const FTricityResolvedBuilding* Building = Registry->FindBuilding(I.BuildingId);
		const FTricityUnitTemplateSpec* Template = Building ? Building->FindTemplate(I.TemplateId) : nullptr;
		if (!Template)
		{
			continue;
		}
		const FVector Local = I.Transform.InverseTransformPosition(WorldPosition);
		for (const FTricityOpeningSpec& O : Template->Openings)
		{
			if (TricityInteriorV3::IsInsideOpening(O, Local))
			{
				OutHit = FTricityUnitHit{ I.BuildingId, I.UnitId, I.Placement, I.State, Local, I.Transform, true, O };
				return true;
			}
		}
		if (!bFound && Template->BoundsLocalCm.IsInsideOrOn(Local))
		{
			OutHit = FTricityUnitHit{ I.BuildingId, I.UnitId, I.Placement, I.State, Local, I.Transform, false, FTricityOpeningSpec() };
			bFound = true; // keep looking for an opening hit in another instance
		}
	}
	return bFound;
}

bool UTricityInteriorSubsystem::FindPhysicalUnitAt(const FVector& WorldPosition, FTricityUnitHit& OutHit) const
{
	const UTricityBuildingRegistrySubsystem* Registry = GetRegistry();
	if (!Registry)
	{
		return false;
	}
	TArray<const FTricityResolvedBuilding*> Buildings;
	Registry->GetBuildings(Buildings, true);
	for (const FTricityResolvedBuilding* Building : Buildings)
	{
		const FVector InBuilding = Building->World.InverseTransformPosition(WorldPosition);
		if (!Building->Spec.FootprintLocalCm.ExpandBy(Building->Spec.Streaming.FootprintMarginCm + 300.f).IsInsideOrOn(InBuilding))
		{
			continue;
		}
		for (const FTricityResolvedUnit& Unit : Building->Units)
		{
			const FTricityUnitTemplateSpec* Template = Building->FindTemplate(Unit.TemplateId);
			if (!Template)
			{
				continue;
			}
			const FVector Local = Unit.InBuilding.InverseTransformPosition(InBuilding);
			for (const FTricityOpeningSpec& O : Template->Openings)
			{
				if (TricityInteriorV3::IsInsideOpening(O, Local))
				{
					OutHit = FTricityUnitHit{ Building->Spec.BuildingId, Unit.UnitId, ETricityUnitPlacement::Physical,
						GetUnitState(Building->Spec.BuildingId, Unit.UnitId, ETricityUnitPlacement::Physical), Local, Unit.PhysicalWorld, true, O };
					return true;
				}
			}
			if (Template->BoundsLocalCm.IsInsideOrOn(Local))
			{
				OutHit = FTricityUnitHit{ Building->Spec.BuildingId, Unit.UnitId, ETricityUnitPlacement::Physical,
					GetUnitState(Building->Spec.BuildingId, Unit.UnitId, ETricityUnitPlacement::Physical), Local, Unit.PhysicalWorld, false, FTricityOpeningSpec() };
				return true;
			}
		}
	}
	return false;
}

void UTricityInteriorSubsystem::ReleaseEverything(const TCHAR* Reason)
{
	ActiveHolds.Reset();
	PreparedHolds.Reset();
	for (TPair<FName, FTricityUnitInstance>& Pair : Instances)
	{
		if (Pair.Value.State != ETricityUnitState::Releasing && Pair.Value.State != ETricityUnitState::Unloaded)
		{
			StartRelease(Pair.Value);
		}
	}
	// Reservations belong to transitions; the transition subsystem releases its own reasons on the same flag.
	if (Instances.Num() > 0)
	{
		UE_LOG(LogTricityInteriorV3, Display, TEXT("[TIV3] releasing %d unit instances (%s)"), Instances.Num(), Reason);
	}
}

void UTricityInteriorSubsystem::Dump(FOutputDevice& Ar) const
{
	const FTricityInteriorBudget::FSample& S = Budget.GetLast();
	Ar.Logf(TEXT("[TIV3] interiors: feature=%d instances=%d active holds=%d prepared holds=%d pressure=%d (RAM %.0f %%, textures %.0f MB)"),
		bFeatureActive ? 1 : 0, Instances.Num(), ActiveHolds.Num(), PreparedHolds.Num(), Budget.IsUnderPressure() ? 1 : 0, S.UsedPhysicalFraction * 100.0, S.TextureMB);
	for (const TPair<FName, FTricityUnitInstance>& Pair : Instances)
	{
		const FTricityUnitInstance& I = Pair.Value;
		FString Reasons;
		for (const FTricityHoldLedger* Ledger : { &ActiveHolds, &PreparedHolds })
		{
			if (const TSet<FName>* R = Ledger->GetReasons(I.Key))
			{
				for (const FName& N : *R) { Reasons += N.ToString() + TEXT(" "); }
			}
		}
		Ar.Logf(TEXT("  %s %s ready=%.2fs proxies=%d sanitized=%d missingFloors=%d vault=%d holds=[%s]"), *I.Key.ToString(), TricityInteriorV3::ToString(I.State),
			I.ReadySeconds, I.HiddenProxies.Num(), I.Sanitized, I.MissingOpeningFloors.Num(), I.VaultSlot, *Reasons);
	}
	if (Reservations)
	{
		Reservations->Dump(Ar);
	}
}

void UTricityInteriorSubsystem::DrawDebug() const
{
#if ENABLE_DRAW_DEBUG
	UWorld* World = GetWorld();
	const UTricityBuildingRegistrySubsystem* Registry = GetRegistry();
	if (!World || !Registry)
	{
		return;
	}
	for (const TPair<FName, FTricityUnitInstance>& Pair : Instances)
	{
		const FTricityUnitInstance& I = Pair.Value;
		const FTricityResolvedBuilding* Building = Registry->FindBuilding(I.BuildingId);
		const FTricityUnitTemplateSpec* Template = Building ? Building->FindTemplate(I.TemplateId) : nullptr;
		if (!Template || !Template->BoundsLocalCm.IsValid)
		{
			continue;
		}
		const FColor Color = I.State == ETricityUnitState::Ready ? FColor::Green : I.State == ETricityUnitState::Failed ? FColor::Red : FColor::Yellow;
		DrawDebugBox(World, I.Transform.TransformPosition(Template->BoundsLocalCm.GetCenter()), Template->BoundsLocalCm.GetExtent(), I.Transform.GetRotation(), Color, false, 0.25f, 0, 8.f);
		for (const FTricityOpeningSpec& O : Template->Openings)
		{
			const FTransform OT = O.GetLocalTransform() * I.Transform;
			const FColor OC = TricityInteriorV3::IsSeam(O.Type) ? FColor::Magenta : TricityInteriorV3::IsTraversableExterior(O) ? FColor::Cyan : FColor::Silver;
			DrawDebugBox(World, OT.GetLocation(), O.ExtentCm, OT.GetRotation(), OC, false, 0.25f, 0, 4.f);
		}
	}
	if (Reservations)
	{
		Reservations->DrawDebug(World);
	}
#endif
}
