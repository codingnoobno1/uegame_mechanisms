#include "GMADAWorldSubsystem.h"

#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GMADADeveloperSettings.h"
#include "GMADAGeoSubsystem.h"
#include "GMADASectorRegistry.h"
#include "GMADAWorldCore.h"
#include "GMADAWorldProfile.h"
#include "Misc/CommandLine.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"

namespace
{
	constexpr float SampleIntervalSeconds = 0.25f;
	constexpr float ConfirmSeconds = 0.5f;
}

bool UGMADAWorldSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE);
}

void UGMADAWorldSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Collection.InitializeDependency<UGMADAGeoSubsystem>();
	UE_LOG(LogGMADAWorldCore, Log, TEXT("[GMADA] world core ready; the pilot starts only on bound maps"));
}

void UGMADAWorldSubsystem::Deinitialize()
{
	EndPilot();
	++Generation;
	Super::Deinitialize();
}

void UGMADAWorldSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	FName Status;
	if (BeginPilot(Status))
	{
		return;
	}
	if (Status == TEXT("GMADA-NO-PROFILE") || Status == TEXT("GMADA-PILOT-DISABLED"))
	{
		UE_LOG(LogGMADAWorldCore, Log, TEXT("[GMADA] pilot is not active (%s)"), *Status.ToString());
	}
	else
	{
		UE_LOG(LogGMADAWorldCore, Warning, TEXT("[GMADA] pilot refused (%s); sector lookups stay off"), *Status.ToString());
	}
}

void UGMADAWorldSubsystem::Tick(float DeltaTime)
{
	SampleAccumulator += DeltaTime;
	if (SampleAccumulator < SampleIntervalSeconds)
	{
		return;
	}
	const float Elapsed = SampleAccumulator;
	SampleAccumulator = 0.f;

	const FGMADAPlayerLocation Previous = PendingLocation;
	SamplePlayerLocation();
	if (PendingLocation == PlayerLocation)
	{
		PendingSeconds = 0.f;
		return;
	}
	PendingSeconds = (PendingLocation == Previous) ? PendingSeconds + Elapsed : 0.f;
	if (PendingSeconds + KINDA_SMALL_NUMBER < ConfirmSeconds)
	{
		return;
	}

	const FGMADAPlayerLocation Old = PlayerLocation;
	PlayerLocation = PendingLocation;
	PendingSeconds = 0.f;
	const UGMADAGeoSubsystem* Geo = GetWorld() ? GetWorld()->GetSubsystem<UGMADAGeoSubsystem>() : nullptr;
	const FGMADASectorDescriptor* Area = Geo ? Geo->FindSector(PlayerLocation.AreaId) : nullptr;
	const FGMADASectorDescriptor* Parcel = Geo ? Geo->FindSector(PlayerLocation.ParcelId) : nullptr;
	UE_LOG(LogGMADAWorldCore, Log, TEXT("[GMADA] player area %s -> %s (%s)%s%s"),
		*Old.AreaId.ToString(), *PlayerLocation.AreaId.ToString(),
		Area ? *Area->OfficialName : TEXT("outside the registry"),
		Parcel ? TEXT(", parcel ") : TEXT(""), Parcel ? *Parcel->OfficialName : TEXT(""));
	OnPlayerLocationChanged.Broadcast(Old, PlayerLocation);
}

void UGMADAWorldSubsystem::SamplePlayerLocation()
{
	const UGMADAGeoSubsystem* Geo = GetWorld() ? GetWorld()->GetSubsystem<UGMADAGeoSubsystem>() : nullptr;
	FVector Location;
	if (Geo && GetLocalPlayerPosition(Location))
	{
		PendingLocation = Geo->LocateAreaAndParcel(Location);
	}
}

bool UGMADAWorldSubsystem::GetLocalPlayerPosition(FVector& OutPositionCm) const
{
	const UWorld* World = GetWorld();
	const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (!PC || !PC->IsLocalController())
	{
		return false;
	}
	if (const APawn* Pawn = PC->GetPawn())
	{
		OutPositionCm = Pawn->GetActorLocation();
	}
	else
	{
		FRotator Unused;
		PC->GetPlayerViewPoint(OutPositionCm, Unused);
	}
	return true;
}

TStatId UGMADAWorldSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UGMADAWorldSubsystem, STATGROUP_Tickables);
}

bool UGMADAWorldSubsystem::IsTickable() const
{
	return bPilotActive;
}

UGMADAWorldProfile* UGMADAWorldSubsystem::ResolveProfile(FName& OutStatus)
{
	const UGMADADeveloperSettings* Settings = GetDefault<UGMADADeveloperSettings>();
	const UWorld* World = GetWorld();
	if (!Settings || !World)
	{
		OutStatus = TEXT("GMADA-NO-PROFILE");
		return nullptr;
	}

	const FString ShortMap = FPackageName::GetShortName(UWorld::RemovePIEPrefix(World->GetOutermost()->GetName()));
	if (const FGMADAMapProfileBinding* Binding = Settings->FindBinding(ShortMap))
	{
		UGMADAWorldProfile* Bound = NewObject<UGMADAWorldProfile>(this);
		Bound->ProfileId = Binding->ProfileId;
		Bound->RegistryFile = Binding->RegistryFile;
		Bound->ExpectedRevision = Binding->ExpectedRevision;
		Bound->ProfilesFile = Binding->ProfilesFile;
		Bound->TilesFile = Binding->TilesFile;
		Bound->UtmZone = Binding->UtmZone;
		Bound->OriginEastingMetres = Binding->OriginEastingMetres;
		Bound->OriginNorthingMetres = Binding->OriginNorthingMetres;
		return Bound;
	}

	const FSoftObjectPath DefaultPath = Settings->GetDefaultProfile();
	if (DefaultPath.IsValid())
	{
		if (UGMADAWorldProfile* Asset = Cast<UGMADAWorldProfile>(DefaultPath.TryLoad()))
		{
			return Asset;
		}
	}
	OutStatus = TEXT("GMADA-NO-PROFILE");
	return nullptr;
}

bool UGMADAWorldSubsystem::BeginPilot(FName& OutStatus)
{
	if (bPilotActive)
	{
		OutStatus = PilotStatus;
		return true;
	}
	auto Refuse = [this, &OutStatus](const TCHAR* Status)
	{
		EndPilot();
		PilotStatus = Status;
		OutStatus = PilotStatus;
		return false;
	};

	if (FParse::Param(FCommandLine::Get(), TEXT("NoGMADAPilot")))
	{
		return Refuse(TEXT("GMADA-PILOT-DISABLED"));
	}

	FName ProfileStatus = TEXT("GMADA-NO-PROFILE");
	UGMADAWorldProfile* Resolved = ResolveProfile(ProfileStatus);
	if (!Resolved)
	{
		return Refuse(*ProfileStatus.ToString());
	}
	if (!Resolved->ResolveBindings(ProfileStatus))
	{
		return Refuse(*ProfileStatus.ToString());
	}

	FGMADAProjectedFrame Frame;
	Frame.OriginMetres = FVector3d(Resolved->OriginEastingMetres, Resolved->OriginNorthingMetres, 0.0);
	Frame.UtmZone = Resolved->UtmZone;
	Frame.bNorthernHemisphere = Resolved->bNorthernHemisphere;

	UGMADASectorRegistry* Loaded = NewObject<UGMADASectorRegistry>(this);
	FString Error;
	const FString Path = Resolved->GetRegistryFullPath();
	if (!Loaded->LoadFromJsonFile(Path, Frame, Error))
	{
		UE_LOG(LogGMADAWorldCore, Error, TEXT("[GMADA] registry %s rejected: %s"), *Path, *Error);
		return Refuse(TEXT("GMADA-REGISTRY-INVALID"));
	}
	if (Loaded->GetRevision() != Resolved->ExpectedRevision)
	{
		UE_LOG(LogGMADAWorldCore, Error, TEXT("[GMADA] registry revision %s does not match the expected %s"),
			*Loaded->GetRevision(), *Resolved->ExpectedRevision);
		return Refuse(TEXT("GMADA-REVISION-MISMATCH"));
	}

	UGMADAGeoSubsystem* Geo = GetWorld() ? GetWorld()->GetSubsystem<UGMADAGeoSubsystem>() : nullptr;
	if (!Geo || !Geo->InstallSnapshot(Loaded, Frame))
	{
		return Refuse(TEXT("GMADA-INDEX-EMPTY"));
	}

	// Profiles tune consumers; they never gate the pilot. A refused document leaves every consumer on its defaults.
	TSharedRef<FGMADAProfileLibrary, ESPMode::ThreadSafe> Library = MakeShared<FGMADAProfileLibrary, ESPMode::ThreadSafe>();
	ProfilesStatus = TEXT("GMADA-PROFILES-NONE");
	const FString ProfilesPath = Resolved->GetProfilesFullPath();
	if (!ProfilesPath.IsEmpty())
	{
		FString ProfilesError;
		if (Library->LoadFromJsonFile(ProfilesPath, ProfilesError))
		{
			ProfilesStatus = TEXT("GMADA-PROFILES-OK");
			if (!Library->GetRegistryRevision().IsEmpty() && Library->GetRegistryRevision() != Loaded->GetRevision())
			{
				UE_LOG(LogGMADAWorldCore, Warning, TEXT("[GMADA] sector profiles %s were authored for registry %s, not %s; per-sector entries may not match"),
					*Library->GetRevision(), *Library->GetRegistryRevision(), *Loaded->GetRevision());
			}
		}
		else
		{
			ProfilesStatus = TEXT("GMADA-PROFILES-INVALID");
			UE_LOG(LogGMADAWorldCore, Warning, TEXT("[GMADA] sector profiles %s rejected: %s; consumers use their defaults"), *ProfilesPath, *ProfilesError);
		}
	}
	Profiles = Library;

	Profile = Resolved;
	Registry = Loaded;
	bPilotActive = true;
	++Generation;
	PilotStatus = TEXT("GMADA-PILOT-ACTIVE");
	OutStatus = PilotStatus;

	int32 WithGeometry = 0;
	for (const FGMADASectorDescriptor& Sector : Loaded->Sectors)
	{
		WithGeometry += Sector.Polygons.Num() > 0 ? 1 : 0;
	}
	UE_LOG(LogGMADAWorldCore, Log, TEXT("[GMADA] pilot active: profile %s, registry %s (sha1 %s), %d sectors, %d with geometry; profiles %s (%s, %d entries)"),
		*Resolved->ProfileId.ToString(), *Loaded->GetRevision(), *Loaded->GetContentHash().Left(12),
		Loaded->Sectors.Num(), WithGeometry,
		Library->IsLoaded() ? *Library->GetRevision() : TEXT("none"), *ProfilesStatus.ToString(), Library->Num());
	OnPilotStateChanged.Broadcast(true, Generation);
	return true;
}

const FGMADAProfileLibrary& UGMADAWorldSubsystem::GetProfiles() const
{
	static const FGMADAProfileLibrary Empty;
	return Profiles.IsValid() ? *Profiles : Empty;
}

void UGMADAWorldSubsystem::EndPilot()
{
	if (bPilotActive)
	{
		OnPilotStateChanged.Broadcast(false, Generation);
	}
	if (UWorld* World = GetWorld())
	{
		if (UGMADAGeoSubsystem* Geo = World->GetSubsystem<UGMADAGeoSubsystem>())
		{
			Geo->ClearSnapshot();
		}
	}
	bPilotActive = false;
	Residency = nullptr;
	Profile = nullptr;
	Registry = nullptr;
	Profiles.Reset();
	ProfilesStatus = TEXT("GMADA-PROFILES-NONE");
	PlayerLocation = FGMADAPlayerLocation();
	PendingLocation = FGMADAPlayerLocation();
	PendingSeconds = 0.f;
	SampleAccumulator = 0.f;
}
