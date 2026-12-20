#include "TricityAudioManagerSubsystem.h"
#include "Components/AudioComponent.h"
#include "Components/SceneComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundClass.h"
#include "Sound/SoundMix.h"
#include "Misc/ConfigCacheIni.h"

namespace
{
	const TCHAR* AudioSection = TEXT("/Script/TricityAudio.TricityAudioSettings");
}

void UTricityAudioManagerSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	LoadAudioSettings();
}

void UTricityAudioManagerSubsystem::Deinitialize()
{
	if (RoutingProfile && RoutingProfile->SettingsMix.IsValid())
	{
		UGameplayStatics::PopSoundMixModifier(this, RoutingProfile->SettingsMix.Get());
	}
	Super::Deinitialize();
}

void UTricityAudioManagerSubsystem::PlayFootstepAtLocation(FVector WorldLoc, ETricityAudioSurface Surface, float SpeedNorm01, bool bWetGround)
{
	if (IsRunningDedicatedServer()) return;
	int32& LastIdx = LastFootstepVariantIdx.FindOrAdd(Surface, -1);
	LastIdx = (LastIdx + 1) % 4; // Non-repeating 4-variation cycle per surface
}

void UTricityAudioManagerSubsystem::SetActiveAmbientZone(ETricityAmbientZone Zone, bool bIsInterior)
{
	CurrentZone = Zone;
	bInteriorAcoustics = bIsInterior;
}

void UTricityAudioManagerSubsystem::UpdateVehicleAudioTelemetry(float EngineRpm, float SpeedKmh, float WheelSlip01, bool bCabinInteriorView)
{
	// Drives MetaSound parameter interface when audio assets are mounted in-engine
}

void UTricityAudioManagerSubsystem::SetSubmixVolume(FName ChannelName, float Volume01)
{
	ChannelVolumes.Add(ChannelName, FMath::Clamp(Volume01, 0.0f, 1.0f));
}

void UTricityAudioManagerSubsystem::SetRoutingProfile(UTricityAudioRoutingProfile* NewProfile)
{
	RoutingProfile = NewProfile;
	ApplyAudioSettings();
}

float& UTricityAudioManagerSubsystem::GetChannelValue(ETricityAudioChannel Channel)
{
	switch (Channel)
	{
	case ETricityAudioChannel::Music: return Settings.Music;
	case ETricityAudioChannel::SFX: return Settings.SFX;
	case ETricityAudioChannel::Voice: return Settings.Voice;
	case ETricityAudioChannel::Ambience: return Settings.Ambience;
	case ETricityAudioChannel::Vehicle: return Settings.Vehicle;
	case ETricityAudioChannel::UI: return Settings.UI;
	case ETricityAudioChannel::Master:
	default: return Settings.Master;
	}
}

void UTricityAudioManagerSubsystem::SetChannelVolume(ETricityAudioChannel Channel, float Volume01, bool bSave)
{
	GetChannelValue(Channel) = FMath::Clamp(Volume01, 0.0f, 1.0f);
	ApplyAudioSettings();
	if (bSave) SaveAudioSettings();
}

void UTricityAudioManagerSubsystem::SetMuted(bool bNewMuted, bool bSave)
{
	Settings.bMuted = bNewMuted;
	ApplyAudioSettings();
	if (bSave) SaveAudioSettings();
}

void UTricityAudioManagerSubsystem::ResetAudioSettings(bool bSave)
{
	Settings = FTricityAudioSettings();
	ApplyAudioSettings();
	if (bSave) SaveAudioSettings();
}

void UTricityAudioManagerSubsystem::ApplyAudioSettings()
{
	if (!RoutingProfile) return;
	USoundMix* Mix = RoutingProfile->SettingsMix.LoadSynchronous();
	if (!Mix) return;
	UGameplayStatics::PushSoundMixModifier(this, Mix);
	for (const TPair<ETricityAudioChannel, TSoftObjectPtr<USoundClass>>& Pair : RoutingProfile->ChannelClasses)
	{
		if (USoundClass* SoundClass = Pair.Value.LoadSynchronous())
		{
			float Volume = GetChannelValue(Pair.Key);
			if (Settings.bMuted || (Pair.Key != ETricityAudioChannel::Master && Settings.Master <= 0.0f)) Volume = 0.0f;
			if (Pair.Key != ETricityAudioChannel::Master) Volume *= Settings.Master;
			UGameplayStatics::SetSoundMixClassOverride(this, Mix, SoundClass, Volume, 1.0f, 0.05f, true);
		}
	}
}

void UTricityAudioManagerSubsystem::LoadAudioSettings()
{
	if (!GConfig) return;
	GConfig->GetBool(AudioSection, TEXT("Muted"), Settings.bMuted, GGameUserSettingsIni);
	GConfig->GetFloat(AudioSection, TEXT("Master"), Settings.Master, GGameUserSettingsIni);
	GConfig->GetFloat(AudioSection, TEXT("Music"), Settings.Music, GGameUserSettingsIni);
	GConfig->GetFloat(AudioSection, TEXT("SFX"), Settings.SFX, GGameUserSettingsIni);
	GConfig->GetFloat(AudioSection, TEXT("Voice"), Settings.Voice, GGameUserSettingsIni);
	GConfig->GetFloat(AudioSection, TEXT("Ambience"), Settings.Ambience, GGameUserSettingsIni);
	GConfig->GetFloat(AudioSection, TEXT("Vehicle"), Settings.Vehicle, GGameUserSettingsIni);
	GConfig->GetFloat(AudioSection, TEXT("UI"), Settings.UI, GGameUserSettingsIni);
}

void UTricityAudioManagerSubsystem::SaveAudioSettings() const
{
	if (!GConfig) return;
	GConfig->SetBool(AudioSection, TEXT("Muted"), Settings.bMuted, GGameUserSettingsIni);
	GConfig->SetFloat(AudioSection, TEXT("Master"), Settings.Master, GGameUserSettingsIni);
	GConfig->SetFloat(AudioSection, TEXT("Music"), Settings.Music, GGameUserSettingsIni);
	GConfig->SetFloat(AudioSection, TEXT("SFX"), Settings.SFX, GGameUserSettingsIni);
	GConfig->SetFloat(AudioSection, TEXT("Voice"), Settings.Voice, GGameUserSettingsIni);
	GConfig->SetFloat(AudioSection, TEXT("Ambience"), Settings.Ambience, GGameUserSettingsIni);
	GConfig->SetFloat(AudioSection, TEXT("Vehicle"), Settings.Vehicle, GGameUserSettingsIni);
	GConfig->SetFloat(AudioSection, TEXT("UI"), Settings.UI, GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}

void UTricityAudioManagerSubsystem::SetAudioCatalog(UTricityAudioCatalog* NewCatalog)
{
	ActiveCatalog = NewCatalog;
}

void UTricityAudioManagerSubsystem::PlayEventAtLocation(ETricityAudioEvent Event, FVector WorldLoc, FRotator WorldRot)
{
	if (IsRunningDedicatedServer() || Settings.bMuted || !ActiveCatalog)
	{
		return;
	}
	FTricityAudioEntry Entry;
	if (!ActiveCatalog->FindEntry(Event, Entry))
	{
		return;
	}
	if (USoundBase* Sound = Entry.Sound.LoadSynchronous())
	{
		UGameplayStatics::PlaySoundAtLocation(this, Sound, WorldLoc, WorldRot, Entry.Volume * Settings.Master, Entry.Pitch);
	}
}

UAudioComponent* UTricityAudioManagerSubsystem::StartPersistentEvent(FName HandleName, ETricityAudioEvent Event, USceneComponent* AttachTo, FName SocketName, float FadeInDuration)
{
	if (IsRunningDedicatedServer() || !ActiveCatalog || !AttachTo)
	{
		return nullptr;
	}
	StopPersistentEvent(HandleName, 0.0f);

	FTricityAudioEntry Entry;
	if (!ActiveCatalog->FindEntry(Event, Entry))
	{
		return nullptr;
	}
	USoundBase* Sound = Entry.Sound.LoadSynchronous();
	if (!Sound)
	{
		return nullptr;
	}
	UAudioComponent* Comp = UGameplayStatics::SpawnSoundAttached(
		Sound,
		AttachTo,
		SocketName,
		FVector::ZeroVector,
		FRotator::ZeroRotator,
		EAttachLocation::KeepRelativeOffset,
		true,
		Entry.Volume * Settings.Master,
		Entry.Pitch,
		0.0f,
		nullptr,
		nullptr,
		false);
	if (Comp)
	{
		if (FadeInDuration > 0.0f)
		{
			Comp->FadeIn(FadeInDuration, Entry.Volume * Settings.Master);
		}
		PersistentHandles.Add(HandleName, Comp);
	}
	return Comp;
}

void UTricityAudioManagerSubsystem::StopPersistentEvent(FName HandleName, float FadeOutDuration)
{
	TObjectPtr<UAudioComponent> Existing;
	if (PersistentHandles.RemoveAndCopyValue(HandleName, Existing) && Existing)
	{
		if (FadeOutDuration > 0.0f)
		{
			Existing->FadeOut(FadeOutDuration, 0.0f);
		}
		else
		{
			Existing->Stop();
		}
	}
}
