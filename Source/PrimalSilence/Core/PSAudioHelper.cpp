#include "Core/PSAudioHelper.h"

#include "Components/AudioComponent.h"
#include "Components/SceneComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundWave.h"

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
	static int32 LastWalkIndex = INDEX_NONE;
	static int32 LastRunIndex = INDEX_NONE;

	const TCHAR* Path = bIsRunning
		? PickNonRepeatingPath(PSAudioPaths::Raptor_Running, UE_ARRAY_COUNT(PSAudioPaths::Raptor_Running), LastRunIndex)
		: PickNonRepeatingPath(PSAudioPaths::Raptor_Footsteps, UE_ARRAY_COUNT(PSAudioPaths::Raptor_Footsteps), LastWalkIndex);

	const float Pitch = bIsRunning
		? FMath::FRandRange(0.94f, 1.07f)
		: FMath::FRandRange(0.92f, 1.05f);

	PlaySpatialSound(WorldContext, Path, Location, VolumeMultiplier, Pitch);
}

void UPSAudioHelper::PlayRandomRaptorAmbientVocal(
	UObject* WorldContext,
	const FVector& Location,
	float VolumeMultiplier)
{
	static int32 LastAmbientIndex = INDEX_NONE;
	const TCHAR* Path = PickNonRepeatingPath(
		PSAudioPaths::Raptor_AmbientVocals,
		UE_ARRAY_COUNT(PSAudioPaths::Raptor_AmbientVocals),
		LastAmbientIndex);

	const float Pitch = FMath::FRandRange(0.95f, 1.05f);
	PlaySpatialSound(WorldContext, Path, Location, VolumeMultiplier, Pitch);
}

void UPSAudioHelper::PlayRandomRaptorChaseVocal(
	UObject* WorldContext,
	const FVector& Location,
	float VolumeMultiplier)
{
	static int32 LastChaseIndex = INDEX_NONE;
	const TCHAR* Path = PickNonRepeatingPath(
		PSAudioPaths::Raptor_ChaseVocals,
		UE_ARRAY_COUNT(PSAudioPaths::Raptor_ChaseVocals),
		LastChaseIndex);

	const float Pitch = FMath::FRandRange(0.96f, 1.04f);
	PlaySpatialSound(WorldContext, Path, Location, VolumeMultiplier, Pitch);
}

void UPSAudioHelper::PlayRandomPlayerWalk(
	UObject* WorldContext,
	const FVector& Location,
	float VolumeMultiplier,
	float PitchMultiplier)
{
	static int32 LastWalkIndex = INDEX_NONE;
	const TCHAR* Path = PickNonRepeatingPath(
		PSAudioPaths::Player_WalkLab,
		UE_ARRAY_COUNT(PSAudioPaths::Player_WalkLab),
		LastWalkIndex);

	PlaySpatialSound(WorldContext, Path, Location, VolumeMultiplier, PitchMultiplier);
}

void UPSAudioHelper::PlayRandomPlayerRun(
	UObject* WorldContext,
	const FVector& Location,
	float VolumeMultiplier,
	float PitchMultiplier)
{
	static int32 LastRunIndex = INDEX_NONE;
	const TCHAR* Path = PickNonRepeatingPath(
		PSAudioPaths::Player_RunLab,
		UE_ARRAY_COUNT(PSAudioPaths::Player_RunLab),
		LastRunIndex);

	PlaySpatialSound(WorldContext, Path, Location, VolumeMultiplier, PitchMultiplier);
}

void UPSAudioHelper::PlayRandomPlayerWaterStep(
	UObject* WorldContext,
	const FVector& Location,
	bool bIsRunning,
	float VolumeMultiplier,
	float PitchMultiplier)
{
	static int32 LastWaterWalkIndex = INDEX_NONE;
	static int32 LastWaterRunIndex = INDEX_NONE;

	const TCHAR* Path = bIsRunning
		? PickNonRepeatingPath(PSAudioPaths::Player_WaterRun, UE_ARRAY_COUNT(PSAudioPaths::Player_WaterRun), LastWaterRunIndex)
		: PickNonRepeatingPath(PSAudioPaths::Player_WaterWalk, UE_ARRAY_COUNT(PSAudioPaths::Player_WaterWalk), LastWaterWalkIndex);

	PlaySpatialSound(WorldContext, Path, Location, VolumeMultiplier, PitchMultiplier);
}

void UPSAudioHelper::PlayRandomPlayerMetalCrawl(
	UObject* WorldContext,
	const FVector& Location,
	float VolumeMultiplier,
	float PitchMultiplier)
{
	static int32 LastMetalIndex = INDEX_NONE;
	const TCHAR* Path = PickNonRepeatingPath(
		PSAudioPaths::Player_MetalCrawl,
		UE_ARRAY_COUNT(PSAudioPaths::Player_MetalCrawl),
		LastMetalIndex);

	PlaySpatialSound(WorldContext, Path, Location, VolumeMultiplier, PitchMultiplier);
}
