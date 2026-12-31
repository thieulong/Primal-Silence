#include "Core/PSAudioHelper.h"

#include "Components/AudioComponent.h"
#include "Components/SceneComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundWave.h"
#include "UObject/Package.h"

namespace
{
	const TCHAR* PickNonRepeatingPath(const TCHAR* const* Paths, int32 Count, int32& InOutLastIndex)
	{
		if (!Paths || Count <= 0)
		{
			return nullptr;
		}
		if (Count == 1)
		{
			InOutLastIndex = 0;
			return Paths[0];
		}

		int32 Index = FMath::RandRange(0, Count - 1);
		if (Index == InOutLastIndex)
		{
			Index = (Index + FMath::RandRange(1, Count - 1)) % Count;
		}
		InOutLastIndex = Index;
		return Paths[Index];
	}
}

USoundWave* UPSAudioHelper::LoadSound(const TCHAR* AssetPath)
{
	if (!AssetPath || AssetPath[0] == TEXT('\0'))
	{
		return nullptr;
	}

	if (USoundWave* Existing = FindObject<USoundWave>(nullptr, AssetPath))
	{
		return Existing;
	}

	return LoadObject<USoundWave>(nullptr, AssetPath, nullptr, LOAD_Quiet | LOAD_NoWarn);
}

USoundAttenuation* UPSAudioHelper::GetSpatialAttenuation()
{
	if (USoundAttenuation* Existing = FindObject<USoundAttenuation>(nullptr, PSAudioPaths::SA_Spatial3D))
	{
		return Existing;
	}

	return LoadObject<USoundAttenuation>(nullptr, PSAudioPaths::SA_Spatial3D, nullptr, LOAD_Quiet | LOAD_NoWarn);
}

USoundAttenuation* UPSAudioHelper::GetRaptorSpatialAttenuation()
{
	static TWeakObjectPtr<USoundAttenuation> CachedRaptorAttenuation;
	if (CachedRaptorAttenuation.IsValid())
	{
		return CachedRaptorAttenuation.Get();
	}

	if (USoundAttenuation* Existing = FindObject<USoundAttenuation>(GetTransientPackage(), TEXT("PS_RaptorSpatialAttenuation")))
	{
		CachedRaptorAttenuation = Existing;
		return Existing;
	}

	USoundAttenuation* Attenuation = NewObject<USoundAttenuation>(GetTransientPackage(), TEXT("PS_RaptorSpatialAttenuation"));
	if (Attenuation)
	{
		Attenuation->AddToRoot();
		FSoundAttenuationSettings& Settings = Attenuation->Attenuation;
		Settings.bAttenuate = true;
		Settings.bSpatialize = true;
		Settings.DistanceAlgorithm = EAttenuationDistanceModel::NaturalSound;
		Settings.AttenuationShape = EAttenuationShape::Sphere;
		Settings.AttenuationShapeExtents = FVector(700.f, 0.f, 0.f);
		Settings.FalloffDistance = 4800.f;
		Settings.dBAttenuationAtMax = -24.f;
		Settings.bEnableOcclusion = false;
		CachedRaptorAttenuation = Attenuation;
	}

	return Attenuation ? Attenuation : GetSpatialAttenuation();
}

void UPSAudioHelper::PlaySpatialSound(
	UObject* WorldContext,
	const TCHAR* AssetPath,
	const FVector& Location,
	float VolumeMultiplier,
	float PitchMultiplier)
{
	if (!WorldContext)
	{
		return;
	}

	USoundWave* Sound = LoadSound(AssetPath);
	if (!Sound)
	{
		return;
	}

	USoundAttenuation* Attenuation = GetSpatialAttenuation();
	UGameplayStatics::PlaySoundAtLocation(
		WorldContext,
		Sound,
		Location,
		FRotator::ZeroRotator,
		VolumeMultiplier,
		PitchMultiplier,
		0.0f,
		Attenuation);
}

void UPSAudioHelper::PlayRaptorSpatialSound(
	UObject* WorldContext,
	const TCHAR* AssetPath,
	const FVector& Location,
	float VolumeMultiplier,
	float PitchMultiplier)
{
	if (!WorldContext)
	{
		return;
	}

	USoundWave* Sound = LoadSound(AssetPath);
	if (!Sound)
	{
		return;
	}

	USoundAttenuation* Attenuation = GetRaptorSpatialAttenuation();
	UGameplayStatics::PlaySoundAtLocation(
		WorldContext,
		Sound,
		Location,
		FRotator::ZeroRotator,
		VolumeMultiplier,
		PitchMultiplier,
		0.0f,
		Attenuation);
}

void UPSAudioHelper::PlaySound2D(
	UObject* WorldContext,
	const TCHAR* AssetPath,
	float VolumeMultiplier,
	float PitchMultiplier)
{
	if (!WorldContext)
	{
		return;
	}

	USoundWave* Sound = LoadSound(AssetPath);
	if (!Sound)
	{
		return;
	}

	UGameplayStatics::PlaySound2D(
		WorldContext,
		Sound,
		VolumeMultiplier,
		PitchMultiplier);
}

UAudioComponent* UPSAudioHelper::SpawnAttachedLoop(
	USceneComponent* AttachTo,
	const TCHAR* AssetPath,
	bool bSpatialized,
	float VolumeMultiplier)
{
	if (!AttachTo)
	{
		return nullptr;
	}

	USoundWave* Sound = LoadSound(AssetPath);
	if (!Sound)
	{
		return nullptr;
	}

	USoundAttenuation* Attenuation = bSpatialized ? GetSpatialAttenuation() : nullptr;

	UAudioComponent* AudioComp = UGameplayStatics::SpawnSoundAttached(
		Sound,
		AttachTo,
		NAME_None,
		FVector::ZeroVector,
		FRotator::ZeroRotator,
		EAttachLocation::KeepRelativeOffset,
		true,
		VolumeMultiplier,
		1.0f,
		0.0f,
		Attenuation,
		nullptr,
		false);

	if (AudioComp)
	{
		AudioComp->bAllowSpatialization = bSpatialized;
		AudioComp->bOverrideAttenuation = false;
	}

	return AudioComp;
}

// -----------------------------------------------------------------------------
// Raptor Audio Helpers
// -----------------------------------------------------------------------------

const TCHAR* UPSAudioHelper::GetRaptorRumbleLoopPath()
{
	return PSAudioPaths::Raptor_Rumble_Loop;
}

void UPSAudioHelper::PlayRandomRaptorFootstep(
	UObject* WorldContext,
	const FVector& Location,
	bool bIsRunning,
	float VolumeMultiplier)
{
	static int32 LastStepIndex = INDEX_NONE;

	// Use onset-cropped Sounds/Raptor/footstep.mp3 slices (Raptor_Footstep_01..03) for BOTH walking and running,
	// +50% louder default volume, strictly 3D-spatialized via GetRaptorSpatialAttenuation()
	const TCHAR* Path = PickNonRepeatingPath(
		PSAudioPaths::Raptor_Footsteps,
		UE_ARRAY_COUNT(PSAudioPaths::Raptor_Footsteps),
		LastStepIndex);

	const float ResolvedVolume = (VolumeMultiplier > 0.0f)
		? VolumeMultiplier
		: (bIsRunning ? 4.0f : 2.8f);

	const float Pitch = bIsRunning
		? FMath::FRandRange(1.02f, 1.10f)
		: FMath::FRandRange(0.90f, 0.98f);

	PlayRaptorSpatialSound(WorldContext, Path, Location, ResolvedVolume, Pitch);
}

void UPSAudioHelper::PlayRandomRaptorPatrolVocal(
	UObject* WorldContext,
	const FVector& Location,
	float VolumeMultiplier)
{
	// Keep Raptor_Rumble rare (~20% chance, never twice in a row) and favor subtle Raptor_Soft_Growl (~80%)
	// while keeping Raptor_Call strictly gated to 2-legged bipedal Patrol roars/scans.
	static bool bLastWasRumble = false;
	const bool bPlayRumble = !bLastWasRumble && (FMath::FRand() < 0.20f);
	bLastWasRumble = bPlayRumble;

	const TCHAR* Path = bPlayRumble
		? PSAudioPaths::Raptor_Rumble
		: PSAudioPaths::Raptor_Soft_Growl;

	const float Pitch = FMath::FRandRange(0.93f, 1.06f);
	PlayRaptorSpatialSound(WorldContext, Path, Location, VolumeMultiplier, Pitch);
}

void UPSAudioHelper::PlayRandomRaptorChaseVocal(
	UObject* WorldContext,
	const FVector& Location,
	float VolumeMultiplier)
{
	PlayRaptorScreech(WorldContext, Location, VolumeMultiplier);
}

void UPSAudioHelper::PlayRaptorScreech(
	UObject* WorldContext,
	const FVector& Location,
	float VolumeMultiplier)
{
	const float Pitch = FMath::FRandRange(0.97f, 1.03f);
	PlayRaptorSpatialSound(WorldContext, PSAudioPaths::Raptor_Screech, Location, VolumeMultiplier, Pitch);
}

void UPSAudioHelper::PlayRaptorRoarRandom(
	UObject* WorldContext,
	const FVector& Location,
	float VolumeMultiplier)
{
	const bool bPickCall = FMath::RandBool();
	const TCHAR* Path = bPickCall ? PSAudioPaths::Raptor_Call : PSAudioPaths::Raptor_Scream;
	if (!LoadSound(Path))
	{
		Path = bPickCall ? PSAudioPaths::Raptor_Scream : PSAudioPaths::Raptor_Call;
	}

	const float Pitch = FMath::FRandRange(0.96f, 1.04f);
	PlayRaptorSpatialSound(WorldContext, Path, Location, VolumeMultiplier, Pitch);
}

void UPSAudioHelper::PlayRaptorSpotVocal(
	UObject* WorldContext,
	const FVector& Location,
	float DistToPlayerCm,
	float VolumeMultiplier)
{
	const TCHAR* Path = (DistToPlayerCm <= 1200.0f)
		? PSAudioPaths::Raptor_Growl
		: ((FMath::FRand() < 0.25f) ? PSAudioPaths::Raptor_Rumble : PSAudioPaths::Raptor_Soft_Growl);

	const float Pitch = FMath::FRandRange(0.96f, 1.04f);
	PlayRaptorSpatialSound(WorldContext, Path, Location, VolumeMultiplier, Pitch);
}

void UPSAudioHelper::PlayRandomRaptorSearchVocal(
	UObject* WorldContext,
	const FVector& Location,
	float VolumeMultiplier)
{
	static int32 LastSearchIndex = INDEX_NONE;
	const TCHAR* Path = PickNonRepeatingPath(
		PSAudioPaths::Raptor_SearchVocals,
		UE_ARRAY_COUNT(PSAudioPaths::Raptor_SearchVocals),
		LastSearchIndex);

	const float Pitch = FMath::FRandRange(0.95f, 1.05f);
	PlayRaptorSpatialSound(WorldContext, Path, Location, VolumeMultiplier, Pitch);
}

void UPSAudioHelper::PlayRaptorAttackHiss(
	UObject* WorldContext,
	const FVector& Location,
	float VolumeMultiplier)
{
	const float Pitch = FMath::FRandRange(0.97f, 1.04f);
	PlayRaptorSpatialSound(WorldContext, PSAudioPaths::Raptor_Hiss, Location, VolumeMultiplier, Pitch);
}

int32 UPSAudioHelper::GetRaptorAudioCueCount()
{
	return 11;
}

void UPSAudioHelper::PlayRaptorAudioCueByIndex(
	UObject* WorldContext,
	const FVector& Location,
	int32 CueIndex,
	FString& OutCueName)
{
	const int32 Count = GetRaptorAudioCueCount();
	const int32 NormalizedIndex = ((CueIndex % Count) + Count) % Count;

	switch (NormalizedIndex)
	{
	case 0:
		OutCueName = TEXT("Raptor Footstep (Walk)");
		PlayRandomRaptorFootstep(WorldContext, Location, false, 1.85f);
		break;
	case 1:
		OutCueName = TEXT("Raptor Footstep (Run 1.00-1.08x Pitch)");
		PlayRandomRaptorFootstep(WorldContext, Location, true, 2.95f);
		break;
	case 2:
		OutCueName = TEXT("Raptor Rumble (Patrol / Distant Spot)");
		PlayRaptorSpatialSound(WorldContext, PSAudioPaths::Raptor_Rumble, Location, 1.55f, 1.0f);
		break;
	case 3:
		OutCueName = TEXT("Raptor Soft Growl (Patrol / Search)");
		PlayRaptorSpatialSound(WorldContext, PSAudioPaths::Raptor_Soft_Growl, Location, 1.55f, 1.0f);
		break;
	case 4:
		OutCueName = TEXT("Raptor Growl (Close Spot / Search)");
		PlayRaptorSpatialSound(WorldContext, PSAudioPaths::Raptor_Growl, Location, 1.85f, 1.0f);
		break;
	case 5:
		OutCueName = TEXT("Raptor Groan");
		PlayRaptorSpatialSound(WorldContext, PSAudioPaths::Raptor_Groan, Location, 1.55f, 1.0f);
		break;
	case 6:
		OutCueName = TEXT("Raptor Squeal");
		PlayRaptorSpatialSound(WorldContext, PSAudioPaths::Raptor_Squeal, Location, 1.65f, 1.0f);
		break;
	case 7:
		OutCueName = TEXT("Raptor Scream (Roar)");
		PlayRaptorSpatialSound(WorldContext, PSAudioPaths::Raptor_Scream, Location, 1.85f, 1.0f);
		break;
	case 8:
		OutCueName = TEXT("Raptor Screech (Spot / Chase Start)");
		PlayRaptorScreech(WorldContext, Location, 1.95f);
		break;
	case 9:
		OutCueName = TEXT("Raptor Call (Roar)");
		PlayRaptorSpatialSound(WorldContext, LoadSound(PSAudioPaths::Raptor_Call) ? PSAudioPaths::Raptor_Call : PSAudioPaths::Raptor_Scream, Location, 1.85f, 1.0f);
		break;
	case 10:
	default:
		OutCueName = TEXT("Raptor Attack Hiss (Sneak Ambush)");
		PlayRaptorAttackHiss(WorldContext, Location, 1.85f);
		break;
	}
}

void UPSAudioHelper::PlayRandomRaptorAmbientVocal(
	UObject* WorldContext,
	const FVector& Location,
	float VolumeMultiplier)
{
	PlayRandomRaptorPatrolVocal(WorldContext, Location, VolumeMultiplier);
}

// -----------------------------------------------------------------------------
// Player Surface-Aware Footstep Helpers
// -----------------------------------------------------------------------------

void UPSAudioHelper::PlayRandomPlayerWalkConcrete(
	UObject* WorldContext,
	const FVector& Location,
	float VolumeMultiplier,
	float PitchMultiplier)
{
	static int32 LastIndex = INDEX_NONE;
	const TCHAR* Path = PickNonRepeatingPath(
		PSAudioPaths::Player_WalkConcrete,
		UE_ARRAY_COUNT(PSAudioPaths::Player_WalkConcrete),
		LastIndex);
	PlaySpatialSound(WorldContext, Path, Location, VolumeMultiplier, PitchMultiplier);
}

void UPSAudioHelper::PlayRandomPlayerWalkHall(
	UObject* WorldContext,
	const FVector& Location,
	float VolumeMultiplier,
	float PitchMultiplier)
{
	static int32 LastIndex = INDEX_NONE;
	const TCHAR* Path = PickNonRepeatingPath(
		PSAudioPaths::Player_WalkHall,
		UE_ARRAY_COUNT(PSAudioPaths::Player_WalkHall),
		LastIndex);
	PlaySpatialSound(WorldContext, Path, Location, VolumeMultiplier, PitchMultiplier);
}

void UPSAudioHelper::PlayRandomPlayerWalkGlass(
	UObject* WorldContext,
	const FVector& Location,
	float VolumeMultiplier,
	float PitchMultiplier)
{
	static int32 LastIndex = INDEX_NONE;
	const TCHAR* Path = PickNonRepeatingPath(
		PSAudioPaths::Player_WalkGlass,
		UE_ARRAY_COUNT(PSAudioPaths::Player_WalkGlass),
		LastIndex);
	PlaySpatialSound(WorldContext, Path, Location, VolumeMultiplier, PitchMultiplier);
}

void UPSAudioHelper::PlayRandomPlayerWalkWater(
	UObject* WorldContext,
	const FVector& Location,
	float VolumeMultiplier,
	float PitchMultiplier)
{
	static int32 LastIndex = INDEX_NONE;
	const TCHAR* Path = PickNonRepeatingPath(
		PSAudioPaths::Player_WalkWater,
		UE_ARRAY_COUNT(PSAudioPaths::Player_WalkWater),
		LastIndex);
	PlaySpatialSound(WorldContext, Path, Location, VolumeMultiplier, PitchMultiplier);
}

void UPSAudioHelper::PlayRandomPlayerMetalVent(
	UObject* WorldContext,
	const FVector& Location,
	float VolumeMultiplier,
	float PitchMultiplier)
{
	static int32 LastIndex = INDEX_NONE;
	const TCHAR* Path = PickNonRepeatingPath(
		PSAudioPaths::Player_MetalVent,
		UE_ARRAY_COUNT(PSAudioPaths::Player_MetalVent),
		LastIndex);
	PlaySpatialSound(WorldContext, Path, Location, VolumeMultiplier, PitchMultiplier);
}

void UPSAudioHelper::PlayRandomPlayerRunConcrete(
	UObject* WorldContext,
	const FVector& Location,
	float VolumeMultiplier,
	float PitchMultiplier)
{
	static int32 LastIndex = INDEX_NONE;
	const TCHAR* Path = PickNonRepeatingPath(
		PSAudioPaths::Player_RunConcrete,
		UE_ARRAY_COUNT(PSAudioPaths::Player_RunConcrete),
		LastIndex);
	PlaySpatialSound(WorldContext, Path, Location, VolumeMultiplier, PitchMultiplier);
}

void UPSAudioHelper::PlayRandomPlayerRunAsphalt(
	UObject* WorldContext,
	const FVector& Location,
	float VolumeMultiplier,
	float PitchMultiplier)
{
	static int32 LastIndex = INDEX_NONE;
	const TCHAR* Path = PickNonRepeatingPath(
		PSAudioPaths::Player_RunAsphalt,
		UE_ARRAY_COUNT(PSAudioPaths::Player_RunAsphalt),
		LastIndex);
	PlaySpatialSound(WorldContext, Path, Location, VolumeMultiplier, PitchMultiplier);
}

void UPSAudioHelper::PlayRandomPlayerRunWater(
	UObject* WorldContext,
	const FVector& Location,
	float VolumeMultiplier,
	float PitchMultiplier)
{
	static int32 LastIndex = INDEX_NONE;
	const TCHAR* Path = PickNonRepeatingPath(
		PSAudioPaths::Player_RunWater,
		UE_ARRAY_COUNT(PSAudioPaths::Player_RunWater),
		LastIndex);
	PlaySpatialSound(WorldContext, Path, Location, VolumeMultiplier, PitchMultiplier);
}

// -----------------------------------------------------------------------------
// Lab Doors & Glass Breakage Audio Helpers (/Game/Audio/SFX/Lab/)
// -----------------------------------------------------------------------------

void UPSAudioHelper::PlayGlassDoorAudio(
	UObject* WorldContext,
	const FVector& Location,
	float VolumeMultiplier,
	float PitchMultiplier)
{
	const TCHAR* Path = LoadSound(PSAudioPaths::Lab_Glass_Door)
		? PSAudioPaths::Lab_Glass_Door
		: PSAudioPaths::SFX_Shutter_CreakSlow;
	PlaySpatialSound(WorldContext, Path, Location, VolumeMultiplier, PitchMultiplier);
}

void UPSAudioHelper::PlayMetalDoorAudio(
	UObject* WorldContext,
	const FVector& Location,
	float VolumeMultiplier,
	float PitchMultiplier)
{
	const TCHAR* Path = LoadSound(PSAudioPaths::Lab_Metal_Door)
		? PSAudioPaths::Lab_Metal_Door
		: PSAudioPaths::SFX_SlamDoor_Bang;
	PlaySpatialSound(WorldContext, Path, Location, VolumeMultiplier, PitchMultiplier);
}

void UPSAudioHelper::PlayShutterLatchAudio(
	UObject* WorldContext,
	const FVector& Location,
	float VolumeMultiplier,
	float PitchMultiplier)
{
	const TCHAR* Path = LoadSound(PSAudioPaths::Lab_Shutter_LatchStart)
		? PSAudioPaths::Lab_Shutter_LatchStart
		: (LoadSound(PSAudioPaths::Lab_Metal_Door) ? PSAudioPaths::Lab_Metal_Door : PSAudioPaths::SFX_Shutter_CreakSlow);
	PlaySpatialSound(WorldContext, Path, Location, VolumeMultiplier, PitchMultiplier);
}

void UPSAudioHelper::PlayLabDoorAudio(
	UObject* WorldContext,
	const FVector& Location,
	float VolumeMultiplier,
	float PitchMultiplier)
{
	const TCHAR* Path = LoadSound(PSAudioPaths::Lab_Plastic_Wood_Door)
		? PSAudioPaths::Lab_Plastic_Wood_Door
		: PSAudioPaths::SFX_Shutter_CreakSlow;
	PlaySpatialSound(WorldContext, Path, Location, VolumeMultiplier, PitchMultiplier);
}

void UPSAudioHelper::PlayRandomGlassBreakSound(
	UObject* WorldContext,
	const FVector& Location,
	float VolumeMultiplier)
{
	static int32 LastIndex = INDEX_NONE;
	const TCHAR* Path = PickNonRepeatingPath(
		PSAudioPaths::Lab_GlassBreakSounds,
		UE_ARRAY_COUNT(PSAudioPaths::Lab_GlassBreakSounds),
		LastIndex);
	if (!LoadSound(Path))
	{
		Path = PSAudioPaths::SFX_Glass_Shatter;
	}
	const float Pitch = FMath::FRandRange(0.94f, 1.06f);
	PlaySpatialSound(WorldContext, Path, Location, VolumeMultiplier, Pitch);
}

void UPSAudioHelper::PlaySurfaceTapClang(
	UObject* WorldContext,
	const FVector& Location,
	float VolumeMultiplier,
	float PitchMultiplier)
{
	const TCHAR* Path = LoadSound(PSAudioPaths::Lab_Shutter_LatchStart)
		? PSAudioPaths::Lab_Shutter_LatchStart
		: (LoadSound(PSAudioPaths::Lab_Metal_Door) ? PSAudioPaths::Lab_Metal_Door : PSAudioPaths::SFX_SlamDoor_Bang);

	const float ClampedVolume = FMath::Clamp(VolumeMultiplier, 0.65f, 1.0f);
	const float CrispPitch = (PitchMultiplier > 0.0f) ? PitchMultiplier : FMath::FRandRange(1.22f, 1.34f);
	PlaySpatialSound(WorldContext, Path, Location, ClampedVolume, CrispPitch);
}

void UPSAudioHelper::PlayFlareDropSound(
	UObject* WorldContext,
	const FVector& Location,
	float VolumeMultiplier,
	float PitchMultiplier)
{
	if (!WorldContext)
	{
		return;
	}

	if (LoadSound(PSAudioPaths::Player_Flare_Drop))
	{
		PlaySpatialSound(WorldContext, PSAudioPaths::Player_Flare_Drop, Location, VolumeMultiplier, PitchMultiplier);
		return;
	}

	PlaySurfaceTapClang(WorldContext, Location, VolumeMultiplier, PitchMultiplier);
}

void UPSAudioHelper::PlayFlareTapSurfaceSound(
	UObject* WorldContext,
	const FVector& Location,
	uint8 SurfaceType,
	float VolumeMultiplier,
	float PitchMultiplier)
{
	if (!WorldContext)
	{
		return;
	}

	const TCHAR* Path = PSAudioPaths::Player_Flare_Tap_Object;
	switch (SurfaceType)
	{
	case 0:
		Path = PSAudioPaths::Player_Flare_Tap_Metal;
		break;
	case 1:
		Path = PSAudioPaths::Player_Flare_Tap_Ground;
		break;
	case 2:
	default:
		Path = PSAudioPaths::Player_Flare_Tap_Object;
		break;
	}

	if (LoadSound(Path))
	{
		PlaySpatialSound(WorldContext, Path, Location, VolumeMultiplier, PitchMultiplier);
		// Crisp 2D confirmation blend so the +30% loudness boost is unmistakably audible without attenuation clamping
		PlaySound2D(WorldContext, Path, VolumeMultiplier * 0.55f, PitchMultiplier);
		return;
	}

	PlaySurfaceTapClang(WorldContext, Location, VolumeMultiplier, PitchMultiplier);
}

void UPSAudioHelper::PlayAccessGrantedAudio(
	UObject* WorldContext,
	const FVector& Location,
	float VolumeMultiplier,
	float PitchMultiplier)
{
	const TCHAR* Path = LoadSound(PSAudioPaths::Lab_Access_Granted)
		? PSAudioPaths::Lab_Access_Granted
		: PSAudioPaths::SFX_Tracker_Beep;
	// Dual-layer spatial + crisp 2D confirmation blend so "Access Granted" is unmistakably ~80% louder
	// and never silently attenuated or capped below full clarity when swiping the Access Card!
	PlaySpatialSound(WorldContext, Path, Location, VolumeMultiplier, PitchMultiplier);
	PlaySound2D(WorldContext, Path, FMath::Max(1.60f, VolumeMultiplier * 0.90f), PitchMultiplier);
}

void UPSAudioHelper::PlayAccessErrorAudio(
	UObject* WorldContext,
	const FVector& Location,
	float VolumeMultiplier,
	float PitchMultiplier)
{
	const TCHAR* Path = LoadSound(PSAudioPaths::Lab_Error)
		? PSAudioPaths::Lab_Error
		: PSAudioPaths::SFX_Breaker_ClunkHum;
	PlaySpatialSound(WorldContext, Path, Location, VolumeMultiplier, PitchMultiplier);
}

void UPSAudioHelper::PlayHeavyMetalDoorAudio(
	UObject* WorldContext,
	const FVector& Location,
	float VolumeMultiplier,
	float PitchMultiplier)
{
	const TCHAR* Path = LoadSound(PSAudioPaths::Lab_Heavy_Metal_Door)
		? PSAudioPaths::Lab_Heavy_Metal_Door
		: PSAudioPaths::SFX_Extraction_Open;
	PlaySpatialSound(WorldContext, Path, Location, VolumeMultiplier, PitchMultiplier);
}
