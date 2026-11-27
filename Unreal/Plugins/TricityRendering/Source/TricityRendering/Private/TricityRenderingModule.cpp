#include "Modules/ModuleManager.h"

class FTricityRenderingModule : public IModuleInterface
{
public:
	virtual void StartupModule() override {}
	virtual void ShutdownModule() override {}
};

IMPLEMENT_MODULE(FTricityRenderingModule, TricityRendering)
