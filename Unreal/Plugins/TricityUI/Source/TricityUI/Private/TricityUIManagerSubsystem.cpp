#include "TricityUIManagerSubsystem.h"
#include "TricityUIStyle.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "HAL/FileManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "UObject/UObjectGlobals.h"

#if !UE_SERVER
#include "Framework/Application/SlateApplication.h"
#include "MoviePlayer.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Images/SThrobber.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"
#endif

DEFINE_LOG_CATEGORY_STATIC(LogTricityLoading, Log, All);

namespace
{
bool IsCorridorMap(const FString& MapName)
{
	return MapName.Contains(TEXT("LV_Tricity_FreeRoam_Arcade")) || MapName.Contains(TEXT("LV_Tricity_M35_Playable"))
		|| MapName.Contains(TEXT("LV_Tricity_World"));
}
}

void UTricityUIManagerSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (!IsRunningDedicatedServer() && !IsRunningCommandlet() && GEngine)
	{
		FCoreUObjectDelegates::PreLoadMapWithContext.AddUObject(this, &UTricityUIManagerSubsystem::OnPreLoadMap);
		FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(this, &UTricityUIManagerSubsystem::OnPostLoadMap);
		GEngine->OnTravelFailure().AddUObject(this, &UTricityUIManagerSubsystem::OnTravelFailure);
	}
}

void UTricityUIManagerSubsystem::Deinitialize()
{
	FCoreUObjectDelegates::PreLoadMapWithContext.RemoveAll(this);
	FCoreUObjectDelegates::PostLoadMapWithWorld.RemoveAll(this);
	if (GEngine)
	{
		GEngine->OnTravelFailure().RemoveAll(this);
	}
	FinishLevelLoad();
#if !UE_SERVER
	if (!IsRunningDedicatedServer())
	{
		TArray<ETricityUILayer> Keys;
		MountedWidgets.GetKeys(Keys);
		for (ETricityUILayer L : Keys)
		{
			DetachLayerFromViewport(L);
		}
		MountedWidgets.Reset();
		LayerFactories.Reset();
		FTricityRuntimeTextureCache::Get().ClearCache();
	}
#endif
	Super::Deinitialize();
}

int32 UTricityUIManagerSubsystem::GetZOrderForLayer(ETricityUILayer Layer) const
{
	switch (Layer)
	{
	case ETricityUILayer::GameplayHUD:       return 10;
	case ETricityUILayer::InteractionPrompt: return 15;
	case ETricityUILayer::VehicleHUD:        return 20;
	case ETricityUILayer::PhoneOverlay:      return 30;
	case ETricityUILayer::InventoryOverlay:  return 35;
	case ETricityUILayer::FullScreenMap:     return 40;
	case ETricityUILayer::PauseMenu:         return 50;
	case ETricityUILayer::ModalDialog:       return 60;
	case ETricityUILayer::LoadingScreen:     return 1150;
	case ETricityUILayer::NotificationLayer: return 95;
	case ETricityUILayer::DebugLayer:        return 100;
	default:                                 return 10;
	}
}

TArray<FString> UTricityUIManagerSubsystem::DiscoverBackdropArtworkPaths() const
{
	TArray<FString> Out;
	// 1. Highest priority: Phase 3E original 16:9 cinematic artworks (zero baked UI text!)
	const FString ArtworksDir = FPaths::Combine(FPaths::ProjectContentDir(), TEXT("Tricity_UT/UI/ProductionArt/Artworks"));
	TArray<FString> ArtFiles;
	IFileManager::Get().FindFiles(ArtFiles, *FPaths::Combine(ArtworksDir, TEXT("*_1080p.png")), true, false);
	ArtFiles.Sort();
	for (const FString& F : ArtFiles)
	{
		Out.Add(FPaths::Combine(ArtworksDir, F));
	}

	// 2. Clean in-engine UE 5.3.2 captures
	const FString InEngineDir = FPaths::Combine(FPaths::ProjectContentDir(), TEXT("Tricity_UT/UI/ProductionArt/InEngine"));
	TArray<FString> Files;
	IFileManager::Get().FindFiles(Files, *FPaths::Combine(InEngineDir, TEXT("*.png")), true, false);
	Files.Sort();
	for (const FString& F : Files)
	{
		Out.Add(FPaths::Combine(InEngineDir, F));
	}

	// 3. Fallback: Phase 3C procedural concepts
	const FString ConceptsDir = FPaths::Combine(FPaths::ProjectContentDir(), TEXT("Tricity_UT/UI/Concepts"));
	TArray<FString> ConceptFiles;
	IFileManager::Get().FindFiles(ConceptFiles, *FPaths::Combine(ConceptsDir, TEXT("*_1080p.png")), true, false);
	ConceptFiles.Sort();
	for (const FString& F : ConceptFiles)
	{
		Out.Add(FPaths::Combine(ConceptsDir, F));
	}
	return Out;
}

#if !UE_SERVER
void UTricityUIManagerSubsystem::RegisterLayerWidgetFactory(ETricityUILayer Layer, TFunction<TSharedRef<SWidget>()> Factory)
{
	if (IsRunningDedicatedServer()) return;
	LayerFactories.Add(Layer, MoveTemp(Factory));
	if (ActiveLayers.Contains(Layer) && !MountedWidgets.Contains(Layer))
	{
		AttachLayerToViewport(Layer);
	}
}

TSharedRef<SWidget> UTricityUIManagerSubsystem::BuildLoadingScreenSlateWidget() const
{
	const bool bCorridor = IsCorridorMap(PendingMap);
	const TCHAR* ImagePath = bCorridor
		? TEXT("Tricity_UT/UI/MenuV2/Loading/SukhnaLake_InGame.png")
		: TEXT("Tricity_UT/UI/MenuV2/Hero/BG_B2_ChandigarhBoulevard_native_1376x768.png");
	const FSlateBrush* Art = FTricityRuntimeTextureCache::Get().LoadPngBrushFromDisk(
		FPaths::Combine(FPaths::ProjectContentDir(), ImagePath));
	const FSlateBrush* White = FCoreStyle::Get().GetBrush(TEXT("WhiteBrush"));
	const FLinearColor Ink = FLinearColor::FromSRGBColor(FColor(12, 18, 25));
	const FLinearColor Amber = FLinearColor::FromSRGBColor(FColor(233, 173, 98));
	const FLinearColor Muted = FLinearColor::FromSRGBColor(FColor(187, 198, 208));

	return SNew(SOverlay)
		.Clipping(EWidgetClipping::ClipToBoundsAlways)
		+ SOverlay::Slot()
		[
			SNew(SImage).Image(White).ColorAndOpacity(Ink)
		]
		+ SOverlay::Slot()
		[
			Art
				? StaticCastSharedRef<SWidget>(SNew(SScaleBox).Stretch(EStretch::ScaleToFill)
					[SNew(SImage).Image(Art)])
				: SNullWidget::NullWidget
		]
		+ SOverlay::Slot().VAlign(VAlign_Bottom)
		[
			SNew(SBorder)
			.BorderImage(White)
			.BorderBackgroundColor(Ink.CopyWithNewOpacity(0.96f))
			.Padding(FMargin(32.f, 20.f, 32.f, 24.f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 7.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
					[
						bShowLoadingSpinner
							? StaticCastSharedRef<SWidget>(SNew(SBox).WidthOverride(20.f).HeightOverride(20.f)
								[SNew(SCircularThrobber).NumPieces(6).Period(1.15f).Radius(8.f)])
							: SNullWidget::NullWidget
					]
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[
						SNew(STextBlock)
						.Text(FText::FromString(CurrentLoadingStatus))
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 13))
						.ColorAndOpacity(Amber)
					]
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(STextBlock)
					.Text(FText::FromString(CurrentLoadingRegion))
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 30))
					.ColorAndOpacity(FLinearColor::White)
					.AutoWrapText(true)
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f, 0.f, 0.f)
				[
					bCorridor
						? StaticCastSharedRef<SWidget>(SNew(STextBlock)
							.Text(NSLOCTEXT("TricityLoading", "DriveControls", "W / S  Accelerate or brake     A / D  Steer     M  Map"))
							.Font(FCoreStyle::GetDefaultFontStyle("Regular", 13))
							.ColorAndOpacity(Muted)
							.AutoWrapText(true))
						: SNullWidget::NullWidget
				]
			]
		];
}
#endif

void UTricityUIManagerSubsystem::AttachLayerToViewport(ETricityUILayer Layer)
{
#if !UE_SERVER
	if (IsRunningDedicatedServer() || !GEngine || !GEngine->GameViewport) return;
	if (MountedWidgets.Contains(Layer)) return;

	TSharedPtr<SWidget> WidgetToMount;
	if (const auto* Factory = LayerFactories.Find(Layer))
	{
		WidgetToMount = (*Factory)();
	}
	else if (Layer == ETricityUILayer::LoadingScreen)
	{
		WidgetToMount = BuildLoadingScreenSlateWidget();
	}

	if (WidgetToMount.IsValid())
	{
		GEngine->GameViewport->AddViewportWidgetContent(WidgetToMount.ToSharedRef(), GetZOrderForLayer(Layer));
		MountedWidgets.Add(Layer, WidgetToMount);
	}
#endif
}

void UTricityUIManagerSubsystem::DetachLayerFromViewport(ETricityUILayer Layer)
{
#if !UE_SERVER
	if (IsRunningDedicatedServer()) return;
	if (TSharedPtr<SWidget>* Found = MountedWidgets.Find(Layer))
	{
		if (Found->IsValid() && GEngine && GEngine->GameViewport)
		{
			GEngine->GameViewport->RemoveViewportWidgetContent(Found->ToSharedRef());
		}
		MountedWidgets.Remove(Layer);
	}
#endif
}

void UTricityUIManagerSubsystem::SetLayerVisible(ETricityUILayer Layer, bool bVisible)
{
	if (Layer == ETricityUILayer::VehicleHUD && bVisible && (!bDrivingVehicle || bCameraLabMap))
	{
		bVisible = false; // Hard guard: speedometer never appears outside vehicle or in camera lab
	}
	const bool bHad = ActiveLayers.Contains(Layer);
	if (bVisible && !bHad)
	{
		ActiveLayers.Add(Layer);
		AttachLayerToViewport(Layer);
		OnLayerChanged.Broadcast(Layer, true);
	}
	else if (!bVisible && bHad)
	{
		ActiveLayers.Remove(Layer);
		DetachLayerFromViewport(Layer);
		OnLayerChanged.Broadcast(Layer, false);
	}
}

void UTricityUIManagerSubsystem::SetGameplayContext(bool bInDrivingVehicle, bool bInCameraLabMap)
{
	bDrivingVehicle = bInDrivingVehicle;
	bCameraLabMap = bInCameraLabMap;
	SetLayerVisible(ETricityUILayer::VehicleHUD, bDrivingVehicle && !bCameraLabMap);
}

void UTricityUIManagerSubsystem::BeginAsyncLevelLoad(const FString& TargetMapPath, bool bShowIndeterminateSpinner, const FString& RegionDisplayName)
{
	RequestLevelTravel(TargetMapPath, RegionDisplayName, bShowIndeterminateSpinner);
}

bool UTricityUIManagerSubsystem::RequestLevelTravel(const FString& TargetMapPath, const FString& RegionDisplayName, bool bShowIndeterminateSpinner)
{
	UWorld* World = GetWorld();
	FString Package = TargetMapPath;
	FString Options;
	TargetMapPath.Split(TEXT("?"), &Package, &Options);
	if (!World || bLoading || !PendingMap.IsEmpty() || !FPackageName::IsValidLongPackageName(Package) || !FPackageName::DoesPackageExist(Package))
	{
		return false;
	}

	PendingMap = Package;
	PendingRegion = RegionDisplayName;
	bShowLoadingSpinner = bShowIndeterminateSpinner;
	UGameplayStatics::OpenLevel(World, FName(*Package), true, Options);
	return true;
}

void UTricityUIManagerSubsystem::OnPreLoadMap(const FWorldContext& WorldContext, const FString& MapName)
{
#if !UE_SERVER
	if (WorldContext.OwningGameInstance != GetGameInstance() || !FSlateApplication::IsInitialized())
	{
		return;
	}

	const bool bRequested = PendingMap == MapName;
	const bool bCorridor = IsCorridorMap(MapName);
	if (!bRequested && !bCorridor)
	{
		return;
	}

	CurrentLoadingRegion = bRequested && !PendingRegion.IsEmpty() ? PendingRegion
		: bCorridor ? TEXT("Sukhna Lake / Sector 82A") : FPackageName::GetShortName(MapName);
	CurrentLoadingStatus = bCorridor ? TEXT("Loading the drive") : TEXT("Loading map");
	PendingMap = MapName;
	bLoading = true;
	if (IsMoviePlayerEnabled() && GetMoviePlayer()->IsInitialized())
	{
		FLoadingScreenAttributes Attributes;
		Attributes.bMoviesAreSkippable = false;
		Attributes.WidgetLoadingScreen = BuildLoadingScreenSlateWidget();
		GetMoviePlayer()->SetupLoadingScreen(Attributes);
		UE_LOG(LogTricityLoading, Display, TEXT("MoviePlayer loading screen prepared for %s"), *MapName);
	}
	else
	{
		SetLayerVisible(ETricityUILayer::LoadingScreen, true);
	}
#endif
}

void UTricityUIManagerSubsystem::OnPostLoadMap(UWorld* LoadedWorld)
{
	if (bLoading && (!LoadedWorld || LoadedWorld->GetGameInstance() == GetGameInstance()))
	{
		UE_LOG(LogTricityLoading, Display, TEXT("Map load %s for %s"),
			LoadedWorld ? TEXT("completed") : TEXT("failed"), *PendingMap);
		FinishLevelLoad();
	}
}

void UTricityUIManagerSubsystem::OnTravelFailure(UWorld* World, ETravelFailure::Type Failure, const FString& Error)
{
	if (!PendingMap.IsEmpty() && World == GetWorld())
	{
		UE_LOG(LogTricityLoading, Warning, TEXT("Unable to load %s: %s"), *PendingMap, *Error);
		FinishLevelLoad();
	}
}

void UTricityUIManagerSubsystem::NotifySpawnCollisionReady()
{
	SetLayerVisible(ETricityUILayer::LoadingScreen, false);
}

void UTricityUIManagerSubsystem::FinishLevelLoad()
{
	NotifySpawnCollisionReady();
	bLoading = false;
	bShowLoadingSpinner = true;
	PendingMap.Reset();
	PendingRegion.Reset();
	CurrentLoadingStatus.Reset();
	CurrentLoadingRegion.Reset();
}

void UTricityUIManagerSubsystem::ShowNotificationBanner(const FString& Message, float DurationSec)
{
	ActiveNotificationText = Message;
	SetLayerVisible(ETricityUILayer::NotificationLayer, !Message.IsEmpty());
}
