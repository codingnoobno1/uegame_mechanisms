// Copyright Amity Horror / Tricity Project. All Rights Reserved.

#include "TricityVehicleInteractionModule.h"
#include "TricityVehicleInteractionTypes.h"

void FTricityVehicleInteractionModule::StartupModule()
{
	UE_LOG(LogTricityVehicleInteract, Log, TEXT("TricityVehicleInteraction module started."));
}

void FTricityVehicleInteractionModule::ShutdownModule()
{
	UE_LOG(LogTricityVehicleInteract, Log, TEXT("TricityVehicleInteraction module shut down."));
}

IMPLEMENT_MODULE(FTricityVehicleInteractionModule, TricityVehicleInteraction)
