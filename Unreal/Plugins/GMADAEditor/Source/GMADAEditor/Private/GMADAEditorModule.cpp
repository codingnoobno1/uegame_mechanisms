#include "GMADAEditor.h"
#include "Modules/ModuleManager.h"

DEFINE_LOG_CATEGORY(LogGMADAEditor);

class FGMADAEditorModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		UE_LOG(LogGMADAEditor, Log, TEXT("[GMADA] import validator loaded; manifests are refused until a registry snapshot exists"));
	}
};

IMPLEMENT_MODULE(FGMADAEditorModule, GMADAEditor)
