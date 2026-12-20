#include "TricityWorldPopulationSettings.h"
#include "Misc/ConfigCacheIni.h"
namespace { const TCHAR* Section = TEXT("/Script/TricityWorldPopulation.PopulationSettings"); }

void UTricityWorldPopulationSettings::Initialize(FSubsystemCollectionBase& Collection) { Super::Initialize(Collection); Load(); }
void UTricityWorldPopulationSettings::Load()
{
    int32 D = static_cast<int32>(Config.Density); GConfig->GetInt(Section, TEXT("Density"), D, GGameUserSettingsIni);
    Config.Density = static_cast<ETricityPopulationDensity>(FMath::Clamp(D, 0, 5));
    GConfig->GetBool(Section, TEXT("NpcEnabled"), Config.bNpcEnabled, GGameUserSettingsIni);
    GConfig->GetBool(Section, TEXT("TrafficEnabled"), Config.bTrafficEnabled, GGameUserSettingsIni);
    GConfig->GetBool(Section, TEXT("NpcVoiceEnabled"), Config.bNpcVoiceEnabled, GGameUserSettingsIni);
    GConfig->GetInt(Section, TEXT("TrafficVehicleLimit"), Config.TrafficVehicleLimit, GGameUserSettingsIni);
    GConfig->GetFloat(Section, TEXT("TrafficSpeedMultiplier"), Config.TrafficSpeedMultiplier, GGameUserSettingsIni);
    GConfig->GetBool(Section, TEXT("UseAutomotivePaint"), Config.bUseAutomotivePaint, GGameUserSettingsIni);
    Config.TrafficVehicleLimit = FMath::Clamp(Config.TrafficVehicleLimit, -1, 40);
    Config.TrafficSpeedMultiplier = FMath::Clamp(Config.TrafficSpeedMultiplier, 0.5f, 1.2f);
}
void UTricityWorldPopulationSettings::Save() const
{
    GConfig->SetInt(Section, TEXT("Density"), static_cast<int32>(Config.Density), GGameUserSettingsIni);
    GConfig->SetBool(Section, TEXT("NpcEnabled"), Config.bNpcEnabled, GGameUserSettingsIni);
    GConfig->SetBool(Section, TEXT("TrafficEnabled"), Config.bTrafficEnabled, GGameUserSettingsIni);
    GConfig->SetBool(Section, TEXT("NpcVoiceEnabled"), Config.bNpcVoiceEnabled, GGameUserSettingsIni);
    GConfig->SetInt(Section, TEXT("TrafficVehicleLimit"), Config.TrafficVehicleLimit, GGameUserSettingsIni);
    GConfig->SetFloat(Section, TEXT("TrafficSpeedMultiplier"), Config.TrafficSpeedMultiplier, GGameUserSettingsIni);
    GConfig->SetBool(Section, TEXT("UseAutomotivePaint"), Config.bUseAutomotivePaint, GGameUserSettingsIni);
    GConfig->Flush(false, GGameUserSettingsIni);
}
void UTricityWorldPopulationSettings::SetDensity(ETricityPopulationDensity V, bool bSave) { Config.Density = V; if (bSave) Save(); }
void UTricityWorldPopulationSettings::SetNpcEnabled(bool V, bool bSave) { Config.bNpcEnabled = V; if (bSave) Save(); }
void UTricityWorldPopulationSettings::SetTrafficEnabled(bool V, bool bSave) { Config.bTrafficEnabled = V; if (bSave) Save(); }
void UTricityWorldPopulationSettings::SetNpcVoiceEnabled(bool V, bool bSave) { Config.bNpcVoiceEnabled = V; if (bSave) Save(); }
void UTricityWorldPopulationSettings::SetTrafficVehicleLimit(int32 V, bool bSave) { Config.TrafficVehicleLimit = FMath::Clamp(V, -1, 40); if (bSave) Save(); }
void UTricityWorldPopulationSettings::SetTrafficSpeedMultiplier(float V, bool bSave) { Config.TrafficSpeedMultiplier = FMath::Clamp(V, 0.5f, 1.2f); if (bSave) Save(); }
void UTricityWorldPopulationSettings::SetAutomotivePaintEnabled(bool V, bool bSave) { Config.bUseAutomotivePaint = V; if (bSave) Save(); }
int32 UTricityWorldPopulationSettings::GetNpcActorBudget() const { static const int32 V[] = {8,16,30,50,80,120}; return V[static_cast<int32>(Config.Density)]; }
int32 UTricityWorldPopulationSettings::GetTrafficActorBudget() const { static const int32 V[] = {3,6,10,18,28,40}; return Config.TrafficVehicleLimit >= 0 ? Config.TrafficVehicleLimit : V[static_cast<int32>(Config.Density)]; }
FString UTricityWorldPopulationSettings::DensityLabel(ETricityPopulationDensity V)
{
    static const TCHAR* Labels[] = {TEXT("Very Low"),TEXT("Low"),TEXT("Moderate"),TEXT("High"),TEXT("Very High"),TEXT("Indian Scale")}; return Labels[static_cast<int32>(V)];
}
