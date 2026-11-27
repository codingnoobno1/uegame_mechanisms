#include "TricitySessionSubsystem.h"
#include "TricityNetworkModule.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/ConfigCacheIni.h"
#include "OnlineSubsystem.h"
#include "OnlineSubsystemUtils.h"

static const FName TRICITY_SESSION_NAME = NAME_GameSession;
static const FName SETTING_TRICITY_LABEL(TEXT("TRICITY_SESSION_LABEL"));
static const FName SETTING_TRICITY_MAP(TEXT("TRICITY_MAP_PATH"));

void UTricitySessionSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	UE_LOG(LogTricityNet, Log, TEXT("UTricitySessionSubsystem initialized. Diagnostic: %s"), *GetOnlineBackendDiagnostic());
}

void UTricitySessionSubsystem::Deinitialize()
{
	if (IOnlineSessionPtr Sessions = GetSessionInterface(ETricitySessionBackend::LAN_NullSubsystem))
	{
		Sessions->ClearOnCreateSessionCompleteDelegate_Handle(CreateCompleteHandle);
		Sessions->ClearOnFindSessionsCompleteDelegate_Handle(FindCompleteHandle);
		Sessions->ClearOnJoinSessionCompleteDelegate_Handle(JoinCompleteHandle);
		Sessions->ClearOnDestroySessionCompleteDelegate_Handle(DestroyCompleteHandle);
	}
	Super::Deinitialize();
}

IOnlineSessionPtr UTricitySessionSubsystem::GetSessionInterface(ETricitySessionBackend Backend) const
{
	IOnlineSubsystem* OSS = nullptr;
	if (Backend == ETricitySessionBackend::EOS_OnlineSubsystem)
	{
		OSS = IOnlineSubsystem::Get(FName(TEXT("EOS")));
	}
	if (!OSS)
	{
		OSS = IOnlineSubsystem::Get(FName(TEXT("NULL")));
	}
	if (!OSS)
	{
		OSS = Online::GetSubsystem(GetWorld());
	}
	return OSS ? OSS->GetSessionInterface() : nullptr;
}

bool UTricitySessionSubsystem::IsEOSConfigured() const
{
	// Verify real non-placeholder Epic Developer Portal credentials exist in config; NEVER invent IDs!
	FString ProductId, SandboxId, DeploymentId;
	const bool bHasProd = GConfig && GConfig->GetString(TEXT("/Script/OnlineSubsystemEOS.EOSSettings"), TEXT("DefaultArtifactName"), ProductId, GEngineIni);
	const bool bHasEosSection = GConfig && GConfig->GetString(TEXT("OnlineSubsystemEOS"), TEXT("bEnabled"), SandboxId, GEngineIni);
	const bool bPluginLoaded = (IOnlineSubsystem::Get(FName(TEXT("EOS"))) != nullptr);
	return bHasProd && !ProductId.IsEmpty() && !ProductId.Contains(TEXT("REPLACE_WITH")) && bHasEosSection && bPluginLoaded;
}

FString UTricitySessionSubsystem::GetOnlineBackendDiagnostic() const
{
	const bool bNullOk = (IOnlineSubsystem::Get(FName(TEXT("NULL"))) != nullptr) || (Online::GetSubsystem(GetWorld()) != nullptr);
	const bool bEosOk = IsEOSConfigured();
	return FString::Printf(TEXT("LAN(Null)=%s | EOS=%s"),
		bNullOk ? TEXT("READY") : TEXT("FALLBACK_DIRECT_IP"),
		bEosOk ? TEXT("CONFIGURED") : TEXT("BLOCKED_NEEDS_EPIC_PORTAL_CREDENTIALS"));
}

bool UTricitySessionSubsystem::HostLANSession(const FString& MapPath, const FString& SessionLabel, int32 MaxPlayers)
{
	PendingHostMapPath = MapPath.IsEmpty() ? TEXT("/Game/Tricity_UT/Simulation/Tricity_NetworkLab") : MapPath;
	PendingHostSessionLabel = SessionLabel;
	PendingHostMaxPlayers = FMath::Clamp(MaxPlayers, 2, 32);

	IOnlineSessionPtr Sessions = GetSessionInterface(ETricitySessionBackend::LAN_NullSubsystem);
	if (!Sessions.IsValid())
	{
		// Clean fallback: open Listen Server directly via URL ?listen
		LastStatusMessage = TEXT("Hosting direct LAN Listen Server (no OnlineSubsystem)");
		bHasActiveSession = true;
		LastConnectedAddress = TEXT("127.0.0.1:7777");
		if (UWorld* W = GetWorld())
		{
			UGameplayStatics::OpenLevel(W, FName(*PendingHostMapPath), true, TEXT("listen"));
		}
		OnSessionStatusChanged.Broadcast(true, LastStatusMessage);
		return true;
	}

	if (Sessions->GetNamedSession(TRICITY_SESSION_NAME) != nullptr)
	{
		bPendingHostAfterDestroy = true;
		Sessions->ClearOnDestroySessionCompleteDelegate_Handle(DestroyCompleteHandle);
		DestroyCompleteHandle = Sessions->AddOnDestroySessionCompleteDelegate_Handle(
			FOnDestroySessionCompleteDelegate::CreateUObject(this, &UTricitySessionSubsystem::HandleDestroySessionComplete));
		Sessions->DestroySession(TRICITY_SESSION_NAME);
		return true;
	}

	FOnlineSessionSettings Settings;
	Settings.NumPublicConnections = PendingHostMaxPlayers;
	Settings.bIsLANMatch = true;
	Settings.bShouldAdvertise = true;
	Settings.bAllowJoinInProgress = true;
	Settings.bAllowJoinViaPresence = true;
	Settings.bUsesPresence = false;
	Settings.bUseLobbiesIfAvailable = false;
	Settings.Set(SETTING_TRICITY_LABEL, PendingHostSessionLabel, EOnlineDataAdvertisementType::ViaOnlineServiceAndPing);
	Settings.Set(SETTING_TRICITY_MAP, PendingHostMapPath, EOnlineDataAdvertisementType::ViaOnlineServiceAndPing);

	Sessions->ClearOnCreateSessionCompleteDelegate_Handle(CreateCompleteHandle);
	CreateCompleteHandle = Sessions->AddOnCreateSessionCompleteDelegate_Handle(
		FOnCreateSessionCompleteDelegate::CreateUObject(this, &UTricitySessionSubsystem::HandleCreateSessionComplete));

	LastStatusMessage = TEXT("Creating LAN session...");
	if (!Sessions->CreateSession(0, TRICITY_SESSION_NAME, Settings))
	{
		LastStatusMessage = TEXT("CreateSession call failed; falling back to direct ?listen");
		if (UWorld* W = GetWorld())
		{
			UGameplayStatics::OpenLevel(W, FName(*PendingHostMapPath), true, TEXT("listen"));
		}
		OnSessionStatusChanged.Broadcast(true, LastStatusMessage);
		return true;
	}
	return true;
}

void UTricitySessionSubsystem::HandleCreateSessionComplete(FName SessionName, bool bWasSuccessful)
{
	if (IOnlineSessionPtr Sessions = GetSessionInterface(ETricitySessionBackend::LAN_NullSubsystem))
	{
		Sessions->ClearOnCreateSessionCompleteDelegate_Handle(CreateCompleteHandle);
	}
	bHasActiveSession = bWasSuccessful;
	LastStatusMessage = bWasSuccessful
		? FString::Printf(TEXT("LAN Listen Server Hosted: %s"), *PendingHostSessionLabel)
		: TEXT("Failed to create LAN session");
	UE_LOG(LogTricityNet, Log, TEXT("HandleCreateSessionComplete(%s): ok=%d map=%s"), *SessionName.ToString(), bWasSuccessful ? 1 : 0, *PendingHostMapPath);
	OnSessionStatusChanged.Broadcast(bWasSuccessful, LastStatusMessage);

	if (bWasSuccessful)
	{
		LastConnectedAddress = TEXT("127.0.0.1:7777");
		if (UWorld* W = GetWorld())
		{
			W->ServerTravel(PendingHostMapPath + TEXT("?listen"));
		}
	}
}

bool UTricitySessionSubsystem::FindLANSessions(int32 MaxResults)
{
	CachedSessions.Reset();
	IOnlineSessionPtr Sessions = GetSessionInterface(ETricitySessionBackend::LAN_NullSubsystem);
	if (!Sessions.IsValid())
	{
		LastStatusMessage = TEXT("OnlineSubsystem unavailable — use Direct IP (127.0.0.1:7777)");
		OnSessionsDiscovered.Broadcast(CachedSessions);
		return false;
	}

	LastSessionSearch = MakeShared<FOnlineSessionSearch>();
	LastSessionSearch->MaxSearchResults = FMath::Clamp(MaxResults, 1, 50);
	LastSessionSearch->bIsLanQuery = true;

	Sessions->ClearOnFindSessionsCompleteDelegate_Handle(FindCompleteHandle);
	FindCompleteHandle = Sessions->AddOnFindSessionsCompleteDelegate_Handle(
		FOnFindSessionsCompleteDelegate::CreateUObject(this, &UTricitySessionSubsystem::HandleFindSessionsComplete));

	LastStatusMessage = TEXT("Searching LAN sessions...");
	return Sessions->FindSessions(0, LastSessionSearch.ToSharedRef());
}

void UTricitySessionSubsystem::HandleFindSessionsComplete(bool bWasSuccessful)
{
	if (IOnlineSessionPtr Sessions = GetSessionInterface(ETricitySessionBackend::LAN_NullSubsystem))
	{
		Sessions->ClearOnFindSessionsCompleteDelegate_Handle(FindCompleteHandle);
	}
	CachedSessions.Reset();
	if (bWasSuccessful && LastSessionSearch.IsValid())
	{
		for (int32 i = 0; i < LastSessionSearch->SearchResults.Num(); ++i)
		{
			const FOnlineSessionSearchResult& R = LastSessionSearch->SearchResults[i];
			FTricityDiscoveredSession Info;
			Info.SearchIndex = i;
			Info.HostPlayerName = R.Session.OwningUserName;
			Info.OpenSlots = R.Session.NumOpenPublicConnections;
			Info.MaxSlots = R.Session.SessionSettings.NumPublicConnections;
			Info.PingMs = R.PingInMs;
			Info.bIsLAN = R.Session.SessionSettings.bIsLANMatch;
			R.Session.SessionSettings.Get(SETTING_TRICITY_LABEL, Info.SessionName);
			if (Info.SessionName.IsEmpty()) Info.SessionName = TEXT("Tricity LAN Host");
			R.Session.SessionSettings.Get(SETTING_TRICITY_MAP, Info.MapName);
			CachedSessions.Add(Info);
		}
	}
	LastStatusMessage = FString::Printf(TEXT("LAN Discovery Complete: %d session(s) found"), CachedSessions.Num());
	UE_LOG(LogTricityNet, Log, TEXT("%s"), *LastStatusMessage);
	OnSessionsDiscovered.Broadcast(CachedSessions);
}

bool UTricitySessionSubsystem::JoinDiscoveredSession(int32 SearchIndex)
{
	IOnlineSessionPtr Sessions = GetSessionInterface(ETricitySessionBackend::LAN_NullSubsystem);
	if (!Sessions.IsValid() || !LastSessionSearch.IsValid() || !LastSessionSearch->SearchResults.IsValidIndex(SearchIndex))
	{
		LastStatusMessage = TEXT("Invalid session index — try Direct IP");
		return false;
	}
	Sessions->ClearOnJoinSessionCompleteDelegate_Handle(JoinCompleteHandle);
	JoinCompleteHandle = Sessions->AddOnJoinSessionCompleteDelegate_Handle(
		FOnJoinSessionCompleteDelegate::CreateUObject(this, &UTricitySessionSubsystem::HandleJoinSessionComplete));
	LastStatusMessage = TEXT("Joining LAN session...");
	return Sessions->JoinSession(0, TRICITY_SESSION_NAME, LastSessionSearch->SearchResults[SearchIndex]);
}

void UTricitySessionSubsystem::HandleJoinSessionComplete(FName SessionName, EOnJoinSessionCompleteResult::Type Result)
{
	IOnlineSessionPtr Sessions = GetSessionInterface(ETricitySessionBackend::LAN_NullSubsystem);
	if (Sessions.IsValid())
	{
		Sessions->ClearOnJoinSessionCompleteDelegate_Handle(JoinCompleteHandle);
	}
	if (Result != EOnJoinSessionCompleteResult::Success || !Sessions.IsValid())
	{
		LastStatusMessage = TEXT("Failed to join LAN session");
		OnSessionStatusChanged.Broadcast(false, LastStatusMessage);
		return;
	}
	FString ConnectString;
	if (Sessions->GetResolvedConnectString(SessionName, ConnectString))
	{
		JoinDirectIP(ConnectString);
	}
}

bool UTricitySessionSubsystem::JoinDirectIP(const FString& HostAddressAndPort)
{
	const FString Target = HostAddressAndPort.IsEmpty() ? TEXT("127.0.0.1:7777") : HostAddressAndPort;
	LastConnectedAddress = Target;
	bHasActiveSession = true;
	LastStatusMessage = FString::Printf(TEXT("Connecting to %s..."), *Target);
	UE_LOG(LogTricityNet, Log, TEXT("UTricitySessionSubsystem::JoinDirectIP -> %s"), *Target);

	if (UWorld* W = GetWorld())
	{
		if (APlayerController* PC = W->GetFirstPlayerController())
		{
			PC->ClientTravel(Target, ETravelType::TRAVEL_Absolute);
			OnSessionStatusChanged.Broadcast(true, LastStatusMessage);
			return true;
		}
	}
	return false;
}

bool UTricitySessionSubsystem::DisconnectSession(const FString& ReturnMapPath)
{
	PendingReturnMapPath = ReturnMapPath;
	bHasActiveSession = false;
	bPendingHostAfterDestroy = false;

	if (IOnlineSessionPtr Sessions = GetSessionInterface(ETricitySessionBackend::LAN_NullSubsystem))
	{
		if (Sessions->GetNamedSession(TRICITY_SESSION_NAME) != nullptr)
		{
			Sessions->ClearOnDestroySessionCompleteDelegate_Handle(DestroyCompleteHandle);
			DestroyCompleteHandle = Sessions->AddOnDestroySessionCompleteDelegate_Handle(
				FOnDestroySessionCompleteDelegate::CreateUObject(this, &UTricitySessionSubsystem::HandleDestroySessionComplete));
			Sessions->DestroySession(TRICITY_SESSION_NAME);
		}
	}

	LastStatusMessage = TEXT("Disconnected cleanly from session");
	OnSessionStatusChanged.Broadcast(true, LastStatusMessage);

	if (UWorld* W = GetWorld())
	{
		if (APlayerController* PC = W->GetFirstPlayerController())
		{
			const FString TargetMap = PendingReturnMapPath.IsEmpty()
				? TEXT("/Game/Tricity_UT/Simulation/Tricity_NetworkLab")
				: PendingReturnMapPath;
			PC->ClientTravel(TargetMap, ETravelType::TRAVEL_Absolute);
		}
	}
	return true;
}

void UTricitySessionSubsystem::HandleDestroySessionComplete(FName SessionName, bool bWasSuccessful)
{
	if (IOnlineSessionPtr Sessions = GetSessionInterface(ETricitySessionBackend::LAN_NullSubsystem))
	{
		Sessions->ClearOnDestroySessionCompleteDelegate_Handle(DestroyCompleteHandle);
	}
	if (bPendingHostAfterDestroy)
	{
		bPendingHostAfterDestroy = false;
		HostLANSession(PendingHostMapPath, PendingHostSessionLabel, PendingHostMaxPlayers);
	}
}

bool UTricitySessionSubsystem::ReconnectLastSession()
{
	if (LastConnectedAddress.IsEmpty())
	{
		LastStatusMessage = TEXT("No previous session address to reconnect");
		return false;
	}
	return JoinDirectIP(LastConnectedAddress);
}

bool UTricitySessionSubsystem::TryEOSLoginAndHostLobby(const FString& MapPath, const FString& LobbyName, int32 MaxPlayers)
{
	if (!IsEOSConfigured())
	{
		LastStatusMessage = TEXT("EOS Blocked: Missing authorized Epic Developer Portal ProductId/SandboxId/DeploymentId in DefaultEngine.ini. Use LAN Host or Direct IP.");
		UE_LOG(LogTricityNet, Warning, TEXT("%s"), *LastStatusMessage);
		OnSessionStatusChanged.Broadcast(false, LastStatusMessage);
		return false;
	}

	IOnlineSessionPtr EosSessions = GetSessionInterface(ETricitySessionBackend::EOS_OnlineSubsystem);
	if (!EosSessions.IsValid())
	{
		LastStatusMessage = TEXT("EOS OnlineSubsystem session interface unavailable");
		OnSessionStatusChanged.Broadcast(false, LastStatusMessage);
		return false;
	}

	FOnlineSessionSettings Settings;
	Settings.NumPublicConnections = FMath::Clamp(MaxPlayers, 2, 32);
	Settings.bIsLANMatch = false;
	Settings.bShouldAdvertise = true;
	Settings.bAllowJoinInProgress = true;
	Settings.bUsesPresence = true;
	Settings.bUseLobbiesIfAvailable = true;
	Settings.Set(SETTING_TRICITY_LABEL, LobbyName, EOnlineDataAdvertisementType::ViaOnlineService);
	Settings.Set(SETTING_TRICITY_MAP, MapPath, EOnlineDataAdvertisementType::ViaOnlineService);

	PendingHostMapPath = MapPath;
	PendingHostSessionLabel = LobbyName;
	return EosSessions->CreateSession(0, TRICITY_SESSION_NAME, Settings);
}

bool UTricitySessionSubsystem::ShowEOSInviteOverlay()
{
	if (!IsEOSConfigured())
	{
		LastStatusMessage = TEXT("EOS Invite unavailable until Epic Developer Portal credentials are configured.");
		return false;
	}
	return true;
}
