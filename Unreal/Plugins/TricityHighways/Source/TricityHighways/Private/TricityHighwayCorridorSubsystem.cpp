#include "TricityHighwayCorridorSubsystem.h"
#include "TricityHighwayCorridorManager.h"
#include "TricityHighways.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "Dom/JsonObject.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GMADASectorStreamingSubsystem.h"
#include "GMADAWorldSubsystem.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "PhysicsEngine/BodySetup.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Stats/Stats.h"
#include "TricityMapDataSubsystem.h"
#include "TricityMassRoadSubsystem.h"

DECLARE_CYCLE_STAT(TEXT("HighwayCorridor Tick"), STAT_TricityHwy_Tick, STATGROUP_TricityHighways);
DECLARE_CYCLE_STAT(TEXT("HighwayCorridor SpatialEvaluate"), STAT_TricityHwy_Evaluate, STATGROUP_TricityHighways);
DECLARE_DWORD_COUNTER_STAT(TEXT("Collision Ready Chunks"), STAT_TricityHwy_ColReady, STATGROUP_TricityHighways);
DECLARE_DWORD_COUNTER_STAT(TEXT("Visual Active Chunks"), STAT_TricityHwy_VisActive, STATGROUP_TricityHighways);
DECLARE_DWORD_COUNTER_STAT(TEXT("Active HISM Instances"), STAT_TricityHwy_HismInstances, STATGROUP_TricityHighways);

static TAutoConsoleVariable<int32> CVarTricityHwyDebug(
	TEXT("TricityHwy.Debug"),
	0,
	TEXT("Highway corridor debug overlay: 0=Off, 1=On-screen telemetry, 2=On-screen + 3D RLOD/collision wireframes."),
	ECVF_Default);

static TAutoConsoleVariable<int32> CVarTricityHwyForceLod(
	TEXT("TricityHwy.ForceLod"),
	-1,
	TEXT("Force highway visual RLOD (-1=Auto, 0..4=Force RLOD0..RLOD4). Collision remains unaffected."),
	ECVF_Default);

/** GMADA streaming provider bridge: reports highway corridor readiness for overlapped GMADA sectors. */
class FGMADATricityHighwayProvider final : public IGMADASectorStreamingProvider
{
public:
	explicit FGMADATricityHighwayProvider(UTricityHighwayCorridorSubsystem* InOwner)
		: Owner(InOwner)
	{
	}

	virtual FName GetProviderId() const override { return FName(TEXT("TricityHighways")); }

	virtual bool HandlesSector(const FGMADASectorDescriptor& Sector) const override
	{
		const UTricityHighwayCorridorSubsystem* Sub = Owner.Get();
		return Sub && Sub->HandlesGmadSector(Sector.Id);
	}

	virtual void ApplyDemand(const FGMADASectorDemand& Demand) override
	{
		UTricityHighwayCorridorSubsystem* Sub = Owner.Get();
		if (!Sub)
		{
			return;
		}
		const FName SrcId(*FString::Printf(TEXT("GMADA_%s"), *Demand.SectorId.ToString()));
		if (Demand.Level == EGMADADemandLevel::None || Demand.FocusCm.IsEmpty())
		{
			Sub->RemoveStreamingSource(SrcId);
			return;
		}
		FTricityHighwayStreamingSource Src;
		Src.SourceId = SrcId;
		Src.WorldLocationCm = Demand.FocusCm[0];
		Src.VelocityCmPerSec = FVector::ZeroVector;
		Src.ForwardDir = FVector::ForwardVector;
		Src.bRequireCollision = (Demand.StrongestClass != EGMADADemandClass::Visual);
		Src.PriorityWeight = (Demand.StrongestClass == EGMADADemandClass::Hard) ? 1.5f : 0.85f;
		Sub->UpsertStreamingSource(Src);
	}

	virtual EGMADAProviderReadiness QueryReadiness(FName SectorId) const override
	{
		const UTricityHighwayCorridorSubsystem* Sub = Owner.Get();
		return Sub ? Sub->QueryGmadSectorReadiness(SectorId) : EGMADAProviderReadiness::Unsupported;
	}

	virtual void Shutdown() override
	{
		Owner.Reset();
	}

private:
	TWeakObjectPtr<UTricityHighwayCorridorSubsystem> Owner;
};

namespace
{
	FString ShortMapNameOf(const UWorld* World)
	{
		if (!World)
		{
			return FString();
		}
		FString Name = FPackageName::GetShortName(World->GetOutermost()->GetName());
		// Strip UEDPIE_0_ prefix in PIE sessions
		if (Name.StartsWith(TEXT("UEDPIE_")))
		{
			int32 SecondUnderscore = INDEX_NONE;
			if (Name.FindChar(TEXT('_'), SecondUnderscore))
			{
				const int32 Third = Name.Find(TEXT("_"), ESearchCase::CaseSensitive, ESearchDir::FromStart, SecondUnderscore + 1);
				if (Third != INDEX_NONE)
				{
					Name = Name.Mid(Third + 1);
				}
			}
		}
		return Name;
	}

	FColor DebugColorForRLOD(ETricityRoadLOD RLOD)
	{
		switch (RLOD)
		{
		case ETricityRoadLOD::RLOD0: return FColor(0, 230, 120);
		case ETricityRoadLOD::RLOD1: return FColor(120, 230, 40);
		case ETricityRoadLOD::RLOD2: return FColor(255, 200, 30);
		case ETricityRoadLOD::RLOD3: return FColor(255, 115, 30);
		case ETricityRoadLOD::RLOD4: return FColor(180, 90, 255);
		default: return FColor(110, 110, 120);
		}
	}
}

bool UTricityHighwayCorridorSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE);
}

void UTricityHighwayCorridorSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (const UTricityHighwaysSettings* Settings = GetDefault<UTricityHighwaysSettings>())
	{
		Policy = Settings->StreamingPolicy;
	}
	RegisterConsoleCommands();
}

void UTricityHighwayCorridorSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	bWorldBegun = true;

	if (UGMADAWorldSubsystem* GmadWorld = InWorld.GetSubsystem<UGMADAWorldSubsystem>())
	{
		GmadPilotHandle = GmadWorld->OnPilotStateChanged.AddLambda([this](bool bActive, uint32)
		{
			if (bActive)
			{
				RegisterWithGmad();
			}
			else
			{
				UnregisterFromGmad();
			}
		});
		if (GmadWorld->IsPilotActive())
		{
			RegisterWithGmad();
		}
	}

	AutoRegisterMapCorridors();
	ForceEvaluateNow();
}

void UTricityHighwayCorridorSubsystem::Deinitialize()
{
	UnregisterConsoleCommands();
	UnregisterFromGmad();

	if (UWorld* World = GetWorld())
	{
		if (GmadPilotHandle.IsValid())
		{
			if (UGMADAWorldSubsystem* GmadWorld = World->GetSubsystem<UGMADAWorldSubsystem>())
			{
				GmadWorld->OnPilotStateChanged.Remove(GmadPilotHandle);
			}
			GmadPilotHandle.Reset();
		}
	}

	TArray<FName> Ids;
	Corridors.GetKeys(Ids);
	for (const FName& Id : Ids)
	{
		UnregisterCorridorPackage(Id);
	}
	CustomSources.Reset();
	KeepAlivePackages.Reset();
	bWorldBegun = false;
	Super::Deinitialize();
}

TStatId UTricityHighwayCorridorSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UTricityHighwayCorridorSubsystem, STATGROUP_TricityHighways);
}

bool UTricityHighwayCorridorSubsystem::IsTickable() const
{
	return bWorldBegun && Corridors.Num() > 0;
}

void UTricityHighwayCorridorSubsystem::AutoRegisterMapCorridors()
{
	const UTricityHighwaysSettings* Settings = GetDefault<UTricityHighwaysSettings>();
	const UWorld* World = GetWorld();
	if (!Settings || !World)
	{
		return;
	}
	const FString MapName = ShortMapNameOf(World);
	TArray<FTricityMapCorridorBinding> Bindings;
	Settings->FindBindingsForMap(MapName, Bindings);
	for (const FTricityMapCorridorBinding& B : Bindings)
	{
		if (RegisterCorridorPackageByPath(B.PackageAsset))
		{
			UE_LOG(LogTricityHighways, Display,
				TEXT("[TricityHwy] Auto-registered corridor '%s' for map '%s' from '%s'."),
				*B.CorridorId.ToString(), *MapName, *B.PackageAsset.ToString());
		}
		else
		{
			UE_LOG(LogTricityHighways, Warning,
				TEXT("[TricityHwy] Failed to auto-register corridor '%s' from '%s'."),
				*B.CorridorId.ToString(), *B.PackageAsset.ToString());
		}
	}
}

bool UTricityHighwayCorridorSubsystem::RegisterCorridorPackageByPath(const FSoftObjectPath& PackagePath)
{
	if (PackagePath.IsNull())
	{
		return false;
	}
	UTricityCorridorPackage* Pkg = Cast<UTricityCorridorPackage>(PackagePath.TryLoad());
	if (!Pkg)
	{
		UE_LOG(LogTricityHighways, Error, TEXT("[TricityHwy] Could not load corridor package '%s'."), *PackagePath.ToString());
		return false;
	}
	return RegisterCorridorPackage(Pkg);
}

bool UTricityHighwayCorridorSubsystem::RegisterCorridorPackage(UTricityCorridorPackage* Package)
{
	UWorld* World = GetWorld();
	if (!World || !Package)
	{
		return false;
	}
	TArray<FString> ValidationErrors;
	if (!Package->ValidatePackage(ValidationErrors))
	{
		UE_LOG(LogTricityHighways, Error, TEXT("[TricityHwy] Package '%s' failed validation: %s"),
			*Package->CorridorId.ToString(), *FString::Join(ValidationErrors, TEXT("; ")));
		return false;
	}

	const FName Id = Package->CorridorId;
	if (Corridors.Contains(Id))
	{
		UnregisterCorridorPackage(Id);
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.ObjectFlags |= RF_Transient;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ATricityHighwayCorridorManager* Manager = World->SpawnActor<ATricityHighwayCorridorManager>(
		FVector::ZeroVector, FRotator::ZeroRotator, SpawnParams);
	if (!Manager)
	{
		return false;
	}
	Manager->InitializePools(Id, Policy.InitialCollisionPoolSize, Policy.InitialVisualPoolSize, Policy.InitialHismPoolSize);

	KeepAlivePackages.AddUnique(Package);

	FCorridorRuntime& RT = Corridors.Add(Id);
	RT.CorridorId = Id;
	RT.Package = Package;
	RT.Manager = Manager;
	RT.ChunkStates.SetNum(Package->Chunks.Num());
	RT.PrevVisualRLODs.Init(ETricityRoadLOD::None, Package->Chunks.Num());
	RT.LastDemands.SetNum(Package->Chunks.Num());

	for (const FTricityCorridorChunkRecord& C : Package->Chunks)
	{
		for (const FName& Sec : C.OverlappedGmadSectors)
		{
			if (!Sec.IsNone())
			{
				RT.CoveredGmadSectors.Add(Sec);
			}
		}
	}

	InjectCorridorNavAndTraffic(RT);
	OnCorridorRegistered.Broadcast(Id);

	UE_LOG(LogTricityHighways, Display,
		TEXT("[TricityHwy] Registered package '%s' (%s): carriageways=%d chunks=%d junctions=%d bridges=%d nav_edges=%d"),
		*Id.ToString(), *Package->PackageVersion,
		Package->Carriageways.Num(), Package->Chunks.Num(),
		Package->Junctions.Num(), Package->Bridges.Num(), RT.InjectedNavEdges);

	if (bWorldBegun)
	{
		ForceEvaluateNow();
	}
	return true;
}

bool UTricityHighwayCorridorSubsystem::UnregisterCorridorPackage(FName CorridorId)
{
	FCorridorRuntime* RT = Corridors.Find(CorridorId);
	if (!RT)
	{
		return false;
	}

	for (FChunkRuntime& CS : RT->ChunkStates)
	{
		ReleaseChunkVisualAndHisms(*RT, CS);
		ReleaseChunkCollision(*RT, CS);
		if (CS.CollisionLoadHandle.IsValid())
		{
			CS.CollisionLoadHandle->CancelHandle();
			CS.CollisionLoadHandle.Reset();
		}
		if (CS.VisualLoadHandle.IsValid())
		{
			CS.VisualLoadHandle->CancelHandle();
			CS.VisualLoadHandle.Reset();
		}
	}

	RemoveCorridorNavAndTraffic(*RT);

	if (IsValid(RT->Manager))
	{
		RT->Manager->ReleaseAllActive();
		RT->Manager->Destroy();
	}
	if (RT->Package)
	{
		KeepAlivePackages.Remove(RT->Package);
	}

	Corridors.Remove(CorridorId);
	OnCorridorUnregistered.Broadcast(CorridorId);
	UE_LOG(LogTricityHighways, Display, TEXT("[TricityHwy] Unregistered corridor package '%s'."), *CorridorId.ToString());
	return true;
}

bool UTricityHighwayCorridorSubsystem::HasCorridorPackage(FName CorridorId) const
{
	return Corridors.Contains(CorridorId);
}

TArray<FName> UTricityHighwayCorridorSubsystem::GetRegisteredCorridorIds() const
{
	TArray<FName> Out;
	Corridors.GetKeys(Out);
	Out.Sort(FNameLexicalLess());
	return Out;
}

void UTricityHighwayCorridorSubsystem::UpsertStreamingSource(const FTricityHighwayStreamingSource& Source)
{
	if (!Source.SourceId.IsNone())
	{
		CustomSources.Add(Source.SourceId, Source);
	}
}

void UTricityHighwayCorridorSubsystem::RemoveStreamingSource(FName SourceId)
{
	CustomSources.Remove(SourceId);
}

void UTricityHighwayCorridorSubsystem::RegisterWithGmad()
{
	UWorld* World = GetWorld();
	if (!World || bGmadProviderRegistered)
	{
		return;
	}
	if (UGMADASectorStreamingSubsystem* GmadStream = World->GetSubsystem<UGMADASectorStreamingSubsystem>())
	{
		GmadProvider = MakeShared<FGMADATricityHighwayProvider>(this);
		GmadStream->RegisterProvider(GmadProvider.ToSharedRef());
		bGmadProviderRegistered = true;
		UE_LOG(LogTricityHighways, Log, TEXT("[TricityHwy] Registered GMADA sector provider 'TricityHighways'."));
	}
}

void UTricityHighwayCorridorSubsystem::UnregisterFromGmad()
{
	UWorld* World = GetWorld();
	if (World)
	{
		if (UGMADASectorStreamingSubsystem* GmadStream = World->GetSubsystem<UGMADASectorStreamingSubsystem>())
		{
			GmadStream->ReleaseConsumer(FName(TEXT("TricityHighways")));
			if (bGmadProviderRegistered)
			{
				GmadStream->UnregisterProvider(FName(TEXT("TricityHighways")));
			}
		}
	}
	ActiveGmadLeaseSectors.Reset();
	bGmadProviderRegistered = false;
	GmadProvider.Reset();
}

bool UTricityHighwayCorridorSubsystem::HandlesGmadSector(FName SectorId) const
{
	for (const auto& Pair : Corridors)
	{
		if (Pair.Value.CoveredGmadSectors.Contains(SectorId))
		{
			return true;
		}
	}
	return false;
}

EGMADAProviderReadiness UTricityHighwayCorridorSubsystem::QueryGmadSectorReadiness(FName SectorId) const
{
	bool bMatchedAny = false;
	bool bAnyLoading = false;
	bool bAnyReady = false;
	for (const auto& Pair : Corridors)
	{
		const FCorridorRuntime& RT = Pair.Value;
		if (!RT.Package || !RT.CoveredGmadSectors.Contains(SectorId))
		{
			continue;
		}
		for (int32 i = 0; i < RT.Package->Chunks.Num(); ++i)
		{
			const FTricityCorridorChunkRecord& C = RT.Package->Chunks[i];
			if (!C.HasCollision() || !C.OverlappedGmadSectors.Contains(SectorId))
			{
				continue;
			}
			bMatchedAny = true;
			const FChunkRuntime& CS = RT.ChunkStates[i];
			if (CS.CollisionComp != nullptr && CS.CollisionComp->IsPhysicsStateCreated())
			{
				bAnyReady = true;
			}
			else if (CS.State == ETricityHighwayChunkState::LoadingCollision)
			{
				bAnyLoading = true;
			}
		}
	}
	if (!bMatchedAny) return EGMADAProviderReadiness::Unsupported;
	if (bAnyReady && !bAnyLoading) return EGMADAProviderReadiness::Activated;
	if (bAnyReady || bAnyLoading) return EGMADAProviderReadiness::Pending;
	return EGMADAProviderReadiness::Loaded;
}

void UTricityHighwayCorridorSubsystem::SyncGmadSectorLeases()
{
	UWorld* World = GetWorld();
	UGMADASectorStreamingSubsystem* GmadStream = World ? World->GetSubsystem<UGMADASectorStreamingSubsystem>() : nullptr;
	if (!GmadStream || !GmadStream->IsActive())
	{
		return;
	}
	TSet<FName> DesiredSectors;
	TMap<FName, FVector> FocusBySector;
	for (const auto& Pair : Corridors)
	{
		const FCorridorRuntime& RT = Pair.Value;
		if (!RT.Package) continue;
		for (int32 i = 0; i < RT.Package->Chunks.Num(); ++i)
		{
			if (!RT.LastDemands.IsValidIndex(i) || !RT.LastDemands[i].bNeedCollision) continue;
			const FTricityCorridorChunkRecord& C = RT.Package->Chunks[i];
			for (const FName& Sec : C.OverlappedGmadSectors)
			{
				if (!Sec.IsNone())
				{
					DesiredSectors.Add(Sec);
					FocusBySector.FindOrAdd(Sec, C.Bounds.GetCenter());
				}
			}
		}
	}
	if (DesiredSectors.Num() == ActiveGmadLeaseSectors.Num() && DesiredSectors.Difference(ActiveGmadLeaseSectors).IsEmpty())
	{
		return;
	}
	if (DesiredSectors.IsEmpty())
	{
		GmadStream->ReleaseDemand(FName(TEXT("TricityHighways.CorridorLookahead")));
		ActiveGmadLeaseSectors.Reset();
		return;
	}
	FGMADADemandRequest Req;
	Req.DemandId = FName(TEXT("TricityHighways.CorridorLookahead"));
	Req.ConsumerId = FName(TEXT("TricityHighways"));
	Req.Class = EGMADADemandClass::Navigation;
	Req.SectorIds = DesiredSectors.Array();
	Req.FocusCm = FocusBySector;
	FName Status;
	if (GmadStream->AcquireDemand(Req, Status))
	{
		ActiveGmadLeaseSectors = MoveTemp(DesiredSectors);
	}
}

void UTricityHighwayCorridorSubsystem::InjectCorridorNavAndTraffic(FCorridorRuntime& Corridor)
{
	UWorld* World = GetWorld();
	UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
	UTricityMapDataSubsystem* MapSub = GI ? GI->GetSubsystem<UTricityMapDataSubsystem>() : nullptr;
	if (!MapSub || !Corridor.Package)
	{
		return;
	}
	const UTricityCorridorPackage& Pkg = *Corridor.Package;
	if (Pkg.NavNodes.IsEmpty() || Pkg.NavEdges.IsEmpty())
	{
		return;
	}
	FTricityCorridorGraphOverlay Overlay;
	Overlay.OverlayId = Pkg.CorridorId;
	Overlay.DisplayName = Pkg.DisplayName;
	Overlay.bExtendPlayableBounds = Pkg.bExtendPlayableBounds;
	Overlay.PlayableBoundsMinEnuM = Pkg.PlayableBoundsMinEnuM;
	Overlay.PlayableBoundsMaxEnuM = Pkg.PlayableBoundsMaxEnuM;

	Overlay.Nodes.Reserve(Pkg.NavNodes.Num());
	for (const FTricityHighwayNavNode& N : Pkg.NavNodes)
	{
		Overlay.Nodes.Add({ N.LocalNodeId, N.PositionEnuM, N.bSpliceToExistingGraph });
	}
	Overlay.Edges.Reserve(Pkg.NavEdges.Num());
	for (const FTricityHighwayNavEdge& E : Pkg.NavEdges)
	{
		Overlay.Edges.Add({ E.FromLocalNodeId, E.ToLocalNodeId, E.LengthM, E.SpeedKph, E.LaneCount, E.bOneWay, E.bRoundabout, E.RoadName, E.RoadClass });
	}
	Overlay.Destinations.Reserve(Pkg.Destinations.Num());
	for (const FTricityHighwayDestination& D : Pkg.Destinations)
	{
		FTricityDestinationInfo Info;
		Info.DestId = D.DestId;
		Info.DisplayName = D.DisplayName;
		Info.Category = D.Category;
		Info.PositionEnuM = D.PositionEnuM;
		Info.ParkingBaysEnuM = D.ParkingBaysEnuM;
		Info.ApproachHint = D.ApproachHint;
		Overlay.Destinations.Add(MoveTemp(Info));
	}

	Corridor.InjectedNavEdges = MapSub->RegisterCorridorOverlay(Overlay);
}

void UTricityHighwayCorridorSubsystem::RemoveCorridorNavAndTraffic(FCorridorRuntime& Corridor)
{
	UWorld* World = GetWorld();
	UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
	if (UTricityMapDataSubsystem* MapSub = GI ? GI->GetSubsystem<UTricityMapDataSubsystem>() : nullptr)
	{
		MapSub->UnregisterCorridorOverlay(Corridor.CorridorId);
	}
	Corridor.InjectedNavEdges = 0;
}

void UTricityHighwayCorridorSubsystem::GatherStreamingSources(TArray<FTricityHighwayStreamingSource>& OutSources) const
{
	OutSources.Reset();
	const UWorld* World = GetWorld();
	if (World)
	{
		int32 PlayerIdx = 0;
		for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
		{
			const APlayerController* PC = It->Get();
			if (!PC) continue;

			if (const APawn* Pawn = PC->GetPawn())
			{
				FTricityHighwayStreamingSource Src;
				Src.SourceId = FName(*FString::Printf(TEXT("PlayerPawn_%d"), PlayerIdx));
				Src.WorldLocationCm = Pawn->GetActorLocation();
				Src.VelocityCmPerSec = Pawn->GetVelocity();
				Src.ForwardDir = Pawn->GetActorForwardVector();
				Src.bRequireCollision = true;
				Src.PriorityWeight = 1.0f;
				OutSources.Add(Src);
			}
			if (PC->PlayerCameraManager)
			{
				const FVector CamLoc = PC->PlayerCameraManager->GetCameraLocation();
				const APawn* Pawn = PC->GetPawn();
				// Add separate visual camera source when camera is detached (e.g. probe views or drone/spectator)
				if (!Pawn || FVector::DistSquared(CamLoc, Pawn->GetActorLocation()) > FMath::Square(1500.0))
				{
					FTricityHighwayStreamingSource CamSrc;
					CamSrc.SourceId = FName(*FString::Printf(TEXT("PlayerCam_%d"), PlayerIdx));
					CamSrc.WorldLocationCm = CamLoc;
					CamSrc.VelocityCmPerSec = FVector::ZeroVector;
					CamSrc.ForwardDir = PC->PlayerCameraManager->GetCameraRotation().Vector();
					CamSrc.bRequireCollision = !Pawn;
					CamSrc.PriorityWeight = 0.8f;
					OutSources.Add(CamSrc);
				}
			}
			++PlayerIdx;
		}
	}

	for (const auto& Pair : CustomSources)
	{
		OutSources.Add(Pair.Value);
	}
}

void UTricityHighwayCorridorSubsystem::Tick(float DeltaTime)
{
	SCOPE_CYCLE_COUNTER(STAT_TricityHwy_Tick);
	const double T0 = FPlatformTime::Seconds();

	EvalAccumulator += DeltaTime;
	if (EvalAccumulator >= Policy.EvaluationIntervalSeconds)
	{
		EvalAccumulator = 0.0f;
		EvaluateAllCorridors(GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0);
	}

	const double TickUs = (FPlatformTime::Seconds() - T0) * 1e6;
	UpdateMetricsAndDebug(TickUs);

	if (CVarTricityHwyDebug.GetValueOnGameThread() > 0)
	{
		DrawDebugOverlay();
	}
}

void UTricityHighwayCorridorSubsystem::ForceEvaluateNow()
{
	EvaluateAllCorridors(GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0);
	UpdateMetricsAndDebug(0.0);
}

TSoftObjectPtr<UStaticMesh> UTricityHighwayCorridorSubsystem::ResolveVisualMeshForRLOD(
	const FTricityCorridorChunkRecord& Chunk,
	ETricityRoadLOD RLOD)
{
	switch (Chunk.ChunkTier)
	{
	case ETricityRoadLOD::RLOD0:
		if (RLOD == ETricityRoadLOD::RLOD0)
		{
			return !Chunk.VisualMeshRLOD0.IsNull() ? Chunk.VisualMeshRLOD0 : Chunk.VisualMeshRLOD1;
		}
		if (RLOD == ETricityRoadLOD::RLOD1)
		{
			return !Chunk.VisualMeshRLOD1.IsNull() ? Chunk.VisualMeshRLOD1 : Chunk.VisualMeshRLOD0;
		}
		return TSoftObjectPtr<UStaticMesh>();
	case ETricityRoadLOD::RLOD2:
	case ETricityRoadLOD::RLOD3:
	case ETricityRoadLOD::RLOD4:
		return (RLOD == Chunk.ChunkTier) ? Chunk.MergedDistanceVisualMesh : TSoftObjectPtr<UStaticMesh>();
	default:
		return TSoftObjectPtr<UStaticMesh>();
	}
}

void UTricityHighwayCorridorSubsystem::EvaluateAllCorridors(double NowSec)
{
	SCOPE_CYCLE_COUNTER(STAT_TricityHwy_Evaluate);

	GatherStreamingSources(LastGatheredSources);
	TArray<FPendingLoadRequest> LoadQueue;
	const int32 ForcedLod = CVarTricityHwyForceLod.GetValueOnGameThread();

	for (auto& Pair : Corridors)
	{
		FCorridorRuntime& RT = Pair.Value;
		if (!RT.Package || !IsValid(RT.Manager))
		{
			continue;
		}
		FTricityHighwaySpatialQuery::EvaluatePackageDemand(
			*RT.Package,
			LastGatheredSources,
			Policy,
			RT.PrevVisualRLODs,
			ForcedLod,
			RT.LastDemands,
			&RT.LastProjections);

		ProcessChunkDemands(RT, NowSec, LoadQueue);
	}

	DispatchLoadQueue(LoadQueue);
	SyncGmadSectorLeases();
}

void UTricityHighwayCorridorSubsystem::ProcessChunkDemands(
	FCorridorRuntime& Corridor,
	double NowSec,
	TArray<FPendingLoadRequest>& OutLoadQueue)
{
	const UTricityCorridorPackage& Pkg = *Corridor.Package;
	const int32 NumChunks = Pkg.Chunks.Num();

	for (int32 i = 0; i < NumChunks; ++i)
	{
		const FTricityCorridorChunkRecord& Chunk = Pkg.Chunks[i];
		const FTricityChunkDemand& Demand = Corridor.LastDemands[i];
		FChunkRuntime& CS = Corridor.ChunkStates[i];

		const bool bHasAnyDemand = Demand.bNeedCollision || (Demand.DesiredVisualRLOD != ETricityRoadLOD::None);

		// ---- 1. COLLISION-FIRST LIFECYCLE ----
		if (Demand.bNeedCollision && Chunk.HasCollision())
		{
			CS.CooldownExpireSec = 0.0;
			if (!CS.CollisionComp)
			{
				if (UStaticMesh* AlreadyLoaded = Chunk.CollisionMesh.Get())
				{
					CS.CollisionComp = Corridor.Manager->AcquireCollisionComponent(AlreadyLoaded, Chunk.WorldOriginCm, Chunk.ChunkId);
					CS.State = ETricityHighwayChunkState::CollisionReady;
					OnChunkCollisionReady.Broadcast(Corridor.CorridorId, Chunk.ChunkId);
				}
				else if (!CS.CollisionLoadHandle.IsValid())
				{
					FPendingLoadRequest Req;
					Req.CorridorId = Corridor.CorridorId;
					Req.ChunkIndex = i;
					Req.bIsCollision = true;
					Req.Priority = 10000.0f + Demand.PriorityScore; // Collision ALWAYS strictly outranks visuals!
					OutLoadQueue.Add(Req);
				}
			}
			else if (CS.State == ETricityHighwayChunkState::CoolingDown || CS.State == ETricityHighwayChunkState::Unloaded)
			{
				CS.State = (CS.VisualComp != nullptr) ? ETricityHighwayChunkState::Active : ETricityHighwayChunkState::CollisionReady;
			}
		}
		else if (!Demand.bNeedCollision && !Demand.bLockCollision && (CS.CollisionComp || CS.CollisionLoadHandle.IsValid()))
		{
			if (!bHasAnyDemand)
			{
				if (CS.CooldownExpireSec <= 0.0)
				{
					CS.CooldownExpireSec = NowSec + Policy.UnloadCooldownSeconds;
					CS.State = ETricityHighwayChunkState::CoolingDown;
				}
				else if (NowSec >= CS.CooldownExpireSec)
				{
					ReleaseChunkVisualAndHisms(Corridor, CS);
					ReleaseChunkCollision(Corridor, CS);
					CS.State = ETricityHighwayChunkState::Unloaded;
					CS.CooldownExpireSec = 0.0;
				}
			}
			else
			{
				// Still visually needed (e.g. far away) -> release collision safely since outside lock radius
				ReleaseChunkCollision(Corridor, CS);
			}
		}

		// Collision-first hard gate: if collision is required on this chunk, NEVER activate visuals before collision is ready!
		const bool bCollisionSatisfiedForVisual = (!Demand.bNeedCollision) || (!Chunk.HasCollision()) || (CS.CollisionComp != nullptr);

		// ---- 2. VISUAL RLOD0-RLOD4 LIFECYCLE ----
		if (Demand.DesiredVisualRLOD != ETricityRoadLOD::None && bCollisionSatisfiedForVisual)
		{
			CS.CooldownExpireSec = 0.0;
			const ETricityRoadLOD TargetRLOD = Demand.DesiredVisualRLOD;
			const TSoftObjectPtr<UStaticMesh> TargetSoft = ResolveVisualMeshForRLOD(Chunk, TargetRLOD);

			if (!TargetSoft.IsNull() && CS.ActiveVisualRLOD != TargetRLOD)
			{
				if (UStaticMesh* LoadedVis = TargetSoft.Get())
				{
					if (CS.VisualComp)
					{
						Corridor.Manager->ReleaseVisualComponent(CS.VisualComp);
						CS.VisualComp = nullptr;
					}
					CS.VisualComp = Corridor.Manager->AcquireVisualComponent(LoadedVis, Chunk.WorldOriginCm, Chunk.ChunkId);
					CS.ActiveVisualRLOD = TargetRLOD;
					CS.LoadingVisualRLOD = ETricityRoadLOD::None;
					CS.State = ETricityHighwayChunkState::Active;
				}
				else if (CS.LoadingVisualRLOD != TargetRLOD || !CS.VisualLoadHandle.IsValid())
				{
					FPendingLoadRequest Req;
					Req.CorridorId = Corridor.CorridorId;
					Req.ChunkIndex = i;
					Req.bIsCollision = false;
					Req.TargetRLOD = TargetRLOD;
					Req.Priority = 1000.0f + Demand.PriorityScore;
					OutLoadQueue.Add(Req);
				}
			}

			// ---- 3. ROADSIDE HISM BATCHES (RLOD-gated, pooled, async) ----
			if (Chunk.HismBatches.Num() > 0 && CS.ActiveVisualRLOD != ETricityRoadLOD::None)
			{
				if (CS.ActiveHisms.Num() != Chunk.HismBatches.Num())
				{
					ReleaseChunkHisms(Corridor, CS);
					CS.ActiveHisms.SetNum(Chunk.HismBatches.Num());
				}
				for (int32 bIdx = 0; bIdx < Chunk.HismBatches.Num(); ++bIdx)
				{
					const FTricityHismPropBatch& Batch = Chunk.HismBatches[bIdx];
					FActiveHismRuntime& HR = CS.ActiveHisms[bIdx];
					HR.BatchIndex = bIdx;
					const bool bWantBatch = static_cast<uint8>(CS.ActiveVisualRLOD) <= static_cast<uint8>(Batch.MaxActiveRLOD)
						&& !Batch.StaticMesh.IsNull() && Batch.WorldTransforms.Num() > 0;
					if (bWantBatch)
					{
						if (!HR.Component)
						{
							if (UStaticMesh* LoadedProp = Batch.StaticMesh.Get())
							{
								HR.Component = Corridor.Manager->AcquireHismComponent(Batch, LoadedProp);
								HR.bLoading = false;
							}
							else if (!HR.bLoading || !HR.LoadHandle.IsValid())
							{
								FPendingLoadRequest Req;
								Req.CorridorId = Corridor.CorridorId;
								Req.ChunkIndex = i;
								Req.HismBatchIndex = bIdx;
								Req.Priority = 100.0f + Demand.PriorityScore * 0.1f;
								OutLoadQueue.Add(Req);
							}
						}
					}
					else if (HR.Component || HR.LoadHandle.IsValid())
					{
						if (HR.LoadHandle.IsValid())
						{
							HR.LoadHandle->CancelHandle();
							HR.LoadHandle.Reset();
						}
						HR.bLoading = false;
						if (HR.Component)
						{
							Corridor.Manager->ReleaseHismComponent(HR.Component);
							HR.Component = nullptr;
						}
					}
				}
			}
		}
		else if (Demand.DesiredVisualRLOD == ETricityRoadLOD::None && (CS.VisualComp || CS.ActiveHisms.Num() > 0 || CS.VisualLoadHandle.IsValid()))
		{
			if (CS.CooldownExpireSec <= 0.0)
			{
				CS.CooldownExpireSec = NowSec + Policy.UnloadCooldownSeconds;
				if (!CS.CollisionComp)
				{
					CS.State = ETricityHighwayChunkState::CoolingDown;
				}
			}
			else if (NowSec >= CS.CooldownExpireSec)
			{
				ReleaseChunkVisualAndHisms(Corridor, CS);
				if (!CS.CollisionComp)
				{
					CS.State = ETricityHighwayChunkState::Unloaded;
				}
				else
				{
					CS.State = ETricityHighwayChunkState::CollisionReady;
				}
				CS.CooldownExpireSec = 0.0;
			}
		}

		Corridor.PrevVisualRLODs[i] = CS.ActiveVisualRLOD;
	}
}

void UTricityHighwayCorridorSubsystem::DispatchLoadQueue(TArray<FPendingLoadRequest>& LoadQueue)
{
	if (LoadQueue.IsEmpty())
	{
		return;
	}
	// Strict priority sort: ALL collision requests come first, then closest RLOD0/1, then RLOD2/3/4, then HISMs!
	LoadQueue.Sort([](const FPendingLoadRequest& A, const FPendingLoadRequest& B)
	{
		return A.Priority > B.Priority;
	});

	for (const FPendingLoadRequest& Req : LoadQueue)
	{
		// Collision requests bypass concurrency cap if we are near limit, up to 2x cap, so collision never starves!
		const int32 EffectiveCap = Req.bIsCollision ? (Policy.MaxConcurrentAsyncLoads * 2) : Policy.MaxConcurrentAsyncLoads;
		if (InFlightLoads >= EffectiveCap)
		{
			if (!Req.bIsCollision)
			{
				break;
			}
			continue;
		}

		FCorridorRuntime* RT = Corridors.Find(Req.CorridorId);
		if (!RT || !RT->Package || !RT->Package->Chunks.IsValidIndex(Req.ChunkIndex))
		{
			continue;
		}
		const FTricityCorridorChunkRecord& Chunk = RT->Package->Chunks[Req.ChunkIndex];
		FChunkRuntime& CS = RT->ChunkStates[Req.ChunkIndex];

		if (Req.bIsCollision)
		{
			if (CS.CollisionLoadHandle.IsValid()) continue;
			const FSoftObjectPath Path = Chunk.CollisionMesh.ToSoftObjectPath();
			if (Path.IsNull()) continue;
			CS.State = ETricityHighwayChunkState::LoadingCollision;
			++InFlightLoads;
			++Metrics.AsyncLoadsStarted;
			const FName CId = Req.CorridorId;
			const int32 CIdx = Req.ChunkIndex;
			CS.CollisionLoadHandle = StreamableManager.RequestAsyncLoad(
				Path,
				FStreamableDelegate::CreateWeakLambda(this, [this, CId, CIdx]()
				{
					OnCollisionAssetLoaded(CId, CIdx);
				}),
				FStreamableManager::AsyncLoadHighPriority);
		}
		else if (Req.HismBatchIndex != INDEX_NONE)
		{
			if (!Chunk.HismBatches.IsValidIndex(Req.HismBatchIndex) || !CS.ActiveHisms.IsValidIndex(Req.HismBatchIndex)) continue;
			FActiveHismRuntime& HR = CS.ActiveHisms[Req.HismBatchIndex];
			if (HR.bLoading && HR.LoadHandle.IsValid()) continue;
			const FSoftObjectPath Path = Chunk.HismBatches[Req.HismBatchIndex].StaticMesh.ToSoftObjectPath();
			if (Path.IsNull()) continue;
			HR.bLoading = true;
			++InFlightLoads;
			++Metrics.AsyncLoadsStarted;
			const FName CId = Req.CorridorId;
			const int32 CIdx = Req.ChunkIndex;
			const int32 BIdx = Req.HismBatchIndex;
			HR.LoadHandle = StreamableManager.RequestAsyncLoad(
				Path,
				FStreamableDelegate::CreateWeakLambda(this, [this, CId, CIdx, BIdx]()
				{
					OnHismAssetLoaded(CId, CIdx, BIdx);
				}),
				FStreamableManager::DefaultAsyncLoadPriority);
		}
		else
		{
			if (CS.LoadingVisualRLOD == Req.TargetRLOD && CS.VisualLoadHandle.IsValid()) continue;
			const TSoftObjectPtr<UStaticMesh> Soft = ResolveVisualMeshForRLOD(Chunk, Req.TargetRLOD);
			const FSoftObjectPath Path = Soft.ToSoftObjectPath();
			if (Path.IsNull()) continue;
			if (CS.VisualLoadHandle.IsValid())
			{
				if (CS.VisualLoadHandle->IsLoadingInProgress())
				{
					InFlightLoads = FMath::Max(0, InFlightLoads - 1);
				}
				CS.VisualLoadHandle->CancelHandle();
				CS.VisualLoadHandle.Reset();
			}
			CS.LoadingVisualRLOD = Req.TargetRLOD;
			if (CS.State != ETricityHighwayChunkState::Active)
			{
				CS.State = ETricityHighwayChunkState::LoadingVisual;
			}
			++InFlightLoads;
			++Metrics.AsyncLoadsStarted;
			const FName CId = Req.CorridorId;
			const int32 CIdx = Req.ChunkIndex;
			const ETricityRoadLOD RLOD = Req.TargetRLOD;
			CS.VisualLoadHandle = StreamableManager.RequestAsyncLoad(
				Path,
				FStreamableDelegate::CreateWeakLambda(this, [this, CId, CIdx, RLOD]()
				{
					OnVisualAssetLoaded(CId, CIdx, RLOD);
				}),
				FStreamableManager::DefaultAsyncLoadPriority);
		}
	}
}

void UTricityHighwayCorridorSubsystem::OnCollisionAssetLoaded(FName CorridorId, int32 ChunkIndex)
{
	InFlightLoads = FMath::Max(0, InFlightLoads - 1);
	++Metrics.AsyncLoadsCompleted;

	FCorridorRuntime* RT = Corridors.Find(CorridorId);
	if (!RT || !RT->Package || !IsValid(RT->Manager) || !RT->Package->Chunks.IsValidIndex(ChunkIndex))
	{
		return;
	}
	const FTricityCorridorChunkRecord& Chunk = RT->Package->Chunks[ChunkIndex];
	FChunkRuntime& CS = RT->ChunkStates[ChunkIndex];
	CS.CollisionLoadHandle.Reset();
	if (UStaticMesh* Mesh = Chunk.CollisionMesh.Get())
	{
		if (!CS.CollisionComp && RT->LastDemands.IsValidIndex(ChunkIndex) && RT->LastDemands[ChunkIndex].bNeedCollision)
		{
			CS.CollisionComp = RT->Manager->AcquireCollisionComponent(Mesh, Chunk.WorldOriginCm, Chunk.ChunkId);
			CS.State = (CS.VisualComp != nullptr) ? ETricityHighwayChunkState::Active : ETricityHighwayChunkState::CollisionReady;
			OnChunkCollisionReady.Broadcast(CorridorId, Chunk.ChunkId);
		}
	}
}

void UTricityHighwayCorridorSubsystem::OnVisualAssetLoaded(FName CorridorId, int32 ChunkIndex, ETricityRoadLOD LoadedRLOD)
{
	InFlightLoads = FMath::Max(0, InFlightLoads - 1);
	++Metrics.AsyncLoadsCompleted;

	FCorridorRuntime* RT = Corridors.Find(CorridorId);
	if (!RT || !RT->Package || !IsValid(RT->Manager) || !RT->Package->Chunks.IsValidIndex(ChunkIndex))
	{
		return;
	}
	const FTricityCorridorChunkRecord& Chunk = RT->Package->Chunks[ChunkIndex];
	FChunkRuntime& CS = RT->ChunkStates[ChunkIndex];
	CS.VisualLoadHandle.Reset();
	if (CS.LoadingVisualRLOD != LoadedRLOD)
	{
		return;
	}
	CS.LoadingVisualRLOD = ETricityRoadLOD::None;
	const TSoftObjectPtr<UStaticMesh> Soft = ResolveVisualMeshForRLOD(Chunk, LoadedRLOD);
	if (UStaticMesh* Mesh = Soft.Get())
	{
		if (RT->LastDemands.IsValidIndex(ChunkIndex) && RT->LastDemands[ChunkIndex].DesiredVisualRLOD == LoadedRLOD)
		{
			if (CS.VisualComp)
			{
				RT->Manager->ReleaseVisualComponent(CS.VisualComp);
			}
			CS.VisualComp = RT->Manager->AcquireVisualComponent(Mesh, Chunk.WorldOriginCm, Chunk.ChunkId);
			CS.ActiveVisualRLOD = LoadedRLOD;
			CS.State = ETricityHighwayChunkState::Active;
		}
	}
}

void UTricityHighwayCorridorSubsystem::OnHismAssetLoaded(FName CorridorId, int32 ChunkIndex, int32 BatchIndex)
{
	InFlightLoads = FMath::Max(0, InFlightLoads - 1);
	++Metrics.AsyncLoadsCompleted;

	FCorridorRuntime* RT = Corridors.Find(CorridorId);
	if (!RT || !RT->Package || !IsValid(RT->Manager) || !RT->Package->Chunks.IsValidIndex(ChunkIndex))
	{
		return;
	}
	const FTricityCorridorChunkRecord& Chunk = RT->Package->Chunks[ChunkIndex];
	FChunkRuntime& CS = RT->ChunkStates[ChunkIndex];
	if (!Chunk.HismBatches.IsValidIndex(BatchIndex) || !CS.ActiveHisms.IsValidIndex(BatchIndex))
	{
		return;
	}
	FActiveHismRuntime& HR = CS.ActiveHisms[BatchIndex];
	HR.LoadHandle.Reset();
	HR.bLoading = false;
	const FTricityHismPropBatch& Batch = Chunk.HismBatches[BatchIndex];
	if (CS.ActiveVisualRLOD != ETricityRoadLOD::None
		&& static_cast<uint8>(CS.ActiveVisualRLOD) <= static_cast<uint8>(Batch.MaxActiveRLOD))
	{
		if (UStaticMesh* Mesh = Batch.StaticMesh.Get())
		{
			if (!HR.Component)
			{
				HR.Component = RT->Manager->AcquireHismComponent(Batch, Mesh);
			}
		}
	}
}

void UTricityHighwayCorridorSubsystem::ReleaseChunkHisms(FCorridorRuntime& Corridor, FChunkRuntime& Runtime)
{
	for (FActiveHismRuntime& HR : Runtime.ActiveHisms)
	{
		if (HR.LoadHandle.IsValid())
		{
			if (HR.LoadHandle->IsLoadingInProgress())
			{
				InFlightLoads = FMath::Max(0, InFlightLoads - 1);
			}
			HR.LoadHandle->CancelHandle();
			HR.LoadHandle.Reset();
		}
		HR.bLoading = false;
		if (HR.Component && IsValid(Corridor.Manager))
		{
			Corridor.Manager->ReleaseHismComponent(HR.Component);
		}
		HR.Component = nullptr;
	}
	Runtime.ActiveHisms.Reset();
}

void UTricityHighwayCorridorSubsystem::ReleaseChunkVisualAndHisms(FCorridorRuntime& Corridor, FChunkRuntime& Runtime)
{
	ReleaseChunkHisms(Corridor, Runtime);
	if (Runtime.VisualLoadHandle.IsValid())
	{
		if (Runtime.VisualLoadHandle->IsLoadingInProgress())
		{
			InFlightLoads = FMath::Max(0, InFlightLoads - 1);
		}
		Runtime.VisualLoadHandle->CancelHandle();
		Runtime.VisualLoadHandle.Reset();
	}
	if (Runtime.VisualComp && IsValid(Corridor.Manager))
	{
		Corridor.Manager->ReleaseVisualComponent(Runtime.VisualComp);
	}
	Runtime.VisualComp = nullptr;
	Runtime.ActiveVisualRLOD = ETricityRoadLOD::None;
	Runtime.LoadingVisualRLOD = ETricityRoadLOD::None;
}

void UTricityHighwayCorridorSubsystem::ReleaseChunkCollision(FCorridorRuntime& Corridor, FChunkRuntime& Runtime)
{
	if (Runtime.CollisionLoadHandle.IsValid())
	{
		if (Runtime.CollisionLoadHandle->IsLoadingInProgress())
		{
			InFlightLoads = FMath::Max(0, InFlightLoads - 1);
		}
		Runtime.CollisionLoadHandle->CancelHandle();
		Runtime.CollisionLoadHandle.Reset();
	}
	if (Runtime.CollisionComp && IsValid(Corridor.Manager))
	{
		Corridor.Manager->ReleaseCollisionComponent(Runtime.CollisionComp);
	}
	Runtime.CollisionComp = nullptr;
}

bool UTricityHighwayCorridorSubsystem::IsCorridorCollisionReadyAt(const FVector& WorldLocationCm, FName& OutCorridorId, FName& OutChunkId) const
{
	OutCorridorId = NAME_None;
	OutChunkId = NAME_None;
	bool bCoveredByAnyChunk = false;

	for (const auto& Pair : Corridors)
	{
		const FCorridorRuntime& RT = Pair.Value;
		if (!RT.Package) continue;
		for (int32 i = 0; i < RT.Package->Chunks.Num(); ++i)
		{
			const FTricityCorridorChunkRecord& C = RT.Package->Chunks[i];
			if (!C.HasCollision()) continue;
			const FBox Expanded = C.Bounds.ExpandBy(FVector(500.0, 500.0, 1500.0));
			if (Expanded.IsInside(WorldLocationCm))
			{
				bCoveredByAnyChunk = true;
				if (RT.ChunkStates[i].CollisionComp != nullptr && RT.ChunkStates[i].CollisionComp->IsPhysicsStateCreated())
				{
					OutCorridorId = RT.CorridorId;
					OutChunkId = C.ChunkId;
					return true;
				}
			}
		}
	}
	return !bCoveredByAnyChunk;
}

bool UTricityHighwayCorridorSubsystem::IsPathCollisionReadyAhead(const FVector& WorldLocationCm, const FVector& VelocityCmPerSec, float LookaheadM) const
{
	const FVector Dir = VelocityCmPerSec.SizeSquared2D() > 10000.0 ? VelocityCmPerSec.GetSafeNormal2D() : FVector::ForwardVector;
	const int32 Steps = FMath::Max(1, FMath::CeilToInt(LookaheadM / 50.0f));
	for (int32 s = 0; s <= Steps; ++s)
	{
		const FVector Probe = WorldLocationCm + Dir * (static_cast<float>(s) * 5000.0f);
		FName CId, ChId;
		if (!IsCorridorCollisionReadyAt(Probe, CId, ChId))
		{
			return false;
		}
	}
	return true;
}

void UTricityHighwayCorridorSubsystem::UpdateMetricsAndDebug(double TickUs)
{
	const int64 PrevStarted = Metrics.AsyncLoadsStarted;
	const int64 PrevCompleted = Metrics.AsyncLoadsCompleted;
	const int32 PrevWarnings = Metrics.CollisionNotReadyWarnings;

	Metrics = FTricityCorridorMetrics();
	Metrics.AsyncLoadsStarted = PrevStarted;
	Metrics.AsyncLoadsCompleted = PrevCompleted;
	Metrics.CollisionNotReadyWarnings = PrevWarnings;
	Metrics.InFlightAsyncLoads = InFlightLoads;
	Metrics.ActivePackages = Corridors.Num();
	Metrics.StreamingSources = LastGatheredSources.Num();

	float BestMinLead = TNumericLimits<float>::Max();
	bool bAnyOnCorridor = false;

	for (const auto& Pair : Corridors)
	{
		const FCorridorRuntime& RT = Pair.Value;
		if (!RT.Package) continue;
		Metrics.TotalChunksRegistered += RT.Package->Chunks.Num();
		Metrics.NavEdgesInjected += RT.InjectedNavEdges;

		if (IsValid(RT.Manager))
		{
			Metrics.PoolCollisionInUse += RT.Manager->GetCollisionInUseCount();
			Metrics.PoolCollisionFree += RT.Manager->GetCollisionFreeCount();
			Metrics.PoolVisualInUse += RT.Manager->GetVisualInUseCount();
			Metrics.PoolVisualFree += RT.Manager->GetVisualFreeCount();
			Metrics.PoolHismInUse += RT.Manager->GetHismInUseCount();
			Metrics.PoolHismFree += RT.Manager->GetHismFreeCount();
			Metrics.ActiveHismComponents += RT.Manager->GetHismInUseCount();
			Metrics.ActiveHismInstances += RT.Manager->GetActiveHismInstanceCount();
			Metrics.TotalPoolReuses += RT.Manager->GetTotalPoolReuses();
			Metrics.TotalPoolAllocations += RT.Manager->GetTotalPoolAllocations();
		}

		for (int32 i = 0; i < RT.ChunkStates.Num(); ++i)
		{
			const FChunkRuntime& CS = RT.ChunkStates[i];
			if (CS.CollisionComp)
			{
				++Metrics.CollisionReadyChunks;
			}
			else if (CS.State == ETricityHighwayChunkState::LoadingCollision)
			{
				++Metrics.CollisionLoadingChunks;
			}
			switch (CS.ActiveVisualRLOD)
			{
			case ETricityRoadLOD::RLOD0: ++Metrics.VisualActiveRLOD0; break;
			case ETricityRoadLOD::RLOD1: ++Metrics.VisualActiveRLOD1; break;
			case ETricityRoadLOD::RLOD2: ++Metrics.VisualActiveRLOD2; break;
			case ETricityRoadLOD::RLOD3: ++Metrics.VisualActiveRLOD3; break;
			case ETricityRoadLOD::RLOD4: ++Metrics.VisualActiveRLOD4; break;
			default: break;
			}
		}

		// Measure collision lead ahead of on-corridor sources!
		for (int32 sIdx = 0; sIdx < RT.LastProjections.Num(); ++sIdx)
		{
			const FTricitySourceCorridorProjection& Proj = RT.LastProjections[sIdx];
			if (!Proj.bOnCorridor) continue;
			float ReadyLeadM = 0.0f;
			float MaxPossibleLeadM = 0.0f;
			bool bUnloadedAheadWithinThreshold = false;
			for (int32 i = 0; i < RT.Package->Chunks.Num(); ++i)
			{
				const FTricityCorridorChunkRecord& C = RT.Package->Chunks[i];
				if (!C.HasCollision() || C.CarriagewayId != Proj.NearestCarriagewayId) continue;
				const float DeltaAhead = (Proj.HeadingAlignment >= 0.0f)
					? (C.EndChainageM - Proj.ChainageM)
					: (Proj.ChainageM - C.StartChainageM);
				const float DeltaStart = (Proj.HeadingAlignment >= 0.0f)
					? (C.StartChainageM - Proj.ChainageM)
					: (Proj.ChainageM - C.EndChainageM);
				if (DeltaAhead > MaxPossibleLeadM)
				{
					MaxPossibleLeadM = DeltaAhead;
				}
				if (RT.ChunkStates[i].CollisionComp)
				{
					if (DeltaAhead > ReadyLeadM)
					{
						ReadyLeadM = DeltaAhead;
					}
				}
				else if (DeltaAhead > 0.0f && DeltaStart < 30.0f)
				{
					bUnloadedAheadWithinThreshold = true;
				}
			}
			if (MaxPossibleLeadM > 30.0f)
			{
				bAnyOnCorridor = true;
				BestMinLead = FMath::Min(BestMinLead, ReadyLeadM);
			}
			if (bUnloadedAheadWithinThreshold && LastGatheredSources.IsValidIndex(sIdx) && LastGatheredSources[sIdx].bRequireCollision)
			{
				++Metrics.CollisionNotReadyWarnings;
			}
		}
	}

	Metrics.MinCollisionLeadAheadM = bAnyOnCorridor ? BestMinLead : 0.0f;

	if (TickUs > 0.0)
	{
		++TickSampleCount;
		TotalTickUsAccum += TickUs;
		Metrics.LastTickUs = TickUs;
		Metrics.AvgTickUs = TotalTickUsAccum / static_cast<double>(TickSampleCount);
		Metrics.PeakTickUs = FMath::Max(Metrics.PeakTickUs, TickUs);
	}

	SET_DWORD_STAT(STAT_TricityHwy_ColReady, Metrics.CollisionReadyChunks);
	SET_DWORD_STAT(STAT_TricityHwy_VisActive,
		Metrics.VisualActiveRLOD0 + Metrics.VisualActiveRLOD1 + Metrics.VisualActiveRLOD2 + Metrics.VisualActiveRLOD3 + Metrics.VisualActiveRLOD4);
	SET_DWORD_STAT(STAT_TricityHwy_HismInstances, Metrics.ActiveHismInstances);
}

void UTricityHighwayCorridorSubsystem::DrawDebugOverlay() const
{
#if !UE_BUILD_SHIPPING
	const int32 Mode = CVarTricityHwyDebug.GetValueOnGameThread();
	if (Mode <= 0) return;

	if (GEngine)
	{
		const FString HudLine = FString::Printf(
			TEXT("[TricityHwy] Pkgs=%d Src=%d | ColReady=%d (Load=%d Lead=%.0fm) | RLOD 0:%d 1:%d 2:%d 3:%d 4:%d | HISM=%d(%d) | PoolReuse=%lld/%lld | Tick=%.0fus"),
			Metrics.ActivePackages, Metrics.StreamingSources,
			Metrics.CollisionReadyChunks, Metrics.CollisionLoadingChunks, Metrics.MinCollisionLeadAheadM,
			Metrics.VisualActiveRLOD0, Metrics.VisualActiveRLOD1, Metrics.VisualActiveRLOD2, Metrics.VisualActiveRLOD3, Metrics.VisualActiveRLOD4,
			Metrics.ActiveHismComponents, Metrics.ActiveHismInstances,
			Metrics.TotalPoolReuses, Metrics.TotalPoolAllocations, Metrics.LastTickUs);
		GEngine->AddOnScreenDebugMessage(49102, 0.0f, FColor::Cyan, HudLine);
	}

	if (Mode >= 2)
	{
		const UWorld* World = GetWorld();
		if (!World) return;
		for (const auto& Pair : Corridors)
		{
			const FCorridorRuntime& RT = Pair.Value;
			if (!RT.Package) continue;
			for (int32 i = 0; i < RT.Package->Chunks.Num(); ++i)
			{
				const FTricityCorridorChunkRecord& C = RT.Package->Chunks[i];
				const FChunkRuntime& CS = RT.ChunkStates[i];
				if (CS.CollisionComp)
				{
					DrawDebugBox(World, C.Bounds.GetCenter(), C.Bounds.GetExtent() + FVector(0, 0, 80), FColor::Blue, false, 0.0f, 0, 12.0f);
				}
				if (CS.ActiveVisualRLOD != ETricityRoadLOD::None)
				{
					DrawDebugBox(World, C.Bounds.GetCenter(), C.Bounds.GetExtent(), DebugColorForRLOD(CS.ActiveVisualRLOD), false, 0.0f, 0, 6.0f);
				}
			}
			for (const FTricityHighwayJunctionRecord& J : RT.Package->Junctions)
			{
				DrawDebugSphere(World, J.CenterWorldCm + FVector(0, 0, 500), 600.0f, 12, FColor::Yellow, false, 0.0f, 0, 10.0f);
			}
		}
		for (const FTricityHighwayStreamingSource& Src : LastGatheredSources)
		{
			const FVector Start = Src.WorldLocationCm + FVector(0, 0, 300);
			const FVector End = Start + Src.ForwardDir.GetSafeNormal2D() * 3500.0;
			DrawDebugDirectionalArrow(World, Start, End, 250.0f, FColor::Magenta, false, 0.0f, 0, 14.0f);
		}
	}
#endif
}

FString UTricityHighwayCorridorSubsystem::ExportMetricsJsonString() const
{
	TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetNumberField(TEXT("active_packages"), Metrics.ActivePackages);
	Root->SetNumberField(TEXT("total_chunks_registered"), Metrics.TotalChunksRegistered);
	Root->SetNumberField(TEXT("streaming_sources"), Metrics.StreamingSources);
	Root->SetNumberField(TEXT("collision_ready_chunks"), Metrics.CollisionReadyChunks);
	Root->SetNumberField(TEXT("collision_loading_chunks"), Metrics.CollisionLoadingChunks);
	Root->SetNumberField(TEXT("visual_rlod0"), Metrics.VisualActiveRLOD0);
	Root->SetNumberField(TEXT("visual_rlod1"), Metrics.VisualActiveRLOD1);
	Root->SetNumberField(TEXT("visual_rlod2"), Metrics.VisualActiveRLOD2);
	Root->SetNumberField(TEXT("visual_rlod3"), Metrics.VisualActiveRLOD3);
	Root->SetNumberField(TEXT("visual_rlod4"), Metrics.VisualActiveRLOD4);
	Root->SetNumberField(TEXT("active_hism_components"), Metrics.ActiveHismComponents);
	Root->SetNumberField(TEXT("active_hism_instances"), Metrics.ActiveHismInstances);
	Root->SetNumberField(TEXT("pool_col_in_use"), Metrics.PoolCollisionInUse);
	Root->SetNumberField(TEXT("pool_col_free"), Metrics.PoolCollisionFree);
	Root->SetNumberField(TEXT("pool_vis_in_use"), Metrics.PoolVisualInUse);
	Root->SetNumberField(TEXT("pool_vis_free"), Metrics.PoolVisualFree);
	Root->SetNumberField(TEXT("pool_hism_in_use"), Metrics.PoolHismInUse);
	Root->SetNumberField(TEXT("pool_hism_free"), Metrics.PoolHismFree);
	Root->SetNumberField(TEXT("total_pool_reuses"), static_cast<double>(Metrics.TotalPoolReuses));
	Root->SetNumberField(TEXT("total_pool_allocations"), static_cast<double>(Metrics.TotalPoolAllocations));
	Root->SetNumberField(TEXT("async_loads_started"), static_cast<double>(Metrics.AsyncLoadsStarted));
	Root->SetNumberField(TEXT("async_loads_completed"), static_cast<double>(Metrics.AsyncLoadsCompleted));
	Root->SetNumberField(TEXT("in_flight_async_loads"), Metrics.InFlightAsyncLoads);
	Root->SetNumberField(TEXT("nav_edges_injected"), Metrics.NavEdgesInjected);
	Root->SetNumberField(TEXT("collision_not_ready_warnings"), Metrics.CollisionNotReadyWarnings);
	Root->SetNumberField(TEXT("min_collision_lead_ahead_m"), Metrics.MinCollisionLeadAheadM);
	Root->SetNumberField(TEXT("last_tick_us"), Metrics.LastTickUs);
	Root->SetNumberField(TEXT("avg_tick_us"), Metrics.AvgTickUs);
	Root->SetNumberField(TEXT("peak_tick_us"), Metrics.PeakTickUs);

	TArray<TSharedPtr<FJsonValue>> PkgArr;
	for (const auto& Pair : Corridors)
	{
		const FCorridorRuntime& RT = Pair.Value;
		TSharedRef<FJsonObject> PO = MakeShared<FJsonObject>();
		PO->SetStringField(TEXT("corridor_id"), RT.CorridorId.ToString());
		if (RT.Package)
		{
			PO->SetStringField(TEXT("version"), RT.Package->PackageVersion);
			PO->SetNumberField(TEXT("carriageways"), RT.Package->Carriageways.Num());
			PO->SetNumberField(TEXT("chunks"), RT.Package->Chunks.Num());
			PO->SetNumberField(TEXT("junctions"), RT.Package->Junctions.Num());
			PO->SetNumberField(TEXT("bridges"), RT.Package->Bridges.Num());
		}
		PO->SetNumberField(TEXT("nav_edges_injected"), RT.InjectedNavEdges);
		PkgArr.Add(MakeShared<FJsonValueObject>(PO));
	}
	Root->SetArrayField(TEXT("corridors"), PkgArr);

	FString Out;
	TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Out);
	FJsonSerializer::Serialize(Root, Writer);
	return Out;
}

bool UTricityHighwayCorridorSubsystem::WriteMetricsJsonFile(const FString& FilePath) const
{
	return FFileHelper::SaveStringToFile(ExportMetricsJsonString(), *FilePath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
}

void UTricityHighwayCorridorSubsystem::DumpStatus(FOutputDevice& Ar) const
{
	Ar.Logf(TEXT("[TricityHwy] %s"), *ExportMetricsJsonString());
}

void UTricityHighwayCorridorSubsystem::RegisterConsoleCommands()
{
	IConsoleManager& CM = IConsoleManager::Get();
	ConsoleCommands.Add(CM.RegisterConsoleCommand(
		TEXT("TricityHwy.DumpStatus"),
		TEXT("Dump TricityHighways runtime corridor residency, RLOD, pool and profiling JSON to log."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
		{
			if (const UTricityHighwayCorridorSubsystem* Sub = World ? World->GetSubsystem<UTricityHighwayCorridorSubsystem>() : nullptr)
			{
				UE_LOG(LogTricityHighways, Display, TEXT("[TricityHwy] STATUS %s"), *Sub->ExportMetricsJsonString());
			}
		}),
		ECVF_Default));

	ConsoleCommands.Add(CM.RegisterConsoleCommand(
		TEXT("TricityHwy.WriteMetrics"),
		TEXT("Write TricityHighways metrics JSON to disk: TricityHwy.WriteMetrics <path>"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (Args.Num() < 1) return;
			if (const UTricityHighwayCorridorSubsystem* Sub = World ? World->GetSubsystem<UTricityHighwayCorridorSubsystem>() : nullptr)
			{
				const bool bOk = Sub->WriteMetricsJsonFile(Args[0]);
				UE_LOG(LogTricityHighways, Display, TEXT("[TricityHwy] WriteMetrics '%s' -> %s"), *Args[0], bOk ? TEXT("OK") : TEXT("FAIL"));
			}
		}),
		ECVF_Default));
}

void UTricityHighwayCorridorSubsystem::UnregisterConsoleCommands()
{
	IConsoleManager& CM = IConsoleManager::Get();
	for (IConsoleObject* Cmd : ConsoleCommands)
	{
		if (Cmd)
		{
			CM.UnregisterConsoleObject(Cmd);
		}
	}
	ConsoleCommands.Reset();
}
