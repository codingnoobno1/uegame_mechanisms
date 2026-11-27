#include "Modules/ModuleManager.h"

class FTricityUIModule : public IModuleInterface
{
public:
	virtual void StartupModule() override {}
	virtual void ShutdownModule() override {}
};

IMPLEMENT_MODULE(FTricityUIModule, TricityUI)
