#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "TricityGameSave.h"
#include "TricityRestoreScheduler.h"
#include "TricitySaveSubsystem.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace TricitySaveLoadTest
{
	UTricityGameSave* MakeSave(const FString& PlaceName, float Hours)
	{
		UTricityGameSave* Save = NewObject<UTricityGameSave>();
		Save->Header.Kind = ETricitySaveKind::Manual;
		Save->Header.PlayMode = ETricityPlayMode::Story;
		Save->Header.MapPackage = TEXT("/Game/Tricity_UT/MasterWorld/Dev/LV_Tricity_World");
		Save->Header.PlaceName = PlaceName;
		Save->Header.TimeOfDayHours = Hours;
		Save->Header.WeatherName = TEXT("Clear Night");
		Save->Header.TravelOptions = { TEXT("TricityWeather=ClearNight") };
		Save->Header.SavedAtUtc = FDateTime(2026, 12, 16, 20, 30, 0);
		Save->Header.ThumbnailPng = { 0x89, 'P', 'N', 'G' };

		const TSharedRef<FJsonObject> Environment = MakeShared<FJsonObject>();
		Environment->SetStringField(TEXT("preset"), TEXT("ClearNight"));
		Environment->SetNumberField(TEXT("hours"), Hours);
		Save->SetSection(TEXT("environment"), 1, Environment);

		const TSharedRef<FJsonObject> Placement = MakeShared<FJsonObject>();
		Placement->SetStringField(TEXT("building"), TEXT("LUX_MAR_3BHK_T2"));
		Placement->SetArrayField(TEXT("local"), { MakeShared<FJsonValueNumber>(330.0), MakeShared<FJsonValueNumber>(660.0), MakeShared<FJsonValueNumber>(92.0) });
		Save->SetSection(TEXT("placement"), 2, Placement);
		Save->Seal();
		return Save;
	}

	struct FRecordingProvider : public ITricitySaveProvider
	{
		FName Id;
		ETricityRestorePhase Phase = ETricityRestorePhase::Late;
		int32 Order = 0;
		int32 Version = 1;
		int32 PendingTicks = 0;
		bool bNeverFinish = false;
		TArray<FString>* Journal = nullptr;
		int32 MigratedFrom = -1;
		bool bAborted = false;
		bool bHadSection = false;

		virtual FName GetSectionId() const override { return Id; }
		virtual int32 GetSectionVersion() const override { return Version; }
		virtual ETricityRestorePhase GetRestorePhase() const override { return Phase; }
		virtual int32 GetRestoreOrder() const override { return Order; }
		virtual bool CaptureSection(FJsonObject& OutSection, FTricitySaveHeader&) override
		{
			OutSection.SetStringField(TEXT("id"), Id.ToString());
			return true;
		}
		virtual bool MigrateSection(FJsonObject& Section, int32 FromVersion) override
		{
			MigratedFrom = FromVersion;
			Section.SetBoolField(TEXT("migrated"), true);
			return true;
		}
		virtual void BeginRestore(const FTricityRestoreContext&, const TSharedPtr<FJsonObject>& Section) override
		{
			bHadSection = Section.IsValid();
			Journal->Add(TEXT("begin:") + Id.ToString());
		}
		virtual ETricityRestoreStatus TickRestore(const FTricityRestoreContext&, float) override
		{
			if (bNeverFinish || PendingTicks-- > 0)
			{
				return ETricityRestoreStatus::Pending;
			}
			Journal->Add(TEXT("done:") + Id.ToString());
			return ETricityRestoreStatus::Done;
		}
		virtual void AbortRestore(const FTricityRestoreContext&) override { bAborted = true; }
	};

	TSharedRef<FRecordingProvider> MakeProvider(const TCHAR* Id, ETricityRestorePhase Phase, int32 Order, TArray<FString>& Journal)
	{
		TSharedRef<FRecordingProvider> Provider = MakeShared<FRecordingProvider>();
		Provider->Id = Id;
		Provider->Phase = Phase;
		Provider->Order = Order;
		Provider->Journal = &Journal;
		return Provider;
	}

	FString ScratchDirectory()
	{
		return FPaths::ProjectSavedDir() / TEXT("Automation") / TEXT("TricitySaveLoad") / FGuid::NewGuid().ToString(EGuidFormats::Digits);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTricitySaveRoundTripTest,
	"Tricity.SaveLoad.RoundTrip",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTricitySaveRoundTripTest::RunTest(const FString& Parameters)
{
	using namespace TricitySaveLoadTest;
	UTricityGameSave* Save = MakeSave(TEXT("Marbella Grand \u00B7 Sector 82A"), 22.5f);
	TArray<uint8> Bytes;
	if (!TestTrue(TEXT("serialize"), UTricitySaveSubsystem::SerializePayload(*Save, Bytes)))
	{
		return false;
	}
	FString Problem;
	UTricityGameSave* Back = UTricitySaveSubsystem::DeserializePayload(Bytes, Problem);
	if (!TestNotNull(TEXT("deserialize"), Back))
	{
		AddError(Problem);
		return false;
	}
	TestEqual(TEXT("place name (non-ASCII)"), Back->Header.PlaceName, Save->Header.PlaceName);
	TestEqual(TEXT("hours"), Back->Header.TimeOfDayHours, 22.5f);
	TestEqual(TEXT("play mode"), static_cast<int32>(Back->Header.PlayMode), static_cast<int32>(ETricityPlayMode::Story));
	TestEqual(TEXT("travel options"), Back->Header.TravelOptions.Num(), 1);
	TestEqual(TEXT("thumbnail bytes"), Back->Header.ThumbnailPng.Num(), 4);
	TestTrue(TEXT("saved-at time"), Back->Header.SavedAtUtc == Save->Header.SavedAtUtc);
	TestTrue(TEXT("checksum intact"), Back->IsIntact());

	int32 Version = 0;
	const TSharedPtr<FJsonObject> Placement = Back->GetSection(TEXT("placement"), &Version);
	if (TestTrue(TEXT("placement section"), Placement.IsValid()))
	{
		TestEqual(TEXT("placement version"), Version, 2);
		TestEqual(TEXT("placement building"), Placement->GetStringField(TEXT("building")), FString(TEXT("LUX_MAR_3BHK_T2")));
		TestEqual(TEXT("placement local"), Placement->GetArrayField(TEXT("local")).Num(), 3);
	}
	TestFalse(TEXT("missing section is null"), Back->GetSection(TEXT("nope")).IsValid());

	Back->Sections.FindChecked(TEXT("environment")).Json.ReplaceInline(TEXT("22.5"), TEXT("9.5"));
	TestFalse(TEXT("edited section breaks the checksum"), Back->IsIntact());

	TArray<uint8> Garbage;
	Garbage.Init(0x41, 64);
	TestNull(TEXT("garbage is rejected"), UTricitySaveSubsystem::DeserializePayload(Garbage, Problem));

	FTricityNewGameRequest Request;
	Request.PlayMode = ETricityPlayMode::Story;
	Request.MapPackage = TEXT("/Game/Tricity_UT/MasterWorld/Dev/LV_Tricity_World");
	Request.StartId = TEXT("pg_amity");
	Request.TimeOfDayHours = 9.5f;
	Request.Weather = TEXT("ClearSummerDay");
	Request.ChapterId = TEXT("ch1_site_visit");
	Request.IntroComicId = TEXT("prologue");
	UTricityGameSave* Start = NewObject<UTricityGameSave>();
	Start->Header.Kind = ETricitySaveKind::NewGame;
	Start->SetNewGameRequest(Request);
	FTricityNewGameRequest RequestBack;
	if (TestTrue(TEXT("new game request reads back"), Start->GetNewGameRequest(RequestBack)))
	{
		TestEqual(TEXT("request start"), RequestBack.StartId, Request.StartId);
		TestEqual(TEXT("request comic"), RequestBack.IntroComicId, Request.IntroComicId);
		TestEqual(TEXT("request hours"), RequestBack.TimeOfDayHours, 9.5f);
		TestEqual(TEXT("request mode"), static_cast<int32>(RequestBack.PlayMode), static_cast<int32>(ETricityPlayMode::Story));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTricitySaveAtomicWriteTest,
	"Tricity.SaveLoad.AtomicWriteAndBackup",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTricitySaveAtomicWriteTest::RunTest(const FString& Parameters)
{
	using namespace TricitySaveLoadTest;
	const FString Dir = ScratchDirectory();
	IFileManager& FileManager = IFileManager::Get();
	auto Write = [this, &Dir](const FString& Slot, const FString& Place)
	{
		TArray<uint8> Bytes;
		UTricitySaveSubsystem::SerializePayload(*MakeSave(Place, 12.f), Bytes);
		FString Problem;
		const bool bOk = UTricitySaveSubsystem::WriteSlotFileAtomic(Dir, Slot, Bytes, Problem);
		TestTrue(*FString::Printf(TEXT("write %s %s %s"), *Slot, *Place, *Problem), bOk);
	};
	auto ReadPlace = [&Dir](const FString& Slot, bool& bFromBackup) -> FString
	{
		FString Problem;
		const UTricityGameSave* Save = UTricitySaveSubsystem::ReadSlotFile(Dir, Slot, bFromBackup, Problem);
		return Save ? Save->Header.PlaceName : FString(TEXT("<none>"));
	};
	const FString Main = Dir / TEXT("manual_01.sav");
	bool bFromBackup = false;

	Write(TEXT("manual_01"), TEXT("first"));
	Write(TEXT("manual_01"), TEXT("second"));
	TestEqual(TEXT("latest write wins"), ReadPlace(TEXT("manual_01"), bFromBackup), FString(TEXT("second")));
	TestFalse(TEXT("main file used"), bFromBackup);
	TestTrue(TEXT("backup kept"), FileManager.FileExists(*(Main + TEXT(".bak"))));
	TestFalse(TEXT("no temp left behind"), FileManager.FileExists(*(Main + TEXT(".tmp"))));

	FFileHelper::SaveStringToFile(TEXT("damaged"), *Main);
	TestEqual(TEXT("damaged main falls back to the backup"), ReadPlace(TEXT("manual_01"), bFromBackup), FString(TEXT("first")));
	TestTrue(TEXT("backup flagged"), bFromBackup);

	Write(TEXT("manual_01"), TEXT("third"));
	TestEqual(TEXT("write over a damaged main"), ReadPlace(TEXT("manual_01"), bFromBackup), FString(TEXT("third")));
	FFileHelper::SaveStringToFile(TEXT("damaged"), *Main);
	TestEqual(TEXT("a damaged main never replaces a good backup"), ReadPlace(TEXT("manual_01"), bFromBackup), FString(TEXT("first")));

	FFileHelper::SaveStringToFile(TEXT("damaged"), *(Main + TEXT(".bak")));
	TestEqual(TEXT("both damaged reads nothing"), ReadPlace(TEXT("manual_01"), bFromBackup), FString(TEXT("<none>")));

	FileManager.DeleteDirectory(*Dir, false, true);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTricitySaveSlotNamesTest,
	"Tricity.SaveLoad.SlotNames",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTricitySaveSlotNamesTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("manual name"), TricitySaveSlots::Manual(1), FString(TEXT("manual_01")));
	TestEqual(TEXT("auto name"), TricitySaveSlots::Auto(3), FString(TEXT("auto_3")));
	TestTrue(TEXT("valid"), TricitySaveSlots::IsValidSlotName(TEXT("quick")));
	TestFalse(TEXT("path rejected"), TricitySaveSlots::IsValidSlotName(TEXT("../evil")));
	TestFalse(TEXT("upper case rejected"), TricitySaveSlots::IsValidSlotName(TEXT("Manual")));
	TestFalse(TEXT("empty rejected"), TricitySaveSlots::IsValidSlotName(TEXT("")));

	auto Slot = [](const TCHAR* Name, bool bValid, int32 Hour)
	{
		FTricitySlotInfo Info;
		Info.SlotName = Name;
		Info.bValid = bValid;
		Info.Header.SavedAtUtc = FDateTime(2026, 12, 16, Hour, 0, 0);
		return Info;
	};
	TestEqual(TEXT("empty -> auto_1"), TricitySaveSlots::PickAutoSlot({}, 3), FString(TEXT("auto_1")));
	TestEqual(TEXT("first gap"), TricitySaveSlots::PickAutoSlot({ Slot(TEXT("auto_1"), true, 10), Slot(TEXT("auto_2"), true, 5) }, 3), FString(TEXT("auto_3")));
	TestEqual(TEXT("oldest when full"), TricitySaveSlots::PickAutoSlot({ Slot(TEXT("auto_1"), true, 10), Slot(TEXT("auto_2"), true, 5), Slot(TEXT("auto_3"), true, 7) }, 3), FString(TEXT("auto_2")));
	TestEqual(TEXT("damaged slot reused first"), TricitySaveSlots::PickAutoSlot({ Slot(TEXT("auto_1"), true, 10), Slot(TEXT("auto_2"), false, 5), Slot(TEXT("auto_3"), true, 7) }, 3), FString(TEXT("auto_2")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTricitySaveRestorePhasesTest,
	"Tricity.SaveLoad.RestorePhases",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTricitySaveRestorePhasesTest::RunTest(const FString& Parameters)
{
	using namespace TricitySaveLoadTest;
	TArray<FString> Journal;
	const TSharedRef<FRecordingProvider> Late = MakeProvider(TEXT("story"), ETricityRestorePhase::Late, 0, Journal);
	const TSharedRef<FRecordingProvider> Env = MakeProvider(TEXT("environment"), ETricityRestorePhase::Environment, 0, Journal);
	const TSharedRef<FRecordingProvider> PlaceB = MakeProvider(TEXT("vehicle"), ETricityRestorePhase::Placement, 5, Journal);
	const TSharedRef<FRecordingProvider> PlaceA = MakeProvider(TEXT("placement"), ETricityRestorePhase::Placement, 0, Journal);
	const TSharedRef<FRecordingProvider> Stuck = MakeProvider(TEXT("stuck"), ETricityRestorePhase::Pawn, 0, Journal);
	PlaceB->PendingTicks = 2;
	Stuck->bNeverFinish = true;

	UTricityGameSave* Save = MakeSave(TEXT("phases"), 7.f);
	FTricityRestoreScheduler Scheduler;
	Scheduler.Start({ Late, Env, PlaceB, PlaceA, Stuck }, *Save, 1.0f);
	FTricityRestoreContext Context;
	int32 Ticks = 0;
	while (Scheduler.Tick(Context, 0.25f) && ++Ticks < 100)
	{
	}
	TestFalse(TEXT("scheduler finished"), Scheduler.IsRunning());
	TestEqual(TEXT("finished all phases"), Scheduler.GetCurrentPhase(), FTricityRestoreScheduler::NumPhases);

	const int32 EnvDone = Journal.IndexOfByKey(TEXT("done:environment"));
	const int32 PlaceABegin = Journal.IndexOfByKey(TEXT("begin:placement"));
	const int32 PlaceBBegin = Journal.IndexOfByKey(TEXT("begin:vehicle"));
	const int32 PlaceBDone = Journal.IndexOfByKey(TEXT("done:vehicle"));
	const int32 StuckBegin = Journal.IndexOfByKey(TEXT("begin:stuck"));
	const int32 LateBegin = Journal.IndexOfByKey(TEXT("begin:story"));
	TestTrue(TEXT("environment before placement"), EnvDone >= 0 && EnvDone < PlaceABegin);
	TestTrue(TEXT("order inside a phase"), PlaceABegin >= 0 && PlaceABegin < PlaceBBegin);
	TestTrue(TEXT("pawn phase waits for the slow placement provider"), PlaceBDone >= 0 && PlaceBDone < StuckBegin);
	TestTrue(TEXT("late phase runs after a timed-out phase"), StuckBegin >= 0 && StuckBegin < LateBegin);
	TestTrue(TEXT("stuck provider aborted"), Stuck->bAborted);
	TestEqual(TEXT("one failure"), Scheduler.GetFailureCount(), 1);
	TestTrue(TEXT("environment had its section"), Env->bHadSection);
	TestFalse(TEXT("story had no section"), Late->bHadSection);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTricitySaveMigrationTest,
	"Tricity.SaveLoad.Migration",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTricitySaveMigrationTest::RunTest(const FString& Parameters)
{
	using namespace TricitySaveLoadTest;
	TArray<FString> Journal;
	UTricityGameSave* Save = MakeSave(TEXT("migration"), 7.f);   // placement written as v2

	const TSharedRef<FRecordingProvider> Newer = MakeProvider(TEXT("placement"), ETricityRestorePhase::Placement, 0, Journal);
	Newer->Version = 3;
	FTricityRestoreScheduler Upgrade;
	Upgrade.Start({ Newer }, *Save, 5.f);
	TestEqual(TEXT("older section is migrated"), Newer->MigratedFrom, 2);
	const TSharedPtr<FJsonObject> Upgraded = Upgrade.GetEntries()[0].Section;
	TestTrue(TEXT("migrated section kept"), Upgraded.IsValid() && Upgraded->GetBoolField(TEXT("migrated")));

	const TSharedRef<FRecordingProvider> Older = MakeProvider(TEXT("placement"), ETricityRestorePhase::Placement, 0, Journal);
	Older->Version = 1;
	FTricityRestoreScheduler Downgrade;
	Downgrade.Start({ Older }, *Save, 5.f);
	TestEqual(TEXT("newer section is not migrated"), Older->MigratedFrom, -1);
	TestFalse(TEXT("newer section dropped"), Downgrade.GetEntries()[0].Section.IsValid());
	return true;
}

#endif
