#include "Modules/ModuleManager.h"

class FTricityInventoryModule : public IModuleInterface
{
public:
	virtual void StartupModule() override {}
	virtual void ShutdownModule() override {}
};

IMPLEMENT_MODULE(FTricityInventoryModule, TricityInventory)
