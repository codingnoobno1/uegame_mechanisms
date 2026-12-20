#pragma once
#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "TricityWaterV2EditorLibrary.generated.h"
class UMaterial;
class UMaterialExpression;
class ATricityWaterV2Controller;
class AStaticMeshActor;

/** Narrow private-water bridge for UE 5.3's hidden MP_WorldPositionOffset enum. */
UCLASS()
class AMITYHORROR_API UTricityWaterV2EditorLibrary : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()
public:
    /** Save only the new OFPA controller, never the route map or its existing actors. */
    UFUNCTION(BlueprintCallable, Category="WaterV4|Editor", meta=(DevelopmentOnly))
    static FString SaveMergedLakeController(ATricityWaterV2Controller* Controller);
    UFUNCTION(BlueprintCallable, Category="WaterV2|Editor", meta=(DevelopmentOnly))
    static bool ConnectWaterWorldOffset(UMaterial* Material, UMaterialExpression* Expression);
    UFUNCTION(BlueprintCallable, Category="WaterV2|Editor", meta=(DevelopmentOnly))
    static TArray<FString> GetWaterCompileErrors(UMaterial* Material);
    /** Native invalid values bypass Python's input conversion/sanitization. */
    UFUNCTION(BlueprintCallable, Category="WaterV2|Editor", meta=(DevelopmentOnly))
    static bool CheckControllerInputGuards(ATricityWaterV2Controller* Controller);
    UFUNCTION(BlueprintCallable, Category="WaterV2|Editor", meta=(DevelopmentOnly))
    static AStaticMeshActor* CreateQualityBuoyancyDemo(ATricityWaterV2Controller* Controller);
};
