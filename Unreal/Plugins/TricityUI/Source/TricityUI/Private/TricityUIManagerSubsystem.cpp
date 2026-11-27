#include "TricityUIManagerSubsystem.h"
#include "TricityUIStyle.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "HAL/FileManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/Paths.h"

#if !UE_SERVER
#include "MoviePlayer.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/Notifications/SProgressBar.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"
#endif

void UTricityUIManagerSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
}

void UTricityUIManagerSubsystem::Deinitialize()
{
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
	case ETricityUILayer::LoadingScreen:     return 90;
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

TSharedRef<SWidget> UTricityUIManagerSubsystem::BuildLoadingScreenSlateWidget(const FString& RegionName, const FString& StatusLine) const
{
	static const TArray<FString> Tips = {
		TEXT("Explore Sector 82A, the boulevard, and Sukhna Lakefront to discover key Tricity landmarks."),
		TEXT("Press [M] for the Full-Screen Geographical Map powered by real WorldCompiler road graphs."),
		TEXT("Press [I] or [Tab] to inspect Inventory & Weapons. All item transactions are server-authoritative."),
		TEXT("Press [E] near a Chaos vehicle to enter the right-hand Indian driver seat; occupied seats are protected."),
		TEXT("Press [P] to open your Tricity Smartphone for contacts, messages, and companion handoff status.")
	};

	const TArray<FString> Artworks = DiscoverBackdropArtworkPaths();
	const FSlateBrush* BgBrush = nullptr;
	if (Artworks.Num() > 0)
	{
		const int32 Idx = RotatingArtworkIndex++ % Artworks.Num();
		BgBrush = FTricityRuntimeTextureCache::Get().LoadPngBrushFromDisk(Artworks[Idx]);
	}
	const FString TipText = Tips[RotatingArtworkIndex % Tips.Num()];

	return SNew(SOverlay)
		+ SOverlay::Slot()
		[
			SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
			.BorderBackgroundColor(TricityUIStyle::ObsidianSolid)
			[
				BgBrush
					? StaticCastSharedRef<SWidget>(SNew(SImage).Image(BgBrush).ColorAndOpacity(FLinearColor(0.55f, 0.55f, 0.58f, 1.0f)))
					: StaticCastSharedRef<SWidget>(SNew(SSpacer))
			]
		]
		// Bottom cinematic dusk gradient slab + gold progress bar (matches Image 3 Loading Screen Identity)
		+ SOverlay::Slot()
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(STextBlock)
					.Text(FText::FromString(TEXT("TRICITY")))
					.Font(TricityUIStyle::MakeItalicFont(52))
					.ColorAndOpacity(TricityUIStyle::TricolorWhite)
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(8.0f, 0.0f, 0.0f, 0.0f).VAlign(VAlign_Center)
				[
					SNew(STextBlock)
					.Text(FText::FromString(TEXT("/")))
					.Font(TricityUIStyle::MakeItalicFont(52))
					.ColorAndOpacity(TricityUIStyle::TricolorSaffron)
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(STextBlock)
					.Text(FText::FromString(TEXT("/")))
					.Font(TricityUIStyle::MakeItalicFont(52))
					.ColorAndOpacity(TricityUIStyle::TricolorWhite)
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(STextBlock)
					.Text(FText::FromString(TEXT("/")))
					.Font(TricityUIStyle::MakeItalicFont(52))
					.ColorAndOpacity(TricityUIStyle::TricolorGreen)
				]
			]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.0f, 4.0f, 0.0f, 0.0f)
			[
				SNew(STextBlock)
				.Text(FText::FromString(TEXT("O P E N   W O R L D   P R O T O T Y P E")))
				.Font(TricityUIStyle::MakeBoldFont(13))
				.ColorAndOpacity(TricityUIStyle::ChandigarhGold)
			]
		]
		+ SOverlay::Slot()
		.HAlign(HAlign_Fill)
		.VAlign(VAlign_Bottom)
		.Padding(48.0f, 0.0f, 48.0f, 36.0f)
		[
			SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
			.BorderBackgroundColor(TricityUIStyle::ObsidianGlass)
			.Padding(FMargin(24.0f, 16.0f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
					[
						SNew(STextBlock)
						.Text(FText::FromString(FString::Printf(TEXT("LOADING %s  ·  %s"), *RegionName.ToUpper(), *StatusLine)))
						.Font(TricityUIStyle::MakeItalicFont(15))
						.ColorAndOpacity(TricityUIStyle::TextPrimary)
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(STextBlock)
						.Text(FText::FromString(TEXT("ALPHA 0.3E")))
						.Font(TricityUIStyle::MakeBoldFont(12))
						.ColorAndOpacity(TricityUIStyle::ChandigarhGold)
					]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 10.0f, 0.0f, 10.0f)
				[
					SNew(SBox).HeightOverride(8.0f)
					[
						SNew(SProgressBar)
						.FillColorAndOpacity(TricityUIStyle::ChandigarhGold)
					]
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(STextBlock)
					.Text(FText::FromString(FString::Printf(TEXT("(i) Tip: %s"), *TipText)))
					.Font(TricityUIStyle::MakeRegularFont(12))
					.ColorAndOpacity(TricityUIStyle::TextSecondary)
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
		WidgetToMount = BuildLoadingScreenSlateWidget(CurrentLoadingRegion, CurrentLoadingStatus);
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
	bSpawnBlockedUntilCollision = true;
	CurrentLoadingRegion = RegionDisplayName.IsEmpty() ? TEXT("Tricity World") : RegionDisplayName;
	CurrentLoadingStatus = FString::Printf(TEXT("Loading level %s..."), *FPaths::GetBaseFilename(TargetMapPath));

#if !UE_SERVER
	if (!IsRunningDedicatedServer() && IsMoviePlayerEnabled())
	{
		FLoadingScreenAttributes Attrs;
		Attrs.bAutoCompleteWhenLoadingCompletes = true;
		Attrs.MinimumLoadingScreenDisplayTime = 1.0f;
		Attrs.WidgetLoadingScreen = BuildLoadingScreenSlateWidget(CurrentLoadingRegion, CurrentLoadingStatus);
		GetMoviePlayer()->SetupLoadingScreen(Attrs);
	}
#endif

	SetLayerVisible(ETricityUILayer::LoadingScreen, true);
	if (UWorld* W = GetWorld())
	{
		UGameplayStatics::OpenLevel(W, FName(*TargetMapPath));
	}
}

void UTricityUIManagerSubsystem::NotifySpawnCollisionReady()
{
	bSpawnBlockedUntilCollision = false;
	SetLayerVisible(ETricityUILayer::LoadingScreen, false);
}

void UTricityUIManagerSubsystem::ShowNotificationBanner(const FString& Message, float DurationSec)
{
	ActiveNotificationText = Message;
	SetLayerVisible(ETricityUILayer::NotificationLayer, !Message.IsEmpty());
}
