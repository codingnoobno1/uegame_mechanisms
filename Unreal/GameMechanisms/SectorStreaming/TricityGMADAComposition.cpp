#include "TricityGMADAComposition.h"

#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GMADAGeoSubsystem.h"
#include "GMADAPopulationDensitySubsystem.h"
#include "GMADAPredictiveStreamingComponent.h"
#include "GMADASectorStreamingSubsystem.h"
#include "GMADAWorldSubsystem.h"
#include "HAL/IConsoleManager.h"
#include "Misc/OutputDevice.h"
#include "TricityEnvironmentSubsystem.h"
#include "TricityMapDataSubsystem.h"
#include "TricityPopulationDirectorSubsystem.h"
#include "TricitySectorStreaming.h"
#include "WorldPartition/DataLayer/DataLayerAsset.h"

DEFINE_LOG_CATEGORY_STATIC(LogTricityGMADA, Log, All);

namespace
{
	const FName DensityProviderId(TEXT("gmada"));
	constexpr int32 DensityProviderPriority = 100;
	constexpr float PawnPollSeconds = 0.5f;

	FString JoinNames(const TArray<FName>& Names)
	{
		FString Joined;
		for (const FName& Name : Names)
		{
			if (!Joined.IsEmpty())
			{
				Joined += TEXT(", ");
			}
			Joined += Name.ToString();
		}
		return Joined.IsEmpty() ? FString(TEXT("none")) : Joined;
	}

	/** Placed ATricitySectorAnchor actors whose SectorId is a registry id, driven through their near data layer. */
	class FTricityAnchorStreamingProvider final : public IGMADASectorStreamingProvider
	{
	public:
		explicit FTricityAnchorStreamingProvider(UTricitySectorStreamingSubsystem* InAnchors)
			: Anchors(InAnchors)
		{
		}

		static FName Id() { return TEXT("tricity.sector_anchor"); }
		virtual FName GetProviderId() const override { return Id(); }

		virtual bool HandlesSector(const FGMADASectorDescriptor& Sector) const override
		{
			const UTricitySectorStreamingSubsystem* Subsystem = Anchors.Get();
			return Subsystem && Subsystem->FindAnchor(Sector.Id) != nullptr;
		}

		virtual void ApplyDemand(const FGMADASectorDemand& Demand) override
		{
			UTricitySectorStreamingSubsystem* Subsystem = Anchors.Get();
			if (!Subsystem)
			{
				return;
			}
			const uint8 State = Demand.Level == EGMADADemandLevel::Activated ? 2 : (Demand.Level == EGMADADemandLevel::Loaded ? 1 : 0);
			Subsystem->SetExternalDemand(Demand.SectorId, State);
			if (State == 0)
			{
				Requested.Remove(Demand.SectorId);
			}
			else
			{
				Requested.Add(Demand.SectorId, State);
			}
		}

		virtual EGMADAProviderReadiness QueryReadiness(FName SectorId) const override
		{
			const UTricitySectorStreamingSubsystem* Subsystem = Anchors.Get();
			const ATricitySectorAnchor* Anchor = Subsystem ? Subsystem->FindAnchor(SectorId) : nullptr;
			if (!Anchor)
			{
				return EGMADAProviderReadiness::Unsupported;
			}
			if (!Anchor->NearDataLayer)
			{
				return EGMADAProviderReadiness::NoContent;
			}
			const uint8* Wanted = Requested.Find(SectorId);
			const uint8 Confirmed = Subsystem->GetConfirmedState(SectorId);
			if (!Wanted || Confirmed < *Wanted)
			{
				return EGMADAProviderReadiness::Pending;
			}
			return Confirmed >= 2 ? EGMADAProviderReadiness::Activated : EGMADAProviderReadiness::Loaded;
		}

		virtual void Shutdown() override
		{
			if (UTricitySectorStreamingSubsystem* Subsystem = Anchors.Get())
			{
				for (const TPair<FName, uint8>& Pair : Requested)
				{
					Subsystem->SetExternalDemand(Pair.Key, 0);
				}
			}
			Requested.Reset();
		}

	private:
		TWeakObjectPtr<UTricitySectorStreamingSubsystem> Anchors;
		TMap<FName, uint8> Requested;
	};

	void DumpGMADAStatus(const TArray<FString>& Args, UWorld* World, FOutputDevice& Ar)
	{
		if (!World)
		{
			Ar.Log(TEXT("[GMADA] no world"));
			return;
		}
		if (const UGMADAWorldSubsystem* WorldCore = World->GetSubsystem<UGMADAWorldSubsystem>())
		{
			const UGMADAGeoSubsystem* Geo = World->GetSubsystem<UGMADAGeoSubsystem>();
			Ar.Logf(TEXT("[GMADA] pilot %s generation=%u registry=%s profiles=%s (%s)"),
				WorldCore->IsPilotActive() ? TEXT("active") : TEXT("inactive"), WorldCore->GetGeneration(),
				Geo ? *Geo->GetRevision() : TEXT("-"), *WorldCore->GetProfiles().GetRevision(), *WorldCore->GetProfilesStatus().ToString());
		}
		if (const UGMADASectorStreamingSubsystem* Streaming = World->GetSubsystem<UGMADASectorStreamingSubsystem>())
		{
			Streaming->DumpStatus(Ar);
		}
		if (const UTricityGMADACompositionSubsystem* Composition = World->GetSubsystem<UTricityGMADACompositionSubsystem>())
		{
			Composition->DumpStatus(Ar);
		}
	}

	FAutoConsoleCommandWithWorldArgsAndOutputDevice GMADAStatusCommand(
		TEXT("gmada.Status"),
		TEXT("Prints the GMADA pilot, sector streaming, prediction and density state."),
		FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateStatic(&DumpGMADAStatus));
}

bool UTricityGMADACompositionSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE);
}

void UTricityGMADACompositionSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Collection.InitializeDependency<UGMADASectorStreamingSubsystem>();
	Collection.InitializeDependency<UGMADAPopulationDensitySubsystem>();
	if (UGMADAWorldSubsystem* WorldCore = Collection.InitializeDependency<UGMADAWorldSubsystem>())
	{
		PilotHandle = WorldCore->OnPilotStateChanged.AddUObject(this, &UTricityGMADACompositionSubsystem::HandlePilotStateChanged);
		if (WorldCore->IsPilotActive())
		{
			Compose();
		}
	}
}

void UTricityGMADACompositionSubsystem::Deinitialize()
{
	if (UWorld* World = GetWorld())
	{
		if (UGMADAWorldSubsystem* WorldCore = World->GetSubsystem<UGMADAWorldSubsystem>())
		{
			WorldCore->OnPilotStateChanged.Remove(PilotHandle);
		}
	}
	PilotHandle.Reset();
	Decompose();
	Super::Deinitialize();
}

TStatId UTricityGMADACompositionSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UTricityGMADACompositionSubsystem, STATGROUP_Tickables);
}

void UTricityGMADACompositionSubsystem::HandlePilotStateChanged(bool bActive, uint32 Generation)
{
	if (bActive)
	{
		Compose();
	}
	else
	{
		Decompose();
	}
}

void UTricityGMADACompositionSubsystem::Compose()
{
	UWorld* World = GetWorld();
	if (bComposed || !World)
	{
		return;
	}
	bComposed = true;
	PawnPollAccumulator = PawnPollSeconds;

	if (UTricityPopulationDirectorSubsystem* Director = World->GetSubsystem<UTricityPopulationDirectorSubsystem>())
	{
		Director->RegisterDensityProvider(DensityProviderId, DensityProviderPriority,
			FTricityPopulationDensityQuery::CreateUObject(this, &UTricityGMADACompositionSubsystem::QueryDensity));
	}
	UGMADASectorStreamingSubsystem* Streaming = World->GetSubsystem<UGMADASectorStreamingSubsystem>();
	UTricitySectorStreamingSubsystem* Anchors = World->GetSubsystem<UTricitySectorStreamingSubsystem>();
	if (Streaming && Anchors)
	{
		Streaming->RegisterProvider(MakeShared<FTricityAnchorStreamingProvider>(Anchors));
	}
	UE_LOG(LogTricityGMADA, Log, TEXT("[GMADA] composition active: land-use density -> population director, look-ahead + GPS route -> sector streaming, sector anchors -> streaming provider"));
}

void UTricityGMADACompositionSubsystem::Decompose()
{
	if (!bComposed)
	{
		return;
	}
	bComposed = false;
	DetachPredictor();
	if (UWorld* World = GetWorld())
	{
		if (UTricityPopulationDirectorSubsystem* Director = World->GetSubsystem<UTricityPopulationDirectorSubsystem>())
		{
			Director->UnregisterDensityProvider(DensityProviderId);
		}
		if (UGMADASectorStreamingSubsystem* Streaming = World->GetSubsystem<UGMADASectorStreamingSubsystem>())
		{
			Streaming->UnregisterProvider(FTricityAnchorStreamingProvider::Id());
		}
	}
	UE_LOG(LogTricityGMADA, Log, TEXT("[GMADA] composition stopped"));
}

void UTricityGMADACompositionSubsystem::Tick(float DeltaTime)
{
	PawnPollAccumulator += DeltaTime;
	if (PawnPollAccumulator >= PawnPollSeconds)
	{
		PawnPollAccumulator = 0.f;
		TrackPawn();
	}
}

void UTricityGMADACompositionSubsystem::TrackPawn()
{
	UWorld* World = GetWorld();
	const APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
	APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
	if (Pawn == TrackedPawn.Get() && (!Pawn || Predictor.IsValid()))
	{
		return;
	}
	DetachPredictor();
	TrackedPawn = Pawn;
	if (!Pawn)
	{
		return;
	}

	UGMADAPredictiveStreamingComponent* Component = Pawn->FindComponentByClass<UGMADAPredictiveStreamingComponent>();
	bAddedPredictor = Component == nullptr;
	if (bAddedPredictor)
	{
		const FName Name = MakeUniqueObjectName(Pawn, UGMADAPredictiveStreamingComponent::StaticClass(), TEXT("GMADAPredictor"));
		Component = NewObject<UGMADAPredictiveStreamingComponent>(Pawn, Name);
		Component->RouteSource = MakeRouteSource();
		Component->RegisterComponent();
	}
	else if (!Component->RouteSource)
	{
		Component->RouteSource = MakeRouteSource();
	}
	Predictor = Component;
	PredictionHandle = Component->OnPredictionChanged.AddUObject(this, &UTricityGMADACompositionSubsystem::HandlePredictionChanged);
	UE_LOG(LogTricityGMADA, Log, TEXT("[GMADA] predictor %s %s"), bAddedPredictor ? TEXT("attached to") : TEXT("found on"), *Pawn->GetName());
}

void UTricityGMADACompositionSubsystem::DetachPredictor()
{
	if (UGMADAPredictiveStreamingComponent* Component = Predictor.Get())
	{
		Component->OnPredictionChanged.Remove(PredictionHandle);
		if (bAddedPredictor)
		{
			Component->DestroyComponent();
		}
	}
	PredictionHandle.Reset();
	Predictor.Reset();
	TrackedPawn.Reset();
	bAddedPredictor = false;
}

void UTricityGMADACompositionSubsystem::HandlePredictionChanged(const TArray<FName>& SectorsAhead)
{
	UE_LOG(LogTricityGMADA, Log, TEXT("[GMADA] sectors ahead: %s"), *JoinNames(SectorsAhead));
}

TFunction<bool(TArray<FVector>&)> UTricityGMADACompositionSubsystem::MakeRouteSource() const
{
	TWeakObjectPtr<UWorld> WeakWorld = GetWorld();
	return [WeakWorld](TArray<FVector>& OutRoute) -> bool
	{
		const UWorld* World = WeakWorld.Get();
		const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
		const UTricityMapDataSubsystem* Map = GameInstance ? GameInstance->GetSubsystem<UTricityMapDataSubsystem>() : nullptr;
		if (!Map)
		{
			return false;
		}
		const FTricityNavRouteResult& Route = Map->GetActiveRoute();
		if (Route.Status != ETricityRouteStatus::Ok || Route.WaypointsEnuM.Num() < 2)
		{
			return false;
		}
		OutRoute.Reset(Route.WaypointsEnuM.Num());
		for (const FVector2D& Point : Route.WaypointsEnuM)
		{
			OutRoute.Add(UTricityMapDataSubsystem::EnuMToUnrealWorldCm(Point));
		}
		return true;
	};
}

double UTricityGMADACompositionSubsystem::CurrentHour() const
{
	const UWorld* World = GetWorld();
	const UTricityEnvironmentSubsystem* Environment = World ? World->GetSubsystem<UTricityEnvironmentSubsystem>() : nullptr;
	return (Environment && Environment->IsDirectorActive()) ? double(Environment->GetCurrentWeatherState().TimeOfDayHours) : 12.0;
}

FTricityPopulationDensitySample UTricityGMADACompositionSubsystem::QueryDensity(const FVector& PositionCm) const
{
	FTricityPopulationDensitySample Sample;
	const UWorld* World = GetWorld();
	const UGMADAPopulationDensitySubsystem* Density = World ? World->GetSubsystem<UGMADAPopulationDensitySubsystem>() : nullptr;
	FGMADADensitySample Registry;
	if (!Density || !Density->SampleAt(PositionCm, CurrentHour(), Registry))
	{
		return Sample;
	}
	Sample.bValid = true;
	Sample.PedestrianScale = Registry.Pedestrians;
	Sample.TrafficScale = Registry.Traffic;
	Sample.ZoneTag = Registry.ZoneTag;
	Sample.AreaId = Registry.SourceId;
	return Sample;
}

void UTricityGMADACompositionSubsystem::DumpStatus(FOutputDevice& Ar) const
{
	const APawn* Pawn = TrackedPawn.Get();
	Ar.Logf(TEXT("[GMADA] composition %s pawn=%s predictor=%s hour=%.1f"),
		bComposed ? TEXT("active") : TEXT("inactive"), *GetNameSafe(Pawn),
		Predictor.IsValid() ? (bAddedPredictor ? TEXT("attached") : TEXT("existing")) : TEXT("none"), CurrentHour());
	if (const UGMADAPredictiveStreamingComponent* Component = Predictor.Get())
	{
		const FGMADAPredictionResult& Result = Component->GetLastResult();
		Ar.Logf(TEXT("  prediction speed=%.1f m/s lookahead=%.0f m moving=%d on_route=%d route_offset=%.0f m ahead=%s"),
			Result.SpeedMetresPerSecond, Result.LookaheadMetres, Result.bMoving ? 1 : 0, Result.bOnRoute ? 1 : 0,
			Result.RouteOffsetMetres, *JoinNames(Component->GetSectorsAhead()));
	}
	const UWorld* World = GetWorld();
	const UGMADAPopulationDensitySubsystem* Density = World ? World->GetSubsystem<UGMADAPopulationDensitySubsystem>() : nullptr;
	FGMADADensitySample Sample;
	if (Pawn && Density && Density->SampleAt(Pawn->GetActorLocation(), CurrentHour(), Sample))
	{
		Ar.Logf(TEXT("  density area=%s parcel=%s source=%s basis=%s pedestrians=%.2f traffic=%.2f parked=%.2f zone=%s"),
			*Sample.AreaId.ToString(), *Sample.ParcelId.ToString(), *Sample.SourceId.ToString(), *Sample.Basis.ToString(),
			Sample.Pedestrians, Sample.Traffic, Sample.Parked, Sample.ZoneTag.IsNone() ? TEXT("-") : *Sample.ZoneTag.ToString());
	}
	else
	{
		Ar.Log(TEXT("  density unavailable here"));
	}
	if (const UTricityPopulationDirectorSubsystem* Director = World ? World->GetSubsystem<UTricityPopulationDirectorSubsystem>() : nullptr)
	{
		const FTricityPopulationDensitySample& Current = Director->GetCurrentDensity();
		Ar.Logf(TEXT("  director density valid=%d pedestrians=%.2f traffic=%.2f area=%s cars=%d"),
			Current.bValid ? 1 : 0, Current.PedestrianScale, Current.TrafficScale, *Current.AreaId.ToString(), Director->GetAmbientCarCount());
	}
}
