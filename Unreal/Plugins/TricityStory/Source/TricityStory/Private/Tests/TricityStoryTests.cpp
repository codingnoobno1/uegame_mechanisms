#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "TricityComicTypes.h"
#include "TricitySaveTypes.h"
#include "TricityStoryTypes.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace TricityStoryTest
{
	int32 CountErrors(const TArray<FString>& Problems)
	{
		int32 Count = 0;
		for (const FString& Problem : Problems)
		{
			Count += Problem.StartsWith(TEXT("warning:")) ? 0 : 1;
		}
		return Count;
	}

	bool AnyContains(const TArray<FString>& Problems, const TCHAR* Needle)
	{
		return Problems.ContainsByPredicate([Needle](const FString& Problem) { return Problem.Contains(Needle); });
	}

	const TCHAR* const Book = TEXT(R"json({
		"schema": 1, "id": "test", "title": "Test", "page_size": [1600, 900], "paper": "#F2EADB",
		"pages": [
			{ "panels": [
				{ "rect": [0.02, 0.03, 0.5, 0.5], "fill": "#101114", "hold": 3,
				  "texts": [
					{ "kind": "caption", "text": "Line one\\nLine two", "at": [0.03, 0.05], "width": 0.45 },
					{ "kind": "speech", "speaker": "You", "text": "Hello", "at": [0.5, 0.1], "tail": [0.4, 0.8] },
					{ "kind": "sfx", "text": "TRRING!", "at": [0.8, 0.3], "size": 54, "rotation": -8, "color": "#E53935" }
				  ] },
				{ "rect": [0.55, 0.03, 0.43, 0.5] }
			] },
			{ "panels": [ { "rect": [0, 0, 1, 1], "texts": [ { "kind": "title", "text": "END", "at": [0.5, 0.5] } ] } ] }
		] })json");

	FString BookWithPanel(const FString& PanelJson)
	{
		return FString::Printf(TEXT("{ \"schema\": 1, \"pages\": [ { \"panels\": [ %s ] } ] }"), *PanelJson);
	}

	const TCHAR* const Story = TEXT(R"json({
		"schema": 1, "title": "Test story", "map": "/Game/Maps/Test",
		"chapters": [
			{ "id": "locked", "title": "Locked", "playable": false },
			{ "id": "one", "title": "One", "start": "pg_amity", "hours": 9.5, "intro_comic": "prologue",
			  "objective": "Drive", "destination": "DEST_A", "playable": true },
			{ "id": "two", "title": "Two", "start": "marbella_home", "hours": 22.5, "weather": "ClearNight", "playable": true }
		],
		"destinations": [ { "id": "DEST_A", "name": "A", "category": "Story", "enu_m": [274.2, 675.4], "parking_bays_enu": [[274.2, 675.4]] } ]
	})json");
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTricityComicParserTest,
	"Tricity.Story.ComicParser",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTricityComicParserTest::RunTest(const FString& Parameters)
{
	using namespace TricityStoryTest;
	FTricityComicBook Parsed;
	TArray<FString> Problems;
	TestTrue(TEXT("valid book parses"), TricityComics::ParseBook(Book, FPaths::ProjectContentDir(), Parsed, Problems));
	TestEqual(TEXT("no problems"), Problems.Num(), 0);
	TestEqual(TEXT("pages"), Parsed.Pages.Num(), 2);
	TestEqual(TEXT("panels"), Parsed.CountPanels(), 3);
	TestEqual(TEXT("texts"), Parsed.CountTexts(), 4);
	if (Parsed.CountTexts() == 4)
	{
		const FTricityComicPanel& Panel = Parsed.Pages[0].Panels[0];
		TestEqual(TEXT("rect max x"), Panel.Rect.Max.X, 0.52, 1e-6);
		TestEqual(TEXT("rect max y"), Panel.Rect.Max.Y, 0.53, 1e-6);
		TestEqual(TEXT("hold"), Panel.HoldSeconds, 3.f);
		TestTrue(TEXT("\\n becomes a line break"), Panel.Texts[0].Text.ToString().Contains(TEXT("\n")));
		TestTrue(TEXT("speech keeps its tail"), Panel.Texts[1].bHasTail);
		TestEqual(TEXT("tail y"), Panel.Texts[1].Tail.Y, 0.8, 1e-6);
		TestEqual(TEXT("speaker"), Panel.Texts[1].Speaker, FString(TEXT("You")));
		const FTricityComicText& Sfx = Panel.Texts[2];
		TestEqual(TEXT("sfx kind"), static_cast<int32>(Sfx.Kind), static_cast<int32>(ETricityComicTextKind::Sfx));
		TestEqual(TEXT("sfx moves on by itself"), Sfx.AutoAdvanceSeconds, 0.8f);
		TestEqual(TEXT("sfx size"), Sfx.FontSize, 54.f);
		TestEqual(TEXT("sfx rotation"), Sfx.RotationDegrees, -8.f);
		TestTrue(TEXT("sfx colour set"), Sfx.Color.A > 0.99f);
		TestFalse(TEXT("sfx isn't typed"), Sfx.IsTyped());
		TestTrue(TEXT("title is centred"), Parsed.Pages[1].Panels[0].Texts[0].IsCentred());
	}

	struct FCase
	{
		const TCHAR* Name;
		FString Json;
		bool bLoads;
		const TCHAR* Expect;
	};
	const FCase Cases[] =
	{
		{ TEXT("broken JSON"), TEXT("{"), false, TEXT("not valid JSON") },
		{ TEXT("newer schema"), TEXT("{ \"schema\": 2, \"pages\": [] }"), false, TEXT("schema 2") },
		{ TEXT("no pages"), TEXT("{ \"schema\": 1, \"pages\": [] }"), false, TEXT("no pages") },
		{ TEXT("rect off the page"), BookWithPanel(TEXT("{ \"rect\": [0.6, 0, 0.5, 1] }")), false, TEXT("leaves the page") },
		{ TEXT("unknown kind"), BookWithPanel(TEXT("{ \"rect\": [0, 0, 1, 1], \"texts\": [ { \"kind\": \"yell\", \"text\": \"x\", \"at\": [0, 0] } ] }")), false, TEXT("unknown kind") },
		{ TEXT("text without at"), BookWithPanel(TEXT("{ \"rect\": [0, 0, 1, 1], \"texts\": [ { \"kind\": \"speech\", \"text\": \"x\" } ] }")), false, TEXT("\"at\"") },
		{ TEXT("empty text"), BookWithPanel(TEXT("{ \"rect\": [0, 0, 1, 1], \"texts\": [ { \"kind\": \"speech\", \"text\": \" \", \"at\": [0, 0] } ] }")), false, TEXT("missing text") },
		{ TEXT("missing image"), BookWithPanel(TEXT("{ \"rect\": [0, 0, 1, 1], \"image\": \"nope_does_not_exist.png\" }")), true, TEXT("is missing") },
		{ TEXT("tail on a caption"), BookWithPanel(TEXT("{ \"rect\": [0, 0, 1, 1], \"texts\": [ { \"kind\": \"caption\", \"text\": \"x\", \"at\": [0, 0], \"tail\": [0.5, 0.5] } ] }")), true, TEXT("has no tail") },
		{ TEXT("at outside the panel"), BookWithPanel(TEXT("{ \"rect\": [0, 0, 1, 1], \"texts\": [ { \"kind\": \"speech\", \"text\": \"x\", \"at\": [1.5, 0.2] } ] }")), true, TEXT("outside the panel") },
		{ TEXT("bad colour"), BookWithPanel(TEXT("{ \"rect\": [0, 0, 1, 1], \"fill\": \"red\" }")), true, TEXT("isn't #RRGGBB") },
	};
	for (const FCase& Case : Cases)
	{
		FTricityComicBook CaseBook;
		TArray<FString> CaseProblems;
		const bool bLoaded = TricityComics::ParseBook(Case.Json, FPaths::ProjectContentDir(), CaseBook, CaseProblems);
		TestEqual(FString::Printf(TEXT("%s: loads"), Case.Name), bLoaded, Case.bLoads);
		TestTrue(FString::Printf(TEXT("%s: reports \"%s\""), Case.Name, Case.Expect), AnyContains(CaseProblems, Case.Expect));
		if (Case.bLoads)
		{
			TestEqual(FString::Printf(TEXT("%s: only warnings"), Case.Name), CountErrors(CaseProblems), 0);
		}
	}

	FTricityComicBook TailBook;
	TArray<FString> TailProblems;
	TricityComics::ParseBook(BookWithPanel(TEXT("{ \"rect\": [0, 0, 1, 1], \"texts\": [ { \"kind\": \"caption\", \"text\": \"x\", \"at\": [0, 0], \"tail\": [0.5, 0.5] } ] }")),
		FPaths::ProjectContentDir(), TailBook, TailProblems);
	TestFalse(TEXT("caption tail is dropped"), TailBook.CountTexts() == 1 && TailBook.Pages[0].Panels[0].Texts[0].bHasTail);

	FTricityComicBook ImageBook;
	TArray<FString> ImageProblems;
	TricityComics::ParseBook(BookWithPanel(TEXT("{ \"rect\": [0, 0, 1, 1], \"image\": \"nope_does_not_exist.png\" }")), FPaths::ProjectContentDir(), ImageBook, ImageProblems);
	TestTrue(TEXT("missing image falls back to the fill"), ImageBook.CountPanels() == 1 && ImageBook.Pages[0].Panels[0].ImagePath.IsEmpty());

	FLinearColor Color;
	TestTrue(TEXT("#RRGGBB"), TricityComics::ParseHexColor(TEXT("#FFE08A"), Color));
	TestTrue(TEXT("RRGGBBAA"), TricityComics::ParseHexColor(TEXT("FFE08A80"), Color) && Color.A < 0.6f);
	TestFalse(TEXT("short hex"), TricityComics::ParseHexColor(TEXT("#FFF"), Color));
	ETricityComicTextKind Kind;
	TestTrue(TEXT("kind names ignore case"), TricityComics::ParseTextKind(TEXT("Whisper"), Kind) && Kind == ETricityComicTextKind::Whisper);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTricityStoryDefinitionTest,
	"Tricity.Story.Definition",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTricityStoryDefinitionTest::RunTest(const FString& Parameters)
{
	using namespace TricityStoryTest;
	FTricityStoryDefinition Definition;
	TArray<FString> Problems;
	TestTrue(TEXT("story parses"), TricityStoryData::ParseDefinition(Story, Definition, Problems));
	TestEqual(TEXT("no problems"), Problems.Num(), 0);
	TestEqual(TEXT("chapters"), Definition.Chapters.Num(), 3);
	TestEqual(TEXT("destinations"), Definition.Destinations.Num(), 1);
	const FTricityStoryChapter* First = Definition.GetFirstPlayableChapter();
	TestTrue(TEXT("first playable chapter skips locked ones"), First && First->Id == FName(TEXT("one")));

	FTricityNewGameRequest Request;
	TestTrue(TEXT("first playable chapter starts"), TricityStoryData::MakeNewGameRequest(Definition, NAME_None, Request));
	TestEqual(TEXT("story mode"), static_cast<int32>(Request.PlayMode), static_cast<int32>(ETricityPlayMode::Story));
	TestEqual(TEXT("map"), Request.MapPackage, FString(TEXT("/Game/Maps/Test")));
	TestEqual(TEXT("start"), Request.StartId, FString(TEXT("pg_amity")));
	TestEqual(TEXT("hours"), Request.TimeOfDayHours, 9.5f);
	TestEqual(TEXT("weather defaults to a clear day"), Request.Weather, FString(TEXT("ClearSummerDay")));
	TestEqual(TEXT("chapter"), Request.ChapterId, FString(TEXT("one")));
	TestEqual(TEXT("intro comic"), Request.IntroComicId, FString(TEXT("prologue")));
	TestTrue(TEXT("weather travel option"), Request.TravelOptions.Contains(TEXT("TricityWeather=ClearSummerDay")));

	TestTrue(TEXT("named chapter starts"), TricityStoryData::MakeNewGameRequest(Definition, TEXT("two"), Request));
	TestEqual(TEXT("chapter weather"), Request.Weather, FString(TEXT("ClearNight")));
	TestEqual(TEXT("chapter hours"), Request.TimeOfDayHours, 22.5f);
	TestTrue(TEXT("no intro comic"), Request.IntroComicId.IsEmpty());
	TestFalse(TEXT("locked chapter refuses"), TricityStoryData::MakeNewGameRequest(Definition, TEXT("locked"), Request));
	TestFalse(TEXT("unknown chapter refuses"), TricityStoryData::MakeNewGameRequest(Definition, TEXT("nope"), Request));

	struct FCase
	{
		const TCHAR* Name;
		const TCHAR* Json;
		const TCHAR* Expect;
	};
	const FCase Cases[] =
	{
		{ TEXT("bad map"), TEXT("{ \"schema\": 1, \"map\": \"Test\", \"chapters\": [ { \"id\": \"a\" } ] }"), TEXT("long package name") },
		{ TEXT("no chapters"), TEXT("{ \"schema\": 1, \"map\": \"/Game/T\", \"chapters\": [] }"), TEXT("no chapters") },
		{ TEXT("duplicate id"), TEXT("{ \"schema\": 1, \"map\": \"/Game/T\", \"chapters\": [ { \"id\": \"a\" }, { \"id\": \"a\" } ] }"), TEXT("duplicate id") },
		{ TEXT("playable without start"), TEXT("{ \"schema\": 1, \"map\": \"/Game/T\", \"chapters\": [ { \"id\": \"a\", \"playable\": true } ] }"), TEXT("needs a \"start\"") },
		{ TEXT("destination without position"), TEXT("{ \"schema\": 1, \"map\": \"/Game/T\", \"chapters\": [ { \"id\": \"a\" } ], \"destinations\": [ { \"id\": \"D\" } ] }"), TEXT("enu_m") },
	};
	for (const FCase& Case : Cases)
	{
		FTricityStoryDefinition CaseDefinition;
		TArray<FString> CaseProblems;
		TestFalse(FString::Printf(TEXT("%s: refused"), Case.Name), TricityStoryData::ParseDefinition(Case.Json, CaseDefinition, CaseProblems));
		TestTrue(FString::Printf(TEXT("%s: reports \"%s\""), Case.Name, Case.Expect), AnyContains(CaseProblems, Case.Expect));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTricityStoryShippedContentTest,
	"Tricity.Story.ShippedContent",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTricityStoryShippedContentTest::RunTest(const FString& Parameters)
{
	FTricityStoryDefinition Definition;
	TArray<FString> Problems;
	const bool bLoaded = TricityStoryData::LoadDefinition(Definition, Problems);
	TestTrue(TEXT("story_v1.json loads"), bLoaded);
	for (const FString& Problem : Problems)
	{
		AddError(FString::Printf(TEXT("story_v1.json: %s"), *Problem));
	}
	if (!bLoaded)
	{
		return false;
	}
	TestTrue(TEXT("the story map exists"), FPackageName::DoesPackageExist(Definition.MapPackage));
	TestNotNull(TEXT("a playable chapter"), Definition.GetFirstPlayableChapter());

	for (const FTricityStoryDestination& Destination : Definition.Destinations)
	{
		// Corridor graph bounds (TricityMapDataSubsystem::IsPointInPlayableArea).
		const bool bInside = Destination.PositionEnuM.X >= -3024.0 && Destination.PositionEnuM.X <= 10080.0
			&& Destination.PositionEnuM.Y >= -3024.0 && Destination.PositionEnuM.Y <= 14112.0;
		TestTrue(FString::Printf(TEXT("%s is inside the playable corridor"), *Destination.Id.ToString()), bInside);
	}

	TSet<FName> ComicsToCheck(TricityComics::ListBooks());
	for (const FTricityStoryChapter& Chapter : Definition.Chapters)
	{
		if (!Chapter.ObjectiveDestination.IsNone())
		{
			TestTrue(FString::Printf(TEXT("%s: destination %s is defined"), *Chapter.Id.ToString(), *Chapter.ObjectiveDestination.ToString()),
				Definition.Destinations.ContainsByPredicate([&Chapter](const FTricityStoryDestination& D) { return D.Id == Chapter.ObjectiveDestination; }));
		}
		if (Chapter.bPlayable && !Chapter.IntroComic.IsNone())
		{
			ComicsToCheck.Add(Chapter.IntroComic);
		}
	}
	TestTrue(TEXT("the prologue comic is listed"), ComicsToCheck.Contains(FName(TEXT("prologue"))));

	for (const FName& ComicId : ComicsToCheck)
	{
		FTricityComicBook ComicBook;
		TArray<FString> ComicProblems;
		TestTrue(FString::Printf(TEXT("comic %s loads"), *ComicId.ToString()), TricityComics::LoadBook(ComicId, ComicBook, ComicProblems));
		for (const FString& Problem : ComicProblems)
		{
			AddError(FString::Printf(TEXT("comic %s: %s"), *ComicId.ToString(), *Problem));
		}
		for (int32 PageIndex = 0; PageIndex < ComicBook.Pages.Num(); ++PageIndex)
		{
			for (int32 PanelIndex = 0; PanelIndex < ComicBook.Pages[PageIndex].Panels.Num(); ++PanelIndex)
			{
				TestFalse(FString::Printf(TEXT("comic %s page %d panel %d has art"), *ComicId.ToString(), PageIndex + 1, PanelIndex + 1),
					ComicBook.Pages[PageIndex].Panels[PanelIndex].ImagePath.IsEmpty());
			}
		}
	}
	return true;
}

#endif
