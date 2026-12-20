// Tricity map lighting interface (L1, 2026-12-16; plan WorldCompiler/design/OfficeInteriors_IntKitA/02_MAP_LIGHTING_INTERFACE.md).
//
// UTricityMapLightingProfile  data asset: what a map or interior level is (Exterior / Interior / Lab), its base look file,
//                             its indoor exposure, its light groups with schedules, and which emissive slots follow which group.
// ATricityLightingRig         one per map or interior level. Holds light sockets in the ITCITY83A `local_light_sockets` schema,
//                             creates the lights at BeginPlay (all off), and registers with the subsystem; EndPlay unregisters,
//                             so a streamed interior (Mode A or B) joins and leaves the lighting on its own.
// UTricityMapLightingSubsystem  evaluates every registered rig's groups from the time of day / sun elevation (taken from the
//                             environment director when it runs, else a fixed hour), applies ON/OFF/AUTO overrides, switches
//                             lights and the emissive parameter, and guards the light budget (60 movable / 8 shadowed per rig).
// Console: tricity.maplight.list | tricity.maplight.group <rig|*> <group|*> on|off|auto | tricity.maplight.time <hours|auto>
// Log lines "[TricityMapLight] ..." are machine-readable.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GameFramework/Actor.h"
#include "Subsystems/WorldSubsystem.h"
#include "TricityMapLighting.generated.h"

class ULocalLightComponent;
class UMaterialInstanceDynamic;
class IConsoleObject;

UENUM(BlueprintType)
enum class ETricityMapLightingRole : uint8
{
	Exterior,
	Interior,
	Lab
};

UENUM(BlueprintType)
enum class ETricityLightSchedule : uint8
{
	/** Always on. */
	Always,
	/** Off unless forced ON by an override. */
	Manual,
	/** On while the sun is below DuskSunElevationDeg. */
	Dusk,
	/** On during the director's night window (19:00-05:00). */
	Night,
	/** On between StartHour and EndHour (wraps past midnight when Start > End). */
	Hours
};

UENUM(BlueprintType)
enum class ETricitySocketLightType : uint8
{
	Point,
	Spot,
	Rect
};

UENUM(BlueprintType)
enum class ETricityLightGroupOverride : uint8
{
	Auto,
	On,
	Off
};

USTRUCT(BlueprintType)
struct AMITYHORROR_API FTricityLightGroupDef
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|MapLight") FName Name = NAME_None;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|MapLight") ETricityLightSchedule Schedule = ETricityLightSchedule::Always;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|MapLight", meta = (ClampMin = "0", ClampMax = "24")) float StartHour = 8.0f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|MapLight", meta = (ClampMin = "0", ClampMax = "24")) float EndHour = 20.0f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|MapLight", meta = (ClampMin = "-15", ClampMax = "30")) float DuskSunElevationDeg = 6.0f;
	/** Shadow-casting lights allowed in this group (sockets beyond it still light, without shadows). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|MapLight", meta = (ClampMin = "0")) int32 MaxShadowLights = 4;
};

USTRUCT(BlueprintType)
struct AMITYHORROR_API FTricityEmissiveBinding
{
	GENERATED_BODY()

	/** Static mesh material slot name, e.g. OFF_Emissive_ScreenUI. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|MapLight") FName MaterialSlot = NAME_None;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|MapLight") FName Group = NAME_None;
};

UCLASS(BlueprintType)
class AMITYHORROR_API UTricityMapLightingProfile : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|MapLight") ETricityMapLightingRole Role = ETricityMapLightingRole::Interior;
	/** Exterior / Lab only: look JSON (FTricityLightCalibration), relative to the project dir, e.g.
	 *  Content/Tricity_UT/Data/Lighting/world_daylight_d_v1.json. Used before DefaultGame.ini [TricityMapLook]. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|MapLight") FString BaseLookPath;
	/** Interior only: push these values into the ATricityIndoorExposureZone actors of the rig's level. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|MapLight") bool bApplyIndoorExposure = true;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|MapLight") float IndoorMinEV100 = 7.5f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|MapLight") float IndoorMaxEV100 = 11.0f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|MapLight") float IndoorExposureBias = 0.0f;
	/** Groups not listed here get a schedule from their name: dusk_* = Dusk, night_* = Night, office_* = Hours 08-20, else Always. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|MapLight") TArray<FTricityLightGroupDef> Groups;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|MapLight") TArray<FTricityEmissiveBinding> EmissiveBindings;
	/** Scalar parameter set to 1 (on) / 0 (off) on bound emissive materials. Materials without it are unaffected. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|MapLight") FName EmissiveParameter = TEXT("TricityPower");
	/** Interior plan doc 00 budget: <= 60 movable lights resident, <= 8 shadow-casting per room. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|MapLight", meta = (ClampMin = "0")) int32 MaxLights = 60;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|MapLight", meta = (ClampMin = "0")) int32 MaxShadowLights = 8;
};

/** One light, same fields as ITCITY83A `local_light_sockets` (socket_id, ue_local_cm, light_type, temperature_k, intensity_lm,
 *  attenuation_radius_m, dynamic_group, cast_shadows_recommended). Position and rotation are in the rig's frame. */
USTRUCT(BlueprintType)
struct AMITYHORROR_API FTricityLightSocket
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|MapLight") FString SocketId;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|MapLight") FVector LocalCm = FVector::ZeroVector;
	/** Spot / rect aim; default points straight down. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|MapLight") FRotator LocalRotation = FRotator(-90.0f, 0.0f, 0.0f);
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|MapLight") ETricitySocketLightType Type = ETricitySocketLightType::Point;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|MapLight") float TemperatureK = 4000.0f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|MapLight") float IntensityLumens = 1500.0f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|MapLight") float AttenuationRadiusCm = 1000.0f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|MapLight") FName Group = TEXT("default");
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|MapLight") bool bCastShadows = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|MapLight") float SpotOuterConeDeg = 44.0f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|MapLight") float SpotInnerConeDeg = 22.0f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|MapLight") float RectWidthCm = 60.0f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|MapLight") float RectHeightCm = 60.0f;
};

UCLASS()
class AMITYHORROR_API ATricityLightingRig : public AActor
{
	GENERATED_BODY()

public:
	ATricityLightingRig();

	/** Name in logs and console; empty = actor name. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|MapLight") FName RigId = NAME_None;
	/** Optional: without a profile the rig is an interior with name-derived group schedules and default budgets. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|MapLight") TObjectPtr<UTricityMapLightingProfile> Profile;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|MapLight") TArray<FTricityLightSocket> Sockets;

	/** Replace Sockets from JSON text: an array of socket objects, or an object holding `local_light_sockets`.
	 *  Returns the number read (-1 on a parse error, with OutError set). Callable from editor Python. */
	UFUNCTION(BlueprintCallable, Category = "Tricity|MapLight")
	int32 SetSocketsFromJson(const FString& JsonText, FString& OutError);

	UFUNCTION(BlueprintPure, Category = "Tricity|MapLight") FName GetRigName() const;
	UFUNCTION(BlueprintPure, Category = "Tricity|MapLight") ETricityMapLightingRole GetRole() const;
	UFUNCTION(BlueprintPure, Category = "Tricity|MapLight") int32 GetCreatedLightCount() const { return Lights.Num(); }
	UFUNCTION(BlueprintPure, Category = "Tricity|MapLight") int32 GetDroppedLightCount() const { return DroppedLights; }
	UFUNCTION(BlueprintPure, Category = "Tricity|MapLight") int32 GetShadowLightCount() const { return ShadowLights; }
	UFUNCTION(BlueprintPure, Category = "Tricity|MapLight") int32 GetLitLightCount() const;

	/** Group definition: the profile's, else one derived from the group name. */
	FTricityLightGroupDef ResolveGroup(FName Group) const;
	/** Every group used by a socket or an emissive binding, in first-seen order. */
	void GetGroupNames(TArray<FName>& Out) const;
	bool IsGroupOn(FName Group) const { const bool* B = GroupOn.Find(Group); return B && *B; }
	int32 GetEmissiveMaterialCount(FName Group) const;

	/** Called by the subsystem: switch one group's lights and emissive materials. */
	void ApplyGroup(FName Group, bool bOn);
	/** Called by the subsystem once after registration: bind emissive slots in this rig's level, apply indoor exposure. */
	void BindLevelContent();
	bool IsLevelContentBound() const { return bLevelContentBound; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	void BuildLights();

	UPROPERTY(Transient) TArray<TObjectPtr<ULocalLightComponent>> Lights;
	TArray<FName> LightGroups;   // parallel to Lights
	TMap<FName, TArray<TWeakObjectPtr<UMaterialInstanceDynamic>>> EmissiveMIDs;
	TMap<FName, bool> GroupOn;
	int32 DroppedLights = 0;
	int32 ShadowLights = 0;
	bool bLevelContentBound = false;
};

UCLASS()
class AMITYHORROR_API UTricityMapLightingSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	void RegisterRig(ATricityLightingRig* Rig);
	void UnregisterRig(ATricityLightingRig* Rig);
	void GetRigs(TArray<ATricityLightingRig*>& Out) const;

	/** Look file from a rig in the persistent level whose profile is Exterior/Lab and names BaseLookPath; empty if none.
	 *  Relative to the project dir, as in DefaultGame.ini [TricityMapLook]. Works before rigs register. */
	static FString FindPersistentLookPath(const UWorld* World);

	/** Group override; Rig/Group NAME_None = every rig / every group. Re-evaluates at once. */
	void SetGroupOverride(FName Rig, FName Group, ETricityLightGroupOverride Override);
	ETricityLightGroupOverride GetGroupOverride(FName Rig, FName Group) const;

	/** Fixed hour for schedules (< 0 = automatic: the director's effective time, else 12:00). */
	void SetTimeOverride(float Hours) { TimeOverrideHours = Hours; EvaluateAll(TEXT("time")); }
	float GetScheduleHours() const;
	float GetSunElevationDeg() const;
	FString GetTimeSourceName() const;

	/** Schedule result for one group at the current time (overrides not applied). */
	bool IsScheduledOn(const FTricityLightGroupDef& Def) const;

	void LogState() const;

private:
	void EvaluateAll(const TCHAR* Reason);
	void EvaluateRig(ATricityLightingRig* Rig, const TCHAR* Reason);
	void RegisterConsoleCommands();

	TArray<TWeakObjectPtr<ATricityLightingRig>> Rigs;
	TMap<FString, ETricityLightGroupOverride> Overrides;   // key "<rig>/<group>", "*" for all
	TArray<IConsoleObject*> ConsoleCommands;
	float TimeOverrideHours = -1.0f;
	float EvalAccum = 0.0f;
};
