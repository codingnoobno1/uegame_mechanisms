// Tricity start-map override that also works in Shipping builds.
// UE 5.3 Shipping ignores a map given on the command line (GameInstance.cpp, UE_ALLOW_MAP_OVERRIDE_IN_SHIPPING=0,
// which the launcher engine cannot change). This subsystem reads -TricityStartMap=/Game/... during
// UGameInstance::Init, which runs before StartGameInstance loads the first map, and swaps the default map
// for this process only. A staged TricityDriveLaunch.ini sets the drive edition default.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "TricityStartMap.generated.h"

UCLASS()
class UTricityStartMapSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	bool IsDriveEdition() const { return bDriveEdition; }

private:
	bool bDriveEdition = false;
};
