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

	// Real User-Recorded Audio: Raptor (/Game/Audio/Raptor/)
	inline constexpr const TCHAR* Raptor_Rumble = TEXT("/Game/Audio/Raptor/Raptor_Rumble.Raptor_Rumble");
	inline constexpr const TCHAR* Raptor_Rumble_Loop = TEXT("/Game/Audio/Raptor/Raptor_Rumble_Loop.Raptor_Rumble_Loop");
	inline constexpr const TCHAR* Raptor_Soft_Growl = TEXT("/Game/Audio/Raptor/Raptor_Soft_Growl.Raptor_Soft_Growl");
	inline constexpr const TCHAR* Raptor_Growl = TEXT("/Game/Audio/Raptor/Raptor_Growl.Raptor_Growl");
	inline constexpr const TCHAR* Raptor_Groan = TEXT("/Game/Audio/Raptor/Raptor_Groan.Raptor_Groan");
	inline constexpr const TCHAR* Raptor_Squeal = TEXT("/Game/Audio/Raptor/Raptor_Squeal.Raptor_Squeal");
	inline constexpr const TCHAR* Raptor_Scream = TEXT("/Game/Audio/Raptor/Raptor_Scream.Raptor_Scream");
	inline constexpr const TCHAR* Raptor_Call = TEXT("/Game/Audio/Raptor/Raptor_Call.Raptor_Call");
	inline constexpr const TCHAR* Raptor_Screech = TEXT("/Game/Audio/Raptor/Raptor_Screech.Raptor_Screech");
	inline constexpr const TCHAR* Raptor_Hiss = TEXT("/Game/Audio/Raptor/Raptor_Hiss.Raptor_Hiss");

	inline constexpr const TCHAR* Raptor_Footsteps[] = {
		TEXT("/Game/Audio/Raptor/Raptor_Footstep_01.Raptor_Footstep_01"),
		TEXT("/Game/Audio/Raptor/Raptor_Footstep_02.Raptor_Footstep_02"),
		TEXT("/Game/Audio/Raptor/Raptor_Footstep_03.Raptor_Footstep_03"),
	};

	inline constexpr const TCHAR* Raptor_Running[] = {
		TEXT("/Game/Audio/Raptor/Raptor_Running_01.Raptor_Running_01"),
		TEXT("/Game/Audio/Raptor/Raptor_Running_02.Raptor_Running_02"),
		TEXT("/Game/Audio/Raptor/Raptor_Running_03.Raptor_Running_03"),
	};

	inline constexpr const TCHAR* Raptor_PatrolVocals[] = {
		Raptor_Rumble,
		Raptor_Soft_Growl,
		Raptor_Call,
	};

	inline constexpr const TCHAR* Raptor_ChaseVocals[] = {
		Raptor_Screech,
	};

	inline constexpr const TCHAR* Raptor_RoarVocals[] = {
		Raptor_Scream,
		Raptor_Call,
	};

	inline constexpr const TCHAR* Raptor_SearchVocals[] = {
		Raptor_Soft_Growl,
		Raptor_Growl,
	};

	// Real User-Recorded Audio: Player (/Game/Audio/Player/)
	inline constexpr const TCHAR* Player_WalkConcrete[] = {
		TEXT("/Game/Audio/Player/Player_Footstep_Concrete.Player_Footstep_Concrete"),
	};

	inline constexpr const TCHAR* Player_WalkAsphalt[] = {
		TEXT("/Game/Audio/Player/Player_Footstep_Asphalt.Player_Footstep_Asphalt"),
	};

	inline constexpr const TCHAR* Player_WalkHall[] = {
		TEXT("/Game/Audio/Player/Player_Footstep_Hall_01.Player_Footstep_Hall_01"),
		TEXT("/Game/Audio/Player/Player_Footstep_Hall_02.Player_Footstep_Hall_02"),
		TEXT("/Game/Audio/Player/Player_Footstep_Hall_03.Player_Footstep_Hall_03"),
	};

	inline constexpr const TCHAR* Player_WalkGlass[] = {
		TEXT("/Game/Audio/Player/Player_Footstep_Glass_01.Player_Footstep_Glass_01"),
		TEXT("/Game/Audio/Player/Player_Footstep_Glass_02.Player_Footstep_Glass_02"),
		TEXT("/Game/Audio/Player/Player_Footstep_Glass_03.Player_Footstep_Glass_03"),
	};

	inline constexpr const TCHAR* Player_WalkWater[] = {
		TEXT("/Game/Audio/Player/Player_Footstep_Water_01.Player_Footstep_Water_01"),
		TEXT("/Game/Audio/Player/Player_Footstep_Water_02.Player_Footstep_Water_02"),
		TEXT("/Game/Audio/Player/Player_Footstep_Water_03.Player_Footstep_Water_03"),
	};

	inline constexpr const TCHAR* Player_MetalVent[] = {
		TEXT("/Game/Audio/Player/Player_Running_Crawling_Metal_01.Player_Running_Crawling_Metal_01"),
		TEXT("/Game/Audio/Player/Player_Running_Crawling_Metal_02.Player_Running_Crawling_Metal_02"),
		TEXT("/Game/Audio/Player/Player_Running_Crawling_Metal_03.Player_Running_Crawling_Metal_03"),
	};

	inline constexpr const TCHAR* Player_RunConcrete[] = {
		TEXT("/Game/Audio/Player/Player_Running_Concrete_01.Player_Running_Concrete_01"),
		TEXT("/Game/Audio/Player/Player_Running_Concrete_02.Player_Running_Concrete_02"),
		TEXT("/Game/Audio/Player/Player_Running_Concrete_03.Player_Running_Concrete_03"),
	};

	inline constexpr const TCHAR* Player_RunAsphalt[] = {
		TEXT("/Game/Audio/Player/Player_Running_Asphalt_01.Player_Running_Asphalt_01"),
		TEXT("/Game/Audio/Player/Player_Running_Asphalt_02.Player_Running_Asphalt_02"),
		TEXT("/Game/Audio/Player/Player_Running_Asphalt_03.Player_Running_Asphalt_03"),
	};

	inline constexpr const TCHAR* Player_RunWater[] = {
		TEXT("/Game/Audio/Player/Player_Running_Water_01.Player_Running_Water_01"),
		TEXT("/Game/Audio/Player/Player_Running_Water_02.Player_Running_Water_02"),
		TEXT("/Game/Audio/Player/Player_Running_Water_03.Player_Running_Water_03"),
	};

	// Player Flare Drop, Roll & Surface Tap Audio (/Game/Audio/Player/)
	inline constexpr const TCHAR* Player_Flare_Drop = TEXT("/Game/Audio/Player/Player_Flare_Drop.Player_Flare_Drop");
	inline constexpr const TCHAR* Player_Flare_Roll = TEXT("/Game/Audio/Player/Player_Flare_Roll.Player_Flare_Roll");
	inline constexpr const TCHAR* Player_Flare_Tap_Metal = TEXT("/Game/Audio/Player/Player_Flare_Tap_Metal.Player_Flare_Tap_Metal");
	inline constexpr const TCHAR* Player_Flare_Tap_Ground = TEXT("/Game/Audio/Player/Player_Flare_Tap_Ground.Player_Flare_Tap_Ground");
	inline constexpr const TCHAR* Player_Flare_Tap_Object = TEXT("/Game/Audio/Player/Player_Flare_Tap_Object.Player_Flare_Tap_Object");

	// Real User-Recorded Audio: Lab Doors, Card Reader & Glass (/Game/Audio/SFX/Lab/)
	inline constexpr const TCHAR* Lab_Access_Granted = TEXT("/Game/Audio/SFX/Lab/Lab_Access_Granted.Lab_Access_Granted");
	inline constexpr const TCHAR* Lab_Error = TEXT("/Game/Audio/SFX/Lab/Lab_Error.Lab_Error");
	inline constexpr const TCHAR* Lab_Heavy_Metal_Door = TEXT("/Game/Audio/SFX/Lab/Lab_Heavy_Metal_Door.Lab_Heavy_Metal_Door");
	inline constexpr const TCHAR* Lab_Glass_Door = TEXT("/Game/Audio/SFX/Lab/Lab_Glass_Door.Lab_Glass_Door");
	inline constexpr const TCHAR* Lab_Metal_Door = TEXT("/Game/Audio/SFX/Lab/Lab_Metal_Door.Lab_Metal_Door");
	inline constexpr const TCHAR* Lab_Shutter_LatchStart = TEXT("/Game/Audio/SFX/Lab/Lab_Shutter_LatchStart.Lab_Shutter_LatchStart");
	inline constexpr const TCHAR* Lab_Shutter_PullUp_Loop = TEXT("/Game/Audio/SFX/Lab/Lab_Shutter_PullUp_Loop.Lab_Shutter_PullUp_Loop");
	inline constexpr const TCHAR* Lab_Shutter_PullDown_Loop = TEXT("/Game/Audio/SFX/Lab/Lab_Shutter_PullDown_Loop.Lab_Shutter_PullDown_Loop");
	inline constexpr const TCHAR* Lab_Plastic_Wood_Door = TEXT("/Game/Audio/SFX/Lab/Lab_Plastic_Wood_Door.Lab_Plastic_Wood_Door");
	inline constexpr const TCHAR* Lab_Glass_Breaking = TEXT("/Game/Audio/SFX/Lab/Lab_Glass_Breaking.Lab_Glass_Breaking");
	inline constexpr const TCHAR* Lab_Glass_Shattered = TEXT("/Game/Audio/SFX/Lab/Lab_Glass_Shattered.Lab_Glass_Shattered");

	inline constexpr const TCHAR* Lab_GlassBreakSounds[] = {
		Lab_Glass_Breaking,
		Lab_Glass_Shattered,
	};
}

UCLASS()
class PRIMALSILENCE_API UPSAudioHelper : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	static USoundWave* LoadSound(const TCHAR* AssetPath);

	static USoundAttenuation* GetSpatialAttenuation();

	/** Dedicated 3D distance-attenuated spatial attenuation for Raptor footsteps, vocals & impacts (Inner 350 cm, Falloff 4200 cm, -42 dB). */
	static USoundAttenuation* GetRaptorSpatialAttenuation();

	static void PlaySpatialSound(
		UObject* WorldContext,
		const TCHAR* AssetPath,
		const FVector& Location,
		float VolumeMultiplier = 1.0f,
		float PitchMultiplier = 1.0f);

	static void PlayRaptorSpatialSound(
		UObject* WorldContext,
		const TCHAR* AssetPath,
		const FVector& Location,
		float VolumeMultiplier = 1.55f,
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

	// -------------------------------------------------------------------------
	// Randomized Raptor Audio Helpers (Precision Normalized & Onset-Cropped)
	// -------------------------------------------------------------------------
	static const TCHAR* GetRaptorRumbleLoopPath();

	static void PlayRandomRaptorFootstep(
		UObject* WorldContext,
		const FVector& Location,
		bool bIsRunning,
		float VolumeMultiplier = -1.0f);

	static void PlayRandomRaptorPatrolVocal(
		UObject* WorldContext,
		const FVector& Location,
		float VolumeMultiplier = 1.55f);

	static void PlayRandomRaptorChaseVocal(
		UObject* WorldContext,
		const FVector& Location,
		float VolumeMultiplier = 1.85f);

	/** Plays ONLY /Game/Audio/Raptor/Raptor_Screech when spotting the player and starting Chase. */
	static void PlayRaptorScreech(
		UObject* WorldContext,
		const FVector& Location,
		float VolumeMultiplier = 1.95f);

	/** Plays a 50/50 random roar between Raptor_Scream and Raptor_Call (ambient/intimidate/post-search roar). */
	static void PlayRaptorRoarRandom(
		UObject* WorldContext,
		const FVector& Location,
		float VolumeMultiplier = 1.85f);

	static void PlayRaptorSpotVocal(
		UObject* WorldContext,
		const FVector& Location,
		float DistToPlayerCm,
		float VolumeMultiplier = 1.85f);

	static void PlayRandomRaptorSearchVocal(
		UObject* WorldContext,
		const FVector& Location,
		float VolumeMultiplier = 1.55f);

	static void PlayRaptorAttackHiss(
		UObject* WorldContext,
		const FVector& Location,
		float VolumeMultiplier = 1.85f);

	static int32 GetRaptorAudioCueCount();

	static void PlayRaptorAudioCueByIndex(
		UObject* WorldContext,
		const FVector& Location,
		int32 CueIndex,
		FString& OutCueName);

	// Legacy compatibility wrapper -> forwards to PlayRandomRaptorPatrolVocal
	static void PlayRandomRaptorAmbientVocal(
		UObject* WorldContext,
		const FVector& Location,
		float VolumeMultiplier = 1.55f);

	// -------------------------------------------------------------------------
	// Exact Player Surface-Aware Footstep Helpers (Precision Normalized)
	// -------------------------------------------------------------------------
	static void PlayRandomPlayerWalkConcrete(
		UObject* WorldContext,
		const FVector& Location,
		float VolumeMultiplier = 1.0f,
		float PitchMultiplier = 1.0f);

	static void PlayRandomPlayerWalkHall(
		UObject* WorldContext,
		const FVector& Location,
		float VolumeMultiplier = 1.0f,
		float PitchMultiplier = 1.0f);

	static void PlayRandomPlayerWalkGlass(
		UObject* WorldContext,
		const FVector& Location,
		float VolumeMultiplier = 1.0f,
		float PitchMultiplier = 1.0f);

	static void PlayRandomPlayerWalkWater(
		UObject* WorldContext,
		const FVector& Location,
		float VolumeMultiplier = 1.0f,
		float PitchMultiplier = 1.0f);

	static void PlayRandomPlayerMetalVent(
		UObject* WorldContext,
		const FVector& Location,
		float VolumeMultiplier = 1.0f,
		float PitchMultiplier = 1.0f);

	static void PlayRandomPlayerRunConcrete(
		UObject* WorldContext,
		const FVector& Location,
		float VolumeMultiplier = 1.0f,
		float PitchMultiplier = 1.0f);

	static void PlayRandomPlayerRunAsphalt(
		UObject* WorldContext,
		const FVector& Location,
		float VolumeMultiplier = 1.0f,
		float PitchMultiplier = 1.0f);

	static void PlayRandomPlayerRunWater(
		UObject* WorldContext,
		const FVector& Location,
		float VolumeMultiplier = 1.0f,
		float PitchMultiplier = 1.0f);

	// -------------------------------------------------------------------------
	// Lab Doors & Glass Breakage Audio Helpers (/Game/Audio/SFX/Lab/)
	// -------------------------------------------------------------------------
	static void PlayGlassDoorAudio(
		UObject* WorldContext,
		const FVector& Location,
		float VolumeMultiplier = 0.75f,
		float PitchMultiplier = 1.0f);

	static void PlayMetalDoorAudio(
		UObject* WorldContext,
		const FVector& Location,
		float VolumeMultiplier = 0.95f,
		float PitchMultiplier = 1.0f);

	static void PlayShutterLatchAudio(
		UObject* WorldContext,
		const FVector& Location,
		float VolumeMultiplier = 0.65f,
		float PitchMultiplier = 1.0f);

	static void PlayLabDoorAudio(
		UObject* WorldContext,
		const FVector& Location,
		float VolumeMultiplier = 0.85f,
		float PitchMultiplier = 1.0f);

	static void PlayRandomGlassBreakSound(
		UObject* WorldContext,
		const FVector& Location,
		float VolumeMultiplier = 1.0f);

	static void PlaySurfaceTapClang(
		UObject* WorldContext,
		const FVector& Location,
		float VolumeMultiplier = 0.75f,
		float PitchMultiplier = 0.0f);

	// -------------------------------------------------------------------------
	// Player Flare Drop & Surface-Tap Audio Helpers (/Game/Audio/Player/)
	// -------------------------------------------------------------------------
	static void PlayFlareDropSound(
		UObject* WorldContext,
		const FVector& Location,
		float VolumeMultiplier = 0.85f,
		float PitchMultiplier = 1.0f);

	/** SurfaceType: 0 = Floor (flare-metal), 1 = Object/Prop (flare-ground), 2 = Wall (flare-object). Falls back to PlaySurfaceTapClang if asset missing. */
	static void PlayFlareTapSurfaceSound(
		UObject* WorldContext,
		const FVector& Location,
		uint8 SurfaceType,
		float VolumeMultiplier = 1.20f,
		float PitchMultiplier = 1.0f);

	// -------------------------------------------------------------------------
	// Lab Card Reader & Heavy Opening Door Audio Helpers (/Game/Audio/SFX/Lab/)
	// -------------------------------------------------------------------------
	static void PlayAccessGrantedAudio(
		UObject* WorldContext,
		const FVector& Location,
		float VolumeMultiplier = 1.10f,
		float PitchMultiplier = 1.0f);

	static void PlayAccessErrorAudio(
		UObject* WorldContext,
		const FVector& Location,
		float VolumeMultiplier = 1.05f,
		float PitchMultiplier = 1.0f);

	static void PlayHeavyMetalDoorAudio(
		UObject* WorldContext,
		const FVector& Location,
		float VolumeMultiplier = 1.20f,
		float PitchMultiplier = 1.0f);
};
