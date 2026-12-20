#include "TricityWaterV2EditorLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpression.h"
#include "TricityWaterV2Controller.h"
#include "TricityWaterV3BuoyancyComponent.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Components/StaticMeshComponent.h"
#include <limits>
#if WITH_EDITOR
#include "MaterialShared.h"
#include "FileHelpers.h"
#include "Misc/PackageName.h"
#endif

FString UTricityWaterV2EditorLibrary::SaveMergedLakeController(ATricityWaterV2Controller* C)
{
#if WITH_EDITOR
    if (!C || !C->GetWorld() || C->GetWorld()->GetOutermost()->GetName()!=TEXT("/Game/Tricity_UT/Gameplay/LV_Tricity_FreeRoam_Arcade_Sukhna") ||
        C->GetActorLabel()!=TEXT("SukhnaLake_WaterV4_Gameplay") || !C->bBindMergedLakeTiles || !C->bUseLakeField ||
        C->GetIsSpatiallyLoaded() || !C->Surfaces.IsEmpty()) return {};
    UPackage* P=C->GetExternalPackage();
    if (!P || !P->GetName().StartsWith(TEXT("/Game/__ExternalActors__/Tricity_UT/Gameplay/LV_Tricity_FreeRoam_Arcade_Sukhna/")) ||
        FPackageName::DoesPackageExist(P->GetName())) return {};
    P->SetDirtyFlag(true);
    return UEditorLoadingAndSavingUtils::SavePackages({P},false) ? P->GetName() : FString();
#else
    return {};
#endif
}

bool UTricityWaterV2EditorLibrary::ConnectWaterWorldOffset(UMaterial* Material,UMaterialExpression* Expression)
{
#if WITH_EDITOR
    if (!Material || !Expression || Expression->GetOuter()!=Material ||
        !Material->GetPathName().StartsWith(TEXT("/Game/Tricity_UT/Experiments/SukhnaWater_v2/"))) return false;
    Material->Modify();
    Material->GetEditorOnlyData()->WorldPositionOffset.Connect(0,Expression);
    Material->MaxWorldPositionOffsetDisplacement=20.f;
    Material->MarkPackageDirty();
    return true;
#else
    return false;
#endif
}

TArray<FString> UTricityWaterV2EditorLibrary::GetWaterCompileErrors(UMaterial* Material)
{
#if WITH_EDITOR
    if (!Material) return {TEXT("Null water material")};
    FMaterialResource* Resource=Material->GetMaterialResource(GMaxRHIFeatureLevel);
    if (!Resource) return {TEXT("Missing water material resource")};
    Resource->FinishCompilation();
    return Resource->GetCompileErrors();
#else
    return {TEXT("Editor-only validation unavailable")};
#endif
}

bool UTricityWaterV2EditorLibrary::CheckControllerInputGuards(ATricityWaterV2Controller* Controller)
{
    if (!Controller) return false;
    const float NaN=std::numeric_limits<float>::quiet_NaN();
    const float Inf=std::numeric_limits<float>::infinity();
    FVector BadPosition=FVector::ZeroVector;
    BadPosition.X=std::numeric_limits<double>::infinity();
    return !Controller->AddRipple(FVector::ZeroVector,NaN,3.f)
        && !Controller->AddRipple(FVector::ZeroVector,0.6f,Inf)
        && !Controller->AddRipple(BadPosition,0.6f,3.f);
}

AStaticMeshActor* UTricityWaterV2EditorLibrary::CreateQualityBuoyancyDemo(ATricityWaterV2Controller* Controller)
{
#if WITH_EDITOR
    if (!Controller || !Controller->GetWorld() ||
        !Controller->GetWorld()->GetOutermost()->GetName().StartsWith(TEXT("/Game/Tricity_UT/Experiments/SukhnaWater_v2/Quality_v3/"))) return nullptr;
    UStaticMesh* Mesh=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));
    if (!Mesh) return nullptr;
    AStaticMeshActor* Actor=Controller->GetWorld()->SpawnActor<AStaticMeshActor>();
    if (!Actor) return nullptr;
    Actor->SetActorLabel(TEXT("WaterV3_OPT_IN_BuoyancyCube_40kg"));
    UStaticMeshComponent* Body=Actor->GetStaticMeshComponent();
    Body->SetMobility(EComponentMobility::Movable);
    Body->SetStaticMesh(Mesh);
    Actor->SetActorScale3D(FVector(.5));
    Actor->SetActorLocation(Controller->GetActorLocation()+FVector(1800,1500,60));
    Body->SetCollisionProfileName(TEXT("PhysicsActor"));
    Body->SetSimulatePhysics(true);
    Body->SetMassOverrideInKg(NAME_None,40.f,true);
    auto* Buoyancy=NewObject<UTricityWaterV3BuoyancyComponent>(Actor,TEXT("WaterV3Buoyancy"));
    Actor->AddInstanceComponent(Buoyancy);
    Buoyancy->WaterBody=Controller;
    Buoyancy->PhysicsBody=Body;
    Buoyancy->RegisterComponent();
    Actor->MarkPackageDirty();
    return Actor;
#else
    return nullptr;
#endif
}
