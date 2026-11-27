// Copyright Epic Games, Inc. All Rights Reserved.

#include "AmityStartMenu.h"
#include "AmityGraphicsSettings.h"
#include "AmityMinimap.h"
#include "AmityPerfBenchmark.h"
#include "TricityEnvironmentSubsystem.h"
#include "TricityWeatherTypes.h"

#include "Async/Async.h"
#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Texture2D.h"
#include "Engine/GameInstance.h"
#include "TricityUIManagerSubsystem.h"
#include "Engine/World.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "ImageUtils.h"
#include "Input/Events.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Styling/CoreStyle.h"
#include "Styling/SlateTypes.h"
#include "TextureResource.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSeparator.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SViewport.h"
#include "Widgets/Text/STextBlock.h"

namespace AmityMenuStyle
{
	static constexpr int32 ViewportZOrder = 1000;
	static constexpr int32 LoadingZOrder = 1150;

	// Tricity Design System V1 Palette (Midnight Navy / Graphite / Warm Ivory / Sunset Amber / Muted Teal)
	// The palette is specified as sRGB hex. Slate colours are LINEAR, so the hex values must be converted
	// (entering sRGB numbers directly as FLinearColor washed every colour out: navy rendered as slate grey,
	// amber as pale cream - the "dull menu").
	static FLinearColor Srgb(uint8 R, uint8 G, uint8 B, float A = 1.0f)
	{
		FLinearColor C = FLinearColor::FromSRGBColor(FColor(R, G, B, 255));
		C.A = A;
		return C;
	}
	static const FLinearColor MidnightNavy = Srgb(0x10, 0x17, 0x22);            // #101722
	static const FLinearColor MidnightNavy92 = Srgb(0x10, 0x17, 0x22, 0.92f);
	static const FLinearColor MidnightNavy78 = Srgb(0x10, 0x17, 0x22, 0.78f);
	static const FLinearColor PauseBackdropTint = Srgb(0x0B, 0x11, 0x18, 0.66f);
	static const FLinearColor Graphite = Srgb(0x19, 0x1F, 0x29, 0.86f);         // #191F29 (dark glass)
	static const FLinearColor GraphiteSoft = Srgb(0x19, 0x1F, 0x29, 0.74f);
	static const FLinearColor SlateCard = Srgb(0x25, 0x2D, 0x3A, 0.86f);
	static const FLinearColor SubtleBorder = Srgb(0x52, 0x5E, 0x73, 0.55f);

	static const FLinearColor WarmIvory = Srgb(0xF2, 0xEB, 0xDD);               // #F2EBDD
	static const FLinearColor MutedIvory = Srgb(0xB8, 0xBE, 0xC8);
	static const FLinearColor SunsetAmber = Srgb(0xE9, 0xAD, 0x62);             // #E9AD62
	static const FLinearColor MutedTeal = Srgb(0x59, 0xB5, 0xAD);               // #59B5AD
	static const FLinearColor AlertRed = Srgb(0xDC, 0x59, 0x59);                // #DC5959
	static const FLinearColor StatusGreen = Srgb(0x62, 0xC2, 0x84);

	/** Clean flat architectural button style (eliminates default gray UE beveled box borders). */
	static const FButtonStyle& GetFlatButtonStyle()
	{
		static bool bInit = false;
		static FButtonStyle Style;
		if (!bInit)
		{
			bInit = true;
			const FSlateBrush* White = FCoreStyle::Get().GetBrush("WhiteBrush");
			Style.SetNormal(*White);
			Style.Normal.TintColor = FSlateColor(FLinearColor(1.0f, 1.0f, 1.0f, 1.0f));
			Style.SetHovered(*White);
			Style.Hovered.TintColor = FSlateColor(FLinearColor(1.22f, 1.22f, 1.24f, 1.0f));
			Style.SetPressed(*White);
			Style.Pressed.TintColor = FSlateColor(FLinearColor(0.84f, 0.84f, 0.86f, 1.0f));
			Style.SetDisabled(*White);
			Style.Disabled.TintColor = FSlateColor(FLinearColor(0.55f, 0.55f, 0.58f, 0.55f));
			Style.SetNormalPadding(FMargin(0.0f));
			Style.SetPressedPadding(FMargin(0.0f));
		}
		return Style;
	}

	static FString QualityLevelLabel(int32 Level)
	{
		switch (FMath::Clamp(Level, 0, 3))
		{
		case 0:  return TEXT("Low");
		case 1:  return TEXT("Medium");
		case 2:  return TEXT("High");
		default: return TEXT("Epic");
		}
	}

	static FString GIModeLabel(EAmityGIMode Mode)
	{
		switch (Mode)
		{
		case EAmityGIMode::Off:   return TEXT("Off (Fastest)");
		case EAmityGIMode::SSGI:  return TEXT("Screen Space GI");
		case EAmityGIMode::Lumen: return TEXT("Lumen GI (Heavy)");
		default:                  return TEXT("Off");
		}
	}

	static FString AAModeLabel(EAmityAAMode Mode)
	{
		switch (Mode)
		{
		case EAmityAAMode::None: return TEXT("Off");
		case EAmityAAMode::FXAA: return TEXT("FXAA (Fast)");
		case EAmityAAMode::TAA:  return TEXT("TAA (Balanced)");
		case EAmityAAMode::TSR:  return TEXT("TSR (Heavy)");
		default:                 return TEXT("TAA");
		}
	}

	static FString TexturePoolLabel(int32 Level)
	{
		switch (FMath::Clamp(Level, 0, 3))
		{
		case 0:  return TEXT("Low (1.5 GB Pool)");
		case 1:  return TEXT("Medium (2.5 GB Pool)");
		case 2:  return TEXT("High (3.5 GB Pool)");
		default: return TEXT("Epic (4.5 GB Pool)");
		}
	}

	static FString FpsCapLabel(int32 Cap)
	{
		return (Cap <= 0) ? TEXT("Uncapped") : FString::Printf(TEXT("%d FPS"), Cap);
	}

	static FString FriendlyRegionNameFromMap(const FString& MapName)
	{
		const FString Lower = MapName.ToLower();
		if (Lower.Contains(TEXT("tricity_master")))          return TEXT("TRICITY  ·  MOHALI SECTOR 82A");
		if (Lower.Contains(TEXT("sukhnalake_realism")))      return TEXT("TRICITY  ·  SUKHNA LAKE REALISM");
		if (Lower.Contains(TEXT("sukhnalake")))              return TEXT("TRICITY  ·  SUKHNA LAKE");
		if (Lower.Contains(TEXT("vehiclelab")))              return TEXT("TRICITY  ·  VEHICLE DRIVING LAB");
		if (Lower.Contains(TEXT("environmentlab")))          return TEXT("TRICITY  ·  WEATHER & LIGHTING LAB");
		if (Lower.Contains(TEXT("1stfloorclass")))           return TEXT("SECTOR 82A  ·  CAMPUS 1ST FLOOR");
		if (Lower.Contains(TEXT("gate1")))                   return TEXT("SECTOR 82A  ·  MAIN GATE");
		if (Lower.Contains(TEXT("hostle")) || Lower.Contains(TEXT("hostel"))) return TEXT("SECTOR 82A  ·  STUDENT HOSTEL");
		if (Lower.Contains(TEXT("lift")))                    return TEXT("SECTOR 82A  ·  ELEVATOR SHAFT");
		if (Lower.Contains(TEXT("sector82")))                return TEXT("TRICITY  ·  SECTOR 82A");
		return FString::Printf(TEXT("TRICITY  ·  %s"), *MapName.Replace(TEXT("_"), TEXT(" ")).ToUpper());
	}
}

// ============================================================================
// UAmitySessionState — Persistent Texture & Brush Cache (Survives OpenLevel)
// ============================================================================
void UAmitySessionState::Deinitialize()
{
	HeroSlots.Empty();
	RegionBrushes.Empty();
	LoadingBrushes.Empty();
	IconBrushes.Empty();
	LeftScrimBrush.Reset();
	BottomScrimBrush.Reset();
	CachedTextures.Empty();
	bMenuArtLoaded = false;
	Super::Deinitialize();
}

TSharedPtr<FSlateBrush> UAmitySessionState::LoadPngAsBrush(const FString& FullPath)
{
	if (!FPaths::FileExists(FullPath))
	{
		return nullptr;
	}

	UTexture2D* Tex = FImageUtils::ImportFileAsTexture2D(FullPath);
	if (Tex == nullptr)
	{
		return nullptr;
	}

	Tex->AddressX = TA_Clamp;
	Tex->AddressY = TA_Clamp;
	Tex->Filter = TF_Bilinear;
	Tex->UpdateResource();

	CachedTextures.Add(Tex);

	TSharedPtr<FSlateBrush> Brush = MakeShared<FSlateBrush>();
	Brush->SetResourceObject(Tex);
	Brush->ImageSize = FVector2D(static_cast<float>(Tex->GetSizeX()), static_cast<float>(Tex->GetSizeY()));
	Brush->DrawAs = ESlateBrushDrawType::Image;
	Brush->Tiling = ESlateBrushTileType::NoTile;
	return Brush;
}

void UAmitySessionState::BuildGradientScrimBrushes()
{
	// 1) Left-to-Right Cinematic Scrim (Midnight Navy opaque left -> smooth transparent right for GTA VI hero legibility)
	{
		constexpr int32 W = 256;
		constexpr int32 H = 8;
		if (UTexture2D* Tex = UTexture2D::CreateTransient(W, H, PF_B8G8R8A8))
		{
			Tex->SRGB = true;   // bytes below are sRGB navy; SRGB=false turned the veil slate grey
			Tex->AddressX = TA_Clamp;
			Tex->AddressY = TA_Clamp;
			Tex->Filter = TF_Bilinear;
			FTexture2DMipMap& Mip = Tex->GetPlatformData()->Mips[0];
			uint8* Data = static_cast<uint8*>(Mip.BulkData.Lock(LOCK_READ_WRITE));
			for (int32 y = 0; y < H; ++y)
			{
				for (int32 x = 0; x < W; ++x)
				{
					const float T = static_cast<float>(x) / static_cast<float>(W - 1);
					// Legibility scrim only behind the left text column; the right 45% of the artwork stays fully clear
					float AlphaF = 0.0f;
					if (T < 0.26f)
					{
						AlphaF = FMath::Lerp(0.70f, 0.52f, T / 0.26f);
					}
					else if (T < 0.55f)
					{
						const float U = (T - 0.26f) / 0.29f;
						AlphaF = FMath::Lerp(0.52f, 0.0f, FMath::SmoothStep(0.0f, 1.0f, U));
					}
					const int32 Idx = (y * W + x) * 4;
					Data[Idx + 0] = 30;  // B (#101722 -> 16,23,34)
					Data[Idx + 1] = 20;  // G
					Data[Idx + 2] = 14;  // R
					Data[Idx + 3] = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(AlphaF * 255.0f), 0, 255));
				}
			}
			Mip.BulkData.Unlock();
			Tex->UpdateResource();
			CachedTextures.Add(Tex);

			LeftScrimBrush = MakeShared<FSlateBrush>();
			LeftScrimBrush->SetResourceObject(Tex);
			LeftScrimBrush->ImageSize = FVector2D(W, H);
			LeftScrimBrush->DrawAs = ESlateBrushDrawType::Image;
		}
	}

	// 2) Bottom-to-Top Vignette Scrim (anchors bottom cards & prompt bar cleanly)
	{
		constexpr int32 W = 8;
		constexpr int32 H = 256;
		if (UTexture2D* Tex = UTexture2D::CreateTransient(W, H, PF_B8G8R8A8))
		{
			Tex->SRGB = true;
			Tex->AddressX = TA_Clamp;
			Tex->AddressY = TA_Clamp;
			Tex->Filter = TF_Bilinear;
			FTexture2DMipMap& Mip = Tex->GetPlatformData()->Mips[0];
			uint8* Data = static_cast<uint8*>(Mip.BulkData.Lock(LOCK_READ_WRITE));
			for (int32 y = 0; y < H; ++y)
			{
				const float T = static_cast<float>(y) / static_cast<float>(H - 1); // 0 = top, 1 = bottom
				float AlphaF = 0.0f;
				if (T < 0.10f)
				{
					// Light top header shadow (tab bar legibility)
					AlphaF = FMath::Lerp(0.48f, 0.0f, T / 0.10f);
				}
				else if (T > 0.66f)
				{
					const float U = (T - 0.66f) / 0.34f;
					AlphaF = FMath::Lerp(0.0f, 0.74f, FMath::SmoothStep(0.0f, 1.0f, U));
				}
				for (int32 x = 0; x < W; ++x)
				{
					const int32 Idx = (y * W + x) * 4;
					Data[Idx + 0] = 30;
					Data[Idx + 1] = 20;
					Data[Idx + 2] = 14;
					Data[Idx + 3] = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(AlphaF * 255.0f), 0, 255));
				}
			}
			Mip.BulkData.Unlock();
			Tex->UpdateResource();
			CachedTextures.Add(Tex);

			BottomScrimBrush = MakeShared<FSlateBrush>();
			BottomScrimBrush->SetResourceObject(Tex);
			BottomScrimBrush->ImageSize = FVector2D(W, H);
			BottomScrimBrush->DrawAs = ESlateBrushDrawType::Image;
		}
	}
}

void UAmitySessionState::EnsureMenuArtLoaded()
{
	if (bMenuArtLoaded)
	{
		return;
	}
	bMenuArtLoaded = true;

	BuildGradientScrimBrushes();

	const FString BaseDir = FPaths::Combine(FPaths::ProjectContentDir(), TEXT("Tricity_UT/UI/MenuV2"));

	// HD: the 1920x1080 production artworks (ProductionArt/Artworks); the 1376x768 MenuV2 copies are the fallback
	struct FHeroSpec { const TCHAR* File; const TCHAR* HdFile; const TCHAR* Title; const TCHAR* Sub; };
	static const FHeroSpec HeroSpecs[] =
	{
		{ TEXT("BG_B1_MohaliGoldenHour_native_1376x768.png"),    TEXT("T_ProdArt_01_sector82a_golden_hour_1080p.png"),     TEXT("MOHALI SECTOR 82A"),     TEXT("Golden Hour · Residential Streets & PGs") },
		{ TEXT("BG_B2_ChandigarhBoulevard_native_1376x768.png"), TEXT("T_ProdArt_04_chandigarh_boulevard_1080p.png"),      TEXT("CHANDIGARH BOULEVARD"),  TEXT("Planned Sector Grid · Tree-Lined Avenue") },
		{ TEXT("BG_B3_SukhnaLakeSunset_native_1376x768.png"),    TEXT("T_ProdArt_06_sukhna_sunset_1080p.png"),             TEXT("SUKHNA LAKE"),           TEXT("Sunset Promenade & Shivalik Foothills") },
		{ TEXT("BG_B4_UrbanNightDriving_native_1376x768.png"),   TEXT("T_ProdArt_08_night_driving_tricity_1080p.png"),     TEXT("TRICITY NIGHT DRIVE"),   TEXT("Wet Asphalt · Urban Sector Highway") },
		{ TEXT("BG_B5_PGRooftop_native_1376x768.png"),           TEXT("T_ProdArt_03_student_pg_rooftop_1080p.png"),        TEXT("SECTOR 82A ROOFTOPS"),   TEXT("Student Accommodation & Developing Skyline") },
		{ TEXT("BG_B6_MonsoonEnvironment_native_1376x768.png"),  TEXT("T_ProdArt_07_rainy_city_vehicle_1080p.png"),        TEXT("ACTIVE MONSOON"),        TEXT("Heavy Rain, Puddles & Headlight Reflections") },
		{ TEXT("BG_B7_ShivalikExploration_native_1376x768.png"), TEXT("T_ProdArt_09_shivalik_forest_1080p.png"),           TEXT("PANCHKULA FOOTHILLS"),   TEXT("Shivalik Ridge Roads & Open Exploration") },
		{ TEXT("BG_B8_HorrorMystery_native_1376x768.png"),       TEXT("T_ProdArt_10_fictional_horror_corridor_1080p.png"), TEXT("AFTER HOURS MYSTERY"),   TEXT("Foggy Backstreets & Unexplained Signals") },
	};
	const FString HdDir = FPaths::Combine(FPaths::ProjectContentDir(), TEXT("Tricity_UT/UI/ProductionArt/Artworks"));

	for (const FHeroSpec& Spec : HeroSpecs)
	{
		const FString HdPath = FPaths::Combine(HdDir, Spec.HdFile);
		const FString FullPath = FPaths::FileExists(HdPath) ? HdPath : FPaths::Combine(BaseDir, TEXT("Hero"), Spec.File);
		if (TSharedPtr<FSlateBrush> Brush = LoadPngAsBrush(FullPath))
		{
			FTricityHeroArtSlot Slot;
			Slot.SceneTitle = Spec.Title;
			Slot.SceneSubtitle = Spec.Sub;
			Slot.Brush = Brush;
			HeroSlots.Add(MoveTemp(Slot));
		}
	}

	static const TCHAR* RegionFiles[] =
	{
		TEXT("REG_01_MohaliSector82A_1280x720.png"),
		TEXT("REG_02_Chandigarh_1280x720.png"),
		TEXT("REG_03_SukhnaLake_1280x720.png"),
		TEXT("REG_04_PanchkulaFoothills_1280x720.png"),
		TEXT("REG_05_NightMystery_1280x720.png"),
	};
	for (const TCHAR* File : RegionFiles)
	{
		RegionBrushes.Add(LoadPngAsBrush(FPaths::Combine(BaseDir, TEXT("Regions"), File)));
	}

	static const TCHAR* LoadingFiles[] =
	{
		TEXT("LS_001_1280x720.png"),
		TEXT("LS_003_1280x720.png"),
		TEXT("LS_006_1280x720.png"),
		TEXT("LS_010_1280x720.png"),
		TEXT("LS_013_1280x720.png"),
		TEXT("LS_017_1280x720.png"),
		TEXT("LS_019_1280x720.png"),
		TEXT("LS_023_1280x720.png"),
	};
	for (const TCHAR* File : LoadingFiles)
	{
		if (TSharedPtr<FSlateBrush> Brush = LoadPngAsBrush(FPaths::Combine(BaseDir, TEXT("Loading"), File)))
		{
			LoadingBrushes.Add(Brush);
		}
	}

	struct FIconSpec { const TCHAR* Key; const TCHAR* File; };
	static const FIconSpec IconSpecs[] =
	{
		{ TEXT("Spinner"),  TEXT("Spinner_Loading_Ring.png") },
		{ TEXT("KeyESC"),   TEXT("IP_Key_ESC.png") },
		{ TEXT("KeyP"),     TEXT("IP_Key_P.png") },
		{ TEXT("KeyM"),     TEXT("IP_Key_M.png") },
		{ TEXT("KeyQ"),     TEXT("IP_Key_Q.png") },
		{ TEXT("KeyE"),     TEXT("IP_Key_E.png") },
		{ TEXT("PadLB"),    TEXT("IP_Pad_LB.png") },
		{ TEXT("PadRB"),    TEXT("IP_Pad_RB.png") },
		{ TEXT("PadA"),     TEXT("IP_Pad_A.png") },
		{ TEXT("PadB"),     TEXT("IP_Pad_B.png") },
		{ TEXT("MarkerCar"),TEXT("MM_15_Vehicle_Personal.png") },
		{ TEXT("MarkerLake"),TEXT("MM_31_Sukhna_Lake.png") },
	};
	for (const FIconSpec& Spec : IconSpecs)
	{
		if (TSharedPtr<FSlateBrush> Brush = LoadPngAsBrush(FPaths::Combine(BaseDir, TEXT("Icons"), Spec.File)))
		{
			IconBrushes.Add(Spec.Key, Brush);
		}
	}

	UE_LOG(LogTemp, Log, TEXT("[AmityStartMenu] MenuV2 Art Loaded: %d Hero, %d Regions, %d Loading, %d Icons"),
		HeroSlots.Num(), RegionBrushes.Num(), LoadingBrushes.Num(), IconBrushes.Num());
}

TSharedPtr<FSlateBrush> UAmitySessionState::GetRegionBrush(int32 Index) const
{
	return RegionBrushes.IsValidIndex(Index) ? RegionBrushes[Index] : nullptr;
}

TSharedPtr<FSlateBrush> UAmitySessionState::GetLoadingBrush(int32 Index) const
{
	if (LoadingBrushes.IsEmpty())
	{
		return HeroSlots.IsEmpty() ? nullptr : HeroSlots[0].Brush;
	}
	return LoadingBrushes[FMath::Abs(Index) % LoadingBrushes.Num()];
}

TSharedPtr<FSlateBrush> UAmitySessionState::GetIconBrush(const FString& Key) const
{
	if (const TSharedPtr<FSlateBrush>* Found = IconBrushes.Find(Key))
	{
		return *Found;
	}
	return nullptr;
}

// ============================================================================
// Global Slate Input Processor for Menu / Tab / Minimap / Perf HUD hotkeys
// ============================================================================
// Tricity multiplayer controller (TricityNetwork) owns M = full-screen map (TricityUI); the Amity radar must not swallow it there.
static bool AmityUsesTricityFullScreenMap(UWorld* World)
{
	const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	for (const UClass* C = PC ? PC->GetClass() : nullptr; C; C = C->GetSuperClass())
	{
		if (C->GetFName() == TEXT("TricityMultiplayerPlayerController"))
		{
			return true;
		}
	}
	return false;
}

class FAmityMenuInputProcessor : public IInputProcessor
{
public:
	explicit FAmityMenuInputProcessor(UAmityStartMenu* InOwner)
		: OwnerPtr(InOwner)
	{
	}

	virtual void Tick(const float DeltaTime, FSlateApplication& SlateApp, TSharedRef<ICursor> Cursor) override {}

	virtual bool HandleKeyDownEvent(FSlateApplication& SlateApp, const FKeyEvent& InKeyEvent) override
	{
		if (InKeyEvent.IsRepeat() || InKeyEvent.IsControlDown() || InKeyEvent.IsAltDown())
		{
			return false;
		}

		UAmityStartMenu* Owner = OwnerPtr.Get();
		if (Owner == nullptr)
		{
			return false;
		}

		UWorld* World = Owner->GetWorld();
		if (World == nullptr || !World->IsGameWorld() || GEngine == nullptr || GEngine->GameViewport == nullptr)
		{
			return false;
		}

		// Never intercept while user is typing in console or editable text boxes
		if (TSharedPtr<SWidget> Focused = SlateApp.GetKeyboardFocusedWidget())
		{
			const FName TypeName = Focused->GetType();
			if (TypeName == TEXT("SEditableText") || TypeName == TEXT("SMultiLineEditableText") || TypeName == TEXT("SEditableTextBox"))
			{
				return false;
			}
		}

		const FKey Key = InKeyEvent.GetKey();

		// Tricity full-screen map / inventory (TricityUI layers) on the Tricity multiplayer controller. Routed here, ahead of
		// Slate focus: once the map widget has focus, M / I / Esc would otherwise never reach the controller to close it again.
		if (!Owner->IsMenuOpen() && AmityUsesTricityFullScreenMap(World) && (Key == EKeys::M || Key == EKeys::I || Key == EKeys::Escape))
		{
			APlayerController* TPC = World->GetFirstPlayerController();
			UTricityUIManagerSubsystem* TUI = World->GetGameInstance() ? World->GetGameInstance()->GetSubsystem<UTricityUIManagerSubsystem>() : nullptr;
			if (TPC && TUI)
			{
				const bool bMapOpen = TUI->IsLayerVisible(ETricityUILayer::FullScreenMap);
				const bool bInvOpen = TUI->IsLayerVisible(ETricityUILayer::InventoryOverlay);
				if (Key == EKeys::Escape)
				{
					if (bMapOpen || bInvOpen)
					{
						TPC->ConsoleCommand(bMapOpen ? TEXT("TricityOpenUI Map") : TEXT("TricityOpenUI Inventory"));
						return true;
					}
				}
				else
				{
					TPC->ConsoleCommand(Key == EKeys::M ? TEXT("TricityOpenUI Map") : TEXT("TricityOpenUI Inventory"));
					return true;
				}
			}
		}

		// Menu toggle: P, Tab, F10, Gamepad Start, or Escape
		if (Key == EKeys::P || Key == EKeys::Tab || Key == EKeys::F10 || Key == EKeys::Gamepad_Special_Right ||
			(Key == EKeys::Escape && (!GIsEditor || Owner->IsMenuOpen())))
		{
			Owner->ToggleMenu();
			return true;
		}

		// Performance overlay toggle: F8 (works anytime)
		if (Key == EKeys::F8)
		{
			Owner->HandleHotkeyTogglePerfOverlay();
			return true;
		}

		// GTA V Tab Navigation while menu is open: Q / E or LB / RB, and Gamepad B to close
		if (Owner->IsMenuOpen())
		{
			if (Key == EKeys::Q || Key == EKeys::Gamepad_LeftShoulder)
			{
				Owner->CycleTab(-1);
				return true;
			}
			if (Key == EKeys::E || Key == EKeys::Gamepad_RightShoulder)
			{
				Owner->CycleTab(+1);
				return true;
			}
			if (Key == EKeys::Gamepad_FaceButton_Right)
			{
				Owner->HideMenu();
				return true;
			}
			return false;
		}

		// Minimap hotkeys when menu is closed
		if (Key == EKeys::M && !AmityUsesTricityFullScreenMap(World))
		{
			Owner->HandleHotkeyToggleMinimap();
			return true;
		}
		if (Key == EKeys::LeftBracket)
		{
			Owner->HandleHotkeyMinimapZoom(false);
			return true;
		}
		if (Key == EKeys::RightBracket)
		{
			Owner->HandleHotkeyMinimapZoom(true);
			return true;
		}

		return false;
	}

private:
	TWeakObjectPtr<UAmityStartMenu> OwnerPtr;
};

// ============================================================================
// UAmityStartMenu
// ============================================================================
UAmitySessionState* UAmityStartMenu::GetSessionState() const
{
	if (UWorld* World = GetWorld())
	{
		if (UGameInstance* GI = World->GetGameInstance())
		{
			return GI->GetSubsystem<UAmitySessionState>();
		}
	}
	return nullptr;
}

bool UAmityStartMenu::ShouldCreateSubsystem(UObject* Outer) const
{
	if (IsRunningDedicatedServer())
	{
		return false;
	}

	if (FParse::Param(FCommandLine::Get(), TEXT("NoAmityStartMenu")))
	{
		return false;
	}

	if (const UWorld* World = Cast<UWorld>(Outer))
	{
		return World->IsGameWorld() && World->GetNetMode() != NM_DedicatedServer;
	}

	return false;
}

void UAmityStartMenu::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);

	if (UAmitySessionState* Session = GetSessionState())
	{
		Session->EnsureMenuArtLoaded();
	}

	// Register global hotkey processor at highest priority (index 0)
	if (FSlateApplication::IsInitialized() && !InputProcessor.IsValid())
	{
		InputProcessor = MakeShared<FAmityMenuInputProcessor>(this);
		FSlateApplication::Get().RegisterInputPreProcessor(InputProcessor, 0);
	}

	// Register Amity.Menu console command as an extra guaranteed trigger
	if (MenuConsoleCmd == nullptr)
	{
		TWeakObjectPtr<UAmityStartMenu> WeakThis(this);
		MenuConsoleCmd = IConsoleManager::Get().RegisterConsoleCommand(
			TEXT("Amity.Menu"),
			TEXT("Toggle the Tricity GTA V/VI Open-World Menu"),
			FConsoleCommandDelegate::CreateLambda([WeakThis]()
			{
				if (UAmityStartMenu* Self = WeakThis.Get())
				{
					Self->ToggleMenu();
				}
			}),
			ECVF_Default);
	}

	if (UAmityPerfBenchmarkSubsystem* Bench = InWorld.GetSubsystem<UAmityPerfBenchmarkSubsystem>())
	{
		BenchmarkFinishedHandle = Bench->OnBenchmarkFinished.AddUObject(this, &UAmityStartMenu::OnBenchmarkFinishedCallback);
	}

	FString AutoBenchMode;
	const bool bCliBench = FParse::Value(FCommandLine::Get(), TEXT("AmityAutoBenchmark="), AutoBenchMode) && !AutoBenchMode.IsEmpty();
	const bool bIsMultiplayer = (InWorld.GetNetMode() != NM_Standalone);

	if (!bCliBench)
	{
		CreateHudCornerBar();
	}

	if (bCliBench || bIsMultiplayer)
	{
		UE_LOG(LogTemp, Log, TEXT("[AmityStartMenu] Ready (auto-popup skipped: CliBench=%d Multiplayer=%d). Press P / Tab / F10 / Esc for menu."),
			bCliBench ? 1 : 0, bIsMultiplayer ? 1 : 0);
		return;
	}

	// Only auto-show full-screen GTA VI launch presentation on first map load of the session
	if (UAmitySessionState* Session = GetSessionState())
	{
		if (Session->bStartMenuShown)
		{
			bIsLaunchPresentation = false;
			bShowArtworkBackdrop = false;
			UE_LOG(LogTemp, Log, TEXT("[AmityStartMenu] Session menu already shown once; press P / Tab / F10 / Esc anytime."));
			return;
		}
		Session->bStartMenuShown = true;
	}

	bIsLaunchPresentation = true;
	bShowArtworkBackdrop = true;
	ShowMenu(EAmityMenuTab::Play);
}

void UAmityStartMenu::Deinitialize()
{
	if (MenuConsoleCmd != nullptr)
	{
		IConsoleManager::Get().UnregisterConsoleObject(MenuConsoleCmd);
		MenuConsoleCmd = nullptr;
	}

	if (UWorld* World = GetWorld())
	{
		if (UAmityPerfBenchmarkSubsystem* Bench = World->GetSubsystem<UAmityPerfBenchmarkSubsystem>())
		{
			if (BenchmarkFinishedHandle.IsValid())
			{
				Bench->OnBenchmarkFinished.Remove(BenchmarkFinishedHandle);
				BenchmarkFinishedHandle.Reset();
			}
		}
	}

	if (InputProcessor.IsValid())
	{
		if (FSlateApplication::IsInitialized())
		{
			FSlateApplication::Get().UnregisterInputPreProcessor(InputProcessor);
		}
		InputProcessor.Reset();
	}

	HideMenu();
	DestroyLoadingOverlay();
	DestroyHudCornerBar();
	Super::Deinitialize();
}

TStatId UAmityStartMenu::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UAmityStartMenu, STATGROUP_Tickables);
}

void UAmityStartMenu::Tick(float DeltaTime)
{
	UWorld* World = GetWorld();
	if (World == nullptr || !World->IsGameWorld())
	{
		return;
	}

	// Smooth GTA VI full-bleed hero artwork crossfade (runs cleanly even while world is paused)
	if (IsMenuOpen() && bShowArtworkBackdrop)
	{
		if (UAmitySessionState* Session = GetSessionState())
		{
			const int32 HeroCount = Session->GetHeroArtSlots().Num();
			if (HeroCount > 1)
			{
				const float SafeDt = FMath::Clamp(DeltaTime, 0.0f, 0.05f);
				if (bHeroFading)
				{
					HeroFadeAlpha += SafeDt / 1.15f;
					if (HeroFadeAlpha >= 1.0f)
					{
						CurrentHeroIdx = NextHeroIdx;
						NextHeroIdx = (CurrentHeroIdx + 1) % HeroCount;
						HeroFadeAlpha = 0.0f;
						bHeroFading = false;
						HeroHoldElapsedSec = 0.0f;
					}
				}
				else
				{
					HeroHoldElapsedSec += SafeDt;
					if (HeroHoldElapsedSec >= 7.5f)
					{
						NextHeroIdx = (CurrentHeroIdx + 1) % HeroCount;
						HeroFadeAlpha = 0.0f;
						bHeroFading = true;
					}
				}
			}
		}
	}

	// Fallback PlayerController key polling (works even if EnhancedInput consumes focus)
	if (APlayerController* PC = World->GetFirstPlayerController())
	{
		if (IsMenuOpen() && !PC->bShowMouseCursor)
		{
			FInputModeGameAndUI InputMode;
			InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
			InputMode.SetHideCursorDuringCapture(false);
			PC->SetInputMode(InputMode);
			PC->SetShowMouseCursor(true);
		}

		if (PC->WasInputKeyJustPressed(EKeys::P) ||
			PC->WasInputKeyJustPressed(EKeys::Tab) ||
			PC->WasInputKeyJustPressed(EKeys::F10) ||
			PC->WasInputKeyJustPressed(EKeys::Gamepad_Special_Right) ||
			((!GIsEditor || IsMenuOpen()) && PC->WasInputKeyJustPressed(EKeys::Escape)))
		{
			ToggleMenu();
			return;
		}

		if (PC->WasInputKeyJustPressed(EKeys::F8))
		{
			HandleHotkeyTogglePerfOverlay();
			return;
		}

		if (!IsMenuOpen())
		{
			if (PC->WasInputKeyJustPressed(EKeys::M) && !AmityUsesTricityFullScreenMap(World))
			{
				HandleHotkeyToggleMinimap();
			}
			else if (PC->WasInputKeyJustPressed(EKeys::LeftBracket))
			{
				HandleHotkeyMinimapZoom(false);
			}
			else if (PC->WasInputKeyJustPressed(EKeys::RightBracket))
			{
				HandleHotkeyMinimapZoom(true);
			}
		}
	}
}

void UAmityStartMenu::CycleTab(int32 Direction)
{
	static const EAmityMenuTab Order[] = {
		EAmityMenuTab::Play,
		EAmityMenuTab::Maps,
		EAmityMenuTab::Weather,
		EAmityMenuTab::Graphics,
		EAmityMenuTab::Benchmark
	};
	constexpr int32 Count = UE_ARRAY_COUNT(Order);
	int32 Cur = 0;
	for (int32 i = 0; i < Count; ++i)
	{
		if (Order[i] == ActiveTab) { Cur = i; break; }
	}
	SelectTab(Order[(Cur + Direction + Count) % Count]);
}

void UAmityStartMenu::CycleHeroSlide(int32 Direction)
{
	if (UAmitySessionState* Session = GetSessionState())
	{
		const int32 HeroCount = Session->GetHeroArtSlots().Num();
		if (HeroCount > 1)
		{
			CurrentHeroIdx = (CurrentHeroIdx + Direction + HeroCount) % HeroCount;
			NextHeroIdx = (CurrentHeroIdx + 1) % HeroCount;
			HeroFadeAlpha = 0.0f;
			bHeroFading = false;
			HeroHoldElapsedSec = 0.0f;
		}
	}
}

void UAmityStartMenu::CreateHudCornerBar()
{
	if (HudCornerBarWidget.IsValid() || GEngine == nullptr || GEngine->GameViewport == nullptr)
	{
		return;
	}

	const FSlateFontInfo PillFont = FCoreStyle::GetDefaultFontStyle("Bold", 9);

	HudCornerBarWidget =
		SNew(SOverlay)
		.Visibility(EVisibility::SelfHitTestInvisible)
		+ SOverlay::Slot()
		.HAlign(HAlign_Left)
		.VAlign(VAlign_Top)
		.Padding(FMargin(18.0f, 16.0f, 0.0f, 0.0f))
		[
			SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
			.BorderBackgroundColor(FLinearColor(0.063f, 0.090f, 0.133f, 0.78f))
			.Padding(FMargin(0.0f))
			[
				SNew(SHorizontalBox)

				// Crisp 3px Sunset Amber accent edge
				+ SHorizontalBox::Slot()
				.AutoWidth()
				[
					SNew(SBox)
					.WidthOverride(3.0f)
					[
						SNew(SBorder)
						.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
						.BorderBackgroundColor(AmityMenuStyle::SunsetAmber)
					]
				]

				+ SHorizontalBox::Slot()
				.AutoWidth()
				.Padding(FMargin(6.0f, 4.0f))
				[
					SNew(SHorizontalBox)

					+ SHorizontalBox::Slot()
					.AutoWidth()
					.Padding(0.0f, 0.0f, 6.0f, 0.0f)
					[
						SNew(SButton)
						.ButtonStyle(&AmityMenuStyle::GetFlatButtonStyle())
						.ButtonColorAndOpacity(FLinearColor(0.14f, 0.18f, 0.24f, 0.90f))
						.ContentPadding(FMargin(10.0f, 4.0f))
						.OnClicked_Lambda([WeakThis = TWeakObjectPtr<UAmityStartMenu>(this)]()
						{
							if (UAmityStartMenu* Self = WeakThis.Get()) { Self->ShowMenu(EAmityMenuTab::Play); }
							return FReply::Handled();
						})
						[
							SNew(STextBlock)
							.Font(PillFont)
							.ColorAndOpacity(FSlateColor(AmityMenuStyle::WarmIvory))
							.Text(FText::FromString(TEXT("MENU  [ESC / P]")))
						]
					]

					+ SHorizontalBox::Slot()
					.AutoWidth()
					.Padding(0.0f, 0.0f, 6.0f, 0.0f)
					[
						SNew(SButton)
						.ButtonStyle(&AmityMenuStyle::GetFlatButtonStyle())
						.ButtonColorAndOpacity(FLinearColor(0.10f, 0.13f, 0.18f, 0.85f))
						.ContentPadding(FMargin(9.0f, 4.0f))
						.OnClicked_Lambda([WeakThis = TWeakObjectPtr<UAmityStartMenu>(this)]()
						{
							if (UAmityStartMenu* Self = WeakThis.Get()) { Self->HandleHotkeyToggleMinimap(); }
							return FReply::Handled();
						})
						[
							SNew(STextBlock)
							.Font(PillFont)
							.ColorAndOpacity(FSlateColor(AmityMenuStyle::MutedIvory))
							.Text(FText::FromString(TEXT("MAP [M]")))
						]
					]

					+ SHorizontalBox::Slot()
					.AutoWidth()
					[
						SNew(SButton)
						.ButtonStyle(&AmityMenuStyle::GetFlatButtonStyle())
						.ButtonColorAndOpacity(FLinearColor(0.10f, 0.13f, 0.18f, 0.85f))
						.ContentPadding(FMargin(9.0f, 4.0f))
						.OnClicked_Lambda([WeakThis = TWeakObjectPtr<UAmityStartMenu>(this)]()
						{
							if (UAmityStartMenu* Self = WeakThis.Get()) { Self->HandleHotkeyTogglePerfOverlay(); }
							return FReply::Handled();
						})
						[
							SNew(STextBlock)
							.Font(PillFont)
							.ColorAndOpacity(FSlateColor(AmityMenuStyle::MutedIvory))
							.Text(FText::FromString(TEXT("PERF [F8]")))
						]
					]
				]
			]
		];

	GEngine->GameViewport->AddViewportWidgetContent(HudCornerBarWidget.ToSharedRef(), 460);
}

void UAmityStartMenu::DestroyHudCornerBar()
{
	if (HudCornerBarWidget.IsValid())
	{
		if (GEngine != nullptr && GEngine->GameViewport != nullptr)
		{
			GEngine->GameViewport->RemoveViewportWidgetContent(HudCornerBarWidget.ToSharedRef());
		}
		HudCornerBarWidget.Reset();
	}
}

void UAmityStartMenu::ShowLoadingOverlay(const FString& DisplayName, const FString& PackagePath)
{
	if (GEngine == nullptr || GEngine->GameViewport == nullptr)
	{
		return;
	}

	DestroyLoadingOverlay();

	UAmitySessionState* Session = GetSessionState();
	if (Session)
	{
		Session->EnsureMenuArtLoaded();
	}

	const uint32 HashIdx = GetTypeHash(PackagePath);
	TSharedPtr<FSlateBrush> ArtBrush = Session ? Session->GetLoadingBrush(static_cast<int32>(HashIdx % 8)) : nullptr;
	TSharedPtr<FSlateBrush> ScrimBrush = Session ? Session->GetBottomScrimBrush() : nullptr;
	TSharedPtr<FSlateBrush> SpinnerBrush = Session ? Session->GetIconBrush(TEXT("Spinner")) : nullptr;

	static const TCHAR* LoadingTips[] =
	{
		TEXT("Press [P], [Tab], or [Esc] anytime to open the GTA V-style Pause Menu, switch regions, or tune weather & graphics."),
		TEXT("Press [M] to toggle the bottom Tricity Minimap and [ / ] to adjust zoom radius while driving."),
		TEXT("In Tricity Environment Lab, switch seamlessly across all 6 Chandigarh / Mohali climate presets in the WEATHER tab."),
		TEXT("Use Medium graphics preset for locked 60 FPS open-world driving; enable Lumen GI in High for dynamic bounce lighting."),
	};
	const FString TipText = LoadingTips[HashIdx % UE_ARRAY_COUNT(LoadingTips)];

	LoadingOverlayWidget =
		SNew(SOverlay)

		// Full-bleed text-free loading artwork
		+ SOverlay::Slot()
		.HAlign(HAlign_Fill)
		.VAlign(VAlign_Fill)
		[
			SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
			.BorderBackgroundColor(AmityMenuStyle::MidnightNavy)
			.Padding(0.0f)
			[
				ArtBrush.IsValid()
				? StaticCastSharedRef<SWidget>(
					SNew(SScaleBox)
					.Stretch(EStretch::ScaleToFill)
					[
						SNew(SImage)
						.Image(ArtBrush.Get())
					])
				: SNullWidget::NullWidget
			]
		]

		// Smooth dark bottom scrim
		+ SOverlay::Slot()
		.HAlign(HAlign_Fill)
		.VAlign(VAlign_Fill)
		[
			ScrimBrush.IsValid()
			? StaticCastSharedRef<SWidget>(SNew(SImage).Image(ScrimBrush.Get()))
			: SNullWidget::NullWidget
		]

		// Bottom GTA VI Loading Status Strip
		+ SOverlay::Slot()
		.HAlign(HAlign_Fill)
		.VAlign(VAlign_Bottom)
		.Padding(FMargin(56.0f, 0.0f, 56.0f, 44.0f))
		[
			SNew(SVerticalBox)

			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(SHorizontalBox)

				+ SHorizontalBox::Slot()
				.FillWidth(1.0f)
				.VAlign(VAlign_Bottom)
				[
					SNew(SVerticalBox)

					+ SVerticalBox::Slot()
					.AutoHeight()
					[
						SNew(STextBlock)
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 10))
						.ColorAndOpacity(FSlateColor(AmityMenuStyle::SunsetAmber))
						.Text(FText::FromString(TEXT("ENTERING REGION")))
					]

					+ SVerticalBox::Slot()
					.AutoHeight()
					.Padding(0.0f, 4.0f, 0.0f, 6.0f)
					[
						SNew(STextBlock)
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 26))
						.ColorAndOpacity(FSlateColor(AmityMenuStyle::WarmIvory))
						.Text(FText::FromString(DisplayName.ToUpper()))
					]

					+ SVerticalBox::Slot()
					.AutoHeight()
					[
						SNew(STextBlock)
						.Font(FCoreStyle::GetDefaultFontStyle("Regular", 11))
						.ColorAndOpacity(FSlateColor(AmityMenuStyle::MutedIvory))
						.Text(FText::FromString(TipText))
					]
				]

				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Bottom)
				.Padding(24.0f, 0.0f, 0.0f, 4.0f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					.Padding(0.0f, 0.0f, 12.0f, 0.0f)
					[
						SpinnerBrush.IsValid()
						? StaticCastSharedRef<SWidget>(
							SNew(SBox)
							.WidthOverride(30.0f)
							.HeightOverride(30.0f)
							[
								SNew(SImage).Image(SpinnerBrush.Get())
							])
						: SNullWidget::NullWidget
					]
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					[
						SNew(STextBlock)
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 12))
						.ColorAndOpacity(FSlateColor(AmityMenuStyle::WarmIvory))
						.Text(FText::FromString(TEXT("LOADING WORLD...")))
					]
				]
			]

			// Crisp Sunset Amber loading accent rail
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.0f, 16.0f, 0.0f, 0.0f)
			[
				SNew(SBox)
				.HeightOverride(4.0f)
				[
					SNew(SBorder)
					.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
					.BorderBackgroundColor(FLinearColor(0.18f, 0.22f, 0.29f, 0.85f))
					.Padding(0.0f)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot()
						.FillWidth(0.38f)
						[
							SNew(SBorder)
							.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
							.BorderBackgroundColor(AmityMenuStyle::SunsetAmber)
						]
						+ SHorizontalBox::Slot()
						.FillWidth(0.62f)
						[
							SNullWidget::NullWidget
						]
					]
				]
			]
		];

	GEngine->GameViewport->AddViewportWidgetContent(LoadingOverlayWidget.ToSharedRef(), AmityMenuStyle::LoadingZOrder);
}

void UAmityStartMenu::DestroyLoadingOverlay()
{
	if (LoadingOverlayWidget.IsValid())
	{
		if (GEngine != nullptr && GEngine->GameViewport != nullptr)
		{
			GEngine->GameViewport->RemoveViewportWidgetContent(LoadingOverlayWidget.ToSharedRef());
		}
		LoadingOverlayWidget.Reset();
	}
}

void UAmityStartMenu::ShowMenu(EAmityMenuTab InitialTab)
{
	if (GEngine == nullptr || GEngine->GameViewport == nullptr)
	{
		return;
	}

	if (UAmitySessionState* Session = GetSessionState())
	{
		Session->EnsureMenuArtLoaded();
	}

	ActiveTab = InitialTab;

	if (UWorld* World = GetWorld())
	{
		if (UGameInstance* GI = World->GetGameInstance())
		{
			if (const UAmityGraphicsSettingsSubsystem* Gfx = GI->GetSubsystem<UAmityGraphicsSettingsSubsystem>())
			{
				WorkingConfig = Gfx->GetConfig();
			}
		}
	}

	if (!MenuWidget.IsValid())
	{
		SAssignNew(PanelContentHost, SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush("NoBrush"))
			.Padding(FMargin(0.0f));

		// Full-bleed edge-to-edge GTA V / GTA VI viewport container
		MenuWidget =
			SNew(SOverlay)

			+ SOverlay::Slot()
			.HAlign(HAlign_Fill)
			.VAlign(VAlign_Fill)
			[
				BuildBackdropLayer()
			]

			+ SOverlay::Slot()
			.HAlign(HAlign_Fill)
			.VAlign(VAlign_Fill)
			[
				PanelContentHost.ToSharedRef()
			];

		GEngine->GameViewport->AddViewportWidgetContent(MenuWidget.ToSharedRef(), AmityMenuStyle::ViewportZOrder);
		if (HudCornerBarWidget.IsValid())
		{
			HudCornerBarWidget->SetVisibility(EVisibility::Collapsed);
		}
		if (UWorld* W = GetWorld())
		{
			if (UAmityPerfBenchmarkSubsystem* Bench = W->GetSubsystem<UAmityPerfBenchmarkSubsystem>())
			{
				if (Bench->IsPerfOverlayVisible())
				{
					Bench->SetPerfOverlayVisible(false);   // runtime only; the saved F8 preference is untouched
					bPerfOverlayHiddenByMenu = true;
				}
			}
			if (UGameInstance* GI = W->GetGameInstance())
			{
				if (UTricityUIManagerSubsystem* UI = GI->GetSubsystem<UTricityUIManagerSubsystem>())
				{
					const ETricityUILayer Layers[] = { ETricityUILayer::GameplayHUD, ETricityUILayer::VehicleHUD };
					for (int32 i = 0; i < 2; ++i)
					{
						if (UI->IsLayerVisible(Layers[i]))
						{
							UI->SetLayerVisible(Layers[i], false);
							TricityLayersHiddenByMenu |= (1 << i);
						}
					}
				}
			}
		}

		if (UWorld* World = GetWorld())
		{
			if (World->GetNetMode() == NM_Standalone)
			{
				UGameplayStatics::SetGamePaused(World, true);
			}

			if (APlayerController* PC = World->GetFirstPlayerController())
			{
				FInputModeGameAndUI InputMode;
				InputMode.SetWidgetToFocus(MenuWidget);
				InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
				InputMode.SetHideCursorDuringCapture(false);
				PC->SetInputMode(InputMode);
				PC->SetShowMouseCursor(true);
			}
		}

		UE_LOG(LogTemp, Log, TEXT("[AmityStartMenu] GTA V/VI Menu opened (Tab=%d, ArtworkBackdrop=%d)"),
			static_cast<int32>(ActiveTab), bShowArtworkBackdrop ? 1 : 0);
	}

	RebuildMenuContent();
}

void UAmityStartMenu::HideMenu()
{
	if (!MenuWidget.IsValid())
	{
		return;
	}

	if (GEngine != nullptr && GEngine->GameViewport != nullptr)
	{
		GEngine->GameViewport->RemoveViewportWidgetContent(MenuWidget.ToSharedRef());
	}

	MenuWidget.Reset();
	PanelContentHost.Reset();

	// After leaving initial launch presentation once, subsequent P/Esc opens sleek translucent in-game Pause mode
	bIsLaunchPresentation = false;
	bShowArtworkBackdrop = false;

	if (HudCornerBarWidget.IsValid())
	{
		HudCornerBarWidget->SetVisibility(EVisibility::SelfHitTestInvisible);
	}
	if (bPerfOverlayHiddenByMenu)
	{
		bPerfOverlayHiddenByMenu = false;
		if (UWorld* W = GetWorld())
		{
			if (UAmityPerfBenchmarkSubsystem* Bench = W->GetSubsystem<UAmityPerfBenchmarkSubsystem>())
			{
				Bench->SetPerfOverlayVisible(true);
			}
		}
	}
	if (TricityLayersHiddenByMenu != 0)
	{
		if (UWorld* W = GetWorld())
		{
			if (UGameInstance* GI = W->GetGameInstance())
			{
				if (UTricityUIManagerSubsystem* UI = GI->GetSubsystem<UTricityUIManagerSubsystem>())
				{
					if (TricityLayersHiddenByMenu & 1) { UI->SetLayerVisible(ETricityUILayer::GameplayHUD, true); }
					if (TricityLayersHiddenByMenu & 2) { UI->SetLayerVisible(ETricityUILayer::VehicleHUD, true); }   // its own guard still applies
				}
			}
		}
		TricityLayersHiddenByMenu = 0;
	}

	if (UWorld* World = GetWorld())
	{
		if (World->GetNetMode() == NM_Standalone)
		{
			UGameplayStatics::SetGamePaused(World, false);
		}

		if (APlayerController* PC = World->GetFirstPlayerController())
		{
			PC->SetInputMode(FInputModeGameOnly());
			PC->SetShowMouseCursor(false);
		}
	}

	UE_LOG(LogTemp, Log, TEXT("[AmityStartMenu] Menu closed"));
}

void UAmityStartMenu::ToggleMenu()
{
	const double Now = FPlatformTime::Seconds();
	if ((Now - LastMenuToggleWallSec) < 0.20)
	{
		return;
	}
	LastMenuToggleWallSec = Now;

	if (IsMenuOpen())
	{
		HideMenu();
	}
	else
	{
		ShowMenu(ActiveTab);
	}
}

void UAmityStartMenu::HandleHotkeyToggleMinimap()
{
	const double Now = FPlatformTime::Seconds();
	if ((Now - LastHudToggleWallSec) < 0.15) { return; }
	LastHudToggleWallSec = Now;

	if (UWorld* World = GetWorld())
	{
		if (UAmityMinimapSubsystem* Minimap = World->GetSubsystem<UAmityMinimapSubsystem>())
		{
			Minimap->ToggleMinimap();
		}
	}
}

void UAmityStartMenu::HandleHotkeyTogglePerfOverlay()
{
	const double Now = FPlatformTime::Seconds();
	if ((Now - LastHudToggleWallSec) < 0.15) { return; }
	LastHudToggleWallSec = Now;

	if (UWorld* World = GetWorld())
	{
		if (UAmityPerfBenchmarkSubsystem* Bench = World->GetSubsystem<UAmityPerfBenchmarkSubsystem>())
		{
			Bench->TogglePerfOverlay();
		}
	}
}

void UAmityStartMenu::HandleHotkeyMinimapZoom(bool bZoomIn)
{
	const double Now = FPlatformTime::Seconds();
	if ((Now - LastHudToggleWallSec) < 0.15) { return; }
	LastHudToggleWallSec = Now;

	if (UWorld* World = GetWorld())
	{
		if (UAmityMinimapSubsystem* Minimap = World->GetSubsystem<UAmityMinimapSubsystem>())
		{
			if (bZoomIn) { Minimap->ZoomIn(); } else { Minimap->ZoomOut(); }
		}
	}
}

void UAmityStartMenu::SelectTab(EAmityMenuTab NewTab)
{
	ActiveTab = NewTab;
	RequestRebuildMenu();
}

void UAmityStartMenu::ApplyPresetFromMenu(EAmityGraphicsPreset Preset)
{
	if (UWorld* World = GetWorld())
	{
		if (UGameInstance* GI = World->GetGameInstance())
		{
			if (UAmityGraphicsSettingsSubsystem* Gfx = GI->GetSubsystem<UAmityGraphicsSettingsSubsystem>())
			{
				Gfx->ApplyPreset(Preset, true);
				WorkingConfig = Gfx->GetConfig();
				StatusBannerMessage = FString::Printf(
					TEXT("Applied & saved '%s' preset (Res %d%%, GI: %s, VSM: %s, Pool: %s)."),
					*UAmityGraphicsSettingsSubsystem::GetPresetDisplayName(Preset),
					WorkingConfig.ResolutionScalePct,
					*AmityMenuStyle::GIModeLabel(WorkingConfig.GIMode),
					WorkingConfig.bVirtualShadowMaps ? TEXT("On") : TEXT("Off"),
					*AmityMenuStyle::TexturePoolLabel(WorkingConfig.TextureQuality));
				RequestRebuildMenu();
			}
		}
	}
}

void UAmityStartMenu::ApplyWorkingConfig(bool bSaveToDisk, const FString& FeedbackMsg)
{
	WorkingConfig.Preset = EAmityGraphicsPreset::Custom;
	if (UWorld* World = GetWorld())
	{
		if (UGameInstance* GI = World->GetGameInstance())
		{
			if (UAmityGraphicsSettingsSubsystem* Gfx = GI->GetSubsystem<UAmityGraphicsSettingsSubsystem>())
			{
				Gfx->ApplyConfig(WorkingConfig, bSaveToDisk);
				WorkingConfig = Gfx->GetConfig();
			}
		}
	}
	StatusBannerMessage = FeedbackMsg;
	RequestRebuildMenu();
}

void UAmityStartMenu::OnBenchmarkFinishedCallback(const FAmityBenchmarkReport& Report)
{
	StatusBannerMessage = FString::Printf(
		TEXT("Benchmark finished (%d presets). Recommended for your GPU: %s."),
		Report.Results.Num(),
		*UAmityGraphicsSettingsSubsystem::GetPresetDisplayName(Report.RecommendedPreset));

	if (bReopenMenuAfterBenchmark)
	{
		bReopenMenuAfterBenchmark = false;
		ShowMenu(EAmityMenuTab::Benchmark);
	}
	else if (IsMenuOpen() && ActiveTab == EAmityMenuTab::Benchmark)
	{
		RequestRebuildMenu();
	}
}

FString UAmityStartMenu::ResolveFirstExistingMap(const TArray<FString>& Candidates) const
{
	for (const FString& Path : Candidates)
	{
		FString PkgOnly = Path, UrlOptions;
		Path.Split(TEXT("?"), &PkgOnly, &UrlOptions);
		if (FPackageName::DoesPackageExist(PkgOnly))
		{
			return Path;
		}
	}
	return FString();
}

void UAmityStartMenu::RefreshAvailableMaps()
{
	DiscoveredMaps.Reset();
	TSet<FString> SeenPaths;

	auto AddEntryIfExists = [&](const TCHAR* Name, const TCHAR* Path, const TCHAR* Category, bool bFeatured)
	{
		const FString PkgPath(Path);
		const FString Lower = PkgPath.ToLower();
		FString PkgOnly = PkgPath, UrlOptions;
		PkgPath.Split(TEXT("?"), &PkgOnly, &UrlOptions);
		if (SeenPaths.Contains(Lower) || !FPackageName::DoesPackageExist(PkgOnly))
		{
			return;
		}
		SeenPaths.Add(Lower);
		FAmityMapEntry Entry;
		Entry.DisplayName = Name;
		Entry.PackagePath = PkgPath;
		Entry.Category = Category;
		Entry.bIsFeatured = bFeatured;
		DiscoveredMaps.Add(MoveTemp(Entry));
	};

	// Curated top maps (Tricity Open World + Weather Lab + Driving Lab + Campus & Horror)
	AddEntryIfExists(TEXT("Tricity Free Roam (Arcade) — Start Amity 82A"), TEXT("/Game/Tricity_UT/Gameplay/LV_Tricity_FreeRoam_Arcade?M35Start=Amity82A"), TEXT("TRICITY"), true);
	AddEntryIfExists(TEXT("Tricity Free Roam (Arcade) — Start Sukhna Lake"), TEXT("/Game/Tricity_UT/Gameplay/LV_Tricity_FreeRoam_Arcade?M35Start=SukhnaLake"), TEXT("TRICITY"), true);
	AddEntryIfExists(TEXT("M35 Drive — Amity 82A to Sukhna Lake"), TEXT("/Game/Tricity_UT/Gameplay/LV_Tricity_M35_Playable?M35Start=Amity82A"), TEXT("TRICITY"), true);
	AddEntryIfExists(TEXT("M35 Drive — Sukhna Lake to Amity 82A"), TEXT("/Game/Tricity_UT/Gameplay/LV_Tricity_M35_Playable?M35Start=SukhnaLake"), TEXT("TRICITY"), true);
	AddEntryIfExists(TEXT("Tricity Master World (Sector 82A · Mohali)"), TEXT("/Game/Tricity_UT/MasterWorld/Tricity_Master"), TEXT("TRICITY"), true);
	AddEntryIfExists(TEXT("Tricity Environment & Weather Lab (6 Climates)"), TEXT("/Game/Tricity_UT/Simulation/Tricity_EnvironmentLab"), TEXT("TRICITY"), true);
	AddEntryIfExists(TEXT("Sukhna Lake — Level 2 Realism Pilot (Chandigarh)"), TEXT("/Game/Tricity_UT/Simulation/Tricity_SukhnaLake_Realism"), TEXT("TRICITY"), true);
	AddEntryIfExists(TEXT("Sukhna Lake — Stabilized (Chandigarh)"), TEXT("/Game/Tricity_UT/Simulation/Tricity_SukhnaLake_Stab"), TEXT("TRICITY"), true);
	AddEntryIfExists(TEXT("Tricity Vehicle Lab (Driving Test)"), TEXT("/Game/Tricity_UT/Simulation/Tricity_VehicleLab"), TEXT("TRICITY"), true);
	AddEntryIfExists(TEXT("Sukhna Lake — Legacy Baseline"), TEXT("/Game/Tricity_UT/Simulation/Tricity_SukhnaLake"), TEXT("LEGACY"), false);
	AddEntryIfExists(TEXT("Amity Gate 1 (Ground Floor)"), TEXT("/Game/newmaps/gfloor/GATE1"), TEXT("CAMPUS"), true);
	AddEntryIfExists(TEXT("1st Floor Classrooms (Horror Start)"), TEXT("/Game/newmaps/1stfloorclass"), TEXT("HORROR"), true);
	AddEntryIfExists(TEXT("Amity Lift Shaft & Floors"), TEXT("/Game/newmaps/LIFT"), TEXT("HORROR"), true);
	AddEntryIfExists(TEXT("Hostel Floors"), TEXT("/Game/newmaps/hostlefloors"), TEXT("HORROR"), true);
	AddEntryIfExists(TEXT("Horror Block — Ground Floor"), TEXT("/Game/newmaps/HorrorBlock_GroundFloor"), TEXT("HORROR"), true);
	AddEntryIfExists(TEXT("Ground Floor Interior"), TEXT("/Game/newmaps/gfloor/gfloorinterior1"), TEXT("CAMPUS"), true);
	AddEntryIfExists(TEXT("Ground Floor — Part 1"), TEXT("/Game/newmaps/gfloor/part1"), TEXT("CAMPUS"), true);
	AddEntryIfExists(TEXT("Ground Floor — Part 2"), TEXT("/Game/newmaps/gfloor/part2"), TEXT("CAMPUS"), true);
	AddEntryIfExists(TEXT("Basement Level 2"), TEXT("/Game/newmaps/basement2"), TEXT("HORROR"), true);
	AddEntryIfExists(TEXT("Basement Combat Arena"), TEXT("/Game/newmaps/basementfight"), TEXT("HORROR"), true);
	AddEntryIfExists(TEXT("Combat Level 1"), TEXT("/Game/newmaps/combact"), TEXT("HORROR"), true);
	AddEntryIfExists(TEXT("Combat Level 2"), TEXT("/Game/newmaps/combat2"), TEXT("HORROR"), true);
	AddEntryIfExists(TEXT("Residential Block 1"), TEXT("/Game/newmaps/residiencialblock/rb1"), TEXT("CAMPUS"), true);
	AddEntryIfExists(TEXT("Residential House"), TEXT("/Game/newmaps/residiencialblock/house"), TEXT("CAMPUS"), true);
	AddEntryIfExists(TEXT("Hotel Interior"), TEXT("/Game/newmaps/hotelinterior"), TEXT("HORROR"), true);
	AddEntryIfExists(TEXT("Lounge"), TEXT("/Game/newmaps/launge"), TEXT("CAMPUS"), true);
	AddEntryIfExists(TEXT("Amity Horror 1 (Campus Exterior)"), TEXT("/Game/amityhorror1"), TEXT("CAMPUS"), true);
	AddEntryIfExists(TEXT("Hostel Exterior"), TEXT("/Game/hostel"), TEXT("CAMPUS"), true);
	AddEntryIfExists(TEXT("Forest Hotel"), TEXT("/Game/forest_hotel"), TEXT("HORROR"), true);
	AddEntryIfExists(TEXT("Sector 82 Roads (Legacy)"), TEXT("/Game/newmaps/82roads"), TEXT("LEGACY"), true);
	AddEntryIfExists(TEXT("Sector 82 Main (Legacy)"), TEXT("/Game/newmaps/maiin_sector82"), TEXT("LEGACY"), true);
	AddEntryIfExists(TEXT("Sector 82 (Legacy)"), TEXT("/Game/newmaps/SECTOR82"), TEXT("LEGACY"), true);

	const FString ContentDir = FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir());
	TArray<FString> FoundFiles;
	IFileManager::Get().FindFilesRecursive(FoundFiles, *ContentDir, TEXT("*.umap"), true, false);
	FoundFiles.Sort();

	for (const FString& FullPath : FoundFiles)
	{
		FString NormPath = FullPath;
		FPaths::NormalizeFilename(NormPath);

		if (NormPath.Contains(TEXT("__ExternalActors__")) ||
			NormPath.Contains(TEXT("__ExternalObjects__")) ||
			NormPath.Contains(TEXT("_Generated_")) ||
			NormPath.Contains(TEXT("HLOD")) ||
			NormPath.Contains(TEXT("/Maps/Assembly/")) ||
			NormPath.Contains(TEXT("/Developers/")) ||
			NormPath.Contains(TEXT("/Collections/")))
		{
			continue;
		}

		FString RelPath = NormPath;
		if (!FPaths::MakePathRelativeTo(RelPath, *ContentDir))
		{
			continue;
		}
		RelPath.RemoveFromEnd(TEXT(".umap"), ESearchCase::IgnoreCase);
		const FString PkgPath = FString::Printf(TEXT("/Game/%s"), *RelPath);
		const FString Lower = PkgPath.ToLower();
		if (SeenPaths.Contains(Lower))
		{
			continue;
		}
		SeenPaths.Add(Lower);

		const FString BaseName = FPaths::GetBaseFilename(RelPath);
		const bool bIsTricity = RelPath.StartsWith(TEXT("Tricity_UT/"), ESearchCase::IgnoreCase);
		const bool bIsNewMaps = RelPath.StartsWith(TEXT("newmaps/"), ESearchCase::IgnoreCase);
		const bool bIsTemplate = RelPath.StartsWith(TEXT("FirstPerson/"), ESearchCase::IgnoreCase) ||
			RelPath.StartsWith(TEXT("ThirdPerson/"), ESearchCase::IgnoreCase);

		FAmityMapEntry Entry;
		Entry.DisplayName = BaseName.Replace(TEXT("_"), TEXT(" "));
		Entry.PackagePath = PkgPath;
		if (bIsTricity)       { Entry.Category = TEXT("TRICITY"); Entry.bIsFeatured = true; }
		else if (bIsNewMaps)  { Entry.Category = TEXT("CAMPUS");  Entry.bIsFeatured = true; }
		else if (bIsTemplate) { Entry.Category = TEXT("TEST");    Entry.bIsFeatured = true; }
		else                  { Entry.Category = TEXT("PACK");    Entry.bIsFeatured = false; }

		DiscoveredMaps.Add(MoveTemp(Entry));
	}
}

void UAmityStartMenu::LoadSelectedMap(const FString& MapPackagePath, const FString& DisplayName)
{
	if (MapPackagePath.IsEmpty())
	{
		return;
	}

	StatusBannerMessage = FString::Printf(TEXT("Loading %s..."), *DisplayName);
	UE_LOG(LogTemp, Log, TEXT("[AmityStartMenu] Opening level %s (%s)"), *MapPackagePath, *DisplayName);

	// Present full-bleed GTA V/VI loading artwork for ~120ms so swapchain presents cleanly before blocking OpenLevel
	ShowLoadingOverlay(DisplayName, MapPackagePath);

	TWeakObjectPtr<UAmityStartMenu> WeakThis(this);
	FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateLambda([WeakThis, MapPackagePath](float) -> bool
		{
			if (UAmityStartMenu* Self = WeakThis.Get())
			{
				UWorld* World = Self->GetWorld();
				Self->HideMenu();
				if (World != nullptr)
				{
					UGameplayStatics::SetGamePaused(World, false);
					// "<package>?Key=Value" entries carry travel URL options (e.g. M35Start for ATricityM35GameMode)
					FString PkgOnly = MapPackagePath, UrlOptions;
					MapPackagePath.Split(TEXT("?"), &PkgOnly, &UrlOptions);
					UGameplayStatics::OpenLevel(World, FName(*PkgOnly), true, UrlOptions);
				}
			}
			return false; // one-shot
		}),
		0.12f);
}

void UAmityStartMenu::RequestRebuildMenu()
{
	if (bRebuildQueued)
	{
		return;
	}
	bRebuildQueued = true;

	TWeakObjectPtr<UAmityStartMenu> WeakThis(this);
	AsyncTask(ENamedThreads::GameThread, [WeakThis]()
	{
		if (UAmityStartMenu* Self = WeakThis.Get())
		{
			Self->bRebuildQueued = false;
			if (Self->IsMenuOpen())
			{
				Self->RebuildMenuContent();
			}
		}
	});
}

// ============================================================================
// Full-Bleed Crossfading Hero Backdrop Layer (GTA VI Launch / GTA V Pause Scrim)
// ============================================================================
TSharedRef<SWidget> UAmityStartMenu::BuildBackdropLayer()
{
	TWeakObjectPtr<UAmityStartMenu> WeakThis(this);
	UAmitySessionState* Session = GetSessionState();
	TSharedPtr<FSlateBrush> LeftScrim = Session ? Session->GetLeftScrimBrush() : nullptr;
	TSharedPtr<FSlateBrush> BottomScrim = Session ? Session->GetBottomScrimBrush() : nullptr;

	return SNew(SOverlay)

		// Live-World Translucent Pause Scrim (visible when ArtworkBackdrop is OFF)
		+ SOverlay::Slot()
		.HAlign(HAlign_Fill)
		.VAlign(VAlign_Fill)
		[
			SNew(SBorder)
			.Visibility_Lambda([WeakThis]()
			{
				const UAmityStartMenu* S = WeakThis.Get();
				return (S && !S->bShowArtworkBackdrop) ? EVisibility::Visible : EVisibility::Collapsed;
			})
			.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
			.BorderBackgroundColor(AmityMenuStyle::PauseBackdropTint)
		]

		// Full-Bleed Hero Artwork Base Layer (visible when ArtworkBackdrop is ON)
		+ SOverlay::Slot()
		.HAlign(HAlign_Fill)
		.VAlign(VAlign_Fill)
		[
			SNew(SBorder)
			.Visibility_Lambda([WeakThis]()
			{
				const UAmityStartMenu* S = WeakThis.Get();
				return (S && S->bShowArtworkBackdrop) ? EVisibility::Visible : EVisibility::Collapsed;
			})
			.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
			.BorderBackgroundColor(AmityMenuStyle::MidnightNavy)
			.Padding(0.0f)
			[
				SNew(SOverlay)

				// Current Hero Image
				+ SOverlay::Slot()
				[
					SNew(SScaleBox)
					.Stretch(EStretch::ScaleToFill)
					[
						SNew(SImage)
						.Image_Lambda([WeakThis]() -> const FSlateBrush*
						{
							if (const UAmityStartMenu* S = WeakThis.Get())
							{
								if (const UAmitySessionState* Sess = S->GetSessionState())
								{
									const auto& Slots = Sess->GetHeroArtSlots();
									if (Slots.IsValidIndex(S->CurrentHeroIdx) && Slots[S->CurrentHeroIdx].Brush.IsValid())
									{
										return Slots[S->CurrentHeroIdx].Brush.Get();
									}
								}
							}
							return FCoreStyle::Get().GetBrush("NoBrush");
						})
					]
				]

				// Crossfading Next Hero Image
				+ SOverlay::Slot()
				[
					SNew(SScaleBox)
					.Stretch(EStretch::ScaleToFill)
					[
						SNew(SImage)
						.Image_Lambda([WeakThis]() -> const FSlateBrush*
						{
							if (const UAmityStartMenu* S = WeakThis.Get())
							{
								if (const UAmitySessionState* Sess = S->GetSessionState())
								{
									const auto& Slots = Sess->GetHeroArtSlots();
									if (Slots.IsValidIndex(S->NextHeroIdx) && Slots[S->NextHeroIdx].Brush.IsValid())
									{
										return Slots[S->NextHeroIdx].Brush.Get();
									}
								}
							}
							return FCoreStyle::Get().GetBrush("NoBrush");
						})
						.ColorAndOpacity_Lambda([WeakThis]() -> FSlateColor
						{
							const UAmityStartMenu* S = WeakThis.Get();
							const float A = (S && S->bHeroFading) ? FMath::Clamp(S->HeroFadeAlpha, 0.0f, 1.0f) : 0.0f;
							return FSlateColor(FLinearColor(1.0f, 1.0f, 1.0f, A));
						})
					]
				]

				// Extra subtle uniform dim on non-Home tabs so settings tables stay 100% legible
				+ SOverlay::Slot()
				[
					SNew(SBorder)
					.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
					.BorderBackgroundColor_Lambda([WeakThis]()
					{
						const UAmityStartMenu* S = WeakThis.Get();
						const bool bSubTab = (S && S->ActiveTab != EAmityMenuTab::Play);
						return FLinearColor(0.055f, 0.078f, 0.115f, bSubTab ? 0.68f : 0.10f);
					})
				]
			]
		]

		// Smooth Left-to-Right Midnight Navy Scrim (frames left GTA VI action column)
		+ SOverlay::Slot()
		.HAlign(HAlign_Fill)
		.VAlign(VAlign_Fill)
		[
			LeftScrim.IsValid()
			? StaticCastSharedRef<SWidget>(SNew(SImage).Image(LeftScrim.Get()))
			: SNullWidget::NullWidget
		]

		// Smooth Top & Bottom Atmospheric Vignette Scrim
		+ SOverlay::Slot()
		.HAlign(HAlign_Fill)
		.VAlign(VAlign_Fill)
		[
			BottomScrim.IsValid()
			? StaticCastSharedRef<SWidget>(SNew(SImage).Image(BottomScrim.Get()))
			: SNullWidget::NullWidget
		];
}

void UAmityStartMenu::RebuildMenuContent()
{
	if (!PanelContentHost.IsValid())
	{
		return;
	}

	TSharedPtr<SWidget> BodyWidget;
	switch (ActiveTab)
	{
	case EAmityMenuTab::Maps:      BodyWidget = BuildMapsTab();      break;
	case EAmityMenuTab::Weather:   BodyWidget = BuildWeatherTab();   break;
	case EAmityMenuTab::Graphics:  BodyWidget = BuildGraphicsTab();  break;
	case EAmityMenuTab::Benchmark: BodyWidget = BuildBenchmarkTab(); break;
	default:                       BodyWidget = BuildHomeTab();      break;
	}

	PanelContentHost->SetContent(
		SNew(SVerticalBox)

		// 1) Sleek GTA V Edge-to-Edge Top Navigation Bar
		+ SVerticalBox::Slot()
		.AutoHeight()
		[
			BuildTopNavBar()
		]

		// 2) Active Screen Body (Full Viewport Canvas)
		+ SVerticalBox::Slot()
		.FillHeight(1.0f)
		.Padding(FMargin(44.0f, 24.0f, 44.0f, 16.0f))
		[
			BodyWidget.ToSharedRef()
		]

		// 3) Crisp Bottom Prompt & Status Strip
		+ SVerticalBox::Slot()
		.AutoHeight()
		[
			BuildBottomPromptBar()
		]
	);
}

// ============================================================================
// GTA V Style Horizontal Top Navigation Bar (NO baked game title!)
// ============================================================================
TSharedRef<SWidget> UAmityStartMenu::BuildTopNavBar()
{
	FString MapRaw = TEXT("Tricity");
	if (UWorld* World = GetWorld())
	{
		MapRaw = World->GetMapName();
		MapRaw.RemoveFromStart(World->StreamingLevelsPrefix);
	}
	const FString RegionLabel = AmityMenuStyle::FriendlyRegionNameFromMap(MapRaw);
	const FString PresetName = UAmityGraphicsSettingsSubsystem::GetPresetDisplayName(WorkingConfig.Preset).ToUpper();

	const FSlateFontInfo MicroFont = FCoreStyle::GetDefaultFontStyle("Bold", 8);
	const FSlateFontInfo RegionFont = FCoreStyle::GetDefaultFontStyle("Bold", 13);
	const FSlateFontInfo TabFont = FCoreStyle::GetDefaultFontStyle("Bold", 11);

	auto MakeNavTab = [this, TabFont](const FString& Label, EAmityMenuTab Tab) -> TSharedRef<SWidget>
	{
		const bool bActive = (ActiveTab == Tab);
		return SNew(SButton)
			.ButtonStyle(&AmityMenuStyle::GetFlatButtonStyle())
			.ButtonColorAndOpacity(bActive ? FLinearColor(0.14f, 0.18f, 0.24f, 0.90f) : FLinearColor(0.063f, 0.090f, 0.133f, 0.0f))
			.ContentPadding(FMargin(0.0f))
			.OnClicked_Lambda([this, Tab]()
			{
				SelectTab(Tab);
				return FReply::Handled();
			})
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(FMargin(18.0f, 14.0f, 18.0f, 11.0f))
				[
					SNew(STextBlock)
					.Font(TabFont)
					.ColorAndOpacity(FSlateColor(bActive ? AmityMenuStyle::WarmIvory : AmityMenuStyle::MutedIvory))
					.Text(FText::FromString(Label))
				]
				// Razor-sharp 3px Sunset Amber active underline
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					SNew(SBox)
					.HeightOverride(3.0f)
					[
						SNew(SBorder)
						.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
						.BorderBackgroundColor(bActive ? AmityMenuStyle::SunsetAmber : FLinearColor(0.0f, 0.0f, 0.0f, 0.0f))
					]
				]
			];
	};

	return SNew(SBorder)
		.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
		.BorderBackgroundColor(AmityMenuStyle::MidnightNavy92)
		.Padding(FMargin(0.0f))
		[
			SNew(SVerticalBox)

			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(FMargin(44.0f, 0.0f, 44.0f, 0.0f))
			[
				SNew(SHorizontalBox)

				// Left: Active Map / Region Badge (NO game title)
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				.Padding(0.0f, 8.0f, 28.0f, 8.0f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.Padding(0.0f, 2.0f, 10.0f, 2.0f)
					[
						SNew(SBox)
						.WidthOverride(4.0f)
						[
							SNew(SBorder)
							.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
							.BorderBackgroundColor(AmityMenuStyle::SunsetAmber)
						]
					]
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot()
						.AutoHeight()
						[
							SNew(STextBlock)
							.Font(MicroFont)
							.ColorAndOpacity(FSlateColor(AmityMenuStyle::SunsetAmber))
							.Text(FText::FromString(bIsLaunchPresentation ? TEXT("ACTIVE MAP REGION") : TEXT("PAUSED  ·  CURRENT LOCATION")))
						]
						+ SVerticalBox::Slot()
						.AutoHeight()
						[
							SNew(STextBlock)
							.Font(RegionFont)
							.ColorAndOpacity(FSlateColor(AmityMenuStyle::WarmIvory))
							.Text(FText::FromString(RegionLabel))
						]
					]
				]

				// Center: GTA V Horizontal Navigation Tabs
				+ SHorizontalBox::Slot()
				.FillWidth(1.0f)
				.HAlign(HAlign_Center)
				.VAlign(VAlign_Bottom)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth() [ MakeNavTab(TEXT("HOME"), EAmityMenuTab::Play) ]
					+ SHorizontalBox::Slot().AutoWidth() [ MakeNavTab(TEXT("MAPS & REGIONS"), EAmityMenuTab::Maps) ]
					+ SHorizontalBox::Slot().AutoWidth() [ MakeNavTab(TEXT("WEATHER"), EAmityMenuTab::Weather) ]
					+ SHorizontalBox::Slot().AutoWidth() [ MakeNavTab(TEXT("GRAPHICS"), EAmityMenuTab::Graphics) ]
					+ SHorizontalBox::Slot().AutoWidth() [ MakeNavTab(TEXT("BENCHMARK"), EAmityMenuTab::Benchmark) ]
				]

				// Right: Preset Pill + Backdrop Toggle + Resume CTA
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				.Padding(16.0f, 8.0f, 0.0f, 8.0f)
				[
					SNew(SHorizontalBox)

					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					.Padding(0.0f, 0.0f, 8.0f, 0.0f)
					[
						SNew(SBorder)
						.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
						.BorderBackgroundColor(FLinearColor(0.14f, 0.18f, 0.24f, 0.90f))
						.Padding(FMargin(10.0f, 5.0f))
						[
							SNew(STextBlock)
							.Font(MicroFont)
							.ColorAndOpacity(FSlateColor(AmityMenuStyle::MutedTeal))
							.Text(FText::FromString(FString::Printf(TEXT("GFX: %s"), *PresetName)))
						]
					]

					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					.Padding(0.0f, 0.0f, 8.0f, 0.0f)
					[
						SNew(SButton)
						.ButtonStyle(&AmityMenuStyle::GetFlatButtonStyle())
						.ButtonColorAndOpacity(FLinearColor(0.15f, 0.19f, 0.26f, 0.92f))
						.ContentPadding(FMargin(10.0f, 5.0f))
						.OnClicked_Lambda([this]()
						{
							bShowArtworkBackdrop = !bShowArtworkBackdrop;
							RequestRebuildMenu();
							return FReply::Handled();
						})
						[
							SNew(STextBlock)
							.Font(MicroFont)
							.ColorAndOpacity(FSlateColor(AmityMenuStyle::WarmIvory))
							.Text(FText::FromString(bShowArtworkBackdrop ? TEXT("VIEW: CINEMATIC ART") : TEXT("VIEW: LIVE WORLD")))
						]
					]

					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					[
						SNew(SButton)
						.ButtonStyle(&AmityMenuStyle::GetFlatButtonStyle())
						.ButtonColorAndOpacity(AmityMenuStyle::SunsetAmber)
						.ContentPadding(FMargin(14.0f, 6.0f))
						.OnClicked(FOnClicked::CreateUObject(this, &UAmityStartMenu::OnPlayClicked))
						[
							SNew(STextBlock)
							.Font(FCoreStyle::GetDefaultFontStyle("Bold", 10))
							.ColorAndOpacity(FSlateColor(AmityMenuStyle::MidnightNavy))
							.Text(FText::FromString(TEXT("RESUME  [ESC]")))
						]
					]
				]
			]

			// Subtle 1px bottom architectural divider
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(SBox)
				.HeightOverride(1.0f)
				[
					SNew(SBorder)
					.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
					.BorderBackgroundColor(AmityMenuStyle::SubtleBorder)
				]
			]
		];
}

// ============================================================================
// Reusable GTA VI Left-Rail Action Button & GTA V Illustrated Region Card
// ============================================================================
TSharedRef<SWidget> UAmityStartMenu::BuildHeroActionButton(
	const FString& Title,
	const FString& Subtitle,
	bool bPrimary,
	const FLinearColor& AccentColor,
	TFunction<void()> OnClick)
{
	const FLinearColor BgCol = bPrimary ? AmityMenuStyle::SunsetAmber : AmityMenuStyle::Graphite;
	const FLinearColor TitleCol = bPrimary ? AmityMenuStyle::MidnightNavy : AmityMenuStyle::WarmIvory;
	const FLinearColor SubCol = bPrimary ? FLinearColor(0.12f, 0.14f, 0.18f, 0.85f) : AmityMenuStyle::MutedIvory;

	return SNew(SButton)
		.ButtonStyle(&AmityMenuStyle::GetFlatButtonStyle())
		.ButtonColorAndOpacity(BgCol)
		.ContentPadding(FMargin(0.0f))
		.OnClicked_Lambda([OnClick]()
		{
			if (OnClick) { OnClick(); }
			return FReply::Handled();
		})
		[
			SNew(SHorizontalBox)

			// 4px left architectural accent bar
			+ SHorizontalBox::Slot()
			.AutoWidth()
			[
				SNew(SBox)
				.WidthOverride(4.0f)
				[
					SNew(SBorder)
					.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
					.BorderBackgroundColor(bPrimary ? AmityMenuStyle::WarmIvory : AccentColor)
				]
			]

			+ SHorizontalBox::Slot()
			.FillWidth(1.0f)
			.Padding(FMargin(16.0f, bPrimary ? 14.0f : 10.0f, 16.0f, bPrimary ? 14.0f : 10.0f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					SNew(STextBlock)
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", bPrimary ? 15 : 12))
					.ColorAndOpacity(FSlateColor(TitleCol))
					.Text(FText::FromString(Title))
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.0f, 2.0f, 0.0f, 0.0f)
				[
					SNew(STextBlock)
					.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
					.ColorAndOpacity(FSlateColor(SubCol))
					.Text(FText::FromString(Subtitle))
				]
			]

			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(0.0f, 0.0f, 14.0f, 0.0f)
			[
				SNew(STextBlock)
				.Font(FCoreStyle::GetDefaultFontStyle("Bold", 14))
				.ColorAndOpacity(FSlateColor(bPrimary ? AmityMenuStyle::MidnightNavy : AccentColor))
				.Text(FText::FromString(TEXT("›")))
			]
		];
}

TSharedRef<SWidget> UAmityStartMenu::BuildRegionShowcaseCard(
	const FString& RegionTag,
	const FString& Title,
	const FString& Subtitle,
	TSharedPtr<FSlateBrush> ThumbnailBrush,
	const FLinearColor& AccentColor,
	const FString& TargetMapPath,
	float CardWidth,
	float ImageHeight)
{
	const bool bHasTarget = !TargetMapPath.IsEmpty();

	return SNew(SBox)
		.WidthOverride(CardWidth)
		[
			SNew(SButton)
			.ButtonStyle(&AmityMenuStyle::GetFlatButtonStyle())
			.ButtonColorAndOpacity(AmityMenuStyle::Graphite)
			.IsEnabled(bHasTarget)
			.ContentPadding(FMargin(0.0f))
			.OnClicked_Lambda([this, TargetMapPath, Title]()
			{
				if (!TargetMapPath.IsEmpty())
				{
					LoadSelectedMap(TargetMapPath, Title);
				}
				return FReply::Handled();
			})
			[
				SNew(SVerticalBox)

				// Top 2px Accent Rail
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					SNew(SBox)
					.HeightOverride(3.0f)
					[
						SNew(SBorder)
						.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
						.BorderBackgroundColor(AccentColor)
					]
				]

				// Real Region Artwork Thumbnail (16:9 cropped cleanly)
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					SNew(SBox)
					.HeightOverride(ImageHeight)
					[
						SNew(SOverlay)
						+ SOverlay::Slot()
						[
							ThumbnailBrush.IsValid()
							? StaticCastSharedRef<SWidget>(
								SNew(SScaleBox)
								.Stretch(EStretch::ScaleToFill)
								[
									SNew(SImage).Image(ThumbnailBrush.Get())
								])
							: StaticCastSharedRef<SWidget>(
								SNew(SBorder)
								.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
								.BorderBackgroundColor(AmityMenuStyle::SlateCard))
						]
						// Clean top-left tag badge
						+ SOverlay::Slot()
						.HAlign(HAlign_Left)
						.VAlign(VAlign_Top)
						.Padding(8.0f)
						[
							SNew(SBorder)
							.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
							.BorderBackgroundColor(AmityMenuStyle::MidnightNavy92)
							.Padding(FMargin(7.0f, 3.0f))
							[
								SNew(STextBlock)
								.Font(FCoreStyle::GetDefaultFontStyle("Bold", 8))
								.ColorAndOpacity(FSlateColor(AccentColor))
								.Text(FText::FromString(RegionTag))
							]
						]
					]
				]

				// Card Caption
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(FMargin(12.0f, 10.0f, 12.0f, 11.0f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot()
					.AutoHeight()
					[
						SNew(STextBlock)
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 11))
						.ColorAndOpacity(FSlateColor(AmityMenuStyle::WarmIvory))
						.Text(FText::FromString(Title))
					]
					+ SVerticalBox::Slot()
					.AutoHeight()
					.Padding(0.0f, 2.0f, 0.0f, 0.0f)
					[
						SNew(STextBlock)
						.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
						.ColorAndOpacity(FSlateColor(AmityMenuStyle::MutedIvory))
						.Text(FText::FromString(Subtitle))
						.AutoWrapText(true)
					]
				]
			]
		];
}

// ============================================================================
// TAB 0 — HOME (GTA VI Cinematic Left Action Rail + GTA V Bottom-Right Cards)
// ============================================================================
TSharedRef<SWidget> UAmityStartMenu::BuildHomeTab()
{
	UAmitySessionState* Session = GetSessionState();
	TWeakObjectPtr<UAmityStartMenu> WeakThis(this);

	// Resolve real maps on disk safely
	const FString TricityMasterMap = ResolveFirstExistingMap({ TEXT("/Game/Tricity_UT/MasterWorld/Tricity_Master"), TEXT("/Game/Tricity_UT/Gameplay/LV_Tricity_FreeRoam_Arcade?M35Start=Amity82A") });
	const FString SukhnaMap = ResolveFirstExistingMap({
		TEXT("/Game/Tricity_UT/Simulation/Tricity_SukhnaLake_Realism"),
		TEXT("/Game/Tricity_UT/Simulation/Tricity_SukhnaLake_Stab"),
		TEXT("/Game/Tricity_UT/Simulation/Tricity_SukhnaLake"),
		TEXT("/Game/Tricity_UT/Gameplay/LV_Tricity_FreeRoam_Arcade?M35Start=SukhnaLake")
	});
	const FString VehicleLabMap = ResolveFirstExistingMap({ TEXT("/Game/Tricity_UT/Simulation/Tricity_VehicleLab") });
	const FString EnvLabMap = ResolveFirstExistingMap({ TEXT("/Game/Tricity_UT/Simulation/Tricity_EnvironmentLab") });

	bool bMinimapOn = WorkingConfig.bShowMinimap;
	bool bPerfOn = WorkingConfig.bShowPerfOverlay;
	bool bMinimapRotate = false;
	if (UWorld* World = GetWorld())
	{
		if (const UAmityMinimapSubsystem* Minimap = World->GetSubsystem<UAmityMinimapSubsystem>())
		{
			bMinimapOn = Minimap->IsMinimapVisible();
			bMinimapRotate = Minimap->IsRotateWithPlayer();
		}
		if (const UAmityPerfBenchmarkSubsystem* Bench = World->GetSubsystem<UAmityPerfBenchmarkSubsystem>())
		{
			bPerfOn = Bench->IsPerfOverlayVisible();
		}
	}

	auto MakeQuickPresetPill = [this](const FString& Label, EAmityGraphicsPreset Preset) -> TSharedRef<SWidget>
	{
		const bool bActive = (WorkingConfig.Preset == Preset);
		return SNew(SButton)
			.ButtonStyle(&AmityMenuStyle::GetFlatButtonStyle())
			.ButtonColorAndOpacity(bActive ? AmityMenuStyle::SunsetAmber : AmityMenuStyle::SlateCard)
			.ContentPadding(FMargin(8.0f, 5.0f))
			.OnClicked_Lambda([this, Preset]()
			{
				ApplyPresetFromMenu(Preset);
				return FReply::Handled();
			})
			[
				SNew(STextBlock)
				.Font(FCoreStyle::GetDefaultFontStyle("Bold", 8))
				.ColorAndOpacity(FSlateColor(bActive ? AmityMenuStyle::MidnightNavy : AmityMenuStyle::WarmIvory))
				.Text(FText::FromString(Label))
			];
	};

	TSharedRef<SVerticalBox> LeftActionColumn = SNew(SVerticalBox);

	// Clean Region Eyebrow (NO fake game logo / title!)
	LeftActionColumn->AddSlot()
		.AutoHeight()
		.Padding(0.0f, 0.0f, 0.0f, 18.0f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(STextBlock)
				.Font(FCoreStyle::GetDefaultFontStyle("Bold", 10))
				.ColorAndOpacity(FSlateColor(AmityMenuStyle::SunsetAmber))
				.Text(FText::FromString(TEXT("OPEN-WORLD SANDBOX  ·  CHANDIGARH  ·  MOHALI  ·  PANCHKULA")))
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.0f, 4.0f, 0.0f, 0.0f)
			[
				SNew(STextBlock)
				.Font(FCoreStyle::GetDefaultFontStyle("Bold", 30))
				.ColorAndOpacity(FSlateColor(AmityMenuStyle::WarmIvory))
				.Text(FText::FromString(TEXT("TRICITY")))
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.0f, 2.0f, 0.0f, 0.0f)
			[
				SNew(STextBlock)
				.Font(FCoreStyle::GetDefaultFontStyle("Regular", 10))
				.ColorAndOpacity(FSlateColor(AmityMenuStyle::MutedIvory))
				.Text(FText::FromString(TEXT("Map Region  ·  Select an activity or resume live session")))
			]
		];

	// Primary CTA: CONTINUE / ENTER WORLD
	LeftActionColumn->AddSlot()
		.AutoHeight()
		.Padding(0.0f, 0.0f, 0.0f, 10.0f)
		[
			BuildHeroActionButton(
				bIsLaunchPresentation ? TEXT("ENTER WORLD") : TEXT("RESUME SESSION"),
				TEXT("Jump straight into active map & vehicle gameplay"),
				true,
				AmityMenuStyle::SunsetAmber,
				[this]() { HideMenu(); })
		];

	if (!TricityMasterMap.IsEmpty())
	{
		LeftActionColumn->AddSlot()
			.AutoHeight()
			.Padding(0.0f, 0.0f, 0.0f, 7.0f)
			[
				BuildHeroActionButton(
					TEXT("TRICITY OPEN WORLD"),
					TEXT("Mohali Sector 82A · Master Map, Roads V2 & Exploration"),
					false,
					AmityMenuStyle::MutedTeal,
					[this, TricityMasterMap]() { LoadSelectedMap(TricityMasterMap, TEXT("Tricity Master World")); })
			];
	}

	if (!VehicleLabMap.IsEmpty())
	{
		LeftActionColumn->AddSlot()
			.AutoHeight()
			.Padding(0.0f, 0.0f, 0.0f, 7.0f)
			[
				BuildHeroActionButton(
					TEXT("VEHICLE DRIVING LAB"),
					TEXT("Instant Chaos Vehicle test track & handling sandbox"),
					false,
					AmityMenuStyle::SunsetAmber,
					[this, VehicleLabMap]() { LoadSelectedMap(VehicleLabMap, TEXT("Tricity Vehicle Lab")); })
			];
	}

	if (!EnvLabMap.IsEmpty())
	{
		LeftActionColumn->AddSlot()
			.AutoHeight()
			.Padding(0.0f, 0.0f, 0.0f, 7.0f)
			[
				BuildHeroActionButton(
					TEXT("WEATHER & LIGHTING LAB"),
					TEXT("Test all 6 Chandigarh / Mohali climate presets & monsoon rain"),
					false,
					AmityMenuStyle::MutedTeal,
					[this, EnvLabMap]() { LoadSelectedMap(EnvLabMap, TEXT("Tricity Environment Lab")); })
			];
	}

	LeftActionColumn->AddSlot()
		.AutoHeight()
		.Padding(0.0f, 0.0f, 0.0f, 7.0f)
		[
			BuildHeroActionButton(
				TEXT("ALL MAPS & REGIONS"),
				TEXT("Sukhna Lake, Sector 82A, Campus & Horror Floors"),
				false,
				AmityMenuStyle::WarmIvory,
				[this]() { SelectTab(EAmityMenuTab::Maps); })
		];

	LeftActionColumn->AddSlot()
		.AutoHeight()
		.Padding(0.0f, 0.0f, 0.0f, 7.0f)
		[
			BuildHeroActionButton(
				TEXT("GRAPHICS & BENCHMARK"),
				TEXT("Presets, Lumen GI, VRAM pool & live FPS profiler"),
				false,
				AmityMenuStyle::MutedIvory,
				[this]() { SelectTab(EAmityMenuTab::Graphics); })
		];

	// Quit Row
	LeftActionColumn->AddSlot()
		.AutoHeight()
		.Padding(0.0f, 6.0f, 0.0f, 0.0f)
		[
			SNew(SButton)
			.ButtonStyle(&AmityMenuStyle::GetFlatButtonStyle())
			.ButtonColorAndOpacity(FLinearColor(0.24f, 0.11f, 0.13f, 0.90f))
			.ContentPadding(FMargin(16.0f, 9.0f))
			.OnClicked(FOnClicked::CreateUObject(this, &UAmityStartMenu::OnQuitClicked))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.FillWidth(1.0f)
				[
					SNew(STextBlock)
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 11))
					.ColorAndOpacity(FSlateColor(AmityMenuStyle::WarmIvory))
					.Text(FText::FromString(TEXT("QUIT TO DESKTOP")))
				]
				+ SHorizontalBox::Slot()
				.AutoWidth()
				[
					SNew(STextBlock)
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 11))
					.ColorAndOpacity(FSlateColor(AmityMenuStyle::AlertRed))
					.Text(FText::FromString(TEXT("×")))
				]
			]
		];

	// Right Bottom GTA V Feature Cards & Hero Slideshow Controls
	TSharedRef<SVerticalBox> RightShowcaseColumn = SNew(SVerticalBox);

	// Top-Right Subtle Hero Scene Caption & Prev/Next Switcher (when showing artwork)
	RightShowcaseColumn->AddSlot()
		.AutoHeight()
		.HAlign(HAlign_Right)
		[
			SNew(SBorder)
			.Visibility_Lambda([WeakThis]()
			{
				const UAmityStartMenu* S = WeakThis.Get();
				return (S && S->bShowArtworkBackdrop) ? EVisibility::Visible : EVisibility::Collapsed;
			})
			.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
			.BorderBackgroundColor(AmityMenuStyle::MidnightNavy78)
			.Padding(FMargin(12.0f, 7.0f))
			[
				SNew(SHorizontalBox)

				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				.Padding(0.0f, 0.0f, 12.0f, 0.0f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot()
					.AutoHeight()
					[
						SNew(STextBlock)
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 10))
						.ColorAndOpacity(FSlateColor(AmityMenuStyle::WarmIvory))
						.Text_Lambda([WeakThis]()
						{
							if (const UAmityStartMenu* S = WeakThis.Get())
							{
								if (const UAmitySessionState* Sess = S->GetSessionState())
								{
									const auto& Slots = Sess->GetHeroArtSlots();
									if (Slots.IsValidIndex(S->CurrentHeroIdx))
									{
										return FText::FromString(FString::Printf(TEXT("%02d / %02d  ·  %s"),
											S->CurrentHeroIdx + 1, Slots.Num(), *Slots[S->CurrentHeroIdx].SceneTitle));
									}
								}
							}
							return FText::FromString(TEXT("TRICITY"));
						})
					]
					+ SVerticalBox::Slot()
					.AutoHeight()
					[
						SNew(STextBlock)
						.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
						.ColorAndOpacity(FSlateColor(AmityMenuStyle::MutedIvory))
						.Text_Lambda([WeakThis]()
						{
							if (const UAmityStartMenu* S = WeakThis.Get())
							{
								if (const UAmitySessionState* Sess = S->GetSessionState())
								{
									const auto& Slots = Sess->GetHeroArtSlots();
									if (Slots.IsValidIndex(S->CurrentHeroIdx))
									{
										return FText::FromString(Slots[S->CurrentHeroIdx].SceneSubtitle);
									}
								}
							}
							return FText::GetEmpty();
						})
					]
				]

				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				.Padding(0.0f, 0.0f, 4.0f, 0.0f)
				[
					SNew(SButton)
					.ButtonStyle(&AmityMenuStyle::GetFlatButtonStyle())
					.ButtonColorAndOpacity(AmityMenuStyle::SlateCard)
					.ContentPadding(FMargin(8.0f, 4.0f))
					.OnClicked_Lambda([this]() { CycleHeroSlide(-1); return FReply::Handled(); })
					[
						SNew(STextBlock)
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 10))
						.ColorAndOpacity(FSlateColor(AmityMenuStyle::WarmIvory))
						.Text(FText::FromString(TEXT("‹")))
					]
				]

				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				[
					SNew(SButton)
					.ButtonStyle(&AmityMenuStyle::GetFlatButtonStyle())
					.ButtonColorAndOpacity(AmityMenuStyle::SlateCard)
					.ContentPadding(FMargin(8.0f, 4.0f))
					.OnClicked_Lambda([this]() { CycleHeroSlide(+1); return FReply::Handled(); })
					[
						SNew(STextBlock)
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 10))
						.ColorAndOpacity(FSlateColor(AmityMenuStyle::WarmIvory))
						.Text(FText::FromString(TEXT("›")))
					]
				]
			]
		];

	// Push GTA V bottom feature cards to lower-right corner so hero artwork breathes wide open!
	RightShowcaseColumn->AddSlot()
		.FillHeight(1.0f)
		[
			SNullWidget::NullWidget
		];

	RightShowcaseColumn->AddSlot()
		.AutoHeight()
		.HAlign(HAlign_Right)
		[
			SNew(SHorizontalBox)

			// Featured Card 1: Mohali Sector 82A
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.Padding(0.0f, 0.0f, 12.0f, 0.0f)
			[
				BuildRegionShowcaseCard(
					TEXT("OPEN WORLD"),
					TEXT("MOHALI SECTOR 82A"),
					TEXT("Tricity Master · Roads V2 & Vehicles"),
					Session ? Session->GetRegionBrush(0) : nullptr,
					AmityMenuStyle::SunsetAmber,
					TricityMasterMap,
					238.0f,
					124.0f)
			]

			// Featured Card 2: Sukhna Lake
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.Padding(0.0f, 0.0f, 12.0f, 0.0f)
			[
				BuildRegionShowcaseCard(
					TEXT("CHANDIGARH"),
					TEXT("SUKHNA LAKEFRONT"),
					TEXT("Realism Pilot · Promenade & Foothills"),
					Session ? Session->GetRegionBrush(2) : nullptr,
					AmityMenuStyle::MutedTeal,
					SukhnaMap,
					238.0f,
					124.0f)
			]

			// Card 3: Quick HUD & Graphics Preset Deck
			+ SHorizontalBox::Slot()
			.AutoWidth()
			[
				SNew(SBox)
				.WidthOverride(296.0f)
				[
					SNew(SBorder)
					.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
					.BorderBackgroundColor(AmityMenuStyle::Graphite)
					.Padding(0.0f)
					[
						SNew(SVerticalBox)

						+ SVerticalBox::Slot()
						.AutoHeight()
						[
							SNew(SBox)
							.HeightOverride(3.0f)
							[
								SNew(SBorder)
								.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
								.BorderBackgroundColor(AmityMenuStyle::MutedTeal)
							]
						]

						+ SVerticalBox::Slot()
						.AutoHeight()
						.Padding(FMargin(14.0f, 12.0f))
						[
							SNew(SVerticalBox)

							+ SVerticalBox::Slot()
							.AutoHeight()
							.Padding(0.0f, 0.0f, 0.0f, 8.0f)
							[
								SNew(STextBlock)
								.Font(FCoreStyle::GetDefaultFontStyle("Bold", 10))
								.ColorAndOpacity(FSlateColor(AmityMenuStyle::SunsetAmber))
								.Text(FText::FromString(TEXT("QUICK GRAPHICS PRESET")))
							]

							+ SVerticalBox::Slot()
							.AutoHeight()
							.Padding(0.0f, 0.0f, 0.0f, 12.0f)
							[
								SNew(SHorizontalBox)
								+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0.0f, 0.0f, 4.0f, 0.0f) [ MakeQuickPresetPill(TEXT("ULTRA P"), EAmityGraphicsPreset::UltraPerformance) ]
								+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0.0f, 0.0f, 4.0f, 0.0f) [ MakeQuickPresetPill(TEXT("LOW"), EAmityGraphicsPreset::Low) ]
								+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0.0f, 0.0f, 4.0f, 0.0f) [ MakeQuickPresetPill(TEXT("MED"), EAmityGraphicsPreset::Medium) ]
								+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0.0f, 0.0f, 4.0f, 0.0f) [ MakeQuickPresetPill(TEXT("HIGH"), EAmityGraphicsPreset::High) ]
								+ SHorizontalBox::Slot().FillWidth(1.0f) [ MakeQuickPresetPill(TEXT("EPIC"), EAmityGraphicsPreset::Epic) ]
							]

							+ SVerticalBox::Slot()
							.AutoHeight()
							.Padding(0.0f, 0.0f, 0.0f, 6.0f)
							[
								SNew(STextBlock)
								.Font(FCoreStyle::GetDefaultFontStyle("Bold", 10))
								.ColorAndOpacity(FSlateColor(AmityMenuStyle::WarmIvory))
								.Text(FText::FromString(TEXT("LIVE HUD OVERLAYS")))
							]

							+ SVerticalBox::Slot()
							.AutoHeight()
							.Padding(0.0f, 0.0f, 0.0f, 6.0f)
							[
								SNew(SHorizontalBox)

								+ SHorizontalBox::Slot()
								.FillWidth(1.0f)
								.Padding(0.0f, 0.0f, 5.0f, 0.0f)
								[
									SNew(SButton)
									.ButtonStyle(&AmityMenuStyle::GetFlatButtonStyle())
									.ButtonColorAndOpacity(bMinimapOn ? FLinearColor(0.16f, 0.44f, 0.40f, 1.0f) : AmityMenuStyle::SlateCard)
									.ContentPadding(FMargin(8.0f, 6.0f))
									.OnClicked_Lambda([this]() { HandleHotkeyToggleMinimap(); RequestRebuildMenu(); return FReply::Handled(); })
									[
										SNew(STextBlock)
										.Font(FCoreStyle::GetDefaultFontStyle("Bold", 9))
										.ColorAndOpacity(FSlateColor(AmityMenuStyle::WarmIvory))
										.Text(FText::FromString(FString::Printf(TEXT("Map [M]: %s"), bMinimapOn ? TEXT("ON") : TEXT("OFF"))))
									]
								]

								+ SHorizontalBox::Slot()
								.FillWidth(1.0f)
								[
									SNew(SButton)
									.ButtonStyle(&AmityMenuStyle::GetFlatButtonStyle())
									.ButtonColorAndOpacity(bPerfOn ? FLinearColor(0.16f, 0.44f, 0.40f, 1.0f) : AmityMenuStyle::SlateCard)
									.ContentPadding(FMargin(8.0f, 6.0f))
									.OnClicked_Lambda([this]() { HandleHotkeyTogglePerfOverlay(); RequestRebuildMenu(); return FReply::Handled(); })
									[
										SNew(STextBlock)
										.Font(FCoreStyle::GetDefaultFontStyle("Bold", 9))
										.ColorAndOpacity(FSlateColor(AmityMenuStyle::WarmIvory))
										.Text(FText::FromString(FString::Printf(TEXT("Perf [F8]: %s"), bPerfOn ? TEXT("ON") : TEXT("OFF"))))
									]
								]
							]

							+ SVerticalBox::Slot()
							.AutoHeight()
							[
								SNew(SButton)
								.ButtonStyle(&AmityMenuStyle::GetFlatButtonStyle())
								.ButtonColorAndOpacity(AmityMenuStyle::SlateCard)
								.ContentPadding(FMargin(8.0f, 6.0f))
								.OnClicked_Lambda([this]()
								{
									if (UWorld* W = GetWorld())
									{
										if (UAmityMinimapSubsystem* M = W->GetSubsystem<UAmityMinimapSubsystem>())
										{
											M->ToggleRotateWithPlayer();
										}
									}
									RequestRebuildMenu();
									return FReply::Handled();
								})
								[
									SNew(STextBlock)
									.Font(FCoreStyle::GetDefaultFontStyle("Bold", 9))
									.ColorAndOpacity(FSlateColor(AmityMenuStyle::MutedIvory))
									.Text(FText::FromString(FString::Printf(TEXT("Minimap Orientation: %s"), bMinimapRotate ? TEXT("Rotate with Player") : TEXT("North-Up"))))
								]
							]
						]
					]
				]
			]
		];

	return SNew(SHorizontalBox)

		// Left GTA VI Vertical Action Column
		+ SHorizontalBox::Slot()
		.AutoWidth()
		.VAlign(VAlign_Bottom)
		.Padding(0.0f, 0.0f, 28.0f, 0.0f)
		[
			SNew(SBox)
			.WidthOverride(390.0f)
			[
				LeftActionColumn
			]
		]

		// Open Cinematic Artwork Canvas + Bottom-Right GTA V Cards
		+ SHorizontalBox::Slot()
		.FillWidth(1.0f)
		.VAlign(VAlign_Fill)
		[
			RightShowcaseColumn
		];
}

// ============================================================================
// TAB 1 — MAPS & REGIONS (5 Visual Region Hero Cards + Scrollable Map Browser)
// ============================================================================
TSharedRef<SWidget> UAmityStartMenu::BuildMapsTab()
{
	if (DiscoveredMaps.IsEmpty())
	{
		RefreshAvailableMaps();
	}

	UAmitySessionState* Session = GetSessionState();
	FString CurrentMapShort;
	if (UWorld* World = GetWorld())
	{
		CurrentMapShort = World->GetMapName();
		CurrentMapShort.RemoveFromStart(World->StreamingLevelsPrefix);
	}

	int32 FeaturedCount = 0;
	for (const FAmityMapEntry& E : DiscoveredMaps)
	{
		if (E.bIsFeatured) { ++FeaturedCount; }
	}

	const FString MapMohali = ResolveFirstExistingMap({ TEXT("/Game/Tricity_UT/MasterWorld/Tricity_Master"), TEXT("/Game/Tricity_UT/Gameplay/LV_Tricity_FreeRoam_Arcade?M35Start=Amity82A") });
	const FString MapEnvLab = ResolveFirstExistingMap({ TEXT("/Game/Tricity_UT/Simulation/Tricity_EnvironmentLab") });
	const FString MapSukhna = ResolveFirstExistingMap({
		TEXT("/Game/Tricity_UT/Simulation/Tricity_SukhnaLake_Realism"),
		TEXT("/Game/Tricity_UT/Simulation/Tricity_SukhnaLake_Stab"),
		TEXT("/Game/Tricity_UT/Simulation/Tricity_SukhnaLake"),
		TEXT("/Game/Tricity_UT/Gameplay/LV_Tricity_FreeRoam_Arcade?M35Start=SukhnaLake")
	});
	const FString MapVehLab = ResolveFirstExistingMap({ TEXT("/Game/Tricity_UT/Simulation/Tricity_VehicleLab") });
	const FString MapHorror = ResolveFirstExistingMap({ TEXT("/Game/newmaps/1stfloorclass"), TEXT("/Game/newmaps/HorrorBlock_GroundFloor") });

	const FSlateFontInfo SmallBtnFont = FCoreStyle::GetDefaultFontStyle("Bold", 9);
	const FSlateFontInfo NameFont = FCoreStyle::GetDefaultFontStyle("Bold", 11);
	const FSlateFontInfo PathFont = FCoreStyle::GetDefaultFontStyle("Regular", 9);
	const FSlateFontInfo TagFont = FCoreStyle::GetDefaultFontStyle("Bold", 8);

	TSharedRef<SVerticalBox> MapListBox = SNew(SVerticalBox);

	for (const FAmityMapEntry& Entry : DiscoveredMaps)
	{
		if (!bShowAllAssetPackMaps && !Entry.bIsFeatured)
		{
			continue;
		}

		FString EntryPkgOnly = Entry.PackagePath, EntryOpts;
		Entry.PackagePath.Split(TEXT("?"), &EntryPkgOnly, &EntryOpts);
		const FString EntryShortName = FPaths::GetBaseFilename(EntryPkgOnly);
		const bool bIsCurrent = EntryShortName.Equals(CurrentMapShort, ESearchCase::IgnoreCase);

		FLinearColor TagColor = AmityMenuStyle::SlateCard;
		if (Entry.Category == TEXT("TRICITY"))      TagColor = FLinearColor(0.16f, 0.50f, 0.46f, 1.0f);
		else if (Entry.Category == TEXT("HORROR"))  TagColor = FLinearColor(0.68f, 0.22f, 0.24f, 1.0f);
		else if (Entry.Category == TEXT("CAMPUS"))  TagColor = FLinearColor(0.24f, 0.40f, 0.62f, 1.0f);
		else if (Entry.Category == TEXT("LEGACY"))  TagColor = FLinearColor(0.56f, 0.42f, 0.20f, 1.0f);

		const FString PkgCopy = Entry.PackagePath;
		const FString NameCopy = Entry.DisplayName;

		MapListBox->AddSlot()
			.AutoHeight()
			.Padding(0.0f, 2.0f)
			[
				SNew(SBorder)
				.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
				.BorderBackgroundColor(bIsCurrent ? FLinearColor(0.12f, 0.22f, 0.20f, 0.94f) : AmityMenuStyle::Graphite)
				.Padding(FMargin(12.0f, 8.0f))
				[
					SNew(SHorizontalBox)

					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					.Padding(0.0f, 0.0f, 12.0f, 0.0f)
					[
						SNew(SBorder)
						.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
						.BorderBackgroundColor(TagColor)
						.Padding(FMargin(8.0f, 3.0f))
						[
							SNew(SBox)
							.WidthOverride(56.0f)
							.HAlign(HAlign_Center)
							[
								SNew(STextBlock)
								.Font(TagFont)
								.ColorAndOpacity(FSlateColor(AmityMenuStyle::WarmIvory))
								.Text(FText::FromString(Entry.Category))
							]
						]
					]

					+ SHorizontalBox::Slot()
					.FillWidth(1.0f)
					.VAlign(VAlign_Center)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot()
						.AutoHeight()
						[
							SNew(STextBlock)
							.Font(NameFont)
							.ColorAndOpacity(FSlateColor(bIsCurrent ? AmityMenuStyle::SunsetAmber : AmityMenuStyle::WarmIvory))
							.Text(FText::FromString(Entry.DisplayName))
						]
						+ SVerticalBox::Slot()
						.AutoHeight()
						[
							SNew(STextBlock)
							.Font(PathFont)
							.ColorAndOpacity(FSlateColor(AmityMenuStyle::MutedIvory))
							.Text(FText::FromString(Entry.PackagePath))
						]
					]

					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					.Padding(8.0f, 0.0f, 0.0f, 0.0f)
					[
						SNew(SButton)
						.ButtonStyle(&AmityMenuStyle::GetFlatButtonStyle())
						.ButtonColorAndOpacity(bIsCurrent ? AmityMenuStyle::MutedTeal : AmityMenuStyle::SunsetAmber)
						.ContentPadding(FMargin(16.0f, 6.0f))
						.OnClicked_Lambda([this, PkgCopy, NameCopy]()
						{
							LoadSelectedMap(PkgCopy, NameCopy);
							return FReply::Handled();
						})
						[
							SNew(STextBlock)
							.Font(SmallBtnFont)
							.ColorAndOpacity(FSlateColor(AmityMenuStyle::MidnightNavy))
							.Text(FText::FromString(bIsCurrent ? TEXT("RELOAD") : TEXT("LAUNCH")))
						]
					]
				]
			];
	}

	return SNew(SVerticalBox)

		// Featured 5 Region Showcase Cards Strip
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(0.0f, 0.0f, 0.0f, 16.0f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.0f, 0.0f, 0.0f, 8.0f)
			[
				SNew(STextBlock)
				.Font(FCoreStyle::GetDefaultFontStyle("Bold", 11))
				.ColorAndOpacity(FSlateColor(AmityMenuStyle::SunsetAmber))
				.Text(FText::FromString(TEXT("FEATURED TRICITY REGIONS & PLAYABLE ZONES")))
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0.0f, 0.0f, 10.0f, 0.0f)
				[
					BuildRegionShowcaseCard(TEXT("SECTOR 82A"), TEXT("MOHALI MASTER"), TEXT("Open-World Roads V2"),
						Session ? Session->GetRegionBrush(0) : nullptr, AmityMenuStyle::SunsetAmber, MapMohali, 240.0f, 108.0f)
				]
				+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0.0f, 0.0f, 10.0f, 0.0f)
				[
					BuildRegionShowcaseCard(TEXT("CLIMATE LAB"), TEXT("ENVIRONMENT LAB"), TEXT("6 Weather & Lighting Modes"),
						Session ? Session->GetRegionBrush(1) : nullptr, AmityMenuStyle::MutedTeal, MapEnvLab, 240.0f, 108.0f)
				]
				+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0.0f, 0.0f, 10.0f, 0.0f)
				[
					BuildRegionShowcaseCard(TEXT("CHANDIGARH"), TEXT("SUKHNA LAKE"), TEXT("Lakefront Realism Pilot"),
						Session ? Session->GetRegionBrush(2) : nullptr, AmityMenuStyle::MutedTeal, MapSukhna, 240.0f, 108.0f)
				]
				+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0.0f, 0.0f, 10.0f, 0.0f)
				[
					BuildRegionShowcaseCard(TEXT("DRIVING LAB"), TEXT("VEHICLE TEST"), TEXT("Chaos Vehicles Sandbox"),
						Session ? Session->GetRegionBrush(3) : nullptr, AmityMenuStyle::SunsetAmber, MapVehLab, 240.0f, 108.0f)
				]
				+ SHorizontalBox::Slot().FillWidth(1.0f)
				[
					BuildRegionShowcaseCard(TEXT("MYSTERY"), TEXT("CAMPUS HORROR"), TEXT("1st Floor Night Story"),
						Session ? Session->GetRegionBrush(4) : nullptr, AmityMenuStyle::AlertRed, MapHorror, 240.0f, 108.0f)
				]
			]
		]

		// Filter Toolbar
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(0.0f, 0.0f, 0.0f, 8.0f)
		[
			SNew(SHorizontalBox)

			+ SHorizontalBox::Slot()
			.AutoWidth()
			.Padding(0.0f, 0.0f, 8.0f, 0.0f)
			[
				SNew(SButton)
				.ButtonStyle(&AmityMenuStyle::GetFlatButtonStyle())
				.ButtonColorAndOpacity(!bShowAllAssetPackMaps ? AmityMenuStyle::SunsetAmber : AmityMenuStyle::SlateCard)
				.ContentPadding(FMargin(14.0f, 6.0f))
				.OnClicked_Lambda([this]() { bShowAllAssetPackMaps = false; RequestRebuildMenu(); return FReply::Handled(); })
				[
					SNew(STextBlock)
					.Font(SmallBtnFont)
					.ColorAndOpacity(FSlateColor(!bShowAllAssetPackMaps ? AmityMenuStyle::MidnightNavy : AmityMenuStyle::WarmIvory))
					.Text(FText::FromString(FString::Printf(TEXT("FEATURED MAPS (%d)"), FeaturedCount)))
				]
			]

			+ SHorizontalBox::Slot()
			.AutoWidth()
			.Padding(0.0f, 0.0f, 8.0f, 0.0f)
			[
				SNew(SButton)
				.ButtonStyle(&AmityMenuStyle::GetFlatButtonStyle())
				.ButtonColorAndOpacity(bShowAllAssetPackMaps ? AmityMenuStyle::SunsetAmber : AmityMenuStyle::SlateCard)
				.ContentPadding(FMargin(14.0f, 6.0f))
				.OnClicked_Lambda([this]() { bShowAllAssetPackMaps = true; RequestRebuildMenu(); return FReply::Handled(); })
				[
					SNew(STextBlock)
					.Font(SmallBtnFont)
					.ColorAndOpacity(FSlateColor(bShowAllAssetPackMaps ? AmityMenuStyle::MidnightNavy : AmityMenuStyle::WarmIvory))
					.Text(FText::FromString(FString::Printf(TEXT("ALL PROJECT MAPS (%d)"), DiscoveredMaps.Num())))
				]
			]

			+ SHorizontalBox::Slot()
			.FillWidth(1.0f)
			[
				SNullWidget::NullWidget
			]

			+ SHorizontalBox::Slot()
			.AutoWidth()
			[
				SNew(SButton)
				.ButtonStyle(&AmityMenuStyle::GetFlatButtonStyle())
				.ButtonColorAndOpacity(AmityMenuStyle::SlateCard)
				.ContentPadding(FMargin(14.0f, 6.0f))
				.OnClicked_Lambda([this]()
				{
					RefreshAvailableMaps();
					StatusBannerMessage = FString::Printf(TEXT("Refreshed levels: %d maps discovered."), DiscoveredMaps.Num());
					RequestRebuildMenu();
					return FReply::Handled();
				})
				[
					SNew(STextBlock)
					.Font(SmallBtnFont)
					.ColorAndOpacity(FSlateColor(AmityMenuStyle::WarmIvory))
					.Text(FText::FromString(TEXT("REFRESH LIST")))
				]
			]
		]

		// Scrollable Map List
		+ SVerticalBox::Slot()
		.FillHeight(1.0f)
		[
			SNew(SScrollBox)
			+ SScrollBox::Slot()
			[
				MapListBox
			]
		];
}

// ============================================================================
// TAB 4 — WEATHER & ENVIRONMENT DIRECTOR (Live Tricity V0.3 6-Climate Control)
// ============================================================================
TSharedRef<SWidget> UAmityStartMenu::BuildWeatherTab()
{
	UWorld* World = GetWorld();
	UTricityEnvironmentSubsystem* Env = World ? World->GetSubsystem<UTricityEnvironmentSubsystem>() : nullptr;
	const bool bActive = (Env != nullptr && Env->IsDirectorActive());
	const ETricityWeatherPreset ActivePreset = Env ? Env->GetActivePreset() : ETricityWeatherPreset::ClearSummerDay;
	const FTricityWeatherState CurState = Env ? Env->GetCurrentWeatherState() : FTricityWeatherState();
	const ETricitySurfaceTractionMode ActiveTraction = Env ? Env->GetSurfaceTractionMode() : ETricitySurfaceTractionMode::Dry;
	const FString EnvLabMap = ResolveFirstExistingMap({ TEXT("/Game/Tricity_UT/Simulation/Tricity_EnvironmentLab") });

	struct FWeatherCardSpec
	{
		ETricityWeatherPreset Preset;
		const TCHAR* Name;
		const TCHAR* Desc;
		FLinearColor Accent;
	};
	static const FWeatherCardSpec WeatherSpecs[] =
	{
		{ ETricityWeatherPreset::ClearSummerDay,    TEXT("CLEAR SUMMER DAY"),     TEXT("Crisp North-Indian sunlight, dry asphalt & light sky haze"),         AmityMenuStyle::SunsetAmber },
		{ ETricityWeatherPreset::DrySummerHaze,     TEXT("DRY SUMMER HAZE"),      TEXT("Warm dusty May afternoon over Mohali & Chandigarh plains"),          AmityMenuStyle::SunsetAmber },
		{ ETricityWeatherPreset::OvercastMonsoon,   TEXT("OVERCAST MONSOON"),     TEXT("Heavy slate clouds, diffused skylight & approaching storm wind"),    AmityMenuStyle::MutedTeal },
		{ ETricityWeatherPreset::ActiveMonsoonRain, TEXT("ACTIVE MONSOON RAIN"),  TEXT("Camera-local Niagara rain, puddles, tyre spray & distant thunder"),  AmityMenuStyle::MutedTeal },
		{ ETricityWeatherPreset::WinterFog,         TEXT("WINTER FOG"),           TEXT("Dense January Chandigarh morning fog & headlight scatter"),          AmityMenuStyle::WarmIvory },
		{ ETricityWeatherPreset::GoldenHourEvening, TEXT("GOLDEN HOUR & EVENING"),TEXT("Low warm amber sunset across Shivalik foothills & roads"),          AmityMenuStyle::SunsetAmber },
	};

	auto MakeWeatherCard = [this, Env, bActive, ActivePreset](const FWeatherCardSpec& Spec) -> TSharedRef<SWidget>
	{
		const bool bSel = (bActive && ActivePreset == Spec.Preset);
		return SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
			.BorderBackgroundColor(bSel ? FLinearColor(0.15f, 0.21f, 0.27f, 0.96f) : AmityMenuStyle::Graphite)
			.Padding(0.0f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					SNew(SBox)
					.HeightOverride(3.0f)
					[
						SNew(SBorder)
						.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
						.BorderBackgroundColor(bSel ? AmityMenuStyle::SunsetAmber : Spec.Accent)
					]
				]
				+ SVerticalBox::Slot()
				.FillHeight(1.0f)
				.Padding(FMargin(14.0f, 12.0f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot()
					.AutoHeight()
					[
						SNew(STextBlock)
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 11))
						.ColorAndOpacity(FSlateColor(bSel ? AmityMenuStyle::SunsetAmber : AmityMenuStyle::WarmIvory))
						.Text(FText::FromString(Spec.Name))
					]
					+ SVerticalBox::Slot()
					.FillHeight(1.0f)
					.Padding(0.0f, 4.0f, 0.0f, 10.0f)
					[
						SNew(STextBlock)
						.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
						.ColorAndOpacity(FSlateColor(AmityMenuStyle::MutedIvory))
						.Text(FText::FromString(Spec.Desc))
						.AutoWrapText(true)
					]
					+ SVerticalBox::Slot()
					.AutoHeight()
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot()
						.FillWidth(1.0f)
						.Padding(0.0f, 0.0f, 6.0f, 0.0f)
						[
							SNew(SButton)
							.ButtonStyle(&AmityMenuStyle::GetFlatButtonStyle())
							.ButtonColorAndOpacity(bSel ? AmityMenuStyle::SunsetAmber : AmityMenuStyle::SlateCard)
							.ContentPadding(FMargin(10.0f, 6.0f))
							.OnClicked_Lambda([this, Preset = Spec.Preset, Name = FString(Spec.Name)]()
							{
								if (UWorld* W = GetWorld())
								{
									if (UTricityEnvironmentSubsystem* E = W->GetSubsystem<UTricityEnvironmentSubsystem>())
									{
										if (!E->IsDirectorActive()) { E->ActivateDirector(); }
										E->SetPresetImmediate(Preset);
										StatusBannerMessage = FString::Printf(TEXT("Weather preset set to: %s (instant)."), *Name);
										RequestRebuildMenu();
									}
								}
								return FReply::Handled();
							})
							[
								SNew(STextBlock)
								.Font(FCoreStyle::GetDefaultFontStyle("Bold", 9))
								.ColorAndOpacity(FSlateColor(bSel ? AmityMenuStyle::MidnightNavy : AmityMenuStyle::WarmIvory))
								.Text(FText::FromString(TEXT("APPLY NOW")))
							]
						]
						+ SHorizontalBox::Slot()
						.FillWidth(1.0f)
						[
							SNew(SButton)
							.ButtonStyle(&AmityMenuStyle::GetFlatButtonStyle())
							.ButtonColorAndOpacity(FLinearColor(0.14f, 0.30f, 0.32f, 0.92f))
							.ContentPadding(FMargin(10.0f, 6.0f))
							.OnClicked_Lambda([this, Preset = Spec.Preset, Name = FString(Spec.Name)]()
							{
								if (UWorld* W = GetWorld())
								{
									if (UTricityEnvironmentSubsystem* E = W->GetSubsystem<UTricityEnvironmentSubsystem>())
									{
										if (!E->IsDirectorActive()) { E->ActivateDirector(); }
										E->TransitionToPreset(Preset, 6.0f);
										StatusBannerMessage = FString::Printf(TEXT("Smooth 6s weather transition started -> %s."), *Name);
										RequestRebuildMenu();
									}
								}
								return FReply::Handled();
							})
							[
								SNew(STextBlock)
								.Font(FCoreStyle::GetDefaultFontStyle("Bold", 9))
								.ColorAndOpacity(FSlateColor(AmityMenuStyle::WarmIvory))
								.Text(FText::FromString(TEXT("6s BLEND")))
							]
						]
					]
				]
			];
	};

	auto MakeTractionBtn = [this, ActiveTraction, bActive](const FString& Label, ETricitySurfaceTractionMode Mode) -> TSharedRef<SWidget>
	{
		const bool bSel = (bActive && ActiveTraction == Mode);
		return SNew(SButton)
			.ButtonStyle(&AmityMenuStyle::GetFlatButtonStyle())
			.ButtonColorAndOpacity(bSel ? AmityMenuStyle::MutedTeal : AmityMenuStyle::SlateCard)
			.ContentPadding(FMargin(12.0f, 7.0f))
			.OnClicked_Lambda([this, Mode, Label]()
			{
				if (UWorld* W = GetWorld())
				{
					if (UTricityEnvironmentSubsystem* E = W->GetSubsystem<UTricityEnvironmentSubsystem>())
					{
						if (!E->IsDirectorActive()) { E->ActivateDirector(); }
						E->SetSurfaceTractionMode(Mode);
						StatusBannerMessage = FString::Printf(TEXT("Physical Chaos tyre traction set to: %s (decoupled from visuals)."), *Label);
						RequestRebuildMenu();
					}
				}
				return FReply::Handled();
			})
			[
				SNew(STextBlock)
				.Font(FCoreStyle::GetDefaultFontStyle("Bold", 9))
				.ColorAndOpacity(FSlateColor(bSel ? AmityMenuStyle::MidnightNavy : AmityMenuStyle::WarmIvory))
				.Text(FText::FromString(Label))
			];
	};

	return SNew(SVerticalBox)

		// Top Status Banner for Environment Director
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(0.0f, 0.0f, 0.0f, 14.0f)
		[
			SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
			.BorderBackgroundColor(AmityMenuStyle::Graphite)
			.Padding(FMargin(16.0f, 12.0f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.FillWidth(1.0f)
				.VAlign(VAlign_Center)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot()
					.AutoHeight()
					[
						SNew(STextBlock)
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 12))
						.ColorAndOpacity(FSlateColor(bActive ? AmityMenuStyle::MutedTeal : AmityMenuStyle::SunsetAmber))
						.Text(FText::FromString(bActive
							? FString::Printf(TEXT("TRICITY ENVIRONMENT DIRECTOR: ACTIVE  ·  %s  ·  %.1fh"),
								*UTricityEnvironmentSubsystem::GetPresetName(ActivePreset).ToUpper(), CurState.TimeOfDayHours)
							: TEXT("TRICITY ENVIRONMENT DIRECTOR: STANDBY ON THIS MAP")))
					]
					+ SVerticalBox::Slot()
					.AutoHeight()
					.Padding(0.0f, 2.0f, 0.0f, 0.0f)
					[
						SNew(STextBlock)
						.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
						.ColorAndOpacity(FSlateColor(AmityMenuStyle::MutedIvory))
						.Text(FText::FromString(bActive
							? FString::Printf(TEXT("Road Wetness: %.0f%%  |  Puddles: %.0f%%  |  Physical Traction: %s"),
								Env->GetCurrentRoadWetness() * 100.0f, Env->GetCurrentPuddleIntensity() * 100.0f,
								*UTricityEnvironmentSubsystem::GetTractionModeName(ActiveTraction))
							: TEXT("Click any preset below to activate live weather here, or launch Tricity Environment Lab for full outdoor lighting & rain tests.")))
					]
				]

				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				.Padding(10.0f, 0.0f, 0.0f, 0.0f)
				[
					!EnvLabMap.IsEmpty()
					? StaticCastSharedRef<SWidget>(
						SNew(SButton)
						.ButtonStyle(&AmityMenuStyle::GetFlatButtonStyle())
						.ButtonColorAndOpacity(AmityMenuStyle::SunsetAmber)
						.ContentPadding(FMargin(14.0f, 8.0f))
						.OnClicked_Lambda([this, EnvLabMap]()
						{
							LoadSelectedMap(EnvLabMap, TEXT("Tricity Environment Lab"));
							return FReply::Handled();
						})
						[
							SNew(STextBlock)
							.Font(FCoreStyle::GetDefaultFontStyle("Bold", 9))
							.ColorAndOpacity(FSlateColor(AmityMenuStyle::MidnightNavy))
							.Text(FText::FromString(TEXT("LOAD ENVIRONMENT LAB")))
						])
					: SNullWidget::NullWidget
				]
			]
		]

		// 3x2 Weather Preset Grid
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(0.0f, 0.0f, 0.0f, 10.0f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0.0f, 0.0f, 10.0f, 0.0f) [ MakeWeatherCard(WeatherSpecs[0]) ]
			+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0.0f, 0.0f, 10.0f, 0.0f) [ MakeWeatherCard(WeatherSpecs[1]) ]
			+ SHorizontalBox::Slot().FillWidth(1.0f) [ MakeWeatherCard(WeatherSpecs[2]) ]
		]
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(0.0f, 0.0f, 0.0f, 16.0f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0.0f, 0.0f, 10.0f, 0.0f) [ MakeWeatherCard(WeatherSpecs[3]) ]
			+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0.0f, 0.0f, 10.0f, 0.0f) [ MakeWeatherCard(WeatherSpecs[4]) ]
			+ SHorizontalBox::Slot().FillWidth(1.0f) [ MakeWeatherCard(WeatherSpecs[5]) ]
		]

		// Time of Day & Physical Chaos Traction Strip
		+ SVerticalBox::Slot()
		.AutoHeight()
		[
			SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
			.BorderBackgroundColor(AmityMenuStyle::Graphite)
			.Padding(FMargin(16.0f, 12.0f))
			[
				SNew(SHorizontalBox)

				// Time of Day
				+ SHorizontalBox::Slot()
				.FillWidth(1.0f)
				.Padding(0.0f, 0.0f, 20.0f, 0.0f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot()
					.AutoHeight()
					.Padding(0.0f, 0.0f, 0.0f, 6.0f)
					[
						SNew(STextBlock)
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 10))
						.ColorAndOpacity(FSlateColor(AmityMenuStyle::SunsetAmber))
						.Text(FText::FromString(TEXT("TIME OF DAY & STORM EFFECTS")))
					]
					+ SVerticalBox::Slot()
					.AutoHeight()
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().Padding(0.0f, 0.0f, 6.0f, 0.0f)
						[
							SNew(SButton)
							.ButtonStyle(&AmityMenuStyle::GetFlatButtonStyle())
							.ButtonColorAndOpacity(AmityMenuStyle::SlateCard)
							.ContentPadding(FMargin(12.0f, 7.0f))
							.OnClicked_Lambda([this]()
							{
								if (UWorld* W = GetWorld()) { if (UTricityEnvironmentSubsystem* E = W->GetSubsystem<UTricityEnvironmentSubsystem>()) { if (!E->IsDirectorActive()) E->ActivateDirector(); E->SetTimeOfDay(7.0f); StatusBannerMessage = TEXT("Time of Day set to 07:00 Morning."); RequestRebuildMenu(); } }
								return FReply::Handled();
							})
							[ SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold", 9)).ColorAndOpacity(AmityMenuStyle::WarmIvory).Text(FText::FromString(TEXT("07:00 DAWN"))) ]
						]
						+ SHorizontalBox::Slot().AutoWidth().Padding(0.0f, 0.0f, 6.0f, 0.0f)
						[
							SNew(SButton)
							.ButtonStyle(&AmityMenuStyle::GetFlatButtonStyle())
							.ButtonColorAndOpacity(AmityMenuStyle::SlateCard)
							.ContentPadding(FMargin(12.0f, 7.0f))
							.OnClicked_Lambda([this]()
							{
								if (UWorld* W = GetWorld()) { if (UTricityEnvironmentSubsystem* E = W->GetSubsystem<UTricityEnvironmentSubsystem>()) { if (!E->IsDirectorActive()) E->ActivateDirector(); E->SetTimeOfDay(12.5f); StatusBannerMessage = TEXT("Time of Day set to 12:30 Midday."); RequestRebuildMenu(); } }
								return FReply::Handled();
							})
							[ SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold", 9)).ColorAndOpacity(AmityMenuStyle::WarmIvory).Text(FText::FromString(TEXT("12:30 NOON"))) ]
						]
						+ SHorizontalBox::Slot().AutoWidth().Padding(0.0f, 0.0f, 6.0f, 0.0f)
						[
							SNew(SButton)
							.ButtonStyle(&AmityMenuStyle::GetFlatButtonStyle())
							.ButtonColorAndOpacity(AmityMenuStyle::SlateCard)
							.ContentPadding(FMargin(12.0f, 7.0f))
							.OnClicked_Lambda([this]()
							{
								if (UWorld* W = GetWorld()) { if (UTricityEnvironmentSubsystem* E = W->GetSubsystem<UTricityEnvironmentSubsystem>()) { if (!E->IsDirectorActive()) E->ActivateDirector(); E->SetTimeOfDay(17.75f); StatusBannerMessage = TEXT("Time of Day set to 17:45 Golden Hour."); RequestRebuildMenu(); } }
								return FReply::Handled();
							})
							[ SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold", 9)).ColorAndOpacity(AmityMenuStyle::WarmIvory).Text(FText::FromString(TEXT("17:45 GOLDEN"))) ]
						]
						+ SHorizontalBox::Slot().AutoWidth()
						[
							SNew(SButton)
							.ButtonStyle(&AmityMenuStyle::GetFlatButtonStyle())
							.ButtonColorAndOpacity(FLinearColor(0.24f, 0.28f, 0.38f, 1.0f))
							.ContentPadding(FMargin(12.0f, 7.0f))
							.OnClicked_Lambda([this]()
							{
								if (UWorld* W = GetWorld()) { if (UTricityEnvironmentSubsystem* E = W->GetSubsystem<UTricityEnvironmentSubsystem>()) { if (!E->IsDirectorActive()) E->ActivateDirector(); E->TriggerThunderStrike(true); StatusBannerMessage = TEXT("Triggered close lightning & thunder strike."); RequestRebuildMenu(); } }
								return FReply::Handled();
							})
							[ SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold", 9)).ColorAndOpacity(AmityMenuStyle::SunsetAmber).Text(FText::FromString(TEXT("THUNDER STRIKE"))) ]
						]
					]
				]

				// Decoupled Physical Chaos Tyre Traction
				+ SHorizontalBox::Slot()
				.FillWidth(1.0f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot()
					.AutoHeight()
					.Padding(0.0f, 0.0f, 0.0f, 6.0f)
					[
						SNew(STextBlock)
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 10))
						.ColorAndOpacity(FSlateColor(AmityMenuStyle::MutedTeal))
						.Text(FText::FromString(TEXT("PHYSICAL VEHICLE TRACTION (SEPARATE FROM VISUALS)")))
					]
					+ SVerticalBox::Slot()
					.AutoHeight()
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0.0f, 0.0f, 5.0f, 0.0f) [ MakeTractionBtn(TEXT("DRY"), ETricitySurfaceTractionMode::Dry) ]
						+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0.0f, 0.0f, 5.0f, 0.0f) [ MakeTractionBtn(TEXT("DAMP"), ETricitySurfaceTractionMode::Damp) ]
						+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0.0f, 0.0f, 5.0f, 0.0f) [ MakeTractionBtn(TEXT("WET"), ETricitySurfaceTractionMode::Wet) ]
						+ SHorizontalBox::Slot().FillWidth(1.0f) [ MakeTractionBtn(TEXT("STANDING WATER"), ETricitySurfaceTractionMode::StandingWater) ]
					]
				]
			]
		];
}

// ============================================================================
// TAB 2 — GRAPHICS & DISPLAY (All Existing Controls Restyled in Tricity V1)
// ============================================================================
TSharedRef<SWidget> UAmityStartMenu::BuildSettingRow(
	const FString& Label,
	const FString& ValueText,
	const FString& HintText,
	TFunction<void()> OnPrev,
	TFunction<void()> OnNext)
{
	return SNew(SBorder)
		.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
		.BorderBackgroundColor(AmityMenuStyle::Graphite)
		.Padding(FMargin(14.0f, 8.0f))
		[
			SNew(SHorizontalBox)

			+ SHorizontalBox::Slot()
			.FillWidth(1.0f)
			.VAlign(VAlign_Center)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					SNew(STextBlock)
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 11))
					.ColorAndOpacity(FSlateColor(AmityMenuStyle::WarmIvory))
					.Text(FText::FromString(Label))
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					SNew(STextBlock)
					.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
					.ColorAndOpacity(FSlateColor(AmityMenuStyle::MutedIvory))
					.Text(FText::FromString(HintText))
				]
			]

			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			[
				SNew(SButton)
				.ButtonStyle(&AmityMenuStyle::GetFlatButtonStyle())
				.ButtonColorAndOpacity(AmityMenuStyle::SlateCard)
				.ContentPadding(FMargin(12.0f, 5.0f))
				.OnClicked_Lambda([OnPrev]() { if (OnPrev) { OnPrev(); } return FReply::Handled(); })
				[
					SNew(STextBlock)
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 11))
					.ColorAndOpacity(FSlateColor(AmityMenuStyle::WarmIvory))
					.Text(FText::FromString(TEXT("‹")))
				]
			]

			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(6.0f, 0.0f)
			[
				SNew(SBox)
				.WidthOverride(196.0f)
				.HAlign(HAlign_Center)
				[
					SNew(STextBlock)
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 11))
					.ColorAndOpacity(FSlateColor(AmityMenuStyle::SunsetAmber))
					.Text(FText::FromString(ValueText))
				]
			]

			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			[
				SNew(SButton)
				.ButtonStyle(&AmityMenuStyle::GetFlatButtonStyle())
				.ButtonColorAndOpacity(AmityMenuStyle::SlateCard)
				.ContentPadding(FMargin(12.0f, 5.0f))
				.OnClicked_Lambda([OnNext]() { if (OnNext) { OnNext(); } return FReply::Handled(); })
				[
					SNew(STextBlock)
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 11))
					.ColorAndOpacity(FSlateColor(AmityMenuStyle::WarmIvory))
					.Text(FText::FromString(TEXT("›")))
				]
			]
		];
}

TSharedRef<SWidget> UAmityStartMenu::BuildGraphicsTab()
{
	const FSlateFontInfo SmallBtnFont = FCoreStyle::GetDefaultFontStyle("Bold", 10);

	auto MakePresetBtn = [this, SmallBtnFont](const FString& Label, EAmityGraphicsPreset Preset) -> TSharedRef<SWidget>
	{
		const bool bActive = (WorkingConfig.Preset == Preset);
		return SNew(SButton)
			.ButtonStyle(&AmityMenuStyle::GetFlatButtonStyle())
			.ButtonColorAndOpacity(bActive ? AmityMenuStyle::SunsetAmber : AmityMenuStyle::Graphite)
			.ContentPadding(FMargin(12.0f, 9.0f))
			.OnClicked_Lambda([this, Preset]()
			{
				ApplyPresetFromMenu(Preset);
				return FReply::Handled();
			})
			[
				SNew(STextBlock)
				.Font(SmallBtnFont)
				.ColorAndOpacity(FSlateColor(bActive ? AmityMenuStyle::MidnightNavy : AmityMenuStyle::WarmIvory))
				.Text(FText::FromString(Label))
			];
	};

	static const int32 ResSteps[7] = { 50, 60, 70, 75, 85, 90, 100 };
	static const int32 FpsSteps[5] = { 30, 60, 90, 120, 0 };

	auto StepRes = [this](int32 Delta)
	{
		int32 BestIdx = 4;
		for (int32 i = 0; i < 7; ++i)
		{
			if (ResSteps[i] == WorkingConfig.ResolutionScalePct) { BestIdx = i; break; }
		}
		WorkingConfig.ResolutionScalePct = ResSteps[FMath::Clamp(BestIdx + Delta, 0, 6)];
		ApplyWorkingConfig(false, FString::Printf(TEXT("Resolution Scale set to %d%% (live preview)."), WorkingConfig.ResolutionScalePct));
	};

	auto StepFps = [this](int32 Delta)
	{
		int32 BestIdx = 1;
		for (int32 i = 0; i < 5; ++i)
		{
			if (FpsSteps[i] == WorkingConfig.FrameRateCap) { BestIdx = i; break; }
		}
		WorkingConfig.FrameRateCap = FpsSteps[(BestIdx + Delta + 5) % 5];
		ApplyWorkingConfig(false, FString::Printf(TEXT("FPS Cap set to %s."), *AmityMenuStyle::FpsCapLabel(WorkingConfig.FrameRateCap)));
	};

	return SNew(SVerticalBox)

		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(0.0f, 0.0f, 0.0f, 12.0f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0.0f, 0.0f, 6.0f, 0.0f) [ MakePresetBtn(TEXT("ULTRA PERF"), EAmityGraphicsPreset::UltraPerformance) ]
			+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0.0f, 0.0f, 6.0f, 0.0f) [ MakePresetBtn(TEXT("LOW"), EAmityGraphicsPreset::Low) ]
			+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0.0f, 0.0f, 6.0f, 0.0f) [ MakePresetBtn(TEXT("MEDIUM (SMOOTH)"), EAmityGraphicsPreset::Medium) ]
			+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0.0f, 0.0f, 6.0f, 0.0f) [ MakePresetBtn(TEXT("HIGH"), EAmityGraphicsPreset::High) ]
			+ SHorizontalBox::Slot().FillWidth(1.0f) [ MakePresetBtn(TEXT("EPIC"), EAmityGraphicsPreset::Epic) ]
		]

		+ SVerticalBox::Slot()
		.FillHeight(1.0f)
		[
			SNew(SScrollBox)

			+ SScrollBox::Slot().Padding(0.0f, 2.0f)
			[
				BuildSettingRow(
					TEXT("Resolution Scale"),
					FString::Printf(TEXT("%d%%"), WorkingConfig.ResolutionScalePct),
					TEXT("Reduces pixel shader GPU load directly; 75-85% recommended for smooth open-world."),
					[StepRes]() { StepRes(-1); },
					[StepRes]() { StepRes(+1); })
			]

			+ SScrollBox::Slot().Padding(0.0f, 2.0f)
			[
				BuildSettingRow(
					TEXT("Global Illumination & Reflections"),
					AmityMenuStyle::GIModeLabel(WorkingConfig.GIMode),
					TEXT("Lumen GI + Lumen Reflections is the #1 GPU frame-time & stutter driver on 8GB GPUs."),
					[this]()
					{
						WorkingConfig.GIMode = static_cast<EAmityGIMode>((static_cast<int32>(WorkingConfig.GIMode) + 2) % 3);
						ApplyWorkingConfig(false, FString::Printf(TEXT("GI Mode set to %s."), *AmityMenuStyle::GIModeLabel(WorkingConfig.GIMode)));
					},
					[this]()
					{
						WorkingConfig.GIMode = static_cast<EAmityGIMode>((static_cast<int32>(WorkingConfig.GIMode) + 1) % 3);
						ApplyWorkingConfig(false, FString::Printf(TEXT("GI Mode set to %s."), *AmityMenuStyle::GIModeLabel(WorkingConfig.GIMode)));
					})
			]

			+ SScrollBox::Slot().Padding(0.0f, 2.0f)
			[
				BuildSettingRow(
					TEXT("Virtual Shadow Maps (VSM)"),
					WorkingConfig.bVirtualShadowMaps ? TEXT("On (Heavy Streaming)") : TEXT("Off (Cascade - Smooth)"),
					TEXT("Turning VSM Off eliminates shadow-page invalidation hitches when streaming Tricity cells."),
					[this]() { WorkingConfig.bVirtualShadowMaps = !WorkingConfig.bVirtualShadowMaps; ApplyWorkingConfig(false, TEXT("Toggled Virtual Shadow Maps.")); },
					[this]() { WorkingConfig.bVirtualShadowMaps = !WorkingConfig.bVirtualShadowMaps; ApplyWorkingConfig(false, TEXT("Toggled Virtual Shadow Maps.")); })
			]

			+ SScrollBox::Slot().Padding(0.0f, 2.0f)
			[
				BuildSettingRow(
					TEXT("Shadow Quality"),
					AmityMenuStyle::QualityLevelLabel(WorkingConfig.ShadowQuality),
					TEXT("Controls shadow map resolution and cascade distance."),
					[this]() { WorkingConfig.ShadowQuality = FMath::Clamp(WorkingConfig.ShadowQuality - 1, 0, 3); ApplyWorkingConfig(false, TEXT("Updated Shadow Quality.")); },
					[this]() { WorkingConfig.ShadowQuality = FMath::Clamp(WorkingConfig.ShadowQuality + 1, 0, 3); ApplyWorkingConfig(false, TEXT("Updated Shadow Quality.")); })
			]

			+ SScrollBox::Slot().Padding(0.0f, 2.0f)
			[
				BuildSettingRow(
					TEXT("Anti-Aliasing"),
					AmityMenuStyle::AAModeLabel(WorkingConfig.AAMode),
					TEXT("FXAA/TAA keep GPU frame times low; TSR adds upscaling cost."),
					[this]()
					{
						WorkingConfig.AAMode = static_cast<EAmityAAMode>((static_cast<int32>(WorkingConfig.AAMode) + 3) % 4);
						ApplyWorkingConfig(false, FString::Printf(TEXT("Anti-Aliasing set to %s."), *AmityMenuStyle::AAModeLabel(WorkingConfig.AAMode)));
					},
					[this]()
					{
						WorkingConfig.AAMode = static_cast<EAmityAAMode>((static_cast<int32>(WorkingConfig.AAMode) + 1) % 4);
						ApplyWorkingConfig(false, FString::Printf(TEXT("Anti-Aliasing set to %s."), *AmityMenuStyle::AAModeLabel(WorkingConfig.AAMode)));
					})
			]

			+ SScrollBox::Slot().Padding(0.0f, 2.0f)
			[
				BuildSettingRow(
					TEXT("View Distance"),
					AmityMenuStyle::QualityLevelLabel(WorkingConfig.ViewDistanceQuality),
					TEXT("Controls draw-distance cull scale across 1,250+ Tricity building & road actors."),
					[this]() { WorkingConfig.ViewDistanceQuality = FMath::Clamp(WorkingConfig.ViewDistanceQuality - 1, 0, 3); ApplyWorkingConfig(false, TEXT("Updated View Distance.")); },
					[this]() { WorkingConfig.ViewDistanceQuality = FMath::Clamp(WorkingConfig.ViewDistanceQuality + 1, 0, 3); ApplyWorkingConfig(false, TEXT("Updated View Distance.")); })
			]

			+ SScrollBox::Slot().Padding(0.0f, 2.0f)
			[
				BuildSettingRow(
					TEXT("Textures & VRAM Pool"),
					AmityMenuStyle::TexturePoolLabel(WorkingConfig.TextureQuality),
					TEXT("Fixes default 1000MB pool thrashing on 8GB VRAM GPUs (raises pool to 1.5 - 4.5 GB)."),
					[this]() { WorkingConfig.TextureQuality = FMath::Clamp(WorkingConfig.TextureQuality - 1, 0, 3); ApplyWorkingConfig(false, TEXT("Updated Texture & VRAM Pool.")); },
					[this]() { WorkingConfig.TextureQuality = FMath::Clamp(WorkingConfig.TextureQuality + 1, 0, 3); ApplyWorkingConfig(false, TEXT("Updated Texture & VRAM Pool.")); })
			]

			+ SScrollBox::Slot().Padding(0.0f, 2.0f)
			[
				BuildSettingRow(
					TEXT("Post-Process & Effects"),
					FString::Printf(TEXT("%s / %s"), *AmityMenuStyle::QualityLevelLabel(WorkingConfig.PostProcessQuality), *AmityMenuStyle::QualityLevelLabel(WorkingConfig.EffectsQuality)),
					TEXT("Controls bloom, ambient occlusion, and particle/effect shader budgets."),
					[this]() { WorkingConfig.PostProcessQuality = FMath::Clamp(WorkingConfig.PostProcessQuality - 1, 0, 3); WorkingConfig.EffectsQuality = WorkingConfig.PostProcessQuality; ApplyWorkingConfig(false, TEXT("Updated Post-Process & Effects.")); },
					[this]() { WorkingConfig.PostProcessQuality = FMath::Clamp(WorkingConfig.PostProcessQuality + 1, 0, 3); WorkingConfig.EffectsQuality = WorkingConfig.PostProcessQuality; ApplyWorkingConfig(false, TEXT("Updated Post-Process & Effects.")); })
			]

			+ SScrollBox::Slot().Padding(0.0f, 2.0f)
			[
				BuildSettingRow(
					TEXT("Volumetric Fog"),
					WorkingConfig.bVolumetricFog ? TEXT("On") : TEXT("Off (Faster)"),
					TEXT("Disabling volumetric fog saves 1-3 ms GPU time outdoors."),
					[this]() { WorkingConfig.bVolumetricFog = !WorkingConfig.bVolumetricFog; ApplyWorkingConfig(false, TEXT("Toggled Volumetric Fog.")); },
					[this]() { WorkingConfig.bVolumetricFog = !WorkingConfig.bVolumetricFog; ApplyWorkingConfig(false, TEXT("Toggled Volumetric Fog.")); })
			]

			+ SScrollBox::Slot().Padding(0.0f, 2.0f)
			[
				BuildSettingRow(
					TEXT("VSync"),
					WorkingConfig.bVSync ? TEXT("On") : TEXT("Off"),
					TEXT("Synchronises present to monitor refresh to eliminate tearing."),
					[this]() { WorkingConfig.bVSync = !WorkingConfig.bVSync; ApplyWorkingConfig(false, TEXT("Toggled VSync.")); },
					[this]() { WorkingConfig.bVSync = !WorkingConfig.bVSync; ApplyWorkingConfig(false, TEXT("Toggled VSync.")); })
			]

			+ SScrollBox::Slot().Padding(0.0f, 2.0f)
			[
				BuildSettingRow(
					TEXT("Frame Rate Limit"),
					AmityMenuStyle::FpsCapLabel(WorkingConfig.FrameRateCap),
					TEXT("Capping FPS (e.g. 60) reduces GPU thermal throttling and flattens frame pacing."),
					[StepFps]() { StepFps(-1); },
					[StepFps]() { StepFps(+1); })
			]
		]

		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(0.0f, 12.0f, 0.0f, 0.0f)
		[
			SNew(SHorizontalBox)

			+ SHorizontalBox::Slot()
			.AutoWidth()
			.Padding(0.0f, 0.0f, 10.0f, 0.0f)
			[
				SNew(SButton)
				.ButtonStyle(&AmityMenuStyle::GetFlatButtonStyle())
				.ButtonColorAndOpacity(AmityMenuStyle::SunsetAmber)
				.ContentPadding(FMargin(20.0f, 9.0f))
				.OnClicked_Lambda([this]()
				{
					if (UWorld* W = GetWorld())
					{
						if (UGameInstance* GI = W->GetGameInstance())
						{
							if (UAmityGraphicsSettingsSubsystem* Gfx = GI->GetSubsystem<UAmityGraphicsSettingsSubsystem>())
							{
								Gfx->ApplyConfig(WorkingConfig, true);
								StatusBannerMessage = TEXT("Graphics settings saved to Saved/Config/AmityGraphics.json.");
								RequestRebuildMenu();
							}
						}
					}
					return FReply::Handled();
				})
				[
					SNew(STextBlock)
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 10))
					.ColorAndOpacity(FSlateColor(AmityMenuStyle::MidnightNavy))
					.Text(FText::FromString(TEXT("SAVE SETTINGS TO DISK")))
				]
			]

			+ SHorizontalBox::Slot()
			.AutoWidth()
			[
				SNew(SButton)
				.ButtonStyle(&AmityMenuStyle::GetFlatButtonStyle())
				.ButtonColorAndOpacity(AmityMenuStyle::SlateCard)
				.ContentPadding(FMargin(18.0f, 9.0f))
				.OnClicked_Lambda([this]() { ApplyPresetFromMenu(EAmityGraphicsPreset::Medium); return FReply::Handled(); })
				[
					SNew(STextBlock)
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 10))
					.ColorAndOpacity(FSlateColor(AmityMenuStyle::WarmIvory))
					.Text(FText::FromString(TEXT("RESET TO RECOMMENDED MEDIUM")))
				]
			]
		];
}

// ============================================================================
// TAB 3 — LIVE GPU BENCHMARK
// ============================================================================
TSharedRef<SWidget> UAmityStartMenu::BuildBenchmarkTab()
{
	UWorld* World = GetWorld();
	UAmityPerfBenchmarkSubsystem* Bench = World ? World->GetSubsystem<UAmityPerfBenchmarkSubsystem>() : nullptr;
	const bool bRunning = Bench && Bench->IsBenchmarkRunning();
	const FAmityBenchmarkReport Report = Bench ? Bench->GetLastReport() : FAmityBenchmarkReport();
	const FString ExportPath = Bench ? Bench->GetLastExportPath() : FString();

	TSharedRef<SVerticalBox> ResultsList = SNew(SVerticalBox);

	const FSlateFontInfo ColFont = FCoreStyle::GetDefaultFontStyle("Bold", 9);
	const FSlateFontInfo RowFont = FCoreStyle::GetDefaultFontStyle("Regular", 9);

	ResultsList->AddSlot()
		.AutoHeight()
		.Padding(0.0f, 0.0f, 0.0f, 4.0f)
		[
			SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
			.BorderBackgroundColor(AmityMenuStyle::SlateCard)
			.Padding(FMargin(12.0f, 8.0f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.4f) [ SNew(STextBlock).Font(ColFont).ColorAndOpacity(AmityMenuStyle::SunsetAmber).Text(FText::FromString(TEXT("PRESET"))) ]
				+ SHorizontalBox::Slot().FillWidth(0.8f) [ SNew(STextBlock).Font(ColFont).ColorAndOpacity(AmityMenuStyle::SunsetAmber).Text(FText::FromString(TEXT("AVG FPS"))) ]
				+ SHorizontalBox::Slot().FillWidth(0.8f) [ SNew(STextBlock).Font(ColFont).ColorAndOpacity(AmityMenuStyle::SunsetAmber).Text(FText::FromString(TEXT("1% LOW"))) ]
				+ SHorizontalBox::Slot().FillWidth(0.8f) [ SNew(STextBlock).Font(ColFont).ColorAndOpacity(AmityMenuStyle::SunsetAmber).Text(FText::FromString(TEXT("GPU ms"))) ]
				+ SHorizontalBox::Slot().FillWidth(0.8f) [ SNew(STextBlock).Font(ColFont).ColorAndOpacity(AmityMenuStyle::SunsetAmber).Text(FText::FromString(TEXT("FRAME"))) ]
				+ SHorizontalBox::Slot().FillWidth(0.8f) [ SNew(STextBlock).Font(ColFont).ColorAndOpacity(AmityMenuStyle::SunsetAmber).Text(FText::FromString(TEXT("MAX ms"))) ]
				+ SHorizontalBox::Slot().FillWidth(0.9f) [ SNew(STextBlock).Font(ColFont).ColorAndOpacity(AmityMenuStyle::SunsetAmber).Text(FText::FromString(TEXT("HITCH >33/50"))) ]
				+ SHorizontalBox::Slot().FillWidth(0.8f) [ SNew(STextBlock).Font(ColFont).ColorAndOpacity(AmityMenuStyle::SunsetAmber).Text(FText::FromString(TEXT("VRAM"))) ]
				+ SHorizontalBox::Slot().FillWidth(1.5f) [ SNew(STextBlock).Font(ColFont).ColorAndOpacity(AmityMenuStyle::SunsetAmber).Text(FText::FromString(TEXT("DIAGNOSIS"))) ]
			]
		];

	if (Report.Results.IsEmpty())
	{
		ResultsList->AddSlot()
			.AutoHeight()
			.Padding(0.0f, 18.0f)
			[
				SNew(SBorder)
				.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
				.BorderBackgroundColor(AmityMenuStyle::Graphite)
				.Padding(FMargin(16.0f, 16.0f))
				[
					SNew(STextBlock)
					.Font(FCoreStyle::GetDefaultFontStyle("Regular", 11))
					.ColorAndOpacity(FSlateColor(AmityMenuStyle::MutedIvory))
					.Text(FText::FromString(TEXT("No benchmark results yet. Click 'RUN CURRENT PRESET (6s)' or 'RUN FULL 5-PRESET SWEEP' above to profile live GPU frame time, 1% Low FPS, VRAM, and hitches.")))
					.AutoWrapText(true)
				]
			];
	}
	else
	{
		for (const FAmityBenchmarkResult& R : Report.Results)
		{
			const FLinearColor FpsColor = (R.AvgFps >= 55.0 && R.OnePercentLowFps >= 35.0)
				? AmityMenuStyle::StatusGreen
				: (R.AvgFps >= 30.0 ? AmityMenuStyle::SunsetAmber : AmityMenuStyle::AlertRed);

			ResultsList->AddSlot()
				.AutoHeight()
				.Padding(0.0f, 2.0f)
				[
					SNew(SBorder)
					.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
					.BorderBackgroundColor(AmityMenuStyle::Graphite)
					.Padding(FMargin(12.0f, 8.0f))
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.4f) [ SNew(STextBlock).Font(ColFont).ColorAndOpacity(AmityMenuStyle::WarmIvory).Text(FText::FromString(R.PresetName)) ]
						+ SHorizontalBox::Slot().FillWidth(0.8f) [ SNew(STextBlock).Font(ColFont).ColorAndOpacity(FpsColor).Text(FText::FromString(FString::Printf(TEXT("%.1f"), R.AvgFps))) ]
						+ SHorizontalBox::Slot().FillWidth(0.8f) [ SNew(STextBlock).Font(RowFont).ColorAndOpacity(FpsColor).Text(FText::FromString(FString::Printf(TEXT("%.1f"), R.OnePercentLowFps))) ]
						+ SHorizontalBox::Slot().FillWidth(0.8f) [ SNew(STextBlock).Font(RowFont).ColorAndOpacity(AmityMenuStyle::WarmIvory).Text(FText::FromString(FString::Printf(TEXT("%.1f"), R.AvgGpuMs))) ]
						+ SHorizontalBox::Slot().FillWidth(0.8f) [ SNew(STextBlock).Font(RowFont).ColorAndOpacity(AmityMenuStyle::WarmIvory).Text(FText::FromString(FString::Printf(TEXT("%.1f"), R.AvgFrameMs))) ]
						+ SHorizontalBox::Slot().FillWidth(0.8f) [ SNew(STextBlock).Font(RowFont).ColorAndOpacity(AmityMenuStyle::MutedIvory).Text(FText::FromString(FString::Printf(TEXT("%.1f"), R.MaxFrameMs))) ]
						+ SHorizontalBox::Slot().FillWidth(0.9f) [ SNew(STextBlock).Font(RowFont).ColorAndOpacity(R.HitchesOver50ms > 0 ? AmityMenuStyle::AlertRed : AmityMenuStyle::MutedIvory).Text(FText::FromString(FString::Printf(TEXT("%d / %d"), R.HitchesOver33ms, R.HitchesOver50ms))) ]
						+ SHorizontalBox::Slot().FillWidth(0.8f) [ SNew(STextBlock).Font(RowFont).ColorAndOpacity(AmityMenuStyle::MutedIvory).Text(FText::FromString(FString::Printf(TEXT("%.0fMB"), R.VramUsedMb))) ]
						+ SHorizontalBox::Slot().FillWidth(1.5f) [ SNew(STextBlock).Font(RowFont).ColorAndOpacity(AmityMenuStyle::MutedIvory).Text(FText::FromString(R.BottleneckDiagnosis)) ]
					]
				];
		}
	}

	return SNew(SVerticalBox)

		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(0.0f, 0.0f, 0.0f, 12.0f)
		[
			SNew(SHorizontalBox)

			+ SHorizontalBox::Slot()
			.AutoWidth()
			.Padding(0.0f, 0.0f, 10.0f, 0.0f)
			[
				SNew(SButton)
				.ButtonStyle(&AmityMenuStyle::GetFlatButtonStyle())
				.IsEnabled(!bRunning)
				.ButtonColorAndOpacity(AmityMenuStyle::MutedTeal)
				.ContentPadding(FMargin(16.0f, 10.0f))
				.OnClicked_Lambda([this]()
				{
					if (UWorld* W = GetWorld())
					{
						if (UAmityPerfBenchmarkSubsystem* B = W->GetSubsystem<UAmityPerfBenchmarkSubsystem>())
						{
							bReopenMenuAfterBenchmark = true;
							HideMenu();
							B->StartSinglePresetBenchmark(6.0f, true);
						}
					}
					return FReply::Handled();
				})
				[
					SNew(STextBlock)
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 10))
					.ColorAndOpacity(FSlateColor(AmityMenuStyle::MidnightNavy))
					.Text(FText::FromString(TEXT("RUN CURRENT PRESET (6s)")))
				]
			]

			+ SHorizontalBox::Slot()
			.AutoWidth()
			.Padding(0.0f, 0.0f, 10.0f, 0.0f)
			[
				SNew(SButton)
				.ButtonStyle(&AmityMenuStyle::GetFlatButtonStyle())
				.IsEnabled(!bRunning)
				.ButtonColorAndOpacity(AmityMenuStyle::SunsetAmber)
				.ContentPadding(FMargin(16.0f, 10.0f))
				.OnClicked_Lambda([this]()
				{
					if (UWorld* W = GetWorld())
					{
						if (UAmityPerfBenchmarkSubsystem* B = W->GetSubsystem<UAmityPerfBenchmarkSubsystem>())
						{
							bReopenMenuAfterBenchmark = true;
							HideMenu();
							B->StartAllPresetsBenchmark(6.0f, true);
						}
					}
					return FReply::Handled();
				})
				[
					SNew(STextBlock)
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 10))
					.ColorAndOpacity(FSlateColor(AmityMenuStyle::MidnightNavy))
					.Text(FText::FromString(TEXT("RUN FULL 5-PRESET SWEEP")))
				]
			]

			+ SHorizontalBox::Slot()
			.AutoWidth()
			[
				SNew(SButton)
				.ButtonStyle(&AmityMenuStyle::GetFlatButtonStyle())
				.IsEnabled(!Report.Results.IsEmpty() && !bRunning)
				.ButtonColorAndOpacity(AmityMenuStyle::SlateCard)
				.ContentPadding(FMargin(16.0f, 10.0f))
				.OnClicked_Lambda([this, Report]() { ApplyPresetFromMenu(Report.RecommendedPreset); return FReply::Handled(); })
				[
					SNew(STextBlock)
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 10))
					.ColorAndOpacity(FSlateColor(AmityMenuStyle::WarmIvory))
					.Text(FText::FromString(FString::Printf(
						TEXT("APPLY RECOMMENDED (%s)"),
						*UAmityGraphicsSettingsSubsystem::GetPresetDisplayName(Report.RecommendedPreset).ToUpper())))
				]
			]
		]

		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(0.0f, 0.0f, 0.0f, 10.0f)
		[
			SNew(STextBlock)
			.Font(FCoreStyle::GetDefaultFontStyle("Regular", 10))
			.ColorAndOpacity(FSlateColor(AmityMenuStyle::MutedIvory))
			.Text(FText::FromString(
				Report.GpuAdapterName.IsEmpty()
				? TEXT("Menu closes automatically during benchmark sweep and reopens here with full JSON + CSV report.")
				: FString::Printf(TEXT("GPU: %s  |  Res: %s  |  Report: %s"), *Report.GpuAdapterName, *Report.Resolution, *ExportPath)))
			.AutoWrapText(true)
		]

		+ SVerticalBox::Slot()
		.FillHeight(1.0f)
		[
			SNew(SScrollBox)
			+ SScrollBox::Slot()
			[
				ResultsList
			]
		];
}

// ============================================================================
// Bottom Architectural Control Prompt Bar (Keyboard + Controller)
// ============================================================================
TSharedRef<SWidget> UAmityStartMenu::BuildBottomPromptBar()
{
	UAmitySessionState* Session = GetSessionState();
	auto MakePromptChip = [Session](const FString& IconKey, const FString& FallbackKey, const FString& Action) -> TSharedRef<SWidget>
	{
		TSharedPtr<FSlateBrush> Brush = Session ? Session->GetIconBrush(IconKey) : nullptr;
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(0.0f, 0.0f, 6.0f, 0.0f)
			[
				Brush.IsValid()
				? StaticCastSharedRef<SWidget>(
					SNew(SBox)
					.WidthOverride(20.0f)
					.HeightOverride(20.0f)
					[
						SNew(SImage).Image(Brush.Get())
					])
				: StaticCastSharedRef<SWidget>(
					SNew(SBorder)
					.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
					.BorderBackgroundColor(AmityMenuStyle::SlateCard)
					.Padding(FMargin(5.0f, 1.0f))
					[
						SNew(STextBlock)
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 8))
						.ColorAndOpacity(AmityMenuStyle::WarmIvory)
						.Text(FText::FromString(FallbackKey))
					])
			]
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(0.0f, 0.0f, 16.0f, 0.0f)
			[
				SNew(STextBlock)
				.Font(FCoreStyle::GetDefaultFontStyle("Bold", 9))
				.ColorAndOpacity(FSlateColor(AmityMenuStyle::MutedIvory))
				.Text(FText::FromString(Action))
			];
	};

	return SNew(SBorder)
		.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
		.BorderBackgroundColor(AmityMenuStyle::MidnightNavy92)
		.Padding(FMargin(44.0f, 10.0f))
		[
			SNew(SHorizontalBox)

			+ SHorizontalBox::Slot()
			.FillWidth(1.0f)
			.VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Font(FCoreStyle::GetDefaultFontStyle("Regular", 10))
				.ColorAndOpacity(FSlateColor(StatusBannerMessage.IsEmpty() ? AmityMenuStyle::MutedIvory : AmityMenuStyle::SunsetAmber))
				.Text(FText::FromString(
					StatusBannerMessage.IsEmpty()
					? TEXT("TRICITY OPEN-WORLD BUILD  ·  All existing Chaos Vehicle gameplay & Roads V2 active")
					: StatusBannerMessage))
			]

			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth() [ MakePromptChip(TEXT("KeyQ"),   TEXT("Q/E"), TEXT("SWITCH TAB")) ]
				+ SHorizontalBox::Slot().AutoWidth() [ MakePromptChip(TEXT("PadLB"),  TEXT("LB"),  TEXT("PREV")) ]
				+ SHorizontalBox::Slot().AutoWidth() [ MakePromptChip(TEXT("PadRB"),  TEXT("RB"),  TEXT("NEXT")) ]
				+ SHorizontalBox::Slot().AutoWidth() [ MakePromptChip(TEXT("KeyM"),   TEXT("M"),   TEXT("MAP")) ]
				+ SHorizontalBox::Slot().AutoWidth() [ MakePromptChip(TEXT("KeyESC"), TEXT("ESC"), TEXT("RESUME")) ]
			]
		];
}

FReply UAmityStartMenu::OnPlayClicked()
{
	HideMenu();
	return FReply::Handled();
}

FReply UAmityStartMenu::OnQuitClicked()
{
	if (UWorld* World = GetWorld())
	{
		UKismetSystemLibrary::QuitGame(World, World->GetFirstPlayerController(), EQuitPreference::Quit, false);
	}
	return FReply::Handled();
}
