#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "PSAudioHelper.generated.h"

class UAudioComponent;
class USceneComponent;
class USoundAttenuation;
class USoundWave;

namespace PSAudioPaths
{
	inline constexpr const TCHAR* SFX_Footstep_Walk = TEXT("/Game/Audio/SFX_Footstep_Walk.SFX_Footstep_Walk");
	inline constexpr const TCHAR* SFX_Footstep_Sprint = TEXT("/Game/Audio/SFX_Footstep_Sprint.SFX_Footstep_Sprint");
	inline constexpr const TCHAR* SFX_Footstep_Crouch = TEXT("/Game/Audio/SFX_Footstep_Crouch.SFX_Footstep_Crouch");
	inline constexpr const TCHAR* SFX_Flare_Strike = TEXT("/Game/Audio/SFX_Flare_Strike.SFX_Flare_Strike");
	inline constexpr const TCHAR* SFX_Flare_BurnLoop = TEXT("/Game/Audio/SFX_Flare_BurnLoop.SFX_Flare_BurnLoop");
	inline constexpr const TCHAR* SFX_Tracker_Beep = TEXT("/Game/Audio/SFX_Tracker_Beep.SFX_Tracker_Beep");
	inline constexpr const TCHAR* SFX_Heartbeat_Loop = TEXT("/Game/Audio/SFX_Heartbeat_Loop.SFX_Heartbeat_Loop");
	inline constexpr const TCHAR* SFX_Shutter_CreakSlow = TEXT("/Game/Audio/SFX_Shutter_CreakSlow.SFX_Shutter_CreakSlow");
	inline constexpr const TCHAR* SFX_Shutter_ScreechLoud = TEXT("/Game/Audio/SFX_Shutter_ScreechLoud.SFX_Shutter_ScreechLoud");
	inline constexpr const TCHAR* SFX_SlamDoor_Bang = TEXT("/Game/Audio/SFX_SlamDoor_Bang.SFX_SlamDoor_Bang");
	inline constexpr const TCHAR* SFX_Glass_Shatter = TEXT("/Game/Audio/SFX_Glass_Shatter.SFX_Glass_Shatter");
	inline constexpr const TCHAR* SFX_Breaker_ClunkHum = TEXT("/Game/Audio/SFX_Breaker_ClunkHum.SFX_Breaker_ClunkHum");
	inline constexpr const TCHAR* SFX_Extraction_Grind15s = TEXT("/Game/Audio/SFX_Extraction_Grind15s.SFX_Extraction_Grind15s");
	inline constexpr const TCHAR* SFX_Extraction_Open = TEXT("/Game/Audio/SFX_Extraction_Open.SFX_Extraction_Open");
	inline constexpr const TCHAR* SFX_Raptor_Step = TEXT("/Game/Audio/SFX_Raptor_Step.SFX_Raptor_Step");
	inline constexpr const TCHAR* SFX_Raptor_BreathSniff = TEXT("/Game/Audio/SFX_Raptor_BreathSniff.SFX_Raptor_BreathSniff");
	inline constexpr const TCHAR* SFX_Raptor_LockOnHiss = TEXT("/Game/Audio/SFX_Raptor_LockOnHiss.SFX_Raptor_LockOnHiss");
	inline constexpr const TCHAR* SFX_Raptor_ChaseShriek = TEXT("/Game/Audio/SFX_Raptor_ChaseShriek.SFX_Raptor_ChaseShriek");
	inline constexpr const TCHAR* SFX_Raptor_FlinchRecoil = TEXT("/Game/Audio/SFX_Raptor_FlinchRecoil.SFX_Raptor_FlinchRecoil");
	inline constexpr const TCHAR* SFX_Raptor_DoorRam = TEXT("/Game/Audio/SFX_Raptor_DoorRam.SFX_Raptor_DoorRam");
	inline constexpr const TCHAR* SFX_Raptor_CaptureJumpScare = TEXT("/Game/Audio/SFX_Raptor_CaptureJumpScare.SFX_Raptor_CaptureJumpScare");
	inline constexpr const TCHAR* SFX_Raptor_ClawStep_Walk = TEXT("/Game/Audio/SFX_Raptor_ClawStep_Walk.SFX_Raptor_ClawStep_Walk");
	inline constexpr const TCHAR* SFX_Raptor_ClawStep_Run = TEXT("/Game/Audio/SFX_Raptor_ClawStep_Run.SFX_Raptor_ClawStep_Run");
	inline constexpr const TCHAR* SFX_Raptor_Breath_Close = TEXT("/Game/Audio/SFX_Raptor_Breath_Close.SFX_Raptor_Breath_Close");
	inline constexpr const TCHAR* SFX_Raptor_AmbientHiss = TEXT("/Game/Audio/SFX_Raptor_AmbientHiss.SFX_Raptor_AmbientHiss");
	inline constexpr const TCHAR* SFX_Raptor_SearchSnarl = TEXT("/Game/Audio/SFX_Raptor_SearchSnarl.SFX_Raptor_SearchSnarl");
	inline constexpr const TCHAR* SFX_Raptor_CuriousClick = TEXT("/Game/Audio/SFX_Raptor_CuriousClick.SFX_Raptor_CuriousClick");
	inline constexpr const TCHAR* SFX_Raptor_ChaseRoar_A = TEXT("/Game/Audio/SFX_Raptor_ChaseRoar_A.SFX_Raptor_ChaseRoar_A");
	inline constexpr const TCHAR* SFX_Raptor_ChaseRoar_B = TEXT("/Game/Audio/SFX_Raptor_ChaseRoar_B.SFX_Raptor_ChaseRoar_B");
	inline constexpr const TCHAR* AMB_Lab_HumDrone = TEXT("/Game/Audio/AMB_Lab_HumDrone.AMB_Lab_HumDrone");
	inline constexpr const TCHAR* AMB_Distant_Drip = TEXT("/Game/Audio/AMB_Distant_Drip.AMB_Distant_Drip");
	inline constexpr const TCHAR* SA_Spatial3D = TEXT("/Game/Audio/SA_PS_Spatial3D.SA_PS_Spatial3D");
}

UCLASS()
class PRIMALSILENCE_API UPSAudioHelper : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	static USoundWave* LoadSound(const TCHAR* AssetPath);

	static USoundAttenuation* GetSpatialAttenuation();

	static void PlaySpatialSound(
		UObject* WorldContext,
		const TCHAR* AssetPath,
		const FVector& Location,
		float VolumeMultiplier = 1.0f,
		float PitchMultiplier = 1.0f);

	static void PlaySound2D(
		UObject* WorldContext,
		const TCHAR* AssetPath,
		float VolumeMultiplier = 1.0f,
		float PitchMultiplier = 1.0f);

	static UAudioComponent* SpawnAttachedLoop(
		USceneComponent* AttachTo,
		const TCHAR* AssetPath,
		bool bSpatialized = true,
		float VolumeMultiplier = 1.0f);
};
