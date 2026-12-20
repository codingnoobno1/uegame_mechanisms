// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Styling/SlateBrush.h"
#include "AmityGraphicsSettings.h"
#include "AmityPerfBenchmark.h"
#include "AmityStartMenu.generated.h"

class SWidget;
class SBorder;
class UTexture2D;
class UAudioComponent;
class FAmityMenuInputProcessor;
class IConsoleObject;

UENUM()
enum class EAmityMenuTab : uint8
{
	Play = 0,
	Maps = 1,
	Graphics = 2,
	Benchmark = 3,
	Weather = 4,
	Lighting = 5,  // 2026-12-01 corridor day/night lighting calibration panel (TricityLightingPanel.cpp)
	Daylight = 6,  // 2026-12-01 Chandigarh Daylight v1: Baseline / Preview A / Preview B / Reset
	Account = 7,   // Native first-party sign-in and server-verified storefront
	GameTab = 8    // Continue / New Game / Load / Save
};

struct FAmityMapEntry
{
	FString DisplayName;
	FString PackagePath;
	FString Category;
	bool bIsFeatured = true;
};

struct FTricityHeroArtSlot
{
	FString SceneTitle;
	FString SceneSubtitle;
	TSharedPtr<FSlateBrush> Brush;
};

/**
 * Lives for the whole play session (survives OpenLevel), so:
 * 1) The start menu knows it has already been shown once on initial launch and doesn't pop up after every lift ride.
 * 2) Loaded MenuV2 hero, region and scrim textures stay cached across map switches.
 */
UCLASS()
class AMITYHORROR_API UAmitySessionState : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Deinitialize() override;

	UPROPERTY()
	bool bStartMenuShown = false;

	UPROPERTY()
	bool bMenuArtLoaded = false;

	void EnsureMenuArtLoaded();
	const TArray<FTricityHeroArtSlot>& GetHeroArtSlots() const { return HeroSlots; }
	TSharedPtr<FSlateBrush> GetRegionBrush(int32 Index) const;
	TSharedPtr<FSlateBrush> GetIconBrush(const FString& Key) const;
	TSharedPtr<FSlateBrush> GetLeftScrimBrush() const { return LeftScrimBrush; }
	TSharedPtr<FSlateBrush> GetBottomScrimBrush() const { return BottomScrimBrush; }

private:
	// Keeps all runtime-loaded UTexture2D objects alive for Slate brushes
	UPROPERTY()
	TArray<TObjectPtr<UTexture2D>> CachedTextures;

	TArray<FTricityHeroArtSlot> HeroSlots;
	TArray<TSharedPtr<FSlateBrush>> RegionBrushes;
	TMap<FString, TSharedPtr<FSlateBrush>> IconBrushes;
	TSharedPtr<FSlateBrush> LeftScrimBrush;
	TSharedPtr<FSlateBrush> BottomScrimBrush;

	TSharedPtr<FSlateBrush> LoadPngAsBrush(const FString& FullPath);
	void BuildGradientScrimBrushes();
};

/**
 * AAA Open-World Main & Pause Menu subsystem (GTA V / GTA VI hybrid presentation):
 * - Full-bleed crossfading text-free hero art (BG_B1..BG_B8) on launch, plus live-world translucent Pause mode in-game.
 * - No hardcoded game title (TRICITY is displayed strictly as the active open-world map/region label).
 * - GTA V horizontal top-tab navigation (HOME | MAPS & REGIONS | WEATHER | GRAPHICS | BENCHMARK) with Q/E & LB/RB support.
 * - GTA VI left-rail cinematic action stack + bottom-right illustrated region/quick-control cards.
 * - Sends map selection to the shared Tricity loading screen.
 * - Preserves all existing hotkeys: P / Tab / F10 / Esc / Gamepad Start (Menu), M (Minimap), F8 (Perf HUD), [ / ] (Zoom).
 */
UCLASS()
class AMITYHORROR_API UAmityStartMenu : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

	void ShowMenu(EAmityMenuTab InitialTab = EAmityMenuTab::Play);
	void HideMenu();
	void ToggleMenu();
	/** Builds the graphics widget off-screen for development checks; never creates a window or applies settings. */
	UFUNCTION(BlueprintCallable,Category="Amity|Graphics",meta=(DevelopmentOnly))
	static bool CheckGraphicsWidgetBuild(UObject* WorldContextObject);
	bool IsMenuOpen() const { return MenuWidget.IsValid(); }

	void CycleTab(int32 Direction);
	void CycleHeroSlide(int32 Direction);
	void HandleHotkeyToggleMinimap();
	void HandleHotkeyTogglePerfOverlay();
	void HandleHotkeyMinimapZoom(bool bZoomIn);

private:
	TSharedPtr<SWidget> MenuWidget;
	TSharedPtr<SWidget> HudCornerBarWidget;

	/** Non-spatial menu ambience. Marked as UI audio so it keeps playing while the pause menu pauses the world. */
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> MenuAmbienceComponent;

	/** The F8 perf overlay (z 20) shows through the menu's translucent top bar; it is hidden while the menu is open. */
	bool bPerfOverlayHiddenByMenu = false;

	/** TricityUI layers (bit 0 GameplayHUD, bit 1 VehicleHUD) hidden by this menu; their top bar drew over the menu's top-right controls. */
	uint8 TricityLayersHiddenByMenu = 0;
	TSharedPtr<SBorder> PanelContentHost;
	TSharedPtr<FAmityMenuInputProcessor> InputProcessor;

	EAmityMenuTab ActiveTab = EAmityMenuTab::Play;
	FAmityGraphicsConfig WorkingConfig;
	FString StatusBannerMessage;
	bool bIsLaunchPresentation = true;
	bool bShowArtworkBackdrop = true;
	bool bReopenMenuAfterBenchmark = false;
	bool bRebuildQueued = false;
	bool bShowAllAssetPackMaps = false;
	TArray<FAmityMapEntry> DiscoveredMaps;
	double LastMenuToggleWallSec = -10.0;
	double LastHudToggleWallSec = -10.0;

	// Smooth crossfading cinematic hero backdrop state (zero widget rebuilds during fade)
	int32 CurrentHeroIdx = 0;
	int32 NextHeroIdx = 1;
	float HeroHoldElapsedSec = 0.0f;
	float HeroFadeAlpha = 0.0f;
	bool bHeroFading = false;

	FDelegateHandle BenchmarkFinishedHandle;
	FDelegateHandle AccountCommerceChangedHandle;
	IConsoleObject* MenuConsoleCmd = nullptr;

	UAmitySessionState* GetSessionState() const;
	void CreateHudCornerBar();
	void DestroyHudCornerBar();
	void StartMenuAudio();
	void StopMenuAudio();

	void RefreshAvailableMaps();
	FString ResolveFirstExistingMap(const TArray<FString>& Candidates) const;
	void LoadSelectedMap(const FString& MapPackagePath, const FString& DisplayName);
	void RequestRebuildMenu();
	void RebuildMenuContent();

	TSharedRef<SWidget> BuildBackdropLayer();
	TSharedRef<SWidget> BuildTopNavBar();
	TSharedRef<SWidget> BuildHomeTab();
	TSharedRef<SWidget> BuildMapsTab();
	TSharedRef<SWidget> BuildWeatherTab();
	TSharedRef<SWidget> BuildLightingTab();
	TSharedRef<SWidget> BuildDaylightTab();
	/** Lighting tab: world unpaused while the panel is open (auto exposure only adapts with world time). */
	bool bLightingWorldLive = false;
	void SetLightingWorldLive(bool bLive);
	TSharedRef<SWidget> BuildGraphicsTab();
	TSharedRef<SWidget> BuildBenchmarkTab();
	TSharedRef<SWidget> BuildAccountTab();
	TSharedRef<SWidget> BuildGameTab();
	TSharedRef<SWidget> BuildBottomPromptBar();

	TSharedRef<SWidget> BuildHeroActionButton(
		const FString& Title,
		const FString& Subtitle,
		bool bPrimary,
		const FLinearColor& AccentColor,
		TFunction<void()> OnClick);

	TSharedRef<SWidget> BuildRegionShowcaseCard(
		const FString& RegionTag,
		const FString& Title,
		const FString& Subtitle,
		TSharedPtr<FSlateBrush> ThumbnailBrush,
		const FLinearColor& AccentColor,
		const FString& TargetMapPath,
		float CardWidth,
		float ImageHeight);

	TSharedRef<SWidget> BuildSettingRow(
		const FString& Label,
		const FString& ValueText,
		const FString& HintText,
		TFunction<void()> OnPrev,
		TFunction<void()> OnNext);

	void SelectTab(EAmityMenuTab NewTab);
	void ApplyPresetFromMenu(EAmityGraphicsPreset Preset);
	void ApplyWorkingConfig(bool bSaveToDisk, const FString& FeedbackMsg);
	void OnBenchmarkFinishedCallback(const FAmityBenchmarkReport& Report);
	void HandleAccountCommerceChanged();

	FReply OnPlayClicked();
	FReply OnQuitClicked();
};
