#pragma once
#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Interfaces/OnlineSessionInterface.h"
#include "OnlineSessionSettings.h"
#include "TricitySessionSubsystem.generated.h"

UENUM(BlueprintType)
enum class ETricitySessionBackend : uint8
{
	LAN_NullSubsystem,
	EOS_OnlineSubsystem
};

USTRUCT(BlueprintType)
struct TRICITYNETWORK_API FTricityDiscoveredSession
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) int32 SearchIndex = -1;
	UPROPERTY(BlueprintReadOnly) FString SessionName;
	UPROPERTY(BlueprintReadOnly) FString HostPlayerName;
	UPROPERTY(BlueprintReadOnly) FString MapName;
	UPROPERTY(BlueprintReadOnly) int32 OpenSlots = 0;
	UPROPERTY(BlueprintReadOnly) int32 MaxSlots = 0;
	UPROPERTY(BlueprintReadOnly) int32 PingMs = 0;
	UPROPERTY(BlueprintReadOnly) bool bIsLAN = true;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnTricitySessionStatusChanged, bool, bSuccess, const FString&, StatusMessage);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnTricitySessionsDiscovered, const TArray<FTricityDiscoveredSession>&, Sessions);

/**
 * Manages UE 5.3.2 Listen Server & Online Sessions:
 * - LAN Host / Find / Join / Direct IP / Disconnect / Reconnect via OnlineSubsystemNull (zero credentials needed)
 * - UE 5.3.2 OnlineSubsystemEOS Lobby/Session readiness & honest credential gate (NEVER fabricates EOS IDs)
 */
UCLASS()
class TRICITYNETWORK_API UTricitySessionSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	UFUNCTION(BlueprintCallable, Category = "Tricity|Session")
	bool HostLANSession(const FString& MapPath = TEXT("/Game/Tricity_UT/Simulation/Tricity_NetworkLab"), const FString& SessionLabel = TEXT("Tricity Sector 82A LAN"), int32 MaxPlayers = 8);

	UFUNCTION(BlueprintCallable, Category = "Tricity|Session")
	bool FindLANSessions(int32 MaxResults = 20);

	UFUNCTION(BlueprintCallable, Category = "Tricity|Session")
	bool JoinDiscoveredSession(int32 SearchIndex);

	UFUNCTION(BlueprintCallable, Category = "Tricity|Session")
	bool JoinDirectIP(const FString& HostAddressAndPort = TEXT("127.0.0.1:7777"));

	UFUNCTION(BlueprintCallable, Category = "Tricity|Session")
	bool DisconnectSession(const FString& ReturnMapPath = TEXT("/Game/Tricity_UT/Simulation/Tricity_NetworkLab"));

	UFUNCTION(BlueprintCallable, Category = "Tricity|Session")
	bool ReconnectLastSession();

	// ---- EOS Online Services Interface (UE 5.3.2 OnlineSubsystemEOS) ----
	UFUNCTION(BlueprintPure, Category = "Tricity|EOS")
	bool IsEOSConfigured() const;

	UFUNCTION(BlueprintPure, Category = "Tricity|EOS")
	FString GetOnlineBackendDiagnostic() const;

	UFUNCTION(BlueprintCallable, Category = "Tricity|EOS")
	bool TryEOSLoginAndHostLobby(const FString& MapPath, const FString& LobbyName, int32 MaxPlayers = 8);

	UFUNCTION(BlueprintCallable, Category = "Tricity|EOS")
	bool ShowEOSInviteOverlay();

	// ---- Read-Only State ----
	UFUNCTION(BlueprintPure, Category = "Tricity|Session")
	const TArray<FTricityDiscoveredSession>& GetDiscoveredSessions() const { return CachedSessions; }

	UFUNCTION(BlueprintPure, Category = "Tricity|Session")
	FString GetLastStatusMessage() const { return LastStatusMessage; }

	UFUNCTION(BlueprintPure, Category = "Tricity|Session")
	FString GetLastConnectedAddress() const { return LastConnectedAddress; }

	UFUNCTION(BlueprintPure, Category = "Tricity|Session")
	bool HasActiveSession() const { return bHasActiveSession; }

	UPROPERTY(BlueprintAssignable, Category = "Tricity|Session")
	FOnTricitySessionStatusChanged OnSessionStatusChanged;

	UPROPERTY(BlueprintAssignable, Category = "Tricity|Session")
	FOnTricitySessionsDiscovered OnSessionsDiscovered;

private:
	IOnlineSessionPtr GetSessionInterface(ETricitySessionBackend Backend) const;
	void HandleCreateSessionComplete(FName SessionName, bool bWasSuccessful);
	void HandleFindSessionsComplete(bool bWasSuccessful);
	void HandleJoinSessionComplete(FName SessionName, EOnJoinSessionCompleteResult::Type Result);
	void HandleDestroySessionComplete(FName SessionName, bool bWasSuccessful);

	TSharedPtr<FOnlineSessionSearch> LastSessionSearch;
	TArray<FTricityDiscoveredSession> CachedSessions;
	FString PendingHostMapPath;
	FString PendingReturnMapPath;
	FString LastConnectedAddress = TEXT("127.0.0.1:7777");
	FString LastStatusMessage = TEXT("Idle (LAN OnlineSubsystemNull Ready)");
	bool bHasActiveSession = false;
	bool bPendingHostAfterDestroy = false;
	FString PendingHostSessionLabel;
	int32 PendingHostMaxPlayers = 8;

	FDelegateHandle CreateCompleteHandle;
	FDelegateHandle FindCompleteHandle;
	FDelegateHandle JoinCompleteHandle;
	FDelegateHandle DestroyCompleteHandle;
};
