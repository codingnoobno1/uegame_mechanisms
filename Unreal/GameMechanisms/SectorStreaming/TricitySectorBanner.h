#pragma once

#include "CoreMinimal.h"
#include "GMADATypes.h"
#include "Subsystems/WorldSubsystem.h"
#include "TricitySectorBanner.generated.h"

class SWidget;
class STextBlock;

/** Top-centre "entering sector" card driven by the GMADA pilot's confirmed player location. */
UCLASS()
class AMITYHORROR_API UTricitySectorBannerSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickable() const override { return Age >= 0.f; }

	/** Short label of a registry name: "Sector 82A, Mohali" -> "Sector 82A". */
	static FString ShortLabel(const FString& OfficialName);

private:
	void HandleLocationChanged(const FGMADAPlayerLocation& Previous, const FGMADAPlayerLocation& Current);
	void Show(const FString& Title, const FString& Subtitle);
	void EnsureWidget();
	void DestroyWidget();
	bool IsSuppressed() const;

	TSharedPtr<SWidget> Root;
	TSharedPtr<STextBlock> TitleText;
	TSharedPtr<STextBlock> SubtitleText;
	FDelegateHandle LocationHandle;
	float Age = -1.f;
};
