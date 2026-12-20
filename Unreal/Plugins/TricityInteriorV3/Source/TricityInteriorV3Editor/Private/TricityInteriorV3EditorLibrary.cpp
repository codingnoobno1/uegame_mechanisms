#include "TricityInteriorV3EditorLibrary.h"

#include "Components/PrimitiveComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Level.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "TricityBuildingConfig.h"
#include "TricityLevelSanitizer.h"

IMPLEMENT_MODULE(FDefaultModuleImpl, TricityInteriorV3Editor);

namespace
{
	bool LoadBuildingWithLibraries(const FString& BuildingJsonPath, const TArray<FString>& LibraryPaths, FTricityBuildingSpec& OutSpec,
		TMap<FName, FTricityUnitTemplateSpec>& OutTemplates, FTricityConfigIssues& Issues)
	{
		TMap<FName, FTricityUnitTemplateSpec> Library;
		for (const FString& Path : LibraryPaths)
		{
			FString Text;
			TArray<FTricityUnitTemplateSpec> Templates;
			if (FTricityBuildingConfigIO::LoadFile(Path, Text, Issues))
			{
				FTricityBuildingConfigIO::ParseTemplateLibrary(Text, Templates, Issues);
			}
			for (const FTricityUnitTemplateSpec& T : Templates)
			{
				Library.Add(T.TemplateId, T);
			}
		}
		FString Text;
		if (!FTricityBuildingConfigIO::LoadFile(BuildingJsonPath, Text, Issues) || !FTricityBuildingConfigIO::ParseBuilding(Text, OutSpec, Issues))
		{
			return false;
		}
		FTricityBuildingConfigIO::MergeTemplates(OutSpec, Library, OutTemplates);
		return true;
	}

	/** Component-to-actor-root chain from relative transforms (works on an unregistered, loaded-for-reading level). */
	FTransform ApproxWorldTransform(const USceneComponent* C)
	{
		FTransform T = FTransform::Identity;
		int32 Guard = 0;
		while (C && Guard++ < 32)
		{
			T = T * C->GetRelativeTransform();
			C = C->GetAttachParent();
		}
		return T;
	}
}

bool UTricityInteriorV3EditorLibrary::ValidateBuildingFile(const FString& BuildingJsonPath, const TArray<FString>& TemplateLibraryPaths, FString& OutReport)
{
	FTricityConfigIssues Issues;
	FTricityBuildingSpec Spec;
	TMap<FName, FTricityUnitTemplateSpec> Templates;
	if (LoadBuildingWithLibraries(BuildingJsonPath, TemplateLibraryPaths, Spec, Templates, Issues))
	{
		FTricityBuildingConfigIO::Validate(Spec, Templates, Issues);
	}
	TArray<FTricityResolvedUnit> Units;
	FTricityBuildingConfigIO::ResolveUnits(Spec, Templates, FTransform::Identity, Units);
	OutReport = FString::Printf(TEXT("building %s rev %d: %d floors, %d slots, %d units, %d templates, %d errors, %d warnings\n"),
		*Spec.BuildingId.ToString(), Spec.Revision, Spec.Floors, Spec.Units.Num(), Units.Num(), Templates.Num(), Issues.Errors.Num(), Issues.Warnings.Num());
	OutReport += Issues.ToString();
	return !Issues.HasErrors();
}

bool UTricityInteriorV3EditorLibrary::ValidateTemplateLevel(const FString& LevelObjectPath, FVector ExpectedBoundsMinCm, FVector ExpectedBoundsMaxCm, FString& OutReport)
{
	UWorld* World = LoadObject<UWorld>(nullptr, *LevelObjectPath);
	if (!World || !World->PersistentLevel)
	{
		OutReport = FString::Printf(TEXT("ERROR cannot load %s\n"), *LevelObjectPath);
		return false;
	}
	bool bOk = true;
	const FTricityLevelSanitizer::FReport Lighting = FTricityLevelSanitizer::Find(World->PersistentLevel);
	OutReport = FString::Printf(TEXT("level %s: %d actors, %d indoor exposure zones, %d forbidden lighting items\n"),
		*LevelObjectPath, Lighting.Actors, Lighting.IndoorExposureZones, Lighting.Forbidden.Num());
	for (const FString& F : Lighting.Forbidden)
	{
		OutReport += TEXT("ERROR ") + F + TEXT("\n");
		bOk = false;
	}
	if (Lighting.IndoorExposureZones == 0)
	{
		OutReport += FString::Printf(TEXT("WARN  no actor tagged %s (indoor exposure zone)\n"), FTricityLevelSanitizer::IndoorExposureTag);
	}

	const FBox Expected = FBox(ExpectedBoundsMinCm, ExpectedBoundsMaxCm).ExpandBy(50.f);
	int32 Outside = 0;
	int32 Colliding = 0;
	for (AActor* Actor : World->PersistentLevel->Actors)
	{
		if (!IsValid(Actor))
		{
			continue;
		}
		if (!Actor->GetActorScale3D().Equals(FVector::OneVector, 1e-3) && Actor->GetActorScale3D().GetMin() < 0.f)
		{
			OutReport += FString::Printf(TEXT("WARN  %s has a mirrored (negative) scale\n"), *Actor->GetName());
		}
		TInlineComponentArray<UStaticMeshComponent*> Meshes(Actor);
		for (const UStaticMeshComponent* M : Meshes)
		{
			if (!M || !M->GetStaticMesh() || M->GetCollisionEnabled() == ECollisionEnabled::NoCollision)
			{
				continue;
			}
			++Colliding;
			const FBox B = M->GetStaticMesh()->GetBoundingBox().TransformBy(ApproxWorldTransform(M));
			if (!Expected.IsInside(B))
			{
				++Outside;
				if (Outside <= 20)
				{
					OutReport += FString::Printf(TEXT("WARN  %s.%s collision reaches outside the unit bounds: %s\n"), *Actor->GetName(), *M->GetName(), *B.ToString());
				}
			}
		}
	}
	OutReport += FString::Printf(TEXT("colliding meshes %d, outside bounds %d (approximate)\n"), Colliding, Outside);
	return bOk;
}

bool UTricityInteriorV3EditorLibrary::WriteUnitTransformsCsv(const FString& BuildingJsonPath, const TArray<FString>& TemplateLibraryPaths, FVector WorldLocationCm, float WorldYawDeg, const FString& CsvOutPath, FString& OutReport)
{
	FTricityConfigIssues Issues;
	FTricityBuildingSpec Spec;
	TMap<FName, FTricityUnitTemplateSpec> Templates;
	if (!LoadBuildingWithLibraries(BuildingJsonPath, TemplateLibraryPaths, Spec, Templates, Issues))
	{
		OutReport = Issues.ToString();
		return false;
	}
	const FTransform World(FRotator(0.f, WorldYawDeg, 0.f), WorldLocationCm);
	TArray<FTricityResolvedUnit> Units;
	FTricityBuildingConfigIO::ResolveUnits(Spec, Templates, World, Units);
	FString Csv = TEXT("unit_id,floor,template,kind,id,local_x,local_y,local_z,local_yaw,world_x,world_y,world_z,world_yaw\n");
	for (const FTricityResolvedUnit& U : Units)
	{
		const FVector L = U.InBuilding.GetLocation();
		const FVector W = U.PhysicalWorld.GetLocation();
		Csv += FString::Printf(TEXT("%s,%d,%s,unit,%s,%.1f,%.1f,%.1f,%.2f,%.1f,%.1f,%.1f,%.2f\n"), *U.UnitId.ToString(), U.Floor, *U.TemplateId.ToString(),
			*U.UnitId.ToString(), L.X, L.Y, L.Z, U.InBuilding.Rotator().Yaw, W.X, W.Y, W.Z, U.PhysicalWorld.Rotator().Yaw);
		if (const FTricityUnitTemplateSpec* T = Templates.Find(U.TemplateId))
		{
			for (const FTricityOpeningSpec& O : T->Openings)
			{
				const FTransform OL = O.GetLocalTransform() * U.InBuilding;
				const FTransform OW = O.GetLocalTransform() * U.PhysicalWorld;
				Csv += FString::Printf(TEXT("%s,%d,%s,%s,%s,%.1f,%.1f,%.1f,%.2f,%.1f,%.1f,%.1f,%.2f\n"), *U.UnitId.ToString(), U.Floor, *U.TemplateId.ToString(),
					TricityInteriorV3::ToString(O.Type), *O.OpeningId.ToString(), OL.GetLocation().X, OL.GetLocation().Y, OL.GetLocation().Z, OL.Rotator().Yaw,
					OW.GetLocation().X, OW.GetLocation().Y, OW.GetLocation().Z, OW.Rotator().Yaw);
			}
		}
	}
	const FString Full = FPaths::IsRelative(CsvOutPath) ? FPaths::Combine(FPaths::ProjectDir(), CsvOutPath) : CsvOutPath;
	const bool bOk = FFileHelper::SaveStringToFile(Csv, *Full);
	OutReport = FString::Printf(TEXT("%d units written to %s: %s\n"), Units.Num(), *Full, bOk ? TEXT("ok") : TEXT("FAILED")) + Issues.ToString();
	return bOk;
}
