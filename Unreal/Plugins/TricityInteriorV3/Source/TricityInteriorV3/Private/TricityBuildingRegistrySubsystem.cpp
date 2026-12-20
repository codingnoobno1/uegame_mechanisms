#include "TricityBuildingRegistrySubsystem.h"

#include "Engine/World.h"
#include "GMADAGeoSubsystem.h"
#include "GMADATileSubsystem.h"
#include "TricityBuildingConfig.h"
#include "TricityInteriorV3Settings.h"

// ---------------------------------------------------------------------------------------------------------------------
// Anchor

ATricityBuildingAnchor::ATricityBuildingAnchor()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
#if WITH_EDITORONLY_DATA
	bIsSpatiallyLoaded = false; // the registry needs the building frame while its cells are unloaded
#endif
}

void ATricityBuildingAnchor::BeginPlay()
{
	Super::BeginPlay();
	if (UTricityBuildingRegistrySubsystem* Registry = GetWorld() ? GetWorld()->GetSubsystem<UTricityBuildingRegistrySubsystem>() : nullptr)
	{
		Registry->RegisterAnchor(this);
	}
}

void ATricityBuildingAnchor::EndPlay(const EEndPlayReason::Type Reason)
{
	if (UTricityBuildingRegistrySubsystem* Registry = GetWorld() ? GetWorld()->GetSubsystem<UTricityBuildingRegistrySubsystem>() : nullptr)
	{
		Registry->UnregisterAnchor(this);
	}
	Super::EndPlay(Reason);
}

// ---------------------------------------------------------------------------------------------------------------------
// Registry

bool UTricityBuildingRegistrySubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE) && Super::ShouldCreateSubsystem(Outer);
}

void UTricityBuildingRegistrySubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
}

void UTricityBuildingRegistrySubsystem::Deinitialize()
{
	Buildings.Reset();
	Anchors.Reset();
	Library.Reset();
	Super::Deinitialize();
}

void UTricityBuildingRegistrySubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	bFeatureActive = UTricityInteriorV3Settings::IsFeatureEnabled();
	if (!bFeatureActive)
	{
		Status = TEXT("TIV3-DISABLED");
		UE_LOG(LogTricityInteriorV3, Log, TEXT("[TIV3] disabled (tiv3.Enable / settings)"));
		return;
	}
	LoadMapBinding();
}

void UTricityBuildingRegistrySubsystem::SetFeatureActive(bool bActive)
{
	if (bFeatureActive == bActive)
	{
		return;
	}
	bFeatureActive = bActive;
	UE_LOG(LogTricityInteriorV3, Display, TEXT("[TIV3] feature %s at runtime"), bActive ? TEXT("enabled") : TEXT("disabled"));
	if (bActive)
	{
		LoadMapBinding();
	}
	for (TPair<FName, FTricityResolvedBuilding>& Pair : Buildings)
	{
		UpdateActive(Pair.Value);
		OnBuildingsChanged.Broadcast(Pair.Key);
	}
	Status = bActive ? LoadStatus : FName(TEXT("TIV3-DISABLED"));
}

void UTricityBuildingRegistrySubsystem::LoadMapBinding()
{
	if (bLoaded)
	{
		return;
	}
	bLoaded = true;
	UWorld* World = GetWorld();
	const FString MapName = World ? UWorld::RemovePIEPrefix(World->GetMapName()) : FString();
	const UTricityInteriorV3Settings* Settings = UTricityInteriorV3Settings::Get();
	const FTricityInteriorV3MapBinding* Binding = Settings->FindBinding(MapName);
	if (!Binding)
	{
		Status = LoadStatus = TEXT("TIV3-NO-BINDING");
		UE_LOG(LogTricityInteriorV3, Display, TEXT("[TIV3] map %s has no binding; anchors with data-asset configs still register"), *MapName);
		return;
	}

	for (const FString& File : Binding->TemplateLibraryFiles)
	{
		FTricityConfigIssues Issues;
		FString Text;
		TArray<FTricityUnitTemplateSpec> Templates;
		if (FTricityBuildingConfigIO::LoadFile(File, Text, Issues))
		{
			FTricityBuildingConfigIO::ParseTemplateLibrary(Text, Templates, Issues);
		}
		for (const FTricityUnitTemplateSpec& T : Templates)
		{
			Library.Add(T.TemplateId, T);
		}
		UE_LOG(LogTricityInteriorV3, Display, TEXT("[TIV3] template library %s: %d templates, %d errors, %d warnings"), *File, Templates.Num(), Issues.Errors.Num(), Issues.Warnings.Num());
		for (const FString& E : Issues.Errors) { UE_LOG(LogTricityInteriorV3, Error, TEXT("[TIV3]   %s"), *E); }
		for (const FString& W : Issues.Warnings) { UE_LOG(LogTricityInteriorV3, Warning, TEXT("[TIV3]   %s"), *W); }
	}

	for (const FString& File : Binding->BuildingFiles)
	{
		FTricityConfigIssues Issues;
		FString Text;
		FTricityBuildingSpec Spec;
		const bool bParsed = FTricityBuildingConfigIO::LoadFile(File, Text, Issues) && FTricityBuildingConfigIO::ParseBuilding(Text, Spec, Issues);
		for (const FString& W : Issues.Warnings) { UE_LOG(LogTricityInteriorV3, Warning, TEXT("[TIV3] %s: %s"), *File, *W); }
		if (!bParsed)
		{
			for (const FString& E : Issues.Errors) { UE_LOG(LogTricityInteriorV3, Error, TEXT("[TIV3] %s: %s"), *File, *E); }
			continue;
		}
		RegisterBuilding(Spec, File);
	}

	for (const TSoftObjectPtr<UTricityBuildingConfigAsset>& AssetPtr : Binding->BuildingAssets)
	{
		if (const UTricityBuildingConfigAsset* Asset = AssetPtr.LoadSynchronous())
		{
			RegisterBuilding(Asset->Spec, Asset->GetPathName());
		}
	}
	Status = LoadStatus = TEXT("TIV3-LOADED");
}

bool UTricityBuildingRegistrySubsystem::RegisterBuilding(const FTricityBuildingSpec& Spec, const FString& SourceLabel)
{
	if (Spec.BuildingId.IsNone())
	{
		return false;
	}
	FTricityResolvedBuilding& Building = Buildings.FindOrAdd(Spec.BuildingId);
	Building = FTricityResolvedBuilding();
	Building.Spec = Spec;
	FTricityBuildingConfigIO::MergeTemplates(Spec, Library, Building.Templates);

	FTricityConfigIssues Issues;
	FTricityBuildingConfigIO::Validate(Spec, Building.Templates, Issues);
	TArray<FString>& Stored = ConfigIssues.FindOrAdd(Spec.BuildingId);
	Stored.Reset();
	for (const FString& E : Issues.Errors) { Stored.Add(TEXT("ERROR ") + E); UE_LOG(LogTricityInteriorV3, Error, TEXT("[TIV3] %s"), *E); }
	for (const FString& W : Issues.Warnings) { Stored.Add(TEXT("WARN ") + W); UE_LOG(LogTricityInteriorV3, Warning, TEXT("[TIV3] %s"), *W); }

	Resolve(Building);
	if (Issues.HasErrors())
	{
		Building.bActive = false;
		Building.InactiveReason = FString::Printf(TEXT("config_errors(%d)"), Issues.Errors.Num());
	}
	UE_LOG(LogTricityInteriorV3, Display, TEXT("[TIV3] building %s rev %d from %s: %d units, active=%d (%s)"),
		*Spec.BuildingId.ToString(), Spec.Revision, *SourceLabel, Building.Units.Num(), Building.bActive ? 1 : 0, *Building.InactiveReason);
	OnBuildingsChanged.Broadcast(Spec.BuildingId);
	return !Issues.HasErrors();
}

void UTricityBuildingRegistrySubsystem::Resolve(FTricityResolvedBuilding& Building)
{
	const FTricityBuildingSpec& Spec = Building.Spec;
	Building.bWorldValid = false;
	Building.bFromAnchor = false;
	if (const TWeakObjectPtr<ATricityBuildingAnchor>* Anchor = Anchors.Find(Spec.BuildingId))
	{
		if (const ATricityBuildingAnchor* A = Anchor->Get())
		{
			Building.World = A->GetActorTransform();
			Building.bWorldValid = true;
			Building.bFromAnchor = true;
		}
	}
	if (!Building.bWorldValid && Spec.bHasWorldPlacement)
	{
		Building.World = FTransform(FRotator(0.f, Spec.WorldYawDeg, 0.f), Spec.WorldLocationCm);
		Building.bWorldValid = true;
	}
	if (Building.bWorldValid && (!FTricitySpatialMapping::IsUnitScale(Building.World) || !FTricitySpatialMapping::IsUpright(Building.World)))
	{
		UE_LOG(LogTricityInteriorV3, Error, TEXT("[TIV3] building %s world transform must be yaw-only with unit scale: %s"), *Spec.BuildingId.ToString(), *Building.World.ToHumanReadableString());
		Building.bWorldValid = false;
	}
	FTricityBuildingConfigIO::ResolveUnits(Spec, Building.Templates, Building.bWorldValid ? Building.World : FTransform::Identity, Building.Units);
	Building.UnitIndexById.Reset();
	for (int32 i = 0; i < Building.Units.Num(); ++i)
	{
		Building.UnitIndexById.Add(Building.Units[i].UnitId, i);
	}
	Building.bGMADAClassified = false;
	Building.bGMADADeniesInteriors = false;
	bNeedsClassification = true;
	UpdateActive(Building);
}

void UTricityBuildingRegistrySubsystem::UpdateActive(FTricityResolvedBuilding& Building)
{
	const UTricityInteriorV3Settings* Settings = UTricityInteriorV3Settings::Get();
	const TArray<FString>* Issues = ConfigIssues.Find(Building.Spec.BuildingId);
	const bool bErrors = Issues && Issues->ContainsByPredicate([](const FString& S) { return S.StartsWith(TEXT("ERROR")); });
	Building.bActive = false;
	if (!bFeatureActive) { Building.InactiveReason = TEXT("feature_disabled"); return; }
	if (bErrors) { Building.InactiveReason = TEXT("config_errors"); return; }
	if (!Building.Spec.bEnabled) { Building.InactiveReason = TEXT("building_disabled"); return; }
	if (!Building.bWorldValid) { Building.InactiveReason = TEXT("no_world_placement"); return; }
	if (Settings->EnabledSubmaps.Num() > 0)
	{
		if (!Building.bGMADAClassified) { Building.InactiveReason = TEXT("awaiting_gmada_submap"); return; }
		if (!Settings->EnabledSubmaps.Contains(Building.SubmapId))
		{
			Building.InactiveReason = FString::Printf(TEXT("submap_not_enabled(%s)"), *Building.SubmapId.ToString());
			return;
		}
	}
	if (Building.bGMADADeniesInteriors)
	{
		Building.InactiveReason = TEXT("gmada_tile_declares_no_interiors");
		return;
	}
	Building.bActive = true;
	Building.InactiveReason.Reset();
}

bool UTricityBuildingRegistrySubsystem::ClassifyWithGMADA(FTricityResolvedBuilding& Building)
{
	UWorld* World = GetWorld();
	const UGMADATileSubsystem* Tiles = World ? World->GetSubsystem<UGMADATileSubsystem>() : nullptr;
	if (!Tiles || !Tiles->IsActive() || !Building.bWorldValid)
	{
		return false;
	}
	const FVector Centre = Building.GetCentreWorld();
	const FGMADATileId Tile = Tiles->TileAt(Centre);
	Building.TileId = Tile.IsValid() ? Tile.ToString() : FString(TEXT("off_lattice"));
	if (Tile.IsValid())
	{
		const FGMADATileRecord& Record = Tiles->Find(Tile);
		Building.CityId = Record.CityId;
		Building.SubmapId = Record.SubmapId;
		if (Record.bDeclared && Tiles->Capability(Tile, EGMADATileFeature::Interiors) == EGMADATileSupport::Absent)
		{
			Building.bGMADADeniesInteriors = true;
		}
		if (Record.bDeclared && Record.BuildingIds.Num() > 0 && !Record.BuildingIds.Contains(Building.Spec.BuildingId))
		{
			UE_LOG(LogTricityInteriorV3, Log, TEXT("[TIV3] building %s not listed in tile %s BuildingIds (report only)"), *Building.Spec.BuildingId.ToString(), *Building.TileId);
		}
	}
	if (const UGMADAGeoSubsystem* Geo = World->GetSubsystem<UGMADAGeoSubsystem>())
	{
		FName Sector;
		if (Geo->HasSnapshot() && Geo->Locate(Centre, Sector))
		{
			Building.SectorId = Sector;
		}
	}
	Building.bGMADAClassified = true;
	UE_LOG(LogTricityInteriorV3, Display, TEXT("[TIV3] building %s: tile %s city %s submap %s sector %s"), *Building.Spec.BuildingId.ToString(),
		*Building.TileId, *Building.CityId.ToString(), *Building.SubmapId.ToString(), *Building.SectorId.ToString());
	return true;
}

void UTricityBuildingRegistrySubsystem::RefreshGMADAClassification()
{
	if (!bNeedsClassification)
	{
		return;
	}
	bool bAllDone = true;
	for (TPair<FName, FTricityResolvedBuilding>& Pair : Buildings)
	{
		FTricityResolvedBuilding& Building = Pair.Value;
		if (Building.bGMADAClassified || !Building.bWorldValid)
		{
			continue;
		}
		const bool bWasActive = Building.bActive;
		if (ClassifyWithGMADA(Building))
		{
			UpdateActive(Building);
			if (Building.bActive != bWasActive)
			{
				UE_LOG(LogTricityInteriorV3, Display, TEXT("[TIV3] building %s active=%d (%s)"), *Pair.Key.ToString(), Building.bActive ? 1 : 0, *Building.InactiveReason);
				OnBuildingsChanged.Broadcast(Pair.Key);
			}
		}
		else
		{
			bAllDone = false;
		}
	}
	bNeedsClassification = !bAllDone;
}

void UTricityBuildingRegistrySubsystem::RegisterAnchor(ATricityBuildingAnchor* Anchor)
{
	if (!Anchor || Anchor->BuildingId.IsNone())
	{
		return;
	}
	Anchors.Add(Anchor->BuildingId, Anchor);
	if (!bFeatureActive)
	{
		return;
	}
	if (!Anchor->ConfigAsset.IsNull() && !Buildings.Contains(Anchor->BuildingId))
	{
		if (const UTricityBuildingConfigAsset* Asset = Anchor->ConfigAsset.LoadSynchronous())
		{
			RegisterBuilding(Asset->Spec, Asset->GetPathName());
			return;
		}
	}
	if (FTricityResolvedBuilding* Building = Buildings.Find(Anchor->BuildingId))
	{
		Resolve(*Building);
		OnBuildingsChanged.Broadcast(Anchor->BuildingId);
	}
}

void UTricityBuildingRegistrySubsystem::UnregisterAnchor(ATricityBuildingAnchor* Anchor)
{
	if (!Anchor)
	{
		return;
	}
	const TWeakObjectPtr<ATricityBuildingAnchor>* Existing = Anchors.Find(Anchor->BuildingId);
	if (Existing && Existing->Get() == Anchor)
	{
		Anchors.Remove(Anchor->BuildingId);
		if (FTricityResolvedBuilding* Building = Buildings.Find(Anchor->BuildingId))
		{
			Resolve(*Building);
			OnBuildingsChanged.Broadcast(Anchor->BuildingId);
		}
	}
}

const FTricityResolvedBuilding* UTricityBuildingRegistrySubsystem::FindBuilding(FName BuildingId) const
{
	return Buildings.Find(BuildingId);
}

const FTricityResolvedBuilding* UTricityBuildingRegistrySubsystem::FindBuildingByLegacyId(const FString& LegacyBuildingId) const
{
	for (const TPair<FName, FTricityResolvedBuilding>& Pair : Buildings)
	{
		if (!LegacyBuildingId.IsEmpty() && Pair.Value.Spec.LegacyBuildingId.Equals(LegacyBuildingId))
		{
			return &Pair.Value;
		}
	}
	return nullptr;
}

void UTricityBuildingRegistrySubsystem::GetBuildings(TArray<const FTricityResolvedBuilding*>& Out, bool bActiveOnly) const
{
	for (const TPair<FName, FTricityResolvedBuilding>& Pair : Buildings)
	{
		if (!bActiveOnly || Pair.Value.bActive)
		{
			Out.Add(&Pair.Value);
		}
	}
}

void UTricityBuildingRegistrySubsystem::Dump(FOutputDevice& Ar) const
{
	Ar.Logf(TEXT("[TIV3] registry status %s, %d buildings, %d library templates"), *Status.ToString(), Buildings.Num(), Library.Num());
	for (const TPair<FName, FTricityResolvedBuilding>& Pair : Buildings)
	{
		const FTricityResolvedBuilding& B = Pair.Value;
		Ar.Logf(TEXT("  %s active=%d (%s) units=%d floors=%d world=%s%s tile=%s submap=%s sector=%s"), *Pair.Key.ToString(), B.bActive ? 1 : 0,
			*B.InactiveReason, B.Units.Num(), B.Spec.Floors, B.bWorldValid ? *B.World.GetLocation().ToCompactString() : TEXT("none"),
			B.bFromAnchor ? TEXT(" (anchor)") : TEXT(""), *B.TileId, *B.SubmapId.ToString(), *B.SectorId.ToString());
		if (const TArray<FString>* Issues = ConfigIssues.Find(Pair.Key))
		{
			for (const FString& I : *Issues) { Ar.Logf(TEXT("    %s"), *I); }
		}
	}
}
