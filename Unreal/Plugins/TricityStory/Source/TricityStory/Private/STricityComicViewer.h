// Full-screen comic reader.
//
// Guided mode (default) zooms to the panel being read and dims the others; page mode shows the whole page. Every
// text is one beat: speech is revealed word by word, the first press completes it, the next press moves on. Autoplay
// moves on after a reading pause. Holding skip for a second closes the comic.

#pragma once

#include "CoreMinimal.h"
#include "Rendering/SlateRenderTransform.h"
#include "TricityComicTypes.h"
#include "Widgets/SCompoundWidget.h"

class FTricityComicImages;
class SBox;
class STricityComicTails;

DECLARE_DELEGATE_OneParam(FTricityComicClosed, bool /*bSkipped*/);

class STricityComicViewer : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(STricityComicViewer)
		: _StartInPageMode(false)
	{}
		SLATE_ARGUMENT(TSharedPtr<const FTricityComicBook>, Book)
		SLATE_ARGUMENT(bool, StartInPageMode)
		SLATE_EVENT(FTricityComicClosed, OnClosed)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual ~STricityComicViewer() override;
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;

	void Next();
	void Back();
	void ToggleReadingMode();
	void ToggleAutoplay();
	void SetSkipHeld(bool bHeld);
	void SetUsingGamepad(bool bGamepad) { bUsingGamepad = bGamepad; }
	/** Starts the fade out; OnClosed fires when it ends. */
	void Close(bool bSkipped);
	bool IsClosing() const { return bClosing; }
	int32 GetBeatIndex() const { return BeatIndex; }
	int32 GetBeatCount() const { return Beats.Num(); }

private:
	friend class STricityComicTails;

	struct FBeat
	{
		int32 Page = 0;
		int32 Panel = 0;
		/** INDEX_NONE for a panel without text. */
		int32 Text = INDEX_NONE;
	};

	void GoToBeat(int32 NewIndex, bool bComplete);
	const FBeat& CurrentBeat() const { return Beats[BeatIndex]; }
	const FTricityComicText* CurrentText() const;
	int32 BeatOf(int32 Page, int32 Panel, int32 Text) const;
	float ReadingSeconds() const;
	void UpdateTyping();

	void ShowPage(int32 PageIndex);
	TSharedRef<SWidget> BuildPanel(int32 PanelIndex);
	TSharedRef<SWidget> BuildText(int32 PanelIndex, int32 TextIndex, const FVector2D& InnerSize);

	// Attribute getters for the shown page
	bool IsPanelShown(int32 PanelIndex) const;
	FLinearColor GetPanelTint(int32 PanelIndex) const;
	bool IsTextShown(int32 PanelIndex, int32 TextIndex) const;
	float GetTextAlpha(int32 PanelIndex, int32 TextIndex) const;
	TOptional<FSlateRenderTransform> GetTextTransform(int32 PanelIndex, int32 TextIndex) const;
	FText GetVisibleText(int32 PanelIndex, int32 TextIndex) const;
	TOptional<FSlateRenderTransform> GetPageTransform() const;
	void ComputeZoomTarget(float& OutScale, FVector2D& OutOffset) const;
	FText GetHintText() const;
	FText GetPageCounterText() const;

	void PaintTails(int32 PanelIndex, bool bOverBalloons, const FGeometry& Geometry, FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& Style) const;

	TSharedPtr<const FTricityComicBook> Book;
	TUniquePtr<FTricityComicImages> Images;
	FTricityComicClosed OnClosed;
	TArray<FBeat> Beats;
	/** First beat of each panel, per page. */
	TArray<TArray<int32>> PanelFirstBeat;

	TSharedPtr<SBox> PageHost;
	int32 ShownPage = INDEX_NONE;
	/** Panel size inside the frame, design pixels, for the shown page. */
	TArray<FVector2D> PanelInnerSize;
	TArray<TArray<TSharedPtr<SWidget>>> TextWidgets;
	TArray<float> PanelFocus;

	int32 BeatIndex = 0;
	float BeatAge = 0.f;
	float CompleteAge = 0.f;
	bool bBeatComplete = false;
	int32 TypedChars = 0;
	float PanelAge = 0.f;
	int32 LastPanelKey = INDEX_NONE;

	float PageFade = 0.f;
	float ViewFade = 0.f;
	float ZoomScale = 1.f;
	FVector2D ZoomOffset = FVector2D::ZeroVector;
	bool bZoomSnap = true;

	bool bPageMode = false;
	bool bAutoplay = false;
	bool bUsingGamepad = false;
	bool bSkipHeld = false;
	float SkipProgress = 0.f;
	bool bClosing = false;
	bool bSkipped = false;
	bool bClosedFired = false;
};
