#include "Modules/ModuleManager.h"

class FTricityPhoneModule : public IModuleInterface
{
public:
	virtual void StartupModule() override {}
	virtual void ShutdownModule() override {}
};

IMPLEMENT_MODULE(FTricityPhoneModule, TricityPhone)
