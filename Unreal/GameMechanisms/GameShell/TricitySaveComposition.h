// Game-side save/load glue: environment and placement providers, travel through the loading screen,
// New Game / F5 / F9 console and hotkeys, and rest-point spawning from start_points_v1.json.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "TricitySaveTypes.h"
#include "TricityStartPoints.h"
#include "TricitySaveComposition.generated.h"

class ITricitySaveProvider;
class IInputProcessor;
class IConsoleObject;

UCLASS()
class AMITYHORROR_API UTricitySaveCompositionSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickable() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

	const FTricityStartPointsCatalog& GetCatalog() const { return Catalog; }
	/** Fills a Free Roam New Game request. StartId empty uses marbella_home. */
	bool MakeFreeRoamRequest(const FString& StartId, float Hours, const FString& Weather, FTricityNewGameRequest& OutRequest) const;

private:
	void EnsureTravelHandler();
	void SpawnRestPoints();
	void RegisterHotkeys();
	void UnregisterHotkeys();
	void RegisterConsoleCommands();

	FTricityStartPointsCatalog Catalog;
	TSharedPtr<ITricitySaveProvider> EnvironmentProvider;
	TSharedPtr<ITricitySaveProvider> PlacementProvider;
	TSharedPtr<IInputProcessor> HotkeyProcessor;
	TArray<IConsoleObject*> ConsoleCommands;
	bool bTravelBound = false;
	bool bRestSpawned = false;
};
