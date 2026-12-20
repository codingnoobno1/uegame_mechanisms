#include "GMADACityPopulation.h"
#include "Modules/ModuleManager.h"

DEFINE_LOG_CATEGORY(LogGMADACityPopulation);

class FGMADACityPopulationModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		UE_LOG(LogGMADACityPopulation, Log, TEXT("[GMADA] city population planner loaded; it spawns nothing"));
	}
};

IMPLEMENT_MODULE(FGMADACityPopulationModule, GMADACityPopulation)
