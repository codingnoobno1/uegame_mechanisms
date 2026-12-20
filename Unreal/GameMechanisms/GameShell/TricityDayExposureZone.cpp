#include "TricityDayExposureZone.h"
#include "TricityMapLighting.h"
#include "Components/BoxComponent.h"
#include "Components/PostProcessComponent.h"
#include "Engine/World.h"

ATricityDayExposureZone::ATricityDayExposureZone()
{
	PrimaryActorTick.bCanEverTick = true;
	Bounds = CreateDefaultSubobject<UBoxComponent>(TEXT("Bounds"));
	SetRootComponent(Bounds);
	Bounds->SetBoxExtent(FVector(1000, 1000, 500));
	Bounds->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PostProcess = CreateDefaultSubobject<UPostProcessComponent>(TEXT("PostProcess"));
	PostProcess->SetupAttachment(Bounds);
	ApplySettings();
}

void ATricityDayExposureZone::ApplySettings()
{
	PostProcess->bUnbound = false;
	PostProcess->Priority = 90; // Existing indoor zones have priority 100.
	PostProcess->BlendRadius = FMath::Max(0.0f, BlendDistanceCm);
	FPostProcessSettings& Settings = PostProcess->Settings;
	Settings.bOverride_AutoExposureMethod = true;
	Settings.AutoExposureMethod = AEM_Histogram;
	Settings.bOverride_AutoExposureMinBrightness = true;
	Settings.bOverride_AutoExposureMaxBrightness = true;
	Settings.AutoExposureMinBrightness = EV100;
	Settings.AutoExposureMaxBrightness = EV100;
	Settings.bOverride_AutoExposureBias = true;
	Settings.AutoExposureBias = 0.0f;
	Settings.bOverride_AutoExposureSpeedUp = true;
	Settings.AutoExposureSpeedUp = 20.0f;
	Settings.bOverride_AutoExposureSpeedDown = true;
	Settings.AutoExposureSpeedDown = 2.0f;
}

void ATricityDayExposureZone::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	ApplySettings();
}

void ATricityDayExposureZone::BeginPlay()
{
	Super::BeginPlay();
	ApplySettings();
	PostProcess->BlendWeight = 0.0f;
}

void ATricityDayExposureZone::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const UTricityMapLightingSubsystem* Lights = GetWorld() ? GetWorld()->GetSubsystem<UTricityMapLightingSubsystem>() : nullptr;
	const float Hour = Lights ? Lights->GetScheduleHours() : 12.0f;
	const bool bDay = DayStartHour <= DayEndHour ? Hour >= DayStartHour && Hour < DayEndHour : Hour >= DayStartHour || Hour < DayEndHour;
	const float TargetEV = bDay ? EV100 : NightEV100;
	if (bDay || bOverrideNightExposure)
	{
		const float CurrentEV = PostProcess->Settings.AutoExposureMinBrightness;
		// Increase EV immediately when daylight returns: keeping a night EV while the
		// sun is already bright creates a transient whiteout. Dark adaptation can
		// remain gradual in the opposite direction.
		const float BlendedEV = TargetEV > CurrentEV ? TargetEV : FMath::FInterpTo(CurrentEV, TargetEV, DeltaSeconds, 2.0f);
		PostProcess->Settings.AutoExposureMinBrightness = BlendedEV;
		PostProcess->Settings.AutoExposureMaxBrightness = BlendedEV;
	}
	PostProcess->BlendWeight = FMath::FInterpTo(PostProcess->BlendWeight, (bDay || bOverrideNightExposure) ? 1.0f : 0.0f, DeltaSeconds, 1.0f);
}
