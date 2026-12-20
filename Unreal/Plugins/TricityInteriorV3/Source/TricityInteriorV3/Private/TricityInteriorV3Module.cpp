#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Modules/ModuleManager.h"
#include "TricityBuildingRegistrySubsystem.h"
#include "TricityInteriorSubsystem.h"
#include "TricityInteriorV3Types.h"
#include "TricityTransitionSubsystem.h"

DEFINE_LOG_CATEGORY(LogTricityInteriorV3);

IMPLEMENT_MODULE(FDefaultModuleImpl, TricityInteriorV3);

namespace
{
	APawn* FirstPlayerPawn(UWorld* World)
	{
		APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		return PC ? PC->GetPawn() : nullptr;
	}

	bool ParsePlacement(const FString& Text, ETricityUnitPlacement& Out)
	{
		if (Text.Equals(TEXT("P"), ESearchCase::IgnoreCase) || Text.Equals(TEXT("Physical"), ESearchCase::IgnoreCase)) { Out = ETricityUnitPlacement::Physical; return true; }
		if (Text.Equals(TEXT("R"), ESearchCase::IgnoreCase) || Text.Equals(TEXT("Remote"), ESearchCase::IgnoreCase)) { Out = ETricityUnitPlacement::Remote; return true; }
		return false;
	}

	FAutoConsoleCommandWithWorldArgsAndOutputDevice CmdStats(
		TEXT("tiv3.Stats"),
		TEXT("Tricity Interior V3: registry, unit instances, holds, reservations and per-pawn transition states."),
		FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateLambda([](const TArray<FString>&, UWorld* World, FOutputDevice& Ar)
		{
			if (!World) { return; }
			if (const UTricityBuildingRegistrySubsystem* R = World->GetSubsystem<UTricityBuildingRegistrySubsystem>()) { R->Dump(Ar); }
			if (const UTricityInteriorSubsystem* I = World->GetSubsystem<UTricityInteriorSubsystem>()) { I->Dump(Ar); }
			if (const UTricityTransitionSubsystem* T = World->GetSubsystem<UTricityTransitionSubsystem>()) { T->Dump(Ar); }
		}));

	FAutoConsoleCommandWithWorldArgsAndOutputDevice CmdDebug(
		TEXT("tiv3.Debug"),
		TEXT("tiv3.Debug 0|1: draw unit boxes (green ready, yellow loading, red failed), openings (cyan exterior, magenta seam) and reservations."),
		FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World, FOutputDevice& Ar)
		{
			if (UTricityInteriorSubsystem* I = World ? World->GetSubsystem<UTricityInteriorSubsystem>() : nullptr)
			{
				const bool bOn = Args.Num() == 0 || FCString::Atoi(*Args[0]) != 0;
				I->SetDebugDraw(bOn);
				Ar.Logf(TEXT("[TIV3] debug draw %s"), bOn ? TEXT("on") : TEXT("off"));
			}
		}));

	FAutoConsoleCommandWithWorldArgsAndOutputDevice CmdSeam(
		TEXT("tiv3.Seam"),
		TEXT("Request a remote<->physical transfer for the first player, who must stand in a LiftDoor/Entrance seam of a Ready unit."),
		FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateLambda([](const TArray<FString>&, UWorld* World, FOutputDevice& Ar)
		{
			UTricityTransitionSubsystem* T = World ? World->GetSubsystem<UTricityTransitionSubsystem>() : nullptr;
			if (T) { Ar.Logf(TEXT("[TIV3] seam request: %s"), *T->RequestSeamTransfer(FirstPlayerPawn(World)).ToString()); }
		}));

	FAutoConsoleCommandWithWorldArgsAndOutputDevice CmdTransfer(
		TEXT("tiv3.Transfer"),
		TEXT("tiv3.Transfer <BuildingId> <UnitId> <From P|R> <To P|R>: explicit transfer for the first player (what a lift would call)."),
		FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World, FOutputDevice& Ar)
		{
			ETricityUnitPlacement From, To;
			UTricityTransitionSubsystem* T = World ? World->GetSubsystem<UTricityTransitionSubsystem>() : nullptr;
			if (!T || Args.Num() < 4 || !ParsePlacement(Args[2], From) || !ParsePlacement(Args[3], To))
			{
				Ar.Logf(TEXT("usage: tiv3.Transfer <BuildingId> <UnitId> <P|R> <P|R>"));
				return;
			}
			const FName Id(*FString::Printf(TEXT("console:%s:%s"), *Args[0], *Args[1]));
			Ar.Logf(TEXT("[TIV3] transfer request: %s"), *T->RequestUnitTransfer(FirstPlayerPawn(World), Id, FName(*Args[0]), FName(*Args[1]), From, To).ToString());
		}));

	FAutoConsoleCommandWithWorldArgsAndOutputDevice CmdCancel(
		TEXT("tiv3.Cancel"),
		TEXT("Cancel the first player's transfer in flight."),
		FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateLambda([](const TArray<FString>&, UWorld* World, FOutputDevice& Ar)
		{
			UTricityTransitionSubsystem* T = World ? World->GetSubsystem<UTricityTransitionSubsystem>() : nullptr;
			Ar.Logf(TEXT("[TIV3] cancel: %d"), T && T->CancelTransfer(FirstPlayerPawn(World), TEXT("console")) ? 1 : 0);
		}));

	FAutoConsoleCommandWithWorldArgsAndOutputDevice CmdHold(
		TEXT("tiv3.Hold"),
		TEXT("tiv3.Hold <BuildingId> <UnitId> <P|R> [0]: add (or with 0 remove) a 'console' Active hold, e.g. to look at a unit before walking in."),
		FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World, FOutputDevice& Ar)
		{
			ETricityUnitPlacement Placement;
			UTricityInteriorSubsystem* I = World ? World->GetSubsystem<UTricityInteriorSubsystem>() : nullptr;
			if (!I || Args.Num() < 3 || !ParsePlacement(Args[2], Placement))
			{
				Ar.Logf(TEXT("usage: tiv3.Hold <BuildingId> <UnitId> <P|R> [0]"));
				return;
			}
			if (Args.Num() >= 4 && FCString::Atoi(*Args[3]) == 0)
			{
				I->RemoveHold(FName(*Args[0]), FName(*Args[1]), Placement, TEXT("console"));
				Ar.Logf(TEXT("[TIV3] hold removed"));
			}
			else
			{
				Ar.Logf(TEXT("[TIV3] hold %s"), I->AddHold(FName(*Args[0]), FName(*Args[1]), Placement, TEXT("console")) ? TEXT("added") : TEXT("refused"));
			}
		}));
}
