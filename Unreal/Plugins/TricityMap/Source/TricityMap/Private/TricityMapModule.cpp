#include "Modules/ModuleManager.h"

class FTricityMapModule : public IModuleInterface
{
public:
	virtual void StartupModule() override {}
	virtual void ShutdownModule() override {}
};

IMPLEMENT_MODULE(FTricityMapModule, TricityMap)
