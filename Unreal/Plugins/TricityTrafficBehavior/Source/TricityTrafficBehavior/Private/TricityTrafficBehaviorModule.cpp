#include "Modules/ModuleManager.h"

class FTricityTrafficBehaviorModule final : public IModuleInterface {};
IMPLEMENT_MODULE(FTricityTrafficBehaviorModule, TricityTrafficBehavior)