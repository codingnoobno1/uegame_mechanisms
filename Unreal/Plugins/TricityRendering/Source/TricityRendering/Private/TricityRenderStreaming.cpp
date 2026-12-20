#include "TricityRenderStreaming.h"

#include "Components/PrimitiveComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"
#include "ShaderPipelineCache.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/Texture2D.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformMemory.h"
#include "RHI.h"
#include "RHIStats.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "WorldPartition/WorldPartition.h"
#include "WorldPartition/WorldPartitionSubsystem.h"
#include "WorldPartition/WorldPartitionRuntimeHash.h"
#include "WorldPartition/WorldPartitionRuntimeCell.h"
#include "WorldPartition/HLOD/HLODActor.h"

#if PLATFORM_WINDOWS
#include "Windows/AllowWindowsPlatformTypes.h"
#include <dxgi1_4.h>
#include "Windows/HideWindowsPlatformTypes.h"
#endif

DEFINE_LOG_CATEGORY_STATIC(LogTricityRenderStreaming, Log, All);

// Maximum Quality switches. r.Tricity.MaxQuality is written by the graphics menu backend (UAmityGraphicsSettingsSubsystem),
// which stays the settings authority; this subsystem only reacts to it.
static TAutoConsoleVariable<int32> CVarTricityMaxQuality(TEXT("r.Tricity.MaxQuality"), 0,
	TEXT("1 = Maximum Quality streaming policy (predictive WP sources, memory-budgeted texture extras). Set by the graphics menu."));
static TAutoConsoleVariable<int32> CVarTricityMQRamBudget(TEXT("r.Tricity.MaxQuality.RamBudgetMb"), 0,
	TEXT("Process RAM budget for Maximum Quality pressure control. 0 = auto (min(60% physical, physical - 5 GB))."));
static TAutoConsoleVariable<int32> CVarTricityMQVramBudget(TEXT("r.Tricity.MaxQuality.VramBudgetMb"), 0,
	TEXT("Process VRAM budget for Maximum Quality pressure control. 0 = auto (92% of the DXGI local budget)."));
static TAutoConsoleVariable<float> CVarTricityMQLogInterval(TEXT("r.Tricity.MaxQuality.LogInterval"), 0.f,
	TEXT("> 0: write a [TricityMQ] JSON telemetry line every N seconds (validation harness)."));
static TAutoConsoleVariable<FString> CVarTricityMQMipWatch(TEXT("r.Tricity.MaxQuality.MipWatch"), TEXT("Tree,Leaf,Bark,Foliage,Pine,Palm"),
	TEXT("Comma-separated texture name filters whose resident mips are reported in the telemetry line."));
static TAutoConsoleVariable<int32> CVarTricityMQForceLevel(TEXT("r.Tricity.MaxQuality.ForcePressureLevel"), -1,
	TEXT("Validation only: -1 = measured pressure, 0..3 = force a pressure level."));

static FAutoConsoleCommandWithWorldAndArgs GTricityMQDumpCmd(TEXT("Tricity.MQ.Dump"),
	TEXT("Write one [TricityMQ] telemetry line. Optional arg: texture name filter list."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (UGameInstance* GI = World ? World->GetGameInstance() : nullptr)
		{
			if (UTricityRenderStreamingSubsystem* S = GI->GetSubsystem<UTricityRenderStreamingSubsystem>())
			{
				S->DumpMaxQuality(FString::Join(Args, TEXT(",")));
			}
		}
	}));

namespace TricityMQ
{
	struct FVram { double UsageMb = 0, BudgetMb = 0; bool bValid = false; };

	static FVram QueryVram()
	{
		FVram Out;
#if PLATFORM_WINDOWS
		static IDXGIAdapter3* Adapter = nullptr;
		static bool bTried = false;
		if (!bTried)
		{
			bTried = true;
			IDXGIFactory4* Factory = nullptr;
			if (SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&Factory))) && Factory)
			{
				SIZE_T BestMem = 0;
				for (UINT I = 0;; ++I)
				{
					IDXGIAdapter1* A = nullptr;
					if (Factory->EnumAdapters1(I, &A) == DXGI_ERROR_NOT_FOUND || !A) break;
					DXGI_ADAPTER_DESC1 D;
					if (SUCCEEDED(A->GetDesc1(&D)) && !(D.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) && D.DedicatedVideoMemory > BestMem)
					{
						IDXGIAdapter3* A3 = nullptr;
						if (SUCCEEDED(A->QueryInterface(IID_PPV_ARGS(&A3))) && A3)
						{
							if (Adapter) Adapter->Release();
							Adapter = A3; BestMem = D.DedicatedVideoMemory;
						}
					}
					A->Release();
				}
				Factory->Release();
			}
		}
		DXGI_QUERY_VIDEO_MEMORY_INFO Info;
		if (Adapter && SUCCEEDED(Adapter->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &Info)))
		{
			Out.UsageMb = double(Info.CurrentUsage) / (1024.0 * 1024.0);
			Out.BudgetMb = double(Info.Budget) / (1024.0 * 1024.0);
			Out.bValid = true;
		}
#endif
		return Out;
	}

	static FString GridOfCell(const FString& CellName)
	{
		// Spatial-hash runtime cells are named "<World>_<Grid>_L<level>_X<x>_Y<y>[...]".
		int32 L = INDEX_NONE;
		for (int32 I = CellName.Len() - 3; I > 0; --I)
		{
			if (CellName[I] == TEXT('_') && CellName[I + 1] == TEXT('L') && FChar::IsDigit(CellName[I + 2])) { L = I; break; }
		}
		if (L == INDEX_NONE) return TEXT("Other");
		const int32 Start = CellName.Left(L).Find(TEXT("_"), ESearchCase::CaseSensitive, ESearchDir::FromEnd);
		return CellName.Mid(Start + 1, L - Start - 1);
	}

	static void SetCVarStr(const TCHAR* Name, const FString& Value)
	{
		if (IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(Name)) V->Set(*Value, ECVF_SetByCode);
	}
	static FString GetCVarStr(const TCHAR* Name)
	{
		IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(Name);
		return V ? V->GetString() : FString();
	}
}

UTricityRenderDistanceComponent::UTricityRenderDistanceComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UTricityRenderStreamingSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Status = {};
}

void UTricityRenderStreamingSubsystem::Deinitialize()
{
	if (PreloadHandle.IsValid())
	{
		PreloadHandle->CancelHandle();
		PreloadHandle.Reset();
	}
	EndFastPsoWarmup();
	SetMaxQualityActive(false);
	Profile = nullptr;
	Super::Deinitialize();
}

TStatId UTricityRenderStreamingSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UTricityRenderStreamingSubsystem, STATGROUP_Tickables);
}

void UTricityRenderStreamingSubsystem::ApplyProfile(UTricityRenderStreamingProfile* NewProfile)
{
	Profile = NewProfile;
	if (!Profile)
	{
		return;
	}
	BeginAssetPreload();
	BeginPsoWarmup();
	RefreshDistancePolicies();
}

void UTricityRenderStreamingSubsystem::BeginAssetPreload()
{
	if (PreloadHandle.IsValid())
	{
		PreloadHandle->CancelHandle();
		PreloadHandle.Reset();
	}
	TArray<FSoftObjectPath> Paths;
	for (const TSoftObjectPtr<UObject>& Asset : Profile->StartupAssets)
	{
		if (!Asset.IsNull() && !Asset.IsValid())
		{
			Paths.AddUnique(Asset.ToSoftObjectPath());
		}
	}
	Status.PendingAssets = Paths.Num();
	if (Paths.IsEmpty())
	{
		return;
	}
	PreloadHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(Paths,
		FStreamableDelegate::CreateWeakLambda(this, [this]()
		{
			Status.PendingAssets = 0;
			UE_LOG(LogTricityRenderStreaming, Display, TEXT("Startup render assets are resident."));
		}), FStreamableManager::AsyncLoadHighPriority);
}

void UTricityRenderStreamingSubsystem::BeginPsoWarmup()
{
	IConsoleManager& Console = IConsoleManager::Get();
	if (IConsoleVariable* V = Console.FindConsoleVariable(TEXT("r.ShaderPipelineCache.BatchSize")))
	{
		V->Set(FMath::Max(1, Profile->PsoFastBatchSize), ECVF_SetByCode);
	}
	if (IConsoleVariable* V = Console.FindConsoleVariable(TEXT("r.ShaderPipelineCache.BackgroundBatchSize")))
	{
		V->Set(FMath::Max(1, Profile->PsoBackgroundBatchSize), ECVF_SetByCode);
	}
	FShaderPipelineCache::SetBatchMode(FShaderPipelineCache::BatchMode::Fast);
	FShaderPipelineCache::ResumeBatching();
	WarmupRemaining = Profile->FastWarmupSeconds;
	Status.bFastPsoWarmup = true;
}

void UTricityRenderStreamingSubsystem::EndFastPsoWarmup()
{
	if (Status.bFastPsoWarmup)
	{
		FShaderPipelineCache::SetBatchMode(FShaderPipelineCache::BatchMode::Background);
		Status.bFastPsoWarmup = false;
	}
}

void UTricityRenderStreamingSubsystem::Tick(float DeltaTime)
{
	Status.PsoPrecompilesRemaining = static_cast<int32>(FShaderPipelineCache::NumPrecompilesRemaining());
	if (Status.bFastPsoWarmup)
	{
		WarmupRemaining -= DeltaTime;
		if (WarmupRemaining <= 0.0f || Status.PsoPrecompilesRemaining == 0)
		{
			EndFastPsoWarmup();
		}
	}
	if (Profile)
	{
		RefreshRemaining -= DeltaTime;
		if (RefreshRemaining <= 0.0f)
		{
			RefreshDistancePolicies();
			RefreshRemaining = Profile->DistanceRefreshSeconds;
		}
	}
	TickMaxQuality(DeltaTime);
}

// ---------------------------------------------------------------------------------------------------------------------
// Maximum Quality streaming policy
// ---------------------------------------------------------------------------------------------------------------------

void UTricityRenderStreamingSubsystem::SetMaxQualityActive(bool bActive)
{
	static const TCHAR* Managed[] = {
		TEXT("r.Streaming.Boost"), TEXT("r.Streaming.FramesForFullUpdate"), TEXT("r.Streaming.MaxTempMemoryAllowed"),
		TEXT("r.Streaming.DropMips"), TEXT("r.Streaming.HiddenPrimitiveScale"), TEXT("wp.Runtime.MaxLoadingStreamingCells") };
	if (bActive == bMQActive) return;
	bMQActive = bActive;
	MQ.bEnabled = bActive;
	if (bActive)
	{
		SavedCVars.Reset();
		for (const TCHAR* N : Managed) SavedCVars.Add(N, TricityMQ::GetCVarStr(N));
		AppliedKnobLevel = -1;
		MQ.PressureLevel = 0; AboveS = BelowS = 0.f; DwellS = 1000.f;
		bHaveLastView = false; SmoothedVelocity = FVector::ZeroVector;
		UE_LOG(LogTricityRenderStreaming, Display, TEXT("[TricityMQ] Maximum Quality streaming ON"));
	}
	else
	{
		UnregisterFromWorld();
		MQSources.Reset();
		for (const TPair<FString, FString>& P : SavedCVars) TricityMQ::SetCVarStr(*P.Key, P.Value);
		SavedCVars.Reset();
		AppliedKnobLevel = -1;
		UE_LOG(LogTricityRenderStreaming, Display, TEXT("[TricityMQ] Maximum Quality streaming OFF (streaming CVars restored)"));
	}
}

void UTricityRenderStreamingSubsystem::RegisterWithWorld(UWorld* World)
{
	if (MQRegisteredWorld.Get() == World) return;
	UnregisterFromWorld();
	MQ.bWorldPartition = World && World->GetWorldPartition() && World->GetWorldPartition()->IsStreamingEnabled();
	if (MQ.bWorldPartition)
	{
		if (UWorldPartitionSubsystem* WPS = World->GetSubsystem<UWorldPartitionSubsystem>())
		{
			WPS->RegisterStreamingSourceProvider(this);
			MQRegisteredWorld = World;
		}
	}
	bHaveLastView = false;
}

void UTricityRenderStreamingSubsystem::UnregisterFromWorld()
{
	if (UWorld* W = MQRegisteredWorld.Get())
	{
		if (UWorldPartitionSubsystem* WPS = W->GetSubsystem<UWorldPartitionSubsystem>())
		{
			WPS->UnregisterStreamingSourceProvider(this);
		}
	}
	MQRegisteredWorld.Reset();
}

bool UTricityRenderStreamingSubsystem::GetStreamingSources(TArray<FWorldPartitionStreamingSource>& OutSources) const
{
	if (!bMQActive || MQSources.IsEmpty()) return false;
	OutSources.Append(MQSources);
	return true;
}

void UTricityRenderStreamingSubsystem::SampleMemory()
{
	const FPlatformMemoryStats Mem = FPlatformMemory::GetStats();
	const double TotalMb = double(FPlatformMemory::GetConstants().TotalPhysical) / (1024.0 * 1024.0);
	MQ.ProcessRamMb = float(double(Mem.UsedPhysical) / (1024.0 * 1024.0));
	MQ.AvailableRamMb = float(double(Mem.AvailablePhysical) / (1024.0 * 1024.0));
	const int32 RamCVar = CVarTricityMQRamBudget.GetValueOnGameThread();
	MQ.RamBudgetMb = RamCVar > 0 ? float(RamCVar) : float(FMath::Max(2048.0, FMath::Min(TotalMb * 0.60, TotalMb - 5120.0)));

	const TricityMQ::FVram V = TricityMQ::QueryVram();
	FTextureMemoryStats Tex;
	RHIGetTextureMemoryStats(Tex);
	MQ.TexturePoolUsedMb = float(double(Tex.StreamingMemorySize) / (1024.0 * 1024.0));
	MQ.TexturePoolSizeMb = float(double(Tex.TexturePoolSize) / (1024.0 * 1024.0));
	const double DedicatedMb = double(Tex.DedicatedVideoMemory) / (1024.0 * 1024.0);
	MQ.VramUsageMb = V.bValid ? float(V.UsageMb) : 0.f;
	const int32 VramCVar = CVarTricityMQVramBudget.GetValueOnGameThread();
	MQ.VramBudgetMb = VramCVar > 0 ? float(VramCVar) : float(V.bValid ? V.BudgetMb * 0.92 : DedicatedMb * 0.90);

	const float RamRatio = FMath::Max(MQ.RamBudgetMb > 0 ? MQ.ProcessRamMb / MQ.RamBudgetMb : 0.f,
		MQ.AvailableRamMb > 0 ? 1536.f / MQ.AvailableRamMb : 0.f); // keep >= 1.5 GB free for the OS / other processes
	const float VramRatio = (V.bValid && MQ.VramBudgetMb > 0) ? MQ.VramUsageMb / MQ.VramBudgetMb : 0.f;
	MQ.PressureRatio = FMath::Max(RamRatio, VramRatio);
	MQ.GpuMs = float(FPlatformTime::ToMilliseconds64(RHIGetGPUFrameCycles(0)));
}

void UTricityRenderStreamingSubsystem::UpdatePressure(float DeltaTime)
{
	const FTricityMaxQualityPolicy& P = MaxQualityPolicy;
	DwellS += DeltaTime;
	const int32 Forced = CVarTricityMQForceLevel.GetValueOnGameThread();
	if (Forced >= 0) { MQ.PressureLevel = FMath::Clamp(Forced, 0, 3); return; }
	if (MQ.PressureRatio > P.PressureEnter) { AboveS += DeltaTime; BelowS = 0.f; }
	else if (MQ.PressureRatio < P.PressureExit) { BelowS += DeltaTime; AboveS = 0.f; }
	else { AboveS = BelowS = 0.f; }
	// Raising is allowed sooner than lowering (protect memory first), both are rate limited.
	if (AboveS >= P.EnterHoldS && MQ.PressureLevel < 3 && DwellS >= P.MinDwellS * 0.5f)
	{
		++MQ.PressureLevel; DwellS = 0.f; AboveS = 0.f;
		UE_LOG(LogTricityRenderStreaming, Display, TEXT("[TricityMQ] pressure -> %d (ratio %.2f, RAM %.0f/%.0f MB, VRAM %.0f/%.0f MB)"),
			MQ.PressureLevel, MQ.PressureRatio, MQ.ProcessRamMb, MQ.RamBudgetMb, MQ.VramUsageMb, MQ.VramBudgetMb);
	}
	else if (BelowS >= P.ExitHoldS && MQ.PressureLevel > 0 && DwellS >= P.MinDwellS)
	{
		--MQ.PressureLevel; DwellS = 0.f; BelowS = 0.f;
		UE_LOG(LogTricityRenderStreaming, Display, TEXT("[TricityMQ] pressure -> %d (ratio %.2f)"), MQ.PressureLevel, MQ.PressureRatio);
	}
}

void UTricityRenderStreamingSubsystem::ApplyPressureKnobs()
{
	if (AppliedKnobLevel == MQ.PressureLevel) return;
	AppliedKnobLevel = MQ.PressureLevel;
	const FTricityMaxQualityPolicy& P = MaxQualityPolicy;
	const int32 L = MQ.PressureLevel;
	auto Orig = [this](const TCHAR* N) { const FString* S = SavedCVars.Find(N); return S ? *S : FString(); };
	// Level 0: texture extras. Level 1: extras off. Level 2+: drop cached mips, then hidden-primitive mips; fewer concurrent cell loads.
	TricityMQ::SetCVarStr(TEXT("r.Streaming.Boost"), L == 0 ? FString::SanitizeFloat(P.TextureBoost) : Orig(TEXT("r.Streaming.Boost")));
	TricityMQ::SetCVarStr(TEXT("r.Streaming.FramesForFullUpdate"), L <= 1 ? FString::FromInt(P.FramesForFullUpdate) : Orig(TEXT("r.Streaming.FramesForFullUpdate")));
	TricityMQ::SetCVarStr(TEXT("r.Streaming.MaxTempMemoryAllowed"), FString::FromInt(P.MaxTempMemoryAllowedMb));
	TricityMQ::SetCVarStr(TEXT("r.Streaming.DropMips"), L >= 3 ? TEXT("2") : (L >= 2 ? TEXT("1") : Orig(TEXT("r.Streaming.DropMips"))));
	TricityMQ::SetCVarStr(TEXT("r.Streaming.HiddenPrimitiveScale"), L >= 3 ? TEXT("0.25") : Orig(TEXT("r.Streaming.HiddenPrimitiveScale")));
	TricityMQ::SetCVarStr(TEXT("wp.Runtime.MaxLoadingStreamingCells"), FString::FromInt(L >= 2 ? P.MaxLoadingCellsUnderPressure : P.MaxLoadingCells));
}

void UTricityRenderStreamingSubsystem::UpdateSources(UWorld* World, float DeltaTime)
{
	const FTricityMaxQualityPolicy& P = MaxQualityPolicy;
	FVector View = FVector::ZeroVector;
	bool bHaveView = false;
	if (APlayerController* PC = World->GetFirstPlayerController())
	{
		if (PC->PlayerCameraManager) { View = PC->PlayerCameraManager->GetCameraLocation(); bHaveView = true; }
		else if (APawn* Pawn = PC->GetPawn()) { View = Pawn->GetActorLocation(); bHaveView = true; }
	}
	MQSources.Reset();
	if (!bHaveView) return;

	if (bHaveLastView && DeltaTime > KINDA_SMALL_NUMBER)
	{
		const FVector Delta = View - LastViewLocation;
		if (Delta.Size() > P.TeleportJumpM * 100.f)
		{
			SmoothedVelocity = FVector::ZeroVector; // fast travel / teleport: do not extrapolate the jump
		}
		else
		{
			const FVector Inst = Delta / DeltaTime;
			SmoothedVelocity = FMath::Lerp(SmoothedVelocity, Inst, FMath::Clamp(DeltaTime * 4.f, 0.f, 1.f));
		}
	}
	LastViewLocation = View;
	bHaveLastView = true;
	MQ.SpeedMps = float(SmoothedVelocity.Size2D() / 100.0);

	if (!MQ.bWorldPartition) return;
	const int32 L = MQ.PressureLevel;
	auto MakeSource = [&](const TCHAR* Name, EStreamingSourceTargetState State, EStreamingSourcePriority Prio, float RadiusM, const FRotator& Rot, float SectorDeg)
	{
		FWorldPartitionStreamingSource S(FName(Name), View, Rot, State, /*bBlockOnSlowLoading*/ false, Prio, /*bRemote*/ false, MQ.SpeedMps * 100.f);
		FStreamingSourceShape Shape;
		Shape.bUseGridLoadingRange = false;
		Shape.Radius = RadiusM * 100.f;
		Shape.bIsSector = SectorDeg < 360.f;
		Shape.SectorAngle = SectorDeg;
		S.Shapes.Add(Shape);
		S.DebugColor = FColor::Cyan;
		return S;
	};
	// Distant residency is withdrawn first: transition ring (L>=1), then near ring (L>=2), then forward preload (L>=3).
	if (L < 2 && P.NearDetailRangeM > 0.f)
	{
		MQSources.Add(MakeSource(TEXT("TricityMQ_Near"), EStreamingSourceTargetState::Activated, EStreamingSourcePriority::Normal, P.NearDetailRangeM, FRotator::ZeroRotator, 360.f));
	}
	if (L < 1 && P.TransitionRangeM > 0.f)
	{
		FWorldPartitionStreamingSource T = MakeSource(TEXT("TricityMQ_Transition"), EStreamingSourceTargetState::Loaded, EStreamingSourcePriority::Low, P.TransitionRangeM, FRotator::ZeroRotator, 360.f);
		for (const FName& G : P.TransitionGrids) T.TargetGrids.Add(G);
		MQSources.Add(T);
	}
	MQ.PreloadRadiusM = 0.f;
	if (L < 3 && MQ.SpeedMps >= P.MinPreloadSpeedMps)
	{
		const float AheadM = FMath::Min(MQ.SpeedMps * P.LookaheadS, P.MaxLookaheadM) * (L >= 2 ? 0.5f : 1.f);
		MQ.PreloadRadiusM = P.NearDetailRangeM + AheadM;
		MQSources.Add(MakeSource(TEXT("TricityMQ_Ahead"), EStreamingSourceTargetState::Loaded, EStreamingSourcePriority::High, MQ.PreloadRadiusM, SmoothedVelocity.Rotation(), P.SectorAngleDeg));
	}
}

void UTricityRenderStreamingSubsystem::TickMaxQuality(float DeltaTime)
{
	if (DeltaTime > 0.05f) ++HitchesSinceLog;
	UWorld* World = GetWorld();
	const bool bWant = CVarTricityMaxQuality.GetValueOnGameThread() != 0 && World && World->IsGameWorld();
	SetMaxQualityActive(bWant);
	if (!bMQActive) return;
	if (MQRegisteredWorld.Get() != World) RegisterWithWorld(World);

	SampleAccum += DeltaTime;
	if (SampleAccum >= 0.25f)
	{
		SampleMemory();
		UpdatePressure(SampleAccum);
		SampleAccum = 0.f;
	}
	ApplyPressureKnobs();
	UpdateSources(World, DeltaTime);

	const float Interval = CVarTricityMQLogInterval.GetValueOnGameThread();
	if (Interval > 0.f)
	{
		LogAccum += DeltaTime;
		if (LogAccum >= Interval) { LogAccum = 0.f; DumpMaxQuality(FString()); }
	}
}

void UTricityRenderStreamingSubsystem::DumpMaxQuality(const FString& TextureFilter)
{
	UWorld* World = GetWorld();
	if (!World) return;
	SampleMemory();
	TSharedRef<FJsonObject> J = MakeShared<FJsonObject>();
	J->SetNumberField(TEXT("t"), World->GetTimeSeconds());
	J->SetBoolField(TEXT("enabled"), bMQActive);
	J->SetBoolField(TEXT("wp"), World->GetWorldPartition() != nullptr);
	J->SetNumberField(TEXT("pressure"), MQ.PressureLevel);
	J->SetNumberField(TEXT("ratio"), MQ.PressureRatio);
	J->SetNumberField(TEXT("ram_mb"), MQ.ProcessRamMb);
	J->SetNumberField(TEXT("ram_avail_mb"), MQ.AvailableRamMb);
	J->SetNumberField(TEXT("ram_budget_mb"), MQ.RamBudgetMb);
	J->SetNumberField(TEXT("vram_mb"), MQ.VramUsageMb);
	J->SetNumberField(TEXT("vram_budget_mb"), MQ.VramBudgetMb);
	J->SetNumberField(TEXT("texpool_used_mb"), MQ.TexturePoolUsedMb);
	J->SetNumberField(TEXT("texpool_size_mb"), MQ.TexturePoolSizeMb);
	J->SetNumberField(TEXT("gpu_ms"), MQ.GpuMs);
	J->SetNumberField(TEXT("speed_mps"), MQ.SpeedMps);
	J->SetNumberField(TEXT("preload_radius_m"), MQ.PreloadRadiusM);
	J->SetNumberField(TEXT("sources"), MQSources.Num());
	J->SetNumberField(TEXT("hitches50"), HitchesSinceLog);
	HitchesSinceLog = 0;
	if (const APlayerController* PC = World->GetFirstPlayerController())
	{
		if (PC->PlayerCameraManager)
		{
			const FVector V = PC->PlayerCameraManager->GetCameraLocation();
			J->SetStringField(TEXT("view"), FString::Printf(TEXT("%.0f,%.0f,%.0f"), V.X, V.Y, V.Z));
		}
	}

	// World Partition cells per grid and state.
	MQ.CellsLoaded = MQ.CellsActivated = 0;
	TSharedRef<FJsonObject> Grids = MakeShared<FJsonObject>();
	if (UWorldPartition* WP = World->GetWorldPartition())
	{
		TMap<FString, FIntVector> PerGrid; // X loaded, Y activated, Z total
		if (WP->RuntimeHash)
		{
			WP->RuntimeHash->ForEachStreamingCells([&PerGrid](const UWorldPartitionRuntimeCell* Cell)
			{
				FIntVector& C = PerGrid.FindOrAdd(TricityMQ::GridOfCell(Cell->GetName()));
				const EWorldPartitionRuntimeCellState S = Cell->GetCurrentState();
				C.X += S == EWorldPartitionRuntimeCellState::Loaded ? 1 : 0;
				C.Y += S == EWorldPartitionRuntimeCellState::Activated ? 1 : 0;
				C.Z += 1;
				return true;
			});
		}
		for (const TPair<FString, FIntVector>& G : PerGrid)
		{
			Grids->SetStringField(G.Key, FString::Printf(TEXT("%d/%d/%d"), G.Value.X, G.Value.Y, G.Value.Z));
			MQ.CellsLoaded += G.Value.X; MQ.CellsActivated += G.Value.Y;
		}
	}
	J->SetObjectField(TEXT("cells_loaded/activated/total"), Grids);
	J->SetNumberField(TEXT("cells_loaded"), MQ.CellsLoaded);
	J->SetNumberField(TEXT("cells_activated"), MQ.CellsActivated);

	MQ.HlodActors = MQ.HlodActorsVisible = 0;
	for (TActorIterator<AWorldPartitionHLOD> It(World); It; ++It)
	{
		++MQ.HlodActors;
		bool bVisible = false;
		It->ForEachComponent<UPrimitiveComponent>(false, [&bVisible](const UPrimitiveComponent* C) { bVisible |= C->IsVisible(); });
		MQ.HlodActorsVisible += bVisible ? 1 : 0;
	}
	J->SetNumberField(TEXT("hlod_actors"), MQ.HlodActors);
	J->SetNumberField(TEXT("hlod_visible"), MQ.HlodActorsVisible);

	// Watched texture residency (trees by default).
	TArray<FString> Filters;
	(TextureFilter.IsEmpty() ? CVarTricityMQMipWatch.GetValueOnGameThread() : TextureFilter).ParseIntoArray(Filters, TEXT(","), true);
	int32 Count = 0, Full = 0, Missing = 0;
	TArray<TPair<int32, FString>> Worst;
	if (!Filters.IsEmpty())
	{
		for (TObjectIterator<UTexture2D> It; It; ++It)
		{
			UTexture2D* T = *It;
			const FString Name = T->GetName();
			bool bMatch = false;
			for (const FString& F : Filters) { if (Name.Contains(F)) { bMatch = true; break; } }
			if (!bMatch || !T->GetResource()) continue;
			const int32 Total = T->GetNumMips(), Res = T->GetNumResidentMips();
			++Count; Full += Res >= Total ? 1 : 0; Missing += FMath::Max(0, Total - Res);
			if (Res < Total) Worst.Add({ Total - Res, FString::Printf(TEXT("%s %d/%d %dx%d"), *Name, Res, Total, T->GetSizeX(), T->GetSizeY()) });
		}
	}
	Worst.Sort([](const TPair<int32, FString>& A, const TPair<int32, FString>& B) { return A.Key > B.Key; });
	J->SetNumberField(TEXT("watched_textures"), Count);
	J->SetNumberField(TEXT("watched_fully_resident"), Full);
	J->SetNumberField(TEXT("watched_missing_mips"), Missing);
	TArray<TSharedPtr<FJsonValue>> WorstArr;
	for (int32 I = 0; I < FMath::Min(8, Worst.Num()); ++I) WorstArr.Add(MakeShared<FJsonValueString>(Worst[I].Value));
	J->SetArrayField(TEXT("watched_worst"), WorstArr);

	FString Out;
	const TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> W = TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Out);
	FJsonSerializer::Serialize(J, W);
	UE_LOG(LogTricityRenderStreaming, Display, TEXT("[TricityMQ] %s"), *Out);
}

void UTricityRenderStreamingSubsystem::RefreshDistancePolicies()
{
	Status.ManagedActors = 0;
	Status.ManagedPrimitives = 0;
	UWorld* World = GetWorld();
	if (!Profile || !World)
	{
		return;
	}
	for (TObjectIterator<UTricityRenderDistanceComponent> It; It; ++It)
	{
		UTricityRenderDistanceComponent* Policy = *It;
		if (!IsValid(Policy) || Policy->GetWorld() != World || !Policy->IsRegistered())
		{
			continue;
		}
		const FTricityDistanceBand* Band = Profile->DistanceBands.Find(Policy->RenderClass);
		AActor* Owner = Policy->GetOwner();
		if (!Band || !Owner)
		{
			continue;
		}
		++Status.ManagedActors;
		TArray<UPrimitiveComponent*> Primitives;
		Owner->GetComponents<UPrimitiveComponent>(Primitives, Policy->bIncludeChildActors);
		const float DrawCm = FMath::Max(0.0f, Band->MaxDrawDistanceM * 100.0f * Policy->DistanceScale);
		for (UPrimitiveComponent* Primitive : Primitives)
		{
			if (!IsValid(Primitive)) continue;
			Primitive->LDMaxDrawDistance = DrawCm;
			Primitive->CachedMaxDrawDistance = DrawCm;
			Primitive->bCastFarShadow = Band->bCastFarShadows;
			Primitive->MarkRenderStateDirty();
			++Status.ManagedPrimitives;
		}
	}
}
