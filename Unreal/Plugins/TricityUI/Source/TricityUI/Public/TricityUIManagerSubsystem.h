#pragma once
#include "CoreMinimal.h"
#include "Engine/EngineBaseTypes.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "TricityUIManagerSubsystem.generated.h"

#if !UE_SERVER
class SWidget;
#endif
struct FWorldContext;

UENUM(BlueprintType)
enum class ETricityUILayer : uint8
{
	GameplayHUD = 0,
	InteractionPrompt = 1,
	VehicleHUD = 2,
	PhoneOverlay = 3,
	InventoryOverlay = 4,
	FullScreenMap = 5,
	PauseMenu = 6,
	ModalDialog = 7,
	LoadingScreen = 8,
	NotificationLayer = 9,
	DebugLayer = 10
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnTricityUILayerChanged, ETricityUILayer, Layer, bool, bVisible);

/**
 * Centralized layer-gated Production UI Manager:
 * - Independently manages Slate viewport widgets per layer with deterministic Z-order
 * - Hard-guards VehicleHUD so it NEVER shows outside vehicle occupancy or in camera labs
 * - Drives UE 5.3.2 MoviePlayer loading screens cleanly on level transitions only
 * - 100% no-op on Dedicated Server (zero Slate/UMG viewport coupling on headless servers)
 */
UCLASS()
class TRICITYUI_API UTricityUIManagerSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()
public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	UFUNCTION(BlueprintCallable, Category = "Tricity|UI")
	void SetLayerVisible(ETricityUILayer Layer, bool bVisible);

	UFUNCTION(BlueprintPure, Category = "Tricity|UI")
	bool IsLayerVisible(ETricityUILayer Layer) const { return ActiveLayers.Contains(Layer); }

	UFUNCTION(BlueprintCallable, Category = "Tricity|UI")
	void SetGameplayContext(bool bInDrivingVehicle, bool bInCameraLabMap);

	UFUNCTION(BlueprintCallable, Category = "Tricity|UI")
	void BeginAsyncLevelLoad(const FString& TargetMapPath, bool bShowIndeterminateSpinner = true, const FString& RegionDisplayName = TEXT("Mohali Sector 82A"));
	bool RequestLevelTravel(const FString& TargetMapPath, const FString& RegionDisplayName, bool bShowIndeterminateSpinner = true);

	UFUNCTION(BlueprintCallable, Category = "Tricity|UI")
	void NotifySpawnCollisionReady();

	UFUNCTION(BlueprintCallable, Category = "Tricity|UI")
	void ShowNotificationBanner(const FString& Message, float DurationSec = 4.0f);

	UFUNCTION(BlueprintPure, Category = "Tricity|UI")
	FString GetCurrentNotificationText() const { return ActiveNotificationText; }

	UFUNCTION(BlueprintPure, Category = "Tricity|UI")
	FString GetCurrentLoadingStatusText() const { return CurrentLoadingStatus; }

	UFUNCTION(BlueprintPure, Category = "Tricity|UI")
	FString GetCurrentLoadingRegionName() const { return CurrentLoadingRegion; }

	UFUNCTION(BlueprintPure, Category = "Tricity|UI")
	TArray<FString> DiscoverBackdropArtworkPaths() const;

#if !UE_SERVER
	/** Registers a lazy Slate widget factory for an independent UI layer (avoids monolithic God-widgets). */
	void RegisterLayerWidgetFactory(ETricityUILayer Layer, TFunction<TSharedRef<SWidget>()> Factory);
	TSharedRef<SWidget> BuildLoadingScreenSlateWidget() const;
#endif

	UPROPERTY(BlueprintAssignable, Category = "Tricity|UI")
	FOnTricityUILayerChanged OnLayerChanged;

private:
	int32 GetZOrderForLayer(ETricityUILayer Layer) const;
	void AttachLayerToViewport(ETricityUILayer Layer);
	void DetachLayerFromViewport(ETricityUILayer Layer);
	void FinishLevelLoad();
	void OnPreLoadMap(const FWorldContext& WorldContext, const FString& MapName);
	void OnPostLoadMap(UWorld* LoadedWorld);
	void OnTravelFailure(UWorld* World, ETravelFailure::Type Failure, const FString& Error);

	TSet<ETricityUILayer> ActiveLayers;
	bool bDrivingVehicle = false;
	bool bCameraLabMap = false;
	bool bLoading = false;
	bool bShowLoadingSpinner = true;
	FString ActiveNotificationText;
	FString CurrentLoadingStatus;
	FString CurrentLoadingRegion;
	FString PendingMap;
	FString PendingRegion;

#if !UE_SERVER
	TMap<ETricityUILayer, TFunction<TSharedRef<SWidget>()>> LayerFactories;
	TMap<ETricityUILayer, TSharedPtr<SWidget>> MountedWidgets;
#endif
};
