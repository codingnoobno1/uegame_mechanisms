#include "Modules/ModuleManager.h"

class FTricitySignalsModule final : public IModuleInterface {};
IMPLEMENT_MODULE(FTricitySignalsModule, TricitySignals)
