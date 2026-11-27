// Tricity vehicle-lab drive test harness. See TricityDriveTest.h.

#include "TricityDriveTest.h"

#include "AmityMinimap.h"
#include "AmityPerfBenchmark.h"
#include "AmityStartMenu.h"
#include "AmityStartMenu.h"
#include "TricityEnvironmentSubsystem.h"
#include "TricityPerfUtils.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Animation/AnimInstance.h"
#include "Camera/PlayerCameraManager.h"
#include "ChaosVehicleWheel.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DynamicRHI.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "EnhancedInputSubsystems.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerInput.h"
#include "GameFramework/PlayerStart.h"
#include "GameFramework/PawnMovementComponent.h"
#include "HAL/PlatformMemory.h"
#include "InputAction.h"
#include "InputKeyEventArgs.h"
#include "InputMappingContext.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RHI.h"
#include "RenderTimer.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "UnrealClient.h"
#include "TricityVehicleEnterExit.h"
#include "TricityTouchControls.h"
#include "TricityBuildingInterior.h"
#include "TricityPortal.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "SceneManagement.h"
#include "StaticMeshResources.h"
#include "WheeledVehiclePawn.h"
#include "WorldPartition/WorldPartition.h"
#include "WorldPartition/WorldPartitionSubsystem.h"

DEFINE_LOG_CATEGORY_STATIC(LogTricityDrive, Log, All);

class FTricityInputBlocker : public IInputProcessor
{
public:
	int32 Keys = 0, Mouse = 0, Analog = 0;
	FString LastKey;
	bool bPassThrough = false;      // set while the harness itself injects synthetic touches
	virtual void Tick(const float, FSlateApplication&, TSharedRef<ICursor>) override {}
	virtual bool HandleKeyDownEvent(FSlateApplication&, const FKeyEvent& E) override { ++Keys; LastKey = E.GetKey().ToString(); return true; }
	virtual bool HandleKeyUpEvent(FSlateApplication&, const FKeyEvent&) override { return true; }
	virtual bool HandleAnalogInputEvent(FSlateApplication&, const FAnalogInputEvent& E) override
	{
		if (FMath::Abs(E.GetAnalogValue()) > 0.2f) { ++Analog; }
		return true;
	}
	virtual bool HandleMouseMoveEvent(FSlateApplication&, const FPointerEvent&) override { if (bPassThrough) { return false; } ++Mouse; return true; }
	virtual bool HandleMouseButtonDownEvent(FSlateApplication&, const FPointerEvent&) override { if (bPassThrough) { return false; } ++Mouse; return true; }
	virtual bool HandleMouseButtonUpEvent(FSlateApplication&, const FPointerEvent&) override { return !bPassThrough; }
	virtual bool HandleMouseButtonDoubleClickEvent(FSlateApplication&, const FPointerEvent&) override { return true; }
	virtual bool HandleMouseWheelOrGestureEvent(FSlateApplication&, const FPointerEvent&, const FPointerEvent*) override { ++Mouse; return true; }
	virtual const TCHAR* GetDebugName() const override { return TEXT("TricityInputBlocker"); }
	int32 Total() const { return Keys + Analog; }    // mouse moves are reported but not counted as interference
};

namespace
{
	constexpr double SampleDt = 0.05;           // 20 Hz telemetry
	constexpr double WheelbaseCm = 270.0;       // approximate; only scales the pursuit gain

	TSharedPtr<FJsonValue> Num(double V) { return MakeShared<FJsonValueNumber>(V); }
	TSharedPtr<FJsonValue> Str(const FString& S) { return MakeShared<FJsonValueString>(S); }
	TSharedPtr<FJsonValue> Vec(const FVector& V)
	{
		return MakeShared<FJsonValueArray>(TArray<TSharedPtr<FJsonValue>>{Num(V.X), Num(V.Y), Num(V.Z)});
	}
	TSharedPtr<FJsonValue> Rot(const FRotator& R)
	{
		// [yaw, pitch, roll]
		return MakeShared<FJsonValueArray>(TArray<TSharedPtr<FJsonValue>>{Num(R.Yaw), Num(R.Pitch), Num(R.Roll)});
	}

	bool WriteJson(const FString& Path, const TSharedRef<FJsonObject>& Obj)
	{
		FString Out;
		const TSharedRef<TJsonWriter<>> W = TJsonWriterFactory<>::Create(&Out);
		FJsonSerializer::Serialize(Obj, W);
		return FFileHelper::SaveStringToFile(Out, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	}

	void SummarizeMs(const TArray<float>& In, const TSharedRef<FJsonObject>& O, const FString& Prefix)
	{
		if (In.Num() == 0)
		{
			return;
		}
		TArray<float> S = In;
		S.Sort();
		double Sum = 0.0;
		for (float V : S) { Sum += V; }
		O->SetNumberField(Prefix + TEXT("_avg"), Sum / S.Num());
		O->SetNumberField(Prefix + TEXT("_p50"), S[S.Num() / 2]);
		O->SetNumberField(Prefix + TEXT("_p95"), S[FMath::Min(S.Num() - 1, int32(S.Num() * 0.95))]);
		O->SetNumberField(Prefix + TEXT("_p99"), S[FMath::Min(S.Num() - 1, int32(S.Num() * 0.99))]);
		O->SetNumberField(Prefix + TEXT("_max"), S.Last());
	}
}

bool UTricityDriveTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	FString Spec;
	if (!FParse::Value(FCommandLine::Get(), TEXT("TricityDriveTest="), Spec))
	{
		return false;
	}
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld();
}

void UTricityDriveTestSubsystem::Deinitialize()
{
	CleanupPortalTestBlockers();
	if (InputBlocker.IsValid() && FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().UnregisterInputPreProcessor(InputBlocker);
	}
	InputBlocker.Reset();
	Super::Deinitialize();
}

void UTricityDriveTestSubsystem::CleanupPortalTestBlockers()
{
	for (auto& KV : PortalTestBlockers)
	{
		if (AActor* A = KV.Value.Get())
		{
			A->Destroy();
		}
	}
	PortalTestBlockers.Reset();
}

TSharedPtr<FJsonObject> UTricityDriveTestSubsystem::BuildPortalSummary() const
{
	const UWorld* World = GetWorld();
	const UTricityPortalSubsystem* Sub = World ? World->GetSubsystem<UTricityPortalSubsystem>() : nullptr;
	if (!Sub || !Sub->HasAnyRegisteredPortalActors())
	{
		return nullptr;
	}
	const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
	// Registry telemetry
	const TSharedRef<FJsonObject> Reg = MakeShared<FJsonObject>();
	Reg->SetNumberField(TEXT("lookups"), (double)Sub->GetRegistryLookupCount());
	Reg->SetNumberField(TEXT("hits"), (double)Sub->GetRegistryHitCount());
	Reg->SetNumberField(TEXT("world_fallbacks"), (double)Sub->GetWorldFallbackCount());
	Reg->SetNumberField(TEXT("avg_lookup_us"), Sub->GetAverageLookupMicroseconds());
	Reg->SetNumberField(TEXT("active_occupants"), Sub->GetActiveOccupantCount());
	Reg->SetNumberField(TEXT("disconnect_cleanups"), Sub->GetDisconnectCleanupCount());
	Reg->SetNumberField(TEXT("endplay_cleanups"), Sub->GetEndPlayCleanupCount());
	O->SetObjectField(TEXT("registry"), Reg);

	// Entrances
	TArray<ATricityPortalEntrance*> Ents;
	Sub->GetAllEntrances(Ents);
	TArray<TSharedPtr<FJsonValue>> EntArr;
	for (const ATricityPortalEntrance* E : Ents)
	{
		if (!E) { continue; }
		const TSharedRef<FJsonObject> EO = MakeShared<FJsonObject>();
		EO->SetStringField(TEXT("id"), E->EntranceId);
		EO->SetStringField(TEXT("pair"), E->GetEffectivePairId());
		EO->SetBoolField(TEXT("leads_into_interior"), E->bLeadsIntoInterior);
		EO->SetNumberField(TEXT("transfers"), E->GetTransferCount());
		EO->SetNumberField(TEXT("rejected_vehicle"), E->GetRejectedVehicleCount());
		EO->SetNumberField(TEXT("rejected_unsupported"), E->GetRejectedUnsupportedPawnCount());
		EO->SetNumberField(TEXT("rejected_blocked"), E->GetRejectedBlockedCount());
		EO->SetNumberField(TEXT("rejected_no_floor"), E->GetRejectedNoFloorCount());
		EO->SetNumberField(TEXT("rejected_missing_pair"), E->GetRejectedMissingPairCount());
		EO->SetNumberField(TEXT("rejected_not_ready"), E->GetRejectedNotReadyCount());
		EO->SetNumberField(TEXT("rejected_ext_not_ready"), E->GetRejectedExteriorNotReadyCount());
		EO->SetNumberField(TEXT("rejected_reloc_failed"), E->GetRejectedRelocationFailedCount());
		EntArr.Add(MakeShared<FJsonValueObject>(EO));
	}
	O->SetArrayField(TEXT("entrances"), EntArr);

	// Windows
	TArray<ATricityPortalWindow*> Wins;
	Sub->GetAllWindows(Wins);
	TArray<TSharedPtr<FJsonValue>> WinArr;
	for (const ATricityPortalWindow* W : Wins)
	{
		if (!W) { continue; }
		const TSharedRef<FJsonObject> WO = MakeShared<FJsonObject>();
		WO->SetStringField(TEXT("id"), W->WindowId);
		WO->SetBoolField(TEXT("benchmark_only"), W->bBenchmarkOnly);
		WO->SetBoolField(TEXT("active"), W->IsCaptureActive());
		WO->SetNumberField(TEXT("captures"), W->GetCaptureCount());
		WO->SetNumberField(TEXT("rt_w"), W->GetCaptureSize().X);
		WO->SetNumberField(TEXT("rt_h"), W->GetCaptureSize().Y);
		WO->SetNumberField(TEXT("last_cpu_ms"), W->GetLastCaptureCpuMs());
		WO->SetNumberField(TEXT("avg_cpu_ms"), W->GetAverageCaptureCpuMs());
		WO->SetNumberField(TEXT("max_cpu_ms"), W->GetMaxCaptureCpuMs());
		WO->SetNumberField(TEXT("vp_aspect"), W->GetLastViewportAspect());
		WO->SetNumberField(TEXT("rt_aspect"), W->GetLastRenderTargetAspect());
		WO->SetBoolField(TEXT("global_clip_plane"), W->IsGlobalClipPlaneEnabled());
		WO->SetStringField(TEXT("capture_source"), W->GetCaptureSourceName());
		WinArr.Add(MakeShared<FJsonValueObject>(WO));
	}
	O->SetArrayField(TEXT("windows"), WinArr);

	// Exterior streaming sources
	TArray<ATricityExteriorStreamingSource*> Srcs;
	Sub->GetAllExteriorSources(Srcs);
	TArray<TSharedPtr<FJsonValue>> SrcArr;
	for (const ATricityExteriorStreamingSource* S : Srcs)
	{
		if (!S) { continue; }
		const TSharedRef<FJsonObject> SO = MakeShared<FJsonObject>();
		SO->SetStringField(TEXT("building_id"), S->BuildingId);
		SO->SetBoolField(TEXT("retaining"), S->IsRetaining());
		SO->SetBoolField(TEXT("source_enabled"), S->IsStreamingSourceEnabled());
		SO->SetBoolField(TEXT("streaming_completed"), S->IsExteriorStreamingCompleted());
		SO->SetNumberField(TEXT("request_count"), S->GetActiveRequestCount());
		SO->SetNumberField(TEXT("enable_count"), S->GetEnableCount());
		SO->SetNumberField(TEXT("disable_count"), S->GetDisableCount());
		TArray<TSharedPtr<FJsonValue>> Reqs;
		for (const FString& RName : S->GetActiveRequestNames()) { Reqs.Add(Str(RName)); }
		SO->SetArrayField(TEXT("requests"), Reqs);
		SrcArr.Add(MakeShared<FJsonValueObject>(SO));
	}
	O->SetArrayField(TEXT("exterior_sources"), SrcArr);

	// Interiors
	TArray<ATricityBuildingInterior*> Ints;
	Sub->GetAllInteriors(Ints);
	TArray<TSharedPtr<FJsonValue>> IntArr;
	for (const ATricityBuildingInterior* I : Ints)
	{
		if (!I) { continue; }
		const TSharedRef<FJsonObject> IO = MakeShared<FJsonObject>();
		IO->SetStringField(TEXT("building_id"), I->BuildingId);
		IO->SetStringField(TEXT("state"), ATricityBuildingInterior::GetStateName(I->GetState()));
		IO->SetBoolField(TEXT("loaded"), I->IsInteriorLoaded());
		IO->SetBoolField(TEXT("entry_safe"), I->IsEntrySafe());
		IO->SetNumberField(TEXT("auth_occupants"), I->GetAuthoritativeOccupantCount());
		IO->SetNumberField(TEXT("load_count"), I->GetLoadCount());
		IO->SetNumberField(TEXT("unload_count"), I->GetUnloadCount());
		IO->SetNumberField(TEXT("interrupted_count"), I->GetInterruptedLoadCount());
		IO->SetNumberField(TEXT("last_geo_s"), I->GetLastGeometrySeconds());
		IO->SetNumberField(TEXT("last_col_s"), I->GetLastCollisionSeconds());
		IO->SetNumberField(TEXT("last_ready_s"), I->GetLastReadySeconds());
		IO->SetNumberField(TEXT("last_unload_s"), I->GetLastUnloadSeconds());
		IO->SetNumberField(TEXT("last_dist_m"), I->GetLastCameraDistance() / 100.0);
		IntArr.Add(MakeShared<FJsonValueObject>(IO));
	}
	O->SetArrayField(TEXT("interiors"), IntArr);

	// Persistent traffic vehicle
	if (const ATricityPersistentTrafficDriver* TD = Sub->GetPrimaryTrafficDriver())
	{
		const TSharedRef<FJsonObject> TO = MakeShared<FJsonObject>();
		const AWheeledVehiclePawn* V = TD->GetVehicle();
		TO->SetBoolField(TEXT("valid"), IsValid(V));
		TO->SetStringField(TEXT("class"), IsValid(V) ? V->GetClass()->GetPathName() : TEXT("none"));
		TO->SetBoolField(TEXT("is_wheeled_vehicle"), IsValid(V) && V->IsA<AWheeledVehiclePawn>());
		TO->SetNumberField(TEXT("speed_kph"), TD->GetCurrentSpeedKph());
		TO->SetNumberField(TEXT("wheels_in_contact"), TD->GetWheelsInContact());
		TO->SetNumberField(TEXT("rpm"), TD->GetEngineRpm());
		TO->SetNumberField(TEXT("total_distance_m"), TD->GetTotalDistanceMovedMeters());
		if (IsValid(V)) { TO->SetField(TEXT("loc"), Vec(V->GetActorLocation())); }
		O->SetObjectField(TEXT("traffic_vehicle"), TO);
	}
	return O;
}

TStatId UTricityDriveTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UTricityDriveTestSubsystem, STATGROUP_Tickables);
}

void UTricityDriveTestSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	FString Spec;
	FParse::Value(FCommandLine::Get(), TEXT("TricityDriveTest="), Spec);
	Root = MakeShared<FJsonObject>();
	if (!LoadSpec(Spec))
	{
		UE_LOG(LogTricityDrive, Error, TEXT("[TricityDrive] cannot read spec '%s'"), *Spec);
		return;
	}
	bActive = true;
	Phase = EPhase::Boot;
	if (bBlockPhysicalInput && FSlateApplication::IsInitialized())
	{
		InputBlocker = MakeShared<FTricityInputBlocker>();
		FSlateApplication::Get().RegisterInputPreProcessor(InputBlocker, 0);
	}
	UE_LOG(LogTricityDrive, Display, TEXT("[TricityDrive] armed: %d scenarios, out=%s, map=%s"),
		Scenarios.Num(), *OutDir, *InWorld.GetOutermost()->GetName());
}

bool UTricityDriveTestSubsystem::LoadSpec(const FString& Path)
{
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *Path))
	{
		return false;
	}
	TSharedPtr<FJsonObject> J;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), J) || !J.IsValid())
	{
		return false;
	}
	OutDir = J->GetStringField(TEXT("out_dir"));
	J->TryGetNumberField(TEXT("warmup_s"), WarmupS);
	J->TryGetBoolField(TEXT("probe_only"), bProbeOnly);
	J->TryGetBoolField(TEXT("block_physical_input"), bBlockPhysicalInput);
	J->TryGetStringField(TEXT("lod_mesh_prefix"), LodMeshPrefix);
	{
		const TArray<TSharedPtr<FJsonValue>>* VArr = nullptr;
		if (J->TryGetArrayField(TEXT("views"), VArr))
		{
			for (const TSharedPtr<FJsonValue>& VV : *VArr)
			{
				const TSharedPtr<FJsonObject> O = VV->AsObject();
				FTricityView V;
				V.Name = O->GetStringField(TEXT("name"));
				const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
				if (O->TryGetArrayField(TEXT("loc"), A) && A->Num() == 3) { V.Loc = FVector((*A)[0]->AsNumber(), (*A)[1]->AsNumber(), (*A)[2]->AsNumber()); }
				if (O->TryGetArrayField(TEXT("look_at"), A) && A->Num() == 3) { V.LookAt = FVector((*A)[0]->AsNumber(), (*A)[1]->AsNumber(), (*A)[2]->AsNumber()); }
				O->TryGetNumberField(TEXT("fov"), V.Fov);
				O->TryGetNumberField(TEXT("settle_s"), V.SettleS);
				O->TryGetNumberField(TEXT("measure_s"), V.MeasureS);
				O->TryGetStringField(TEXT("weather_preset"), V.WeatherPreset);
				O->TryGetStringField(TEXT("env_profile"), V.EnvProfile);
				O->TryGetNumberField(TEXT("fps_cap"), V.FpsCap);
				const TArray<TSharedPtr<FJsonValue>>* CA = nullptr;
				if (O->TryGetArrayField(TEXT("console_cmds"), CA))
				{
					for (const TSharedPtr<FJsonValue>& CV : *CA) { V.ConsoleCommands.Add(CV->AsString()); }
				}
				if (O->TryGetArrayField(TEXT("hide_actor_tags"), CA))
				{
					for (const TSharedPtr<FJsonValue>& CV : *CA) { V.HideActorTags.Add(CV->AsString()); }
				}
				Views.Add(V);
			}
		}
	}
	Root->SetStringField(TEXT("spec"), Path);
	Root->SetStringField(TEXT("label"), J->HasField(TEXT("label")) ? J->GetStringField(TEXT("label")) : TEXT(""));

	const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
	if (J->TryGetArrayField(TEXT("scenarios"), Arr))
	{
		for (const TSharedPtr<FJsonValue>& V : *Arr)
		{
			const TSharedPtr<FJsonObject> S = V->AsObject();
			FTricityScenario Sc;
			Sc.Name = S->GetStringField(TEXT("name"));
			S->TryGetBoolField(TEXT("use_player_start"), Sc.bUsePlayerStart);
			const TArray<TSharedPtr<FJsonValue>>* P = nullptr;
			if (S->TryGetArrayField(TEXT("start"), P) && P->Num() == 3)
			{
				Sc.Start = FVector((*P)[0]->AsNumber(), (*P)[1]->AsNumber(), (*P)[2]->AsNumber());
			}
			S->TryGetNumberField(TEXT("yaw"), Sc.Yaw);
			S->TryGetNumberField(TEXT("settle_s"), Sc.SettleS);
			S->TryGetNumberField(TEXT("duration_s"), Sc.DurationS);
			S->TryGetNumberField(TEXT("stop_s"), Sc.StopS);
			if (S->TryGetArrayField(TEXT("keys"), P))
			{
				for (const TSharedPtr<FJsonValue>& K : *P)
				{
					const TSharedPtr<FJsonObject> KO = K->AsObject();
					FTricityKeyHold H;
					H.Key = FKey(FName(*KO->GetStringField(TEXT("key"))));
					H.T0 = KO->GetNumberField(TEXT("t0"));
					H.T1 = KO->GetNumberField(TEXT("t1"));
					if (!H.Key.IsValid())
					{
						Notes.Add(FString::Printf(TEXT("%s: invalid key %s"), *Sc.Name, *KO->GetStringField(TEXT("key"))));
						continue;
					}
					Sc.Keys.Add(H);
				}
			}
			if (S->TryGetArrayField(TEXT("path"), P))
			{
				for (const TSharedPtr<FJsonValue>& Pt : *P)
				{
					const TArray<TSharedPtr<FJsonValue>>& A = Pt->AsArray();
					FTricityPathPoint PP;
					PP.P = FVector2D(A[0]->AsNumber(), A[1]->AsNumber());
					PP.Kph = A.Num() > 2 ? A[2]->AsNumber() : 30.0;
					Sc.Path.Add(PP);
				}
			}
			if (S->TryGetArrayField(TEXT("shots"), P))
			{
				for (const TSharedPtr<FJsonValue>& Sh : *P)
				{
					const TSharedPtr<FJsonObject> O = Sh->AsObject();
					Sc.Shots.Add({O->GetNumberField(TEXT("t")), O->GetStringField(TEXT("name"))});
				}
				Sc.Shots.Sort([](const auto& A, const auto& B) { return A.Key < B.Key; });
			}
			if (S->TryGetArrayField(TEXT("events"), P))
			{
				for (const TSharedPtr<FJsonValue>& E : *P)
				{
					const TSharedPtr<FJsonObject> O = E->AsObject();
					Sc.Events.Add({O->GetNumberField(TEXT("t")), O->GetStringField(TEXT("type"))});
				}
				Sc.Events.Sort([](const auto& A, const auto& B) { return A.Key < B.Key; });
			}
			S->TryGetStringField(TEXT("weather_preset"), Sc.WeatherPreset);
			S->TryGetNumberField(TEXT("weather_blend_s"), Sc.WeatherBlendS);
			S->TryGetStringField(TEXT("env_profile"), Sc.EnvProfile);
			S->TryGetStringField(TEXT("traction_mode"), Sc.TractionMode);
			S->TryGetNumberField(TEXT("fps_cap"), Sc.FpsCap);
			S->TryGetNumberField(TEXT("wetness_override"), Sc.WetnessOverride);
			S->TryGetNumberField(TEXT("puddle_override"), Sc.PuddleOverride);
			S->TryGetNumberField(TEXT("profile_gpu_at_t"), Sc.ProfileGpuAtT);
			S->TryGetBoolField(TEXT("hide_hud"), Sc.bHideHud);
			S->TryGetBoolField(TEXT("disable_screen_messages"), Sc.bDisableScreenMessages);
			if (S->TryGetArrayField(TEXT("console_cmds"), P))
			{
				for (const TSharedPtr<FJsonValue>& CV : *P)
				{
					Sc.ConsoleCommands.Add(CV->AsString());
				}
			}
			if (S->TryGetArrayField(TEXT("hide_actor_tags"), P))
			{
				for (const TSharedPtr<FJsonValue>& CV : *P)
				{
					Sc.HideActorTags.Add(CV->AsString());
				}
			}
			Scenarios.Add(MoveTemp(Sc));
		}
	}
	IFileManager::Get().MakeDirectory(*(OutDir / TEXT("shots")), true);
	return true;
}

APlayerController* UTricityDriveTestSubsystem::GetPC() const
{
	return GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
}

AWheeledVehiclePawn* UTricityDriveTestSubsystem::GetCar() const
{
	const APlayerController* PC = GetPC();
	if (AWheeledVehiclePawn* Car = PC ? Cast<AWheeledVehiclePawn>(PC->GetPawn()) : nullptr)
	{
		return Car;
	}
	// on foot (E enter/exit): keep measuring the car the player left
	const UTricityVehicleEnterExitSubsystem* EE = GetWorld() ? GetWorld()->GetSubsystem<UTricityVehicleEnterExitSubsystem>() : nullptr;
	return EE ? EE->GetVehicle() : nullptr;
}

UChaosWheeledVehicleMovementComponent* UTricityDriveTestSubsystem::GetMov() const
{
	const AWheeledVehiclePawn* Car = GetCar();
	return Car ? Cast<UChaosWheeledVehicleMovementComponent>(Car->GetVehicleMovementComponent()) : nullptr;
}

bool UTricityDriveTestSubsystem::StreamingDone() const
{
	const UWorld* World = GetWorld();
	if (!World || !World->GetWorldPartition())
	{
		return true;
	}
	const UWorldPartitionSubsystem* WP = World->GetSubsystem<UWorldPartitionSubsystem>();
	return !WP || WP->IsStreamingCompleted();
}

void UTricityDriveTestSubsystem::Probe()
{
	UWorld* World = GetWorld();
	const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
	E->SetStringField(TEXT("map"), World->GetOutermost()->GetName());
	E->SetBoolField(TEXT("world_partition"), World->GetWorldPartition() != nullptr);
	E->SetStringField(TEXT("world_type"), World->WorldType == EWorldType::Game ? TEXT("Game") : (World->WorldType == EWorldType::PIE ? TEXT("PIE") : TEXT("Other")));
	E->SetStringField(TEXT("game_mode"), World->GetAuthGameMode() ? World->GetAuthGameMode()->GetClass()->GetPathName() : TEXT("none"));
	E->SetStringField(TEXT("command_line"), FCommandLine::Get());
	E->SetStringField(TEXT("rhi"), GDynamicRHI ? GDynamicRHI->GetName() : TEXT("none"));
	E->SetStringField(TEXT("gpu_adapter"), GRHIAdapterName);
	E->SetStringField(TEXT("gpu_driver"), GRHIAdapterUserDriverVersion);
	E->SetStringField(TEXT("build"), WITH_EDITOR ? TEXT("UnrealEditor -game (uncooked, development editor binaries)") : TEXT("packaged"));
	if (GEngine && GEngine->GameViewport && GEngine->GameViewport->Viewport)
	{
		const FIntPoint Sz = GEngine->GameViewport->Viewport->GetSizeXY();
		E->SetStringField(TEXT("viewport"), FString::Printf(TEXT("%dx%d"), Sz.X, Sz.Y));
	}

	TArray<TSharedPtr<FJsonValue>> Starts;
	for (TActorIterator<APlayerStart> It(World); It; ++It)
	{
		const TSharedRef<FJsonObject> S = MakeShared<FJsonObject>();
		S->SetStringField(TEXT("name"), It->GetActorNameOrLabel());
		S->SetField(TEXT("loc"), Vec(It->GetActorLocation()));
		S->SetField(TEXT("rot"), Rot(It->GetActorRotation()));
		Starts.Add(MakeShared<FJsonValueObject>(S));
	}
	E->SetArrayField(TEXT("player_starts"), Starts);

	const UAmityStartMenu* Menu = World->GetSubsystem<UAmityStartMenu>();
	E->SetBoolField(TEXT("start_menu_subsystem"), Menu != nullptr);
	E->SetBoolField(TEXT("start_menu_open"), Menu && Menu->IsMenuOpen());
	E->SetBoolField(TEXT("world_paused"), World->IsPaused());

	APlayerController* PC = GetPC();
	E->SetStringField(TEXT("player_controller"), PC ? PC->GetClass()->GetPathName() : TEXT("none"));
	E->SetStringField(TEXT("player_input"), PC && PC->PlayerInput ? PC->PlayerInput->GetClass()->GetName() : TEXT("none"));
	APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	E->SetStringField(TEXT("pawn"), Pawn ? Pawn->GetClass()->GetPathName() : TEXT("none"));
	E->SetBoolField(TEXT("pawn_is_wheeled_vehicle"), Cast<AWheeledVehiclePawn>(Pawn) != nullptr);
	E->SetBoolField(TEXT("possessed_by_player"), Pawn && Pawn->GetController() == PC);
	if (Pawn)
	{
		E->SetField(TEXT("pawn_loc"), Vec(Pawn->GetActorLocation()));
		E->SetField(TEXT("pawn_rot"), Rot(Pawn->GetActorRotation()));
		double Best = TNumericLimits<double>::Max();
		for (TActorIterator<APlayerStart> It(World); It; ++It)
		{
			Best = FMath::Min(Best, FVector::Dist2D(It->GetActorLocation(), Pawn->GetActorLocation()));
		}
		E->SetNumberField(TEXT("pawn_xy_dist_to_player_start_cm"), Best);
	}

	if (AWheeledVehiclePawn* Car = GetCar())
	{
		USkeletalMeshComponent* Mesh = Car->GetMesh();
		E->SetStringField(TEXT("skeletal_mesh"), Mesh && Mesh->GetSkeletalMeshAsset() ? Mesh->GetSkeletalMeshAsset()->GetPathName() : TEXT("none"));
		E->SetStringField(TEXT("anim_instance"), Mesh && Mesh->GetAnimInstance() ? Mesh->GetAnimInstance()->GetClass()->GetPathName() : TEXT("none"));
		E->SetBoolField(TEXT("simulating_physics"), Mesh && Mesh->IsSimulatingPhysics());
		E->SetNumberField(TEXT("mass_kg"), Mesh ? Mesh->GetMass() : 0.0);
		TArray<TSharedPtr<FJsonValue>> Bones;
		if (Mesh)
		{
			for (int32 i = 0; i < Mesh->GetNumBones(); ++i)
			{
				Bones.Add(Str(Mesh->GetBoneName(i).ToString()));
			}
		}
		E->SetArrayField(TEXT("bones"), Bones);
		if (UChaosWheeledVehicleMovementComponent* Mov = GetMov())
		{
			E->SetNumberField(TEXT("num_wheels"), Mov->GetNumWheels());
			E->SetNumberField(TEXT("engine_max_rpm"), Mov->GetEngineMaxRotationSpeed());
			TArray<TSharedPtr<FJsonValue>> Wheels;
			for (const UChaosVehicleWheel* W : Mov->Wheels)
			{
				if (!W) { continue; }
				const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
				O->SetStringField(TEXT("class"), W->GetClass()->GetName());
				O->SetNumberField(TEXT("radius_cm"), W->WheelRadius);
				O->SetNumberField(TEXT("width_cm"), W->WheelWidth);
				O->SetNumberField(TEXT("max_steer_deg"), W->MaxSteerAngle);
				Wheels.Add(MakeShared<FJsonValueObject>(O));
			}
			E->SetArrayField(TEXT("wheels"), Wheels);
		}
	}

	// keys the live Enhanced Input subsystem maps to each template action
	if (PC && PC->GetLocalPlayer())
	{
		if (const UEnhancedInputLocalPlayerSubsystem* EIS = PC->GetLocalPlayer()->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>())
		{
			const UInputMappingContext* IMC = LoadObject<UInputMappingContext>(nullptr, TEXT("/Game/VehicleTemplate/Input/IMC_Default.IMC_Default"));
			E->SetBoolField(TEXT("imc_default_active"), IMC && EIS->HasMappingContext(IMC));
			const TSharedRef<FJsonObject> Map = MakeShared<FJsonObject>();
			for (const TCHAR* A : {TEXT("IA_Throttle"), TEXT("IA_Brake"), TEXT("IA_Steering"), TEXT("IA_Handbrake"), TEXT("IA_Reset"), TEXT("IA_ToggleCamera"), TEXT("IA_LookAround")})
			{
				const FString Path = FString::Printf(TEXT("/Game/VehicleTemplate/Input/Actions/%s.%s"), A, A);
				if (const UInputAction* IA = LoadObject<UInputAction>(nullptr, *Path))
				{
					TArray<TSharedPtr<FJsonValue>> Keys;
					for (const FKey& K : EIS->QueryKeysMappedToAction(IA))
					{
						if (!K.IsGamepadKey()) { Keys.Add(Str(K.ToString())); }
					}
					Map->SetArrayField(A, Keys);
				}
			}
			E->SetObjectField(TEXT("keyboard_mouse_bindings"), Map);
		}
	}
	Root->SetObjectField(TEXT("environment"), E);
	UE_LOG(LogTricityDrive, Display, TEXT("[TricityDrive] probe: pawn=%s gm=%s starts=%d menu=%d paused=%d"),
		Pawn ? *Pawn->GetClass()->GetName() : TEXT("none"), *E->GetStringField(TEXT("game_mode")), Starts.Num(),
		Menu != nullptr, World->IsPaused());
}

void UTricityDriveTestSubsystem::Teleport(const FVector& Loc, const FRotator& R)
{
	// On foot (-TricityStartOnFoot): move the possessed character, not the parked car (walk specs used to start at
	// the PlayerStart because only the car was moved).
	if (APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr)
	{
		APawn* Pawn = PC->GetPawn();
		if (Pawn && !Pawn->IsA<AWheeledVehiclePawn>())
		{
			Pawn->SetActorLocationAndRotation(Loc, R, false, nullptr, ETeleportType::TeleportPhysics);
			PC->SetControlRotation(R);
			if (UPawnMovementComponent* PM = Pawn->GetMovementComponent())
			{
				PM->StopMovementImmediately();
			}
			return;
		}
	}
	AWheeledVehiclePawn* Car = GetCar();
	if (!Car)
	{
		return;
	}
	Car->SetActorLocationAndRotation(Loc, R, false, nullptr, ETeleportType::ResetPhysics);
	if (USkeletalMeshComponent* Mesh = Car->GetMesh())
	{
		Mesh->SetPhysicsLinearVelocity(FVector::ZeroVector);
		Mesh->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
	}
	if (UChaosWheeledVehicleMovementComponent* Mov = GetMov())
	{
		Mov->ResetVehicle();
		Mov->SetThrottleInput(0.f);
		Mov->SetBrakeInput(0.f);
		Mov->SetSteeringInput(0.f);
		Mov->SetHandbrakeInput(false);
	}
	// ResetVehicle() destroys & recreates Chaos physics state from wheel setup; re-apply active traction profile immediately
	if (UWorld* World = GetWorld())
	{
		if (UTricityEnvironmentSubsystem* Env = World->GetSubsystem<UTricityEnvironmentSubsystem>())
		{
			if (Env->IsDirectorActive())
			{
				Env->SetSurfaceTractionMode(Env->GetSurfaceTractionMode());
			}
		}
	}
}

void UTricityDriveTestSubsystem::SetKey(FTricityKeyHold& K, bool bDown)
{
	if (K.bDown == bDown)
	{
		return;
	}
	K.bDown = bDown;
	if (GEngine && GEngine->GameViewport)
	{
		// Same entry point Slate uses for real keyboard events on the game viewport.
		const FInputKeyEventArgs Args(GEngine->GameViewport->Viewport, 0, K.Key, bDown ? IE_Pressed : IE_Released, bDown ? 1.f : 0.f, false);
		GEngine->GameViewport->InputKey(Args);
	}
	UE_LOG(LogTricityDrive, Display, TEXT("[TricityDrive] key %s %s"), *K.Key.ToString(), bDown ? TEXT("down") : TEXT("up"));
}

void UTricityDriveTestSubsystem::ReleaseAllKeys()
{
	if (Scenarios.IsValidIndex(Current))
	{
		for (FTricityKeyHold& K : Scenarios[Current].Keys)
		{
			SetKey(K, false);
		}
	}
}

void UTricityDriveTestSubsystem::ApplyAutopilot(double T)
{
	FTricityScenario& Sc = Scenarios[Current];
	AWheeledVehiclePawn* Car = GetCar();
	UChaosWheeledVehicleMovementComponent* Mov = GetMov();
	if (!Car || !Mov || Sc.Path.Num() < 2)
	{
		return;
	}
	const FVector Loc = Car->GetActorLocation();
	const FVector2D P(Loc.X, Loc.Y);

	// advance along the path: nearest point in a forward window
	int32 Best = PathIdx;
	double BestD = TNumericLimits<double>::Max();
	for (int32 i = PathIdx; i < FMath::Min(Sc.Path.Num(), PathIdx + 40); ++i)
	{
		const double D = FVector2D::DistSquared(P, Sc.Path[i].P);
		if (D < BestD) { BestD = D; Best = i; }
	}
	PathIdx = Best;
	// distance-based completion only near the end of the path: out-and-back / loop routes pass close to their final
	// point early (R6 "completed" after 3.5 s / 28 m)
	if (PathIdx >= Sc.Path.Num() - 1 || (PathIdx >= Sc.Path.Num() - 10 && FVector2D::Distance(P, Sc.Path.Last().P) < 400.0))
	{
		bPathDone = true;
		PathDoneT = T;
		UE_LOG(LogTricityDrive, Display, TEXT("[TricityDrive] %s path done at t=%.2f"), *Sc.Name, T);
		return;
	}

	const double SpeedKph = Mov->GetForwardSpeed() * 0.036;
	const double Ld = FMath::Clamp(500.0 + 0.6 * FMath::Abs(SpeedKph) / 3.6 * 100.0, 500.0, 1800.0);
	FVector2D Target = Sc.Path.Last().P;
	double TargetKph = Sc.Path[PathIdx].Kph;
	double Acc = 0.0;
	for (int32 i = PathIdx; i < Sc.Path.Num() - 1; ++i)
	{
		Acc += FVector2D::Distance(Sc.Path[i].P, Sc.Path[i + 1].P);
		TargetKph = FMath::Min(TargetKph, Sc.Path[i + 1].Kph);   // slow before bends ahead
		if (Acc >= Ld)
		{
			Target = Sc.Path[i + 1].P;
			break;
		}
	}
	// speed horizon: also look ~25 m beyond the steering target for bends
	double Ahead = 0.0;
	for (int32 i = PathIdx; i < Sc.Path.Num() - 1 && Ahead < Ld + 2500.0; ++i)
	{
		Ahead += FVector2D::Distance(Sc.Path[i].P, Sc.Path[i + 1].P);
		TargetKph = FMath::Min(TargetKph, Sc.Path[i + 1].Kph + Ahead / 100.0 * 0.6);
	}

	const FVector Local = Car->GetActorRotation().UnrotateVector(FVector(Target.X - Loc.X, Target.Y - Loc.Y, 0.0));
	const double Alpha = FMath::Atan2(Local.Y, Local.X);
	const double Delta = FMath::Atan2(2.0 * WheelbaseCm * FMath::Sin(Alpha), Ld);
	double MaxSteer = 40.0;
	if (Mov->Wheels.Num() > 0 && Mov->Wheels[0])
	{
		MaxSteer = FMath::Max(10.0, (double)Mov->Wheels[0]->MaxSteerAngle);
	}
	// The template car's steering is non-linear (measured run_02: input 0.15 -> 0.7 deg, 0.4 -> 4.5 deg,
	// i.e. wheel angle ~ MaxSteer * input^2.2 at low speed). Invert that curve as feed-forward and trim
	// the remainder with an integrator on the *measured* front-wheel angle.
	const double DesiredDeg = FMath::Clamp(FMath::RadiansToDegrees(Delta), -MaxSteer, MaxSteer);
	const double FF = FMath::Sign(DesiredDeg) * FMath::Pow(FMath::Abs(DesiredDeg) / MaxSteer, 0.45);
	double ActualDeg = 0.0;
	int32 NFront = 0;
	for (int32 i = 0; i < Mov->Wheels.Num(); ++i)
	{
		if (Mov->Wheels[i] && Mov->Wheels[i]->MaxSteerAngle > 0.f) { ActualDeg += Mov->Wheels[i]->GetSteerAngle(); ++NFront; }
	}
	ActualDeg = NFront ? ActualDeg / NFront : DesiredDeg;
	const double Dt = GetWorld() ? GetWorld()->GetDeltaSeconds() : 1.0 / 60.0;
	SteerBias = FMath::Clamp(SteerBias + 0.04 * (DesiredDeg - ActualDeg) * Dt, -0.35, 0.35);
	const float Steer = FMath::Clamp(float(FF + SteerBias), -1.f, 1.f);

	const double Err = TargetKph - SpeedKph;
	const float Throttle = Err > 0.0 ? FMath::Clamp(float(Err / 8.0), 0.f, 1.f) : 0.f;
	const float Brake = Err < -3.0 ? FMath::Clamp(float(-Err / 10.0), 0.f, 1.f) : 0.f;
	Mov->SetSteeringInput(Steer);
	Mov->SetThrottleInput(Throttle);
	Mov->SetBrakeInput(Brake);
	Mov->SetHandbrakeInput(false);
}

void UTricityDriveTestSubsystem::Shot(const FString& Name, bool bShowUI)
{
	const FString File = FPaths::ConvertRelativePathToFull(OutDir / TEXT("shots") / Name + TEXT(".png"));
	ShotCooldownFrames = 3;
	FScreenshotRequest::RequestScreenshot(File, bShowUI, false);
	UE_LOG(LogTricityDrive, Display, TEXT("[TricityDrive] screenshot %s (ui=%d)"), *File, bShowUI ? 1 : 0);
}

void UTricityDriveTestSubsystem::ApplyHiddenActorTags(const TArray<FString>& TagsToHide)
{
	// Restore any actors hidden by a previous stage/view first
	for (const TWeakObjectPtr<AActor>& WeakA : HiddenStageActors)
	{
		if (AActor* A = WeakA.Get())
		{
			A->SetActorHiddenInGame(false);
		}
	}
	HiddenStageActors.Reset();

	UWorld* World = GetWorld();
	if (!World || TagsToHide.Num() == 0)
	{
		return;
	}
	TSet<FName> TagSet;
	for (const FString& T : TagsToHide)
	{
		TagSet.Add(FName(*T));
	}
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		AActor* A = *It;
		if (!A) { continue; }
		bool bMatch = false;
		for (const FName& TN : A->Tags)
		{
			if (TagSet.Contains(TN)) { bMatch = true; break; }
		}
		if (bMatch && !A->IsHidden())
		{
			A->SetActorHiddenInGame(true);
			HiddenStageActors.Add(A);
		}
	}
	UE_LOG(LogTricityDrive, Display, TEXT("[TricityDrive] ApplyHiddenActorTags: hid %d actors across %d tags"),
		HiddenStageActors.Num(), TagsToHide.Num());
}

void UTricityDriveTestSubsystem::Sample(double T, const TCHAR* PhaseName)
{
	UWorld* World = GetWorld();
	AWheeledVehiclePawn* Car = GetCar();
	UChaosWheeledVehicleMovementComponent* Mov = GetMov();
	if (!Car || !Mov)
	{
		return;
	}
	const TSharedRef<FJsonObject> S = MakeShared<FJsonObject>();
	S->SetNumberField(TEXT("t"), T);
	S->SetStringField(TEXT("phase"), PhaseName);
	S->SetField(TEXT("loc"), Vec(Car->GetActorLocation()));
	S->SetField(TEXT("rot"), Rot(Car->GetActorRotation()));
	S->SetField(TEXT("vel"), Vec(Car->GetVelocity()));
	if (const USkeletalMeshComponent* Mesh = Car->GetMesh())
	{
		S->SetField(TEXT("ang_vel_deg"), Vec(Mesh->GetPhysicsAngularVelocityInDegrees()));
	}
	S->SetNumberField(TEXT("chassis_hits"), TotalChassisHits);
	S->SetNumberField(TEXT("kph"), Mov->GetForwardSpeed() * 0.036);
	S->SetNumberField(TEXT("gear"), Mov->GetCurrentGear());
	S->SetNumberField(TEXT("rpm"), Mov->GetEngineRotationSpeed());
	S->SetNumberField(TEXT("in_throttle"), Mov->GetThrottleInput());
	S->SetNumberField(TEXT("in_brake"), Mov->GetBrakeInput());
	S->SetNumberField(TEXT("in_steer"), Mov->GetSteeringInput());
	S->SetBoolField(TEXT("in_handbrake"), Mov->GetHandbrakeInput());

	TArray<TSharedPtr<FJsonValue>> Held;
	if (Scenarios.IsValidIndex(Current))
	{
		for (const FTricityKeyHold& K : Scenarios[Current].Keys)
		{
			if (K.bDown) { Held.Add(Str(K.Key.ToString())); }
		}
	}
	S->SetArrayField(TEXT("keys"), Held);

	TArray<TSharedPtr<FJsonValue>> Wheels;
	int32 AbsCount = 0;
	int32 SlipCount = 0;
	for (int32 i = 0; i < Mov->GetNumWheels(); ++i)
	{
		const FWheelStatus& W = Mov->GetWheelState(i);
		const UChaosVehicleWheel* WO = Mov->Wheels.IsValidIndex(i) ? Mov->Wheels[i].Get() : nullptr;
		if (W.bABSActivated) { ++AbsCount; }
		if (W.bIsSlipping) { ++SlipCount; }
		// [contact, normalized suspension length, spring force, hit z, slipping, steer deg, spin deg, slip_angle, abs]
		Wheels.Add(MakeShared<FJsonValueArray>(TArray<TSharedPtr<FJsonValue>>{
			Num(W.bInContact ? 1 : 0), Num(W.NormalizedSuspensionLength), Num(W.SpringForce), Num(W.HitLocation.Z),
			Num(W.bIsSlipping ? 1 : 0), Num(WO ? WO->GetSteerAngle() : 0.0), Num(WO ? WO->GetRotationAngle() : 0.0),
			Num(W.SlipAngle), Num(W.bABSActivated ? 1 : 0)}));
	}
	S->SetArrayField(TEXT("wheels"), Wheels);
	S->SetNumberField(TEXT("wheels_abs_active"), AbsCount);
	S->SetNumberField(TEXT("wheels_slipping"), SlipCount);

	// surface directly under the car body
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(TricityUnder), true, Car);
	const FVector L = Car->GetActorLocation();
	if (World->LineTraceSingleByChannel(Hit, L + FVector(0, 0, 100), L - FVector(0, 0, 500), ECC_Visibility, Q))
	{
		FString Surf = Hit.GetComponent() ? Hit.GetComponent()->GetName() : TEXT("?");
		if (const UStaticMeshComponent* SMC = Cast<UStaticMeshComponent>(Hit.GetComponent()))
		{
			if (SMC->GetStaticMesh()) { Surf = SMC->GetStaticMesh()->GetName(); }
		}
		S->SetStringField(TEXT("surface"), Surf);
		S->SetStringField(TEXT("surface_actor"), Hit.GetActor() ? Hit.GetActor()->GetActorNameOrLabel() : TEXT(""));
		S->SetNumberField(TEXT("surface_z"), Hit.ImpactPoint.Z);
	}
	else
	{
		S->SetStringField(TEXT("surface"), TEXT(""));
	}

	// wheel bone pose from the animation blueprint (proves the anim BP drives the wheels)
	if (USkeletalMeshComponent* Mesh = Car->GetMesh())
	{
		static const FName Bone(TEXT("wheel_front_left_spin"));
		FName Use = Bone;
		if (Mesh->GetBoneIndex(Use) == INDEX_NONE)
		{
			Use = NAME_None;
			for (int32 i = 0; i < Mesh->GetNumBones(); ++i)
			{
				if (Mesh->GetBoneName(i).ToString().Contains(TEXT("wheel"), ESearchCase::IgnoreCase)) { Use = Mesh->GetBoneName(i); break; }
			}
		}
		if (Use != NAME_None)
		{
			const FQuat Qt = Mesh->GetBoneQuaternion(Use, EBoneSpaces::ComponentSpace);
			S->SetStringField(TEXT("anim_bone"), Use.ToString());
			S->SetField(TEXT("anim_bone_quat"), MakeShared<FJsonValueArray>(TArray<TSharedPtr<FJsonValue>>{Num(Qt.X), Num(Qt.Y), Num(Qt.Z), Num(Qt.W)}));
		}
	}

	if (APlayerController* PC = GetPC())
	{
		if (PC->PlayerCameraManager)
		{
			S->SetField(TEXT("cam_loc"), Vec(PC->PlayerCameraManager->GetCameraLocation()));
			S->SetField(TEXT("cam_rot"), Rot(PC->PlayerCameraManager->GetCameraRotation()));
			S->SetBoolField(TEXT("cam_target_is_car"), PC->PlayerCameraManager->GetViewTarget() == Car);
		}
		S->SetBoolField(TEXT("possessed"), PC->GetPawn() == Car);
		if (const APawn* P = PC->GetPawn())
		{
			S->SetStringField(TEXT("pawn"), P->GetClass()->GetName());
			S->SetField(TEXT("pawn_loc"), Vec(P->GetActorLocation()));
			S->SetBoolField(TEXT("on_foot"), !P->IsA<AWheeledVehiclePawn>());
			if (const ACharacter* Ch = Cast<ACharacter>(P))
			{
				S->SetBoolField(TEXT("crouched"), Ch->bIsCrouched);
			}
		}
	}
	if (const UTricityVehicleEnterExitSubsystem* EE = World ? World->GetSubsystem<UTricityVehicleEnterExitSubsystem>() : nullptr)
	{
		S->SetStringField(TEXT("ee_last"), EE->GetLastResult());
		S->SetNumberField(TEXT("ee_count"), EE->GetInteractCount());
	}
	if (const UTricityPortalSubsystem* PSub = World ? World->GetSubsystem<UTricityPortalSubsystem>() : nullptr)
	{
		if (PSub->HasAnyRegisteredPortalActors())
		{
			TArray<ATricityBuildingInterior*> PInts;
			PSub->GetAllInteriors(PInts);
			if (PInts.Num() > 0 && PInts[0])
			{
				const ATricityBuildingInterior* I = PInts[0];
				S->SetStringField(TEXT("portal_interior_state"), ATricityBuildingInterior::GetStateName(I->GetState()));
				S->SetBoolField(TEXT("portal_interior_loaded"), I->IsInteriorLoaded());
				S->SetNumberField(TEXT("portal_interior_auth_occ"), I->GetAuthoritativeOccupantCount());
				S->SetNumberField(TEXT("portal_interior_dist_m"), I->GetLastCameraDistance() / 100.0);
			}
			TArray<ATricityExteriorStreamingSource*> PSrcs;
			PSub->GetAllExteriorSources(PSrcs);
			if (PSrcs.Num() > 0 && PSrcs[0])
			{
				const ATricityExteriorStreamingSource* ES = PSrcs[0];
				S->SetBoolField(TEXT("portal_ext_retaining"), ES->IsRetaining());
				S->SetBoolField(TEXT("portal_ext_enabled"), ES->IsStreamingSourceEnabled());
				S->SetBoolField(TEXT("portal_ext_completed"), ES->IsExteriorStreamingCompleted());
				S->SetNumberField(TEXT("portal_ext_req_count"), ES->GetActiveRequestCount());
			}
			TArray<ATricityPortalWindow*> PWins;
			PSub->GetAllWindows(PWins);
			int32 ActiveWins = 0;
			for (const ATricityPortalWindow* W : PWins)
			{
				if (W && W->IsCaptureActive())
				{
					++ActiveWins;
					if (W->WindowId == TEXT("WIN_001"))
					{
						S->SetField(TEXT("portal_win_cam_local"), Vec(W->GetLastCameraLocalOffset()));
						S->SetField(TEXT("portal_win_mapped_loc"), Vec(W->GetMappedCameraTransform().GetLocation()));
						S->SetNumberField(TEXT("portal_win_captures"), W->GetCaptureCount());
						S->SetNumberField(TEXT("portal_win_cpu_ms"), W->GetLastCaptureCpuMs());
					}
				}
			}
			S->SetNumberField(TEXT("portal_active_windows"), ActiveWins);
			if (const ATricityPersistentTrafficDriver* TD = PSub->GetPrimaryTrafficDriver())
			{
				if (const AWheeledVehiclePawn* TV = TD->GetVehicle())
				{
					S->SetField(TEXT("portal_traffic_loc"), Vec(TV->GetActorLocation()));
					S->SetNumberField(TEXT("portal_traffic_kph"), TD->GetCurrentSpeedKph());
					S->SetNumberField(TEXT("portal_traffic_wheels"), TD->GetWheelsInContact());
				}
			}
		}
	}
	S->SetBoolField(TEXT("streaming_complete"), StreamingDone());
	const FTricityMemorySnapshot Mem = TricityPerfUtils::SampleMemory();
	const FTricityRenderCounters RC = TricityPerfUtils::SampleRenderCounters();
	S->SetNumberField(TEXT("ram_used_mb"), Mem.ProcessRamMb);
	S->SetNumberField(TEXT("dxgi_vram_used_mb"), Mem.DxgiVramUsedMb);
	S->SetNumberField(TEXT("tex_pool_used_mb"), Mem.TexPoolUsedMb);
	S->SetNumberField(TEXT("draw_calls"), RC.DrawCalls);
	S->SetNumberField(TEXT("triangles"), RC.Triangles);
	if (const UTricityEnvironmentSubsystem* Env = World ? World->GetSubsystem<UTricityEnvironmentSubsystem>() : nullptr)
	{
		if (Env->IsDirectorActive())
		{
			S->SetStringField(TEXT("weather_preset"), UTricityEnvironmentSubsystem::GetPresetName(Env->GetActivePreset()));
			S->SetStringField(TEXT("traction_mode"), UTricityEnvironmentSubsystem::GetTractionModeName(Env->GetSurfaceTractionMode()));
			S->SetNumberField(TEXT("road_wetness"), Env->GetCurrentRoadWetness());
			S->SetNumberField(TEXT("puddle_intensity"), Env->GetCurrentPuddleIntensity());
		}
	}
	Samples.Add(MakeShared<FJsonValueObject>(S));
}

void UTricityDriveTestSubsystem::OnCarMeshHit(
	UPrimitiveComponent* HitComp,
	AActor* OtherActor,
	UPrimitiveComponent* OtherComp,
	FVector NormalImpulse,
	const FHitResult& Hit)
{
	if (!bActive || (Phase != EPhase::Run && Phase != EPhase::Stop))
	{
		return;
	}
	++TotalChassisHits;
	if (CollisionEvents.Num() < 120)
	{
		const TSharedRef<FJsonObject> Ev = MakeShared<FJsonObject>();
		Ev->SetNumberField(TEXT("t"), PhaseT);
		Ev->SetStringField(TEXT("other_actor"), OtherActor ? OtherActor->GetActorNameOrLabel() : TEXT(""));
		Ev->SetStringField(TEXT("other_comp"), OtherComp ? OtherComp->GetName() : TEXT(""));
		Ev->SetNumberField(TEXT("impulse_mag"), NormalImpulse.Size());
		Ev->SetField(TEXT("impact_loc"), Vec(Hit.ImpactPoint));
		Ev->SetField(TEXT("impact_normal"), Vec(Hit.ImpactNormal));
		CollisionEvents.Add(MakeShared<FJsonValueObject>(Ev));
	}
}

void UTricityDriveTestSubsystem::BeginScenario()
{
	FTricityScenario& Sc = Scenarios[Current];
	Samples.Reset();
	FrameMs.Reset();
	WallFrameMs.Reset();
	WallFrameMsGameplay.Reset();
	ShotCooldownFrames = 0;
	ScreenshotWriteFrames = 0;
	GameMs.Reset();
	RenderMs.Reset();
	GpuMs.Reset();
	DrawCalls.Reset();
	Triangles.Reset();
	HitchEvents.Reset();
	CollisionEvents.Reset();
	TotalChassisHits = 0;
	if (AWheeledVehiclePawn* Car = GetCar())
	{
		if (USkeletalMeshComponent* Mesh = Car->GetMesh())
		{
			Mesh->SetNotifyRigidBodyCollision(true);
			if (BoundHitMesh.Get() != Mesh)
			{
				Mesh->OnComponentHit.AddUniqueDynamic(this, &UTricityDriveTestSubsystem::OnCarMeshHit);
				BoundHitMesh = Mesh;
			}
		}
	}
	WpIncompleteFrames = 0;
	ShaderCompileFrames = 0;
	LastWallSec = 0.0;
	bProfileGpuDone = false;
	PathIdx = 0;
	SteerBias = 0.0;
	bPathDone = false;
	PathDoneT = -1.0;
	ShotsDone = 0;
	EventsDone = 0;
	StreamTeleports = 0;
	ExternalEventsAtScenarioStart = InputBlocker.IsValid() ? InputBlocker->Total() : 0;
	PhaseT = 0.0;
	NextSample = 0.0;
	bCamRotInterp = false;
	CleanupPortalTestBlockers();

	if (UWorld* World = GetWorld())
	{
		if (UAmityStartMenu* Menu = World->GetSubsystem<UAmityStartMenu>())
		{
			Menu->HideMenu();
		}
		if (Sc.bDisableScreenMessages && GEngine)
		{
			GEngine->bEnableOnScreenDebugMessages = false;
		}
		if (UAmityPerfBenchmarkSubsystem* Perf = World->GetSubsystem<UAmityPerfBenchmarkSubsystem>())
		{
			Perf->SetPerfOverlayVisible(!Sc.bHideHud);
		}
		if (UAmityMinimapSubsystem* Map = World->GetSubsystem<UAmityMinimapSubsystem>())
		{
			Map->SetMinimapVisible(!Sc.bHideHud);
		}
		if (UTricityEnvironmentSubsystem* Env = World->GetSubsystem<UTricityEnvironmentSubsystem>())
		{
			if (!Sc.EnvProfile.IsEmpty())
			{
				ETricityEnvironmentProfile Prof;
				if (UTricityEnvironmentSubsystem::ParseProfileName(Sc.EnvProfile, Prof))
				{
					Env->ApplyEnvironmentProfile(Prof);
				}
			}
			if (!Sc.WeatherPreset.IsEmpty())
			{
				ETricityWeatherPreset Preset;
				if (UTricityEnvironmentSubsystem::ParsePresetName(Sc.WeatherPreset, Preset))
				{
					if (Sc.WeatherBlendS > 0.05)
					{
						Env->TransitionToPreset(Preset, static_cast<float>(Sc.WeatherBlendS));
					}
					else
					{
						Env->SetPresetImmediate(Preset);
					}
				}
			}
			if (Sc.WetnessOverride >= 0.0 || Sc.PuddleOverride >= 0.0)
			{
				const float W = Sc.WetnessOverride >= 0.0 ? static_cast<float>(Sc.WetnessOverride) : Env->GetCurrentRoadWetness();
				const float P = Sc.PuddleOverride >= 0.0 ? static_cast<float>(Sc.PuddleOverride) : Env->GetCurrentPuddleIntensity();
				Env->SetSurfaceWetnessOverride(true, W, P);
			}
			else if (Env->IsDirectorActive())
			{
				Env->SetSurfaceWetnessOverride(false, 0.0f, 0.0f);
			}
			if (!Sc.TractionMode.IsEmpty())
			{
				ETricitySurfaceTractionMode Mode;
				if (UTricityEnvironmentSubsystem::ParseTractionModeName(Sc.TractionMode, Mode))
				{
					Env->SetSurfaceTractionMode(Mode);
				}
			}
		}
		// Apply FPS cap AFTER profile so scenario-level capped/uncapped tests always win
		if (Sc.FpsCap >= 0)
		{
			if (IConsoleVariable* MaxFpsVar = IConsoleManager::Get().FindConsoleVariable(TEXT("t.MaxFPS")))
			{
				MaxFpsVar->Set(static_cast<float>(Sc.FpsCap), ECVF_SetByCode);
			}
		}
		if (Sc.ConsoleCommands.Num() > 0)
		{
			if (APlayerController* PC = GetPC())
			{
				for (const FString& Cmd : Sc.ConsoleCommands)
				{
					PC->ConsoleCommand(Cmd, true);
				}
			}
		}
		ApplyHiddenActorTags(Sc.HideActorTags);
	}

	if (!Sc.bUsePlayerStart)
	{
		Teleport(Sc.Start, FRotator(0.0, Sc.Yaw, 0.0));
	}
	Phase = EPhase::Stream;
	UE_LOG(LogTricityDrive, Display, TEXT("[TricityDrive] scenario %d/%d %s (weather=%s profile=%s traction=%s fps_cap=%d)"),
		Current + 1, Scenarios.Num(), *Sc.Name, *Sc.WeatherPreset, *Sc.EnvProfile, *Sc.TractionMode, Sc.FpsCap);
}

void UTricityDriveTestSubsystem::FinishScenario()
{
	ReleaseAllKeys();
	FTricityScenario& Sc = Scenarios[Current];
	const TSharedRef<FJsonObject> R = MakeShared<FJsonObject>();
	R->SetStringField(TEXT("name"), Sc.Name);
	R->SetBoolField(TEXT("used_player_start"), Sc.bUsePlayerStart);
	R->SetField(TEXT("start"), Vec(Sc.Start));
	R->SetNumberField(TEXT("yaw"), Sc.Yaw);
	R->SetBoolField(TEXT("path_completed"), bPathDone);
	R->SetNumberField(TEXT("path_done_t"), PathDoneT);
	R->SetNumberField(TEXT("path_points"), Sc.Path.Num());
	R->SetNumberField(TEXT("path_idx_reached"), PathIdx);
	R->SetNumberField(TEXT("stream_teleports"), StreamTeleports);
	R->SetNumberField(TEXT("frames"), FrameMs.Num());
	R->SetBoolField(TEXT("physical_input_blocked"), InputBlocker.IsValid());
	R->SetNumberField(TEXT("external_input_events"), InputBlocker.IsValid() ? InputBlocker->Total() - ExternalEventsAtScenarioStart : -1);
	const TSharedRef<FJsonObject> F = MakeShared<FJsonObject>();
	SummarizeMs(FrameMs, F, TEXT("frame_ms"));
	SummarizeMs(GameMs, F, TEXT("game_ms"));
	SummarizeMs(RenderMs, F, TEXT("render_ms"));
	SummarizeMs(GpuMs, F, TEXT("gpu_ms"));
	if (WallFrameMs.Num() > 0)
	{
		TArray<double> SortedW = WallFrameMs;
		SortedW.Sort();
		double SumW = 0.0;
		for (double V : SortedW) { SumW += V; }
		const double AvgW = SumW / SortedW.Num();
		const double P99W = TricityPerfUtils::PercentileMs(SortedW, 0.99);
		const double P999W = TricityPerfUtils::PercentileMs(SortedW, 0.999);
		F->SetNumberField(TEXT("wall_frame_ms_avg"), AvgW);
		F->SetNumberField(TEXT("wall_frame_ms_p50"), TricityPerfUtils::PercentileMs(SortedW, 0.50));
		F->SetNumberField(TEXT("wall_frame_ms_p95"), TricityPerfUtils::PercentileMs(SortedW, 0.95));
		F->SetNumberField(TEXT("wall_frame_ms_p99"), P99W);
		F->SetNumberField(TEXT("wall_frame_ms_p999"), P999W);
		F->SetNumberField(TEXT("wall_frame_ms_max"), SortedW.Last());
		F->SetNumberField(TEXT("avg_fps"), AvgW > 0.001 ? 1000.0 / AvgW : 0.0);
		F->SetNumberField(TEXT("p99_low_fps"), P99W > 0.001 ? 1000.0 / P99W : 0.0);
		F->SetNumberField(TEXT("p999_low_fps"), P999W > 0.001 ? 1000.0 / P999W : 0.0);
		F->SetNumberField(TEXT("true_1pct_low_fps"), TricityPerfUtils::ComputeTrueLowFps(SortedW, 0.01));
		F->SetNumberField(TEXT("true_01pct_low_fps"), TricityPerfUtils::ComputeTrueLowFps(SortedW, 0.001));
	}
	int32 Hitches33 = 0, Hitches50 = 0, Hitches100 = 0;
	for (double V : WallFrameMs)
	{
		if (V > 33.33) { ++Hitches33; }
		if (V > 50.0) { ++Hitches50; }
		if (V > 100.0) { ++Hitches100; }
	}
	F->SetNumberField(TEXT("hitches_over_33ms"), Hitches33);
	F->SetNumberField(TEXT("hitches_over_50ms"), Hitches50);
	F->SetNumberField(TEXT("hitches_over_100ms"), Hitches100);
	F->SetNumberField(TEXT("screenshot_write_frames"), ScreenshotWriteFrames);
	if (WallFrameMsGameplay.Num() > 0)
	{
		TArray<double> SortedG = WallFrameMsGameplay;
		SortedG.Sort();
		double SumG = 0.0;
		int32 GH33 = 0, GH50 = 0, GH100 = 0;
		for (double V : SortedG)
		{
			SumG += V;
			if (V > 33.33) { ++GH33; }
			if (V > 50.0) { ++GH50; }
			if (V > 100.0) { ++GH100; }
		}
		const double AvgG = SumG / SortedG.Num();
		const double P99G = TricityPerfUtils::PercentileMs(SortedG, 0.99);
		F->SetNumberField(TEXT("gameplay_frames"), SortedG.Num());
		F->SetNumberField(TEXT("gameplay_wall_ms_avg"), AvgG);
		F->SetNumberField(TEXT("gameplay_wall_ms_p95"), TricityPerfUtils::PercentileMs(SortedG, 0.95));
		F->SetNumberField(TEXT("gameplay_wall_ms_p99"), P99G);
		F->SetNumberField(TEXT("gameplay_wall_ms_max"), SortedG.Last());
		F->SetNumberField(TEXT("gameplay_avg_fps"), AvgG > 0.001 ? 1000.0 / AvgG : 0.0);
		F->SetNumberField(TEXT("gameplay_1pct_low_fps"), TricityPerfUtils::ComputeTrueLowFps(SortedG, 0.01));
		F->SetNumberField(TEXT("gameplay_01pct_low_fps"), TricityPerfUtils::ComputeTrueLowFps(SortedG, 0.001));
		F->SetNumberField(TEXT("gameplay_hitches_over_33ms"), GH33);
		F->SetNumberField(TEXT("gameplay_hitches_over_50ms"), GH50);
		F->SetNumberField(TEXT("gameplay_hitches_over_100ms"), GH100);
	}
	F->SetNumberField(TEXT("wp_incomplete_frames"), WpIncompleteFrames);
	F->SetNumberField(TEXT("shader_compile_frames"), ShaderCompileFrames);

	if (DrawCalls.Num() > 0)
	{
		double SumDC = 0.0, SumTri = 0.0;
		int32 MaxDC = 0, MaxTri = 0;
		for (int32 i = 0; i < DrawCalls.Num(); ++i)
		{
			SumDC += DrawCalls[i];
			SumTri += Triangles[i];
			MaxDC = FMath::Max(MaxDC, DrawCalls[i]);
			MaxTri = FMath::Max(MaxTri, Triangles[i]);
		}
		F->SetNumberField(TEXT("draw_calls_avg"), SumDC / DrawCalls.Num());
		F->SetNumberField(TEXT("draw_calls_max"), MaxDC);
		F->SetNumberField(TEXT("triangles_avg"), SumTri / Triangles.Num());
		F->SetNumberField(TEXT("triangles_max"), MaxTri);
	}
	const FTricityMemorySnapshot EndMem = TricityPerfUtils::SampleMemory();
	F->SetNumberField(TEXT("dxgi_vram_used_mb"), EndMem.DxgiVramUsedMb);
	F->SetNumberField(TEXT("dxgi_vram_budget_mb"), EndMem.DxgiVramBudgetMb);
	F->SetNumberField(TEXT("tex_pool_used_mb"), EndMem.TexPoolUsedMb);
	F->SetNumberField(TEXT("process_ram_mb"), EndMem.ProcessRamMb);
	F->SetNumberField(TEXT("peak_process_ram_mb"), EndMem.PeakProcessRamMb);
	R->SetObjectField(TEXT("frame_stats"), F);
	R->SetArrayField(TEXT("hitch_events"), HitchEvents);
	R->SetNumberField(TEXT("total_chassis_hits"), TotalChassisHits);
	R->SetArrayField(TEXT("collision_events"), CollisionEvents);
	R->SetStringField(TEXT("weather_preset"), Sc.WeatherPreset);
	R->SetStringField(TEXT("env_profile"), Sc.EnvProfile);
	R->SetStringField(TEXT("traction_mode"), Sc.TractionMode);
	R->SetNumberField(TEXT("fps_cap"), Sc.FpsCap);
	R->SetArrayField(TEXT("samples"), Samples);
	{
		TArray<TSharedPtr<FJsonValue>> TL;
		for (const FString& L : TouchLog) { TL.Add(Str(L)); }
		R->SetArrayField(TEXT("touch_log"), TL);
		TouchLog.Reset();
	}
	if (TSharedPtr<FJsonObject> PSum = BuildPortalSummary())
	{
		R->SetObjectField(TEXT("portal_summary"), PSum);
	}
	CleanupPortalTestBlockers();
	ScenarioResults.Add(MakeShared<FJsonValueObject>(R));
	// write incrementally so a crash still leaves evidence
	Root->SetArrayField(TEXT("scenarios"), ScenarioResults);
	WriteJson(OutDir / TEXT("raw_results.json"), Root.ToSharedRef());
	UE_LOG(LogTricityDrive, Display, TEXT("[TricityDrive] scenario %s finished (%d samples, %d frames, path_done=%d)"),
		*Sc.Name, Samples.Num(), FrameMs.Num(), bPathDone);
}

void UTricityDriveTestSubsystem::FinishAll()
{
	Phase = EPhase::Done;
	Root->SetArrayField(TEXT("scenarios"), ScenarioResults);
	TArray<TSharedPtr<FJsonValue>> N;
	for (const FString& S : Notes) { N.Add(Str(S)); }
	Root->SetArrayField(TEXT("notes"), N);
	Root->SetBoolField(TEXT("complete"), true);
	if (InputBlocker.IsValid())
	{
		Root->SetNumberField(TEXT("blocked_physical_key_events"), InputBlocker->Keys);
		Root->SetNumberField(TEXT("blocked_physical_analog_events"), InputBlocker->Analog);
		Root->SetNumberField(TEXT("blocked_physical_mouse_events"), InputBlocker->Mouse);
		Root->SetStringField(TEXT("last_blocked_key"), InputBlocker->LastKey);
	}
	WriteJson(OutDir / TEXT("raw_results.json"), Root.ToSharedRef());
	UE_LOG(LogTricityDrive, Display, TEXT("[TricityDrive] DONE, wrote %s"), *(OutDir / TEXT("raw_results.json")));
	FPlatformMisc::RequestExit(false);
}

void UTricityDriveTestSubsystem::BeginView()
{
	const FTricityView& V = Views[ViewIdx];
	UWorld* World = GetWorld();
	APlayerController* PC = GetPC();
	if (!ViewCam.IsValid())
	{
		FActorSpawnParameters SP;
		SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ViewCam = World->SpawnActor<ACameraActor>(V.Loc, FRotator::ZeroRotator, SP);
	}
	if (ACameraActor* Cam = ViewCam.Get())
	{
		Cam->SetActorLocationAndRotation(V.Loc, FRotationMatrix::MakeFromX(V.LookAt - V.Loc).Rotator());
		Cam->GetCameraComponent()->SetFieldOfView(V.Fov);
		Cam->GetCameraComponent()->SetConstraintAspectRatio(false);
		if (PC)
		{
			PC->SetViewTarget(Cam);
			if (APawn* P = PC->GetPawn()) { P->SetActorHiddenInGame(true); }
		}
	}
	if (UAmityStartMenu* Menu = World->GetSubsystem<UAmityStartMenu>()) { Menu->HideMenu(); }
	if (UAmityPerfBenchmarkSubsystem* Perf = World->GetSubsystem<UAmityPerfBenchmarkSubsystem>()) { Perf->SetPerfOverlayVisible(false); }
	if (UAmityMinimapSubsystem* Map = World->GetSubsystem<UAmityMinimapSubsystem>()) { Map->SetMinimapVisible(false); }
	if (GEngine) { GEngine->bEnableOnScreenDebugMessages = false; }
	if (UTricityEnvironmentSubsystem* Env = World->GetSubsystem<UTricityEnvironmentSubsystem>())
	{
		if (!V.EnvProfile.IsEmpty())
		{
			ETricityEnvironmentProfile Prof;
			if (UTricityEnvironmentSubsystem::ParseProfileName(V.EnvProfile, Prof)) { Env->ApplyEnvironmentProfile(Prof); }
		}
		if (!V.WeatherPreset.IsEmpty())
		{
			ETricityWeatherPreset Preset;
			if (UTricityEnvironmentSubsystem::ParsePresetName(V.WeatherPreset, Preset)) { Env->SetPresetImmediate(Preset); }
		}
	}
	if (V.FpsCap >= 0)
	{
		if (IConsoleVariable* MaxFpsVar = IConsoleManager::Get().FindConsoleVariable(TEXT("t.MaxFPS")))
		{
			MaxFpsVar->Set(static_cast<float>(V.FpsCap), ECVF_SetByCode);
		}
	}
	if (PC && V.ConsoleCommands.Num() > 0)
	{
		for (const FString& Cmd : V.ConsoleCommands) { PC->ConsoleCommand(Cmd, true); }
	}
	ApplyHiddenActorTags(V.HideActorTags);
	FrameMs.Reset(); WallFrameMs.Reset(); WallFrameMsGameplay.Reset(); GameMs.Reset(); RenderMs.Reset(); GpuMs.Reset(); DrawCalls.Reset(); Triangles.Reset();
	LastWallSec = 0.0;
	ViewT = 0.0;
	bViewShot = false;
	UE_LOG(LogTricityDrive, Display, TEXT("[TricityDrive] view %d/%d %s (%.0f m)"), ViewIdx + 1, Views.Num(), *V.Name, FVector::Dist(V.Loc, V.LookAt) / 100.0);
}

void UTricityDriveTestSubsystem::FinishView()
{
	const FTricityView& V = Views[ViewIdx];
	UWorld* World = GetWorld();
	const TSharedRef<FJsonObject> R = MakeShared<FJsonObject>();
	R->SetStringField(TEXT("name"), V.Name);
	R->SetField(TEXT("loc"), Vec(V.Loc));
	R->SetField(TEXT("look_at"), Vec(V.LookAt));
	R->SetNumberField(TEXT("distance_m"), FVector::Dist(V.Loc, V.LookAt) / 100.0);
	R->SetNumberField(TEXT("fov"), V.Fov);
	const TSharedRef<FJsonObject> F = MakeShared<FJsonObject>();
	SummarizeMs(FrameMs, F, TEXT("frame_ms"));
	SummarizeMs(GameMs, F, TEXT("game_ms"));
	SummarizeMs(RenderMs, F, TEXT("render_ms"));
	SummarizeMs(GpuMs, F, TEXT("gpu_ms"));
	if (WallFrameMs.Num() > 0)
	{
		double Sum = 0.0;
		for (double W : WallFrameMs) { Sum += W; }
		F->SetNumberField(TEXT("avg_fps"), 1000.0 / FMath::Max(0.001, Sum / WallFrameMs.Num()));
	}
	if (DrawCalls.Num() > 0)
	{
		double SDC = 0.0, STri = 0.0;
		int32 MDC = 0, MTri = 0;
		for (int32 i = 0; i < DrawCalls.Num(); ++i)
		{
			SDC += DrawCalls[i];
			STri += Triangles[i];
			MDC = FMath::Max(MDC, DrawCalls[i]);
			MTri = FMath::Max(MTri, Triangles[i]);
		}
		F->SetNumberField(TEXT("draw_calls_avg"), SDC / DrawCalls.Num());
		F->SetNumberField(TEXT("draw_calls_max"), MDC);
		F->SetNumberField(TEXT("triangles_avg"), STri / Triangles.Num());
		F->SetNumberField(TEXT("triangles_max"), MTri);
	}
	F->SetNumberField(TEXT("frames"), FrameMs.Num());
	const FTricityMemorySnapshot Mem = TricityPerfUtils::SampleMemory();
	F->SetNumberField(TEXT("process_ram_mb"), Mem.ProcessRamMb);
	F->SetNumberField(TEXT("dxgi_vram_used_mb"), Mem.DxgiVramUsedMb);
	F->SetNumberField(TEXT("dxgi_vram_budget_mb"), Mem.DxgiVramBudgetMb);
	F->SetNumberField(TEXT("tex_pool_used_mb"), Mem.TexPoolUsedMb);
	R->SetObjectField(TEXT("stats"), F);

	// interiors (proximity streaming state)
	TArray<TSharedPtr<FJsonValue>> Interiors;
	for (TActorIterator<ATricityBuildingInterior> It(World); It; ++It)
	{
		const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetStringField(TEXT("actor"), It->GetActorNameOrLabel());
		O->SetBoolField(TEXT("requested"), It->IsInteriorRequested());
		O->SetBoolField(TEXT("loaded"), It->IsInteriorLoaded());
		O->SetNumberField(TEXT("camera_distance_m"), It->GetLastCameraDistance() / 100.0);
		O->SetNumberField(TEXT("load_count"), It->GetLoadCount());
		Interiors.Add(MakeShared<FJsonValueObject>(O));
	}
	R->SetArrayField(TEXT("interiors"), Interiors);

	// LOD each PG mesh uses from this camera (same rule as the engine's ComputeStaticMeshLOD)
	FIntPoint VP(1600, 900);
	if (GEngine && GEngine->GameViewport && GEngine->GameViewport->Viewport)
	{
		VP = GEngine->GameViewport->Viewport->GetSizeXY();
	}
	const float HalfFov = FMath::DegreesToRadians(float(V.Fov) * 0.5f);
	const FMatrix Proj = FReversedZPerspectiveMatrix(HalfFov, float(VP.X), float(VP.Y), 10.f);
	TArray<TSharedPtr<FJsonValue>> Lods;
	int32 Actors = 0, Prims = 0, Instances = 0;
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		++Actors;
		TInlineComponentArray<UPrimitiveComponent*> PCs(*It);
		for (UPrimitiveComponent* P : PCs)
		{
			if (!P->IsRegistered() || !P->IsVisible())
			{
				continue;
			}
			++Prims;
			if (const UInstancedStaticMeshComponent* ISM = Cast<UInstancedStaticMeshComponent>(P))
			{
				Instances += ISM->GetInstanceCount();
				continue;
			}
			const UStaticMeshComponent* SMC = Cast<UStaticMeshComponent>(P);
			UStaticMesh* SM = SMC ? SMC->GetStaticMesh() : nullptr;
			if (!SM || !SM->GetName().StartsWith(LodMeshPrefix) || !SM->GetRenderData())
			{
				continue;
			}
			const FStaticMeshRenderData* RD = SM->GetRenderData();
			const int32 NumLods = RD->LODResources.Num();
			const float R2 = ComputeBoundsScreenRadiusSquared(SMC->Bounds.Origin, SMC->Bounds.SphereRadius, V.Loc, Proj);
			int32 Lod = 0;
			for (int32 i = NumLods - 1; i >= 0; --i)
			{
				if (FMath::Square(RD->ScreenSize[i].GetValue() * 0.5f) > R2)
				{
					Lod = i;
					break;
				}
			}
			const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
			O->SetStringField(TEXT("mesh"), SM->GetName());
			O->SetStringField(TEXT("actor"), It->GetActorNameOrLabel());
			O->SetNumberField(TEXT("lod"), Lod);
			O->SetNumberField(TEXT("num_lods"), NumLods);
			O->SetNumberField(TEXT("screen_size"), 2.0 * FMath::Sqrt(R2));
			O->SetNumberField(TEXT("lod_triangles"), RD->LODResources.IsValidIndex(Lod) ? RD->LODResources[Lod].GetNumTriangles() : -1);
			Lods.Add(MakeShared<FJsonValueObject>(O));
		}
	}
	R->SetArrayField(TEXT("pg_mesh_lods"), Lods);
	R->SetNumberField(TEXT("actor_count"), Actors);
	R->SetNumberField(TEXT("visible_primitive_components"), Prims);
	R->SetNumberField(TEXT("instance_count"), Instances);
	ViewResults.Add(MakeShared<FJsonValueObject>(R));
	Root->SetArrayField(TEXT("views"), ViewResults);
	WriteJson(OutDir / TEXT("raw_results.json"), Root.ToSharedRef());
}

void UTricityDriveTestSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (!bActive || Phase == EPhase::Done)
	{
		return;
	}
	WallT += DeltaTime;
	PhaseT += DeltaTime;

	if (Phase == EPhase::Boot)
	{
		const bool bAnyPawn = GetPC() && GetPC()->GetPawn();
		if (GetCar() || (bProbeOnly && bAnyPawn) || WallT > 40.0)
		{
			Probe();
			if (!GetCar() && !bProbeOnly)
			{
				Notes.Add(TEXT("no wheeled vehicle pawn possessed by the player after 40 s"));
				FinishAll();
				return;
			}
			Phase = EPhase::Warmup;
			PhaseT = 0.0;
		}
		return;
	}
	if (Phase == EPhase::Warmup)
	{
		if (PhaseT >= WarmupS)
		{
			Probe();
			if (bProbeOnly && Views.Num() > 0)
			{
				Phase = EPhase::Run;
				Current = -1;
				ViewIdx = 0;
				BeginView();
				return;
			}
			if (bProbeOnly)
			{
				Shot(TEXT("probe"));
				Phase = EPhase::Stop;     // give the screenshot a few frames, then exit
				PhaseT = 0.0;
				Current = -1;
				return;
			}
			Current = 0;
			if (Scenarios.Num() == 0) { FinishAll(); return; }
			BeginScenario();
		}
		return;
	}
	if (ViewIdx >= 0)
	{
		// probe-only "views" run: settle, measure, screenshot, next view
		ViewT += DeltaTime;
		const FTricityView& V = Views[ViewIdx];
		if (ViewT >= V.SettleS && !bViewShot)
		{
			const double NowSecV = FPlatformTime::Seconds();
			const double WallMsV = LastWallSec > 0.0 ? (NowSecV - LastWallSec) * 1000.0 : DeltaTime * 1000.0;
			LastWallSec = NowSecV;
			const FTricityRenderCounters RCV = TricityPerfUtils::SampleRenderCounters();
			FrameMs.Add(DeltaTime * 1000.f);
			WallFrameMs.Add(FMath::Clamp(WallMsV, 0.1, 5000.0));
			GameMs.Add(FPlatformTime::ToMilliseconds(GGameThreadTime));
			RenderMs.Add(FPlatformTime::ToMilliseconds(GRenderThreadTime));
			GpuMs.Add(FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles()));
			DrawCalls.Add(RCV.DrawCalls);
			Triangles.Add(RCV.Triangles);
		}
		if (!bViewShot && ViewT >= V.SettleS + V.MeasureS)
		{
			Shot(FString::Printf(TEXT("view_%02d_%s"), ViewIdx, *V.Name), false);
			bViewShot = true;
			ViewShotT = ViewT;
		}
		if (bViewShot && ViewT >= ViewShotT + 0.6)
		{
			FinishView();
			if (++ViewIdx >= Views.Num())
			{
				ViewIdx = -1;
				Root->SetArrayField(TEXT("views"), ViewResults);
				FinishAll();
			}
			else
			{
				BeginView();
			}
		}
		return;
	}
	if (Current < 0)
	{
		if (PhaseT > 2.0) { FinishAll(); }    // probe-only: re-probe after the menu had time to open
		return;
	}

	FTricityScenario& Sc = Scenarios[Current];
	if (Phase == EPhase::Stream)
	{
		if (StreamingDone() || PhaseT > 30.0)
		{
			if (!StreamingDone()) { Notes.Add(Sc.Name + TEXT(": streaming not complete after 30 s")); }
			if (!Sc.bUsePlayerStart && GetWorld()->GetWorldPartition())
			{
				Teleport(Sc.Start, FRotator(0.0, Sc.Yaw, 0.0));     // re-place once cells are in
				++StreamTeleports;
			}
			Phase = EPhase::Settle;
			PhaseT = 0.0;
		}
		return;
	}

	// frame statistics for every simulated frame of the scenario
	const double NowSec = FPlatformTime::Seconds();
	const double RawWallMs = (LastWallSec > 0.0) ? ((NowSec - LastWallSec) * 1000.0) : (DeltaTime * 1000.0);
	LastWallSec = NowSec;
	const double ClampedWallMs = FMath::Clamp(RawWallMs, 0.1, 5000.0);
	const float CurGameMs = FPlatformTime::ToMilliseconds(GGameThreadTime);
	const float CurRenderMs = FPlatformTime::ToMilliseconds(GRenderThreadTime);
	const float CurGpuMs = FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles());
	const FTricityRenderCounters CurRC = TricityPerfUtils::SampleRenderCounters();
	const bool bWpDone = StreamingDone();

	// Only record steady-state perf metrics during Run and Stop (after Stream & Settle settle down)
	if (Phase == EPhase::Run || Phase == EPhase::Stop)
	{
		const bool bShotFrame = (ShotCooldownFrames > 0);
		if (ShotCooldownFrames > 0)
		{
			--ShotCooldownFrames;
			++ScreenshotWriteFrames;
		}
		else
		{
			WallFrameMsGameplay.Add(ClampedWallMs);
		}
		FrameMs.Add(DeltaTime * 1000.f);
		WallFrameMs.Add(ClampedWallMs);
		GameMs.Add(CurGameMs);
		RenderMs.Add(CurRenderMs);
		GpuMs.Add(CurGpuMs);
		DrawCalls.Add(CurRC.DrawCalls);
		Triangles.Add(CurRC.Triangles);
		if (!bWpDone) { ++WpIncompleteFrames; }
		if (CurRC.ShaderJobsRemaining > 0 || CurRC.PsoPrecompilesRemaining > 0) { ++ShaderCompileFrames; }
		if (ClampedWallMs > 33.33 && HitchEvents.Num() < 200)
		{
			const TSharedRef<FJsonObject> HE = MakeShared<FJsonObject>();
			HE->SetNumberField(TEXT("t"), PhaseT);
			HE->SetStringField(TEXT("phase"), Phase == EPhase::Stop ? TEXT("stop") : TEXT("run"));
			HE->SetBoolField(TEXT("during_screenshot"), bShotFrame);
			HE->SetNumberField(TEXT("wall_ms"), ClampedWallMs);
			HE->SetNumberField(TEXT("delta_ms"), DeltaTime * 1000.0);
			HE->SetNumberField(TEXT("gpu_ms"), CurGpuMs);
			HE->SetNumberField(TEXT("game_ms"), CurGameMs);
			HE->SetNumberField(TEXT("render_ms"), CurRenderMs);
			HE->SetNumberField(TEXT("draw_calls"), CurRC.DrawCalls);
			HE->SetNumberField(TEXT("shader_jobs"), CurRC.ShaderJobsRemaining);
			HE->SetNumberField(TEXT("pso_remaining"), static_cast<double>(CurRC.PsoPrecompilesRemaining));
			HE->SetBoolField(TEXT("wp_complete"), bWpDone);
			HitchEvents.Add(MakeShared<FJsonValueObject>(HE));
		}
	}

	if (Phase == EPhase::Settle)
	{
		if (PhaseT >= NextSample) { Sample(PhaseT - Sc.SettleS, TEXT("settle")); NextSample += SampleDt; }
		if (PhaseT >= Sc.SettleS)
		{
			Phase = EPhase::Run;
			PhaseT = 0.0;
			NextSample = 0.0;
		}
		return;
	}

	const double T = PhaseT;
	if (Phase == EPhase::Run)
	{
		for (FTricityKeyHold& K : Sc.Keys)
		{
			SetKey(K, T >= K.T0 && T < K.T1);
		}
		while (EventsDone < Sc.Events.Num() && T >= Sc.Events[EventsDone].Key)
		{
			const FString& Ev = Sc.Events[EventsDone].Value;
			if (Ev == TEXT("flip"))
			{
				if (AWheeledVehiclePawn* Car = GetCar())
				{
					Teleport(Car->GetActorLocation() + FVector(0, 0, 150), FRotator(0.0, Car->GetActorRotation().Yaw, 180.0));
				}
			}
			else if (Ev.StartsWith(TEXT("touch_down:")) || Ev.StartsWith(TEXT("touch_up:")))
			{
				// a real Slate touch on an on-screen button (UTricityTouchControlsSubsystem), like a phone screen
				const bool bDownEv = Ev.StartsWith(TEXT("touch_down:"));
				const FKey TouchKey(FName(*Ev.RightChop(Ev.Find(TEXT(":")) + 1)));
				const int32 TouchIndex = 1 + int32(GetTypeHash(TouchKey.GetFName()) % 8u);
				const UTricityTouchControlsSubsystem* TC = GetWorld()->GetSubsystem<UTricityTouchControlsSubsystem>();
				FVector2D At;
				TSharedPtr<SWindow> Win = GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetWindow() : nullptr;
				if (TC && Win.IsValid() && TC->GetButtonScreenCenter(TouchKey, At) && FSlateApplication::IsInitialized())
				{
					if (InputBlocker.IsValid()) { InputBlocker->bPassThrough = true; }
					if (bDownEv)
					{
						FSlateApplication::Get().OnTouchStarted(Win->GetNativeWindow(), At, 1.f, TouchIndex, FSlateApplicationBase::SlateAppPrimaryPlatformUser, FInputDeviceId::CreateFromInternalId(0));
					}
					else
					{
						FSlateApplication::Get().OnTouchEnded(At, TouchIndex, FSlateApplicationBase::SlateAppPrimaryPlatformUser, FInputDeviceId::CreateFromInternalId(0));
					}
					if (InputBlocker.IsValid()) { InputBlocker->bPassThrough = false; }
					TouchLog.Add(FString::Printf(TEXT("%.2f %s %s at %.0f,%.0f idx %d"), T, bDownEv ? TEXT("down") : TEXT("up"), *TouchKey.ToString(), At.X, At.Y, TouchIndex));
				}
				else
				{
					Notes.Add(FString::Printf(TEXT("%s: t=%.2f no on-screen button for %s (touch controls off?)"), *Sc.Name, T, *TouchKey.ToString()));
				}
			}
			else if (Ev == TEXT("thunder"))
			{
				if (UTricityEnvironmentSubsystem* Env = GetWorld()->GetSubsystem<UTricityEnvironmentSubsystem>())
				{
					Env->TriggerThunderStrike(true);
				}
			}
			else if (Ev.StartsWith(TEXT("blend:")))
			{
				TArray<FString> Parts;
				Ev.ParseIntoArray(Parts, TEXT(":"));
				if (Parts.Num() >= 2)
				{
					if (UTricityEnvironmentSubsystem* Env = GetWorld()->GetSubsystem<UTricityEnvironmentSubsystem>())
					{
						ETricityWeatherPreset Preset;
						if (UTricityEnvironmentSubsystem::ParsePresetName(Parts[1], Preset))
						{
							const float Dur = Parts.Num() >= 3 ? FCString::Atof(*Parts[2]) : 4.0f;
							Env->TransitionToPreset(Preset, Dur);
						}
					}
				}
			}
			else if (Ev == TEXT("crouch_on") || Ev == TEXT("crouch_off"))
			{
				if (APlayerController* PC = GetPC())
				{
					if (ACharacter* Ch = Cast<ACharacter>(PC->GetPawn()))
					{
						if (UCharacterMovementComponent* CM = Ch->GetCharacterMovement())
						{
							CM->GetNavAgentPropertiesRef().bCanCrouch = true;
							CM->SetCrouchedHalfHeight(44.f);
						}
						if (Ev == TEXT("crouch_on")) { Ch->Crouch(); } else { Ch->UnCrouch(); }
					}
				}
			}
			else if (Ev.StartsWith(TEXT("cam_rot:")))
			{
				TArray<FString> Parts;
				Ev.RightChop(8).ParseIntoArray(Parts, TEXT(","));
				if (APlayerController* PC = GetPC(); PC && Parts.Num() >= 2)
				{
					const float TargetYaw = FCString::Atof(*Parts[0]);
					const float TargetPitch = FCString::Atof(*Parts[1]);
					const double Dur = Parts.Num() >= 3 ? FCString::Atod(*Parts[2]) : 0.0;
					if (Dur > 0.05)
					{
						bCamRotInterp = true;
						CamRotStart = PC->GetControlRotation();
						CamRotTarget = FRotator(TargetPitch, TargetYaw, 0.f);
						CamRotT0 = T;
						CamRotDur = Dur;
					}
					else
					{
						bCamRotInterp = false;
						PC->SetControlRotation(FRotator(TargetPitch, TargetYaw, 0.f));
					}
				}
			}
			else if (Ev.StartsWith(TEXT("cam_boom:")))
			{
				TArray<FString> Parts;
				Ev.RightChop(9).ParseIntoArray(Parts, TEXT(","));
				if (APlayerController* PC = GetPC(); PC && PC->GetPawn() && Parts.Num() >= 1)
				{
					if (USpringArmComponent* Arm = PC->GetPawn()->FindComponentByClass<USpringArmComponent>())
					{
						Arm->TargetArmLength = FCString::Atof(*Parts[0]);
						if (Parts.Num() >= 4)
						{
							Arm->SocketOffset = FVector(FCString::Atof(*Parts[1]), FCString::Atof(*Parts[2]), FCString::Atof(*Parts[3]));
						}
					}
				}
			}
			else if (Ev.StartsWith(TEXT("console:")))
			{
				if (APlayerController* PC = GetPC())
				{
					PC->ConsoleCommand(Ev.RightChop(8), true);
				}
			}
			else if (Ev.StartsWith(TEXT("portal_teleport:")))
			{
				TArray<FString> Parts;
				Ev.RightChop(16).ParseIntoArray(Parts, TEXT(","));
				if (Parts.Num() >= 4)
				{
					Teleport(FVector(FCString::Atod(*Parts[0]), FCString::Atod(*Parts[1]), FCString::Atod(*Parts[2])),
						FRotator(0.0, FCString::Atod(*Parts[3]), 0.0));
				}
			}
			else if (Ev == TEXT("portal_enter_car") || Ev == TEXT("portal_exit_car"))
			{
				if (UTricityVehicleEnterExitSubsystem* EE = GetWorld()->GetSubsystem<UTricityVehicleEnterExitSubsystem>())
				{
					if (Ev == TEXT("portal_enter_car")) { EE->EnterNearestVehicle(); }
					else { EE->ExitVehicle(true); }
				}
			}
			else if (Ev.StartsWith(TEXT("portal_set_pair:")))
			{
				TArray<FString> Parts;
				Ev.RightChop(16).ParseIntoArray(Parts, TEXT(","));
				if (UTricityPortalSubsystem* PSub = GetWorld()->GetSubsystem<UTricityPortalSubsystem>(); PSub && Parts.Num() >= 2)
				{
					if (ATricityPortalEntrance* E = PSub->FindEntrance(Parts[0]))
					{
						E->SetPairIdOverride(Parts[1]);
					}
				}
			}
			else if (Ev.StartsWith(TEXT("portal_restore_pair:")))
			{
				if (UTricityPortalSubsystem* PSub = GetWorld()->GetSubsystem<UTricityPortalSubsystem>())
				{
					if (ATricityPortalEntrance* E = PSub->FindEntrance(Ev.RightChop(20)))
					{
						E->ClearPairIdOverride();
					}
				}
			}
			else if (Ev.StartsWith(TEXT("portal_block_exit:")))
			{
				const FString EntId = Ev.RightChop(18);
				if (UTricityPortalSubsystem* PSub = GetWorld()->GetSubsystem<UTricityPortalSubsystem>())
				{
					if (ATricityPortalEntrance* E = PSub->FindEntrance(EntId))
					{
						if (!PortalTestBlockers.Contains(EntId))
						{
							FActorSpawnParameters SP;
							SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
							AActor* Blocker = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), E->GetActorLocation(), E->GetActorRotation(), SP);
							if (Blocker)
							{
								UBoxComponent* Box = NewObject<UBoxComponent>(Blocker, TEXT("PortalExitBlocker"), RF_Transient);
								Box->SetBoxExtent(FVector(100.f, 120.f, 140.f));
								Box->SetCollisionProfileName(TEXT("BlockAll"));
								Box->SetHiddenInGame(true);
								Blocker->SetRootComponent(Box);
								Box->RegisterComponent();
								Blocker->SetActorLocationAndRotation(E->GetActorLocation(), E->GetActorRotation());
								PortalTestBlockers.Add(EntId, Blocker);
								UE_LOG(LogTricityDrive, Display, TEXT("[TricityDrive] spawned portal exit blocker at %s (%s)"), *EntId, *E->GetActorLocation().ToString());
							}
						}
					}
				}
			}
			else if (Ev.StartsWith(TEXT("portal_unblock_exit:")))
			{
				const FString EntId = Ev.RightChop(20);
				if (TWeakObjectPtr<AActor>* Found = PortalTestBlockers.Find(EntId))
				{
					if (AActor* A = Found->Get()) { A->Destroy(); }
					PortalTestBlockers.Remove(EntId);
					UE_LOG(LogTricityDrive, Display, TEXT("[TricityDrive] removed portal exit blocker at %s"), *EntId);
				}
			}
			else if (Ev.StartsWith(TEXT("portal_interrupt_load:")))
			{
				if (UTricityPortalSubsystem* PSub = GetWorld()->GetSubsystem<UTricityPortalSubsystem>())
				{
					if (ATricityBuildingInterior* I = PSub->FindInterior(Ev.RightChop(22)))
					{
						I->CancelLoadOrRequestUnload();
					}
				}
			}
			else if (Ev.StartsWith(TEXT("portal_sim_disconnect:")))
			{
				if (UTricityPortalSubsystem* PSub = GetWorld()->GetSubsystem<UTricityPortalSubsystem>())
				{
					if (APlayerController* PC = GetPC(); PC && PC->GetPawn())
					{
						const int32 Cleaned = PSub->SimulatePlayerDisconnectCleanup(PC->GetPawn());
						UE_LOG(LogTricityDrive, Display, TEXT("[TricityDrive] simulated disconnect cleanup: released=%d"), Cleaned);
					}
				}
			}
			UE_LOG(LogTricityDrive, Display, TEXT("[TricityDrive] event %s at t=%.2f"), *Ev, T);
			++EventsDone;
		}
		if (bCamRotInterp)
		{
			if (APlayerController* PC = GetPC())
			{
				const double Alpha = FMath::Clamp((T - CamRotT0) / FMath::Max(0.001, CamRotDur), 0.0, 1.0);
				const float Smooth = (float)(Alpha * Alpha * (3.0 - 2.0 * Alpha));
				const FQuat Q = FQuat::Slerp(CamRotStart.Quaternion(), CamRotTarget.Quaternion(), Smooth);
				PC->SetControlRotation(Q.Rotator());
				if (Alpha >= 1.0) { bCamRotInterp = false; }
			}
		}
		if (!bProfileGpuDone && Sc.ProfileGpuAtT >= 0.0 && T >= Sc.ProfileGpuAtT)
		{
			bProfileGpuDone = true;
			if (APlayerController* PC = GetPC())
			{
				PC->ConsoleCommand(TEXT("profilegpu"), true);
			}
			UE_LOG(LogTricityDrive, Display, TEXT("[TricityDrive] triggered profilegpu at t=%.2f"), T);
		}
		if (Sc.Path.Num() > 1 && !bPathDone)
		{
			ApplyAutopilot(T);
		}
		const bool bEnd = Sc.Path.Num() > 1 ? (bPathDone || T >= Sc.DurationS) : T >= Sc.DurationS;
		if (bEnd)
		{
			if (Sc.Path.Num() > 1 && Sc.StopS > 0.0)
			{
				Phase = EPhase::Stop;
				ReleaseAllKeys();
			}
			else
			{
				Sample(T, TEXT("run"));
				FinishScenario();
				if (++Current < Scenarios.Num()) { BeginScenario(); } else { FinishAll(); }
				return;
			}
		}
	}
	if (Phase == EPhase::Stop)
	{
		if (UChaosWheeledVehicleMovementComponent* Mov = GetMov())
		{
			// Brake while rolling; once (nearly) stopped switch to the handbrake, because in Chaos a
			// held brake at rest engages reverse (run_02 reversed at -90 km/h off the road).
			const bool bRolling = FMath::Abs(Mov->GetForwardSpeed() * 0.036) > 0.5;
			Mov->SetThrottleInput(0.f);
			Mov->SetSteeringInput(0.f);
			Mov->SetBrakeInput(bRolling ? 1.f : 0.f);
			Mov->SetHandbrakeInput(!bRolling);
		}
		const double EndT = (PathDoneT >= 0.0 ? PathDoneT : Sc.DurationS) + Sc.StopS;
		if (T >= EndT)
		{
			Sample(T, TEXT("stop"));
			FinishScenario();
			if (++Current < Scenarios.Num()) { BeginScenario(); } else { FinishAll(); }
			return;
		}
	}
	while (ShotsDone < Sc.Shots.Num() && T >= Sc.Shots[ShotsDone].Key)
	{
		Shot(Sc.Name + TEXT("_") + Sc.Shots[ShotsDone].Value);
		++ShotsDone;
	}
	if (T >= NextSample)
	{
		Sample(T, Phase == EPhase::Stop ? TEXT("stop") : TEXT("run"));
		NextSample += SampleDt;
	}
}
