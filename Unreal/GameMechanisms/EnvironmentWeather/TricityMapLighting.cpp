#include "TricityMapLighting.h"

#include "TricityEnvironmentSubsystem.h"
#include "TricityIndoorExposureZone.h"
#include "Components/LocalLightComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/RectLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Engine/Level.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

DEFINE_LOG_CATEGORY_STATIC(LogTricityMapLight, Log, All);

namespace TricityMapLight
{
	static constexpr int32 DefaultMaxLights = 60;
	static constexpr int32 DefaultMaxShadowLights = 8;
	static constexpr float DefaultHours = 12.0f;
	static constexpr float DefaultDeclinationDeg = 18.0f;
	static constexpr float EvalIntervalSec = 0.25f;

	static const TCHAR* ScheduleName(ETricityLightSchedule S)
	{
		switch (S)
		{
		case ETricityLightSchedule::Always: return TEXT("Always");
		case ETricityLightSchedule::Manual: return TEXT("Manual");
		case ETricityLightSchedule::Dusk: return TEXT("Dusk");
		case ETricityLightSchedule::Night: return TEXT("Night");
		case ETricityLightSchedule::Hours: return TEXT("Hours");
		default: return TEXT("?");
		}
	}

	static const TCHAR* RoleName(ETricityMapLightingRole R)
	{
		switch (R)
		{
		case ETricityMapLightingRole::Exterior: return TEXT("Exterior");
		case ETricityMapLightingRole::Interior: return TEXT("Interior");
		case ETricityMapLightingRole::Lab: return TEXT("Lab");
		default: return TEXT("?");
		}
	}

	static const TCHAR* OverrideName(ETricityLightGroupOverride O)
	{
		switch (O)
		{
		case ETricityLightGroupOverride::On: return TEXT("ON");
		case ETricityLightGroupOverride::Off: return TEXT("OFF");
		default: return TEXT("AUTO");
		}
	}

	static FString Key(FName Rig, FName Group)
	{
		return FString::Printf(TEXT("%s/%s"), Rig.IsNone() ? TEXT("*") : *Rig.ToString(), Group.IsNone() ? TEXT("*") : *Group.ToString());
	}

	static bool ReadVec3(const TSharedPtr<FJsonObject>& O, const TCHAR* Field, FVector& Out)
	{
		const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
		if (!O->TryGetArrayField(Field, Arr) || !Arr || Arr->Num() < 3)
		{
			return false;
		}
		Out = FVector((*Arr)[0]->AsNumber(), (*Arr)[1]->AsNumber(), (*Arr)[2]->AsNumber());
		return true;
	}

	static ETricitySocketLightType ParseType(const FString& S)
	{
		if (S.StartsWith(TEXT("Spot"), ESearchCase::IgnoreCase)) { return ETricitySocketLightType::Spot; }
		if (S.StartsWith(TEXT("Rect"), ESearchCase::IgnoreCase)) { return ETricitySocketLightType::Rect; }
		return ETricitySocketLightType::Point;
	}
}

// ============================================================================
// Rig
// ============================================================================
ATricityLightingRig::ATricityLightingRig()
{
	PrimaryActorTick.bCanEverTick = false;
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Movable);
	SetRootComponent(Root);
	Tags.Add(TEXT("TricityLightingRig"));
}

FName ATricityLightingRig::GetRigName() const
{
	return RigId.IsNone() ? FName(*GetName()) : RigId;
}

ETricityMapLightingRole ATricityLightingRig::GetRole() const
{
	return Profile ? Profile->Role : ETricityMapLightingRole::Interior;
}

int32 ATricityLightingRig::GetLitLightCount() const
{
	int32 N = 0;
	for (const TObjectPtr<ULocalLightComponent>& L : Lights) { if (L && L->IsVisible()) { ++N; } }
	return N;
}

int32 ATricityLightingRig::GetEmissiveMaterialCount(FName Group) const
{
	const TArray<TWeakObjectPtr<UMaterialInstanceDynamic>>* A = EmissiveMIDs.Find(Group);
	return A ? A->Num() : 0;
}

FTricityLightGroupDef ATricityLightingRig::ResolveGroup(FName Group) const
{
	if (Profile)
	{
		for (const FTricityLightGroupDef& G : Profile->Groups)
		{
			if (G.Name == Group) { return G; }
		}
	}
	FTricityLightGroupDef D;
	D.Name = Group;
	const FString S = Group.ToString();
	if (S.StartsWith(TEXT("dusk_"), ESearchCase::IgnoreCase)) { D.Schedule = ETricityLightSchedule::Dusk; }
	else if (S.StartsWith(TEXT("night_"), ESearchCase::IgnoreCase)) { D.Schedule = ETricityLightSchedule::Night; }
	else if (S.StartsWith(TEXT("office_"), ESearchCase::IgnoreCase)) { D.Schedule = ETricityLightSchedule::Hours; D.StartHour = 8.0f; D.EndHour = 20.0f; }
	else { D.Schedule = ETricityLightSchedule::Always; }
	return D;
}

void ATricityLightingRig::GetGroupNames(TArray<FName>& Out) const
{
	Out.Reset();
	for (const FTricityLightSocket& S : Sockets) { Out.AddUnique(S.Group); }
	if (Profile)
	{
		for (const FTricityEmissiveBinding& B : Profile->EmissiveBindings) { Out.AddUnique(B.Group); }
	}
}

int32 ATricityLightingRig::SetSocketsFromJson(const FString& JsonText, FString& OutError)
{
	using namespace TricityMapLight;
	OutError.Reset();
	TSharedPtr<FJsonValue> Root;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(JsonText);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
	{
		OutError = TEXT("JSON parse error");
		return -1;
	}
	const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
	TArray<TSharedPtr<FJsonValue>> Holder;
	if (Root->Type == EJson::Array)
	{
		Holder = Root->AsArray();
		Arr = &Holder;
	}
	else if (Root->Type == EJson::Object)
	{
		if (!Root->AsObject()->TryGetArrayField(TEXT("local_light_sockets"), Arr))
		{
			OutError = TEXT("object has no local_light_sockets array");
			return -1;
		}
	}
	if (!Arr)
	{
		OutError = TEXT("expected an array of sockets");
		return -1;
	}

	TArray<FTricityLightSocket> Parsed;
	for (int32 i = 0; i < Arr->Num(); ++i)
	{
		const TSharedPtr<FJsonObject> O = (*Arr)[i].IsValid() ? (*Arr)[i]->AsObject() : nullptr;
		if (!O.IsValid())
		{
			OutError = FString::Printf(TEXT("socket %d is not an object"), i);
			return -1;
		}
		FTricityLightSocket S;
		O->TryGetStringField(TEXT("socket_id"), S.SocketId);
		if (!ReadVec3(O, TEXT("ue_local_cm"), S.LocalCm) && !ReadVec3(O, TEXT("local_cm"), S.LocalCm))
		{
			OutError = FString::Printf(TEXT("socket %d (%s) has no ue_local_cm"), i, *S.SocketId);
			return -1;
		}
		FVector Rot;
		if (ReadVec3(O, TEXT("ue_rotation_deg"), Rot)) { S.LocalRotation = FRotator(Rot.X, Rot.Y, Rot.Z); }   // pitch, yaw, roll
		FString Type;
		if (O->TryGetStringField(TEXT("light_type"), Type)) { S.Type = ParseType(Type); }
		double V = 0.0;
		if (O->TryGetNumberField(TEXT("temperature_k"), V)) { S.TemperatureK = (float)V; }
		if (O->TryGetNumberField(TEXT("intensity_lm"), V)) { S.IntensityLumens = (float)V; }
		if (O->TryGetNumberField(TEXT("attenuation_radius_m"), V)) { S.AttenuationRadiusCm = (float)V * 100.0f; }
		if (O->TryGetNumberField(TEXT("attenuation_radius_cm"), V)) { S.AttenuationRadiusCm = (float)V; }
		if (O->TryGetNumberField(TEXT("spot_outer_cone_deg"), V)) { S.SpotOuterConeDeg = (float)V; }
		if (O->TryGetNumberField(TEXT("spot_inner_cone_deg"), V)) { S.SpotInnerConeDeg = (float)V; }
		if (O->TryGetNumberField(TEXT("rect_width_cm"), V)) { S.RectWidthCm = (float)V; }
		if (O->TryGetNumberField(TEXT("rect_height_cm"), V)) { S.RectHeightCm = (float)V; }
		FString Group;
		if (O->TryGetStringField(TEXT("dynamic_group"), Group) && !Group.IsEmpty()) { S.Group = FName(*Group); }
		bool bShadow = false;
		if (O->TryGetBoolField(TEXT("cast_shadows_recommended"), bShadow) || O->TryGetBoolField(TEXT("cast_shadows"), bShadow)) { S.bCastShadows = bShadow; }
		Parsed.Add(S);
	}
	Modify();
	Sockets = MoveTemp(Parsed);
	return Sockets.Num();
}

void ATricityLightingRig::BeginPlay()
{
	Super::BeginPlay();
	BuildLights();
	if (UTricityMapLightingSubsystem* Sub = GetWorld() ? GetWorld()->GetSubsystem<UTricityMapLightingSubsystem>() : nullptr)
	{
		Sub->RegisterRig(this);
	}
}

void ATricityLightingRig::EndPlay(const EEndPlayReason::Type Reason)
{
	if (UTricityMapLightingSubsystem* Sub = GetWorld() ? GetWorld()->GetSubsystem<UTricityMapLightingSubsystem>() : nullptr)
	{
		Sub->UnregisterRig(this);
	}
	Super::EndPlay(Reason);
}

void ATricityLightingRig::BuildLights()
{
	using namespace TricityMapLight;
	for (TObjectPtr<ULocalLightComponent>& L : Lights) { if (L) { L->DestroyComponent(); } }
	Lights.Reset();
	LightGroups.Reset();
	GroupOn.Reset();
	DroppedLights = 0;
	ShadowLights = 0;

	const int32 MaxLights = Profile ? Profile->MaxLights : DefaultMaxLights;
	const int32 MaxShadow = Profile ? Profile->MaxShadowLights : DefaultMaxShadowLights;
	TMap<FName, int32> GroupShadows;
	int32 ShadowsRefused = 0;

	for (int32 i = 0; i < Sockets.Num(); ++i)
	{
		const FTricityLightSocket& S = Sockets[i];
		if (Lights.Num() >= MaxLights)
		{
			++DroppedLights;
			continue;
		}
		ULocalLightComponent* L = nullptr;
		const FName CompName = MakeUniqueObjectName(this, ULocalLightComponent::StaticClass(), FName(*FString::Printf(TEXT("MapLight_%s"), S.SocketId.IsEmpty() ? *FString::FromInt(i) : *S.SocketId)));
		switch (S.Type)
		{
		case ETricitySocketLightType::Spot:
		{
			USpotLightComponent* Spot = NewObject<USpotLightComponent>(this, CompName);
			Spot->OuterConeAngle = FMath::Clamp(S.SpotOuterConeDeg, 1.0f, 80.0f);
			Spot->InnerConeAngle = FMath::Clamp(S.SpotInnerConeDeg, 0.0f, Spot->OuterConeAngle);
			L = Spot;
			break;
		}
		case ETricitySocketLightType::Rect:
		{
			URectLightComponent* Rect = NewObject<URectLightComponent>(this, CompName);
			Rect->SourceWidth = FMath::Max(1.0f, S.RectWidthCm);
			Rect->SourceHeight = FMath::Max(1.0f, S.RectHeightCm);
			L = Rect;
			break;
		}
		default:
			L = NewObject<UPointLightComponent>(this, CompName);
			break;
		}

		const FTricityLightGroupDef Def = ResolveGroup(S.Group);
		bool bShadow = false;
		if (S.bCastShadows)
		{
			int32& GS = GroupShadows.FindOrAdd(S.Group);
			if (GS < Def.MaxShadowLights && ShadowLights < MaxShadow) { ++GS; ++ShadowLights; bShadow = true; }
			else { ++ShadowsRefused; }
		}

		L->SetMobility(EComponentMobility::Movable);
		L->IntensityUnits = ELightUnits::Lumens;
		L->Intensity = FMath::Max(0.0f, S.IntensityLumens);
		L->bUseTemperature = true;
		L->Temperature = FMath::Clamp(S.TemperatureK, 1700.0f, 12000.0f);
		L->AttenuationRadius = FMath::Max(10.0f, S.AttenuationRadiusCm);
		L->CastShadows = bShadow;
		L->SetVisibility(false);
		L->SetupAttachment(GetRootComponent());
		L->SetRelativeLocationAndRotation(S.LocalCm, S.LocalRotation);
		L->RegisterComponent();
		AddInstanceComponent(L);
		Lights.Add(L);
		LightGroups.Add(S.Group);
		GroupOn.FindOrAdd(S.Group) = false;
	}

	UE_LOG(LogTricityMapLight, Display, TEXT("[TricityMapLight] rig=%s built lights=%d dropped=%d shadow=%d shadow_refused=%d budget=%d/%d profile=%s"),
		*GetRigName().ToString(), Lights.Num(), DroppedLights, ShadowLights, ShadowsRefused, MaxLights, MaxShadow,
		Profile ? *Profile->GetPathName() : TEXT("none"));
	if (DroppedLights > 0 || ShadowsRefused > 0)
	{
		UE_LOG(LogTricityMapLight, Warning, TEXT("[TricityMapLight] rig=%s over budget: %d sockets not created, %d lights without shadows"),
			*GetRigName().ToString(), DroppedLights, ShadowsRefused);
	}
}

void ATricityLightingRig::BindLevelContent()
{
	bLevelContentBound = true;
	ULevel* Level = GetLevel();
	if (!Level)
	{
		return;
	}

	int32 Bound = 0;
	if (Profile && Profile->EmissiveBindings.Num() > 0)
	{
		TMap<FName, FName> SlotToGroup;
		for (const FTricityEmissiveBinding& B : Profile->EmissiveBindings)
		{
			if (!B.MaterialSlot.IsNone() && !B.Group.IsNone()) { SlotToGroup.Add(B.MaterialSlot, B.Group); }
		}
		for (AActor* A : Level->Actors)
		{
			if (!A) { continue; }
			TInlineComponentArray<UStaticMeshComponent*> Comps(A);
			for (UStaticMeshComponent* C : Comps)
			{
				const UStaticMesh* SM = C ? C->GetStaticMesh() : nullptr;
				if (!SM) { continue; }
				const TArray<FStaticMaterial>& Mats = SM->GetStaticMaterials();
				for (int32 i = 0; i < Mats.Num(); ++i)
				{
					const FName* G = SlotToGroup.Find(Mats[i].MaterialSlotName);
					if (!G) { continue; }
					if (UMaterialInstanceDynamic* MID = C->CreateDynamicMaterialInstance(i))
					{
						EmissiveMIDs.FindOrAdd(*G).Add(MID);
						GroupOn.FindOrAdd(*G);
						++Bound;
					}
				}
			}
		}
	}

	int32 Zones = 0;
	if (Profile && Profile->Role == ETricityMapLightingRole::Interior && Profile->bApplyIndoorExposure)
	{
		for (AActor* A : Level->Actors)
		{
			if (ATricityIndoorExposureZone* Z = Cast<ATricityIndoorExposureZone>(A))
			{
				Z->SetLook(Profile->IndoorMinEV100, Profile->IndoorMaxEV100, Profile->IndoorExposureBias);
				++Zones;
			}
		}
	}

	UE_LOG(LogTricityMapLight, Display, TEXT("[TricityMapLight] rig=%s level=%s emissive_materials=%d exposure_zones=%d"),
		*GetRigName().ToString(), *Level->GetOuter()->GetName(), Bound, Zones);
}

void ATricityLightingRig::ApplyGroup(FName Group, bool bOn)
{
	GroupOn.FindOrAdd(Group) = bOn;
	for (int32 i = 0; i < Lights.Num(); ++i)
	{
		if (LightGroups[i] == Group && Lights[i]) { Lights[i]->SetVisibility(bOn); }
	}
	if (TArray<TWeakObjectPtr<UMaterialInstanceDynamic>>* MIDs = EmissiveMIDs.Find(Group))
	{
		const FName Param = Profile ? Profile->EmissiveParameter : FName(TEXT("TricityPower"));
		for (const TWeakObjectPtr<UMaterialInstanceDynamic>& M : *MIDs)
		{
			if (M.IsValid()) { M->SetScalarParameterValue(Param, bOn ? 1.0f : 0.0f); }
		}
	}
}

// ============================================================================
// Subsystem
// ============================================================================
bool UTricityMapLightingSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld();
}

TStatId UTricityMapLightingSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UTricityMapLightingSubsystem, STATGROUP_Tickables);
}

void UTricityMapLightingSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	RegisterConsoleCommands();
	UE_LOG(LogTricityMapLight, Display, TEXT("[TricityMapLight] subsystem ready map=%s persistent_look=%s"),
		*InWorld.GetMapName(), *FindPersistentLookPath(&InWorld));
}

void UTricityMapLightingSubsystem::Deinitialize()
{
	for (IConsoleObject* C : ConsoleCommands) { if (C) { IConsoleManager::Get().UnregisterConsoleObject(C); } }
	ConsoleCommands.Reset();
	Rigs.Reset();
	Super::Deinitialize();
}

void UTricityMapLightingSubsystem::RegisterRig(ATricityLightingRig* Rig)
{
	if (!Rig) { return; }
	Rigs.RemoveAll([](const TWeakObjectPtr<ATricityLightingRig>& R) { return !R.IsValid(); });
	Rigs.AddUnique(Rig);
	TArray<FName> Groups;
	Rig->GetGroupNames(Groups);
	UE_LOG(LogTricityMapLight, Display, TEXT("[TricityMapLight] rig=%s registered role=%s level=%s groups=%d rigs=%d"),
		*Rig->GetRigName().ToString(), TricityMapLight::RoleName(Rig->GetRole()),
		Rig->GetLevel() ? *Rig->GetLevel()->GetOuter()->GetName() : TEXT("?"), Groups.Num(), Rigs.Num());
	EvaluateRig(Rig, TEXT("register"));
}

void UTricityMapLightingSubsystem::UnregisterRig(ATricityLightingRig* Rig)
{
	const int32 Removed = Rigs.RemoveAll([Rig](const TWeakObjectPtr<ATricityLightingRig>& R) { return !R.IsValid() || R.Get() == Rig; });
	if (Rig && Removed > 0)
	{
		UE_LOG(LogTricityMapLight, Display, TEXT("[TricityMapLight] rig=%s unregistered rigs=%d"), *Rig->GetRigName().ToString(), Rigs.Num());
	}
}

void UTricityMapLightingSubsystem::GetRigs(TArray<ATricityLightingRig*>& Out) const
{
	Out.Reset();
	for (const TWeakObjectPtr<ATricityLightingRig>& R : Rigs) { if (R.IsValid()) { Out.Add(R.Get()); } }
}

FString UTricityMapLightingSubsystem::FindPersistentLookPath(const UWorld* World)
{
	if (!World || !World->PersistentLevel)
	{
		return FString();
	}
	for (TActorIterator<ATricityLightingRig> It(const_cast<UWorld*>(World)); It; ++It)
	{
		const ATricityLightingRig* Rig = *It;
		if (Rig->GetLevel() != World->PersistentLevel || !Rig->Profile) { continue; }
		if (Rig->Profile->Role == ETricityMapLightingRole::Interior || Rig->Profile->BaseLookPath.IsEmpty()) { continue; }
		return Rig->Profile->BaseLookPath;
	}
	return FString();
}

float UTricityMapLightingSubsystem::GetScheduleHours() const
{
	if (TimeOverrideHours >= 0.0f)
	{
		return FMath::Fmod(TimeOverrideHours, 24.0f);
	}
	if (const UTricityEnvironmentSubsystem* Env = GetWorld() ? GetWorld()->GetSubsystem<UTricityEnvironmentSubsystem>() : nullptr)
	{
		if (Env->IsDirectorActive()) { return Env->GetEffectiveLightingState().TimeOfDayHours; }
	}
	return TricityMapLight::DefaultHours;
}

float UTricityMapLightingSubsystem::GetSunElevationDeg() const
{
	float Declination = TricityMapLight::DefaultDeclinationDeg;
	if (const UTricityEnvironmentSubsystem* Env = GetWorld() ? GetWorld()->GetSubsystem<UTricityEnvironmentSubsystem>() : nullptr)
	{
		if (Env->IsDirectorActive()) { Declination = Env->GetEffectiveLightingState().SolarDeclinationDeg; }
	}
	// ComputeTricitySunRotation returns Pitch = -elevation (elevation clamped to -15..85).
	return -UTricityEnvironmentSubsystem::ComputeTricitySunRotation(GetScheduleHours(), Declination).Pitch;
}

FString UTricityMapLightingSubsystem::GetTimeSourceName() const
{
	if (TimeOverrideHours >= 0.0f) { return TEXT("override"); }
	if (const UTricityEnvironmentSubsystem* Env = GetWorld() ? GetWorld()->GetSubsystem<UTricityEnvironmentSubsystem>() : nullptr)
	{
		if (Env->IsDirectorActive()) { return TEXT("director"); }
	}
	return TEXT("default-noon");
}

bool UTricityMapLightingSubsystem::IsScheduledOn(const FTricityLightGroupDef& Def) const
{
	const float H = GetScheduleHours();
	switch (Def.Schedule)
	{
	case ETricityLightSchedule::Always: return true;
	case ETricityLightSchedule::Manual: return false;
	case ETricityLightSchedule::Dusk: return GetSunElevationDeg() < Def.DuskSunElevationDeg;
	case ETricityLightSchedule::Night: return H >= 19.0f || H < 5.0f;   // same window as the director's IsNightHours
	case ETricityLightSchedule::Hours:
		return Def.StartHour <= Def.EndHour ? (H >= Def.StartHour && H < Def.EndHour) : (H >= Def.StartHour || H < Def.EndHour);
	default: return false;
	}
}

ETricityLightGroupOverride UTricityMapLightingSubsystem::GetGroupOverride(FName Rig, FName Group) const
{
	using namespace TricityMapLight;
	const FString Keys[] = { Key(Rig, Group), Key(Rig, NAME_None), Key(NAME_None, Group), Key(NAME_None, NAME_None) };
	for (const FString& K : Keys)
	{
		if (const ETricityLightGroupOverride* O = Overrides.Find(K)) { return *O; }
	}
	return ETricityLightGroupOverride::Auto;
}

void UTricityMapLightingSubsystem::SetGroupOverride(FName Rig, FName Group, ETricityLightGroupOverride Override)
{
	using namespace TricityMapLight;
	// A wider override replaces the narrower ones it covers.
	for (auto It = Overrides.CreateIterator(); It; ++It)
	{
		FString R, G;
		It.Key().Split(TEXT("/"), &R, &G);
		const bool bRigCovered = Rig.IsNone() || R == Rig.ToString();
		const bool bGroupCovered = Group.IsNone() || G == Group.ToString();
		if (bRigCovered && bGroupCovered) { It.RemoveCurrent(); }
	}
	if (Override != ETricityLightGroupOverride::Auto)
	{
		Overrides.Add(Key(Rig, Group), Override);
	}
	UE_LOG(LogTricityMapLight, Display, TEXT("[TricityMapLight] override %s = %s"), *Key(Rig, Group), OverrideName(Override));
	EvaluateAll(TEXT("override"));
}

void UTricityMapLightingSubsystem::EvaluateRig(ATricityLightingRig* Rig, const TCHAR* Reason)
{
	if (!Rig) { return; }
	if (!Rig->IsLevelContentBound()) { Rig->BindLevelContent(); }
	TArray<FName> Groups;
	Rig->GetGroupNames(Groups);
	const FName RigName = Rig->GetRigName();
	for (const FName G : Groups)
	{
		const FTricityLightGroupDef Def = Rig->ResolveGroup(G);
		const ETricityLightGroupOverride O = GetGroupOverride(RigName, G);
		const bool bOn = O == ETricityLightGroupOverride::On ? true : (O == ETricityLightGroupOverride::Off ? false : IsScheduledOn(Def));
		const bool bWasOn = Rig->IsGroupOn(G);
		const bool bFirst = FCString::Strcmp(Reason, TEXT("register")) == 0;
		if (bOn != bWasOn || bFirst)
		{
			Rig->ApplyGroup(G, bOn);
			UE_LOG(LogTricityMapLight, Display, TEXT("[TricityMapLight] group rig=%s group=%s on=%d schedule=%s override=%s hours=%.2f sun_elev=%.1f reason=%s"),
				*RigName.ToString(), *G.ToString(), bOn ? 1 : 0, TricityMapLight::ScheduleName(Def.Schedule), TricityMapLight::OverrideName(O),
				GetScheduleHours(), GetSunElevationDeg(), Reason);
		}
	}
}

void UTricityMapLightingSubsystem::EvaluateAll(const TCHAR* Reason)
{
	Rigs.RemoveAll([](const TWeakObjectPtr<ATricityLightingRig>& R) { return !R.IsValid(); });
	for (const TWeakObjectPtr<ATricityLightingRig>& R : Rigs) { EvaluateRig(R.Get(), Reason); }
}

void UTricityMapLightingSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (Rigs.Num() == 0) { return; }
	EvalAccum += DeltaTime;
	if (EvalAccum < TricityMapLight::EvalIntervalSec) { return; }
	EvalAccum = 0.0f;
	EvaluateAll(TEXT("schedule"));
}

void UTricityMapLightingSubsystem::LogState() const
{
	using namespace TricityMapLight;
	UE_LOG(LogTricityMapLight, Display, TEXT("[TricityMapLight] state time=%.2f source=%s sun_elev=%.1f rigs=%d persistent_look=%s"),
		GetScheduleHours(), *GetTimeSourceName(), GetSunElevationDeg(), Rigs.Num(), *FindPersistentLookPath(GetWorld()));
	for (const TWeakObjectPtr<ATricityLightingRig>& R : Rigs)
	{
		const ATricityLightingRig* Rig = R.Get();
		if (!Rig) { continue; }
		UE_LOG(LogTricityMapLight, Display, TEXT("[TricityMapLight]  rig=%s role=%s lights=%d lit=%d dropped=%d shadow=%d"),
			*Rig->GetRigName().ToString(), RoleName(Rig->GetRole()), Rig->GetCreatedLightCount(), Rig->GetLitLightCount(),
			Rig->GetDroppedLightCount(), Rig->GetShadowLightCount());
		TArray<FName> Groups;
		Rig->GetGroupNames(Groups);
		for (const FName G : Groups)
		{
			const FTricityLightGroupDef Def = Rig->ResolveGroup(G);
			UE_LOG(LogTricityMapLight, Display, TEXT("[TricityMapLight]    group=%s on=%d schedule=%s window=%.2f-%.2f dusk_elev=%.1f override=%s emissive=%d"),
				*G.ToString(), Rig->IsGroupOn(G) ? 1 : 0, ScheduleName(Def.Schedule), Def.StartHour, Def.EndHour, Def.DuskSunElevationDeg,
				OverrideName(GetGroupOverride(Rig->GetRigName(), G)), Rig->GetEmissiveMaterialCount(G));
		}
	}
}

void UTricityMapLightingSubsystem::RegisterConsoleCommands()
{
	if (ConsoleCommands.Num() > 0) { return; }
	IConsoleManager& CM = IConsoleManager::Get();
	TWeakObjectPtr<UTricityMapLightingSubsystem> WeakThis(this);

	ConsoleCommands.Add(CM.RegisterConsoleCommand(
		TEXT("tricity.maplight.list"),
		TEXT("Log map lighting rigs, groups, schedules and overrides."),
		FConsoleCommandDelegate::CreateLambda([WeakThis]() { if (WeakThis.IsValid()) { WeakThis->LogState(); } }), ECVF_Default));

	ConsoleCommands.Add(CM.RegisterConsoleCommand(
		TEXT("tricity.maplight.group"),
		TEXT("Force a light group: tricity.maplight.group <rig|*> <group|*> on|off|auto"),
		FConsoleCommandWithArgsDelegate::CreateLambda([WeakThis](const TArray<FString>& Args)
		{
			if (!WeakThis.IsValid() || Args.Num() < 3) { return; }
			const FName Rig = Args[0] == TEXT("*") ? NAME_None : FName(*Args[0]);
			const FName Group = Args[1] == TEXT("*") ? NAME_None : FName(*Args[1]);
			ETricityLightGroupOverride O = ETricityLightGroupOverride::Auto;
			if (Args[2].Equals(TEXT("on"), ESearchCase::IgnoreCase)) { O = ETricityLightGroupOverride::On; }
			else if (Args[2].Equals(TEXT("off"), ESearchCase::IgnoreCase)) { O = ETricityLightGroupOverride::Off; }
			WeakThis->SetGroupOverride(Rig, Group, O);
		}), ECVF_Default));

	ConsoleCommands.Add(CM.RegisterConsoleCommand(
		TEXT("tricity.maplight.time"),
		TEXT("Fix the hour used by light schedules: tricity.maplight.time <0..24|auto> (does not move the sun)."),
		FConsoleCommandWithArgsDelegate::CreateLambda([WeakThis](const TArray<FString>& Args)
		{
			if (!WeakThis.IsValid() || Args.Num() < 1) { return; }
			WeakThis->SetTimeOverride(Args[0].Equals(TEXT("auto"), ESearchCase::IgnoreCase) ? -1.0f : FMath::Clamp(FCString::Atof(*Args[0]), 0.0f, 24.0f));
			WeakThis->LogState();
		}), ECVF_Default));

	ConsoleCommands.RemoveAll([](IConsoleObject* C) { return C == nullptr; });
}
