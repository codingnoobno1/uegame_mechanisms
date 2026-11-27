#include "Modules/ModuleManager.h"

class FTricityWeaponsModule : public IModuleInterface
{
public:
	virtual void StartupModule() override {}
	virtual void ShutdownModule() override {}
};

IMPLEMENT_MODULE(FTricityWeaponsModule, TricityWeapons)
