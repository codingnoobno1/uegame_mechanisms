#include "TricityNetworkModule.h"

DEFINE_LOG_CATEGORY(LogTricityNet);

void FTricityNetworkModule::StartupModule()
{
	UE_LOG(LogTricityNet, Log, TEXT("TricityNetwork module initialized (UE 5.3.2 authoritative multiplayer)."));
}

void FTricityNetworkModule::ShutdownModule()
{
}

IMPLEMENT_MODULE(FTricityNetworkModule, TricityNetwork)
