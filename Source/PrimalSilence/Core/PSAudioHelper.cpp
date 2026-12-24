#include "Core/PSAudioHelper.h"

#include "Components/AudioComponent.h"
#include "Components/SceneComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundWave.h"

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
