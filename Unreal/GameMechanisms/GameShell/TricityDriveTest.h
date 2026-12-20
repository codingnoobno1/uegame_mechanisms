// Tricity vehicle-lab drive test harness (automation only).
//
// Active ONLY when the game is launched with -TricityDriveTest=<spec.json>. In every other session
// ShouldCreateSubsystem returns false, so normal Amity Horror gameplay never sees it.
//
// It runs inside a real game session (UnrealEditor.exe <project> <map> -game ...), so the GameMode
// spawns the pawn at the PlayerStart, the PlayerController possesses it, the template's Enhanced
// Input mapping context and chase camera are live. Keys are injected through
// UGameViewportClient::InputKey (the same entry point the OS keyboard uses after Slate), and the
// road-traversal autopilot drives the Chaos movement component with analog inputs.
//
// The harness only records raw telemetry. Pass/fail is decided offline by
// WorldCompiler/vehicle_report.py, so thresholds can change without recompiling.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Dom/JsonObject.h"
#include "TricityDriveTest.generated.h"

class AWheeledVehiclePawn;
class UChaosWheeledVehicleMovementComponent;
class APlayerController;

struct FTricityKeyHold
{
	FKey Key;
	double T0 = 0.0;
	double T1 = 0.0;
	bool bDown = false;
};

struct FTricityPathPoint
{
	FVector2D P;      // UE cm
	double Kph = 30.0;
};

struct FTricityScenario
{
	FString Name;
	bool bUsePlayerStart = false;
	FVector Start = FVector::ZeroVector;
	double Yaw = 0.0;
	double SettleS = 3.0;
	double DurationS = 20.0;
	double StopS = 4.0;              // brake to rest after the path ends
	TArray<FTricityKeyHold> Keys;
	TArray<FTricityPathPoint> Path;
	TArray<TPair<double, FString>> Shots;
	TArray<TPair<double, FString>> Events;   // "flip", "thunder", "blend:<Preset>:<Sec>"

	// Optional Tricity V0.3 Environment & Profiling extensions (defaults keep legacy specs identical)
	FString WeatherPreset;           // e.g. "ClearSummerDay", "ActiveMonsoonRain", etc.
	double WeatherBlendS = 0.0;      // 0 = immediate at scenario start
	FString EnvProfile;              // "WindowsMedium", "WindowsHigh", "WindowsCinematic", "AndroidLow"
	FString TractionMode;            // "Dry", "Damp", "Wet", "StandingWater"
	int32 FpsCap = -1;               // -1 = unchanged, 0 = uncapped, >0 = explicit t.MaxFPS
	double WetnessOverride = -1.0;   // >= 0 overrides visual road wetness independently of physics
	double PuddleOverride = -1.0;    // >= 0 overrides visual puddle intensity independently of physics
	double ProfileGpuAtT = -1.0;     // >= 0 runs "profilegpu" and "stat streaming" once at t
	bool bHideHud = false;           // hides Perf/Minimap overlay for clean beauty captures
	bool bDisableScreenMessages = false;
	TArray<FString> ConsoleCommands; // optional post-profile diagnostic console commands
	TArray<FString> HideActorTags;   // optional actor tags to hide for controlled A/B stage benchmarks
};

/** A fixed camera pose for probe-only "views" runs (PG lab clay renders and distance perf tests). */
struct FTricityView
{
	FString Name;
	FVector Loc = FVector::ZeroVector;      // cm
	FVector LookAt = FVector::ZeroVector;   // cm
	double Fov = 70.0;
	double SettleS = 4.0;                   // let streaming, LOD and exposure settle before measuring
	double MeasureS = 3.0;
	FString WeatherPreset;
	FString EnvProfile;
	int32 FpsCap = -1;
	TArray<FString> ConsoleCommands;
	TArray<FString> HideActorTags;
	TArray<FString> PostSettleCommands;     // run once after settle+measure, right before the screenshot (e.g. tricity.envdump)
	FString LightProfile;                  // optional calibrated A-D profile applied after the camera is positioned
	// Optional scripted camera walk after settle (review videos): camera moves Loc->MoveTo, LookAt->LookTo over MoveS,
	// with a frame shot every ShotEveryS ("<view>_fNNN"). Exposure adapts naturally (no camera cut).
	bool bMove = false;
	FVector MoveTo = FVector::ZeroVector;
	FVector LookTo = FVector::ZeroVector;
	double MoveS = 0.0;
	double ShotEveryS = 0.2;
};

UCLASS()
class AMITYHORROR_API UTricityDriveTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }
	virtual void Deinitialize() override;

private:
	enum class EPhase : uint8 { Boot, Warmup, Stream, Settle, Run, Stop, Done };

	bool LoadSpec(const FString& Path);
	void Probe();
	void BeginScenario();
	void FinishScenario();
	void FinishAll();
	void Teleport(const FVector& Loc, const FRotator& Rot);
	void SetKey(FTricityKeyHold& K, bool bDown);
	void ReleaseAllKeys();
	void ApplyAutopilot(double T);
	void Sample(double T, const TCHAR* Phase);
	void Shot(const FString& Name, bool bShowUI = true);
	bool StreamingDone() const;
	void BeginView();
	void FinishView();
	void ApplyHiddenActorTags(const TArray<FString>& TagsToHide);

	AWheeledVehiclePawn* GetCar() const;
	UChaosWheeledVehicleMovementComponent* GetMov() const;
	APlayerController* GetPC() const;

	bool bActive = false;
	bool bBegun = false;
	FString OutDir;
	double WarmupS = 8.0;
	bool bProbeOnly = false;
	TArray<FTricityScenario> Scenarios;
	int32 Current = -1;

	EPhase Phase = EPhase::Boot;
	double PhaseT = 0.0;
	double WallT = 0.0;
	double NextSample = 0.0;
	int32 PathIdx = 0;
	double SteerBias = 0.0;
	bool bPathDone = false;
	double PathDoneT = -1.0;
	int32 ShotsDone = 0;
	int32 EventsDone = 0;
	int32 StreamTeleports = 0;
	// on-foot walk_to:x,y event (ordinary movement input) + portal transfer detection (pawn jump > 15 m in one frame)
	bool bWalkActive = false;
	FVector2D WalkTarget = FVector2D::ZeroVector;
	bool bHaveFootLoc = false;
	FVector LastFootLoc = FVector::ZeroVector;
	TArray<TPair<double, FString>> PendingAutoShots;
	TArray<TSharedPtr<FJsonValue>> PortalJumps;
	void UpdateFootWalk(double T);

	TSharedPtr<FJsonObject> Root;
	TArray<TSharedPtr<FJsonValue>> ScenarioResults;
	TArray<TSharedPtr<FJsonValue>> Samples;
	TArray<float> FrameMs;          // every frame of the current scenario (engine delta)
	TArray<double> WallFrameMs;     // raw unclamped wall-clock frame ms (all frames)
	TArray<double> WallFrameMsGameplay; // wall-clock frame ms excluding synchronous PNG screenshot write frames
	int32 ShotCooldownFrames = 0;
	int32 ScreenshotWriteFrames = 0;
	TArray<TWeakObjectPtr<AActor>> HiddenStageActors;
	TArray<float> GameMs, RenderMs, GpuMs;
	TArray<int32> DrawCalls, Triangles;
	TArray<TSharedPtr<FJsonValue>> HitchEvents;
	TArray<TSharedPtr<FJsonValue>> CollisionEvents;
	int32 TotalChassisHits = 0;
	TWeakObjectPtr<class UPrimitiveComponent> BoundHitMesh;
	UFUNCTION()
	void OnCarMeshHit(
		UPrimitiveComponent* HitComp,
		AActor* OtherActor,
		UPrimitiveComponent* OtherComp,
		FVector NormalImpulse,
		const FHitResult& Hit);
	int32 WpIncompleteFrames = 0;
	int32 ShaderCompileFrames = 0;
	double LastWallSec = 0.0;
	bool bProfileGpuDone = false;
	TArray<FString> Notes;
	TArray<FString> TouchLog;
	TArray<FTricityView> Views;
	int32 ViewIdx = -1;
	double ViewT = 0.0;
	bool bViewShot = false;
	double ViewShotT = 0.0;
	double ViewReadyWaitS = 0.0;            // time this view spent waiting for streaming / shader compilation
	int32 ViewWalkFrames = 0;
	FString LodMeshPrefix = TEXT("SM_PG");
	FString CaptureLabel;
	TWeakObjectPtr<class ACameraActor> ViewCam;
	TArray<TSharedPtr<FJsonValue>> ViewResults;      // synthetic touches sent to on-screen buttons this scenario

	// Smooth camera look interpolation & portal fault-injection actors (G1 runtime validation)
	bool bCamRotInterp = false;
	FRotator CamRotStart = FRotator::ZeroRotator;
	FRotator CamRotTarget = FRotator::ZeroRotator;
	double CamRotT0 = 0.0;
	double CamRotDur = 0.0;

	// Test-only actuator for kit review (PGKit gate leaves): event "actor_yaw:<Tag>,<YawDeg>,<Seconds>" swings every actor
	// carrying <Tag> about its own pivot; samples log the yaw of every actor tagged "PGKIT_*" as "kit_actors".
	struct FTricityActorYaw
	{
		TWeakObjectPtr<AActor> Actor;
		double Yaw0 = 0.0;
		double Yaw1 = 0.0;
		double T0 = 0.0;
		double Dur = 0.0;
	};
	TArray<FTricityActorYaw> ActorYaws;
	TMap<FString, TWeakObjectPtr<AActor>> PortalTestBlockers;
	void CleanupPortalTestBlockers();
	TSharedPtr<FJsonObject> BuildPortalSummary() const;

	// Physical keyboard / mouse / gamepad events are swallowed during the test (and counted), so a
	// person touching the window cannot steer the car or cancel an injected key. Injected keys go
	// straight to UGameViewportClient::InputKey and are not affected.
	TSharedPtr<class FTricityInputBlocker> InputBlocker;
	int32 ExternalEventsAtScenarioStart = 0;
	bool bBlockPhysicalInput = true;
};
