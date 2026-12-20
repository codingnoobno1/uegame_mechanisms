#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TricityWaterV2Controller.generated.h"

class AStaticMeshActor;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UTexture2D;
class UStaticMeshComponent;
class ULevel;

UENUM(BlueprintType)
enum class ETricityWaterV2Preset : uint8 { Calm, Breezy, Rain };

/** One explicitly placed controller per test water body. Never auto-activates in other maps. */
UCLASS(BlueprintType)
class AMITYHORROR_API ATricityWaterV2Controller : public AActor
{
    GENERATED_BODY()
public:
    ATricityWaterV2Controller();
    virtual void Tick(float DeltaSeconds) override;
    virtual void OnConstruction(const FTransform& Transform) override;
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="WaterV2")
    TObjectPtr<UMaterialInterface> WaterMaterial;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="WaterV2")
    TArray<TObjectPtr<AStaticMeshActor>> Surfaces;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="WaterV2")
    ETricityWaterV2Preset Preset = ETricityWaterV2Preset::Calm;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="WaterV2")
    bool bReadExistingWeather = true;
    /** Enable only if every target mesh has validated R=depth/5m, G=shore-distance/5m. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="WaterV2")
    bool bValidatedShoreData = false;
    /** Off by default; mesh must have sufficient subdivision before enabling. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="WaterV2")
    bool bEnableDisplacement = false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="WaterV2")
    bool bDemoInteraction = false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="WaterV2")
    FVector DemoInteractionPosition = FVector(1800, 1500, 0);
    /** Explicit lab/body rectangle in actor-local centimetres; not a surveyed shoreline. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="WaterV2|Physics")
    FVector SurfaceBoundsMinCm = FVector(0,0,-10000);
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="WaterV2|Physics")
    FVector SurfaceBoundsMaxCm = FVector(4000,3000,10000);
    /** Optional cooked, world-XY-aligned shoreline distance field. Missing/invalid data fails dry. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="WaterV4")
    bool bUseLakeField = false;
    /** Opt-in on the production Realism Lake route. No hard references between WP cells. */
    UPROPERTY(EditAnywhere, Category="WaterV4|Streaming")
    bool bBindMergedLakeTiles = false;
    UFUNCTION(BlueprintCallable, Category="WaterV4|Streaming")
    int32 BindMergedLakeTile(AStaticMeshActor* Tile);
    UPROPERTY(VisibleAnywhere, Category="WaterV4")
    TObjectPtr<UTexture2D> LakeField;
    /** Editor bake; CPU queries never read back from the GPU or depend on streamed mips. */
    UFUNCTION(BlueprintCallable, Category="WaterV4|Editor", meta=(DevelopmentOnly))
    bool BakeLakeField(UTexture2D* Texture, FVector2D MinLocalCm, float CellCm);
    UFUNCTION(BlueprintPure, Category="WaterV4")
    float SampleLakeShoreCm(FVector PositionCm) const;
    UFUNCTION(BlueprintCallable, Category="WaterV4|Editor", meta=(DevelopmentOnly))
    bool BakeLakeDepth(UTexture2D* Texture);
    /** For gameplay: below the baked bed is not water. Points above still return surface for immersion tests. */
    UFUNCTION(BlueprintCallable, Category="WaterV4")
    bool QueryWaterColumnHeightCm(FVector PositionCm, float& SurfaceZCm) const;

    UFUNCTION(BlueprintCallable, Category="WaterV2")
    void SetWaterPreset(ETricityWaterV2Preset NewPreset);
    /** Returns false for invalid input. Four events maximum; oldest is replaced. */
    UFUNCTION(BlueprintCallable, Category="WaterV2")
    bool AddRipple(FVector PositionCm, float AmplitudeCm=0.6f, float LifetimeSeconds=3.0f);
    UFUNCTION(BlueprintPure, Category="WaterV2")
    int32 GetActiveRippleCount() const;
    UFUNCTION(BlueprintPure, Category="WaterV2")
    float QueryVisualDisplacementCm(FVector PositionCm) const;
    /** Open-water visual surface approximation. Does not query shore attenuation or bathymetry. */
    UFUNCTION(BlueprintCallable, Category="WaterV2|Physics")
    bool QueryBoundedSurfaceHeightCm(FVector PositionCm, float& SurfaceZCm) const;

private:
    void BindStreamedLevel(ULevel* Level,UWorld* World);
    void ForgetStreamedLevel(ULevel* Level,UWorld* World);
    UPROPERTY(Transient) TMap<TWeakObjectPtr<UStaticMeshComponent>,TObjectPtr<UMaterialInterface>> OriginalWaterSlots;
    TMap<TWeakObjectPtr<UStaticMeshComponent>,bool> OriginalOverlayVisibility;
    UPROPERTY() TArray<uint8> LakeDistances;
    UPROPERTY() TArray<uint8> LakeDepths;
    float SampleLakeBytes(const TArray<uint8>& Bytes,FVector PositionCm) const;
    UPROPERTY() FIntPoint LakeSize = FIntPoint::ZeroValue;
    UPROPERTY() FVector2D LakeMinCm = FVector2D::ZeroVector;
    UPROPERTY() float LakeCellCm = 0;
    struct FRipple { FVector2D PositionM=FVector2D::ZeroVector; float Start=0, Life=0, AmpM=0; };
    FRipple Ripples[4];
    int32 NextRipple=0;
    float Clock=0, WeatherClock=0, DemoClock=0;
    float Wind=0, Rain=0;
    FVector4 Waves[3];
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> DynamicMaterial;
    TWeakObjectPtr<UMaterialInterface> BoundParent;
    bool InitializeMaterial();
    void ApplyParameters();
};
