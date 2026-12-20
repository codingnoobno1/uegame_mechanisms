// Copyright Amity Horror / Tricity Project. All Rights Reserved.

#include "Modules/ModuleManager.h"

class FTricityAbilitiesModule : public IModuleInterface
{
public:
	virtual void StartupModule() override {}
	virtual void ShutdownModule() override {}
};

IMPLEMENT_MODULE(FTricityAbilitiesModule, TricityAbilities)
