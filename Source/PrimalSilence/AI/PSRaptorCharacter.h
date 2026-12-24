#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "Core/PSTypes.h"
#include "PSRaptorCharacter.generated.h"

class UAudioComponent;
class UStaticMeshComponent;
class USkeletalMeshComponent;
class UPoseableMeshComponent;
class USkeletalMesh;
class UPointLightComponent;
class UMaterialInstanceDynamic;
class USoundBase;
class APSRaptorAIController;

UCLASS()
class PRIMALSILENCE_API APSRaptorCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	APSRaptorCharacter();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;

	/** Triggers a 2.0s flare flinch/recoil pause if not on cooldown. */
	UFUNCTION(BlueprintCallable, Category = "Raptor|Combat")
	void TriggerFlareFlinch(FVector FlareLocation);

	UFUNCTION(BlueprintPure, Category = "Raptor|State")
	EPSRaptorState GetCurrentState() const;

	UFUNCTION(BlueprintPure, Category = "Raptor|Combat")
	bool IsFlinching() const { return FlinchRemainingTime > 0.f; }

	UFUNCTION(BlueprintPure, Category = "Raptor|Combat")
	bool IsChaseTelegraphing() const { return bIsChaseTelegraphing; }

	/** Enters/exits the 0.75s chase wind-up telegraph (stops movement and lowers head/snout pose). */
	void SetChaseTelegraphing(bool bInTelegraphing);

	/** Returns true if the raptor currently has unobstructed sight to TargetActor within its vision cone. */
	UFUNCTION(BlueprintPure, Category = "Raptor|Perception")
	bool HasLineOfSightToActor(const AActor* TargetActor) const;

	/** Updates character movement speed to match the current AI state. */
	void SetMovementSpeedForState(EPSRaptorState State);

	/** Updates procedural head/eye feedback and audio cues when state changes. */
	void OnAIStateChanged(EPSRaptorState OldState, EPSRaptorState NewState);

	/** Sets target head tilt (Roll in degrees) for SuspiciousLockOn curiosity pose. */
	void SetTargetHeadTilt(float RollDegrees);

	/** Sets target head scan (Yaw in degrees) for Investigate/Search scanning. */
	void SetTargetHeadScanYaw(float YawDegrees);

	/** Plays visual/audio thud feedback when ramming a slammed door. */
	void PlayDoorRamFeedback();

	/** Applies an immediate in-memory mid-stride skeletal pose for editor/verification inspection. */
	UFUNCTION(BlueprintCallable, Category = "Raptor|Visuals")
	void ApplyPreviewStridePose(float GaitPhase = 0.35f, bool bOpenJaw = true);

	/** Capture distance threshold during Chase. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Raptor|Combat")
	float CaptureRadius = 140.f;

	/** Movement speeds (cm/s) per state. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Raptor|Movement")
	float PatrolSpeed = 320.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Raptor|Movement")
	float InvestigateSpeed = 420.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Raptor|Movement")
	float SuspiciousStepSpeed = 160.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Raptor|Movement")
	float StalkAmbushSpeed = 380.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Raptor|Movement")
	float ChaseSpeed = 675.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Raptor|Movement")
	float SearchSpeed = 400.f;

	/** Flare flinch duration and cooldown (seconds). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Raptor|Combat")
	float FlinchDuration = 2.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Raptor|Combat")
	float FlinchCooldown = 5.5f;

	/** Optional audio cues (safe if null). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Raptor|Audio")
	TObjectPtr<USoundBase> HissSound = nullptr;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Raptor|Audio")
	TObjectPtr<USoundBase> ScreechSound = nullptr;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Raptor|Audio")
	TObjectPtr<USoundBase> DoorRamSound = nullptr;

	/** Cooldown (seconds) between Chase entry shrieks to avoid double-shrieks on state bounces. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Raptor|Audio")
	float ChaseShriekCooldown = 4.0f;

	/** Maximum distance (cm) at which a raptor door ram triggers player camera shake. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Raptor|Audio")
	float DoorRamShakeRadius = 1200.f;

	/** Uniform scale applied to the imported Indoraptor skeletal mesh (~1.96 -> ~2.50m tall, clears 290cm doorways). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Raptor|Visuals")
	float IndoraptorMeshScale = 1.96f;

protected:
	void SetupIndoraptorMesh();
	void BuildProxyGeometry();
	void HideProxyGeometry();
	void ApplyDynamicProxyMaterials();
	void UpdateProceduralAnimation(float DeltaTime);
	void ApplySkeletalBonePose(
		float GaitPhaseRad,
		float StrideWeight,
		float TailAmpDeg,
		float TailWavePhaseRad,
		float SpinePitchDeg,
		float NeckPitchDeg,
		float NeckYawDeg,
		float HeadRollDeg,
		float JawOpenDeg,
		float ArmReachDeg);
	void UpdateFootstepAudio(float DeltaTime);
	void UpdateBreathAudio(EPSRaptorState State);
	void CheckCaptureOverlap();
	FVector GetHeadAudioLocation() const;

	/** Pivot at capsule bottom (Actor +X Forward, +Y Right, +Z Up) driving the real Indoraptor mesh. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Raptor|Visuals")
	TObjectPtr<USceneComponent> IndoraptorPivot;

	/** Poseable skeletal mesh for real per-bone procedural animation of Object_178. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Raptor|Visuals")
	TObjectPtr<UPoseableMeshComponent> IndoraptorPoseableMesh;

	/** Companion skeletal mesh for the Indoraptor eyes (Object_180, follows IndoraptorPoseableMesh pose). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Raptor|Visuals")
	TObjectPtr<USkeletalMeshComponent> IndoraptorEyesMesh;

	bool bHasIndoraptorMesh = false;

	/** Proxy body root (fallback only when Indoraptor skeletal mesh is unavailable) */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Raptor|Visuals")
	TObjectPtr<USceneComponent> BodyRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Raptor|Visuals")
	TObjectPtr<UStaticMeshComponent> TorsoMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Raptor|Visuals")
	TObjectPtr<UStaticMeshComponent> TailBaseMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Raptor|Visuals")
	TObjectPtr<UStaticMeshComponent> TailTipMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Raptor|Visuals")
	TObjectPtr<UStaticMeshComponent> LeftLegMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Raptor|Visuals")
	TObjectPtr<UStaticMeshComponent> RightLegMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Raptor|Visuals")
	TObjectPtr<USceneComponent> NeckPivot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Raptor|Visuals")
	TObjectPtr<UStaticMeshComponent> NeckMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Raptor|Visuals")
	TObjectPtr<USceneComponent> HeadPivot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Raptor|Visuals")
	TObjectPtr<UStaticMeshComponent> HeadMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Raptor|Visuals")
	TObjectPtr<UStaticMeshComponent> SnoutMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Raptor|Visuals")
	TObjectPtr<UStaticMeshComponent> LeftEyeMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Raptor|Visuals")
	TObjectPtr<UStaticMeshComponent> RightEyeMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Raptor|Visuals")
	TObjectPtr<UPointLightComponent> EyeGlowLight;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> DarkGreyMat;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> CrimsonAccentMat;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> EyeMat;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> BreathAudioComp;

	float FlinchRemainingTime = 0.f;
	float LastFlinchTriggerTime = -100.f;
	FVector LastFlinchSourceLocation = FVector::ZeroVector;

	float TargetHeadRoll = 0.f;
	float CurrentHeadRoll = 0.f;
	float TargetHeadYaw = 0.f;
	float CurrentHeadYaw = 0.f;
	float CurrentHeadPitch = 0.f;
	float CurrentCrouchOffset = 0.f;

	float GaitCycleTime = 0.f;
	float IdleBreathTime = 0.f;
	float StepDistanceAccum = 0.f;
	float LastChaseShriekTime = -100.f;
	bool bBreathLoopAttempted = false;
	float LastAppliedBreathVolume = 0.f;
	bool bIsChaseTelegraphing = false;
	float DoorRamPulseTimer = 0.f;
	bool bCaptureTriggered = false;

	float CurrentBodyPitch = 0.f;
	float CurrentBodyYaw = 0.f;
	float CurrentBodyRoll = 0.f;
	float CurrentLungeOffset = 0.f;
	float CurrentJawOpen = 3.f;
	float CurrentStrideWeight = 0.f;
	float TailWaveTime = 0.f;
};
