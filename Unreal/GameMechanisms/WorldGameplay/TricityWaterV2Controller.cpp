#include "TricityWaterV2Controller.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/Texture2D.h"
#include "Engine/Level.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "TricityEnvironmentSubsystem.h"

namespace
{
float Safe(float V, float Fallback) { return FMath::IsFinite(V) ? V : Fallback; }
FLinearColor Packed(const FVector4& V) { return FLinearColor(V.X,V.Y,V.Z,V.W); }
bool IsLakeFieldAsset(const UTexture2D* T)
{
    return T && (T->GetPathName().StartsWith(TEXT("/Game/Tricity_UT/Experiments/SukhnaWater_v2/Lake_v4/")) ||
                 T->GetPathName().StartsWith(TEXT("/Game/Tricity_UT/Environment/Water/Sukhna_v4/")));
}
}

ATricityWaterV2Controller::ATricityWaterV2Controller()
{
    RootComponent=CreateDefaultSubobject<USceneComponent>(TEXT("WaterOrigin"));
    PrimaryActorTick.bCanEverTick=true;
    PrimaryActorTick.bStartWithTickEnabled=true;
    SetWaterPreset(Preset);
}

bool ATricityWaterV2Controller::InitializeMaterial()
{
    if (!WaterMaterial) return false;
    if (!DynamicMaterial || BoundParent.Get()!=WaterMaterial.Get())
    {
        DynamicMaterial=UMaterialInstanceDynamic::Create(WaterMaterial,this);
        BoundParent=WaterMaterial;
    }
    if (!DynamicMaterial) return false;
    for (AStaticMeshActor* Surface: Surfaces)
        if (IsValid(Surface) && Surface->GetStaticMeshComponent())
            Surface->GetStaticMeshComponent()->SetMaterial(0,DynamicMaterial);
    return true;
}

void ATricityWaterV2Controller::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    SetWaterPreset(Preset);
    if (InitializeMaterial()) ApplyParameters();
}

void ATricityWaterV2Controller::BeginPlay()
{
    Super::BeginPlay();
    Clock=0;
    SetWaterPreset(Preset);
    if (!InitializeMaterial())
    {
        UE_LOG(LogTemp,Warning,TEXT("[WaterV2] %s: missing render material; gameplay clock remains active"),*GetName());
    }
    ApplyParameters();
    if (bBindMergedLakeTiles && GetNetMode()!=NM_DedicatedServer && GetWorld()->GetFeatureLevel()>=ERHIFeatureLevel::SM5)
    {
        FWorldDelegates::LevelAddedToWorld.AddUObject(this,&ATricityWaterV2Controller::BindStreamedLevel);
        FWorldDelegates::LevelRemovedFromWorld.AddUObject(this,&ATricityWaterV2Controller::ForgetStreamedLevel);
        for (ULevel* Level:GetWorld()->GetLevels()) BindStreamedLevel(Level,GetWorld());
    }
}

int32 ATricityWaterV2Controller::BindMergedLakeTile(AStaticMeshActor* Tile)
{
    if (!bBindMergedLakeTiles || !bUseLakeField || !IsValid(Tile) || Tile->GetWorld()!=GetWorld() ||
        !Tile->ActorHasTag(TEXT("RealismWater")) || !Tile->ActorHasTag(TEXT("SukhnaRealismMerge"))) return 0;
    UStaticMeshComponent* C=Tile->GetStaticMeshComponent();
    if (!IsValid(C) || !C->GetStaticMesh() || !WaterMaterial) return 0;
    const FString Path=C->GetStaticMesh()->GetPathName();
    constexpr auto Prefix=TEXT("/Game/Tricity_UT/Simulation/SukhnaLakeRealismAssets/Water/SM_RealWater_wb_sukhna_");
    if (!Path.StartsWith(Prefix)) return 0;
    if (!DynamicMaterial)
    {
        if (!InitializeMaterial()) return 0;
        ApplyParameters();
    }
    if (Path.Mid(FCString::Strlen(Prefix)).StartsWith(TEXT("lake_M_")))
    {
        if (!OriginalWaterSlots.Contains(C)) OriginalWaterSlots.Add(C,C->GetMaterial(0));
        if (C->GetMaterial(0)!=DynamicMaterial) C->SetMaterial(0,DynamicMaterial);
        return 1;
    }
    if (Path.Mid(FCString::Strlen(Prefix)).StartsWith(TEXT("siltation_M_")))
    {
        if (!OriginalOverlayVisibility.Contains(C)) OriginalOverlayVisibility.Add(C,C->IsVisible());
        C->SetVisibility(false);
        return 2;
    }
    return 0;
}
void ATricityWaterV2Controller::BindStreamedLevel(ULevel* Level,UWorld* World)
{
    if (!Level || World!=GetWorld()) return;
    for (AActor* A:Level->Actors) if (AStaticMeshActor* T=Cast<AStaticMeshActor>(A)) BindMergedLakeTile(T);
}
void ATricityWaterV2Controller::ForgetStreamedLevel(ULevel* Level,UWorld* World)
{
    if (World!=GetWorld()) return;
    for (auto It=OriginalWaterSlots.CreateIterator();It;++It)
    {
        UStaticMeshComponent* C=It.Key().Get();
        if (C && Level && C->GetOwner() && C->GetOwner()->GetLevel()!=Level) continue;
        if (C && C->GetMaterial(0)==DynamicMaterial) C->SetMaterial(0,It.Value());
        It.RemoveCurrent();
    }
    for (auto It=OriginalOverlayVisibility.CreateIterator();It;++It)
    {
        UStaticMeshComponent* C=It.Key().Get();
        if (C && Level && C->GetOwner() && C->GetOwner()->GetLevel()!=Level) continue;
        if (C && !C->IsVisible()) C->SetVisibility(It.Value());
        It.RemoveCurrent();
    }
}

void ATricityWaterV2Controller::EndPlay(const EEndPlayReason::Type Reason)
{
    FWorldDelegates::LevelAddedToWorld.RemoveAll(this);
    FWorldDelegates::LevelRemovedFromWorld.RemoveAll(this);
    ForgetStreamedLevel(nullptr,GetWorld());
    for (FRipple& R: Ripples) R=FRipple();
    Super::EndPlay(Reason);
}

void ATricityWaterV2Controller::SetWaterPreset(ETricityWaterV2Preset NewPreset)
{
    Preset=NewPreset;
    const float Mult=Preset==ETricityWaterV2Preset::Rain ? 2.0f : Preset==ETricityWaterV2Preset::Breezy ? 1.5f : 1.0f;
    // XY direction, Z amplitude metres, W wavelength metres; normalized by shader.
    Waves[0]=FVector4(1.0,0.3,0.012*Mult,9.0);
    Waves[1]=FVector4(-0.4,1.0,0.006*Mult,4.2);
    Waves[2]=FVector4(0.7,-0.6,0.003*Mult,1.8);
    if (DynamicMaterial) ApplyParameters();
}

bool ATricityWaterV2Controller::AddRipple(FVector PositionCm,float AmplitudeCm,float LifetimeSeconds)
{
    if (PositionCm.ContainsNaN() || !FMath::IsFinite(AmplitudeCm) || !FMath::IsFinite(LifetimeSeconds)) return false;
    if (bUseLakeField && SampleLakeShoreCm(PositionCm)<=0) return false;
    const FVector Origin=GetActorLocation();
    FRipple& R=Ripples[NextRipple];
    R.PositionM=FVector2D((PositionCm.X-Origin.X)*0.01,(PositionCm.Y-Origin.Y)*0.01);
    R.Start=Clock;
    R.Life=FMath::Clamp(LifetimeSeconds,0.1f,8.0f);
    R.AmpM=FMath::Clamp(AmplitudeCm,0.0f,2.0f)*0.01f;
    NextRipple=(NextRipple+1)%4;
    if (DynamicMaterial) ApplyParameters();
    return true;
}

int32 ATricityWaterV2Controller::GetActiveRippleCount() const
{
    int32 N=0;
    for (const FRipple& R: Ripples) if (R.Life>0 && Clock>=R.Start && Clock-R.Start<R.Life) ++N;
    return N;
}

void ATricityWaterV2Controller::ApplyParameters()
{
    if (!DynamicMaterial) return;
    DynamicMaterial->SetVectorParameterValue(TEXT("BodyOriginCm"),FLinearColor(GetActorLocation()));
    if (bUseLakeField && LakeField && LakeCellCm>0 && LakeSize.X>0 && LakeSize.Y>0)
    {
        DynamicMaterial->SetTextureParameterValue(TEXT("LakeShore"),LakeField);
        DynamicMaterial->SetVectorParameterValue(TEXT("LakeUvTransform"),FLinearColor(
            LakeMinCm.X*.01,LakeMinCm.Y*.01,100./(LakeCellCm*LakeSize.X),100./(LakeCellCm*LakeSize.Y)));
    }
    DynamicMaterial->SetScalarParameterValue(TEXT("WaterTimeSeconds"),Clock);
    DynamicMaterial->SetScalarParameterValue(TEXT("ValidatedShoreData"),bValidatedShoreData ? 1.f:0.f);
    DynamicMaterial->SetScalarParameterValue(TEXT("DisplacementEnabled"),bEnableDisplacement ? 1.f:0.f);
    DynamicMaterial->SetScalarParameterValue(TEXT("Wind"),Wind);
    DynamicMaterial->SetScalarParameterValue(TEXT("Rain"),Rain);
    for (int32 I=0; I<3; ++I)
        DynamicMaterial->SetVectorParameterValue(FName(*FString::Printf(TEXT("Wave%d"),I)),Packed(Waves[I]));
    for (int32 I=0; I<4; ++I)
    {
        const FRipple& R=Ripples[I];
        DynamicMaterial->SetVectorParameterValue(FName(*FString::Printf(TEXT("Ripple%d"),I)),FLinearColor(R.PositionM.X,R.PositionM.Y,R.Start,R.Life));
        DynamicMaterial->SetScalarParameterValue(FName(*FString::Printf(TEXT("RippleAmplitude%d"),I)),R.AmpM);
    }
}

void ATricityWaterV2Controller::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!GetWorld()) return;
    const float DT=FMath::Max(Safe(DeltaSeconds,0.f),0.f);
    Clock+=DT; // same explicit clock drives CPU query and GPU, naturally pauses with world tick.
    WeatherClock+=DT;
    if (WeatherClock>=0.25f)
    {
        WeatherClock=0;
        Wind=Preset==ETricityWaterV2Preset::Calm ? 0.15f:0.5f;
        Rain=Preset==ETricityWaterV2Preset::Rain ? 0.8f:0.f;
        if (bReadExistingWeather)
            if (const UTricityEnvironmentSubsystem* Env=GetWorld()->GetSubsystem<UTricityEnvironmentSubsystem>())
                if (Env->IsDirectorActive())
                {
                    Wind=FMath::Clamp(Safe(Env->GetCurrentWeatherState().WindIntensity,0.15f),0.f,1.f);
                    Rain=FMath::Clamp(Safe(Env->GetCurrentWeatherState().RainIntensity,0.f),0.f,1.f);
                }
    }
    if (bDemoInteraction)
    {
        DemoClock+=DT;
        if (DemoClock>=4.f) { DemoClock=0; AddRipple(DemoInteractionPosition,0.6f,3.f); }
    }
    // Only time changes every frame. Push the full state on slower weather updates,
    // discrete ripple/preset changes, or construction.
    if (WeatherClock==0) ApplyParameters();
    else if (DynamicMaterial) DynamicMaterial->SetScalarParameterValue(TEXT("WaterTimeSeconds"),Clock);
}

float ATricityWaterV2Controller::QueryVisualDisplacementCm(FVector PositionCm) const
{
    if (!bEnableDisplacement || PositionCm.ContainsNaN()) return 0;
    const FVector P=(PositionCm-GetActorLocation())*0.01;
    float H=0;
    for (const FVector4& W: Waves)
    {
        const FVector2D D=FVector2D(W.X,W.Y).GetSafeNormal();
        const float K=2.f*PI/FMath::Max(static_cast<float>(W.W),0.1f);
        H+=W.Z*FMath::Sin(K*(D.X*P.X+D.Y*P.Y)-FMath::Sqrt(9.81f*K)*Clock);
    }
    for (const FRipple& R: Ripples)
    {
        const float Age=Clock-R.Start;
        if (R.Life<=0 || Age<0 || Age>=R.Life) continue;
        const float Radius=FVector2D(P.X-R.PositionM.X,P.Y-R.PositionM.Y).Size();
        const float X=Radius-1.2f*Age;
        const float Envelope=FMath::Square(1.f-Age/R.Life)*FMath::Exp(-X*X/0.18f);
        H+=R.AmpM*Envelope*FMath::Sin(12.f*X);
    }
    // Shore attenuation depends on validated mesh data and is GPU-only; query is unattenuated.
    const float Fade=bUseLakeField ? FMath::Clamp(SampleLakeShoreCm(PositionCm)/80.f,0.f,1.f):1.f;
    return 100.f*H*Fade;
}

bool ATricityWaterV2Controller::QueryBoundedSurfaceHeightCm(FVector PositionCm,float& SurfaceZCm) const
{
    SurfaceZCm=0;
    if (PositionCm.ContainsNaN() || SurfaceBoundsMinCm.ContainsNaN() || SurfaceBoundsMaxCm.ContainsNaN()) return false;
    const FVector Local=PositionCm-GetActorLocation();
    if (Local.X<SurfaceBoundsMinCm.X || Local.X>SurfaceBoundsMaxCm.X ||
        Local.Y<SurfaceBoundsMinCm.Y || Local.Y>SurfaceBoundsMaxCm.Y) return false;
    if (bUseLakeField && SampleLakeShoreCm(PositionCm)<=0.f) return false;
    // Same vertical origin/clock/wave field as the GPU. Mapping ignores actor rotation/scale.
    SurfaceZCm=GetActorLocation().Z+QueryVisualDisplacementCm(PositionCm);
    return FMath::IsFinite(SurfaceZCm);
}

bool ATricityWaterV2Controller::BakeLakeField(UTexture2D* Texture,FVector2D MinLocalCm,float CellCm)
{
#if WITH_EDITOR
    if (!IsLakeFieldAsset(Texture) ||
        MinLocalCm.ContainsNaN() || !FMath::IsFinite(CellCm) || CellCm<=0 ||
        Texture->Source.GetFormat()!=TSF_G8) return false;
    const FIntPoint Size(Texture->Source.GetSizeX(),Texture->Source.GetSizeY());
    if (Size.X<2 || Size.Y<2 || Size.X>4096 || Size.Y>4096) return false;
    TArray64<uint8> Bytes;
    if (!Texture->Source.GetMipData(Bytes,0) || Bytes.Num()!=int64(Size.X)*Size.Y) return false;
    Modify();
    LakeDistances.SetNumUninitialized(Size.X*Size.Y);
    FMemory::Memcpy(LakeDistances.GetData(),Bytes.GetData(),Bytes.Num());
    LakeField=Texture; LakeSize=Size; LakeMinCm=MinLocalCm; LakeCellCm=CellCm;
    SurfaceBoundsMinCm.X=MinLocalCm.X; SurfaceBoundsMinCm.Y=MinLocalCm.Y;
    SurfaceBoundsMaxCm.X=MinLocalCm.X+Size.X*CellCm; SurfaceBoundsMaxCm.Y=MinLocalCm.Y+Size.Y*CellCm;
    bUseLakeField=true;
    ApplyParameters();
    return true;
#else
    return false;
#endif
}

float ATricityWaterV2Controller::SampleLakeShoreCm(FVector PositionCm) const
{
    return (SampleLakeBytes(LakeDistances,PositionCm)-128.f)*10.f;
}

float ATricityWaterV2Controller::SampleLakeBytes(const TArray<uint8>& Bytes,FVector PositionCm) const
{
    if (!bUseLakeField || PositionCm.ContainsNaN() || LakeCellCm<=0 ||
        LakeSize.X<2 || LakeSize.Y<2 || Bytes.Num()!=int64(LakeSize.X)*LakeSize.Y) return 0;
    const FVector Delta=PositionCm-GetActorLocation();
    const FVector2D UV=(FVector2D(Delta.X,Delta.Y)-LakeMinCm)/LakeCellCm-FVector2D(.5,.5);
    if (UV.X<0 || UV.Y<0 || UV.X>=LakeSize.X-1 || UV.Y>=LakeSize.Y-1) return 0;
    const int32 X=FMath::FloorToInt(UV.X),Y=FMath::FloorToInt(UV.Y),I=Y*LakeSize.X+X;
    const float Tx=UV.X-X,Ty=UV.Y-Y;
    return FMath::Lerp(FMath::Lerp(float(Bytes[I]),float(Bytes[I+1]),Tx),
        FMath::Lerp(float(Bytes[I+LakeSize.X]),float(Bytes[I+LakeSize.X+1]),Tx),Ty);
}

bool ATricityWaterV2Controller::BakeLakeDepth(UTexture2D* Texture)
{
#if WITH_EDITOR
    if (!bUseLakeField || !IsLakeFieldAsset(Texture) ||
        Texture->Source.GetFormat()!=TSF_G8 || Texture->Source.GetSizeX()!=LakeSize.X || Texture->Source.GetSizeY()!=LakeSize.Y) return false;
    TArray64<uint8> Bytes;
    if (!Texture->Source.GetMipData(Bytes,0) || Bytes.Num()!=LakeDistances.Num()) return false;
    Modify(); LakeDepths.SetNumUninitialized(LakeDistances.Num());
    FMemory::Memcpy(LakeDepths.GetData(),Bytes.GetData(),Bytes.Num());
    return true;
#else
    return false;
#endif
}

bool ATricityWaterV2Controller::QueryWaterColumnHeightCm(FVector Point,float& SurfaceZCm) const
{
    SurfaceZCm=0;
    if (bUseLakeField)
    {
        const float Depth=10.f*SampleLakeBytes(LakeDepths,Point);
        if (Depth<=0 || Point.Z<GetActorLocation().Z-Depth) return false;
    }
    return QueryBoundedSurfaceHeightCm(Point,SurfaceZCm);
}
