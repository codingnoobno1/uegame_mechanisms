#include "TricityNotice.h"

#include "TricitySaveTypes.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Text/STextBlock.h"

namespace TricityNoticePrivate
{
	/** Above the restore veil (950), below the start menu (1000). */
	constexpr int32 NoticeZOrder = 960;
	constexpr int32 MaxVisible = 3;
	constexpr float FadeSeconds = 0.25f;

	FLinearColor AccentFor(TricityNotice::EKind Kind)
	{
		switch (Kind)
		{
		case TricityNotice::EKind::Success: return FLinearColor(0.18f, 0.80f, 0.44f);
		case TricityNotice::EKind::Warning: return FLinearColor(0.95f, 0.61f, 0.07f);
		case TricityNotice::EKind::Story:   return FLinearColor(0.96f, 0.72f, 0.00f);
		default:                            return FLinearColor(0.29f, 0.62f, 0.66f);
		}
	}

	class SNoticeStack : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SNoticeStack) {}
		SLATE_END_ARGS()

		void Construct(const FArguments&)
		{
			SetVisibility(EVisibility::HitTestInvisible);
			ChildSlot
			.HAlign(HAlign_Center)
			.VAlign(VAlign_Top)
			.Padding(FMargin(0.f, 72.f, 0.f, 0.f))
			[
				SNew(SBox)
				.WidthOverride(560.f)
				[
					SAssignNew(List, SVerticalBox)
				]
			];
		}

		void Add(const FText& Title, const FText& Body, TricityNotice::EKind Kind, float Seconds)
		{
			while (Entries.Num() >= MaxVisible)
			{
				List->RemoveSlot(Entries[0]->Widget.ToSharedRef());
				Entries.RemoveAt(0);
			}
			TSharedRef<FEntry> Entry = MakeShared<FEntry>();
			Entry->Seconds = FMath::Max(1.f, Seconds);
			const TWeakPtr<FEntry> Weak = Entry;
			auto Alpha = [Weak]() { const TSharedPtr<FEntry> E = Weak.Pin(); return E ? E->Alpha : 0.f; };
			const FLinearColor Accent = AccentFor(Kind);
			Entry->Widget = SNew(SBorder)
				.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
				.BorderBackgroundColor_Lambda([Alpha]() { return FSlateColor(FLinearColor(0.045f, 0.055f, 0.07f, 0.92f * Alpha())); })
				.ColorAndOpacity_Lambda([Alpha]() { return FLinearColor(1.f, 1.f, 1.f, Alpha()); })
				.Padding(0.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth()
					[
						SNew(SBox).WidthOverride(5.f)
						[
							SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(Accent)
						]
					]
					+ SHorizontalBox::Slot().FillWidth(1.f).Padding(FMargin(16.f, 10.f, 16.f, 11.f))
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(STextBlock)
							.Text(Title)
							.Font(FCoreStyle::GetDefaultFontStyle("Bold", 15))
							.ColorAndOpacity(FLinearColor(0.95f, 0.93f, 0.88f))
							.AutoWrapText(true)
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 3.f, 0.f, 0.f))
						[
							SNew(STextBlock)
							.Text(Body)
							.Visibility(Body.IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible)
							.Font(FCoreStyle::GetDefaultFontStyle("Regular", 13))
							.ColorAndOpacity(FLinearColor(0.70f, 0.73f, 0.78f))
							.AutoWrapText(true)
						]
					]
				];
			List->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 8.f))[Entry->Widget.ToSharedRef()];
			Entries.Add(Entry);
		}

		void Clear()
		{
			List->ClearChildren();
			Entries.Reset();
		}

		virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override
		{
			SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
			const float Dt = FMath::Min(InDeltaTime, 0.1f);
			for (int32 Index = Entries.Num() - 1; Index >= 0; --Index)
			{
				FEntry& Entry = *Entries[Index];
				Entry.Age += Dt;
				const float In = Entry.Age / FadeSeconds;
				const float Out = (Entry.Seconds - Entry.Age) / FadeSeconds;
				Entry.Alpha = FMath::Clamp(FMath::Min(In, Out), 0.f, 1.f);
				if (Entry.Age >= Entry.Seconds)
				{
					List->RemoveSlot(Entry.Widget.ToSharedRef());
					Entries.RemoveAt(Index);
				}
			}
		}

	private:
		struct FEntry
		{
			TSharedPtr<SWidget> Widget;
			float Seconds = 3.5f;
			float Age = 0.f;
			float Alpha = 0.f;
		};

		TSharedPtr<SVerticalBox> List;
		TArray<TSharedRef<FEntry>> Entries;
	};

	/** The viewport owns the stack; this only finds it again. */
	TWeakPtr<SNoticeStack>& Host()
	{
		static TWeakPtr<SNoticeStack> Instance;
		return Instance;
	}

	TWeakObjectPtr<UGameViewportClient>& HostViewport()
	{
		static TWeakObjectPtr<UGameViewportClient> Viewport;
		return Viewport;
	}
}

void TricityNotice::Show(const FText& Title, const FText& Body, EKind Kind, float Seconds)
{
	using namespace TricityNoticePrivate;
	UE_LOG(LogTricitySave, Display, TEXT("[TricityNotice] %s%s%s"), *Title.ToString(), Body.IsEmpty() ? TEXT("") : TEXT(" - "), *Body.ToString());
	UGameViewportClient* Viewport = GEngine ? GEngine->GameViewport : nullptr;
	if (!Viewport || IsRunningDedicatedServer())
	{
		return;
	}
	TSharedPtr<SNoticeStack> Stack = Host().Pin();
	// map travel can drop viewport widgets; add a fresh stack when the old one lost its parent or the viewport changed
	if (!Stack.IsValid() || HostViewport().Get() != Viewport || !Stack->GetParentWidget().IsValid())
	{
		if (Stack.IsValid() && HostViewport().IsValid())
		{
			HostViewport()->RemoveViewportWidgetContent(Stack.ToSharedRef());
		}
		Stack = SNew(SNoticeStack);
		Host() = Stack;
		HostViewport() = Viewport;
		Viewport->AddViewportWidgetContent(Stack.ToSharedRef(), NoticeZOrder);
	}
	Stack->Add(Title, Body, Kind, Seconds);
}

void TricityNotice::ClearAll()
{
	if (const TSharedPtr<TricityNoticePrivate::SNoticeStack> Stack = TricityNoticePrivate::Host().Pin())
	{
		Stack->Clear();
	}
}
