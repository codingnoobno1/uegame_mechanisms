// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "AmityMinimap.generated.h"

class SWidget;
class SAmityMinimapCanvas;
class STextBlock;

struct FAmityMapRoad
{
	TArray<FVector2D> PointsEnu;
	FVector2D BoundsMin = FVector2D::ZeroVector;
	FVector2D BoundsMax = FVector2D::ZeroVector;
	float WidthM = 6.0f;
	uint8 Tier = 1; // 0=footpath, 1=residential/service, 2=tertiary, 3=primary/secondary
};

struct FAmityMapBuilding
{
	FVector2D CenterEnu = FVector2D::ZeroVector;
	float LengthM = 10.0f;
	float WidthM = 8.0f;
	float YawRad = 0.0f;
	float RadiusM = 10.0f;
	uint8 ClassKind = 0; // 0=residential, 1=commercial/public, 2=minor
};

struct FAmityMapLanduse
{
	TArray<FVector2D> RingEnu;
	FVector2D BoundsMin = FVector2D::ZeroVector;
	FVector2D BoundsMax = FVector2D::ZeroVector;
	FLinearColor Color = FLinearColor(0.12f, 0.32f, 0.16f, 0.75f);
};

struct FAmityMapLandmark
{
	FString Label;
	FVector2D PosEnu = FVector2D::ZeroVector;
	bool bPrimary = false;
};

struct FAmityMapActorBlip
{
	FVector2D PosEnu = FVector2D::ZeroVector;
	FLinearColor Color = FLinearColor(1.0f, 0.35f, 0.25f, 0.95f);
	float SizePx = 5.0f;
	bool bIsSquare = false;
};

struct FAmityVectorMapData
{
	TArray<FAmityMapRoad> Roads;
	TArray<FAmityMapBuilding> Buildings;
	TArray<FAmityMapLanduse> Landuses;
	TArray<FAmityMapLandmark> Landmarks;
	bool bLoaded = false;
};

/**
 * Zero-GPU-overhead bottom-docked Tricity vector minimap subsystem.
 * Renders compiled Mohali Sector 82A / Amity Campus roads, buildings, parks,
 * landmarks, tile coordinates, and live actor blips directly via Slate 2D vector drawing
 * (no extra SceneCapture2D render pass). Falls back to a tactical indoor radar on indoor maps.
 */
UCLASS()
class AMITYHORROR_API UAmityMinimapSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

	UFUNCTION(BlueprintCallable, Category = "Amity|Minimap")
	void SetMinimapVisible(bool bVisible);

	UFUNCTION(BlueprintPure, Category = "Amity|Minimap")
	bool IsMinimapVisible() const { return bVisible; }

	UFUNCTION(BlueprintCallable, Category = "Amity|Minimap")
	void ToggleMinimap();

	UFUNCTION(BlueprintCallable, Category = "Amity|Minimap")
	void ZoomIn();

	UFUNCTION(BlueprintCallable, Category = "Amity|Minimap")
	void ZoomOut();

	UFUNCTION(BlueprintCallable, Category = "Amity|Minimap")
	void ToggleRotateWithPlayer();

	UFUNCTION(BlueprintPure, Category = "Amity|Minimap")
	bool IsRotateWithPlayer() const { return bRotateWithPlayer; }

	UFUNCTION(BlueprintPure, Category = "Amity|Minimap")
	float GetViewRadiusMetres() const;

	// Accessors used by SAmityMinimapCanvas during OnPaint
	const TSharedPtr<FAmityVectorMapData>& GetMapData() const { return MapData; }
	FVector2D GetPlayerEnuMetres() const { return PlayerEnuM; }
	float GetPlayerYawDeg() const { return PlayerYawDeg; }
	bool IsOutdoorTricityMap() const { return bIsOutdoorTricityMap; }
	const TArray<FAmityMapActorBlip>& GetDynamicBlips() const { return DynamicBlips; }
	const TArray<FVector2D>& GetGpsRoutePointsEnu() const { return ActiveGpsRouteEnu; }
	FString GetGpsNextGuidanceLine() const { return ActiveGpsGuidanceLine; }

private:
	static constexpr float ZoomPresetsMetres[4] = { 80.0f, 160.0f, 320.0f, 600.0f };
	static constexpr float IndoorZoomPresetsMetres[4] = { 16.0f, 32.0f, 64.0f, 120.0f };

	int32 ZoomIndex = 1; // Default 160m outdoor / 32m indoor
	bool bVisible = true;
	bool bExternalVisibilityLock = false;
	bool bRotateWithPlayer = false;
	bool bIsOutdoorTricityMap = false;
	bool bAsyncLoadStarted = false;
	FString ActiveRegionDir = TEXT("mohali_82a_amity");
	FString MapHeaderTitle = TEXT("TRICITY · SEC 82A");
	FVector2D RegionCenterEnu = FVector2D::ZeroVector;

	FVector2D PlayerEnuM = FVector2D::ZeroVector;
	float PlayerYawDeg = 0.0f;
	float BlipScanAccumSec = 0.0f;
	float HeaderRefreshAccumSec = 0.0f;

	TSharedPtr<FAmityVectorMapData> MapData;
	TArray<FAmityMapActorBlip> DynamicBlips;
	TArray<FVector2D> ActiveGpsRouteEnu;
	FString ActiveGpsGuidanceLine;

	TSharedPtr<SWidget> RootOverlayWidget;
	TSharedPtr<SAmityMinimapCanvas> CanvasWidget;
	TSharedPtr<STextBlock> HeaderTitleText;
	TSharedPtr<STextBlock> HeaderTileText;
	TSharedPtr<STextBlock> FooterCoordText;
	TSharedPtr<STextBlock> ModeButtonText;

	void CreateMinimapWidget();
	void DestroyMinimapWidget();
	void StartAsyncMapDataLoad();
	void RefreshDynamicBlips(UWorld* World, const APawn* LocalPawn);
	void RefreshHeaderAndFooterText();

	static TSharedPtr<FAmityVectorMapData> LoadTricityVectorDataFromDisk(
		const FString& ProjectDir,
		const FString& RegionDir,
		const FVector2D& RegionCenterEnu);
	static FString ComputeTileId(double EnuX, double EnuY);
};
