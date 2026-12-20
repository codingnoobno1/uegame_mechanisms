// Copyright Epic Games, Inc. All Rights Reserved.

#include "AmityMinimap.h"
#include "TricityUIManagerSubsystem.h"
#include "AmityGraphicsSettings.h"
#include "TricityHighwayCorridorSubsystem.h"
#include "TricityMapDataSubsystem.h"
#include "TricitySectorBanner.h"
#include "GMADAGeoSubsystem.h"
#include "GMADAWorldSubsystem.h"

#include "Async/Async.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Rendering/DrawElements.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace AmityMinimapConst
{
	static constexpr int32 ViewportZOrder = 450;
	static constexpr float CanvasSizePx = 248.0f;
	static constexpr double TileSizeMetres = 128.0;
}

// Process-wide per-region cache so reloading/re-entering PIE or travelling levels avoids re-parsing JSON.
static TMap<FString, TWeakPtr<FAmityVectorMapData>> GAmityCachedRegionMapData;

// ============================================================================
// Pure Slate 2D Vector Minimap Canvas (Zero SceneCapture2D / Zero GPU pass cost)
// ============================================================================
class SAmityMinimapCanvas : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SAmityMinimapCanvas) {}
		SLATE_ARGUMENT(TWeakObjectPtr<UAmityMinimapSubsystem>, Subsystem)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs)
	{
		SubsystemPtr = InArgs._Subsystem;
	}

	virtual FVector2D ComputeDesiredSize(float) const override
	{
		return FVector2D(AmityMinimapConst::CanvasSizePx, AmityMinimapConst::CanvasSizePx);
	}

	virtual int32 OnPaint(
		const FPaintArgs& Args,
		const FGeometry& AllottedGeometry,
		const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements,
		int32 LayerId,
		const FWidgetStyle& InWidgetStyle,
		bool bParentEnabled) const override
	{
		const UAmityMinimapSubsystem* Sub = SubsystemPtr.Get();
		const FVector2f LocalSize = AllottedGeometry.GetLocalSize();
		const FVector2D Center(LocalSize.X * 0.5, LocalSize.Y * 0.5);
		const float HalfW = LocalSize.X * 0.5f;
		const float HalfH = LocalSize.Y * 0.5f;
		const FSlateBrush* WhiteBrush = FCoreStyle::Get().GetBrush("WhiteBrush");

		// Clip all vector layers cleanly to the canvas rectangle.
		OutDrawElements.PushClip(FSlateClippingZone(AllottedGeometry));

		// 1. Background fill
		FSlateDrawElement::MakeBox(
			OutDrawElements,
			LayerId++,
			AllottedGeometry.ToPaintGeometry(),
			WhiteBrush,
			ESlateDrawEffect::None,
			FLinearColor(0.035f, 0.045f, 0.06f, 0.90f));

		if (Sub == nullptr)
		{
			OutDrawElements.PopClip();
			return LayerId;
		}

		const FVector2D PlayerEnu = Sub->GetPlayerEnuMetres();
		const float PlayerYawDeg = Sub->GetPlayerYawDeg();
		const double PlayerYawRad = FMath::DegreesToRadians(static_cast<double>(PlayerYawDeg));
		const bool bRotate = Sub->IsRotateWithPlayer();
		const double ViewRadiusM = FMath::Max(10.0, static_cast<double>(Sub->GetViewRadiusMetres()));
		const double PxPerMetre = static_cast<double>(FMath::Min(HalfW, HalfH)) / ViewRadiusM;

		// Screen rotation angle: 0 in North-Up; (-PI/2 - YawRad) in Rotate-With-Player so heading is Up.
		const double MapRotRad = bRotate ? (-HALF_PI - PlayerYawRad) : 0.0;
		const double CosRot = FMath::Cos(MapRotRad);
		const double SinRot = FMath::Sin(MapRotRad);

		auto EnuToScreen = [&](const FVector2D& EnuM) -> FVector2D
		{
			const double Nx = (EnuM.X - PlayerEnu.X) * PxPerMetre;
			const double Ny = -(EnuM.Y - PlayerEnu.Y) * PxPerMetre;
			if (!bRotate)
			{
				return FVector2D(Center.X + Nx, Center.Y + Ny);
			}
			return FVector2D(
				Center.X + (Nx * CosRot - Ny * SinRot),
				Center.Y + (Nx * SinRot + Ny * CosRot));
		};

		const double CullRadiusM = ViewRadiusM * 1.65;
		const double CullMinX = PlayerEnu.X - CullRadiusM;
		const double CullMaxX = PlayerEnu.X + CullRadiusM;
		const double CullMinY = PlayerEnu.Y - CullRadiusM;
		const double CullMaxY = PlayerEnu.Y + CullRadiusM;

		// 2. Subtle world tile / radar grid lines
		const double GridStepM = Sub->IsOutdoorTricityMap()
			? ((ViewRadiusM >= 300.0) ? 128.0 : 64.0)
			: ((ViewRadiusM >= 60.0) ? 20.0 : 10.0);

		const double StartX = FMath::FloorToDouble(CullMinX / GridStepM) * GridStepM;
		const double StartY = FMath::FloorToDouble(CullMinY / GridStepM) * GridStepM;
		const FLinearColor GridColor(0.18f, 0.25f, 0.32f, 0.28f);

		TArray<FVector2D> LinePair;
		LinePair.SetNum(2);
		for (double gx = StartX; gx <= CullMaxX; gx += GridStepM)
		{
			LinePair[0] = EnuToScreen(FVector2D(gx, CullMinY));
			LinePair[1] = EnuToScreen(FVector2D(gx, CullMaxY));
			FSlateDrawElement::MakeLines(OutDrawElements, LayerId, AllottedGeometry.ToPaintGeometry(), LinePair, ESlateDrawEffect::None, GridColor, true, 1.0f);
		}
		for (double gy = StartY; gy <= CullMaxY; gy += GridStepM)
		{
			LinePair[0] = EnuToScreen(FVector2D(CullMinX, gy));
			LinePair[1] = EnuToScreen(FVector2D(CullMaxX, gy));
			FSlateDrawElement::MakeLines(OutDrawElements, LayerId, AllottedGeometry.ToPaintGeometry(), LinePair, ESlateDrawEffect::None, GridColor, true, 1.0f);
		}
		LayerId++;

		// 3. Vector map layers (only on Tricity outdoor maps once JSON is loaded)
		const TSharedPtr<FAmityVectorMapData>& MapData = Sub->GetMapData();
		if (Sub->IsOutdoorTricityMap() && MapData.IsValid() && MapData->bLoaded)
		{
			// 3a. Parks / green zones / landuse polygons (outline + subtle translucent center tint)
			for (const FAmityMapLanduse& Zone : MapData->Landuses)
			{
				if (Zone.BoundsMax.X < CullMinX || Zone.BoundsMin.X > CullMaxX ||
					Zone.BoundsMax.Y < CullMinY || Zone.BoundsMin.Y > CullMaxY)
				{
					continue;
				}
				if (Zone.RingEnu.Num() < 3)
				{
					continue;
				}

				TArray<FVector2D> ScreenPts;
				ScreenPts.Reserve(Zone.RingEnu.Num() + 1);
				for (const FVector2D& Pt : Zone.RingEnu)
				{
					ScreenPts.Add(EnuToScreen(Pt));
				}
				const FVector2D FirstScreenPt = ScreenPts[0];
				ScreenPts.Add(FirstScreenPt);

				FSlateDrawElement::MakeLines(
					OutDrawElements,
					LayerId,
					AllottedGeometry.ToPaintGeometry(),
					ScreenPts,
					ESlateDrawEffect::None,
					Zone.Color,
					true,
					2.0f);
			}
			LayerId++;

			// 3b. Amity Campus perimeter circle (228m radius around origin (0,0))
			if (FVector2D::DistSquared(PlayerEnu, FVector2D::ZeroVector) < FMath::Square(CullRadiusM + 240.0))
			{
				constexpr int32 CircleSegs = 36;
				TArray<FVector2D> CampusRing;
				CampusRing.Reserve(CircleSegs + 1);
				for (int32 i = 0; i <= CircleSegs; ++i)
				{
					const double Angle = (2.0 * PI * i) / CircleSegs;
					CampusRing.Add(EnuToScreen(FVector2D(FMath::Cos(Angle) * 228.0, FMath::Sin(Angle) * 228.0)));
				}
				FSlateDrawElement::MakeLines(
					OutDrawElements,
					LayerId,
					AllottedGeometry.ToPaintGeometry(),
					CampusRing,
					ESlateDrawEffect::None,
					FLinearColor(0.85f, 0.22f, 0.22f, 0.45f),
					true,
					1.5f);
			}
			LayerId++;

			// 3c. Buildings (rotated filled quads using OBBs, culled by bounding radius)
			for (const FAmityMapBuilding& Bldg : MapData->Buildings)
			{
				if (Bldg.CenterEnu.X + Bldg.RadiusM < CullMinX || Bldg.CenterEnu.X - Bldg.RadiusM > CullMaxX ||
					Bldg.CenterEnu.Y + Bldg.RadiusM < CullMinY || Bldg.CenterEnu.Y - Bldg.RadiusM > CullMaxY)
				{
					continue;
				}

				const FVector2D ScreenPos = EnuToScreen(Bldg.CenterEnu);
				const float BoxW = FMath::Max(2.0f, static_cast<float>(Bldg.LengthM * PxPerMetre));
				const float BoxH = FMath::Max(2.0f, static_cast<float>(Bldg.WidthM * PxPerMetre));
				const float ScreenAngleRad = static_cast<float>(-Bldg.YawRad + MapRotRad);

				FLinearColor BldgColor;
				if (Bldg.ClassKind == 1)
				{
					BldgColor = FLinearColor(0.55f, 0.45f, 0.30f, 0.72f); // Commercial/public
				}
				else if (Bldg.ClassKind == 2)
				{
					BldgColor = FLinearColor(0.28f, 0.32f, 0.38f, 0.55f); // Minor
				}
				else
				{
					BldgColor = FLinearColor(0.38f, 0.42f, 0.48f, 0.68f); // Residential
				}

				const FVector2f BoxSize(BoxW, BoxH);
				const FVector2f TopLeft(static_cast<float>(ScreenPos.X) - BoxW * 0.5f, static_cast<float>(ScreenPos.Y) - BoxH * 0.5f);

				FSlateDrawElement::MakeBox(
					OutDrawElements,
					LayerId,
					AllottedGeometry.ToPaintGeometry(
						BoxSize,
						FSlateLayoutTransform(TopLeft),
						FSlateRenderTransform(FQuat2f(ScreenAngleRad)),
						FVector2f(0.5f, 0.5f)),
					WhiteBrush,
					ESlateDrawEffect::None,
					BldgColor);
			}
			LayerId++;

			// 3d. Roads layered by tier (footpaths -> residential -> tertiary -> primary/secondary)
			for (uint8 PassTier = 0; PassTier <= 3; ++PassTier)
			{
				// Skip footpaths when zoomed far out to keep the radar crisp
				if (PassTier == 0 && ViewRadiusM > 220.0)
				{
					continue;
				}

				FLinearColor RoadColor;
				float MinThickness = 1.0f;
				switch (PassTier)
				{
				case 0:
					RoadColor = FLinearColor(0.40f, 0.44f, 0.48f, 0.55f);
					MinThickness = 1.0f;
					break;
				case 1:
					RoadColor = FLinearColor(0.62f, 0.67f, 0.74f, 0.80f);
					MinThickness = 1.6f;
					break;
				case 2:
					RoadColor = FLinearColor(0.84f, 0.78f, 0.62f, 0.90f);
					MinThickness = 2.6f;
					break;
				default:
					RoadColor = FLinearColor(0.95f, 0.72f, 0.32f, 0.95f);
					MinThickness = 3.8f;
					break;
				}

				for (const FAmityMapRoad& Road : MapData->Roads)
				{
					if (Road.Tier != PassTier || Road.PointsEnu.Num() < 2)
					{
						continue;
					}
					if (Road.BoundsMax.X < CullMinX || Road.BoundsMin.X > CullMaxX ||
						Road.BoundsMax.Y < CullMinY || Road.BoundsMin.Y > CullMaxY)
					{
						continue;
					}

					TArray<FVector2D> ScreenPts;
					ScreenPts.Reserve(Road.PointsEnu.Num());
					for (const FVector2D& Pt : Road.PointsEnu)
					{
						ScreenPts.Add(EnuToScreen(Pt));
					}

					const float Thickness = FMath::Clamp(static_cast<float>(Road.WidthM * PxPerMetre * 0.72), MinThickness, 11.0f);
					FSlateDrawElement::MakeLines(
						OutDrawElements,
						LayerId,
						AllottedGeometry.ToPaintGeometry(),
						ScreenPts,
						ESlateDrawEffect::None,
						RoadColor,
						true,
						Thickness);
				}
				LayerId++;
			}

			// 3d-GPS. Active M3.6 GPS Route Polyline from UTricityMapDataSubsystem (zero competing map system)
			const TArray<FVector2D>& GpsRoute = Sub->GetGpsRoutePointsEnu();
			if (GpsRoute.Num() >= 2)
			{
				TArray<FVector2D> RouteScreenPts;
				RouteScreenPts.Reserve(GpsRoute.Num());
				for (const FVector2D& Pt : GpsRoute)
				{
					RouteScreenPts.Add(EnuToScreen(Pt));
				}
				FSlateDrawElement::MakeLines(
					OutDrawElements,
					LayerId++,
					AllottedGeometry.ToPaintGeometry(),
					RouteScreenPts,
					ESlateDrawEffect::None,
					FLinearColor(0.10f, 0.92f, 0.62f, 0.96f),
					true,
					3.6f);
			}

			// 3e. Landmarks (AMITY CAMPUS, Sector 82A, Sector 83A, etc.)
			const FSlateFontInfo LandmarkFont = FCoreStyle::GetDefaultFontStyle("Bold", 8);
			for (const FAmityMapLandmark& Pin : MapData->Landmarks)
			{
				const FVector2D ScreenPos = EnuToScreen(Pin.PosEnu);
				const bool bInside =
					ScreenPos.X >= 8.0 && ScreenPos.X <= (LocalSize.X - 8.0) &&
					ScreenPos.Y >= 8.0 && ScreenPos.Y <= (LocalSize.Y - 8.0);

				if (bInside)
				{
					const float PinSize = Pin.bPrimary ? 6.0f : 4.0f;
					const FLinearColor PinColor = Pin.bPrimary
						? FLinearColor(0.95f, 0.25f, 0.25f, 1.0f)
						: FLinearColor(0.95f, 0.82f, 0.35f, 0.90f);

					FSlateDrawElement::MakeBox(
						OutDrawElements,
						LayerId,
						AllottedGeometry.ToPaintGeometry(
							FVector2f(PinSize, PinSize),
							FSlateLayoutTransform(FVector2f(static_cast<float>(ScreenPos.X) - PinSize * 0.5f, static_cast<float>(ScreenPos.Y) - PinSize * 0.5f))),
						WhiteBrush,
						ESlateDrawEffect::None,
						PinColor);

					FSlateDrawElement::MakeText(
						OutDrawElements,
						LayerId + 1,
						AllottedGeometry.ToPaintGeometry(
							FVector2f(110.0f, 16.0f),
							FSlateLayoutTransform(FVector2f(static_cast<float>(ScreenPos.X) + 5.0f, static_cast<float>(ScreenPos.Y) - 6.0f))),
						Pin.Label,
						LandmarkFont,
						ESlateDrawEffect::None,
						Pin.bPrimary ? FLinearColor(1.0f, 0.72f, 0.72f, 0.95f) : FLinearColor(0.90f, 0.90f, 0.92f, 0.85f));
				}
				else if (Pin.bPrimary)
				{
					// Draw edge pointer toward AMITY CAMPUS when off-radar
					FVector2D Dir = ScreenPos - Center;
					const double Len = Dir.Size();
					if (Len > 1.0)
					{
						Dir /= Len;
						const double EdgeDist = FMath::Min(HalfW, HalfH) - 12.0;
						const FVector2D EdgePos = Center + Dir * EdgeDist;
						FSlateDrawElement::MakeBox(
							OutDrawElements,
							LayerId,
							AllottedGeometry.ToPaintGeometry(
								FVector2f(7.0f, 7.0f),
								FSlateLayoutTransform(FVector2f(static_cast<float>(EdgePos.X) - 3.5f, static_cast<float>(EdgePos.Y) - 3.5f))),
							WhiteBrush,
							ESlateDrawEffect::None,
							FLinearColor(0.95f, 0.22f, 0.22f, 0.95f));
					}
				}
			}
			LayerId += 2;
		}
		else
		{
			// Indoor radar concentric range rings
			const FLinearColor RingColor(0.24f, 0.42f, 0.34f, 0.35f);
			for (int32 RingIdx = 1; RingIdx <= 2; ++RingIdx)
			{
				const double RadiusPx = FMath::Min(HalfW, HalfH) * (RingIdx * 0.42);
				constexpr int32 Segs = 32;
				TArray<FVector2D> RingPts;
				RingPts.Reserve(Segs + 1);
				for (int32 i = 0; i <= Segs; ++i)
				{
					const double Angle = (2.0 * PI * i) / Segs;
					RingPts.Add(Center + FVector2D(FMath::Cos(Angle) * RadiusPx, FMath::Sin(Angle) * RadiusPx));
				}
				FSlateDrawElement::MakeLines(OutDrawElements, LayerId, AllottedGeometry.ToPaintGeometry(), RingPts, ESlateDrawEffect::None, RingColor, true, 1.0f);
			}
			LayerId++;
		}

		// 4. Dynamic blips (other players, NPCs, vehicles)
		for (const FAmityMapActorBlip& Blip : Sub->GetDynamicBlips())
		{
			const FVector2D ScreenPos = EnuToScreen(Blip.PosEnu);
			if (ScreenPos.X < 4.0 || ScreenPos.X > (LocalSize.X - 4.0) ||
				ScreenPos.Y < 4.0 || ScreenPos.Y > (LocalSize.Y - 4.0))
			{
				continue;
			}
			const float Sz = Blip.SizePx;
			FSlateDrawElement::MakeBox(
				OutDrawElements,
				LayerId,
				AllottedGeometry.ToPaintGeometry(
					FVector2f(Sz, Sz),
					FSlateLayoutTransform(FVector2f(static_cast<float>(ScreenPos.X) - Sz * 0.5f, static_cast<float>(ScreenPos.Y) - Sz * 0.5f))),
				WhiteBrush,
				ESlateDrawEffect::None,
				Blip.Color);
		}
		LayerId++;

		// 5. Player heading cone + directional arrow at center
		const double ArrowAngle = bRotate ? -HALF_PI : PlayerYawRad;
		const FVector2D Fwd(FMath::Cos(ArrowAngle), FMath::Sin(ArrowAngle));
		const FVector2D Right(-Fwd.Y, Fwd.X);

		// Subtle forward view cone
		TArray<FVector2D> FovLeft;
		FovLeft.Add(Center);
		FovLeft.Add(Center + (Fwd * 24.0 - Right * 13.0));
		TArray<FVector2D> FovRight;
		FovRight.Add(Center);
		FovRight.Add(Center + (Fwd * 24.0 + Right * 13.0));
		const FLinearColor FovColor(0.35f, 0.85f, 1.0f, 0.35f);
		FSlateDrawElement::MakeLines(OutDrawElements, LayerId, AllottedGeometry.ToPaintGeometry(), FovLeft, ESlateDrawEffect::None, FovColor, true, 1.2f);
		FSlateDrawElement::MakeLines(OutDrawElements, LayerId, AllottedGeometry.ToPaintGeometry(), FovRight, ESlateDrawEffect::None, FovColor, true, 1.2f);
		LayerId++;

		// Crisp chevron player arrow
		TArray<FVector2D> ArrowPts;
		ArrowPts.Reserve(5);
		ArrowPts.Add(Center + Fwd * 9.5);
		ArrowPts.Add(Center - Fwd * 6.0 + Right * 6.0);
		ArrowPts.Add(Center - Fwd * 2.5);
		ArrowPts.Add(Center - Fwd * 6.0 - Right * 6.0);
		ArrowPts.Add(Center + Fwd * 9.5);

		FSlateDrawElement::MakeLines(
			OutDrawElements,
			LayerId++,
			AllottedGeometry.ToPaintGeometry(),
			ArrowPts,
			ESlateDrawEffect::None,
			FLinearColor(0.15f, 0.95f, 0.95f, 1.0f),
			true,
			2.4f);

		// Center dot
		FSlateDrawElement::MakeBox(
			OutDrawElements,
			LayerId++,
			AllottedGeometry.ToPaintGeometry(
				FVector2f(4.0f, 4.0f),
				FSlateLayoutTransform(FVector2f(static_cast<float>(Center.X) - 2.0f, static_cast<float>(Center.Y) - 2.0f))),
			WhiteBrush,
			ESlateDrawEffect::None,
			FLinearColor::White);

		// 6. Cardinal compass letters (N/E/S/W) around the rim
		const FSlateFontInfo CompassFont = FCoreStyle::GetDefaultFontStyle("Bold", 9);
		struct FCompassMark { const TCHAR* Label; FVector2D EnuDir; FLinearColor Color; };
		const FCompassMark Marks[4] = {
			{ TEXT("N"), FVector2D(0.0, 1.0), FLinearColor(1.0f, 0.38f, 0.38f, 0.95f) },
			{ TEXT("E"), FVector2D(1.0, 0.0), FLinearColor(0.80f, 0.85f, 0.90f, 0.72f) },
			{ TEXT("S"), FVector2D(0.0, -1.0), FLinearColor(0.80f, 0.85f, 0.90f, 0.72f) },
			{ TEXT("W"), FVector2D(-1.0, 0.0), FLinearColor(0.80f, 0.85f, 0.90f, 0.72f) }
		};

		const double RimR = FMath::Min(HalfW, HalfH) - 12.0;
		for (const FCompassMark& Mark : Marks)
		{
			const double Nx = Mark.EnuDir.X;
			const double Ny = -Mark.EnuDir.Y;
			const double Rx = bRotate ? (Nx * CosRot - Ny * SinRot) : Nx;
			const double Ry = bRotate ? (Nx * SinRot + Ny * CosRot) : Ny;
			const FVector2D Pos(Center.X + Rx * RimR - 4.0, Center.Y + Ry * RimR - 6.0);

			FSlateDrawElement::MakeText(
				OutDrawElements,
				LayerId,
				AllottedGeometry.ToPaintGeometry(FVector2f(14.0f, 14.0f), FSlateLayoutTransform(FVector2f(static_cast<float>(Pos.X), static_cast<float>(Pos.Y)))),
				FString(Mark.Label),
				CompassFont,
				ESlateDrawEffect::None,
				Mark.Color);
		}
		LayerId++;

		OutDrawElements.PopClip();
		return LayerId;
	}

private:
	TWeakObjectPtr<UAmityMinimapSubsystem> SubsystemPtr;
};

// ============================================================================
// UAmityMinimapSubsystem
// ============================================================================

bool UAmityMinimapSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	if (IsRunningDedicatedServer() || IsRunningCommandlet())
	{
		return false;
	}
	if (const UWorld* World = Cast<UWorld>(Outer))
	{
		if (World->GetMapName().Contains(TEXT("NetworkLab")))
		{
			return false; // Yield to TricityUI Production HUD & Full-Screen Map
		}
		return World->IsGameWorld() && World->GetNetMode() != NM_DedicatedServer;
	}
	return false;
}

void UAmityMinimapSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);

	const FString MapName = InWorld.GetMapName();
	if (MapName.Contains(TEXT("Tricity_SukhnaLake_Realism"), ESearchCase::IgnoreCase))
	{
		bIsOutdoorTricityMap = true;
		ActiveRegionDir = TEXT("chandigarh_sukhna_realism");
		MapHeaderTitle = TEXT("TRICITY · SUKHNA LAKE");
		RegionCenterEnu = FVector2D(7369.5, 11230.0);
	}
	else if (MapName.Contains(TEXT("Tricity_SukhnaLake_Stab"), ESearchCase::IgnoreCase))
	{
		bIsOutdoorTricityMap = true;
		ActiveRegionDir = TEXT("chandigarh_sukhna_stab");
		MapHeaderTitle = TEXT("TRICITY · SUKHNA LAKE");
		RegionCenterEnu = FVector2D(7369.5, 11230.0);
	}
	else if (MapName.Contains(TEXT("Tricity_SukhnaLake"), ESearchCase::IgnoreCase))
	{
		bIsOutdoorTricityMap = true;
		ActiveRegionDir = TEXT("chandigarh_sukhna");
		MapHeaderTitle = TEXT("TRICITY · SUKHNA LAKE");
		RegionCenterEnu = FVector2D(7369.5, 11230.0);
	}
	else if (MapName.Contains(TEXT("Tricity_Master"), ESearchCase::IgnoreCase)
		|| MapName.Contains(TEXT("Tricity_TerrainLab"), ESearchCase::IgnoreCase)
		|| MapName.Contains(TEXT("Tricity_VehicleLab"), ESearchCase::IgnoreCase))
	{
		bIsOutdoorTricityMap = true;
		ActiveRegionDir = TEXT("mohali_82a_amity");
		MapHeaderTitle = TEXT("TRICITY · SEC 82A");
		RegionCenterEnu = FVector2D::ZeroVector;
	}
	else if (MapName.Contains(TEXT("LV_Tricity_World"), ESearchCase::IgnoreCase))
	{
		// Main Tricity development map: Amity Gate 1 -> City 83A plot-only access pilot.
		bIsOutdoorTricityMap = true;
		ActiveRegionDir = TEXT("itcity_83a");
		MapHeaderTitle = TEXT("TRICITY · AMITY ⇄ IT CITY 83A");
		RegionCenterEnu = FVector2D::ZeroVector;
	}
	else if (MapName.Contains(TEXT("LV_Tricity_FreeRoam_Arcade_Shivalik"), ESearchCase::IgnoreCase))
	{
		// Shivalik copy: corridor radar + OSM roads/water on the P1a terrain + landmarks.json
		// (WorldCompiler/integrations/shivalik_gs2/make_shivalik_radar.py). Centre kept on the corridor so
		// places_resolved.json labels match the Sukhna map; far Shivalik labels come from landmarks.json.
		bIsOutdoorTricityMap = true;
		ActiveRegionDir = TEXT("shivalik_p1a_radar");
		MapHeaderTitle = TEXT("TRICITY · SHIVALIK");
		RegionCenterEnu = FVector2D(3330.0, 5640.0);
	}
	else if (MapName.Contains(TEXT("LV_Tricity_FreeRoam"), ESearchCase::IgnoreCase)
		|| MapName.Contains(TEXT("LV_Tricity_M35"), ESearchCase::IgnoreCase)
		|| MapName.Contains(TEXT("LV_EXP01_"), ESearchCase::IgnoreCase))     // EXP-01 test sector sits on the same corridor coordinates
	{
		// M35 / FreeRoam corridor (Amity 82A <-> Sukhna Lake): GPS-graph roads + built building boxes (WorldCompiler/m35/make_radar_region.py)
		bIsOutdoorTricityMap = true;
		ActiveRegionDir = TEXT("corridor_82a_sukhna_radar");
		MapHeaderTitle = TEXT("TRICITY · 82A ⇄ SUKHNA");
		RegionCenterEnu = FVector2D(3330.0, 5640.0);
	}
	else
	{
		bIsOutdoorTricityMap = false;
		MapHeaderTitle = TEXT("AMITY RADAR");
	}

	if (UGameInstance* GI = InWorld.GetGameInstance())
	{
		if (UAmityGraphicsSettingsSubsystem* Gfx = GI->GetSubsystem<UAmityGraphicsSettingsSubsystem>())
		{
			bVisible = Gfx->GetConfig().bShowMinimap;
		}

		// GPS graph per map (the map-data subsystem lives on the game instance and loads the corridor graph once):
		// the Shivalik copy uses corridor + built P1 roads (integrations/shivalik_roads/make_shivalik_nav_graph.py);
		// any other map that follows it in the same game instance gets the corridor graph back.
		static bool bShivalikGraphActive = false;
		if (UTricityMapDataSubsystem* MapSub = GI->GetSubsystem<UTricityMapDataSubsystem>())
		{
			const bool bShivalik = ActiveRegionDir == TEXT("shivalik_p1a_radar");
			const UTricityHighwayCorridorSubsystem* HwySub = GetWorld() ? GetWorld()->GetSubsystem<UTricityHighwayCorridorSubsystem>() : nullptr;
			const bool bManagedByTricityHighways = HwySub && HwySub->HasCorridorPackage(FName(TEXT("HWY_NH5_V2")));
			const FString Project = FPaths::ProjectDir();
			const FString ShivalikGraph = FPaths::Combine(Project, TEXT("WorldCompiler/WorldData/Compiled_shivalik/roads_p1/shivalik_nav_graph.json"));
			const FString CorridorGraph = FPaths::Combine(Project, TEXT("WorldCompiler/WorldData/Compiled_v3_corridor/corridor_82a_sukhna/corridor_nav_graph_v3.json"));
			if (bShivalik && !bManagedByTricityHighways && FPaths::FileExists(ShivalikGraph))
			{
				bShivalikGraphActive = MapSub->LoadCorridorNavGraph(ShivalikGraph);
			}
			else if ((!bShivalik || bManagedByTricityHighways) && (bShivalikGraphActive || bManagedByTricityHighways) && FPaths::FileExists(CorridorGraph))
			{
				if (!MapSub->IsCorridorGraphLoaded() || bShivalikGraphActive)
				{
					bShivalikGraphActive = !MapSub->LoadCorridorNavGraph(CorridorGraph);
				}
			}
		}
	}

	if (bIsOutdoorTricityMap)
	{
		StartAsyncMapDataLoad();
	}

	CreateMinimapWidget();
}

void UAmityMinimapSubsystem::Deinitialize()
{
	DestroyMinimapWidget();
	Super::Deinitialize();
}

TStatId UAmityMinimapSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UAmityMinimapSubsystem, STATGROUP_Tickables);
}

void UAmityMinimapSubsystem::Tick(float DeltaTime)
{
	UWorld* World = GetWorld();
	if (World == nullptr)
	{
		return;
	}

	// Sync visibility with Graphics Settings if toggled via settings (unless locked hidden by test harness)
	if (!bExternalVisibilityLock)
	{
		if (UGameInstance* GI = World->GetGameInstance())
		{
			if (UAmityGraphicsSettingsSubsystem* Gfx = GI->GetSubsystem<UAmityGraphicsSettingsSubsystem>())
			{
				const bool bConfigVisible = Gfx->GetConfig().bShowMinimap;
				if (bConfigVisible != bVisible)
				{
					bVisible = bConfigVisible;
					if (RootOverlayWidget.IsValid())
					{
						RootOverlayWidget->SetVisibility(bVisible ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed);
					}
				}
			}
		}
	}

	if (!bVisible)
	{
		return;
	}

	// Step aside while the TricityUI full-screen map or inventory is open (they cover the screen; the radar drew on top)
	if (RootOverlayWidget.IsValid())
	{
		const UTricityUIManagerSubsystem* TUI = World->GetGameInstance() ? World->GetGameInstance()->GetSubsystem<UTricityUIManagerSubsystem>() : nullptr;
		const bool bCovered = TUI && (TUI->IsLayerVisible(ETricityUILayer::FullScreenMap) || TUI->IsLayerVisible(ETricityUILayer::InventoryOverlay));
		RootOverlayWidget->SetVisibility(bCovered ? EVisibility::Collapsed : EVisibility::SelfHitTestInvisible);
	}

	// Poll player world location and camera/pawn yaw
	APawn* LocalPawn = nullptr;
	if (APlayerController* PC = World->GetFirstPlayerController())
	{
		LocalPawn = PC->GetPawn();
		FVector CamLoc = FVector::ZeroVector;
		FRotator CamRot = FRotator::ZeroRotator;
		PC->GetPlayerViewPoint(CamLoc, CamRot);

		const FVector TrackLoc = (LocalPawn != nullptr) ? LocalPawn->GetActorLocation() : CamLoc;
		// Unreal cm (X=East, Y=South) -> Local ENU metres (East, North)
		PlayerEnuM.X = TrackLoc.X * 0.01;
		PlayerEnuM.Y = -TrackLoc.Y * 0.01;
		PlayerYawDeg = (LocalPawn != nullptr) ? LocalPawn->GetActorRotation().Yaw : CamRot.Yaw;   // arrow = where the car/player faces, not the free-look camera
	}

	BlipScanAccumSec += DeltaTime;
	if (BlipScanAccumSec >= 0.25f)
	{
		BlipScanAccumSec = 0.0f;
		RefreshDynamicBlips(World, LocalPawn);
	}

	HeaderRefreshAccumSec += DeltaTime;
	if (HeaderRefreshAccumSec >= 0.20f)
	{
		HeaderRefreshAccumSec = 0.0f;
		RefreshHeaderAndFooterText();
	}
}

void UAmityMinimapSubsystem::SetMinimapVisible(bool bInVisible)
{
	bVisible = bInVisible;
	bExternalVisibilityLock = !bInVisible;
	if (RootOverlayWidget.IsValid())
	{
		RootOverlayWidget->SetVisibility(bVisible ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed);
	}
}

void UAmityMinimapSubsystem::ToggleMinimap()
{
	if (UWorld* World = GetWorld())
	{
		if (UGameInstance* GI = World->GetGameInstance())
		{
			if (UAmityGraphicsSettingsSubsystem* Gfx = GI->GetSubsystem<UAmityGraphicsSettingsSubsystem>())
			{
				Gfx->ToggleMinimapVisibility();
				SetMinimapVisible(Gfx->GetConfig().bShowMinimap);
				return;
			}
		}
	}
	SetMinimapVisible(!bVisible);
}

void UAmityMinimapSubsystem::ZoomIn()
{
	ZoomIndex = FMath::Max(0, ZoomIndex - 1);
	RefreshHeaderAndFooterText();
}

void UAmityMinimapSubsystem::ZoomOut()
{
	ZoomIndex = FMath::Min(3, ZoomIndex + 1);
	RefreshHeaderAndFooterText();
}

void UAmityMinimapSubsystem::ToggleRotateWithPlayer()
{
	bRotateWithPlayer = !bRotateWithPlayer;
	if (ModeButtonText.IsValid())
	{
		ModeButtonText->SetText(FText::FromString(bRotateWithPlayer ? TEXT("ROT") : TEXT("N-UP")));
	}
}

float UAmityMinimapSubsystem::GetViewRadiusMetres() const
{
	const int32 Idx = FMath::Clamp(ZoomIndex, 0, 3);
	return bIsOutdoorTricityMap ? ZoomPresetsMetres[Idx] : IndoorZoomPresetsMetres[Idx];
}

void UAmityMinimapSubsystem::CreateMinimapWidget()
{
	if (RootOverlayWidget.IsValid() || GEngine == nullptr || GEngine->GameViewport == nullptr)
	{
		return;
	}

	const FSlateFontInfo HeaderFont = FCoreStyle::GetDefaultFontStyle("Bold", 10);
	const FSlateFontInfo SmallFont = FCoreStyle::GetDefaultFontStyle("Regular", 9);
	const FSlateFontInfo BtnFont = FCoreStyle::GetDefaultFontStyle("Bold", 9);

	SAssignNew(CanvasWidget, SAmityMinimapCanvas)
		.Subsystem(this);

	TSharedRef<SWidget> MinimapPanel =
		SNew(SBorder)
		.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
		.BorderBackgroundColor(FLinearColor(0.06f, 0.07f, 0.09f, 0.92f))
		.Padding(FMargin(4.0f))
		[
			SNew(SVerticalBox)

			// Top bar: Location name + Tile ID + Zoom/Mode buttons
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(2.0f, 1.0f, 2.0f, 3.0f)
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
						SAssignNew(HeaderTitleText, STextBlock)
						.Font(HeaderFont)
						.ColorAndOpacity(FSlateColor(FLinearColor(0.95f, 0.88f, 0.72f, 1.0f)))
						.Text(FText::FromString(MapHeaderTitle))
					]
					+ SVerticalBox::Slot()
					.AutoHeight()
					[
						SAssignNew(HeaderTileText, STextBlock)
						.Font(SmallFont)
						.ColorAndOpacity(FSlateColor(FLinearColor(0.62f, 0.72f, 0.80f, 0.95f)))
						.Text(FText::FromString(TEXT("Tile T_p0000_p0000")))
					]
				]

				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				.Padding(2.0f, 0.0f)
				[
					SNew(SButton)
					.ContentPadding(FMargin(5.0f, 1.0f))
					.OnClicked_Lambda([WeakThis = TWeakObjectPtr<UAmityMinimapSubsystem>(this)]()
					{
						if (UAmityMinimapSubsystem* Self = WeakThis.Get()) { Self->ZoomOut(); }
						return FReply::Handled();
					})
					[
						SNew(STextBlock).Font(BtnFont).Text(FText::FromString(TEXT("-")))
					]
				]

				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				.Padding(2.0f, 0.0f)
				[
					SNew(SButton)
					.ContentPadding(FMargin(5.0f, 1.0f))
					.OnClicked_Lambda([WeakThis = TWeakObjectPtr<UAmityMinimapSubsystem>(this)]()
					{
						if (UAmityMinimapSubsystem* Self = WeakThis.Get()) { Self->ZoomIn(); }
						return FReply::Handled();
					})
					[
						SNew(STextBlock).Font(BtnFont).Text(FText::FromString(TEXT("+")))
					]
				]

				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				.Padding(2.0f, 0.0f, 0.0f, 0.0f)
				[
					SNew(SButton)
					.ContentPadding(FMargin(4.0f, 1.0f))
					.OnClicked_Lambda([WeakThis = TWeakObjectPtr<UAmityMinimapSubsystem>(this)]()
					{
						if (UAmityMinimapSubsystem* Self = WeakThis.Get()) { Self->ToggleRotateWithPlayer(); }
						return FReply::Handled();
					})
					[
						SAssignNew(ModeButtonText, STextBlock)
						.Font(BtnFont)
						.Text(FText::FromString(TEXT("N-UP")))
					]
				]
			]

			// Main Radar Vector Canvas
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(SBorder)
				.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
				.BorderBackgroundColor(FLinearColor(0.28f, 0.14f, 0.16f, 0.85f))
				.Padding(FMargin(1.0f))
				[
					SNew(SBox)
					.WidthOverride(AmityMinimapConst::CanvasSizePx)
					.HeightOverride(AmityMinimapConst::CanvasSizePx)
					[
						CanvasWidget.ToSharedRef()
					]
				]
			]

			// Bottom footer: Coordinates + Zoom scale + Hotkey hint
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(2.0f, 3.0f, 2.0f, 1.0f)
			[
				SAssignNew(FooterCoordText, STextBlock)
				.Font(SmallFont)
				.ColorAndOpacity(FSlateColor(FLinearColor(0.76f, 0.80f, 0.86f, 0.95f)))
				.Text(FText::FromString(TEXT("E:0m N:0m | R:160m | [M] Map")))
			]
		];

	// Dock cleanly at the bottom-left of the viewport
	RootOverlayWidget =
		SNew(SOverlay)
		.Visibility(bVisible ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed)
		+ SOverlay::Slot()
		.HAlign(HAlign_Left)
		.VAlign(VAlign_Bottom)
		.Padding(FMargin(18.0f, 0.0f, 0.0f, 18.0f))
		[
			MinimapPanel
		];

	GEngine->GameViewport->AddViewportWidgetContent(RootOverlayWidget.ToSharedRef(), AmityMinimapConst::ViewportZOrder);
	RefreshHeaderAndFooterText();
}

void UAmityMinimapSubsystem::DestroyMinimapWidget()
{
	if (RootOverlayWidget.IsValid())
	{
		if (GEngine != nullptr && GEngine->GameViewport != nullptr)
		{
			GEngine->GameViewport->RemoveViewportWidgetContent(RootOverlayWidget.ToSharedRef());
		}
		RootOverlayWidget.Reset();
		CanvasWidget.Reset();
		HeaderTitleText.Reset();
		HeaderTileText.Reset();
		FooterCoordText.Reset();
		ModeButtonText.Reset();
	}
}

void UAmityMinimapSubsystem::StartAsyncMapDataLoad()
{
	if (bAsyncLoadStarted)
	{
		return;
	}
	bAsyncLoadStarted = true;

	const FString RegionKey = ActiveRegionDir;
	// Reuse process-wide cached vector data for this specific region if already loaded
	if (const TWeakPtr<FAmityVectorMapData>* Found = GAmityCachedRegionMapData.Find(RegionKey))
	{
		if (TSharedPtr<FAmityVectorMapData> Existing = Found->Pin())
		{
			MapData = Existing;
			return;
		}
	}

	const FString ProjectDir = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir());
	const FVector2D RegCenter = RegionCenterEnu;
	TWeakObjectPtr<UAmityMinimapSubsystem> WeakThis(this);

	Async(EAsyncExecution::ThreadPool, [ProjectDir, RegionKey, RegCenter, WeakThis]()
	{
		TSharedPtr<FAmityVectorMapData> Loaded = LoadTricityVectorDataFromDisk(ProjectDir, RegionKey, RegCenter);

		AsyncTask(ENamedThreads::GameThread, [WeakThis, RegionKey, Loaded]()
		{
			if (Loaded.IsValid() && Loaded->bLoaded)
			{
				GAmityCachedRegionMapData.Add(RegionKey, Loaded);
			}
			if (UAmityMinimapSubsystem* Self = WeakThis.Get())
			{
				Self->MapData = Loaded;
				Self->RefreshHeaderAndFooterText();
			}
		});
	});
}

void UAmityMinimapSubsystem::RefreshDynamicBlips(UWorld* World, const APawn* LocalPawn)
{
	DynamicBlips.Reset();
	if (World == nullptr)
	{
		return;
	}

	const double MaxRangeSq = FMath::Square(static_cast<double>(GetViewRadiusMetres()) * 1.4);

	for (TActorIterator<APawn> It(World); It; ++It)
	{
		const APawn* Pawn = *It;
		if (!IsValid(Pawn) || Pawn == LocalPawn)
		{
			continue;
		}

		const FVector Loc = Pawn->GetActorLocation();
		const FVector2D Enu(Loc.X * 0.01, -Loc.Y * 0.01);
		if (FVector2D::DistSquared(Enu, PlayerEnuM) > MaxRangeSq)
		{
			continue;
		}

		FAmityMapActorBlip Blip;
		Blip.PosEnu = Enu;

		const FString ClassName = Pawn->GetClass()->GetName();
		if (Pawn->IsPlayerControlled())
		{
			// Co-op player blip (bright green)
			Blip.Color = FLinearColor(0.25f, 1.0f, 0.45f, 1.0f);
			Blip.SizePx = 6.0f;
		}
		else if (ClassName.Contains(TEXT("Vehicle")) || ClassName.Contains(TEXT("Car")) || ClassName.Contains(TEXT("Wheeled")))
		{
			// Vehicle blip (gold square)
			Blip.Color = FLinearColor(1.0f, 0.80f, 0.20f, 0.95f);
			Blip.SizePx = 6.0f;
			Blip.bIsSquare = true;
		}
		else
		{
			// NPC / entity blip (crimson)
			Blip.Color = FLinearColor(1.0f, 0.25f, 0.25f, 0.95f);
			Blip.SizePx = 5.0f;
		}

		DynamicBlips.Add(Blip);
	}

	// M3.6 GPS telemetry & route polyline sync via shared UTricityMapDataSubsystem
	ActiveGpsRouteEnu.Reset();
	ActiveGpsGuidanceLine.Empty();
	if (UGameInstance* GI = World->GetGameInstance())
	{
		if (UTricityMapDataSubsystem* MapSub = GI->GetSubsystem<UTricityMapDataSubsystem>())
		{
			if (LocalPawn)
			{
				const FTricityGpsLiveState Gps = MapSub->UpdateGpsTelemetry(
					LocalPawn->GetActorLocation(), LocalPawn->GetVelocity(), ETricityNavMode::Vehicle);
				if (Gps.bRouteActive)
				{
					ActiveGpsRouteEnu = MapSub->GetActiveRoute().WaypointsEnuM;
					const float RemKm = Gps.RemainingDistanceM * 0.001f;
					const int32 EtaMin = FMath::Max(1, FMath::RoundToInt(Gps.EstimatedTravelTimeSec / 60.0f));
					ActiveGpsGuidanceLine = FString::Printf(TEXT("GPS %.1fkm (%dm) · %s"), RemKm, EtaMin, *Gps.NextJunction.InstructionText);
				}
			}
		}
	}
}

void UAmityMinimapSubsystem::RefreshHeaderAndFooterText()
{
	if (!HeaderTileText.IsValid() || !FooterCoordText.IsValid())
	{
		return;
	}

	const int32 RadiusInt = FMath::RoundToInt(GetViewRadiusMetres());
	const int32 EastInt = FMath::RoundToInt(PlayerEnuM.X);
	const int32 NorthInt = FMath::RoundToInt(PlayerEnuM.Y);

	if (bIsOutdoorTricityMap)
	{
		if (HeaderTitleText.IsValid())
		{
			FString Title = MapHeaderTitle;
			const UWorld* World = GetWorld();
			const UGMADAWorldSubsystem* Gmada = World ? World->GetSubsystem<UGMADAWorldSubsystem>() : nullptr;
			const UGMADAGeoSubsystem* Geo = World ? World->GetSubsystem<UGMADAGeoSubsystem>() : nullptr;
			if (Gmada && Geo && Gmada->IsPilotActive())
			{
				if (const FGMADASectorDescriptor* Area = Geo->FindSector(Gmada->GetPlayerLocation().AreaId))
				{
					Title = UTricitySectorBannerSubsystem::ShortLabel(Area->OfficialName).ToUpper();
				}
			}
			HeaderTitleText->SetText(FText::FromString(Title));
		}
		if (!ActiveGpsGuidanceLine.IsEmpty())
		{
			HeaderTileText->SetText(FText::FromString(ActiveGpsGuidanceLine));
		}
		else
		{
			const FString TileId = ComputeTileId(PlayerEnuM.X, PlayerEnuM.Y);
			const bool bReady = MapData.IsValid() && MapData->bLoaded;
			HeaderTileText->SetText(FText::FromString(
				bReady
				? FString::Printf(TEXT("%s · %d roads · %d bldgs"), *TileId, MapData->Roads.Num(), MapData->Buildings.Num())
				: FString::Printf(TEXT("%s · Loading map..."), *TileId)));
		}
	}
	else if (UWorld* World = GetWorld())
	{
		FString CleanMap = World->GetMapName();
		CleanMap.RemoveFromStart(World->StreamingLevelsPrefix);
		HeaderTileText->SetText(FText::FromString(FString::Printf(TEXT("Indoor · %s"), *CleanMap)));
	}

	FooterCoordText->SetText(FText::FromString(FString::Printf(
		TEXT("E:%+dm N:%+dm | %dm | [M] Map [[/]]"),
		EastInt,
		NorthInt,
		RadiusInt)));
}

FString UAmityMinimapSubsystem::ComputeTileId(double EnuX, double EnuY)
{
	const int32 Tx = FMath::FloorToInt(EnuX / AmityMinimapConst::TileSizeMetres);
	const int32 Ty = FMath::FloorToInt(EnuY / AmityMinimapConst::TileSizeMetres);
	const TCHAR SignX = (Tx >= 0) ? TEXT('p') : TEXT('n');
	const TCHAR SignY = (Ty >= 0) ? TEXT('p') : TEXT('n');
	return FString::Printf(TEXT("T_%c%04d_%c%04d"), SignX, FMath::Abs(Tx), SignY, FMath::Abs(Ty));
}

TSharedPtr<FAmityVectorMapData> UAmityMinimapSubsystem::LoadTricityVectorDataFromDisk(
	const FString& ProjectDir,
	const FString& RegionDir,
	const FVector2D& InRegionCenterEnu)
{
	TSharedPtr<FAmityVectorMapData> Data = MakeShared<FAmityVectorMapData>();

	const FString CompiledDir = FPaths::Combine(ProjectDir, TEXT("WorldCompiler/WorldData/Compiled"), RegionDir);
	const FString PlacesPath = FPaths::Combine(ProjectDir, TEXT("WorldCompiler/WorldData/places_resolved.json"));
	const bool bIsSukhna = RegionDir.Contains(TEXT("sukhna"), ESearchCase::IgnoreCase);

	// Region-appropriate primary landmarks
	if (bIsSukhna)
	{
		auto AddPin = [&Data](const TCHAR* Label, double X, double Y, bool bPri)
		{
			FAmityMapLandmark Pin;
			Pin.Label = Label;
			Pin.PosEnu = FVector2D(X, Y);
			Pin.bPrimary = bPri;
			Data->Landmarks.Add(Pin);
		};
		AddPin(TEXT("SUKHNA LAKE"), 7369.5, 11230.0, true);
		AddPin(TEXT("ENTRANCE PLAZA"), 6648.0, 11552.0, false);
		AddPin(TEXT("CHEF LAKEVIEW"), 6631.0, 11590.0, false);
		AddPin(TEXT("BOATING"), 6705.0, 11528.0, false);
		AddPin(TEXT("LAKE CLUB"), 6611.0, 11663.0, false);
		AddPin(TEXT("SHOE ISLAND"), 6794.1, 11600.7, false);
		AddPin(TEXT("PROMENADE"), 7425.0, 10650.0, false);
		AddPin(TEXT("GARDEN OF SILENCE"), 8561.0, 10853.0, false);
		AddPin(TEXT("GARDEN OF SILENCE"), 8810.0, 10935.0, false);
		AddPin(TEXT("SAROVAR PATH"), 6420.0, 11220.0, false);
	}
	else
	{
		FAmityMapLandmark AmityPin;
		AmityPin.Label = TEXT("AMITY");
		AmityPin.PosEnu = FVector2D::ZeroVector;
		AmityPin.bPrimary = true;
		Data->Landmarks.Add(AmityPin);
	}

	// 1. Parse roads.json
	{
		FString JsonStr;
		if (FFileHelper::LoadFileToString(JsonStr, *FPaths::Combine(CompiledDir, TEXT("roads.json"))))
		{
			TSharedPtr<FJsonObject> RootObj;
			TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(JsonStr);
			if (FJsonSerializer::Deserialize(Reader, RootObj) && RootObj.IsValid())
			{
				const TArray<TSharedPtr<FJsonValue>>* RoadsArr = nullptr;
				if (RootObj->TryGetArrayField(TEXT("roads"), RoadsArr) && RoadsArr != nullptr)
				{
					Data->Roads.Reserve(RoadsArr->Num());
					for (const TSharedPtr<FJsonValue>& Val : *RoadsArr)
					{
						const TSharedPtr<FJsonObject> RoadObj = Val.IsValid() ? Val->AsObject() : nullptr;
						if (!RoadObj.IsValid())
						{
							continue;
						}

						const TArray<TSharedPtr<FJsonValue>>* PtsArr = nullptr;
						if (!RoadObj->TryGetArrayField(TEXT("points"), PtsArr) || PtsArr == nullptr || PtsArr->Num() < 2)
						{
							continue;
						}

						FAmityMapRoad Road;
						FString Kind, Highway;
						RoadObj->TryGetStringField(TEXT("kind"), Kind);
						RoadObj->TryGetStringField(TEXT("highway"), Highway);

						double WidthVal = 5.0;
						RoadObj->TryGetNumberField(TEXT("width_m"), WidthVal);
						Road.WidthM = static_cast<float>(FMath::Clamp(WidthVal, 1.5, 22.0));

						if (Kind.Equals(TEXT("footpath"), ESearchCase::IgnoreCase) || Highway.Contains(TEXT("foot")) || Highway.Contains(TEXT("path")))
						{
							Road.Tier = 0;
						}
						else if (Highway.Contains(TEXT("primary")) || Highway.Contains(TEXT("secondary")) || Highway.Contains(TEXT("trunk")))
						{
							Road.Tier = 3;
						}
						else if (Highway.Contains(TEXT("tertiary")) || Highway.Contains(TEXT("unclassified")))
						{
							Road.Tier = 2;
						}
						else
						{
							Road.Tier = 1;
						}

						Road.BoundsMin = FVector2D(1e9, 1e9);
						Road.BoundsMax = FVector2D(-1e9, -1e9);
						Road.PointsEnu.Reserve(PtsArr->Num());

						for (const TSharedPtr<FJsonValue>& PtVal : *PtsArr)
						{
							const TArray<TSharedPtr<FJsonValue>>* Pair = nullptr;
							if (PtVal.IsValid() && PtVal->TryGetArray(Pair) && Pair != nullptr && Pair->Num() >= 2)
							{
								const double Px = (*Pair)[0]->AsNumber();
								const double Py = (*Pair)[1]->AsNumber();
								Road.PointsEnu.Emplace(Px, Py);
								Road.BoundsMin.X = FMath::Min(Road.BoundsMin.X, Px);
								Road.BoundsMin.Y = FMath::Min(Road.BoundsMin.Y, Py);
								Road.BoundsMax.X = FMath::Max(Road.BoundsMax.X, Px);
								Road.BoundsMax.Y = FMath::Max(Road.BoundsMax.Y, Py);
							}
						}

						if (Road.PointsEnu.Num() >= 2)
						{
							Data->Roads.Add(MoveTemp(Road));
						}
					}
				}
			}
		}
	}

	// 2. Parse buildings.json or buildings_3d.json (root JSON array)
	{
		FString JsonStr;
		const FString BldPrimary = FPaths::Combine(CompiledDir, TEXT("buildings.json"));
		const FString Bld3D = FPaths::Combine(CompiledDir, TEXT("buildings_3d.json"));
		if (FFileHelper::LoadFileToString(JsonStr, *BldPrimary) || FFileHelper::LoadFileToString(JsonStr, *Bld3D))
		{
			TArray<TSharedPtr<FJsonValue>> BldgsArr;
			TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(JsonStr);
			if (FJsonSerializer::Deserialize(Reader, BldgsArr))
			{
				Data->Buildings.Reserve(BldgsArr.Num());
				for (const TSharedPtr<FJsonValue>& Val : BldgsArr)
				{
					const TSharedPtr<FJsonObject> Obj = Val.IsValid() ? Val->AsObject() : nullptr;
					if (!Obj.IsValid())
					{
						continue;
					}

					// Skip buildings suppressed by Amity campus exclusion zone override
					const TSharedPtr<FJsonValue> OverrideVal = Obj->TryGetField(TEXT("override"));
					if (OverrideVal.IsValid() && !OverrideVal->IsNull())
					{
						continue;
					}

					const TSharedPtr<FJsonObject>* ObbObj = nullptr;
					if (!Obj->TryGetObjectField(TEXT("obb"), ObbObj) || ObbObj == nullptr || !(*ObbObj).IsValid())
					{
						continue;
					}

					double Cx = 0.0, Cy = 0.0, Len = 8.0, Wid = 6.0, YawDeg = 0.0;
					(*ObbObj)->TryGetNumberField(TEXT("cx"), Cx);
					(*ObbObj)->TryGetNumberField(TEXT("cy"), Cy);
					(*ObbObj)->TryGetNumberField(TEXT("length"), Len);
					(*ObbObj)->TryGetNumberField(TEXT("width"), Wid);
					(*ObbObj)->TryGetNumberField(TEXT("yaw_deg"), YawDeg);

					FAmityMapBuilding Bldg;
					Bldg.CenterEnu = FVector2D(Cx, Cy);
					Bldg.LengthM = static_cast<float>(FMath::Max(2.0, Len));
					Bldg.WidthM = static_cast<float>(FMath::Max(2.0, Wid));
					Bldg.YawRad = FMath::DegreesToRadians(static_cast<float>(YawDeg));
					Bldg.RadiusM = 0.5f * FMath::Sqrt(Bldg.LengthM * Bldg.LengthM + Bldg.WidthM * Bldg.WidthM);

					FString BldgClass;
					Obj->TryGetStringField(TEXT("class"), BldgClass);
					if (BldgClass.Equals(TEXT("commercial"), ESearchCase::IgnoreCase) || BldgClass.Equals(TEXT("public"), ESearchCase::IgnoreCase))
					{
						Bldg.ClassKind = 1;
					}
					else if (BldgClass.Equals(TEXT("minor"), ESearchCase::IgnoreCase))
					{
						Bldg.ClassKind = 2;
					}
					else
					{
						Bldg.ClassKind = 0;
					}

					Data->Buildings.Add(Bldg);
				}
			}
		}
	}

	// 3. Parse landuse.json
	{
		FString JsonStr;
		if (FFileHelper::LoadFileToString(JsonStr, *FPaths::Combine(CompiledDir, TEXT("landuse.json"))))
		{
			TSharedPtr<FJsonObject> RootObj;
			TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(JsonStr);
			if (FJsonSerializer::Deserialize(Reader, RootObj) && RootObj.IsValid())
			{
				const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
				if (RootObj->TryGetArrayField(TEXT("landuse"), Arr) && Arr != nullptr)
				{
					for (const TSharedPtr<FJsonValue>& Val : *Arr)
					{
						const TSharedPtr<FJsonObject> Obj = Val.IsValid() ? Val->AsObject() : nullptr;
						if (!Obj.IsValid())
						{
							continue;
						}

						FString Cls;
						Obj->TryGetStringField(TEXT("class"), Cls);

						double AreaM2 = 0.0;
						Obj->TryGetNumberField(TEXT("area_m2"), AreaM2);
						if (AreaM2 > 200000.0 && !Cls.Equals(TEXT("water"), ESearchCase::IgnoreCase))
						{
							continue; // Skip huge outer sector zoning polygons (keep major lakes/waterbodies!)
						}

						const TArray<TSharedPtr<FJsonValue>>* RingArr = nullptr;
						if (!Obj->TryGetArrayField(TEXT("ring"), RingArr) || RingArr == nullptr || RingArr->Num() < 3)
						{
							continue;
						}

						FAmityMapLanduse Zone;
						if (Cls.Equals(TEXT("water"), ESearchCase::IgnoreCase))
						{
							Zone.Color = FLinearColor(0.16f, 0.48f, 0.78f, 0.75f);
						}
						else if (Cls.Equals(TEXT("construction"), ESearchCase::IgnoreCase))
						{
							Zone.Color = FLinearColor(0.55f, 0.42f, 0.24f, 0.50f);
						}
						else
						{
							Zone.Color = FLinearColor(0.18f, 0.52f, 0.26f, 0.65f); // Park / grass / sports / scrub
						}

						Zone.BoundsMin = FVector2D(1e9, 1e9);
						Zone.BoundsMax = FVector2D(-1e9, -1e9);
						Zone.RingEnu.Reserve(RingArr->Num());

						for (const TSharedPtr<FJsonValue>& PtVal : *RingArr)
						{
							const TArray<TSharedPtr<FJsonValue>>* Pair = nullptr;
							if (PtVal.IsValid() && PtVal->TryGetArray(Pair) && Pair != nullptr && Pair->Num() >= 2)
							{
								const double Px = (*Pair)[0]->AsNumber();
								const double Py = (*Pair)[1]->AsNumber();
								Zone.RingEnu.Emplace(Px, Py);
								Zone.BoundsMin.X = FMath::Min(Zone.BoundsMin.X, Px);
								Zone.BoundsMin.Y = FMath::Min(Zone.BoundsMin.Y, Py);
								Zone.BoundsMax.X = FMath::Max(Zone.BoundsMax.X, Px);
								Zone.BoundsMax.Y = FMath::Max(Zone.BoundsMax.Y, Py);
							}
						}

						if (Zone.RingEnu.Num() >= 3)
						{
							Data->Landuses.Add(MoveTemp(Zone));
						}
					}
				}
			}
		}
	}

	// 3b. Parse terrain_override_registry.json for major lake waterbody outlines (e.g., Sukhna Lake multipolygon)
	{
		FString JsonStr;
		if (FFileHelper::LoadFileToString(JsonStr, *FPaths::Combine(CompiledDir, TEXT("terrain_override_registry.json"))))
		{
			TSharedPtr<FJsonObject> RootObj;
			TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(JsonStr);
			if (FJsonSerializer::Deserialize(Reader, RootObj) && RootObj.IsValid())
			{
				const TArray<TSharedPtr<FJsonValue>>* OvArr = nullptr;
				if (RootObj->TryGetArrayField(TEXT("overrides"), OvArr) && OvArr != nullptr)
				{
					for (const TSharedPtr<FJsonValue>& Val : *OvArr)
					{
						const TSharedPtr<FJsonObject> Obj = Val.IsValid() ? Val->AsObject() : nullptr;
						if (!Obj.IsValid()) { continue; }
						FString Op;
						Obj->TryGetStringField(TEXT("operation"), Op);
						if (!Op.Equals(TEXT("water_elevation_override"), ESearchCase::IgnoreCase)) { continue; }
						const TSharedPtr<FJsonObject>* ShapeObj = nullptr;
						const TArray<TSharedPtr<FJsonValue>>* RingArr = nullptr;
						if (!Obj->TryGetObjectField(TEXT("shape"), ShapeObj) || !ShapeObj || !(*ShapeObj).IsValid()) { continue; }
						if (!(*ShapeObj)->TryGetArrayField(TEXT("ring_local_m"), RingArr) || !RingArr || RingArr->Num() < 3) { continue; }

						FAmityMapLanduse LakeZone;
						LakeZone.Color = FLinearColor(0.18f, 0.68f, 0.88f, 0.92f);
						LakeZone.BoundsMin = FVector2D(1e9, 1e9);
						LakeZone.BoundsMax = FVector2D(-1e9, -1e9);
						LakeZone.RingEnu.Reserve(RingArr->Num());
						for (const TSharedPtr<FJsonValue>& PtVal : *RingArr)
						{
							const TArray<TSharedPtr<FJsonValue>>* Pair = nullptr;
							if (PtVal.IsValid() && PtVal->TryGetArray(Pair) && Pair && Pair->Num() >= 2)
							{
								const double Px = (*Pair)[0]->AsNumber();
								const double Py = (*Pair)[1]->AsNumber();
								LakeZone.RingEnu.Emplace(Px, Py);
								LakeZone.BoundsMin.X = FMath::Min(LakeZone.BoundsMin.X, Px);
								LakeZone.BoundsMin.Y = FMath::Min(LakeZone.BoundsMin.Y, Py);
								LakeZone.BoundsMax.X = FMath::Max(LakeZone.BoundsMax.X, Px);
								LakeZone.BoundsMax.Y = FMath::Max(LakeZone.BoundsMax.Y, Py);
							}
						}
						if (LakeZone.RingEnu.Num() >= 3)
						{
							Data->Landuses.Add(MoveTemp(LakeZone));
						}
					}
				}
			}
		}
	}

	// 4. Parse places_resolved.json for nearby landmark labels (within 2.8 km of active region center)
	{
		FString JsonStr;
		if (FFileHelper::LoadFileToString(JsonStr, *PlacesPath))
		{
			TSharedPtr<FJsonObject> RootObj;
			TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(JsonStr);
			if (FJsonSerializer::Deserialize(Reader, RootObj) && RootObj.IsValid())
			{
				const TArray<TSharedPtr<FJsonValue>>* PlacesArr = nullptr;
				if (RootObj->TryGetArrayField(TEXT("places"), PlacesArr) && PlacesArr != nullptr)
				{
					for (const TSharedPtr<FJsonValue>& Val : *PlacesArr)
					{
						const TSharedPtr<FJsonObject> Obj = Val.IsValid() ? Val->AsObject() : nullptr;
						if (!Obj.IsValid())
						{
							continue;
						}

						FString Status, PlaceName;
						Obj->TryGetStringField(TEXT("status"), Status);
						Obj->TryGetStringField(TEXT("place"), PlaceName);
						if (!Status.Equals(TEXT("resolved"), ESearchCase::IgnoreCase) || PlaceName.IsEmpty())
						{
							continue;
						}

						const TArray<TSharedPtr<FJsonValue>>* LocalArr = nullptr;
						if (!Obj->TryGetArrayField(TEXT("local_m"), LocalArr) || LocalArr == nullptr || LocalArr->Num() < 2)
						{
							continue;
						}

						const double Px = (*LocalArr)[0]->AsNumber();
						const double Py = (*LocalArr)[1]->AsNumber();
						if (FMath::Abs(Px - InRegionCenterEnu.X) > 2800.0 || FMath::Abs(Py - InRegionCenterEnu.Y) > 2800.0)
						{
							continue;
						}

						FAmityMapLandmark Pin;
						Pin.Label = PlaceName.Replace(TEXT("_"), TEXT(" "));
						Pin.PosEnu = FVector2D(Px, Py);
						Pin.bPrimary = false;
						Data->Landmarks.Add(MoveTemp(Pin));
					}
				}
			}
		}
	}

	// 5. Optional region landmarks.json: {"landmarks":[{"label","x","y","primary"}]} (ENU metres), no distance cut
	{
		FString JsonStr;
		if (FFileHelper::LoadFileToString(JsonStr, *FPaths::Combine(CompiledDir, TEXT("landmarks.json"))))
		{
			TSharedPtr<FJsonObject> RootObj;
			TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(JsonStr);
			const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
			if (FJsonSerializer::Deserialize(Reader, RootObj) && RootObj.IsValid()
				&& RootObj->TryGetArrayField(TEXT("landmarks"), Arr) && Arr != nullptr)
			{
				for (const TSharedPtr<FJsonValue>& Val : *Arr)
				{
					const TSharedPtr<FJsonObject> Obj = Val.IsValid() ? Val->AsObject() : nullptr;
					FAmityMapLandmark Pin;
					double Px = 0.0, Py = 0.0;
					if (!Obj.IsValid() || !Obj->TryGetStringField(TEXT("label"), Pin.Label) || Pin.Label.IsEmpty()
						|| !Obj->TryGetNumberField(TEXT("x"), Px) || !Obj->TryGetNumberField(TEXT("y"), Py))
					{
						continue;
					}
					Pin.PosEnu = FVector2D(Px, Py);
					Obj->TryGetBoolField(TEXT("primary"), Pin.bPrimary);
					Data->Landmarks.Add(MoveTemp(Pin));
				}
			}
		}
	}

	Data->bLoaded = (Data->Roads.Num() > 0 || Data->Buildings.Num() > 0);
	return Data;
}
