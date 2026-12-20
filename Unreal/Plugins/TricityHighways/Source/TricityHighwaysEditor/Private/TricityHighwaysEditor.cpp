#include "TricityHighwaysEditor.h"

DEFINE_LOG_CATEGORY(LogTricityHighwaysEditor);

void FTricityHighwaysEditorModule::StartupModule()
{
	UE_LOG(LogTricityHighwaysEditor, Log, TEXT("[TricityHwyEditor] Editor module loaded."));
}

void FTricityHighwaysEditorModule::ShutdownModule()
{
}

IMPLEMENT_MODULE(FTricityHighwaysEditorModule, TricityHighwaysEditor)
