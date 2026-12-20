// Comic books for story beats, read from Content/Tricity_UT/Data/Story/Comics/<id>/comic.json.
//
// A book is pages of panels laid out on a fixed design page (1600 x 900 by default). Each panel has an image cropped
// to its rect and a list of texts in reading order; every text is one beat of the reader. Positions are panel units
// (0..1 from the panel's top-left), so the art and the balloons scale together.
//
// {
//   "schema": 1, "id": "prologue", "title": "...", "page_size": [1600, 900], "paper": "#F2EADB",
//   "pages": [ { "panels": [ {
//     "image": "p1_rooftop.png", "rect": [x, y, w, h], "fill": "#101114", "hold": 2.0,
//     "texts": [
//       { "kind": "caption", "text": "...", "at": [0.03, 0.05], "width": 0.45 },
//       { "kind": "speech", "speaker": "You", "text": "...", "at": [0.55, 0.08], "width": 0.4, "tail": [0.42, 0.7] },
//       { "kind": "sfx", "text": "TRRING!", "at": [0.8, 0.3], "size": 54, "rotation": -8, "color": "#E53935" }
//     ] } ] } ]
// }
//
// Kinds: caption, speech, thought, shout, whisper, phone, sign, sfx, title. "at" is the box's top-left; for sfx and
// title it is the centre.

#pragma once

#include "CoreMinimal.h"

TRICITYSTORY_API DECLARE_LOG_CATEGORY_EXTERN(LogTricityStory, Log, All);

enum class ETricityComicTextKind : uint8
{
	Caption,
	Speech,
	Thought,
	Shout,
	Whisper,
	Phone,
	Sign,
	Sfx,
	Title
};

struct TRICITYSTORY_API FTricityComicText
{
	ETricityComicTextKind Kind = ETricityComicTextKind::Speech;
	FString Speaker;
	FText Text;
	FVector2D At = FVector2D(0.05, 0.05);
	/** Box width in panel units. Ignored by sfx and title, which size to their text. */
	float Width = 0.4f;
	bool bHasTail = false;
	FVector2D Tail = FVector2D::ZeroVector;
	/** Design pixels; 0 uses the kind's size. */
	float FontSize = 0.f;
	float RotationDegrees = 0.f;
	/** Sfx text or sign board colour; alpha 0 uses the kind's colour. */
	FLinearColor Color = FLinearColor::Transparent;
	/** Seconds after the text is complete before the reader moves on by itself; negative waits for the player. */
	float AutoAdvanceSeconds = -1.f;

	/** Revealed word by word. Sfx and titles appear at once. */
	bool IsTyped() const { return Kind != ETricityComicTextKind::Sfx && Kind != ETricityComicTextKind::Title; }
	bool IsCentred() const { return Kind == ETricityComicTextKind::Sfx || Kind == ETricityComicTextKind::Title; }
	bool CanHaveTail() const;
};

struct TRICITYSTORY_API FTricityComicPanel
{
	/** Absolute path; empty shows Fill only. */
	FString ImagePath;
	/** Page units: Min is the top-left corner, Max the bottom-right. */
	FBox2D Rect = FBox2D(FVector2D(0.0, 0.0), FVector2D(1.0, 1.0));
	FLinearColor Fill = FLinearColor(0.012f, 0.013f, 0.018f);
	TArray<FTricityComicText> Texts;
	/** Autoplay pause on a panel with no text. */
	float HoldSeconds = 2.0f;
};

struct TRICITYSTORY_API FTricityComicPage
{
	TArray<FTricityComicPanel> Panels;
};

struct TRICITYSTORY_API FTricityComicBook
{
	FName Id;
	FText Title;
	FVector2D PageSize = FVector2D(1600.0, 900.0);
	FLinearColor Paper = FLinearColor(0.88f, 0.83f, 0.73f);
	TArray<FTricityComicPage> Pages;
	FString SourceFile;

	int32 CountPanels() const;
	int32 CountTexts() const;
};

namespace TricityComics
{
	/** <Content>/Tricity_UT/Data/Story/Comics */
	TRICITYSTORY_API FString GetComicsDirectory();
	/**
	 * Parses a book. Image paths resolve against BaseDirectory. Problems collects everything worth fixing; problems
	 * starting with "warning:" (a missing image, an odd value) still load. Returns false when the book can't be shown.
	 */
	TRICITYSTORY_API bool ParseBook(const FString& JsonText, const FString& BaseDirectory, FTricityComicBook& OutBook, TArray<FString>& OutProblems);
	/** Comics/<id>/comic.json */
	TRICITYSTORY_API bool LoadBook(FName ComicId, FTricityComicBook& OutBook, TArray<FString>& OutProblems);
	TRICITYSTORY_API TArray<FName> ListBooks();
	TRICITYSTORY_API bool ParseHexColor(const FString& Hex, FLinearColor& OutColor);
	TRICITYSTORY_API bool ParseTextKind(const FString& Name, ETricityComicTextKind& OutKind);
}
