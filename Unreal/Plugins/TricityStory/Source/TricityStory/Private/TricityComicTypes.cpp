#include "TricityComicTypes.h"

#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace TricityComicParse
{
	bool ReadNumbers(const FJsonObject& Object, const TCHAR* Field, int32 Count, double* Out)
	{
		const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
		if (!Object.TryGetArrayField(Field, Values) || Values->Num() != Count)
		{
			return false;
		}
		for (int32 Index = 0; Index < Count; ++Index)
		{
			if (!(*Values)[Index].IsValid() || !(*Values)[Index]->TryGetNumber(Out[Index]))
			{
				return false;
			}
		}
		return true;
	}

	bool ReadVector2(const FJsonObject& Object, const TCHAR* Field, FVector2D& Out)
	{
		double Values[2];
		if (!ReadNumbers(Object, Field, 2, Values))
		{
			return false;
		}
		Out = FVector2D(Values[0], Values[1]);
		return true;
	}

	bool InRange(const FVector2D& Value, double Min, double Max)
	{
		return Value.X >= Min && Value.X <= Max && Value.Y >= Min && Value.Y <= Max;
	}

	void ParseText(const FJsonObject& Object, const FString& Where, FTricityComicPanel& Panel, TArray<FString>& Problems, bool& bFatal)
	{
		FTricityComicText Text;
		FString KindName;
		if (!Object.TryGetStringField(TEXT("kind"), KindName) || !TricityComics::ParseTextKind(KindName, Text.Kind))
		{
			Problems.Add(FString::Printf(TEXT("%s: unknown kind \"%s\""), *Where, *KindName));
			bFatal = true;
			return;
		}
		FString Body;
		if (!Object.TryGetStringField(TEXT("text"), Body) || Body.TrimStartAndEnd().IsEmpty())
		{
			Problems.Add(FString::Printf(TEXT("%s: missing text"), *Where));
			bFatal = true;
			return;
		}
		Text.Text = FText::FromString(Body.Replace(TEXT("\\n"), TEXT("\n")));
		Object.TryGetStringField(TEXT("speaker"), Text.Speaker);

		if (!ReadVector2(Object, TEXT("at"), Text.At))
		{
			Problems.Add(FString::Printf(TEXT("%s: \"at\" must be [x, y]"), *Where));
			bFatal = true;
			return;
		}
		if (!InRange(Text.At, -0.1, 1.1))
		{
			Problems.Add(FString::Printf(TEXT("warning: %s: \"at\" (%.2f, %.2f) is outside the panel"), *Where, Text.At.X, Text.At.Y));
		}
		double Width = Text.Width;
		if (Object.TryGetNumberField(TEXT("width"), Width))
		{
			if (Width < 0.05 || Width > 1.0)
			{
				Problems.Add(FString::Printf(TEXT("warning: %s: width %.2f clamped to 0.05..1"), *Where, Width));
			}
			Text.Width = FMath::Clamp(static_cast<float>(Width), 0.05f, 1.f);
		}
		if (Object.HasField(TEXT("tail")))
		{
			if (!ReadVector2(Object, TEXT("tail"), Text.Tail))
			{
				Problems.Add(FString::Printf(TEXT("%s: \"tail\" must be [x, y]"), *Where));
				bFatal = true;
				return;
			}
			if (!Text.CanHaveTail())
			{
				Problems.Add(FString::Printf(TEXT("warning: %s: a %s has no tail"), *Where, *KindName));
			}
			Text.bHasTail = Text.CanHaveTail();
		}
		double Number = 0.0;
		if (Object.TryGetNumberField(TEXT("size"), Number))
		{
			Text.FontSize = FMath::Clamp(static_cast<float>(Number), 8.f, 160.f);
		}
		if (Object.TryGetNumberField(TEXT("rotation"), Number))
		{
			Text.RotationDegrees = FMath::Clamp(static_cast<float>(Number), -45.f, 45.f);
		}
		if (Object.TryGetNumberField(TEXT("auto"), Number))
		{
			Text.AutoAdvanceSeconds = FMath::Max(0.f, static_cast<float>(Number));
		}
		else if (Text.Kind == ETricityComicTextKind::Sfx)
		{
			Text.AutoAdvanceSeconds = 0.8f;
		}
		FString ColorName;
		if (Object.TryGetStringField(TEXT("color"), ColorName) && !TricityComics::ParseHexColor(ColorName, Text.Color))
		{
			Problems.Add(FString::Printf(TEXT("warning: %s: colour \"%s\" isn't #RRGGBB"), *Where, *ColorName));
		}
		Panel.Texts.Add(MoveTemp(Text));
	}

	void ParsePanel(const FJsonObject& Object, const FString& Where, const FString& BaseDirectory, FTricityComicPage& Page, TArray<FString>& Problems, bool& bFatal)
	{
		FTricityComicPanel Panel;
		double Rect[4];
		if (!ReadNumbers(Object, TEXT("rect"), 4, Rect))
		{
			Problems.Add(FString::Printf(TEXT("%s: \"rect\" must be [x, y, w, h]"), *Where));
			bFatal = true;
			return;
		}
		constexpr double Slack = 0.001;
		if (Rect[2] <= 0.0 || Rect[3] <= 0.0 || Rect[0] < -Slack || Rect[1] < -Slack || Rect[0] + Rect[2] > 1.0 + Slack || Rect[1] + Rect[3] > 1.0 + Slack)
		{
			Problems.Add(FString::Printf(TEXT("%s: rect [%.3f, %.3f, %.3f, %.3f] leaves the page"), *Where, Rect[0], Rect[1], Rect[2], Rect[3]));
			bFatal = true;
			return;
		}
		Panel.Rect = FBox2D(FVector2D(Rect[0], Rect[1]), FVector2D(Rect[0] + Rect[2], Rect[1] + Rect[3]));

		FString Image;
		if (Object.TryGetStringField(TEXT("image"), Image) && !Image.IsEmpty())
		{
			Panel.ImagePath = FPaths::ConvertRelativePathToFull(BaseDirectory / Image);
			if (!FPaths::FileExists(Panel.ImagePath))
			{
				Problems.Add(FString::Printf(TEXT("warning: %s: image %s is missing"), *Where, *Image));
				Panel.ImagePath.Reset();
			}
		}
		FString FillName;
		if (Object.TryGetStringField(TEXT("fill"), FillName) && !TricityComics::ParseHexColor(FillName, Panel.Fill))
		{
			Problems.Add(FString::Printf(TEXT("warning: %s: fill \"%s\" isn't #RRGGBB"), *Where, *FillName));
		}
		double Hold = Panel.HoldSeconds;
		if (Object.TryGetNumberField(TEXT("hold"), Hold))
		{
			Panel.HoldSeconds = FMath::Clamp(static_cast<float>(Hold), 0.f, 30.f);
		}

		const TArray<TSharedPtr<FJsonValue>>* Texts = nullptr;
		if (Object.TryGetArrayField(TEXT("texts"), Texts))
		{
			for (int32 Index = 0; Index < Texts->Num(); ++Index)
			{
				const FString TextWhere = FString::Printf(TEXT("%s.texts[%d]"), *Where, Index);
				const TSharedPtr<FJsonObject>* TextObject = nullptr;
				if (!(*Texts)[Index].IsValid() || !(*Texts)[Index]->TryGetObject(TextObject))
				{
					Problems.Add(FString::Printf(TEXT("%s: not an object"), *TextWhere));
					bFatal = true;
					continue;
				}
				ParseText(**TextObject, TextWhere, Panel, Problems, bFatal);
			}
		}
		Page.Panels.Add(MoveTemp(Panel));
	}
}

bool FTricityComicText::CanHaveTail() const
{
	switch (Kind)
	{
	case ETricityComicTextKind::Speech:
	case ETricityComicTextKind::Thought:
	case ETricityComicTextKind::Shout:
	case ETricityComicTextKind::Whisper:
	case ETricityComicTextKind::Phone:
		return true;
	default:
		return false;
	}
}

int32 FTricityComicBook::CountPanels() const
{
	int32 Count = 0;
	for (const FTricityComicPage& Page : Pages)
	{
		Count += Page.Panels.Num();
	}
	return Count;
}

int32 FTricityComicBook::CountTexts() const
{
	int32 Count = 0;
	for (const FTricityComicPage& Page : Pages)
	{
		for (const FTricityComicPanel& Panel : Page.Panels)
		{
			Count += Panel.Texts.Num();
		}
	}
	return Count;
}

FString TricityComics::GetComicsDirectory()
{
	return FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir() / TEXT("Tricity_UT/Data/Story/Comics"));
}

bool TricityComics::ParseHexColor(const FString& Hex, FLinearColor& OutColor)
{
	FString Digits = Hex.TrimStartAndEnd();
	Digits.RemoveFromStart(TEXT("#"));
	if (Digits.Len() != 6 && Digits.Len() != 8)
	{
		return false;
	}
	for (int32 Index = 0; Index < Digits.Len(); ++Index)
	{
		if (!FChar::IsHexDigit(Digits[Index]))
		{
			return false;
		}
	}
	OutColor = FLinearColor(FColor::FromHex(Digits));
	return true;
}

bool TricityComics::ParseTextKind(const FString& Name, ETricityComicTextKind& OutKind)
{
	struct FKindName
	{
		const TCHAR* Name;
		ETricityComicTextKind Kind;
	};
	static const FKindName Kinds[] =
	{
		{ TEXT("caption"), ETricityComicTextKind::Caption },
		{ TEXT("speech"),  ETricityComicTextKind::Speech },
		{ TEXT("thought"), ETricityComicTextKind::Thought },
		{ TEXT("shout"),   ETricityComicTextKind::Shout },
		{ TEXT("whisper"), ETricityComicTextKind::Whisper },
		{ TEXT("phone"),   ETricityComicTextKind::Phone },
		{ TEXT("sign"),    ETricityComicTextKind::Sign },
		{ TEXT("sfx"),     ETricityComicTextKind::Sfx },
		{ TEXT("title"),   ETricityComicTextKind::Title },
	};
	for (const FKindName& Entry : Kinds)
	{
		if (Name.Equals(Entry.Name, ESearchCase::IgnoreCase))
		{
			OutKind = Entry.Kind;
			return true;
		}
	}
	return false;
}

bool TricityComics::ParseBook(const FString& JsonText, const FString& BaseDirectory, FTricityComicBook& OutBook, TArray<FString>& OutProblems)
{
	using namespace TricityComicParse;
	OutBook = FTricityComicBook();
	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(JsonText);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
	{
		OutProblems.Add(FString::Printf(TEXT("not valid JSON: %s"), *Reader->GetErrorMessage()));
		return false;
	}
	int32 Schema = 0;
	if (!Root->TryGetNumberField(TEXT("schema"), Schema) || Schema != 1)
	{
		OutProblems.Add(FString::Printf(TEXT("schema %d isn't supported (expected 1)"), Schema));
		return false;
	}

	FString Value;
	if (Root->TryGetStringField(TEXT("id"), Value))
	{
		OutBook.Id = FName(*Value);
	}
	if (Root->TryGetStringField(TEXT("title"), Value))
	{
		OutBook.Title = FText::FromString(Value);
	}
	FVector2D PageSize;
	if (ReadVector2(*Root, TEXT("page_size"), PageSize))
	{
		if (PageSize.X < 320.0 || PageSize.Y < 180.0)
		{
			OutProblems.Add(FString::Printf(TEXT("page_size %.0f x %.0f is too small"), PageSize.X, PageSize.Y));
			return false;
		}
		OutBook.PageSize = PageSize;
	}
	if (Root->TryGetStringField(TEXT("paper"), Value) && !ParseHexColor(Value, OutBook.Paper))
	{
		OutProblems.Add(FString::Printf(TEXT("warning: paper \"%s\" isn't #RRGGBB"), *Value));
	}

	bool bFatal = false;
	const TArray<TSharedPtr<FJsonValue>>* Pages = nullptr;
	if (!Root->TryGetArrayField(TEXT("pages"), Pages) || Pages->Num() == 0)
	{
		OutProblems.Add(TEXT("no pages"));
		return false;
	}
	for (int32 PageIndex = 0; PageIndex < Pages->Num(); ++PageIndex)
	{
		const FString PageWhere = FString::Printf(TEXT("pages[%d]"), PageIndex);
		const TSharedPtr<FJsonObject>* PageObject = nullptr;
		const TArray<TSharedPtr<FJsonValue>>* Panels = nullptr;
		if (!(*Pages)[PageIndex].IsValid() || !(*Pages)[PageIndex]->TryGetObject(PageObject) || !(*PageObject)->TryGetArrayField(TEXT("panels"), Panels) || Panels->Num() == 0)
		{
			OutProblems.Add(FString::Printf(TEXT("%s: needs a non-empty \"panels\" array"), *PageWhere));
			bFatal = true;
			continue;
		}
		FTricityComicPage& Page = OutBook.Pages.AddDefaulted_GetRef();
		for (int32 PanelIndex = 0; PanelIndex < Panels->Num(); ++PanelIndex)
		{
			const FString PanelWhere = FString::Printf(TEXT("%s.panels[%d]"), *PageWhere, PanelIndex);
			const TSharedPtr<FJsonObject>* PanelObject = nullptr;
			if (!(*Panels)[PanelIndex].IsValid() || !(*Panels)[PanelIndex]->TryGetObject(PanelObject))
			{
				OutProblems.Add(FString::Printf(TEXT("%s: not an object"), *PanelWhere));
				bFatal = true;
				continue;
			}
			ParsePanel(**PanelObject, PanelWhere, BaseDirectory, Page, OutProblems, bFatal);
		}
	}
	return !bFatal && OutBook.CountPanels() > 0;
}

bool TricityComics::LoadBook(FName ComicId, FTricityComicBook& OutBook, TArray<FString>& OutProblems)
{
	const FString Directory = GetComicsDirectory() / ComicId.ToString();
	const FString File = Directory / TEXT("comic.json");
	FString Json;
	if (ComicId.IsNone() || !FFileHelper::LoadFileToString(Json, *File))
	{
		OutProblems.Add(FString::Printf(TEXT("comic %s not found at %s"), *ComicId.ToString(), *File));
		return false;
	}
	const bool bOk = ParseBook(Json, Directory, OutBook, OutProblems);
	if (OutBook.Id.IsNone())
	{
		OutBook.Id = ComicId;
	}
	OutBook.SourceFile = File;
	return bOk;
}

TArray<FName> TricityComics::ListBooks()
{
	TArray<FString> Folders;
	IFileManager::Get().FindFiles(Folders, *(GetComicsDirectory() / TEXT("*")), false, true);
	Folders.Sort();
	TArray<FName> Ids;
	for (const FString& Folder : Folders)
	{
		if (FPaths::FileExists(GetComicsDirectory() / Folder / TEXT("comic.json")))
		{
			Ids.Add(FName(*Folder));
		}
	}
	return Ids;
}
