#include "STricityComicViewer.h"

#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Styling/SlateBrush.h"
#include "TricityComicImages.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SConstraintCanvas.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "TricityComic"

namespace TricityComicStyle
{
	constexpr float FrameWidth = 4.f;
	constexpr float CharsPerSecond = 52.f;
	constexpr float PanelRevealSeconds = 0.3f;
	constexpr float TextPopSeconds = 0.16f;
	constexpr float PageFadeOutSeconds = 0.16f;
	constexpr float PageFadeInSeconds = 0.24f;
	constexpr float ViewFadeSeconds = 0.3f;
	constexpr float SkipHoldSeconds = 1.0f;
	constexpr float GuidedDim = 0.38f;
	constexpr float MaxZoom = 2.2f;
	constexpr float SkipBarWidth = 160.f;

	FLinearColor Hex(uint32 Rgb, float Alpha = 1.f)
	{
		FLinearColor Color(FColor(static_cast<uint8>((Rgb >> 16) & 0xFF), static_cast<uint8>((Rgb >> 8) & 0xFF), static_cast<uint8>(Rgb & 0xFF)));
		Color.A = Alpha;
		return Color;
	}

	FLinearColor Muted() { return Hex(0xB9B2A4); }
	FLinearColor Gold() { return Hex(0xF4B800); }

	struct FTextStyle
	{
		bool bHasBox = true;
		FSlateBrush Box;
		FName Typeface = TEXT("Regular");
		float FontSize = 20.f;
		FLinearColor TextColor = FLinearColor::Black;
		FMargin Padding = FMargin(18.f, 11.f);
		ETextJustify::Type Justify = ETextJustify::Center;
		FLinearColor TailFill = FLinearColor::White;
		FLinearColor TailOutline = FLinearColor::Black;
		float TailOutlineWidth = 2.5f;
	};

	FSlateBrush MakeBox(const FLinearColor& Fill, const FLinearColor& Outline, float OutlineWidth, float Radius, bool bFullyRounded = false)
	{
		FSlateBrush Brush;
		Brush.DrawAs = ESlateBrushDrawType::RoundedBox;
		Brush.TintColor = FSlateColor(Fill);
		Brush.OutlineSettings.CornerRadii = FVector4(Radius, Radius, Radius, Radius);
		Brush.OutlineSettings.Color = FSlateColor(Outline);
		Brush.OutlineSettings.Width = OutlineWidth;
		Brush.OutlineSettings.RoundingType = bFullyRounded ? ESlateBrushRoundingType::HalfHeightRadius : ESlateBrushRoundingType::FixedRadius;
		return Brush;
	}

	const FTextStyle& Get(ETricityComicTextKind Kind)
	{
		static const TArray<FTextStyle> Styles = []()
		{
			TArray<FTextStyle> Out;
			Out.SetNum(static_cast<int32>(ETricityComicTextKind::Title) + 1);

			FTextStyle& Caption = Out[static_cast<int32>(ETricityComicTextKind::Caption)];
			Caption.Box = MakeBox(Hex(0xFFE08A), FLinearColor::Black, 2.f, 3.f);
			Caption.Typeface = TEXT("Bold");
			Caption.FontSize = 17.f;
			Caption.TextColor = Hex(0x1E1A12);
			Caption.Padding = FMargin(14.f, 8.f);
			Caption.Justify = ETextJustify::Left;

			FTextStyle& Speech = Out[static_cast<int32>(ETricityComicTextKind::Speech)];
			Speech.Box = MakeBox(FLinearColor::White, FLinearColor::Black, 2.5f, 24.f);
			Speech.FontSize = 21.f;
			Speech.Padding = FMargin(20.f, 12.f);

			FTextStyle& Thought = Out[static_cast<int32>(ETricityComicTextKind::Thought)];
			Thought.Box = MakeBox(FLinearColor::White, FLinearColor::Black, 2.f, 0.f, true);
			Thought.Typeface = TEXT("Italic");
			Thought.FontSize = 20.f;
			Thought.TextColor = Hex(0x202020);
			Thought.Padding = FMargin(30.f, 16.f);
			Thought.TailOutlineWidth = 2.f;

			FTextStyle& Shout = Out[static_cast<int32>(ETricityComicTextKind::Shout)];
			Shout.Box = MakeBox(FLinearColor::White, Hex(0xB3261E), 4.5f, 6.f);
			Shout.Typeface = TEXT("Bold");
			Shout.FontSize = 24.f;
			Shout.Padding = FMargin(20.f, 12.f);
			Shout.TailOutline = Hex(0xB3261E);
			Shout.TailOutlineWidth = 4.f;

			FTextStyle& Whisper = Out[static_cast<int32>(ETricityComicTextKind::Whisper)];
			Whisper.Box = MakeBox(FLinearColor(1.f, 1.f, 1.f, 0.92f), Hex(0x8A8F98), 1.5f, 24.f);
			Whisper.Typeface = TEXT("Italic");
			Whisper.FontSize = 18.f;
			Whisper.TextColor = Hex(0x3A3D44);
			Whisper.TailFill = FLinearColor(1.f, 1.f, 1.f, 0.92f);
			Whisper.TailOutline = Hex(0x8A8F98);
			Whisper.TailOutlineWidth = 1.5f;

			FTextStyle& Phone = Out[static_cast<int32>(ETricityComicTextKind::Phone)];
			Phone.Box = MakeBox(Hex(0xE3F0FF), Hex(0x1E5AA8), 2.5f, 10.f);
			Phone.FontSize = 20.f;
			Phone.TextColor = Hex(0x0E1F3A);
			Phone.TailFill = Hex(0xE3F0FF);
			Phone.TailOutline = Hex(0x1E5AA8);

			FTextStyle& Sign = Out[static_cast<int32>(ETricityComicTextKind::Sign)];
			Sign.Box = MakeBox(FLinearColor::White, FLinearColor::White, 3.f, 5.f);
			Sign.Typeface = TEXT("Bold");
			Sign.FontSize = 22.f;
			Sign.TextColor = FLinearColor::White;
			Sign.Padding = FMargin(22.f, 14.f);

			FTextStyle& Sfx = Out[static_cast<int32>(ETricityComicTextKind::Sfx)];
			Sfx.bHasBox = false;
			Sfx.Typeface = TEXT("Bold");
			Sfx.FontSize = 56.f;
			Sfx.TextColor = Hex(0xFFD23F);

			FTextStyle& Title = Out[static_cast<int32>(ETricityComicTextKind::Title)];
			Title.bHasBox = false;
			Title.Typeface = TEXT("Bold");
			Title.FontSize = 40.f;
			Title.TextColor = Hex(0xF2EADB);
			return Out;
		}();
		return Styles[static_cast<int32>(Kind)];
	}

	const FSlateBrush& BubbleBrush()
	{
		static const FSlateBrush Brush = MakeBox(FLinearColor::White, FLinearColor::Black, 2.f, 0.f, true);
		return Brush;
	}

	FLinearColor SpeakerColor(const FString& Speaker)
	{
		static const uint32 Palette[] = { 0x1E5AA8, 0xB3261E, 0x2E7D32, 0x6A1B9A, 0xE65100, 0x00838F };
		if (Speaker.Equals(TEXT("You"), ESearchCase::IgnoreCase))
		{
			return Hex(Palette[0]);
		}
		return Hex(Palette[1 + GetTypeHash(Speaker.ToLower()) % (UE_ARRAY_COUNT(Palette) - 1)]);
	}

	float EaseOutBack(float T)
	{
		const float C1 = 1.70158f;
		const float C3 = C1 + 1.f;
		const float X = FMath::Clamp(T, 0.f, 1.f) - 1.f;
		return 1.f + C3 * X * X * X + C1 * X * X;
	}
}

/** Balloon tails for one panel: under the balloons (outline and fill), or over them (a fill patch that hides the balloon outline where the tail joins). */
class STricityComicTails : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(STricityComicTails)
		: _Viewer(nullptr)
		, _Panel(0)
		, _Over(false)
	{}
		SLATE_ARGUMENT(const STricityComicViewer*, Viewer)
		SLATE_ARGUMENT(int32, Panel)
		SLATE_ARGUMENT(bool, Over)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs)
	{
		Viewer = InArgs._Viewer;
		Panel = InArgs._Panel;
		bOver = InArgs._Over;
		SetVisibility(EVisibility::HitTestInvisible);
	}

	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override
	{
		if (Viewer)
		{
			Viewer->PaintTails(Panel, bOver, AllottedGeometry, OutDrawElements, LayerId, InWidgetStyle);
		}
		return LayerId;
	}

private:
	const STricityComicViewer* Viewer = nullptr;
	int32 Panel = 0;
	bool bOver = false;
};

// ------------------------------------------------------------------------------------------------ setup

void STricityComicViewer::Construct(const FArguments& InArgs)
{
	using namespace TricityComicStyle;
	Book = InArgs._Book;
	OnClosed = InArgs._OnClosed;
	bPageMode = InArgs._StartInPageMode;
	Images = MakeUnique<FTricityComicImages>();
	check(Book.IsValid() && Book->Pages.Num() > 0);

	PanelFirstBeat.SetNum(Book->Pages.Num());
	for (int32 PageIndex = 0; PageIndex < Book->Pages.Num(); ++PageIndex)
	{
		const FTricityComicPage& Page = Book->Pages[PageIndex];
		for (int32 PanelIndex = 0; PanelIndex < Page.Panels.Num(); ++PanelIndex)
		{
			PanelFirstBeat[PageIndex].Add(Beats.Num());
			const FTricityComicPanel& Panel = Page.Panels[PanelIndex];
			if (Panel.Texts.Num() == 0)
			{
				Beats.Add({ PageIndex, PanelIndex, INDEX_NONE });
			}
			for (int32 TextIndex = 0; TextIndex < Panel.Texts.Num(); ++TextIndex)
			{
				Beats.Add({ PageIndex, PanelIndex, TextIndex });
			}
			if (!Panel.ImagePath.IsEmpty())
			{
				Images->Load(Panel.ImagePath);
			}
		}
	}

	const FSlateBrush* White = FCoreStyle::Get().GetBrush("WhiteBrush");
	const FVector2D PageSize = Book->PageSize;
	ChildSlot
	[
		SNew(SBorder)
		.BorderImage(FCoreStyle::Get().GetBrush("NoBorder"))
		.Padding(0.f)
		.ColorAndOpacity_Lambda([this]() { return FLinearColor(1.f, 1.f, 1.f, ViewFade); })
		[
			SNew(SOverlay)
			+ SOverlay::Slot()
			[
				SNew(SImage).Image(White).ColorAndOpacity(FLinearColor(0.010f, 0.010f, 0.013f, 0.97f))
			]
			+ SOverlay::Slot().Padding(FMargin(36.f, 54.f, 36.f, 64.f))
			[
				SNew(SScaleBox)
				.Stretch(EStretch::ScaleToFit)
				[
					SNew(SBox)
					.WidthOverride(PageSize.X)
					.HeightOverride(PageSize.Y)
					.Clipping(EWidgetClipping::ClipToBounds)
					[
						SAssignNew(PageHost, SBox)
						.WidthOverride(PageSize.X)
						.HeightOverride(PageSize.Y)
						.RenderTransformPivot(FVector2D::ZeroVector)
						.RenderTransform_Lambda([this]() { return GetPageTransform(); })
					]
				]
			]
			+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(FMargin(40.f, 18.f))
			[
				SNew(STextBlock)
				.Text(Book->Title)
				.Font(FCoreStyle::GetDefaultFontStyle("Bold", 14))
				.ColorAndOpacity(Muted())
			]
			+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(FMargin(40.f, 18.f))
			[
				SNew(STextBlock)
				.Text_Lambda([this]() { return GetPageCounterText(); })
				.Font(FCoreStyle::GetDefaultFontStyle("Regular", 13))
				.ColorAndOpacity(Muted())
			]
			+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(FMargin(0.f, 0.f, 0.f, 22.f))
			[
				SNew(STextBlock)
				.Text_Lambda([this]() { return GetHintText(); })
				.Font(FCoreStyle::GetDefaultFontStyle("Regular", 13))
				.ColorAndOpacity(Muted())
			]
			+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(FMargin(0.f, 0.f, 40.f, 28.f))
			[
				SNew(SBox)
				.WidthOverride(SkipBarWidth)
				.HeightOverride(4.f)
				.Visibility_Lambda([this]() { return SkipProgress > 0.01f ? EVisibility::HitTestInvisible : EVisibility::Hidden; })
				[
					SNew(SOverlay)
					+ SOverlay::Slot()
					[
						SNew(SImage).Image(White).ColorAndOpacity(FLinearColor(1.f, 1.f, 1.f, 0.15f))
					]
					+ SOverlay::Slot().HAlign(HAlign_Left)
					[
						SNew(SBox)
						.WidthOverride_Lambda([this]() { return FOptionalSize(SkipBarWidth * FMath::Clamp(SkipProgress, 0.f, 1.f)); })
						[
							SNew(SImage).Image(White).ColorAndOpacity(Gold())
						]
					]
				]
			]
		]
	];
	// input arrives through the comic subsystem's input processor, never through hit tests
	SetVisibility(EVisibility::HitTestInvisible);
	GoToBeat(0, false);
	ShowPage(0);
}

STricityComicViewer::~STricityComicViewer() = default;

// ------------------------------------------------------------------------------------------------ beats

const FTricityComicText* STricityComicViewer::CurrentText() const
{
	const FBeat& Beat = CurrentBeat();
	return Beat.Text == INDEX_NONE ? nullptr : &Book->Pages[Beat.Page].Panels[Beat.Panel].Texts[Beat.Text];
}

int32 STricityComicViewer::BeatOf(int32 Page, int32 Panel, int32 Text) const
{
	return PanelFirstBeat[Page][Panel] + FMath::Max(0, Text);
}

void STricityComicViewer::GoToBeat(int32 NewIndex, bool bComplete)
{
	BeatIndex = FMath::Clamp(NewIndex, 0, Beats.Num() - 1);
	BeatAge = 0.f;
	CompleteAge = 0.f;
	TypedChars = 0;
	bBeatComplete = false;
	const FTricityComicText* Text = CurrentText();
	if (bComplete || !Text || !Text->IsTyped())
	{
		bBeatComplete = true;
		TypedChars = Text ? Text->Text.ToString().Len() : 0;
		BeatAge = bComplete ? 10.f : 0.f;
	}
	const int32 PanelKey = CurrentBeat().Page * 1000 + CurrentBeat().Panel;
	if (PanelKey != LastPanelKey)
	{
		LastPanelKey = PanelKey;
		PanelAge = 0.f;
	}
}

float STricityComicViewer::ReadingSeconds() const
{
	const FTricityComicText* Text = CurrentText();
	if (!Text)
	{
		return Book->Pages[CurrentBeat().Page].Panels[CurrentBeat().Panel].HoldSeconds;
	}
	TArray<FString> Words;
	Text->Text.ToString().ParseIntoArrayWS(Words);
	return FMath::Max(1.6f, 0.9f + 0.3f * Words.Num());
}

void STricityComicViewer::UpdateTyping()
{
	const FTricityComicText* Text = CurrentText();
	if (bBeatComplete || !Text)
	{
		return;
	}
	const FString& Full = Text->Text.ToString();
	const int32 Reached = FMath::FloorToInt(BeatAge * TricityComicStyle::CharsPerSecond);
	if (Reached >= Full.Len())
	{
		TypedChars = Full.Len();
		bBeatComplete = true;
		return;
	}
	// whole words only: greedy wrapping of a prefix that ends on a word boundary matches the full text's wrapping,
	// so the balloon never re-flows while it types
	int32 Boundary = Reached;
	while (Boundary > 0 && !FChar::IsWhitespace(Full[Boundary]))
	{
		--Boundary;
	}
	TypedChars = Boundary;
}

void STricityComicViewer::Next()
{
	if (bClosing || ShownPage != CurrentBeat().Page)
	{
		return;
	}
	if (!bBeatComplete)
	{
		GoToBeat(BeatIndex, true);
		return;
	}
	if (BeatIndex + 1 >= Beats.Num())
	{
		Close(false);
		return;
	}
	GoToBeat(BeatIndex + 1, false);
}

void STricityComicViewer::Back()
{
	if (bClosing || BeatIndex == 0)
	{
		return;
	}
	GoToBeat(BeatIndex - 1, true);
}

void STricityComicViewer::ToggleReadingMode()
{
	bPageMode = !bPageMode;
}

void STricityComicViewer::ToggleAutoplay()
{
	bAutoplay = !bAutoplay;
	CompleteAge = 0.f;
}

void STricityComicViewer::SetSkipHeld(bool bHeld)
{
	bSkipHeld = bHeld && !bClosing;
}

void STricityComicViewer::Close(bool bInSkipped)
{
	if (!bClosing)
	{
		bClosing = true;
		bSkipped = bInSkipped;
		bSkipHeld = false;
	}
}

void STricityComicViewer::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	using namespace TricityComicStyle;
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	const float Dt = FMath::Min(InDeltaTime, 0.1f);

	if (bClosing)
	{
		ViewFade = FMath::Max(0.f, ViewFade - Dt / ViewFadeSeconds);
		if (ViewFade <= 0.f && !bClosedFired)
		{
			bClosedFired = true;
			OnClosed.ExecuteIfBound(bSkipped);
		}
		return;
	}
	ViewFade = FMath::Min(1.f, ViewFade + Dt / ViewFadeSeconds);

	SkipProgress = bSkipHeld ? SkipProgress + Dt / SkipHoldSeconds : FMath::Max(0.f, SkipProgress - 3.f * Dt);
	if (SkipProgress >= 1.f)
	{
		Close(true);
		return;
	}

	if (ShownPage != CurrentBeat().Page)
	{
		PageFade = FMath::Max(0.f, PageFade - Dt / PageFadeOutSeconds);
		if (PageFade <= 0.f)
		{
			ShowPage(CurrentBeat().Page);
		}
		return;
	}
	PageFade = FMath::Min(1.f, PageFade + Dt / PageFadeInSeconds);
	BeatAge += Dt;
	PanelAge += Dt;
	for (int32 PanelIndex = 0; PanelIndex < PanelFocus.Num(); ++PanelIndex)
	{
		PanelFocus[PanelIndex] = FMath::FInterpConstantTo(PanelFocus[PanelIndex], PanelIndex == CurrentBeat().Panel ? 1.f : 0.f, Dt, 4.f);
	}

	UpdateTyping();
	if (bBeatComplete)
	{
		CompleteAge += Dt;
		const FTricityComicText* Text = CurrentText();
		const bool bTextMovesOn = Text && Text->AutoAdvanceSeconds >= 0.f && CompleteAge >= Text->AutoAdvanceSeconds;
		if (bTextMovesOn || (bAutoplay && CompleteAge >= ReadingSeconds()))
		{
			Next();
		}
	}

	float TargetScale = 1.f;
	FVector2D TargetOffset = FVector2D::ZeroVector;
	ComputeZoomTarget(TargetScale, TargetOffset);
	if (bZoomSnap)
	{
		bZoomSnap = false;
		ZoomScale = TargetScale;
		ZoomOffset = TargetOffset;
	}
	else
	{
		const float Blend = 1.f - FMath::Exp(-6.f * Dt);
		ZoomScale = FMath::Lerp(ZoomScale, TargetScale, Blend);
		ZoomOffset = FMath::Lerp(ZoomOffset, TargetOffset, static_cast<double>(Blend));
	}
}

// ------------------------------------------------------------------------------------------------ page widgets

void STricityComicViewer::ShowPage(int32 PageIndex)
{
	using namespace TricityComicStyle;
	ShownPage = PageIndex;
	const FTricityComicPage& Page = Book->Pages[PageIndex];
	TextWidgets.Reset();
	TextWidgets.SetNum(Page.Panels.Num());
	PanelInnerSize.Reset();
	PanelFocus.Init(0.f, Page.Panels.Num());

	TSharedRef<SConstraintCanvas> Canvas = SNew(SConstraintCanvas);
	for (int32 PanelIndex = 0; PanelIndex < Page.Panels.Num(); ++PanelIndex)
	{
		const FTricityComicPanel& Panel = Page.Panels[PanelIndex];
		const FVector2D Position = Panel.Rect.Min * Book->PageSize;
		const FVector2D Size = Panel.Rect.GetSize() * Book->PageSize;
		PanelInnerSize.Add(FVector2D(FMath::Max(1.0, Size.X - 2.0 * FrameWidth), FMath::Max(1.0, Size.Y - 2.0 * FrameWidth)));
		Canvas->AddSlot()
			.Anchors(FAnchors(0.f, 0.f))
			.Offset(FMargin(Position.X, Position.Y, Size.X, Size.Y))
			.Alignment(FVector2D::ZeroVector)
			.ZOrder(static_cast<float>(PanelIndex))
			[
				BuildPanel(PanelIndex)
			];
	}
	const FSlateBrush* White = FCoreStyle::Get().GetBrush("WhiteBrush");
	PageHost->SetContent(
		SNew(SBorder)
		.BorderImage(FCoreStyle::Get().GetBrush("NoBorder"))
		.Padding(0.f)
		.ColorAndOpacity_Lambda([this]() { return FLinearColor(1.f, 1.f, 1.f, PageFade); })
		[
			SNew(SOverlay)
			+ SOverlay::Slot()
			[
				SNew(SImage).Image(White).ColorAndOpacity(Book->Paper)
			]
			+ SOverlay::Slot()
			[
				Canvas
			]
		]);
	bZoomSnap = true;
}

TSharedRef<SWidget> STricityComicViewer::BuildPanel(int32 PanelIndex)
{
	using namespace TricityComicStyle;
	const FTricityComicPanel& Panel = Book->Pages[ShownPage].Panels[PanelIndex];
	const FVector2D Inner = PanelInnerSize[PanelIndex];
	const FSlateBrush* White = FCoreStyle::Get().GetBrush("WhiteBrush");
	const FSlateBrush* Art = Panel.ImagePath.IsEmpty() ? nullptr : Images->Load(Panel.ImagePath);

	TSharedRef<SConstraintCanvas> TextCanvas = SNew(SConstraintCanvas);
	TextCanvas->AddSlot()
		.Anchors(FAnchors(0.f, 0.f, 1.f, 1.f))
		.Offset(FMargin(0.f))
		.ZOrder(0.f)
		[
			SNew(STricityComicTails).Viewer(this).Panel(PanelIndex).Over(false)
		];
	for (int32 TextIndex = 0; TextIndex < Panel.Texts.Num(); ++TextIndex)
	{
		const FTricityComicText& Text = Panel.Texts[TextIndex];
		const TSharedRef<SWidget> Widget = BuildText(PanelIndex, TextIndex, Inner);
		TextWidgets[PanelIndex].Add(Widget);
		if (Text.IsCentred())
		{
			TextCanvas->AddSlot()
				.Anchors(FAnchors(Text.At.X, Text.At.Y))
				.Offset(FMargin(0.f))
				.Alignment(FVector2D(0.5f, 0.5f))
				.AutoSize(true)
				.ZOrder(1.f + TextIndex)
				[
					Widget
				];
		}
		else
		{
			TextCanvas->AddSlot()
				.Anchors(FAnchors(0.f, 0.f))
				.Offset(FMargin(Text.At.X * Inner.X, Text.At.Y * Inner.Y, 0.f, 0.f))
				.Alignment(FVector2D::ZeroVector)
				.AutoSize(true)
				.ZOrder(1.f + TextIndex)
				[
					Widget
				];
		}
	}
	TextCanvas->AddSlot()
		.Anchors(FAnchors(0.f, 0.f, 1.f, 1.f))
		.Offset(FMargin(0.f))
		.ZOrder(1000.f)
		[
			SNew(STricityComicTails).Viewer(this).Panel(PanelIndex).Over(true)
		];

	TSharedRef<SWidget> ArtWidget = SNullWidget::NullWidget;
	if (Art)
	{
		ArtWidget = SNew(SScaleBox)
			.Stretch(EStretch::ScaleToFill)
			.Clipping(EWidgetClipping::ClipToBounds)
			[
				SNew(SImage).Image(Art)
			];
	}
	return SNew(SBorder)
		.BorderImage(FCoreStyle::Get().GetBrush("NoBorder"))
		.Padding(0.f)
		.Visibility_Lambda([this, PanelIndex]() { return IsPanelShown(PanelIndex) ? EVisibility::HitTestInvisible : EVisibility::Hidden; })
		.ColorAndOpacity_Lambda([this, PanelIndex]() { return GetPanelTint(PanelIndex); })
		[
			SNew(SBorder)
			.BorderImage(White)
			.BorderBackgroundColor(FLinearColor::Black)
			.Padding(FrameWidth)
			[
				SNew(SOverlay)
				+ SOverlay::Slot()
				[
					SNew(SImage).Image(White).ColorAndOpacity(Panel.Fill)
				]
				+ SOverlay::Slot()
				[
					ArtWidget
				]
				+ SOverlay::Slot()
				[
					TextCanvas
				]
			]
		];
}

TSharedRef<SWidget> STricityComicViewer::BuildText(int32 PanelIndex, int32 TextIndex, const FVector2D& InnerSize)
{
	using namespace TricityComicStyle;
	const FTricityComicText& Text = Book->Pages[ShownPage].Panels[PanelIndex].Texts[TextIndex];
	const FTextStyle& Style = Get(Text.Kind);
	const float FontSize = Text.FontSize > 0.f ? Text.FontSize : Style.FontSize;
	FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle(Style.Typeface, FontSize);

	TSharedPtr<SWidget> Content;
	if (!Style.bHasBox)
	{
		const bool bSfx = Text.Kind == ETricityComicTextKind::Sfx;
		if (bSfx)
		{
			Font.OutlineSettings.OutlineSize = FMath::Max(2, FMath::RoundToInt(FontSize / 14.f));
			Font.OutlineSettings.OutlineColor = FLinearColor::Black;
		}
		Content = SNew(STextBlock)
			.Text(Text.Text)
			.Font(Font)
			.Justification(ETextJustify::Center)
			.ColorAndOpacity(Text.Color.A > 0.f ? Text.Color : Style.TextColor)
			.ShadowOffset(bSfx ? FVector2D(3.f, 4.f) : FVector2D(0.f, 2.f))
			.ShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, bSfx ? 0.55f : 0.8f));
	}
	else
	{
		const float BoxWidth = Text.Width * InnerSize.X;
		const float WrapWidth = FMath::Max(40.f, BoxWidth - Style.Padding.Left - Style.Padding.Right);
		TSharedRef<SVerticalBox> Inner = SNew(SVerticalBox);
		const bool bLabelled = !Text.Speaker.IsEmpty() && Text.Kind != ETricityComicTextKind::Caption && Text.Kind != ETricityComicTextKind::Sign;
		if (bLabelled)
		{
			Inner->AddSlot()
				.AutoHeight()
				.HAlign(Style.Justify == ETextJustify::Left ? HAlign_Left : HAlign_Center)
				.Padding(FMargin(0.f, 0.f, 0.f, 2.f))
				[
					SNew(STextBlock)
					.Text(FText::FromString(Text.Speaker.ToUpper()))
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", FMath::RoundToFloat(FontSize * 0.6f)))
					.ColorAndOpacity(SpeakerColor(Text.Speaker))
				];
		}
		Inner->AddSlot()
			.AutoHeight()
			[
				SNew(SOverlay)
				// the full text, hidden, sizes the balloon so it never grows while the words appear
				+ SOverlay::Slot()
				[
					SNew(STextBlock)
					.Text(Text.Text)
					.Font(Font)
					.WrapTextAt(WrapWidth)
					.Justification(Style.Justify)
					.Visibility(EVisibility::Hidden)
				]
				+ SOverlay::Slot()
				[
					SNew(STextBlock)
					.Text_Lambda([this, PanelIndex, TextIndex]() { return GetVisibleText(PanelIndex, TextIndex); })
					.Font(Font)
					.WrapTextAt(WrapWidth)
					.Justification(Style.Justify)
					.ColorAndOpacity(Style.TextColor)
				]
			];
		const FLinearColor Board = Text.Kind == ETricityComicTextKind::Sign ? (Text.Color.A > 0.f ? Text.Color : Hex(0x17502A)) : FLinearColor::White;
		Content = SNew(SBox)
			.MaxDesiredWidth(BoxWidth)
			[
				SNew(SBorder)
				.BorderImage(&Style.Box)
				.BorderBackgroundColor(Board)
				.Padding(Style.Padding)
				[
					Inner
				]
			];
	}

	return SNew(SBorder)
		.BorderImage(FCoreStyle::Get().GetBrush("NoBorder"))
		.Padding(0.f)
		.Visibility_Lambda([this, PanelIndex, TextIndex]() { return IsTextShown(PanelIndex, TextIndex) ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
		.ColorAndOpacity_Lambda([this, PanelIndex, TextIndex]() { return FLinearColor(1.f, 1.f, 1.f, GetTextAlpha(PanelIndex, TextIndex)); })
		.RenderTransformPivot(FVector2D(0.5f, 0.5f))
		.RenderTransform_Lambda([this, PanelIndex, TextIndex]() { return GetTextTransform(PanelIndex, TextIndex); })
		[
			Content.ToSharedRef()
		];
}

// ------------------------------------------------------------------------------------------------ attributes

bool STricityComicViewer::IsPanelShown(int32 PanelIndex) const
{
	if (ShownPage != CurrentBeat().Page)
	{
		return true;   // fading out the page that was being read
	}
	return bPageMode || PanelIndex <= CurrentBeat().Panel;
}

FLinearColor STricityComicViewer::GetPanelTint(int32 PanelIndex) const
{
	using namespace TricityComicStyle;
	float Alpha = 1.f;
	if (ShownPage == CurrentBeat().Page && PanelIndex == CurrentBeat().Panel)
	{
		Alpha = FMath::Clamp(PanelAge / PanelRevealSeconds, 0.f, 1.f);
	}
	const float Focus = PanelFocus.IsValidIndex(PanelIndex) ? PanelFocus[PanelIndex] : 1.f;
	const float Brightness = bPageMode ? 1.f : FMath::Lerp(GuidedDim, 1.f, Focus);
	return FLinearColor(Brightness, Brightness, Brightness, Alpha);
}

bool STricityComicViewer::IsTextShown(int32 PanelIndex, int32 TextIndex) const
{
	return BeatOf(ShownPage, PanelIndex, TextIndex) <= BeatIndex;
}

float STricityComicViewer::GetTextAlpha(int32 PanelIndex, int32 TextIndex) const
{
	if (BeatOf(ShownPage, PanelIndex, TextIndex) != BeatIndex)
	{
		return 1.f;
	}
	return FMath::Clamp(BeatAge / TricityComicStyle::TextPopSeconds, 0.f, 1.f);
}

TOptional<FSlateRenderTransform> STricityComicViewer::GetTextTransform(int32 PanelIndex, int32 TextIndex) const
{
	const FTricityComicText& Text = Book->Pages[ShownPage].Panels[PanelIndex].Texts[TextIndex];
	float Scale = 1.f;
	if (BeatOf(ShownPage, PanelIndex, TextIndex) == BeatIndex)
	{
		const float T = FMath::Clamp(BeatAge / TricityComicStyle::TextPopSeconds, 0.f, 1.f);
		Scale = Text.Kind == ETricityComicTextKind::Sfx ? FMath::Lerp(1.5f, 1.f, TricityComicStyle::EaseOutBack(T)) : FMath::Lerp(0.88f, 1.f, TricityComicStyle::EaseOutBack(T));
	}
	if (FMath::IsNearlyZero(Text.RotationDegrees) && FMath::IsNearlyEqual(Scale, 1.f))
	{
		return TOptional<FSlateRenderTransform>();
	}
	const FQuat2f Rotation(FMath::DegreesToRadians(Text.RotationDegrees));
	return FSlateRenderTransform(Concatenate(FScale2f(Scale), Rotation));
}

FText STricityComicViewer::GetVisibleText(int32 PanelIndex, int32 TextIndex) const
{
	const FTricityComicText& Text = Book->Pages[ShownPage].Panels[PanelIndex].Texts[TextIndex];
	const int32 Beat = BeatOf(ShownPage, PanelIndex, TextIndex);
	if (Beat < BeatIndex || (Beat == BeatIndex && bBeatComplete))
	{
		return Text.Text;
	}
	if (Beat > BeatIndex)
	{
		return FText::GetEmpty();
	}
	return FText::FromString(Text.Text.ToString().Left(TypedChars));
}

TOptional<FSlateRenderTransform> STricityComicViewer::GetPageTransform() const
{
	return FSlateRenderTransform(ZoomScale, FVector2f(static_cast<float>(ZoomOffset.X), static_cast<float>(ZoomOffset.Y)));
}

void STricityComicViewer::ComputeZoomTarget(float& OutScale, FVector2D& OutOffset) const
{
	OutScale = 1.f;
	OutOffset = FVector2D::ZeroVector;
	if (bPageMode || ShownPage != CurrentBeat().Page)
	{
		return;
	}
	const FVector2D PageSize = Book->PageSize;
	const FBox2D& Rect = Book->Pages[ShownPage].Panels[CurrentBeat().Panel].Rect;
	const FVector2D Size = Rect.GetSize() * PageSize;
	const FVector2D Centre = Rect.GetCenter() * PageSize;
	OutScale = FMath::Clamp(0.94f * static_cast<float>(FMath::Min(PageSize.X / Size.X, PageSize.Y / Size.Y)), 1.f, TricityComicStyle::MaxZoom);
	OutOffset = PageSize * 0.5 - Centre * OutScale;
	// keep the page covering the view
	OutOffset.X = FMath::Clamp(OutOffset.X, PageSize.X * (1.0 - OutScale), 0.0);
	OutOffset.Y = FMath::Clamp(OutOffset.Y, PageSize.Y * (1.0 - OutScale), 0.0);
}

FText STricityComicViewer::GetHintText() const
{
	const FText Mode = bPageMode ? LOCTEXT("ModePanel", "Panel by panel") : LOCTEXT("ModePage", "Full page");
	const FText Auto = bAutoplay ? LOCTEXT("AutoOn", "Auto: on") : LOCTEXT("AutoOff", "Auto: off");
	if (bUsingGamepad)
	{
		return FText::Format(LOCTEXT("HintsPad", "A  Next      LB  Back      Y  {0}      X  {1}      Hold B  Skip"), Mode, Auto);
	}
	return FText::Format(LOCTEXT("HintsKeys", "Space / Click  Next      Backspace  Back      F  {0}      X  {1}      Hold Esc  Skip"), Mode, Auto);
}

FText STricityComicViewer::GetPageCounterText() const
{
	return FText::Format(LOCTEXT("PageCounter", "Page {0} / {1}"), FText::AsNumber(CurrentBeat().Page + 1), FText::AsNumber(Book->Pages.Num()));
}

// ------------------------------------------------------------------------------------------------ tails

void STricityComicViewer::PaintTails(int32 PanelIndex, bool bOverBalloons, const FGeometry& Geometry, FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& WidgetStyle) const
{
	using namespace TricityComicStyle;
	if (!TextWidgets.IsValidIndex(PanelIndex) || !Book->Pages.IsValidIndex(ShownPage))
	{
		return;
	}
	const FTricityComicPanel& Panel = Book->Pages[ShownPage].Panels[PanelIndex];
	const FVector2D Inner = PanelInnerSize[PanelIndex];
	const FLinearColor Tint = WidgetStyle.GetColorAndOpacityTint();
	const FPaintGeometry PaintGeometry = Geometry.ToPaintGeometry();

	for (int32 TextIndex = 0; TextIndex < Panel.Texts.Num() && TextIndex < TextWidgets[PanelIndex].Num(); ++TextIndex)
	{
		const FTricityComicText& Text = Panel.Texts[TextIndex];
		const TSharedPtr<SWidget>& Widget = TextWidgets[PanelIndex][TextIndex];
		if (!Text.bHasTail || !Widget.IsValid() || !IsTextShown(PanelIndex, TextIndex))
		{
			continue;
		}
		const FVector2D BoxSize = Widget->GetDesiredSize();
		if (BoxSize.X < 1.0 || BoxSize.Y < 1.0)
		{
			continue;
		}
		const FTextStyle& Style = Get(Text.Kind);
		const float Alpha = GetTextAlpha(PanelIndex, TextIndex);
		const FBox2D Box(Text.At * Inner, Text.At * Inner + BoxSize);
		const FVector2D Tip = Text.Tail * Inner;
		if (Box.IsInside(Tip))
		{
			continue;
		}

		// base of the tail on the side of the box that faces the tip
		FVector2D Normal;
		FVector2D Along;
		FVector2D BaseCentre;
		const double Corner = 18.0;
		if (Tip.Y > Box.Max.Y || Tip.Y < Box.Min.Y)
		{
			const bool bBelow = Tip.Y > Box.Max.Y;
			Normal = FVector2D(0.0, bBelow ? 1.0 : -1.0);
			Along = FVector2D(1.0, 0.0);
			const double MinX = Box.Min.X + Corner, MaxX = FMath::Max(MinX, Box.Max.X - Corner);
			BaseCentre = FVector2D(FMath::Clamp(FMath::Lerp(Box.GetCenter().X, Tip.X, 0.4), MinX, MaxX), bBelow ? Box.Max.Y : Box.Min.Y);
		}
		else
		{
			const bool bRight = Tip.X > Box.Max.X;
			Normal = FVector2D(bRight ? 1.0 : -1.0, 0.0);
			Along = FVector2D(0.0, 1.0);
			const double MinY = Box.Min.Y + Corner, MaxY = FMath::Max(MinY, Box.Max.Y - Corner);
			BaseCentre = FVector2D(bRight ? Box.Max.X : Box.Min.X, FMath::Clamp(FMath::Lerp(Box.GetCenter().Y, Tip.Y, 0.4), MinY, MaxY));
		}

		if (Text.Kind == ETricityComicTextKind::Thought)
		{
			if (bOverBalloons)
			{
				continue;
			}
			const FVector2D Start = BaseCentre + Normal * 6.0;
			const double Unit = Style.FontSize / 20.0;
			static const double Steps[][2] = { { 0.18, 17.0 }, { 0.52, 12.0 }, { 0.86, 8.0 } };
			for (const auto& Step : Steps)
			{
				const FVector2D Centre = FMath::Lerp(Start, Tip, Step[0]);
				const double Diameter = Step[1] * Unit;
				FSlateDrawElement::MakeBox(OutDrawElements, LayerId,
					Geometry.ToPaintGeometry(FVector2f(Diameter, Diameter), FSlateLayoutTransform(FVector2f(Centre - FVector2D(Diameter * 0.5)))),
					&BubbleBrush(), ESlateDrawEffect::None, Tint * FLinearColor(1.f, 1.f, 1.f, Alpha));
			}
			continue;
		}

		const double HalfWidth = FMath::Clamp(BoxSize.X * 0.07, 9.0, 18.0);
		const FLinearColor Fill = Style.TailFill * Tint * FLinearColor(1.f, 1.f, 1.f, Alpha);
		if (!bOverBalloons)
		{
			const FVector2D Inset = BaseCentre - Normal * 3.0;
			const int32 Strokes = FMath::CeilToInt(2.0 * HalfWidth / 1.2);
			for (int32 Stroke = 0; Stroke <= Strokes; ++Stroke)
			{
				const FVector2D Base = Inset + Along * FMath::Lerp(-HalfWidth, HalfWidth, static_cast<double>(Stroke) / Strokes);
				FSlateDrawElement::MakeLines(OutDrawElements, LayerId, PaintGeometry, TArray<FVector2f>{ FVector2f(Base), FVector2f(Tip) },
					ESlateDrawEffect::None, Fill, true, 2.f);
			}
			const FLinearColor Outline = Style.TailOutline * Tint * FLinearColor(1.f, 1.f, 1.f, Alpha);
			for (int32 Side = -1; Side <= 1; Side += 2)
			{
				const FVector2D Base = Inset + Along * (Side * HalfWidth);
				FSlateDrawElement::MakeLines(OutDrawElements, LayerId, PaintGeometry, TArray<FVector2f>{ FVector2f(Base), FVector2f(Tip) },
					ESlateDrawEffect::None, Outline, true, Style.TailOutlineWidth);
			}
		}
		else
		{
			// cover the balloon's outline between the tail's two edges
			const double PatchHalf = HalfWidth - Style.TailOutlineWidth;
			const FVector2D From = BaseCentre - Normal * (Style.Box.OutlineSettings.Width + 2.0);
			const FVector2D To = BaseCentre + Normal * (Style.Box.OutlineSettings.Width + 3.0);
			const int32 Strokes = FMath::Max(2, FMath::CeilToInt(2.0 * PatchHalf / 1.2));
			for (int32 Stroke = 0; Stroke <= Strokes; ++Stroke)
			{
				const FVector2D Offset = Along * FMath::Lerp(-PatchHalf, PatchHalf, static_cast<double>(Stroke) / Strokes);
				FSlateDrawElement::MakeLines(OutDrawElements, LayerId, PaintGeometry, TArray<FVector2f>{ FVector2f(From + Offset), FVector2f(To + Offset) },
					ESlateDrawEffect::None, Fill, true, 2.f);
			}
		}
	}
}

#undef LOCTEXT_NAMESPACE
