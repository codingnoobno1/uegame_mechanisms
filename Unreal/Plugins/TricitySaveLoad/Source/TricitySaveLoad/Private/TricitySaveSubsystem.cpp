#include "TricitySaveSubsystem.h"

#include "Dom/JsonObject.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "TricityGameSave.h"
#include "TricityRestoreSubsystem.h"
#include "TricitySaveLoadSettings.h"
#include "TricitySaveProvider.h"
#include "TricitySaveThumbnail.h"

#define LOCTEXT_NAMESPACE "TricitySave"

namespace TricitySaveSubsystemPrivate
{
	UTricityGameSave* ReadOneFile(const FString& Path, FString& OutProblem)
	{
		if (!IFileManager::Get().FileExists(*Path))
		{
			OutProblem = TEXT("missing");
			return nullptr;
		}
		TArray<uint8> Bytes;
		if (!FFileHelper::LoadFileToArray(Bytes, *Path))
		{
			OutProblem = TEXT("unreadable");
			return nullptr;
		}
		return UTricitySaveSubsystem::DeserializePayload(Bytes, OutProblem);
	}

	FString MakeTravelUrl(const FString& MapPackage, const TArray<FString>& Options)
	{
		FString Url = MapPackage + TEXT("?TricityRestore=1");
		for (const FString& Option : Options)
		{
			FString Clean = Option;
			Clean.RemoveFromStart(TEXT("?"));
			if (!Clean.IsEmpty() && !Clean.StartsWith(TEXT("TricityRestore")))
			{
				Url += TEXT("?") + Clean;
			}
		}
		return Url;
	}

	FString FormatHours(float Hours)
	{
		if (Hours < 0.f)
		{
			return TEXT("--:--");
		}
		const int32 Minutes = FMath::RoundToInt(FMath::Fmod(Hours, 24.f) * 60.f) % (24 * 60);
		return FString::Printf(TEXT("%02d:%02d"), Minutes / 60, Minutes % 60);
	}
}

UTricitySaveSubsystem* UTricitySaveSubsystem::Get(const UObject* WorldContextObject)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull) : nullptr;
	const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	return GameInstance ? GameInstance->GetSubsystem<UTricitySaveSubsystem>() : nullptr;
}

void UTricitySaveSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	RegisterConsoleCommands();
	UE_LOG(LogTricitySave, Display, TEXT("[TricitySave] slots in %s"), *FPaths::ConvertRelativePathToFull(GetSaveDirectory()));
}

void UTricitySaveSubsystem::Deinitialize()
{
	UnregisterConsoleCommands();
	Providers.Reset();
	PendingPayload = nullptr;
	Super::Deinitialize();
}

bool UTricitySaveSubsystem::IsTickable() const
{
	return bSessionActive && !HasAnyFlags(RF_ClassDefaultObject) && GetGameInstance() != nullptr;
}

TStatId UTricitySaveSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UTricitySaveSubsystem, STATGROUP_Tickables);
}

UWorld* UTricitySaveSubsystem::GetTickableGameObjectWorld() const
{
	const UGameInstance* GameInstance = GetGameInstance();
	return GameInstance ? GameInstance->GetWorld() : nullptr;
}

void UTricitySaveSubsystem::Tick(float DeltaTime)
{
	const UWorld* World = GetTickableGameObjectWorld();
	if (!World || !World->IsGameWorld())
	{
		return;
	}
	PlayTimeSeconds += DeltaTime;
	SecondsSinceSave += DeltaTime;
	const double Interval = GetDefault<UTricitySaveLoadSettings>()->AutosaveIntervalMinutes * 60.0;
	if (Interval > 0.0 && SecondsSinceSave >= Interval)
	{
		FText Message;
		if (!AutoSave(TEXT("timer"), Message))
		{
			SecondsSinceSave = Interval - 30.0;   // blocked right now (driving fast, in a lift): try again shortly
		}
	}
}

// ------------------------------------------------------------------------------------------------ providers

void UTricitySaveSubsystem::RegisterProvider(const TSharedRef<ITricitySaveProvider>& Provider)
{
	const FName Id = Provider->GetSectionId();
	Providers.RemoveAll([Id](const TWeakPtr<ITricitySaveProvider>& Weak)
	{
		const TSharedPtr<ITricitySaveProvider> Existing = Weak.Pin();
		return !Existing.IsValid() || Existing->GetSectionId() == Id;
	});
	Providers.Add(Provider);
	UE_LOG(LogTricitySave, Verbose, TEXT("[TricitySave] provider %s registered"), *Id.ToString());
}

void UTricitySaveSubsystem::UnregisterProvider(const ITricitySaveProvider* Provider)
{
	Providers.RemoveAll([Provider](const TWeakPtr<ITricitySaveProvider>& Weak)
	{
		const TSharedPtr<ITricitySaveProvider> Existing = Weak.Pin();
		return !Existing.IsValid() || Existing.Get() == Provider;
	});
}

TArray<TSharedPtr<ITricitySaveProvider>> UTricitySaveSubsystem::GetProviders() const
{
	TArray<TSharedPtr<ITricitySaveProvider>> Out;
	for (const TWeakPtr<ITricitySaveProvider>& Weak : Providers)
	{
		if (TSharedPtr<ITricitySaveProvider> Provider = Weak.Pin())
		{
			Out.Add(MoveTemp(Provider));
		}
	}
	return Out;
}

// ------------------------------------------------------------------------------------------------ saving

bool UTricitySaveSubsystem::CanSaveNow(FText& OutReason) const
{
	const UWorld* World = GetTickableGameObjectWorld();
	if (!World || !World->IsGameWorld())
	{
		OutReason = LOCTEXT("NoWorld", "There's no game running to save.");
		return false;
	}
	if (World->GetNetMode() == NM_Client)
	{
		OutReason = LOCTEXT("Client", "Only the host can save.");
		return false;
	}
	if (PendingPayload)
	{
		OutReason = LOCTEXT("Loading", "A load is already under way.");
		return false;
	}
	if (const UTricityRestoreSubsystem* Restore = World->GetSubsystem<UTricityRestoreSubsystem>())
	{
		if (Restore->IsRestoring())
		{
			OutReason = LOCTEXT("Restoring", "The world is still settling in.");
			return false;
		}
	}
	const TArray<TSharedPtr<ITricitySaveProvider>> Live = GetProviders();
	if (Live.Num() == 0)
	{
		OutReason = LOCTEXT("NoProviders", "Saving isn't available on this map.");
		return false;
	}
	for (const TSharedPtr<ITricitySaveProvider>& Provider : Live)
	{
		if (!Provider->CanSave(OutReason))
		{
			return false;
		}
	}
	return true;
}

UTricityGameSave* UTricitySaveSubsystem::CapturePayload(ETricitySaveKind Kind, const FString& SlotName, FText& OutReason)
{
	if (!CanSaveNow(OutReason))
	{
		return nullptr;
	}
	const UWorld* World = GetTickableGameObjectWorld();
	UTricityGameSave* Save = NewObject<UTricityGameSave>(this);
	FTricitySaveHeader& Header = Save->Header;
	Header.SchemaVersion = UTricityGameSave::CurrentSchemaVersion;
	Header.Kind = Kind;
	Header.PlayMode = PlayMode;
	Header.SlotName = SlotName;
	Header.MapPackage = UWorld::RemovePIEPrefix(World->GetOutermost()->GetName());
	Header.SavedAtUtc = FDateTime::UtcNow();
	Header.PlayTimeSeconds = PlayTimeSeconds;
	Header.BuildVersion = FApp::GetBuildVersion();

	for (const TSharedPtr<ITricitySaveProvider>& Provider : GetProviders())
	{
		const TSharedRef<FJsonObject> Section = MakeShared<FJsonObject>();
		if (Provider->CaptureSection(*Section, Header))
		{
			Save->SetSection(Provider->GetSectionId(), Provider->GetSectionVersion(), Section);
		}
	}

	const UTricitySaveLoadSettings* Settings = GetDefault<UTricitySaveLoadSettings>();
	if (Settings->bCaptureThumbnails)
	{
		TricitySaveThumbnail::CaptureViewportPng(Settings->ThumbnailSize, Header.ThumbnailPng);
	}
	Save->Seal();
	return Save;
}

bool UTricitySaveSubsystem::SaveToSlot(const FString& SlotName, ETricitySaveKind Kind, FText& OutMessage)
{
	if (!TricitySaveSlots::IsValidSlotName(SlotName) || Kind == ETricitySaveKind::NewGame)
	{
		OutMessage = FText::Format(LOCTEXT("BadSlot", "\"{0}\" isn't a save slot."), FText::FromString(SlotName));
		OnSaveFinished.Broadcast(false, SlotName, OutMessage);
		return false;
	}
	UTricityGameSave* Save = CapturePayload(Kind, SlotName, OutMessage);
	if (!Save)
	{
		UE_LOG(LogTricitySave, Display, TEXT("[TricitySave] %s not saved: %s"), *SlotName, *OutMessage.ToString());
		OnSaveFinished.Broadcast(false, SlotName, OutMessage);
		return false;
	}

	TArray<uint8> Bytes;
	FString Problem;
	if (!SerializePayload(*Save, Bytes))
	{
		Problem = TEXT("serialization failed");
	}
	else
	{
		WriteSlotFileAtomic(GetSaveDirectory(), SlotName, Bytes, Problem);
	}
	InvalidateSlotCache(SlotName);
	if (!Problem.IsEmpty())
	{
		OutMessage = FText::Format(LOCTEXT("WriteFailed", "Couldn't write the save: {0}."), FText::FromString(Problem));
		UE_LOG(LogTricitySave, Error, TEXT("[TricitySave] %s write failed: %s"), *SlotName, *Problem);
		OnSaveFinished.Broadcast(false, SlotName, OutMessage);
		return false;
	}

	bSessionActive = true;
	SecondsSinceSave = 0.0;
	const FTricitySaveHeader& Header = Save->Header;
	OutMessage = FText::Format(LOCTEXT("Saved", "{0} · {1} · {2}"), TricitySaveSlots::DescribeKind(Kind),
		FText::FromString(Header.PlaceName.IsEmpty() ? SlotName : Header.PlaceName),
		FText::FromString(TricitySaveSubsystemPrivate::FormatHours(Header.TimeOfDayHours)));
	UE_LOG(LogTricitySave, Display, TEXT("[TricitySave] saved %s (%s): %d bytes, %d sections, thumbnail %d bytes, place \"%s\", %s %s"),
		*SlotName, *TricitySaveSlots::DescribeKind(Kind).ToString(), Bytes.Num(), Save->Sections.Num(), Header.ThumbnailPng.Num(),
		*Header.PlaceName, *TricitySaveSubsystemPrivate::FormatHours(Header.TimeOfDayHours), *Header.WeatherName);
	OnSaveFinished.Broadcast(true, SlotName, OutMessage);
	return true;
}

bool UTricitySaveSubsystem::QuickSave(FText& OutMessage)
{
	return SaveToSlot(TricitySaveSlots::Quick, ETricitySaveKind::Quick, OutMessage);
}

bool UTricitySaveSubsystem::AutoSave(const FString& Reason, FText& OutMessage)
{
	const FString Slot = TricitySaveSlots::PickAutoSlot(ListSlots(), GetDefault<UTricitySaveLoadSettings>()->AutoSlotCount);
	const bool bOk = SaveToSlot(Slot, ETricitySaveKind::Auto, OutMessage);
	UE_LOG(LogTricitySave, Display, TEXT("[TricitySave] autosave (%s) -> %s: %s"), *Reason, *Slot, bOk ? TEXT("ok") : *OutMessage.ToString());
	return bOk;
}

// ------------------------------------------------------------------------------------------------ slots

FString UTricitySaveSubsystem::GetSaveDirectory() const
{
	return FPaths::ProjectSavedDir() / TEXT("SaveGames") / GetDefault<UTricitySaveLoadSettings>()->SaveFolderName;
}

int32 UTricitySaveSubsystem::GetManualSlotCount() const
{
	return GetDefault<UTricitySaveLoadSettings>()->ManualSlotCount;
}

void UTricitySaveSubsystem::InvalidateSlotCache(const FString& SlotName) const
{
	SlotCache.Remove(SlotName);
}

bool UTricitySaveSubsystem::GetSlotInfo(const FString& SlotName, FTricitySlotInfo& Out) const
{
	IFileManager& FileManager = IFileManager::Get();
	const FString Directory = GetSaveDirectory();
	const FString Path = Directory / (SlotName + TEXT(".sav"));
	const int64 Size = FileManager.FileSize(*Path);
	if (Size < 0 && FileManager.FileSize(*(Path + TEXT(".bak"))) < 0)
	{
		SlotCache.Remove(SlotName);
		return false;
	}
	const FDateTime Time = FileManager.GetTimeStamp(*Path);
	if (const FCachedSlot* Cached = SlotCache.Find(SlotName))
	{
		if (Cached->FileSize == Size && Cached->FileTime == Time)
		{
			Out = Cached->Info;
			return true;
		}
	}

	FTricitySlotInfo Info;
	Info.SlotName = SlotName;
	bool bFromBackup = false;
	FString Problem;
	if (const UTricityGameSave* Save = ReadSlotFile(Directory, SlotName, bFromBackup, Problem))
	{
		Info.Header = Save->Header;
		Info.bValid = true;
		Info.bFromBackup = bFromBackup;
	}
	Info.Problem = Problem;
	FCachedSlot& Entry = SlotCache.FindOrAdd(SlotName);
	Entry.FileTime = Time;
	Entry.FileSize = Size;
	Entry.Info = Info;
	Out = MoveTemp(Info);
	return true;
}

TArray<FTricitySlotInfo> UTricitySaveSubsystem::ListSlots() const
{
	TArray<FTricitySlotInfo> Out;
	TArray<FString> Files;
	IFileManager::Get().FindFiles(Files, *(GetSaveDirectory() / TEXT("*.sav")), true, false);
	for (const FString& File : Files)
	{
		if (!File.EndsWith(TEXT(".sav")))
		{
			continue;   // Windows wildcards also match longer extensions
		}
		FTricitySlotInfo Info;
		if (GetSlotInfo(FPaths::GetBaseFilename(File), Info))
		{
			Out.Add(MoveTemp(Info));
		}
	}
	Out.Sort([](const FTricitySlotInfo& A, const FTricitySlotInfo& B)
	{
		if (A.bValid != B.bValid)
		{
			return A.bValid;
		}
		return A.Header.SavedAtUtc > B.Header.SavedAtUtc;
	});
	return Out;
}

bool UTricitySaveSubsystem::FindLatestSlot(FTricitySlotInfo& Out) const
{
	for (const FTricitySlotInfo& Info : ListSlots())
	{
		if (Info.bValid)
		{
			Out = Info;
			return true;
		}
	}
	return false;
}

bool UTricitySaveSubsystem::HasAnySave() const
{
	FTricitySlotInfo Unused;
	return FindLatestSlot(Unused);
}

bool UTricitySaveSubsystem::DeleteSlot(const FString& SlotName)
{
	if (!TricitySaveSlots::IsValidSlotName(SlotName))
	{
		return false;
	}
	IFileManager& FileManager = IFileManager::Get();
	const FString Path = GetSaveDirectory() / (SlotName + TEXT(".sav"));
	bool bDeleted = false;
	for (const FString& Candidate : { Path, Path + TEXT(".bak"), Path + TEXT(".tmp") })
	{
		if (FileManager.FileExists(*Candidate))
		{
			bDeleted |= FileManager.Delete(*Candidate, false, true, true);
		}
	}
	InvalidateSlotCache(SlotName);
	UE_LOG(LogTricitySave, Display, TEXT("[TricitySave] delete %s: %s"), *SlotName, bDeleted ? TEXT("ok") : TEXT("nothing to delete"));
	return bDeleted;
}

// ------------------------------------------------------------------------------------------------ loading

bool UTricitySaveSubsystem::LoadSlot(const FString& SlotName, FText& OutMessage)
{
	bool bFromBackup = false;
	FString Problem;
	UTricityGameSave* Save = ReadSlotFile(GetSaveDirectory(), SlotName, bFromBackup, Problem);
	if (!Save)
	{
		OutMessage = FText::Format(LOCTEXT("LoadUnreadable", "That save can't be read ({0})."), FText::FromString(Problem));
		UE_LOG(LogTricitySave, Warning, TEXT("[TricitySave] load %s failed: %s"), *SlotName, *Problem);
		return false;
	}
	if (!FPackageName::DoesPackageExist(Save->Header.MapPackage))
	{
		OutMessage = FText::Format(LOCTEXT("LoadNoMap", "The saved map {0} isn't in this build."), FText::FromString(Save->Header.MapPackage));
		return false;
	}
	if (bFromBackup)
	{
		UE_LOG(LogTricitySave, Warning, TEXT("[TricitySave] %s: main file damaged (%s); loading the backup copy"), *SlotName, *Problem);
	}
	return TravelToPayload(Save, Save->Header.PlaceName.IsEmpty() ? FString(TEXT("Tricity")) : Save->Header.PlaceName, OutMessage);
}

bool UTricitySaveSubsystem::QuickLoad(FText& OutMessage)
{
	return LoadSlot(TricitySaveSlots::Quick, OutMessage);
}

bool UTricitySaveSubsystem::StartNewGame(const FTricityNewGameRequest& Request, FText& OutMessage)
{
	if (Request.MapPackage.IsEmpty() || !FPackageName::DoesPackageExist(Request.MapPackage))
	{
		OutMessage = FText::Format(LOCTEXT("NewGameNoMap", "The map {0} isn't in this build."), FText::FromString(Request.MapPackage));
		return false;
	}
	UTricityGameSave* Payload = NewObject<UTricityGameSave>(this);
	FTricitySaveHeader& Header = Payload->Header;
	Header.SchemaVersion = UTricityGameSave::CurrentSchemaVersion;
	Header.Kind = ETricitySaveKind::NewGame;
	Header.PlayMode = Request.PlayMode;
	Header.MapPackage = Request.MapPackage;
	Header.TravelOptions = Request.TravelOptions;
	Header.TimeOfDayHours = Request.TimeOfDayHours;
	Header.WeatherName = Request.Weather;
	Header.ChapterId = Request.ChapterId;
	Header.SavedAtUtc = FDateTime::UtcNow();
	Header.BuildVersion = FApp::GetBuildVersion();
	Payload->SetNewGameRequest(Request);
	Payload->Seal();
	UE_LOG(LogTricitySave, Display, TEXT("[TricitySave] new %s game: start %s at %s, weather %s, chapter %s, intro comic %s"),
		Request.PlayMode == ETricityPlayMode::Story ? TEXT("story") : TEXT("free roam"), *Request.StartId,
		*TricitySaveSubsystemPrivate::FormatHours(Request.TimeOfDayHours), *Request.Weather, *Request.ChapterId, *Request.IntroComicId);
	return TravelToPayload(Payload, Request.DisplayName.IsEmpty() ? FString(TEXT("New game")) : Request.DisplayName, OutMessage);
}

bool UTricitySaveSubsystem::TravelToPayload(UTricityGameSave* Payload, const FString& DisplayName, FText& OutMessage)
{
	const FString Url = TricitySaveSubsystemPrivate::MakeTravelUrl(Payload->Header.MapPackage, Payload->Header.TravelOptions);
	PendingPayload = Payload;
	bool bOk = false;
	if (TravelHandler.IsBound())
	{
		bOk = TravelHandler.Execute(Url, DisplayName);
	}
	else if (UWorld* World = GetTickableGameObjectWorld())
	{
		FString Package;
		FString Options;
		if (!Url.Split(TEXT("?"), &Package, &Options))
		{
			Package = Url;
		}
		UGameplayStatics::OpenLevel(World, FName(*Package), true, Options);
		bOk = true;
	}
	if (!bOk)
	{
		PendingPayload = nullptr;
		OutMessage = LOCTEXT("TravelFailed", "Couldn't open the map right now. Try again in a moment.");
		UE_LOG(LogTricitySave, Warning, TEXT("[TricitySave] travel to %s refused"), *Url);
		return false;
	}
	OutMessage = FText::Format(LOCTEXT("Travelling", "Loading {0}"), FText::FromString(DisplayName));
	UE_LOG(LogTricitySave, Display, TEXT("[TricitySave] travelling to %s for %s payload"), *Url, *TricitySaveSlots::DescribeKind(Payload->Header.Kind).ToString());
	return true;
}

UTricityGameSave* UTricitySaveSubsystem::TakePendingPayload(const UWorld& World)
{
	if (!PendingPayload)
	{
		return nullptr;
	}
	UTricityGameSave* Payload = PendingPayload;
	PendingPayload = nullptr;
	const FString WorldPackage = UWorld::RemovePIEPrefix(World.GetOutermost()->GetName());
	if (!World.URL.HasOption(TEXT("TricityRestore")) || !WorldPackage.Equals(Payload->Header.MapPackage, ESearchCase::IgnoreCase))
	{
		UE_LOG(LogTricitySave, Warning, TEXT("[TricitySave] dropping the payload for %s: world %s was not opened for it"),
			*Payload->Header.MapPackage, *WorldPackage);
		return nullptr;
	}
	return Payload;
}

void UTricitySaveSubsystem::NotifyRestoreFinished(bool bOk, const UTricityGameSave& Payload)
{
	bSessionActive = true;
	PlayMode = Payload.Header.PlayMode;
	PlayTimeSeconds = Payload.IsNewGame() ? 0.0 : Payload.Header.PlayTimeSeconds;
	SecondsSinceSave = 0.0;
	OnRestoreFinished.Broadcast(bOk, &Payload);
}

// ------------------------------------------------------------------------------------------------ file format

bool UTricitySaveSubsystem::SerializePayload(UTricityGameSave& Save, TArray<uint8>& OutBytes)
{
	OutBytes.Reset();
	return UGameplayStatics::SaveGameToMemory(&Save, OutBytes) && OutBytes.Num() > 0;
}

UTricityGameSave* UTricitySaveSubsystem::DeserializePayload(const TArray<uint8>& Bytes, FString& OutProblem)
{
	// "GVAS": the engine's save game header tag
	if (Bytes.Num() < 32 || Bytes[0] != 'G' || Bytes[1] != 'V' || Bytes[2] != 'A' || Bytes[3] != 'S')
	{
		OutProblem = TEXT("not a save file");
		return nullptr;
	}
	UTricityGameSave* Save = Cast<UTricityGameSave>(UGameplayStatics::LoadGameFromMemory(Bytes));
	if (!Save)
	{
		OutProblem = TEXT("not a Tricity save");
		return nullptr;
	}
	if (Save->Header.SchemaVersion > UTricityGameSave::CurrentSchemaVersion)
	{
		OutProblem = TEXT("made by a newer version of the game");
		return nullptr;
	}
	if (!Save->IsIntact())
	{
		OutProblem = TEXT("checksum mismatch");
		return nullptr;
	}
	return Save;
}

bool UTricitySaveSubsystem::WriteSlotFileAtomic(const FString& Directory, const FString& SlotName, const TArray<uint8>& Bytes, FString& OutProblem)
{
	IFileManager& FileManager = IFileManager::Get();
	FileManager.MakeDirectory(*Directory, true);
	const FString Main = Directory / (SlotName + TEXT(".sav"));
	const FString Temp = Main + TEXT(".tmp");
	const FString Backup = Main + TEXT(".bak");

	if (!FFileHelper::SaveArrayToFile(Bytes, *Temp))
	{
		OutProblem = TEXT("the temporary file couldn't be written");
		return false;
	}
	TArray<uint8> Check;
	if (!FFileHelper::LoadFileToArray(Check, *Temp) || Check != Bytes)
	{
		FileManager.Delete(*Temp, false, true, true);
		OutProblem = TEXT("the temporary file didn't read back correctly");
		return false;
	}

	if (FileManager.FileExists(*Main))
	{
		// only a good previous file becomes the backup; a damaged one must not replace an older good backup
		FString MainProblem;
		if (TricitySaveSubsystemPrivate::ReadOneFile(Main, MainProblem))
		{
			if (!FileManager.Move(*Backup, *Main, true, true))
			{
				FileManager.Delete(*Temp, false, true, true);
				OutProblem = TEXT("the previous save couldn't be kept as a backup");
				return false;
			}
		}
		else
		{
			FileManager.Delete(*Main, false, true, true);
		}
	}
	if (!FileManager.Move(*Main, *Temp, true, true))
	{
		if (FileManager.FileExists(*Backup) && !FileManager.FileExists(*Main))
		{
			FileManager.Copy(*Main, *Backup);
		}
		OutProblem = TEXT("the save file couldn't be replaced");
		return false;
	}
	return true;
}

UTricityGameSave* UTricitySaveSubsystem::ReadSlotFile(const FString& Directory, const FString& SlotName, bool& bOutFromBackup, FString& OutProblem)
{
	bOutFromBackup = false;
	OutProblem.Reset();
	const FString Main = Directory / (SlotName + TEXT(".sav"));
	FString MainProblem;
	if (UTricityGameSave* Save = TricitySaveSubsystemPrivate::ReadOneFile(Main, MainProblem))
	{
		return Save;
	}
	FString BackupProblem;
	if (UTricityGameSave* Save = TricitySaveSubsystemPrivate::ReadOneFile(Main + TEXT(".bak"), BackupProblem))
	{
		bOutFromBackup = true;
		OutProblem = MainProblem;
		return Save;
	}
	OutProblem = MainProblem;
	return nullptr;
}

// ------------------------------------------------------------------------------------------------ console

void UTricitySaveSubsystem::RegisterConsoleCommands()
{
	IConsoleManager& Console = IConsoleManager::Get();
	if (Console.FindConsoleObject(TEXT("tricity.save.list")))
	{
		return;   // another game instance (PIE client) already owns them
	}
	auto Add = [this, &Console](const TCHAR* Name, const TCHAR* Help, TFunction<void(UTricitySaveSubsystem&, const TArray<FString>&)> Fn)
	{
		TWeakObjectPtr<UTricitySaveSubsystem> Weak(this);
		ConsoleCommands.Add(Console.RegisterConsoleCommand(Name, Help,
			FConsoleCommandWithArgsDelegate::CreateLambda([Weak, Fn](const TArray<FString>& Args)
			{
				if (UTricitySaveSubsystem* Self = Weak.Get())
				{
					Fn(*Self, Args);
				}
			}), ECVF_Default));
	};
	auto Report = [](const TCHAR* What, bool bOk, const FText& Message)
	{
		UE_LOG(LogTricitySave, Display, TEXT("[TricitySave] %s: %s %s"), What, bOk ? TEXT("ok") : TEXT("refused"), *Message.ToString());
	};

	Add(TEXT("tricity.save.list"), TEXT("List Tricity save slots, newest first"), [](UTricitySaveSubsystem& Self, const TArray<FString>&)
	{
		const TArray<FTricitySlotInfo> Slots = Self.ListSlots();
		UE_LOG(LogTricitySave, Display, TEXT("[TricitySave] %d slot(s) in %s"), Slots.Num(), *FPaths::ConvertRelativePathToFull(Self.GetSaveDirectory()));
		for (const FTricitySlotInfo& Info : Slots)
		{
			const FTricitySaveHeader& H = Info.Header;
			UE_LOG(LogTricitySave, Display, TEXT("[TricitySave]   %-11s %s | %s | %s %s | %s | %s | played %.0f min%s%s"),
				*Info.SlotName, Info.bValid ? *TricitySaveSlots::DescribeKind(H.Kind).ToString() : TEXT("DAMAGED"),
				H.PlayMode == ETricityPlayMode::Story ? TEXT("story") : TEXT("free roam"), *TricitySaveSubsystemPrivate::FormatHours(H.TimeOfDayHours),
				*H.WeatherName, *H.PlaceName, *H.SavedAtUtc.ToString(), H.PlayTimeSeconds / 60.0,
				Info.bFromBackup ? TEXT(" (from backup)") : TEXT(""), Info.Problem.IsEmpty() ? TEXT("") : *(TEXT(" problem: ") + Info.Problem));
		}
	});
	Add(TEXT("tricity.save.save"), TEXT("tricity.save.save [slot]: save to a slot (default manual_01)"), [Report](UTricitySaveSubsystem& Self, const TArray<FString>& Args)
	{
		FText Message;
		const bool bOk = Self.SaveToSlot(Args.Num() > 0 ? Args[0] : TricitySaveSlots::Manual(1), ETricitySaveKind::Manual, Message);
		Report(TEXT("save"), bOk, Message);
	});
	Add(TEXT("tricity.save.quick"), TEXT("Quick save"), [Report](UTricitySaveSubsystem& Self, const TArray<FString>&)
	{
		FText Message;
		const bool bOk = Self.QuickSave(Message);
		Report(TEXT("quick save"), bOk, Message);
	});
	Add(TEXT("tricity.save.auto"), TEXT("Write the next autosave slot"), [Report](UTricitySaveSubsystem& Self, const TArray<FString>&)
	{
		FText Message;
		const bool bOk = Self.AutoSave(TEXT("console"), Message);
		Report(TEXT("autosave"), bOk, Message);
	});
	Add(TEXT("tricity.save.load"), TEXT("tricity.save.load <slot>: load a slot"), [Report](UTricitySaveSubsystem& Self, const TArray<FString>& Args)
	{
		FTricitySlotInfo Latest;
		const FString Slot = Args.Num() > 0 ? Args[0] : (Self.FindLatestSlot(Latest) ? Latest.SlotName : FString());
		FText Message;
		const bool bOk = !Slot.IsEmpty() && Self.LoadSlot(Slot, Message);
		Report(TEXT("load"), bOk, Message);
	});
	Add(TEXT("tricity.save.quickload"), TEXT("Load the quick save"), [Report](UTricitySaveSubsystem& Self, const TArray<FString>&)
	{
		FText Message;
		const bool bOk = Self.QuickLoad(Message);
		Report(TEXT("quick load"), bOk, Message);
	});
	Add(TEXT("tricity.save.delete"), TEXT("tricity.save.delete <slot>: delete a slot and its backup"), [](UTricitySaveSubsystem& Self, const TArray<FString>& Args)
	{
		if (Args.Num() > 0)
		{
			Self.DeleteSlot(Args[0]);
		}
	});
	Add(TEXT("tricity.save.dump"), TEXT("tricity.save.dump <slot>: print a slot's header and sections"), [](UTricitySaveSubsystem& Self, const TArray<FString>& Args)
	{
		if (Args.Num() == 0)
		{
			return;
		}
		bool bFromBackup = false;
		FString Problem;
		const UTricityGameSave* Save = ReadSlotFile(Self.GetSaveDirectory(), Args[0], bFromBackup, Problem);
		if (!Save)
		{
			UE_LOG(LogTricitySave, Display, TEXT("[TricitySave] %s: %s"), *Args[0], *Problem);
			return;
		}
		const FTricitySaveHeader& H = Save->Header;
		UE_LOG(LogTricitySave, Display, TEXT("[TricitySave] %s%s: schema %d, %s, map %s, place \"%s\", chapter %s, %s %s, crc %08x, options [%s]"),
			*Args[0], bFromBackup ? TEXT(" (backup)") : TEXT(""), H.SchemaVersion, *TricitySaveSlots::DescribeKind(H.Kind).ToString(), *H.MapPackage,
			*H.PlaceName, *H.ChapterId, *TricitySaveSubsystemPrivate::FormatHours(H.TimeOfDayHours), *H.WeatherName, H.PayloadCrc,
			*FString::Join(H.TravelOptions, TEXT(", ")));
		for (const TPair<FName, FTricitySaveSection>& Pair : Save->Sections)
		{
			UE_LOG(LogTricitySave, Display, TEXT("[TricitySave]   %s v%d %s"), *Pair.Key.ToString(), Pair.Value.Version, *Pair.Value.Json);
		}
	});
}

void UTricitySaveSubsystem::UnregisterConsoleCommands()
{
	for (IConsoleObject* Command : ConsoleCommands)
	{
		if (Command)
		{
			IConsoleManager::Get().UnregisterConsoleObject(Command);
		}
	}
	ConsoleCommands.Reset();
}

#undef LOCTEXT_NAMESPACE
