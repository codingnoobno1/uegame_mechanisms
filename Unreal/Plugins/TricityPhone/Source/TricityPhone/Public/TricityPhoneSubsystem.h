#pragma once
#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "TricityDomainKernel.h"
#include "TricityPhoneSubsystem.generated.h"

UENUM(BlueprintType)
enum class ETricityPhoneApp : uint8
{
	Home, Contacts, Dialer, Calls, RecentCalls, Messages, Map, Missions, VehicleInfo, PlayerProfile, Accommodation, Settings
};

UENUM(BlueprintType)
enum class ETricityCallLifecycleState : uint8
{
	Created, Ringing, Accepted, Connecting, Connected, Reconnecting, Ended, Rejected, Missed, Failed
};

USTRUCT(BlueprintType)
struct TRICITYPHONE_API FTricityPhoneContact
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) FString ContactId;
	UPROPERTY(BlueprintReadOnly) FString Handle;
	UPROPERTY(BlueprintReadOnly) FString DisplayName;
	UPROPERTY(BlueprintReadOnly) FString RoleLabel;
	UPROPERTY(BlueprintReadOnly) bool bIsNpc = false;
	UPROPERTY(BlueprintReadOnly) bool bOnline = true;
};

USTRUCT(BlueprintType)
struct TRICITYPHONE_API FTricityPhoneMessage
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) FString SenderName;
	UPROPERTY(BlueprintReadOnly) FString PeerId;
	UPROPERTY(BlueprintReadOnly) FString Body;
	UPROPERTY(BlueprintReadOnly) FString TimestampText;
	UPROPERTY(BlueprintReadOnly) bool bIncoming = true;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnTricityCallStateChanged, const FString&, CallId, ETricityCallLifecycleState, NewState);

UCLASS()
class TRICITYPHONE_API UTricityPhoneSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()
public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	UFUNCTION(BlueprintCallable, Category = "Tricity|Phone") void OpenPhone(ETricityPhoneApp InitialApp = ETricityPhoneApp::Home);
	UFUNCTION(BlueprintCallable, Category = "Tricity|Phone") void ClosePhone();
	UFUNCTION(BlueprintPure, Category = "Tricity|Phone") bool IsPhoneOpen() const { return bPhoneOpen; }
	UFUNCTION(BlueprintPure, Category = "Tricity|Phone") ETricityPhoneApp GetActiveApp() const { return ActiveApp; }
	UFUNCTION(BlueprintCallable, Category = "Tricity|Phone") void SetActiveApp(ETricityPhoneApp NewApp) { ActiveApp = NewApp; }

	UFUNCTION(BlueprintCallable, Category = "Tricity|Phone") FString StartOutgoingCall(const FString& TargetHandle);
	UFUNCTION(BlueprintCallable, Category = "Tricity|Phone") bool SimulateIncomingCall(const FString& CallerName, const FString& CallerRole);
	UFUNCTION(BlueprintCallable, Category = "Tricity|Phone") bool AcceptIncomingCall();
	UFUNCTION(BlueprintCallable, Category = "Tricity|Phone") bool RejectOrEndCall();
	UFUNCTION(BlueprintCallable, Category = "Tricity|Phone") bool RequestDeviceHandoff(const FString& TargetEndpoint, const FString& HandoffToken);
	UFUNCTION(BlueprintCallable, Category = "Tricity|Phone") bool CompleteDeviceHandoff(const FString& HandoffToken, bool bTargetJoinedOk);
	UFUNCTION(BlueprintCallable, Category = "Tricity|Phone") FString GetOfflineNpcScriptedReply(const FString& NpcId, const FString& PlayerUtterance) const;

	UFUNCTION(BlueprintCallable, Category = "Tricity|Phone") void SendMessageToContact(const FString& PeerId, const FString& Body);
	UFUNCTION(BlueprintPure, Category = "Tricity|Phone") const TArray<FTricityPhoneContact>& GetContacts() const { return Contacts; }
	UFUNCTION(BlueprintPure, Category = "Tricity|Phone") const TArray<FTricityPhoneMessage>& GetMessages() const { return Messages; }

	UFUNCTION(BlueprintPure, Category = "Tricity|Phone") ETricityCallLifecycleState GetActiveCallState() const;
	UFUNCTION(BlueprintPure, Category = "Tricity|Phone") FString GetActiveCallPeerName() const { return ActiveCallPeerName; }
	UFUNCTION(BlueprintPure, Category = "Tricity|Phone") FString GetActiveCallPeerRole() const { return ActiveCallPeerRole; }
	UFUNCTION(BlueprintPure, Category = "Tricity|Phone") FString GetActiveEndpoint() const;
	UFUNCTION(BlueprintPure, Category = "Tricity|Phone") float GetActiveCallElapsedSec() const;
	UFUNCTION(BlueprintPure, Category = "Tricity|Phone") FString GetGatewayConnectionStatus() const { return GatewayStatusText; }
	UFUNCTION(BlueprintPure, Category = "Tricity|Phone") FString GetCompanionDeviceStatus() const { return CompanionStatusText; }

	UPROPERTY(BlueprintAssignable, Category = "Tricity|Phone") FOnTricityCallStateChanged OnCallStateChanged;

private:
	bool bPhoneOpen = false;
	ETricityPhoneApp ActiveApp = ETricityPhoneApp::Home;
	tricity::domain::CallSession ActiveCall;
	FString ActiveCallPeerName = TEXT("Raghav Malhotra");
	FString ActiveCallPeerRole = TEXT("Contact · NPC");
	double CallConnectedPlatformSec = 0.0;
	FString GatewayStatusText = TEXT("Offline (Local Scripted Fallback)");
	FString CompanionStatusText = TEXT("Companion Unpaired (Gateway Offline)");

	TArray<FTricityPhoneContact> Contacts;
	TArray<FTricityPhoneMessage> Messages;
};
