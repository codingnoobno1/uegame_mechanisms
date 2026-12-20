#include "TricityBuildingInterior.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/BoxComponent.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/Level.h"
#include "Engine/LevelStreamingDynamic.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "MeshCardBuild.h"
#include "StaticMeshResources.h"
#include "PrimitiveSceneProxy.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "TricityPortal.h"

DEFINE_LOG_CATEGORY_STATIC(LogTricityInterior, Log, All);
static TAutoConsoleVariable<int32> CVarMarbellaLumenSplit(TEXT("tricity.render.MarbellaLumenSplit"), 0,
	TEXT("EXPERIMENTAL, disabled: isolated v005 opaque/glass render batches. 1=HISM, 2=individual components. Coverage gate has not passed. Restart/reconstruct actors after changing. Original collision is retained."));

// IsNaniteEnabled() is editor-only data in UE 5.3 (WITH_EDITORONLY_DATA); game builds ask the cooked render data instead.
static bool TricityMeshUsesNanite(const UStaticMesh* Mesh)
{
#if WITH_EDITOR
	return Mesh && Mesh->IsNaniteEnabled();
#else
	return Mesh && Mesh->HasValidNaniteData();
#endif
}

// ------------------------------------------------------------------------------------------------ interior

const TCHAR* ATricityBuildingInterior::GetStateName(ETricityInteriorState S)
{
	switch (S)
	{
	case ETricityInteriorState::Unloaded: return TEXT("Unloaded");
	case ETricityInteriorState::Requested: return TEXT("Requested");
	case ETricityInteriorState::Loading: return TEXT("Loading");
	case ETricityInteriorState::GeometryLoaded: return TEXT("GeometryLoaded");
	case ETricityInteriorState::CollisionReady: return TEXT("CollisionReady");
	case ETricityInteriorState::Ready: return TEXT("Ready");
	case ETricityInteriorState::Occupied: return TEXT("Occupied");
	case ETricityInteriorState::Retained: return TEXT("Retained");
	case ETricityInteriorState::UnloadRequested: return TEXT("UnloadRequested");
	case ETricityInteriorState::Unloading: return TEXT("Unloading");
	case ETricityInteriorState::Failed: return TEXT("Failed");
	}
	return TEXT("?");
}

ATricityBuildingInterior::ATricityBuildingInterior()
{
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.2f;
}

void ATricityBuildingInterior::BeginPlay()
{
	Super::BeginPlay();
	if (!EntranceBarrierExtent.IsNearlyZero())
	{
		Barrier = NewObject<UBoxComponent>(this, TEXT("EntranceBarrier"), RF_Transient);
		Barrier->SetupAttachment(RootComponent);
		Barrier->SetRelativeTransform(EntranceBarrierLocal);
		Barrier->SetBoxExtent(EntranceBarrierExtent);
		Barrier->SetCollisionProfileName(TEXT("BlockAllDynamic"));
		Barrier->SetHiddenInGame(true);
		Barrier->RegisterComponent();
	}
	ApplyBarrier(true);
	ApplyWindowProxies(false);
	if (UWorld* World = GetWorld())
	{
		if (UTricityPortalSubsystem* Sub = World->GetSubsystem<UTricityPortalSubsystem>())
		{
			Sub->RegisterInterior(this);
		}
	}
}

bool ATricityBuildingInterior::IsInteriorLoaded() const
{
	return Streaming && Streaming->IsLevelLoaded() && Streaming->IsLevelVisible();
}

bool ATricityBuildingInterior::IsEntrySafe() const
{
	return State == ETricityInteriorState::Ready || State == ETricityInteriorState::Occupied || State == ETricityInteriorState::Retained;
}

void ATricityBuildingInterior::AddRetainRequest(FName RequestId)
{
	RetainRequests.Add(RequestId);
}

void ATricityBuildingInterior::RemoveRetainRequest(FName RequestId)
{
	RetainRequests.Remove(RequestId);
}

void ATricityBuildingInterior::RequestInteriorNow()
{
	bExplicitRequest = true;
	if (State == ETricityInteriorState::Unloaded && !InteriorLevel.IsNull())
	{
		StartLoad();
	}
}

void ATricityBuildingInterior::RegisterAuthoritativeOccupant(APawn* Pawn)
{
	if (!IsValid(Pawn))
	{
		return;
	}
	AuthoritativeOccupants.Add(Pawn);
	OutOfRangeSince = -1.0;
	UE_LOG(LogTricityInterior, Display, TEXT("[TricityInterior] %s registered authoritative occupant %s (count=%d, state=%s)"),
		*(BuildingId.IsEmpty() ? GetName() : BuildingId), *Pawn->GetName(), GetAuthoritativeOccupantCount(), GetStateName(State));
	if (State == ETricityInteriorState::Ready || State == ETricityInteriorState::Retained)
	{
		SetState(ETricityInteriorState::Occupied);
	}
}

void ATricityBuildingInterior::UnregisterAuthoritativeOccupant(APawn* Pawn)
{
	if (!Pawn)
	{
		PruneStaleAuthoritativeOccupants();
		return;
	}
	const int32 Removed = AuthoritativeOccupants.Remove(Pawn);
	PruneStaleAuthoritativeOccupants();
	if (Removed > 0)
	{
		UE_LOG(LogTricityInterior, Display, TEXT("[TricityInterior] %s unregistered authoritative occupant %s (remaining=%d, state=%s)"),
			*(BuildingId.IsEmpty() ? GetName() : BuildingId), *Pawn->GetName(), GetAuthoritativeOccupantCount(), GetStateName(State));
	}
}

int32 ATricityBuildingInterior::PruneStaleAuthoritativeOccupants()
{
	int32 Pruned = 0;
	for (auto It = AuthoritativeOccupants.CreateIterator(); It; ++It)
	{
		const APawn* P = It->Get();
		if (!IsValid(P) || P->IsActorBeingDestroyed())
		{
			It.RemoveCurrent();
			++Pruned;
		}
	}
	return Pruned;
}

int32 ATricityBuildingInterior::GetAuthoritativeOccupantCount() const
{
	int32 ValidCount = 0;
	for (const TWeakObjectPtr<APawn>& WeakP : AuthoritativeOccupants)
	{
		const APawn* P = WeakP.Get();
		if (IsValid(P) && !P->IsActorBeingDestroyed())
		{
			++ValidCount;
		}
	}
	return ValidCount;
}

TArray<APawn*> ATricityBuildingInterior::GetAuthoritativeOccupants() const
{
	TArray<APawn*> Out;
	for (const TWeakObjectPtr<APawn>& Pawn : AuthoritativeOccupants)
	{
		if (Pawn.IsValid()) Out.Add(Pawn.Get());
	}
	return Out;
}

bool ATricityBuildingInterior::HasAuthoritativeOccupant(const APawn* Pawn) const
{
	return Pawn && AuthoritativeOccupants.Contains(const_cast<APawn*>(Pawn));
}

bool ATricityBuildingInterior::CancelLoadOrRequestUnload()
{
	PruneStaleAuthoritativeOccupants();
	if (GetAuthoritativeOccupantCount() > 0 || RetainRequests.Num() > 0)
	{
		return false;
	}
	bExplicitRequest = false;
	OutOfRangeSince = -1.0;
	if (State == ETricityInteriorState::Requested || State == ETricityInteriorState::Loading ||
		State == ETricityInteriorState::GeometryLoaded || State == ETricityInteriorState::CollisionReady)
	{
		++InterruptedLoadCount;
		UE_LOG(LogTricityInterior, Display, TEXT("[TricityInterior] %s INTERRUPTED load during %s (interrupted_count=%d)"),
			*(BuildingId.IsEmpty() ? GetName() : BuildingId), GetStateName(State), InterruptedLoadCount);
		StartUnload();
		return true;
	}
	if (State == ETricityInteriorState::Ready || State == ETricityInteriorState::Retained)
	{
		StartUnload();
		return true;
	}
	return false;
}

void ATricityBuildingInterior::UpdateTickCadence()
{
	const bool bFast = (State == ETricityInteriorState::Requested || State == ETricityInteriorState::Loading ||
		State == ETricityInteriorState::GeometryLoaded || State == ETricityInteriorState::CollisionReady ||
		State == ETricityInteriorState::UnloadRequested || State == ETricityInteriorState::Unloading);
	SetActorTickInterval(bFast ? 0.02f : 0.2f);
}

void ATricityBuildingInterior::SetState(ETricityInteriorState NewState)
{
	if (NewState == State)
	{
		return;
	}
	const ETricityInteriorState Old = State;
	State = NewState;
	UpdateTickCadence();
	UE_LOG(LogTricityInterior, Display, TEXT("[TricityInterior] %s %s -> %s (dist %.0f m, t+%.3f s)"), *(BuildingId.IsEmpty() ? GetName() : BuildingId),
		GetStateName(Old), GetStateName(NewState), LastDistance / 100.f, RequestTime > 0.0 ? (float)(FPlatformTime::Seconds() - RequestTime) : 0.f);
	OnStateChanged.Broadcast(Old, NewState);
}

bool ATricityBuildingInterior::ComputeDemand(float& OutNearestCm, bool& bOutOccupied)
{
	// Demand points: every player. Local players use their camera (what they can see); remote players on the server use their pawn
	// (server must keep collision for anyone inside). Authoritative portal occupants also directly mark bOutOccupied.
	OutNearestCm = TNumericLimits<float>::Max();
	PruneStaleAuthoritativeOccupants();
	bOutOccupied = GetAuthoritativeOccupantCount() > 0;
	const UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}
	const FTransform T = GetActorTransform();
	const FVector Focus = T.TransformPosition(FocusPoint);
	const bool bHasOccupancy = OccupancyBoundsLocal.IsValid != 0;
	bool bAny = false;
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* PC = It->Get();
		if (!PC)
		{
			continue;
		}
		const APawn* Pawn = PC->GetPawn();
		FVector P;
		FVector Vel = FVector::ZeroVector;
		if (PC->IsLocalController() && PC->PlayerCameraManager)
		{
			P = PC->PlayerCameraManager->GetCameraLocation();
		}
		else if (Pawn)
		{
			P = Pawn->GetActorLocation();
		}
		else
		{
			continue;
		}
		if (Pawn)
		{
			Vel = Pawn->GetVelocity();
			if (bHasOccupancy && OccupancyBoundsLocal.IsInsideOrOn(T.InverseTransformPosition(Pawn->GetActorLocation())))
			{
				bOutOccupied = true;
			}
		}
		float D = FVector::Dist(P, Focus);
		if (!bUseLegacyRadii && Policy.bUseVelocityPrediction && Vel.SizeSquared() > 100.f)
		{
			const FVector Ahead = P + Vel.GetClampedToMaxSize(Policy.MaxLookaheadCm / FMath::Max(Policy.VelocityLookaheadSeconds, 0.1f)) * Policy.VelocityLookaheadSeconds;
			D = FMath::Min(D, FVector::Dist(Ahead, Focus));
		}
		OutNearestCm = FMath::Min(OutNearestCm, D);
		bAny = true;
	}
	// If all players disconnected, still report valid demand (Nearest = huge, bOccupied = false unless retained) so loaded interiors can unload cleanly.
	return bAny || State != ETricityInteriorState::Unloaded;
}

bool ATricityBuildingInterior::IsCollisionReady() const
{
	// "Loaded" is not proof of readiness: every colliding primitive of the interior level must have its physics state.
	const ULevel* Level = Streaming ? Streaming->GetLoadedLevel() : nullptr;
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

void ATricityBuildingInterior::ApplyBarrier(bool bBlock)
{
	if (Barrier)
	{
		Barrier->SetCollisionEnabled(bBlock ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
	}
}

void ATricityBuildingInterior::ApplyWindowProxies(bool bInteriorVisible)
{
	const bool bShowProxy = Policy.bEnableWindowProxy && !(bInteriorVisible && Policy.bDisableProxyWhenInteriorReady);
	for (const TSoftObjectPtr<AActor>& P : WindowProxyActors)
	{
		if (AActor* A = P.Get())
		{
			A->SetActorHiddenInGame(!bShowProxy);
		}
	}
}

void ATricityBuildingInterior::StartLoad()
{
	bool bOk = false;
	RequestTime = FPlatformTime::Seconds();
	LastGeometryS = LastCollisionS = LastReadyS = -1.f;
	SetState(ETricityInteriorState::Requested);
	Streaming = ULevelStreamingDynamic::LoadLevelInstanceBySoftObjectPtr(this, InteriorLevel, GetActorLocation(), GetActorRotation(), bOk,
		FString::Printf(TEXT("%s_Interior_%d"), *GetName(), LoadCount));
	++LoadCount;
	UE_LOG(LogTricityInterior, Display, TEXT("[TricityInterior] %s load %s at %.0f m (%s)"), *(BuildingId.IsEmpty() ? GetName() : BuildingId),
		*InteriorLevel.ToSoftObjectPath().ToString(), LastDistance / 100.f, bOk ? TEXT("ok") : TEXT("FAILED"));
	if (!bOk || !Streaming)
	{
		Streaming = nullptr;
		SetState(ETricityInteriorState::Failed);
		return;
	}
	SetState(ETricityInteriorState::Loading);
}

void ATricityBuildingInterior::StartUnload()
{
	UnloadRequestTime = FPlatformTime::Seconds();
	SetState(ETricityInteriorState::UnloadRequested);
	ApplyBarrier(true);
	ApplyWindowProxies(false);
	if (Streaming)
	{
		Streaming->SetIsRequestingUnloadAndRemoval(true);
	}
	UE_LOG(LogTricityInterior, Display, TEXT("[TricityInterior] %s unload at %.0f m"), *(BuildingId.IsEmpty() ? GetName() : BuildingId), LastDistance / 100.f);
	SetState(ETricityInteriorState::Unloading);
}

void ATricityBuildingInterior::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (InteriorLevel.IsNull())
	{
		return;
	}
	float Nearest = 0.f;
	bool bOccupied = false;
	if (!ComputeDemand(Nearest, bOccupied))
	{
		return;
	}
	LastDistance = Nearest;
	const float LoadD = bUseLegacyRadii ? LoadRadius : Policy.PreloadDistanceCm;
	const float UnloadD = bUseLegacyRadii ? UnloadRadius : Policy.UnloadDistanceCm;
	const float Delay = bUseLegacyRadii ? 0.f : Policy.UnloadDelaySeconds;
	const bool bRetain = (Policy.bRetainWhileOccupied && bOccupied) || (Policy.bRetainForActiveMission && RetainRequests.Num() > 0) || bExplicitRequest;
	const double Now = FPlatformTime::Seconds();

	switch (State)
	{
	case ETricityInteriorState::Unloaded:
	case ETricityInteriorState::Failed:
		if (State == ETricityInteriorState::Failed && Now - RequestTime < 5.0)
		{
			break;   // retry back-off; the entrance barrier stays closed meanwhile
		}
		if (Nearest < LoadD || bRetain)
		{
			StartLoad();
		}
		break;
	case ETricityInteriorState::Requested:
	case ETricityInteriorState::Loading:
		if (!Streaming || Streaming->GetLevelStreamingState() == ELevelStreamingState::FailedToLoad)
		{
			Streaming = nullptr;
			SetState(ETricityInteriorState::Failed);   // barrier stays closed: nobody walks into an empty shell
		}
		else if (!bRetain && Nearest > UnloadD && (Now - RequestTime) > 0.1)
		{
			// Interrupted loading: demand moved beyond unload radius before load completed.
			++InterruptedLoadCount;
			UE_LOG(LogTricityInterior, Display, TEXT("[TricityInterior] %s load interrupted by distance (%.0f m > %.0f m, interrupted=%d)"),
				*(BuildingId.IsEmpty() ? GetName() : BuildingId), Nearest / 100.f, UnloadD / 100.f, InterruptedLoadCount);
			StartUnload();
		}
		else if (IsInteriorLoaded())
		{
			LastGeometryS = (float)(Now - RequestTime);
			SetState(ETricityInteriorState::GeometryLoaded);
			// Advance through CollisionReady -> Ready in the same tick if physics states are already built (eliminates artificial tick quantization).
			if (!Policy.bEntryRequiresCollisionReady || IsCollisionReady())
			{
				LastCollisionS = (float)(Now - RequestTime);
				SetState(ETricityInteriorState::CollisionReady);
				LastReadyS = (float)(Now - RequestTime);
				ApplyBarrier(false);
				ApplyWindowProxies(true);
				bExplicitRequest = false;
				SetState(bOccupied ? ETricityInteriorState::Occupied : ETricityInteriorState::Ready);
			}
		}
		else if (Now - RequestTime > (bUseLegacyRadii ? 1e9 : Policy.LoadTimeoutSeconds))
		{
			if (Streaming)
			{
				Streaming->SetIsRequestingUnloadAndRemoval(true);
				Streaming = nullptr;
			}
			SetState(ETricityInteriorState::Failed);
		}
		break;
	case ETricityInteriorState::GeometryLoaded:
		if (!Policy.bEntryRequiresCollisionReady || IsCollisionReady())
		{
			LastCollisionS = (float)(Now - RequestTime);
			SetState(ETricityInteriorState::CollisionReady);
			LastReadyS = (float)(Now - RequestTime);
			ApplyBarrier(false);
			ApplyWindowProxies(true);
			bExplicitRequest = false;
			SetState(bOccupied ? ETricityInteriorState::Occupied : ETricityInteriorState::Ready);
		}
		break;
	case ETricityInteriorState::CollisionReady:
		LastReadyS = (float)(Now - RequestTime);
		ApplyBarrier(false);
		ApplyWindowProxies(true);
		bExplicitRequest = false;
		SetState(bOccupied ? ETricityInteriorState::Occupied : ETricityInteriorState::Ready);
		break;
	case ETricityInteriorState::Ready:
	case ETricityInteriorState::Occupied:
	case ETricityInteriorState::Retained:
		if (bOccupied)
		{
			OutOfRangeSince = -1.0;
			SetState(ETricityInteriorState::Occupied);
		}
		else if (bRetain || Nearest <= UnloadD)
		{
			OutOfRangeSince = -1.0;
			SetState(State == ETricityInteriorState::Occupied ? ETricityInteriorState::Retained : State);
		}
		else
		{
			if (OutOfRangeSince < 0.0)
			{
				OutOfRangeSince = Now;
				SetState(ETricityInteriorState::Retained);
			}
			if (Now - OutOfRangeSince >= Delay)
			{
				OutOfRangeSince = -1.0;
				StartUnload();
			}
		}
		break;
	case ETricityInteriorState::UnloadRequested:
	case ETricityInteriorState::Unloading:
		if (!Streaming)
		{
			LastUnloadS = UnloadRequestTime > 0.0 ? (float)(Now - UnloadRequestTime) : 0.f;
			++UnloadCount;
			SetState(ETricityInteriorState::Unloaded);
		}
		else
		{
			const ELevelStreamingState LS = Streaming->GetLevelStreamingState();
			const bool bDone = !Streaming->IsLevelLoaded() &&
				(LS == ELevelStreamingState::Removed || LS == ELevelStreamingState::Unloaded || LS == ELevelStreamingState::FailedToLoad);
			if (bDone)
			{
				Streaming = nullptr;
				LastUnloadS = UnloadRequestTime > 0.0 ? (float)(Now - UnloadRequestTime) : 0.f;
				++UnloadCount;
				SetState(ETricityInteriorState::Unloaded);
			}
		}
		break;
	}
}

void ATricityBuildingInterior::EndPlay(const EEndPlayReason::Type Reason)
{
	AuthoritativeOccupants.Reset();
	RetainRequests.Reset();
	if (UWorld* World = GetWorld())
	{
		if (UTricityPortalSubsystem* Sub = World->GetSubsystem<UTricityPortalSubsystem>())
		{
			Sub->UnregisterInterior(this);
		}
	}
	if (Streaming)
	{
		Streaming->SetIsRequestingUnloadAndRemoval(true);
		Streaming = nullptr;
	}
	Super::EndPlay(Reason);
}

// ------------------------------------------------------------------------------------------------ props

ATricityPropInstancer::ATricityPropInstancer()
{
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent->SetMobility(EComponentMobility::Static);
	PrimaryActorTick.bCanEverTick = false;
}

void ATricityPropInstancer::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	Rebuild();
}

void ATricityPropInstancer::BeginPlay()
{
	Super::BeginPlay();
	Rebuild();
}

int32 ATricityPropInstancer::GetInstanceTotal() const
{
	int32 N = 0;
	for (const FTricityPropBatch& B : Batches)
	{
		N += B.Instances.Num();
	}
	return N;
}

void ATricityPropInstancer::Rebuild()
{
	for (UStaticMeshComponent* C : Built)
	{
		if (C)
		{
			C->DestroyComponent();
		}
	}
	Built.Reset();
	for (const FTricityPropBatch& B : Batches)
	{
		if (!B.Mesh || B.Instances.Num() == 0)
		{
			continue;
		}
		UHierarchicalInstancedStaticMeshComponent* C = NewObject<UHierarchicalInstancedStaticMeshComponent>(this, NAME_None, RF_Transient);
		C->SetMobility(EComponentMobility::Static);
		C->SetupAttachment(RootComponent);
		C->SetStaticMesh(B.Mesh);
		C->SetCullDistances(B.CullStart, B.CullEnd);
		C->SetCastShadow(B.bCastShadow);
		C->SetCollisionEnabled(B.bCollision ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
		C->RegisterComponent();
		C->AddInstances(B.Instances, false, false);
		Built.Add(C);
		// Versioned opaque/glass render split: UE 5.3 cannot capture non-Nanite ISMs into Lumen's
		// surface cache. Keep the original batch for collision; do not enable Nanite on translucent glass.
		const FString MeshName = B.Mesh->GetName();
		if (CVarMarbellaLumenSplit.GetValueOnGameThread() != 0 && (MeshName == TEXT("SM_MB3_TowerWing_FloorBay") || MeshName == TEXT("SM_MB3_TowerWing_FloorBay_Top")))
		{
			const FString Base = TEXT("/Game/Tricity_UT/Buildings/Luxury82A/LumenRepair_v005/") + MeshName.Replace(TEXT("SM_MB3_"), TEXT("SM_MB5_"));
			UStaticMesh* Opaque = LoadObject<UStaticMesh>(nullptr, *(Base + TEXT("_Opaque")));
			UStaticMesh* Glass = LoadObject<UStaticMesh>(nullptr, *(Base + TEXT("_Glass")));
			if (Opaque && Glass && TricityMeshUsesNanite(Opaque))
			{
#if WITH_EDITOR
				// Offscreen uncooked runs can load these assets before their asynchronous cards finish.
				if (GCardRepresentationAsyncQueue) GCardRepresentationAsyncQueue->BlockUntilBuildComplete(Opaque, true);
				const FStaticMeshRenderData* RD = Opaque->GetRenderData();
				const FCardRepresentationData* Cards = RD && RD->LODResources.Num() ? RD->LODResources[0].CardRepresentationData : nullptr;
				UE_LOG(LogTricityInterior, Display, TEXT("[MarbellaLumen] %s built_cards=%d valid_nanite=%d instance_scale=%s"), *Opaque->GetName(), Cards ? Cards->MeshCardsBuildData.CardBuildData.Num() : -1, Opaque->HasValidNaniteData(), *B.Instances[0].GetScale3D().ToString());
#endif
				C->SetVisibility(false);
				C->SetHiddenInGame(true);
				C->bVisibleInRayTracing = false;
				C->bAffectDynamicIndirectLighting = false;
				C->bAffectDistanceFieldLighting = false;
				C->SetCastShadow(false);
				C->MarkRenderStateDirty();
				for (UStaticMesh* Part : { Opaque, Glass })
				{
					if (CVarMarbellaLumenSplit.GetValueOnGameThread() == 2)
					{
						for (const FTransform& Instance : B.Instances)
						{
							UStaticMeshComponent* Single = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
							Single->SetMobility(EComponentMobility::Static); Single->SetupAttachment(RootComponent);
							Single->SetStaticMesh(Part); Single->SetRelativeTransform(Instance);
							Single->SetCastShadow(B.bCastShadow); Single->SetCollisionEnabled(ECollisionEnabled::NoCollision);
							Single->RegisterComponent(); Built.Add(Single);
						}
						continue;
					}
					UHierarchicalInstancedStaticMeshComponent* Render = NewObject<UHierarchicalInstancedStaticMeshComponent>(this, NAME_None, RF_Transient);
					Render->SetMobility(EComponentMobility::Static); Render->SetupAttachment(RootComponent);
					Render->SetStaticMesh(Part); Render->SetCullDistances(B.CullStart, B.CullEnd);
					Render->bAffectDynamicIndirectLighting = true;
					Render->bAffectDistanceFieldLighting = true;
					Render->bVisibleInRayTracing = true;
					Render->bDisallowNanite = false;
					Render->SetCastShadow(B.bCastShadow); Render->SetCollisionEnabled(ECollisionEnabled::NoCollision);
					Render->RegisterComponent(); Render->AddInstances(B.Instances, false, false); Built.Add(Render);
					Render->InvalidateLumenSurfaceCache();
					if (Render->SceneProxy) UE_LOG(LogTricityInterior, Display, TEXT("[MarbellaLumen] proxy part=%s lumen=%d raytrace=%d dynamicGI=%d distancefield=%d casts=%d"), *Part->GetName(), Render->SceneProxy->IsVisibleInLumenScene(), Render->bVisibleInRayTracing, Render->SceneProxy->AffectsDynamicIndirectLighting(), Render->SceneProxy->AffectsDistanceFieldLighting(), B.bCastShadow);
					UE_LOG(LogTricityInterior, Display, TEXT("[MarbellaLumen] %s part=%s nanite=%d indirect=%d distancefield=%d instances=%d"), *GetName(), *Part->GetName(), TricityMeshUsesNanite(Part), Render->bAffectDynamicIndirectLighting, Render->bAffectDistanceFieldLighting, B.Instances.Num());
				}
			}
		}
	}
}
