#pragma once

#include "GameFramework/Info.h"
#include "GMADATypes.h"
#include "GMADARegionalState.generated.h"

/** Authority baseline. An invalid environment is not published. */
UCLASS()
class GMADAWORLDCORE_API AGMADARegionalState : public AInfo
{
	GENERATED_BODY()

public:
	AGMADARegionalState();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	bool PublishBaseline(const FGMADAWeatherState& State);
	const FGMADAWeatherState& GetEnvironment() const { return Environment; }

	UFUNCTION()
	void OnRep_Environment();

private:
	UPROPERTY(ReplicatedUsing = OnRep_Environment)
	FGMADAWeatherState Environment;
};
