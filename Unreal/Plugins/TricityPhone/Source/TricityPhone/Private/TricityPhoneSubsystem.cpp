#include "TricityPhoneSubsystem.h"
#include "TricityUIManagerSubsystem.h"
#include "Engine/GameInstance.h"
#include "HAL/PlatformTime.h"
#include "Misc/Guid.h"

void UTricityPhoneSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (IsRunningDedicatedServer())
	{
		return;
	}
	Contacts = {
		{ TEXT("npc_raghav"), TEXT("@raghav_chd"), TEXT("Raghav Malhotra"), TEXT("Contact · NPC"), true, true },
		{ TEXT("npc_rohan_pg"), TEXT("@rohan_pg82a"), TEXT("Rohan (PG Caretaker)"), TEXT("Sector 82A PG"), true, true },
		{ TEXT("plr_kabir"), TEXT("@kabir_chd"), TEXT("Kabir (Chandigarh)"), TEXT("Player · Sector 17"), false, true },
		{ TEXT("npc_mechanic"), TEXT("@gagan_motors"), TEXT("Gagan Motors"), TEXT("Roadside Recovery"), true, true }
	};
	Messages = {
		{ TEXT("Rohan (PG Caretaker)"), TEXT("npc_rohan_pg"), TEXT("Room 101 key is on the table. Sector 82A gate closes at 11 PM."), TEXT("18:32"), true },
		{ TEXT("Raghav Malhotra"), TEXT("npc_raghav"), TEXT("Meet near Sector 82A avenue or Sukhna promenade once your car is ready."), TEXT("18:45"), true }
	};
}

void UTricityPhoneSubsystem::OpenPhone(ETricityPhoneApp InitialApp)
{
	if (IsRunningDedicatedServer()) return;
	bPhoneOpen = true;
	ActiveApp = InitialApp;
	if (auto* UI = GetGameInstance() ? GetGameInstance()->GetSubsystem<UTricityUIManagerSubsystem>() : nullptr)
		UI->SetLayerVisible(ETricityUILayer::PhoneOverlay, true);
}

void UTricityPhoneSubsystem::ClosePhone()
{
	if (IsRunningDedicatedServer()) return;
	bPhoneOpen = false;
	if (auto* UI = GetGameInstance() ? GetGameInstance()->GetSubsystem<UTricityUIManagerSubsystem>() : nullptr)
		UI->SetLayerVisible(ETricityUILayer::PhoneOverlay, false);
}

FString UTricityPhoneSubsystem::StartOutgoingCall(const FString& TargetHandle)
{
	ActiveCall = tricity::domain::CallSession{};
	ActiveCall.call_id = TCHAR_TO_UTF8(*FGuid::NewGuid().ToString(EGuidFormats::DigitsWithHyphens));
	ActiveCallPeerName = TargetHandle;
	ActiveCallPeerRole = TEXT("Contact");
	for (const auto& C : Contacts)
	{
		if (C.Handle == TargetHandle || C.ContactId == TargetHandle || C.DisplayName == TargetHandle)
		{
			ActiveCallPeerName = C.DisplayName;
			ActiveCallPeerRole = C.RoleLabel;
			break;
		}
	}
	ActiveCall.Transition(tricity::domain::CallState::Ringing);
	ActiveCall.Transition(tricity::domain::CallState::Accepted);
	ActiveCall.Transition(tricity::domain::CallState::Connecting);
	ActiveCall.Transition(tricity::domain::CallState::Connected);
	CallConnectedPlatformSec = FPlatformTime::Seconds();
	const FString Id = UTF8_TO_TCHAR(ActiveCall.call_id.c_str());
	OnCallStateChanged.Broadcast(Id, ETricityCallLifecycleState::Connected);
	return Id;
}

bool UTricityPhoneSubsystem::SimulateIncomingCall(const FString& CallerName, const FString& CallerRole)
{
	ActiveCall = tricity::domain::CallSession{};
	ActiveCall.call_id = TCHAR_TO_UTF8(*FGuid::NewGuid().ToString(EGuidFormats::DigitsWithHyphens));
	ActiveCallPeerName = CallerName;
	ActiveCallPeerRole = CallerRole;
	if (!ActiveCall.Transition(tricity::domain::CallState::Ringing)) return false;
	OnCallStateChanged.Broadcast(UTF8_TO_TCHAR(ActiveCall.call_id.c_str()), ETricityCallLifecycleState::Ringing);
	return true;
}

bool UTricityPhoneSubsystem::AcceptIncomingCall()
{
	if (!ActiveCall.Transition(tricity::domain::CallState::Accepted)) return false;
	ActiveCall.Transition(tricity::domain::CallState::Connecting);
	ActiveCall.Transition(tricity::domain::CallState::Connected);
	CallConnectedPlatformSec = FPlatformTime::Seconds();
	OnCallStateChanged.Broadcast(UTF8_TO_TCHAR(ActiveCall.call_id.c_str()), ETricityCallLifecycleState::Connected);
	return true;
}

bool UTricityPhoneSubsystem::RejectOrEndCall()
{
	const bool bOk = ActiveCall.Transition(tricity::domain::CallState::Ended);
	if (bOk)
	{
		CallConnectedPlatformSec = 0.0;
		OnCallStateChanged.Broadcast(UTF8_TO_TCHAR(ActiveCall.call_id.c_str()), ETricityCallLifecycleState::Ended);
	}
	return bOk;
}

bool UTricityPhoneSubsystem::RequestDeviceHandoff(const FString& TargetEndpoint, const FString& HandoffToken)
{
	return ActiveCall.BeginHandoff(TCHAR_TO_UTF8(*TargetEndpoint), TCHAR_TO_UTF8(*HandoffToken));
}

bool UTricityPhoneSubsystem::CompleteDeviceHandoff(const FString& HandoffToken, bool bTargetJoinedOk)
{
	const bool bOk = ActiveCall.CompleteHandoff(TCHAR_TO_UTF8(*HandoffToken), bTargetJoinedOk);
	CompanionStatusText = bOk ? TEXT("Active Call Handed Off -> Android Companion") : TEXT("Handoff Rolled Back -> PC Audio Active");
	return bOk;
}

void UTricityPhoneSubsystem::SendMessageToContact(const FString& PeerId, const FString& Body)
{
	if (Body.IsEmpty()) return;
	Messages.Add({ TEXT("You"), PeerId, Body, TEXT("Now"), false });
	if (PeerId.StartsWith(TEXT("npc_")))
	{
		Messages.Add({ PeerId, PeerId, GetOfflineNpcScriptedReply(PeerId, Body), TEXT("Now"), true });
	}
}

ETricityCallLifecycleState UTricityPhoneSubsystem::GetActiveCallState() const
{
	return static_cast<ETricityCallLifecycleState>(ActiveCall.state);
}

FString UTricityPhoneSubsystem::GetActiveEndpoint() const
{
	return UTF8_TO_TCHAR(ActiveCall.active_endpoint.c_str());
}

float UTricityPhoneSubsystem::GetActiveCallElapsedSec() const
{
	if (ActiveCall.state != tricity::domain::CallState::Connected || CallConnectedPlatformSec <= 0.0)
	{
		return 0.0f;
	}
	return static_cast<float>(FMath::Max(0.0, FPlatformTime::Seconds() - CallConnectedPlatformSec));
}

FString UTricityPhoneSubsystem::GetOfflineNpcScriptedReply(const FString& NpcId, const FString& PlayerUtterance) const
{
	if (NpcId == TEXT("npc_rohan_pg"))
		return TEXT("Sat Sri Akal! Room 101 key is on your desk in Sector 82A PG. Gate closes at 11 PM, message me if you are driving back late from Sukhna.");
	if (NpcId == TEXT("npc_raghav"))
		return TEXT("Sukhna promenade looks clear this evening. Keep your Vektor P9 holstered unless you are inside the lab range.");
	return TEXT("Tricity offline assistant: network gateway disconnected; scripted fallback active.");
}
