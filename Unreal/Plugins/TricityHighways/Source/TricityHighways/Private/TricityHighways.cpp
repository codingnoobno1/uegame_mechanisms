#include "TricityHighways.h"

DEFINE_LOG_CATEGORY(LogTricityHighways);

void FTricityHighwaysModule::StartupModule()
{
	UE_LOG(LogTricityHighways, Log, TEXT("[TricityHwy] Runtime module loaded."));
}

void FTricityHighwaysModule::ShutdownModule()
{
}

IMPLEMENT_MODULE(FTricityHighwaysModule, TricityHighways)
