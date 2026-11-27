#include "Modules/ModuleManager.h"

class FTricityCoreModule : public IModuleInterface
{
public:
	virtual void StartupModule() override {}
	virtual void ShutdownModule() override {}
};

IMPLEMENT_MODULE(FTricityCoreModule, TricityCore)
