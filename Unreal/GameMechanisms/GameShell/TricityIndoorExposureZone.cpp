#include "TricityIndoorExposureZone.h"
#include "Components/BoxComponent.h"
#include "Components/PostProcessComponent.h"
#include "HAL/IConsoleManager.h"

static TAutoConsoleVariable<int32> CVarIndoorExposure(TEXT("tricity.look.IndoorExposure"), 1,
	TEXT("Enable bounded authored interior exposure zones. 0 is the diagnostic exterior-exposure control."));
// 2026-12-20 Game Lighting Repair v1 (L1): one transition policy for every zone, so no building snaps. Authored values stay in the
// maps; the policy only caps adaptation speed, widens the blend edge and raises a very low EV floor (smaller outdoor->indoor jump).
static TAutoConsoleVariable<int32> CVarIndoorSmooth(TEXT("tricity.look.IndoorSmooth"), 1,
	TEXT("1 = apply the smooth-transition policy to indoor exposure zones (speed caps, wider blend, EV floor). 0 = authored values."));
static TAutoConsoleVariable<float> CVarIndoorMaxSpeedUp(TEXT("tricity.look.IndoorMaxSpeedUp"), 2.0f,
	TEXT("Cap (stops/s) for dark-to-bright adaptation inside indoor zones when IndoorSmooth=1."));
static TAutoConsoleVariable<float> CVarIndoorMaxSpeedDown(TEXT("tricity.look.IndoorMaxSpeedDown"), 1.0f,
	TEXT("Cap (stops/s) for bright-to-dark adaptation inside indoor zones when IndoorSmooth=1."));
static TAutoConsoleVariable<float> CVarIndoorMinBlendCm(TEXT("tricity.look.IndoorMinBlendCm"), 400.0f,
	TEXT("Minimum blend edge (cm) of indoor zones when IndoorSmooth=1."));
static TAutoConsoleVariable<float> CVarIndoorEVFloor(TEXT("tricity.look.IndoorEVFloor"), 5.0f,
	TEXT("Minimum EV100 floor of indoor zones when IndoorSmooth=1 (zones authored above it are unchanged)."));

static uint32 IndoorPolicySignature()
{
	return HashCombine(HashCombine(GetTypeHash(CVarIndoorSmooth.GetValueOnAnyThread()), GetTypeHash(CVarIndoorMaxSpeedUp.GetValueOnAnyThread())),
		HashCombine(HashCombine(GetTypeHash(CVarIndoorMaxSpeedDown.GetValueOnAnyThread()), GetTypeHash(CVarIndoorMinBlendCm.GetValueOnAnyThread())),
			GetTypeHash(CVarIndoorEVFloor.GetValueOnAnyThread())));
}

ATricityIndoorExposureZone::ATricityIndoorExposureZone()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.25f;
	Bounds = CreateDefaultSubobject<UBoxComponent>(TEXT("Bounds"));
	SetRootComponent(Bounds);
	Bounds->SetBoxExtent(FVector(1500, 900, 250));
	Bounds->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Bounds->SetGenerateOverlapEvents(false);
	IndoorPostProcess = CreateDefaultSubobject<UPostProcessComponent>(TEXT("IndoorPostProcess"));
	IndoorPostProcess->SetupAttachment(Bounds);
	Tags.Add(TEXT("TricityIndoorExposure"));
	ApplyLook();
}

void ATricityIndoorExposureZone::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	ApplyLook();
}

void ATricityIndoorExposureZone::BeginPlay()
{
	Super::BeginPlay();
	ApplyLook();
	UE_LOG(LogTemp, Display, TEXT("[TricityIndoorLook] %s bounded EV=[%.2f,%.2f] bias=%.2f priority=%.0f location=%s"),
		*GetName(), MinEV100, MaxEV100, ExposureCompensation, IndoorPostProcess->Priority, *GetActorLocation().ToString());
}

void ATricityIndoorExposureZone::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	IndoorPostProcess->bEnabled = CVarIndoorExposure.GetValueOnGameThread() != 0;
	if (IndoorPolicySignature() != AppliedPolicySignature)
	{
		ApplyLook();
	}
}

void ATricityIndoorExposureZone::SetLook(float InMinEV100, float InMaxEV100, float InExposureCompensation)
{
	MinEV100 = InMinEV100;
	MaxEV100 = InMaxEV100;
	ExposureCompensation = InExposureCompensation;
	ApplyLook();
	UE_LOG(LogTemp, Display, TEXT("[TricityIndoorLook] %s set by map lighting EV=[%.2f,%.2f] bias=%.2f"), *GetName(), MinEV100, MaxEV100, ExposureCompensation);
}

void ATricityIndoorExposureZone::ApplyLook()
{
	IndoorPostProcess->bUnbound = false;
	IndoorPostProcess->Priority = 100;
	IndoorPostProcess->BlendWeight = 1;
	float Blend = BlendDistanceCm, MinEV = MinEV100, Up = ExposureSpeedUp, Down = ExposureSpeedDown;
	const float MaxEV = FMath::Max(MinEV100, MaxEV100);
	AppliedPolicySignature = IndoorPolicySignature();
	if (CVarIndoorSmooth.GetValueOnAnyThread() != 0)
	{
		Blend = FMath::Max(Blend, CVarIndoorMinBlendCm.GetValueOnAnyThread());
		MinEV = FMath::Min(FMath::Max(MinEV, CVarIndoorEVFloor.GetValueOnAnyThread()), MaxEV);
		Up = FMath::Min(Up, FMath::Max(0.1f, CVarIndoorMaxSpeedUp.GetValueOnAnyThread()));
		Down = FMath::Min(Down, FMath::Max(0.1f, CVarIndoorMaxSpeedDown.GetValueOnAnyThread()));
	}
	IndoorPostProcess->BlendRadius = Blend;
	FPostProcessSettings& P = IndoorPostProcess->Settings;
	P.bOverride_AutoExposureMethod = true; P.AutoExposureMethod = EAutoExposureMethod::AEM_Histogram;
	P.bOverride_AutoExposureMinBrightness = true; P.AutoExposureMinBrightness = MinEV;
	P.bOverride_AutoExposureMaxBrightness = true; P.AutoExposureMaxBrightness = MaxEV;
	P.bOverride_AutoExposureBias = true; P.AutoExposureBias = ExposureCompensation;
	P.bOverride_AutoExposureSpeedUp = true; P.AutoExposureSpeedUp = Up;
	P.bOverride_AutoExposureSpeedDown = true; P.AutoExposureSpeedDown = Down;
	// Real diffuse GI remains responsible for bounce; no ambient cubemap or emissive fill cheat.
	P.bOverride_LumenSceneDetail = true; P.LumenSceneDetail = 2;
	P.bOverride_LumenSceneViewDistance = true; P.LumenSceneViewDistance = 20000;
}
