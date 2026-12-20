#include "TricitySectorBanner.h"

#include "AmityStartMenu.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GMADAGeoSubsystem.h"
#include "GMADAWorldSubsystem.h"
#include "Styling/CoreStyle.h"
#include "TricityUIManagerSubsystem.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace TricitySectorBannerConst
{
	constexpr int32 ViewportZOrder = 460;
	constexpr float FadeInSeconds = 0.45f;
	constexpr float HoldSeconds = 3.6f;
	constexpr float FadeOutSeconds = 0.9f;
}

bool UTricitySectorBannerSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld() && World->GetNetMode() != NM_DedicatedServer && Super::ShouldCreateSubsystem(Outer);
}

void UTricitySectorBannerSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (UGMADAWorldSubsystem* Gmada = InWorld.GetSubsystem<UGMADAWorldSubsystem>())
	{
		LocationHandle = Gmada->OnPlayerLocationChanged.AddUObject(this, &UTricitySectorBannerSubsystem::HandleLocationChanged);
	}
}

void UTricitySectorBannerSubsystem::Deinitialize()
{
	if (UWorld* World = GetWorld())
	{
		if (UGMADAWorldSubsystem* Gmada = World->GetSubsystem<UGMADAWorldSubsystem>())
		{
			Gmada->OnPlayerLocationChanged.Remove(LocationHandle);
		}
	}
	LocationHandle.Reset();
	DestroyWidget();
	Super::Deinitialize();
}

TStatId UTricitySectorBannerSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UTricitySectorBannerSubsystem, STATGROUP_Tickables);
}

FString UTricitySectorBannerSubsystem::ShortLabel(const FString& OfficialName)
{
	FString Left, Right;
	return OfficialName.Split(TEXT(","), &Left, &Right) ? Left.TrimStartAndEnd() : OfficialName;
}

void UTricitySectorBannerSubsystem::HandleLocationChanged(const FGMADAPlayerLocation& Previous, const FGMADAPlayerLocation& Current)
{
	const UWorld* World = GetWorld();
	const UGMADAGeoSubsystem* Geo = World ? World->GetSubsystem<UGMADAGeoSubsystem>() : nullptr;
	if (!Geo)
	{
		return;
	}
	const FGMADASectorDescriptor* Area = Geo->FindSector(Current.AreaId);
	const FGMADASectorDescriptor* Parcel = Geo->FindSector(Current.ParcelId);

	if (Area && Current.AreaId != Previous.AreaId)
	{
		FString Left, City;
		FString Subtitle = Area->OfficialName.Split(TEXT(","), &Left, &City) ? City.TrimStartAndEnd() : FString();
		if (Parcel)
		{
			Subtitle = Subtitle.IsEmpty() ? Parcel->OfficialName : Subtitle + TEXT("  \u00B7  ") + Parcel->OfficialName;
		}
		if (Area->Evidence == EGMADAEvidenceStatus::Proposed)
		{
			Subtitle += TEXT("  \u00B7  provisional boundary");
		}
		Show(ShortLabel(Area->OfficialName).ToUpper(), Subtitle);
	}
	else if (Parcel && Current.ParcelId != Previous.ParcelId)
	{
		Show(Parcel->OfficialName.ToUpper(), Area ? Area->OfficialName : FString());
	}
}

void UTricitySectorBannerSubsystem::Show(const FString& Title, const FString& Subtitle)
{
	EnsureWidget();
	if (!Root.IsValid())
	{
		return;
	}
	TitleText->SetText(FText::FromString(Title));
	SubtitleText->SetText(FText::FromString(Subtitle));
	SubtitleText->SetVisibility(Subtitle.IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible);
	Root->SetRenderOpacity(0.f);
	Root->SetVisibility(EVisibility::HitTestInvisible);
	Age = 0.f;
}

bool UTricitySectorBannerSubsystem::IsSuppressed() const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return true;
	}
	if (const UAmityStartMenu* Menu = World->GetSubsystem<UAmityStartMenu>())
	{
		if (Menu->IsMenuOpen())
		{
			return true;
		}
	}
	const UTricityUIManagerSubsystem* TUI = World->GetGameInstance() ? World->GetGameInstance()->GetSubsystem<UTricityUIManagerSubsystem>() : nullptr;
	return TUI && (TUI->IsLayerVisible(ETricityUILayer::FullScreenMap) || TUI->IsLayerVisible(ETricityUILayer::InventoryOverlay));
}

void UTricitySectorBannerSubsystem::Tick(float DeltaTime)
{
	using namespace TricitySectorBannerConst;
	if (!Root.IsValid())
	{
		Age = -1.f;
		return;
	}
	Age += DeltaTime;
	const float Total = FadeInSeconds + HoldSeconds + FadeOutSeconds;
	if (Age >= Total)
	{
		Root->SetVisibility(EVisibility::Collapsed);
		Age = -1.f;
		return;
	}
	float Alpha = 1.f;
	if (Age < FadeInSeconds)
	{
		Alpha = Age / FadeInSeconds;
	}
	else if (Age > FadeInSeconds + HoldSeconds)
	{
		Alpha = 1.f - (Age - FadeInSeconds - HoldSeconds) / FadeOutSeconds;
	}
	Root->SetRenderOpacity(IsSuppressed() ? 0.f : FMath::Clamp(Alpha, 0.f, 1.f));
}

void UTricitySectorBannerSubsystem::EnsureWidget()
{
	if (Root.IsValid() || !GEngine || !GEngine->GameViewport)
	{
		return;
	}
	const FSlateFontInfo TitleFont = FCoreStyle::GetDefaultFontStyle("Bold", 26);
	const FSlateFontInfo SubtitleFont = FCoreStyle::GetDefaultFontStyle("Regular", 13);

	Root = SNew(SOverlay)
		.Visibility(EVisibility::Collapsed)
		+ SOverlay::Slot()
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Top)
		.Padding(FMargin(0.f, 84.f, 0.f, 0.f))
		[
			SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
			.BorderBackgroundColor(FLinearColor(0.04f, 0.05f, 0.07f, 0.62f))
			.Padding(FMargin(28.f, 10.f, 28.f, 12.f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot()
				.AutoHeight()
				.HAlign(HAlign_Center)
				[
					SAssignNew(TitleText, STextBlock)
					.Font(TitleFont)
					.ColorAndOpacity(FSlateColor(FLinearColor(0.97f, 0.91f, 0.76f, 1.f)))
					.ShadowOffset(FVector2D(1.5f, 1.5f))
					.ShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.8f))
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.HAlign(HAlign_Center)
				.Padding(FMargin(0.f, 5.f, 0.f, 5.f))
				[
					SNew(SBox)
					.WidthOverride(220.f)
					.HeightOverride(2.f)
					[
						SNew(SBorder)
						.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
						.BorderBackgroundColor(FLinearColor(0.86f, 0.42f, 0.30f, 0.9f))
					]
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.HAlign(HAlign_Center)
				[
					SAssignNew(SubtitleText, STextBlock)
					.Font(SubtitleFont)
					.ColorAndOpacity(FSlateColor(FLinearColor(0.80f, 0.85f, 0.90f, 0.95f)))
				]
			]
		];

	GEngine->GameViewport->AddViewportWidgetContent(Root.ToSharedRef(), TricitySectorBannerConst::ViewportZOrder);
}

void UTricitySectorBannerSubsystem::DestroyWidget()
{
	if (Root.IsValid() && GEngine && GEngine->GameViewport)
	{
		GEngine->GameViewport->RemoveViewportWidgetContent(Root.ToSharedRef());
	}
	Root.Reset();
	TitleText.Reset();
	SubtitleText.Reset();
	Age = -1.f;
}
