// Copyright Epic Games, Inc. All Rights Reserved.
// Tricity corridor lighting calibration panel (2026-12-01). See TricityLightingPanel.h.

#include "TricityLightingPanel.h"

#include "Engine/World.h"
#include "Styling/CoreStyle.h"
#include "TricityEnvironmentSubsystem.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

namespace TricityLightingPanel
{
namespace
{
	FLinearColor Srgb(uint8 R, uint8 G, uint8 B, float A = 1.0f)
	{
		FLinearColor C = FLinearColor::FromSRGBColor(FColor(R, G, B, 255));
		C.A = A;
		return C;
	}
	// Same palette as AmityMenuStyle (Tricity Design System V1)
	const FLinearColor PanelGlass = Srgb(0x10, 0x17, 0x22, 0.84f);
	const FLinearColor RowGlass = Srgb(0x19, 0x1F, 0x29, 0.86f);
	const FLinearColor SlateCard = Srgb(0x25, 0x2D, 0x3A, 0.92f);
	const FLinearColor WarmIvory = Srgb(0xF2, 0xEB, 0xDD);
	const FLinearColor MutedIvory = Srgb(0xB8, 0xBE, 0xC8);
	const FLinearColor SunsetAmber = Srgb(0xE9, 0xAD, 0x62);
	const FLinearColor MutedTeal = Srgb(0x59, 0xB5, 0xAD);
	const FLinearColor AlertRed = Srgb(0xDC, 0x59, 0x59);

	const FButtonStyle& FlatButton()
	{
		static bool bInit = false;
		static FButtonStyle Style;
		if (!bInit)
		{
			bInit = true;
			const FSlateBrush* White = FCoreStyle::Get().GetBrush("WhiteBrush");
			Style.SetNormal(*White);
			Style.SetHovered(*White);
			Style.SetPressed(*White);
			Style.Hovered.TintColor = FSlateColor(FLinearColor(1.15f, 1.15f, 1.15f, 1.0f));
			Style.Pressed.TintColor = FSlateColor(FLinearColor(0.85f, 0.85f, 0.85f, 1.0f));
			Style.SetNormalPadding(FMargin(0.0f));
			Style.SetPressedPadding(FMargin(0.0f));
		}
		return Style;
	}

	const float ThirdStop = 1.2599210f;   // 2^(1/3)

	FString Hhmm(float Hours)
	{
		const float H = FMath::Fmod(FMath::Max(0.0f, Hours), 24.0f);
		const int32 Hh = FMath::FloorToInt(H);
		const int32 Mm = FMath::RoundToInt((H - Hh) * 60.0f) % 60;
		return FString::Printf(TEXT("%02d:%02d"), Hh, Mm);
	}

	FString ProfileLabel(ETricityLightProfile P)
	{
		switch (P)
		{
		case ETricityLightProfile::Night: return TEXT("NIGHT");
		case ETricityLightProfile::DayLegacy: return TEXT("DAY - LEGACY PRESET");
		case ETricityLightProfile::DayPhysicalB: return TEXT("DAY - PHYSICAL (B)");
		case ETricityLightProfile::DayPhysicalC: return TEXT("DAY - PHYSICAL (C)");
		case ETricityLightProfile::DayPhysicalD: return TEXT("DAY - PHYSICAL (D)");
		case ETricityLightProfile::DayPhysicalE: return TEXT("DAY - PHYSICAL (E)");
		default: return TEXT("DAY - PHYSICAL");
		}
	}
}

TSharedRef<SWidget> Build(UWorld* World, const FHost& Host)
{
	TWeakObjectPtr<UWorld> WeakWorld(World);
	UTricityEnvironmentSubsystem* Env = World ? World->GetSubsystem<UTricityEnvironmentSubsystem>() : nullptr;
	if (!Env)
	{
		return SNew(STextBlock).Text(FText::FromString(TEXT("Environment director unavailable in this world.")));
	}
	const FTricityLightCalibration C = Env->GetCalibration();
	const FTricityLightProfileValues& V = C.Active();
	const bool bActive = Env->IsCalibrationPreviewActive();
	const bool bPhysical = FTricityLightCalibration::IsPhysical(C.Profile);
	const bool bNight = C.Profile == ETricityLightProfile::Night;

	auto GetEnv = [WeakWorld]() -> UTricityEnvironmentSubsystem*
	{
		UWorld* W = WeakWorld.Get();
		return W ? W->GetSubsystem<UTricityEnvironmentSubsystem>() : nullptr;
	};
	// Every edit: copy, change, hand back (the subsystem clamps and applies immediately; the preview turns on if off).
	auto Mutate = [GetEnv, Host](TFunction<void(FTricityLightCalibration&)> Fn, const FString& Msg)
	{
		if (UTricityEnvironmentSubsystem* E = GetEnv())
		{
			FTricityLightCalibration X = E->GetCalibration();
			Fn(X);
			E->SetCalibration(X);
			if (Host.SetStatus) { Host.SetStatus(Msg); }
			if (Host.RequestRebuild) { Host.RequestRebuild(); }
		}
	};

	TSharedRef<SVerticalBox> Rows = SNew(SVerticalBox);
	auto Section = [&Rows](const FString& Title)
	{
		Rows->AddSlot().AutoHeight().Padding(0.0f, 10.0f, 0.0f, 4.0f)
		[
			SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold", 10)).ColorAndOpacity(FSlateColor(SunsetAmber)).Text(FText::FromString(Title))
		];
	};
	auto Row = [&Rows](const FString& Label, const FString& Value, const FString& Hint, TFunction<void()> OnPrev, TFunction<void()> OnNext)
	{
		Rows->AddSlot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 3.0f)
		[
			SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(RowGlass).Padding(FMargin(10.0f, 5.0f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[ SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold", 9)).ColorAndOpacity(FSlateColor(WarmIvory)).Text(FText::FromString(Label)) ]
					+ SVerticalBox::Slot().AutoHeight()
					[ SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Regular", 8)).ColorAndOpacity(FSlateColor(MutedIvory)).Text(FText::FromString(Hint)).AutoWrapText(true) ]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SButton).ButtonStyle(&FlatButton()).ButtonColorAndOpacity(SlateCard).ContentPadding(FMargin(10.0f, 3.0f))
					.OnClicked_Lambda([OnPrev]() { if (OnPrev) { OnPrev(); } return FReply::Handled(); })
					[ SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold", 10)).ColorAndOpacity(FSlateColor(WarmIvory)).Text(FText::FromString(TEXT("<"))) ]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4.0f, 0.0f)
				[
					SNew(SBox).WidthOverride(150.0f).HAlign(HAlign_Center)
					[ SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold", 9)).ColorAndOpacity(FSlateColor(SunsetAmber)).Text(FText::FromString(Value)).Justification(ETextJustify::Center) ]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SButton).ButtonStyle(&FlatButton()).ButtonColorAndOpacity(SlateCard).ContentPadding(FMargin(10.0f, 3.0f))
					.OnClicked_Lambda([OnNext]() { if (OnNext) { OnNext(); } return FReply::Handled(); })
					[ SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold", 10)).ColorAndOpacity(FSlateColor(WarmIvory)).Text(FText::FromString(TEXT(">"))) ]
				]
			]
		];
	};
	auto Button = [](const FString& Label, const FLinearColor& Color, TFunction<void()> OnClick) -> TSharedRef<SWidget>
	{
		return SNew(SButton).ButtonStyle(&FlatButton()).ButtonColorAndOpacity(Color).ContentPadding(FMargin(10.0f, 6.0f)).HAlign(HAlign_Center)
			.OnClicked_Lambda([OnClick]() { if (OnClick) { OnClick(); } return FReply::Handled(); })
			[ SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold", 8)).ColorAndOpacity(FSlateColor(WarmIvory)).Text(FText::FromString(Label)) ];
	};

	// ---------------------------------------------------------------- preview / profile
	Section(TEXT("PREVIEW"));
	Row(TEXT("CALIBRATION PREVIEW"), bActive ? TEXT("ON") : TEXT("OFF"),
		bActive ? TEXT("Lighting is held by the preview; weather keeps clouds / rain / wetness. OFF = Reset to the recorded state.")
				: TEXT("OFF: the weather preset drives lighting. Any edit below turns the preview on and records the current state first."),
		[GetEnv, Host]() { if (auto* E = GetEnv()) { E->SetCalibrationPreview(!E->IsCalibrationPreviewActive()); if (Host.RequestRebuild) Host.RequestRebuild(); } },
		[GetEnv, Host]() { if (auto* E = GetEnv()) { E->SetCalibrationPreview(!E->IsCalibrationPreviewActive()); if (Host.RequestRebuild) Host.RequestRebuild(); } });
	Row(TEXT("A / B"), Env->IsCalibrationShowingBaseline() ? TEXT("A: BASELINE") : TEXT("B: PREVIEW"),
		TEXT("A = the state recorded when the preview started (old lamps, preset exposure). B = this panel's values. Same camera, same weather."),
		[GetEnv, Host]() { if (auto* E = GetEnv()) { E->SetCalibrationShowBaseline(!E->IsCalibrationShowingBaseline()); if (Host.RequestRebuild) Host.RequestRebuild(); } },
		[GetEnv, Host]() { if (auto* E = GetEnv()) { E->SetCalibrationShowBaseline(!E->IsCalibrationShowingBaseline()); if (Host.RequestRebuild) Host.RequestRebuild(); } });
	Row(TEXT("PROFILE"), ProfileLabel(C.Profile),
		TEXT("Each profile keeps its own sun, sky and EV values: a physical day EV is never used on the legacy scale or at night."),
		[Mutate]() { Mutate([](FTricityLightCalibration& X) { X.Profile = (ETricityLightProfile)(((int32)X.Profile + 5) % 6); }, TEXT("Lighting profile changed.")); },
		[Mutate]() { Mutate([](FTricityLightCalibration& X) { X.Profile = (ETricityLightProfile)(((int32)X.Profile + 1) % 6); }, TEXT("Lighting profile changed.")); });
	Row(TEXT("WORLD"), Host.bWorldLive ? TEXT("LIVE") : TEXT("PAUSED"),
		TEXT("Locked exposure applies instantly while paused. AUTO exposure adapts only while LIVE (wind and traffic also run)."),
		[Host]() { if (Host.SetWorldLive) Host.SetWorldLive(!Host.bWorldLive); },
		[Host]() { if (Host.SetWorldLive) Host.SetWorldLive(!Host.bWorldLive); });

	// ---------------------------------------------------------------- sun / moon / sky / exposure
	Section(bNight ? TEXT("MOON, SKY & EXPOSURE (NIGHT)") : (bPhysical ? TEXT("SUN, SKY & EXPOSURE (PHYSICAL)") : TEXT("SUN, SKY & EXPOSURE (LEGACY SCALE)")));
	Row(TEXT("TIME OF DAY"), Hhmm(V.TimeOfDayHours),
		bNight ? TEXT("Night window 19:00-05:00 (moon = sun mirrored by 12 h).") : TEXT("Sets sun elevation. Check noon and late afternoon."),
		[Mutate]() { Mutate([](FTricityLightCalibration& X) { X.Active().TimeOfDayHours -= 0.25f; }, TEXT("Time -15 min.")); },
		[Mutate]() { Mutate([](FTricityLightCalibration& X) { X.Active().TimeOfDayHours += 0.25f; }, TEXT("Time +15 min.")); });
	Row(bNight ? TEXT("MOON AZIMUTH OFFSET") : TEXT("SUN AZIMUTH OFFSET"), FString::Printf(TEXT("%+.0f deg"), V.SunAzimuthOffsetDeg),
		TEXT("Rotate the light around the corridor first, until branch and paving relief read; then adjust fill."),
		[Mutate]() { Mutate([](FTricityLightCalibration& X) { X.Active().SunAzimuthOffsetDeg -= 5.0f; }, TEXT("Azimuth -5 deg.")); },
		[Mutate]() { Mutate([](FTricityLightCalibration& X) { X.Active().SunAzimuthOffsetDeg += 5.0f; }, TEXT("Azimuth +5 deg.")); });
	Row(bNight ? TEXT("MOONLIGHT") : TEXT("SUN"), bPhysical ? FString::Printf(TEXT("%.0f lx"), V.SunOrMoonLux) : FString::Printf(TEXT("%.3g lx (legacy)"), V.SunOrMoonLux),
		bPhysical ? TEXT("Direct sun illuminance; calibrated together with the daylight EV below. 1/3 stop per click.")
			: (bNight ? TEXT("Real moonlight is ~0.05-0.3 lx. 1/3 stop per click.") : TEXT("Legacy artistic scale (<= 50) tuned for EV100 ~0-3. 1/3 stop per click.")),
		[Mutate]() { Mutate([](FTricityLightCalibration& X) { X.Active().SunOrMoonLux /= ThirdStop; }, TEXT("Sun/moon -1/3 stop.")); },
		[Mutate]() { Mutate([](FTricityLightCalibration& X) { X.Active().SunOrMoonLux *= ThirdStop; }, TEXT("Sun/moon +1/3 stop.")); });
	Row(TEXT("SKY FILL"), FString::Printf(TEXT("%.3g x"), V.SkyFill),
		TEXT("Sky light intensity. Raise until shaded leaves separate, stop before bright paving washes out. 1/3 stop per click."),
		[Mutate]() { Mutate([](FTricityLightCalibration& X) { X.Active().SkyFill /= ThirdStop; }, TEXT("Sky fill -1/3 stop.")); },
		[Mutate]() { Mutate([](FTricityLightCalibration& X) { X.Active().SkyFill = FMath::Max(X.Active().SkyFill, 0.01f) * ThirdStop; }, TEXT("Sky fill +1/3 stop.")); });
	Row(TEXT("EXPOSURE"), V.bExposureLocked ? FString::Printf(TEXT("LOCKED EV100 %.2f"), V.LockedEV100) : FString::Printf(TEXT("AUTO EV100 %.2f..%.2f"), V.AutoMinEV100, V.AutoMaxEV100),
		TEXT("Calibrate at a locked EV; switch to AUTO (bounded) for driving and check open road -> shade adaptation."),
		[Mutate]() { Mutate([](FTricityLightCalibration& X) { X.Active().bExposureLocked = !X.Active().bExposureLocked; }, TEXT("Exposure mode toggled.")); },
		[Mutate]() { Mutate([](FTricityLightCalibration& X) { X.Active().bExposureLocked = !X.Active().bExposureLocked; }, TEXT("Exposure mode toggled.")); });
	Row(TEXT("LOCKED EV100"), FString::Printf(TEXT("%.2f"), V.LockedEV100),
		bNight ? TEXT("Night bounds -4..6 (a day EV cannot be set here).") : (bPhysical ? TEXT("Physical day bounds 8..17 (sunny-16 ~ 15).") : TEXT("Legacy bounds -2..6.")),
		[Mutate]() { Mutate([](FTricityLightCalibration& X) { X.Active().LockedEV100 -= 0.25f; X.Active().bExposureLocked = true; }, TEXT("EV100 -0.25 (brighter image).")); },
		[Mutate]() { Mutate([](FTricityLightCalibration& X) { X.Active().LockedEV100 += 0.25f; X.Active().bExposureLocked = true; }, TEXT("EV100 +0.25 (darker image).")); });
	Row(TEXT("AUTO MIN EV100"), FString::Printf(TEXT("%.2f"), V.AutoMinEV100), TEXT("Darkest scene the camera may adapt to (shade, tunnels)."),
		[Mutate]() { Mutate([](FTricityLightCalibration& X) { X.Active().AutoMinEV100 -= 0.25f; }, TEXT("Auto min EV100 -0.25.")); },
		[Mutate]() { Mutate([](FTricityLightCalibration& X) { X.Active().AutoMinEV100 += 0.25f; }, TEXT("Auto min EV100 +0.25.")); });
	Row(TEXT("AUTO MAX EV100"), FString::Printf(TEXT("%.2f"), V.AutoMaxEV100), TEXT("Brightest scene the camera may adapt to (open road)."),
		[Mutate]() { Mutate([](FTricityLightCalibration& X) { X.Active().AutoMaxEV100 -= 0.25f; }, TEXT("Auto max EV100 -0.25.")); },
		[Mutate]() { Mutate([](FTricityLightCalibration& X) { X.Active().AutoMaxEV100 += 0.25f; }, TEXT("Auto max EV100 +0.25.")); });

	// ---------------------------------------------------------------- street lamps
	const FTricityStreetLampValues& L = C.Lamps;
	Section(TEXT("STREET LAMPS (NIGHT)"));
	Row(TEXT("STREET LAMPS"), L.bEnabled ? TEXT("ON") : TEXT("OFF"),
		TEXT("Test lamps alone first (moon and sky down), then add moon/sky fill, then headlights. OFF removes all lamp light."),
		[Mutate]() { Mutate([](FTricityLightCalibration& X) { X.Lamps.bEnabled = !X.Lamps.bEnabled; }, TEXT("Street lamps toggled.")); },
		[Mutate]() { Mutate([](FTricityLightCalibration& X) { X.Lamps.bEnabled = !X.Lamps.bEnabled; }, TEXT("Street lamps toggled.")); });
	Row(TEXT("LAMP INTENSITY"), FString::Printf(TEXT("%.0f cd"), L.IntensityCd), TEXT("Peak candela per luminaire (two per pole). 1/3 stop per click."),
		[Mutate]() { Mutate([](FTricityLightCalibration& X) { X.Lamps.IntensityCd /= ThirdStop; }, TEXT("Lamps -1/3 stop.")); },
		[Mutate]() { Mutate([](FTricityLightCalibration& X) { X.Lamps.IntensityCd = FMath::Max(X.Lamps.IntensityCd, 10.0f) * ThirdStop; }, TEXT("Lamps +1/3 stop.")); });
	Row(TEXT("LAMP CONE (OUTER)"), FString::Printf(TEXT("%.0f deg"), L.OuterConeDeg), TEXT("Half-angle of the beam edge."),
		[Mutate]() { Mutate([](FTricityLightCalibration& X) { X.Lamps.OuterConeDeg -= 2.0f; }, TEXT("Outer cone -2 deg.")); },
		[Mutate]() { Mutate([](FTricityLightCalibration& X) { X.Lamps.OuterConeDeg += 2.0f; }, TEXT("Outer cone +2 deg.")); });
	Row(TEXT("LAMP CONE (INNER)"), FString::Printf(TEXT("%.0f deg"), L.InnerConeDeg), TEXT("Full-intensity core; always below the outer cone."),
		[Mutate]() { Mutate([](FTricityLightCalibration& X) { X.Lamps.InnerConeDeg -= 2.0f; }, TEXT("Inner cone -2 deg.")); },
		[Mutate]() { Mutate([](FTricityLightCalibration& X) { X.Lamps.InnerConeDeg += 2.0f; }, TEXT("Inner cone +2 deg.")); });
	Row(TEXT("LAMP REACH"), FString::Printf(TEXT("%.0f m"), L.ReachCm / 100.0f), TEXT("Attenuation radius. Shorter = cheaper and less light through walls."),
		[Mutate]() { Mutate([](FTricityLightCalibration& X) { X.Lamps.ReachCm -= 200.0f; }, TEXT("Reach -2 m.")); },
		[Mutate]() { Mutate([](FTricityLightCalibration& X) { X.Lamps.ReachCm += 200.0f; }, TEXT("Reach +2 m.")); });
	Row(TEXT("OUTWARD TILT"), FString::Printf(TEXT("%.0f deg"), L.OutwardTiltDeg), TEXT("Aim from straight down toward the carriageway (away from the median grass)."),
		[Mutate]() { Mutate([](FTricityLightCalibration& X) { X.Lamps.OutwardTiltDeg -= 3.0f; }, TEXT("Tilt -3 deg.")); },
		[Mutate]() { Mutate([](FTricityLightCalibration& X) { X.Lamps.OutwardTiltDeg += 3.0f; }, TEXT("Tilt +3 deg.")); });
	Row(TEXT("NEAR SHADOW BUDGET"), FString::Printf(TEXT("%d luminaires"), L.ShadowBudget),
		FString::Printf(TEXT("Nearest luminaires ahead of the camera that cast dynamic shadows (%.0f m hysteresis). Each costs GPU time."), L.ShadowHysteresisCm / 100.0f),
		[Mutate]() { Mutate([](FTricityLightCalibration& X) { X.Lamps.ShadowBudget -= 1; }, TEXT("Shadow budget -1.")); },
		[Mutate]() { Mutate([](FTricityLightCalibration& X) { X.Lamps.ShadowBudget += 1; }, TEXT("Shadow budget +1.")); });

	// ---------------------------------------------------------------- headlights / foliage
	Section(TEXT("VEHICLE & FOLIAGE"));
	Row(TEXT("HEADLIGHTS"), C.Headlights == ETricityCalibHeadlightMode::On ? TEXT("ON") : (C.Headlights == ETricityCalibHeadlightMode::Off ? TEXT("OFF") : TEXT("AUTO (preset)")),
		TEXT("OFF must remove the whole beam (lights and fog cones); the readout counts emitting components on the car."),
		[Mutate]() { Mutate([](FTricityLightCalibration& X) { X.Headlights = (ETricityCalibHeadlightMode)(((int32)X.Headlights + 2) % 3); }, TEXT("Headlight mode changed.")); },
		[Mutate]() { Mutate([](FTricityLightCalibration& X) { X.Headlights = (ETricityCalibHeadlightMode)(((int32)X.Headlights + 1) % 3); }, TEXT("Headlight mode changed.")); });
	Row(TEXT("HEADLIGHT INTENSITY"), FString::Printf(TEXT("%.0f cd"), C.HeadlightCd), TEXT("Per lamp, used when HEADLIGHTS = ON. 1/3 stop per click."),
		[Mutate]() { Mutate([](FTricityLightCalibration& X) { X.HeadlightCd /= ThirdStop; X.Headlights = ETricityCalibHeadlightMode::On; }, TEXT("Headlights -1/3 stop.")); },
		[Mutate]() { Mutate([](FTricityLightCalibration& X) { X.HeadlightCd = FMath::Max(X.HeadlightCd, 10.0f) * ThirdStop; X.Headlights = ETricityCalibHeadlightMode::On; }, TEXT("Headlights +1/3 stop.")); });
	Row(TEXT("TREE LEAVES (A/B)"), C.bFoliageTestMaterial ? TEXT("TEST: NORMAL STR 1") : TEXT("SOURCE"),
		TEXT("Source leaf instances use Normal Strength 10. TEST swaps in private copies with 1 (same wind, albedo, mask). Component overrides only."),
		[Mutate]() { Mutate([](FTricityLightCalibration& X) { X.bFoliageTestMaterial = !X.bFoliageTestMaterial; }, TEXT("Foliage A/B toggled.")); },
		[Mutate]() { Mutate([](FTricityLightCalibration& X) { X.bFoliageTestMaterial = !X.bFoliageTestMaterial; }, TEXT("Foliage A/B toggled.")); });

	// ---------------------------------------------------------------- actions
	Section(TEXT("STARTING POINTS & ACTIONS"));
	auto ApplyPreset = [GetEnv, Host](float Hours, float Lux, float EV, ETricityLightProfile Profile, const FString& Msg)
	{
		if (UTricityEnvironmentSubsystem* E = GetEnv())
		{
			FTricityLightCalibration X = E->GetCalibration();
			X.Profile = Profile;
			if (Profile == ETricityLightProfile::DayPhysical)
			{
				X.DayPhysical.TimeOfDayHours = Hours; X.DayPhysical.SunOrMoonLux = Lux; X.DayPhysical.LockedEV100 = EV; X.DayPhysical.bExposureLocked = true;
			}
			E->SetCalibration(X);
			if (Host.SetStatus) Host.SetStatus(Msg);
			if (Host.RequestRebuild) Host.RequestRebuild();
		}
	};
	Rows->AddSlot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 4.0f)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 0, 4, 0) [ Button(TEXT("NOON (PHYS)"), SlateCard, [ApplyPreset]() { ApplyPreset(12.5f, 95000.0f, 15.0f, ETricityLightProfile::DayPhysical, TEXT("Physical noon: 12:30, 95 klx, EV100 15 (starting point).")); }) ]
		+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 0, 4, 0) [ Button(TEXT("LATE AFTERNOON"), SlateCard, [ApplyPreset]() { ApplyPreset(16.75f, 60000.0f, 14.3f, ETricityLightProfile::DayPhysical, TEXT("Physical late afternoon: 16:45, 60 klx, EV100 14.3 (starting point).")); }) ]
		+ SHorizontalBox::Slot().FillWidth(1.0f) [ Button(TEXT("NIGHT"), SlateCard, [ApplyPreset]() { ApplyPreset(0.0f, 0.0f, 0.0f, ETricityLightProfile::Night, TEXT("Night profile.")); }) ]
	];
	Rows->AddSlot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 4.0f)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 0, 4, 0) [ Button(TEXT("GREY CARD AT TREE"), SlateCard, [GetEnv, Host]() { if (auto* E = GetEnv()) { if (Host.SetStatus) Host.SetStatus(E->SpawnGreyCardAtNearestTree()); if (Host.RequestRebuild) Host.RequestRebuild(); } }) ]
		+ SHorizontalBox::Slot().FillWidth(1.0f) [ Button(TEXT("DUMP STATE (JSON)"), SlateCard, [GetEnv, Host]() { if (auto* E = GetEnv()) { const FString P = E->DumpRuntimeState(FString()); if (Host.SetStatus) Host.SetStatus(FString::Printf(TEXT("Runtime state written: %s"), *P)); if (Host.RequestRebuild) Host.RequestRebuild(); } }) ]
	];
	Rows->AddSlot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 4.0f)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 0, 4, 0) [ Button(TEXT("SAVE"), Srgb(0x2E, 0x6B, 0x5E, 0.95f), [GetEnv, Host]() { if (auto* E = GetEnv()) { FString P; const bool bOk = E->SaveCalibration(&P); if (Host.SetStatus) Host.SetStatus(bOk ? FString::Printf(TEXT("Saved: %s%s"), *P, E->IsCalibrationPreviewActive() ? TEXT(" (applies at the next start)") : TEXT("")) : FString(TEXT("Save FAILED."))); if (Host.RequestRebuild) Host.RequestRebuild(); } }) ]
		+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 0, 4, 0) [ Button(TEXT("RESET"), Srgb(0x6B, 0x4A, 0x2E, 0.95f), [GetEnv, Host]() { if (auto* E = GetEnv()) { E->ResetCalibration(); if (Host.SetStatus) Host.SetStatus(TEXT("Reset: the recorded lighting state is back, preview off. Saved file untouched.")); if (Host.RequestRebuild) Host.RequestRebuild(); } }) ]
		+ SHorizontalBox::Slot().FillWidth(1.0f) [ Button(TEXT("CLEAR SAVED"), Srgb(0x5A, 0x2A, 0x2A, 0.95f), [GetEnv, Host]() { if (auto* E = GetEnv()) { E->ClearSavedCalibration(); if (Host.SetStatus) Host.SetStatus(TEXT("Saved calibration deleted.")); if (Host.RequestRebuild) Host.RequestRebuild(); } }) ]
	];

	// ---------------------------------------------------------------- live read-back
	TSharedRef<SWidget> Readout =
		SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(RowGlass).Padding(FMargin(10.0f, 8.0f))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 4)
			[ SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold", 9)).ColorAndOpacity(FSlateColor(MutedTeal)).Text(FText::FromString(TEXT("EFFECTIVE VALUES (READ BACK FROM THE SCENE)"))) ]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Regular", 8)).ColorAndOpacity(FSlateColor(WarmIvory)).AutoWrapText(true)
				.Text_Lambda([GetEnv]() { const UTricityEnvironmentSubsystem* E = GetEnv(); return FText::FromString(E ? E->GetCalibrationReadout() : FString(TEXT("-"))); })
			]
		];

	return SNew(SHorizontalBox)
		// left: the live scene stays visible (the menu backdrop is hidden on this tab)
		+ SHorizontalBox::Slot().FillWidth(1.0f) [ SNullWidget::NullWidget ]
		+ SHorizontalBox::Slot().AutoWidth()
		[
			SNew(SBox).WidthOverride(560.0f)
			[
				SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(PanelGlass).Padding(FMargin(12.0f, 10.0f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[ SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold", 12)).ColorAndOpacity(FSlateColor(bActive ? MutedTeal : SunsetAmber))
						.Text(FText::FromString(bActive ? TEXT("LIGHTING CALIBRATION - PREVIEW ON") : TEXT("LIGHTING CALIBRATION - PREVIEW OFF"))) ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 6)
					[ SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Regular", 8)).ColorAndOpacity(FSlateColor(bActive ? MutedIvory : AlertRed)).AutoWrapText(true)
						.Text(FText::FromString(TEXT("Changes preview immediately and are kept only for this session. SAVE writes them; RESET or leaving the map restores the recorded state."))) ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6) [ Readout ]
					+ SVerticalBox::Slot().FillHeight(1.0f)
					[ SNew(SScrollBox) + SScrollBox::Slot() [ Rows ] ]
				]
			]
		];
}

// ============================================================================
// DAYLIGHT tab (2026-12-01 Chandigarh Daylight v1): Baseline / Preview A / Preview B / Reset + live art direction.
// Everything goes through UTricityEnvironmentSubsystem::SetCalibration (apply on change). Night is not touched here.
// ============================================================================
TSharedRef<SWidget> BuildDaylight(UWorld* World, const FHost& Host)
{
	TWeakObjectPtr<UWorld> WeakWorld(World);
	UTricityEnvironmentSubsystem* Env = World ? World->GetSubsystem<UTricityEnvironmentSubsystem>() : nullptr;
	if (!Env)
	{
		return SNew(STextBlock).Text(FText::FromString(TEXT("Environment director unavailable in this world.")));
	}
	const FTricityLightCalibration C = Env->GetCalibration();
	const bool bActive = Env->IsCalibrationPreviewActive();
	const bool bBaseline = !bActive || Env->IsCalibrationShowingBaseline();
	const bool bSlotB = bActive && C.Profile == ETricityLightProfile::DayPhysicalB;
	const bool bSlotC = bActive && C.Profile == ETricityLightProfile::DayPhysicalC;
	const bool bSlotD = bActive && C.Profile == ETricityLightProfile::DayPhysicalD;
	const bool bSlotE = bActive && C.Profile == ETricityLightProfile::DayPhysicalE;
	const bool bSlotA = bActive && C.Profile == ETricityLightProfile::DayPhysical;
	const ETricityLightProfile Slot = bSlotE ? ETricityLightProfile::DayPhysicalE : bSlotD ? ETricityLightProfile::DayPhysicalD : bSlotC ? ETricityLightProfile::DayPhysicalC : bSlotB ? ETricityLightProfile::DayPhysicalB : ETricityLightProfile::DayPhysical;
	const FTricityLightProfileValues& V = C.Values(Slot);

	auto GetEnv = [WeakWorld]() -> UTricityEnvironmentSubsystem*
	{
		UWorld* W = WeakWorld.Get();
		return W ? W->GetSubsystem<UTricityEnvironmentSubsystem>() : nullptr;
	};
	auto Rebuild = [Host]() { if (Host.RequestRebuild) { Host.RequestRebuild(); } };
	auto Status = [Host](const FString& M) { if (Host.SetStatus) { Host.SetStatus(M); } };
	// Edit the shown slot; shows it (preview on, baseline off) so every edit is seen immediately.
	auto Edit = [GetEnv, Rebuild, Status, Slot](TFunction<void(FTricityLightProfileValues&)> Fn, const FString& Msg)
	{
		if (UTricityEnvironmentSubsystem* E = GetEnv())
		{
			FTricityLightCalibration X = E->GetCalibration();
			X.Profile = Slot;
			Fn(X.Values(Slot));
			E->SetCalibration(X);
			E->SetCalibrationShowBaseline(false);
			Status(Msg);
			Rebuild();
		}
	};
	auto EditCalib = [GetEnv, Rebuild, Status](TFunction<void(FTricityLightCalibration&)> Fn, const FString& Msg)
	{
		if (UTricityEnvironmentSubsystem* E = GetEnv())
		{
			FTricityLightCalibration X = E->GetCalibration();
			Fn(X);
			E->SetCalibration(X);
			Status(Msg);
			Rebuild();
		}
	};
	auto ShowSlot = [GetEnv, Rebuild, Status](ETricityLightProfile P, const FString& Msg)
	{
		if (UTricityEnvironmentSubsystem* E = GetEnv())
		{
			FTricityLightCalibration X = E->GetCalibration();
			X.Profile = P;
			E->SetCalibration(X);              // turns the preview on (records the entry state first)
			E->SetCalibrationShowBaseline(false);
			Status(Msg);
			Rebuild();
		}
	};

	TSharedRef<SVerticalBox> Rows = SNew(SVerticalBox);
	auto Section = [&Rows](const FString& Title)
	{
		Rows->AddSlot().AutoHeight().Padding(0.0f, 10.0f, 0.0f, 4.0f)
		[ SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold", 10)).ColorAndOpacity(FSlateColor(SunsetAmber)).Text(FText::FromString(Title)) ];
	};
	auto Row = [&Rows](const FString& Label, const FString& Value, const FString& Hint, TFunction<void()> OnPrev, TFunction<void()> OnNext)
	{
		Rows->AddSlot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 3.0f)
		[
			SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(RowGlass).Padding(FMargin(10.0f, 5.0f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[ SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold", 9)).ColorAndOpacity(FSlateColor(WarmIvory)).Text(FText::FromString(Label)) ]
					+ SVerticalBox::Slot().AutoHeight()
					[ SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Regular", 8)).ColorAndOpacity(FSlateColor(MutedIvory)).Text(FText::FromString(Hint)).AutoWrapText(true) ]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SButton).ButtonStyle(&FlatButton()).ButtonColorAndOpacity(SlateCard).ContentPadding(FMargin(10.0f, 3.0f))
					.OnClicked_Lambda([OnPrev]() { if (OnPrev) { OnPrev(); } return FReply::Handled(); })
					[ SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold", 10)).ColorAndOpacity(FSlateColor(WarmIvory)).Text(FText::FromString(TEXT("<"))) ]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4.0f, 0.0f)
				[
					SNew(SBox).WidthOverride(150.0f).HAlign(HAlign_Center)
					[ SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold", 9)).ColorAndOpacity(FSlateColor(SunsetAmber)).Text(FText::FromString(Value)).Justification(ETextJustify::Center) ]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SButton).ButtonStyle(&FlatButton()).ButtonColorAndOpacity(SlateCard).ContentPadding(FMargin(10.0f, 3.0f))
					.OnClicked_Lambda([OnNext]() { if (OnNext) { OnNext(); } return FReply::Handled(); })
					[ SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold", 10)).ColorAndOpacity(FSlateColor(WarmIvory)).Text(FText::FromString(TEXT(">"))) ]
				]
			]
		];
	};
	auto Button = [](const FString& Label, const FLinearColor& Color, TFunction<void()> OnClick) -> TSharedRef<SWidget>
	{
		return SNew(SButton).ButtonStyle(&FlatButton()).ButtonColorAndOpacity(Color).ContentPadding(FMargin(8.0f, 6.0f)).HAlign(HAlign_Center)
			.OnClicked_Lambda([OnClick]() { if (OnClick) { OnClick(); } return FReply::Handled(); })
			[ SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold", 8)).ColorAndOpacity(FSlateColor(WarmIvory)).Text(FText::FromString(Label)) ];
	};
	const FLinearColor On = Srgb(0x2E, 0x6B, 0x5E, 0.95f);

	// ---------------------------------------------------------------- Baseline / A / B / C / D / Reset
	Rows->AddSlot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 4.0f)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 0, 4, 0) [ Button(TEXT("BASELINE"), bBaseline ? On : SlateCard, [GetEnv, Rebuild, Status]()
			{
				if (UTricityEnvironmentSubsystem* E = GetEnv())
				{
					if (E->IsCalibrationPreviewActive()) { E->SetCalibrationShowBaseline(true); }
					Status(TEXT("Baseline: the state recorded when the preview started (or the live preset if no preview yet)."));
					Rebuild();
				}
			}) ]
		+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 0, 4, 0) [ Button(TEXT("PREVIEW A"), (bSlotA && !bBaseline) ? On : SlateCard, [ShowSlot]() { ShowSlot(ETricityLightProfile::DayPhysical, TEXT("Preview A (physical daylight).")); }) ]
		+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 0, 4, 0) [ Button(TEXT("PREVIEW B"), (bSlotB && !bBaseline) ? On : SlateCard, [ShowSlot]() { ShowSlot(ETricityLightProfile::DayPhysicalB, TEXT("Preview B (physical daylight).")); }) ]
		+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 0, 4, 0) [ Button(TEXT("PREVIEW C"), (bSlotC && !bBaseline) ? On : SlateCard, [ShowSlot]() { ShowSlot(ETricityLightProfile::DayPhysicalC, TEXT("Preview C (EV13.5, Sky Light x1.5).")); }) ]
		+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 0, 4, 0) [ Button(TEXT("PREVIEW D · NATURAL"), (bSlotD && !bBaseline) ? On : SlateCard, [ShowSlot]() { ShowSlot(ETricityLightProfile::DayPhysicalD, TEXT("Daylight_V2_Natural candidate (EV12.0, Sky Light x1.5).")); }) ]
		+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 0, 4, 0) [ Button(TEXT("PREVIEW E · REPAIR"), (bSlotE && !bBaseline) ? On : SlateCard, [ShowSlot]() { ShowSlot(ETricityLightProfile::DayPhysicalE, TEXT("Lighting repair v1: auto EV 10.8-12, Sky Light x1.2, slower adaptation.")); }) ]
		+ SHorizontalBox::Slot().FillWidth(1.0f) [ Button(TEXT("RESET"), Srgb(0x6B, 0x4A, 0x2E, 0.95f), [GetEnv, Rebuild, Status]()
			{
				if (UTricityEnvironmentSubsystem* E = GetEnv()) { E->ResetCalibration(); Status(TEXT("Reset: exact entry state restored, preview off. Saved profile untouched.")); Rebuild(); }
			}) ]
	];
	Rows->AddSlot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 4.0f)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 0, 4, 0) [ Button(TEXT("COPY A -> B"), SlateCard, [EditCalib]() { EditCalib([](FTricityLightCalibration& X) { X.DayPhysicalB = X.DayPhysical; X.Profile = ETricityLightProfile::DayPhysicalB; }, TEXT("B = A. Now change ONE variable on B.")); }) ]
		+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 0, 4, 0) [ Button(TEXT("RESET A-D MATRIX"), SlateCard, [EditCalib]() { EditCalib([](FTricityLightCalibration& X) { const FTricityLightCalibration D = UTricityEnvironmentSubsystem::MakeDefaultCalibration(); X.DayPhysical = D.DayPhysical; X.DayPhysicalB = D.DayPhysicalB; X.DayPhysicalC = D.DayPhysicalC; X.DayPhysicalD = D.DayPhysicalD; X.DayPhysicalE = D.DayPhysicalE; X.Profile = ETricityLightProfile::DayPhysical; }, TEXT("A-D comparison matrix restored.")); }) ]
		+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 0, 4, 0) [ Button(TEXT("SAVE PROFILE"), On, [GetEnv, Rebuild, Status]()
			{
				if (UTricityEnvironmentSubsystem* E = GetEnv()) { FString P; const bool bOk = E->SaveCalibration(&P); Status(bOk ? FString::Printf(TEXT("Saved private profile: %s"), *P) : FString(TEXT("Save FAILED."))); Rebuild(); }
			}) ]
		+ SHorizontalBox::Slot().FillWidth(1.0f) [ Button(TEXT("RECAPTURE SKY"), SlateCard, [GetEnv, Rebuild, Status]()
			{
				if (UTricityEnvironmentSubsystem* E = GetEnv()) { Status(E->RequestDaylightSkyRecapture()); Rebuild(); }
			}) ]
	];

	// ---------------------------------------------------------------- sun
	const TCHAR* SlotName = bSlotD ? TEXT("D") : bSlotC ? TEXT("C") : bSlotB ? TEXT("B") : TEXT("A");
	Section(FString::Printf(TEXT("SUN - editing PREVIEW %s"), SlotName));
	Row(TEXT("SUN MODE"), V.bManualSun ? TEXT("MANUAL ELEV/HEADING") : TEXT("GEOGRAPHIC TIME"),
		TEXT("Exactly one drives the sun. Manual = review mode (match a pole shadow). Geographic = time + declination at 30.70 N."),
		[Edit]() { Edit([](FTricityLightProfileValues& X) { X.bManualSun = !X.bManualSun; }, TEXT("Sun mode toggled.")); },
		[Edit]() { Edit([](FTricityLightProfileValues& X) { X.bManualSun = !X.bManualSun; }, TEXT("Sun mode toggled.")); });
	if (V.bManualSun)
	{
		Row(TEXT("SUN ELEVATION"), FString::Printf(TEXT("%.1f deg"), V.SunElevationDeg), TEXT("From a pole shadow: elevation = atan(H / L) on level ground; else compare 30 / 40 / 50."),
			[Edit]() { Edit([](FTricityLightProfileValues& X) { X.SunElevationDeg -= 1.0f; }, TEXT("Elevation -1 deg.")); },
			[Edit]() { Edit([](FTricityLightProfileValues& X) { X.SunElevationDeg += 1.0f; }, TEXT("Elevation +1 deg.")); });
		Row(TEXT("SUN HEADING"), FString::Printf(TEXT("%.0f deg (0=N)"), V.SunHeadingDeg), TEXT("Compass bearing TO the sun. Shadows point the opposite way."),
			[Edit]() { Edit([](FTricityLightProfileValues& X) { X.SunHeadingDeg -= 5.0f; }, TEXT("Heading -5 deg.")); },
			[Edit]() { Edit([](FTricityLightProfileValues& X) { X.SunHeadingDeg += 5.0f; }, TEXT("Heading +5 deg.")); });
	}
	else
	{
		const FRotator R = UTricityEnvironmentSubsystem::ComputeTricitySunRotation(V.TimeOfDayHours, V.SolarDeclinationDeg);
		const float Bearing = FMath::Fmod(R.Yaw + V.SunAzimuthOffsetDeg + 90.0f - 180.0f + 720.0f, 360.0f);
		Row(TEXT("TIME OF DAY"), FString::Printf(TEXT("%02d:%02d"), FMath::FloorToInt(V.TimeOfDayHours), FMath::RoundToInt(FMath::Frac(V.TimeOfDayHours) * 60.0f) % 60),
			FString::Printf(TEXT("Resulting sun: elevation %.1f deg, bearing %.0f deg."), -R.Pitch, Bearing),
			[Edit]() { Edit([](FTricityLightProfileValues& X) { X.TimeOfDayHours -= 0.25f; }, TEXT("Time -15 min.")); },
			[Edit]() { Edit([](FTricityLightProfileValues& X) { X.TimeOfDayHours += 0.25f; }, TEXT("Time +15 min.")); });
		Row(TEXT("SOLAR DECLINATION"), FString::Printf(TEXT("%.1f deg"), V.SolarDeclinationDeg), TEXT("Season (+23 June, 0 equinox, -23 December). Not a surveyed date."),
			[Edit]() { Edit([](FTricityLightProfileValues& X) { X.SolarDeclinationDeg -= 1.0f; }, TEXT("Declination -1 deg.")); },
			[Edit]() { Edit([](FTricityLightProfileValues& X) { X.SolarDeclinationDeg += 1.0f; }, TEXT("Declination +1 deg.")); });
	}
	Row(TEXT("SUN ILLUMINANCE"), FString::Printf(TEXT("%.0f lx"), V.SunOrMoonLux), TEXT("Direct sun. Keep it fixed while tuning exposure. 1/3 stop per click."),
		[Edit]() { Edit([](FTricityLightProfileValues& X) { X.SunOrMoonLux /= ThirdStop; }, TEXT("Sun -1/3 stop.")); },
		[Edit]() { Edit([](FTricityLightProfileValues& X) { X.SunOrMoonLux *= ThirdStop; }, TEXT("Sun +1/3 stop.")); });
	Row(TEXT("SUN TEMPERATURE"), V.SunTemperatureK > 0.0f ? FString::Printf(TEXT("%.0f K"), V.SunTemperatureK) : FString(TEXT("preset")), TEXT("White balance stays fixed; this is the only sun colour control."),
		[Edit]() { Edit([](FTricityLightProfileValues& X) { X.SunTemperatureK = FMath::Max(X.SunTemperatureK, 5800.0f) - 100.0f; }, TEXT("Sun -100 K.")); },
		[Edit]() { Edit([](FTricityLightProfileValues& X) { X.SunTemperatureK = FMath::Max(X.SunTemperatureK, 5800.0f) + 100.0f; }, TEXT("Sun +100 K.")); });
	Row(TEXT("SUN ANGULAR DIAMETER"), V.SunSourceAngleDeg > 0.0f ? FString::Printf(TEXT("%.3f deg"), V.SunSourceAngleDeg) : FString(TEXT("preset")), TEXT("Real sun ~0.53. Fix direction and casters first; never enlarge the sun to fake haze (max 1.0)."),
		[Edit]() { Edit([](FTricityLightProfileValues& X) { X.SunSourceAngleDeg = FMath::Max(X.SunSourceAngleDeg, 0.545f) - 0.025f; }, TEXT("Sun diameter -0.025 deg.")); },
		[Edit]() { Edit([](FTricityLightProfileValues& X) { X.SunSourceAngleDeg = FMath::Max(X.SunSourceAngleDeg, 0.545f) + 0.025f; }, TEXT("Sun diameter +0.025 deg.")); });

	// ---------------------------------------------------------------- sky / fill
	Section(TEXT("SKY & SHADOW FILL"));
	Row(TEXT("SKYLIGHT MULTIPLIER"), FString::Printf(TEXT("x%.2f"), V.SkyFill), TEXT("Sunlit road right but shade black: raise this (or check occlusion). Do not brighten the camera. 1/3 stop."),
		[Edit]() { Edit([](FTricityLightProfileValues& X) { X.SkyFill /= ThirdStop; }, TEXT("Sky fill -1/3 stop.")); },
		[Edit]() { Edit([](FTricityLightProfileValues& X) { X.SkyFill = FMath::Max(X.SkyFill, 0.01f) * ThirdStop; }, TEXT("Sky fill +1/3 stop.")); });
	Row(TEXT("SYNTHETIC GROUND BOUNCE"), V.bLowerHemisphereBounce ? TEXT("ON (A/B only)") : TEXT("OFF (Lumen bounce)"), TEXT("Albedo-derived lower-hemisphere fill on the sky light. Off with Lumen; turn on only to A/B it."),
		[Edit]() { Edit([](FTricityLightProfileValues& X) { X.bLowerHemisphereBounce = !X.bLowerHemisphereBounce; }, TEXT("Ground bounce toggled.")); },
		[Edit]() { Edit([](FTricityLightProfileValues& X) { X.bLowerHemisphereBounce = !X.bLowerHemisphereBounce; }, TEXT("Ground bounce toggled.")); });

	// ---------------------------------------------------------------- exposure
	Section(TEXT("EXPOSURE"));
	Row(TEXT("EXPOSURE MODE"), V.bExposureLocked ? TEXT("FIXED EV100") : TEXT("BOUNDED AUTO"), TEXT("Tune locked. Then bounded auto for driving: out of canopy shade the road must not flash white."),
		[Edit]() { Edit([](FTricityLightProfileValues& X) { X.bExposureLocked = !X.bExposureLocked; }, TEXT("Exposure mode toggled.")); },
		[Edit]() { Edit([](FTricityLightProfileValues& X) { X.bExposureLocked = !X.bExposureLocked; }, TEXT("Exposure mode toggled.")); });
	Row(TEXT("FIXED EV100"), FString::Printf(TEXT("%.2f"), V.LockedEV100), TEXT("Put open asphalt in the reference midtones without clipping markings. Higher = darker."),
		[Edit]() { Edit([](FTricityLightProfileValues& X) { X.LockedEV100 -= 0.25f; X.bExposureLocked = true; }, TEXT("EV100 -0.25 (brighter).")); },
		[Edit]() { Edit([](FTricityLightProfileValues& X) { X.LockedEV100 += 0.25f; X.bExposureLocked = true; }, TEXT("EV100 +0.25 (darker).")); });
	Row(TEXT("AUTO RANGE"), FString::Printf(TEXT("%.2f .. %.2f"), V.AutoMinEV100, V.AutoMaxEV100), TEXT("< > move the whole bounded range by 0.25 EV."),
		[Edit]() { Edit([](FTricityLightProfileValues& X) { X.AutoMinEV100 -= 0.25f; X.AutoMaxEV100 -= 0.25f; }, TEXT("Auto range -0.25.")); },
		[Edit]() { Edit([](FTricityLightProfileValues& X) { X.AutoMinEV100 += 0.25f; X.AutoMaxEV100 += 0.25f; }, TEXT("Auto range +0.25.")); });
	Row(TEXT("AUTO RANGE WIDTH"), FString::Printf(TEXT("%.2f EV"), V.AutoMaxEV100 - V.AutoMinEV100), TEXT("Narrower = less pumping between canopy shade and open road."),
		[Edit]() { Edit([](FTricityLightProfileValues& X) { X.AutoMinEV100 += 0.125f; X.AutoMaxEV100 -= 0.125f; }, TEXT("Auto range narrower.")); },
		[Edit]() { Edit([](FTricityLightProfileValues& X) { X.AutoMinEV100 -= 0.125f; X.AutoMaxEV100 += 0.125f; }, TEXT("Auto range wider.")); });
	Row(TEXT("EXPOSURE COMPENSATION"), FString::Printf(TEXT("%+.2f EV"), V.ExposureCompensationEV), TEXT("Keep 0 while calibrating; a final taste offset only."),
		[Edit]() { Edit([](FTricityLightProfileValues& X) { X.ExposureCompensationEV -= 0.25f; }, TEXT("Compensation -0.25.")); },
		[Edit]() { Edit([](FTricityLightProfileValues& X) { X.ExposureCompensationEV += 0.25f; }, TEXT("Compensation +0.25.")); });

	// Local Exposure is a separate shadow-contrast experiment; keep highlight/detail neutral.
	Section(TEXT("LOCAL EXPOSURE (SHADOW TEST)"));
	Row(TEXT("SHADOW CONTRAST"), FString::Printf(TEXT("%.2f"), V.LocalExposureShadowContrastScale), TEXT("Cycles 1.00 / 0.85 / 0.65. Lower reduces local shadow contrast; compare the same live view."),
		[Edit]() { Edit([](FTricityLightProfileValues& X) { const float Vals[] = { 1.0f, 0.85f, 0.65f }; int32 I = 0; for (int32 N = 0; N < UE_ARRAY_COUNT(Vals); ++N) if (FMath::IsNearlyEqual(X.LocalExposureShadowContrastScale, Vals[N], 0.01f)) { I = N; break; } X.LocalExposureShadowContrastScale = Vals[(I + UE_ARRAY_COUNT(Vals) - 1) % UE_ARRAY_COUNT(Vals)]; }, TEXT("Local Exposure shadow contrast stepped down.")); },
		[Edit]() { Edit([](FTricityLightProfileValues& X) { const float Vals[] = { 1.0f, 0.85f, 0.65f }; int32 I = UE_ARRAY_COUNT(Vals) - 1; for (int32 N = 0; N < UE_ARRAY_COUNT(Vals); ++N) if (FMath::IsNearlyEqual(X.LocalExposureShadowContrastScale, Vals[N], 0.01f)) { I = N; break; } X.LocalExposureShadowContrastScale = Vals[(I + 1) % UE_ARRAY_COUNT(Vals)]; }, TEXT("Local Exposure shadow contrast stepped up.")); });
	Row(TEXT("HIGHLIGHT CONTRAST"), FString::Printf(TEXT("%.2f"), V.LocalExposureHighlightContrastScale), TEXT("Held at 1.00 during this comparison."),
		[Edit]() { Edit([](FTricityLightProfileValues& X) { X.LocalExposureHighlightContrastScale = 1.0f; }, TEXT("Highlight contrast held at 1.00.")); },
		[Edit]() { Edit([](FTricityLightProfileValues& X) { X.LocalExposureHighlightContrastScale = 1.0f; }, TEXT("Highlight contrast held at 1.00.")); });
	Row(TEXT("DETAIL STRENGTH"), FString::Printf(TEXT("%.2f"), V.LocalExposureDetailStrength), TEXT("Held at 1.00 during this comparison."),
		[Edit]() { Edit([](FTricityLightProfileValues& X) { X.LocalExposureDetailStrength = 1.0f; }, TEXT("Detail strength held at 1.00.")); },
		[Edit]() { Edit([](FTricityLightProfileValues& X) { X.LocalExposureDetailStrength = 1.0f; }, TEXT("Detail strength held at 1.00.")); });

	// ---------------------------------------------------------------- atmosphere / bloom
	Section(TEXT("ATMOSPHERE & BLOOM"));
	Row(TEXT("HAZE (MIE)"), FString::Printf(TEXT("x%.2f native"), V.HazeMieScale), TEXT("Turn toward and away from the sun first. Modest values only; near brick must keep its red."),
		[Edit]() { Edit([](FTricityLightProfileValues& X) { X.HazeMieScale /= 1.25f; }, TEXT("Haze lower.")); },
		[Edit]() { Edit([](FTricityLightProfileValues& X) { X.HazeMieScale *= 1.25f; }, TEXT("Haze higher.")); });
	Row(TEXT("DISTANCE HAZE"), FString::Printf(TEXT("x%.2f native"), V.AerialPerspectiveScale), TEXT("Aerial perspective: distant crowns lose contrast gradually, the first tree does not."),
		[Edit]() { Edit([](FTricityLightProfileValues& X) { X.AerialPerspectiveScale -= 0.1f; }, TEXT("Distance haze lower.")); },
		[Edit]() { Edit([](FTricityLightProfileValues& X) { X.AerialPerspectiveScale += 0.1f; }, TEXT("Distance haze higher.")); });
	Row(TEXT("BLOOM"), V.BloomIntensity >= 0.0f ? FString::Printf(TEXT("%.2f"), V.BloomIntensity) : FString(TEXT("preset")), TEXT("Low for calibration."),
		[Edit]() { Edit([](FTricityLightProfileValues& X) { X.BloomIntensity = FMath::Max(0.0f, X.BloomIntensity - 0.05f); }, TEXT("Bloom -0.05.")); },
		[Edit]() { Edit([](FTricityLightProfileValues& X) { X.BloomIntensity = FMath::Max(0.0f, X.BloomIntensity) + 0.05f; }, TEXT("Bloom +0.05.")); });

	// ---------------------------------------------------------------- review helpers
	Section(TEXT("REVIEW HELPERS (REVIEW MAP ONLY, NEVER IN BEAUTY VIEWS)"));
	Row(TEXT("CALIBRATION CARDS"), C.bShowCalibrationCards ? TEXT("SHOWN") : TEXT("HIDDEN"), TEXT("Grey 18% on open asphalt and under the canopy, white 90% and dark 4% matte cards."),
		[EditCalib]() { EditCalib([](FTricityLightCalibration& X) { X.bShowCalibrationCards = !X.bShowCalibrationCards; }, TEXT("Calibration cards toggled.")); },
		[EditCalib]() { EditCalib([](FTricityLightCalibration& X) { X.bShowCalibrationCards = !X.bShowCalibrationCards; }, TEXT("Calibration cards toggled.")); });
	Row(TEXT("REVIEW TREE GROUP"), C.bShowReviewTreeGroup ? TEXT("SHOWN") : TEXT("HIDDEN"), TEXT("Placement test: three corridor trees moved so crowns overhang the road (a placement change, not a shader fix)."),
		[EditCalib]() { EditCalib([](FTricityLightCalibration& X) { X.bShowReviewTreeGroup = !X.bShowReviewTreeGroup; }, TEXT("Review tree group toggled.")); },
		[EditCalib]() { EditCalib([](FTricityLightCalibration& X) { X.bShowReviewTreeGroup = !X.bShowReviewTreeGroup; }, TEXT("Review tree group toggled.")); });
	Row(TEXT("WORLD"), Host.bWorldLive ? TEXT("LIVE") : TEXT("PAUSED"), TEXT("Fixed EV applies while paused; bounded auto adapts only while LIVE."),
		[Host]() { if (Host.SetWorldLive) Host.SetWorldLive(!Host.bWorldLive); },
		[Host]() { if (Host.SetWorldLive) Host.SetWorldLive(!Host.bWorldLive); });

	TSharedRef<SWidget> Readout =
		SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(RowGlass).Padding(FMargin(10.0f, 8.0f))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 4)
			[ SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold", 9)).ColorAndOpacity(FSlateColor(MutedTeal)).Text(FText::FromString(TEXT("EFFECTIVE (READ BACK) - GI, SHADOWS, RESOLUTION, GPU"))) ]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Regular", 8)).ColorAndOpacity(FSlateColor(WarmIvory)).AutoWrapText(true)
				.Text_Lambda([GetEnv]() { const UTricityEnvironmentSubsystem* E = GetEnv(); return FText::FromString(E ? E->GetDaylightReadout() : FString(TEXT("-"))); })
			]
		];

	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.0f) [ SNullWidget::NullWidget ]
		+ SHorizontalBox::Slot().AutoWidth()
		[
			SNew(SBox).WidthOverride(580.0f)
			[
				SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(PanelGlass).Padding(FMargin(12.0f, 10.0f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[ SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold", 12)).ColorAndOpacity(FSlateColor(bBaseline ? SunsetAmber : MutedTeal))
						.Text(FText::FromString(bBaseline ? TEXT("DAYLIGHT - BASELINE") : FString::Printf(TEXT("DAYLIGHT - PREVIEW %s"), SlotName))) ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 6)
					[ SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Regular", 8)).ColorAndOpacity(FSlateColor(MutedIvory)).AutoWrapText(true)
						.Text(FText::FromString(TEXT("Opt-in physical daylight. Changes apply at once and survive weather updates; RESET restores the entry state; only SAVE PROFILE writes. Night lighting is not changed here."))) ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6) [ Readout ]
					+ SVerticalBox::Slot().FillHeight(1.0f)
					[ SNew(SScrollBox) + SScrollBox::Slot() [ Rows ] ]
				]
			]
		];
}
}
