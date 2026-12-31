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

	/** Enables/disables low quadrupedal crouch-stalking posture (aliases SetQuadrupedStance). */
	UFUNCTION(BlueprintCallable, Category = "Raptor|Movement")
	void SetCrouchStalking(bool bInCrouchStalking);

	/** Explicitly toggles quadrupedal (4-leg) vs bipedal (2-leg) posture during non-Chase states. */
	UFUNCTION(BlueprintCallable, Category = "Raptor|Movement")
	void SetQuadrupedStance(bool bEnableQuadruped);

	UFUNCTION(BlueprintPure, Category = "Raptor|Movement")
	bool IsCrouchStalking() const { return bIsCrouchStalking; }

	UFUNCTION(BlueprintPure, Category = "Raptor|Movement")
	bool IsQuadrupedStance() const { return CurrentCrouchStalkAlpha > 0.5f; }

	/** Returns the true live world location of the Indoraptor's head/jaws (for spatial audio & jumpscare camera lock-on). */
	UFUNCTION(BlueprintPure, Category = "Raptor|Audio")
	FVector GetHeadAudioLocation() const;

	/** Plays distance-aware spot vocalization (growl <= 1200 cm, rumble > 1200 cm). */
	UFUNCTION(BlueprintCallable, Category = "Raptor|Audio")
	void PlaySpotVocal(float Distance);

	/** Plays ONLY Raptor_Screech when spotting the player and erupting into Chase (respects ChaseShriekCooldown). */
	UFUNCTION(BlueprintCallable, Category = "Raptor|Audio")
	void PlayChaseStartScreech();

	/** Triggers SneakAttack ambush hiss + jaw burst when bursting out of stealth. */
	UFUNCTION(BlueprintCallable, Category = "Raptor|Audio")
	void TriggerSneakAmbushHiss();

	/** Triggers a crisp ~0.8s horizontal left-right-left disappointed head shake (2 shakes) when losing the player or finishing a search. */
	UFUNCTION(BlueprintCallable, Category = "Raptor|Visuals")
	void TriggerDisappointedHeadShake();

	/** Triggers a 3-phase charge-slam sequence (wind-up step-back -> charge & impact -> recoil & 2-shake disappointed head shake). */
	UFUNCTION(BlueprintCallable, Category = "Raptor|Visuals")
	void TriggerGlassDoorSlam();

	/** Plays the heavy impact thud + distance-scaled camera shake (within 1400 cm) at the exact moment of charge-slam impact. */
	UFUNCTION(BlueprintCallable, Category = "Raptor|Visuals")
	void TriggerGlassSlamImpact();

	/** Triggers a full 1.85s ambient roar (rise 0-0.25s, hold 0.25-1.25s, smooth return to neutral 1.25-1.85s). */
	UFUNCTION(BlueprintCallable, Category = "Raptor|Audio")
	void TriggerAmbientRoar();

	/** Opens the raptor's mouth wide (using balanced 45% upper / 55% lower jaw split) synced to a vocalization (Call/Hiss/Scream/Screech). */
	UFUNCTION(BlueprintCallable, Category = "Raptor|Audio")
	void TriggerVocalMouthOpen(float TargetDeg = 46.f, float DurationSec = 1.25f);

	/** Overrides current Patrol movement speed (e.g., for AI random trot bursts up to 320 cm/s). */
	UFUNCTION(BlueprintCallable, Category = "Raptor|Movement")
	void SetCurrentPatrolSpeed(float NewSpeed);

	/** Enables/disables bent-down camp/ambush posture with closed jaw and head locked onto LookTarget. */
	UFUNCTION(BlueprintCallable, Category = "Raptor|Combat")
	void SetBentDownCamp(bool bEnable, FVector LookTarget = FVector::ZeroVector, bool bSilent = false);

	UFUNCTION(BlueprintPure, Category = "Raptor|Combat")
	bool IsBentDownCamping() const { return bIsBentDownCamping; }

	/** Returns the world-space forward vector of the animated head (Actor forward rotated by CurrentHeadYaw). */
	UFUNCTION(BlueprintPure, Category = "Raptor|Perception")
	FVector GetAnimatedHeadForwardVector() const;

	/** Enables/disables Showcase Gym control mode (suppresses capture/AI ambient vocals, optionally walks in place). */
	UFUNCTION(BlueprintCallable, Category = "Raptor|Showcase")
	void SetShowcaseMode(bool bEnabled, bool bWalkInPlace = false);

	UFUNCTION(BlueprintPure, Category = "Raptor|Showcase")
	bool IsShowcaseMode() const { return bShowcaseMode; }

	/** Triggers one of the 12 Dinosaur Showcase Gym actions (0..11). */
	UFUNCTION(BlueprintCallable, Category = "Raptor|Showcase")
	void TriggerShowcaseAction(int32 ActionIndex);

	UFUNCTION(BlueprintPure, Category = "Raptor|Showcase")
	int32 GetActiveShowcaseAction() const { return ActiveShowcaseAction; }

	UFUNCTION(BlueprintPure, Category = "Raptor|State")
	EPSRaptorState GetCurrentState() const;

	UFUNCTION(BlueprintPure, Category = "Raptor|Combat")
	bool IsFlinching() const { return FlinchRemainingTime > 0.f; }

	UFUNCTION(BlueprintPure, Category = "Raptor|Combat")
	bool IsChaseTelegraphing() const { return bIsChaseTelegraphing; }

	/** True when the player is looking directly at the charging raptor during Chase (+50% gaze-surge speed). */
	UPROPERTY(BlueprintReadOnly, Category = "Raptor|Movement")
	bool bIsGazeBoostedChase = false;

	UFUNCTION(BlueprintPure, Category = "Raptor|Movement")
	bool IsGazeBoostedChase() const { return bIsGazeBoostedChase; }

	void SetGazeBoostedChase(bool bInGazeBoosted) { bIsGazeBoostedChase = bInGazeBoosted; }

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

	/** Applies an immediate in-memory heavy 2-legged sprint pose for editor/verification inspection. */
	UFUNCTION(BlueprintCallable, Category = "Raptor|Visuals")
	void ApplyPreviewStridePose(float GaitPhase = 0.35f, bool bOpenJaw = true);

	/** Applies an immediate in-memory Chase Run pose (head up, eyes locked forward, mostly closed/slightly parted mouth ~3 deg, subtle 1.4 deg lean, shining slit-pupil yellow eyes). */
	UFUNCTION(BlueprintCallable, Category = "Raptor|Visuals")
	void ApplyPreviewChaseRunPose(float GaitPhase = 0.25f);

	/** Applies an immediate in-memory fierce vocal wide-open mouth pose (balanced 45/55 jaw split, shining slit-pupil yellow eyes, grounded feet) for verification inspection. */
	UFUNCTION(BlueprintCallable, Category = "Raptor|Visuals")
	void ApplyPreviewVocalOpenPose(float JawDeg = 48.0f);

	/** Applies an immediate in-memory 4-legged bent-down stalker pose with upward-looking head for verification inspection. */
	UFUNCTION(BlueprintCallable, Category = "Raptor|Visuals")
	void ApplyPreviewQuadrupedPose(float GaitPhase = 0.25f);

	/** Applies an immediate in-memory deep Bent-Down Camp pose (CampDrop=66cm, Pitch=-27, Spine=-34, closed jaw, cat-like tail sway, full leg+arm floor IK). */
	UFUNCTION(BlueprintCallable, Category = "Raptor|Visuals")
	void ApplyPreviewBentDownCampPose();

	/** Applies an immediate in-memory Curious pose (32 deg head tilt, aligned open jaw, alert upward tail) for verification inspection. */
	UFUNCTION(BlueprintCallable, Category = "Raptor|Visuals")
	void ApplyPreviewCuriousPose();

	/** Applies an immediate in-memory post-roar recovery pose (neutral level head after 1.85s roar envelope) for verification inspection. */
	UFUNCTION(BlueprintCallable, Category = "Raptor|Visuals")
	void ApplyPreviewRoarRecoveryPose();

	/** Capture distance threshold during Chase/SneakAttack (scaled cleanly for 2.62f Indoraptor snout reach). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Raptor|Combat")
	float CaptureRadius = 258.f;

	/** Default to 4-legged posture (~75-80%) when not chasing. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Raptor|Movement")
	bool bPreferQuadruped = true;

	/** Movement speeds (cm/s) per state (+10% Milestone 21). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Raptor|Movement")
	float PatrolSpeed = 200.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Raptor|Movement")
	float InvestigateSpeed = 508.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Raptor|Movement")
	float SuspiciousStepSpeed = 194.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Raptor|Movement")
	float StalkAmbushSpeed = 460.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Raptor|Movement")
	float SneakAttackSpeed = 315.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Raptor|Movement")
	float ChaseSpeed = 528.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Raptor|Movement")
	float SearchSpeed = 290.f;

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

	/** Maximum distance (cm) at which heavy running raptor footsteps trigger ground/camera thump shake. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Raptor|Audio")
	float FootstepShakeRadius = 1600.f;

	/** Maximum distance (cm) at which a glass/obstacle charge-slam triggers player camera shake. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Raptor|Audio")
	float GlassSlamShakeRadius = 1400.f;

	/** Uniform vertical/IK reference scale for the JWE2 Indoraptor skeletal mesh (+10% M22: 0.95 -> 1.045 -> ~3.44m standing height). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Raptor|Visuals")
	float IndoraptorMeshScale = 1.045f;

	/** Non-uniform actor-space scale for bulkier +10% JWE2 Indoraptor silhouette (X=length 1.045, Y=muscular width 1.10, Z=height 1.045). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Raptor|Visuals")
	FVector IndoraptorMeshScale3D = FVector(1.045f, 1.10f, 1.045f);

protected:
	struct FPSRaptorBonePoseParams
	{
		float GaitPhaseRad = 0.f;
		float StrideWeight = 0.f;
		float TurnBankDeg = 0.f;
		float TailAmpDeg = 3.5f;
		float TailWavePhaseRad = 0.f;
		float TailPitchBiasDeg = 0.f;
		float TailTipWiggleWeight = 0.f;
		float SpinePitchDeg = 0.f;
		float SpineYawDeg = 0.f;
		float NeckPitchDeg = 0.f;
		float NeckYawDeg = 0.f;
		float HeadLevelCompPitchDeg = 0.f;
		float HeadRollDeg = 0.f;
		float JawOpenDeg = 4.f;
		float ArmSprintPumpAlpha = 0.f;
		float RunStabilityAlpha = 0.f;
		float ArmOrganicPhase = 0.f;
		float CrouchStalkAlpha = 0.f;

		// World-space 2-bone foot-locking IK targets
		bool bUseFootIK = false;
		float GroundZ = 0.f;
		FVector RightFootTargetWorld = FVector::ZeroVector;
		FVector LeftFootTargetWorld = FVector::ZeroVector;
		bool bRightFootPlanted = true;
		bool bLeftFootPlanted = true;
		float RightSwingLiftAlpha = 0.f;
		float LeftSwingLiftAlpha = 0.f;
	};

	struct FPSRaptorLegChainIndices
	{
		int32 Thigh = INDEX_NONE;
		int32 ThighPivot = INDEX_NONE;
		int32 Knee = INDEX_NONE;
		int32 KneePivot = INDEX_NONE;
		int32 Horselink = INDEX_NONE;
		int32 Ankle = INDEX_NONE;
		int32 ToeTips[3] = { INDEX_NONE, INDEX_NONE, INDEX_NONE };
		float UpperLenCS = 0.f;
		float LowerLenCS = 0.f;
		float RefAnkleHeightCS = 12.f;
		bool bValid = false;
	};

	struct FPSRaptorArmChainIndices
	{
		int32 Shoulder2 = INDEX_NONE;
		int32 ShoulderPivot = INDEX_NONE;
		int32 Elbow = INDEX_NONE;
		int32 ElbowPivot = INDEX_NONE;
		int32 Wrist = INDEX_NONE;
		int32 Palms[4] = { INDEX_NONE, INDEX_NONE, INDEX_NONE, INDEX_NONE };
		int32 Finger1[4] = { INDEX_NONE, INDEX_NONE, INDEX_NONE, INDEX_NONE };
		int32 Finger2[4] = { INDEX_NONE, INDEX_NONE, INDEX_NONE, INDEX_NONE };
		int32 Finger3[4] = { INDEX_NONE, INDEX_NONE, INDEX_NONE, INDEX_NONE };
		int32 FingerEnds[4] = { INDEX_NONE, INDEX_NONE, INDEX_NONE, INDEX_NONE };
		float UpperLenCS = 0.f;
		float LowerLenCS = 0.f;
		bool bValid = false;
	};

	void SetupIndoraptorMesh();
	void EnsurePredatorEyeLensMaterial(float EmissiveStrength = 4.75f);
	float GetSoundClipDuration(const TCHAR* AssetPath, float FallbackSeconds) const;
	void EnsureSkeletonCache();
	float ComputeGroundZ() const;
	float ComputeForwardWallPullback() const;
	void ComputeLateralWallYawLimits(float& OutMinYawDeg, float& OutMaxYawDeg) const;
	void ResetFootTargets(float GroundZ);
	void BuildProxyGeometry();
	void HideProxyGeometry();
	void ApplyDynamicProxyMaterials();
	void UpdateProceduralAnimation(float DeltaTime);
	void ApplySkeletalBonePose(const FPSRaptorBonePoseParams& Pose);
	void OnFootPlant(bool bIsRightFoot);
	void TriggerJawRoarBurst(float Duration = 1.15f);
	void UpdateAmbientVocalizations(float DeltaTime, EPSRaptorState State);
	void UpdateBreathAudio(EPSRaptorState State);
	void CheckCaptureOverlap();

	/** Pivot at capsule bottom (Actor +X Forward, +Y Right, +Z Up) driving the real Indoraptor mesh. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Raptor|Visuals")
	TObjectPtr<USceneComponent> IndoraptorPivot;

	/** Poseable skeletal mesh for real per-bone procedural animation of JWE2 Indoraptor. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Raptor|Visuals")
	TObjectPtr<UPoseableMeshComponent> IndoraptorPoseableMesh;

	/** Legacy companion skeletal mesh slot (hidden on single-mesh JWE2 rig; kept for CDO compatibility). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Raptor|Visuals")
	TObjectPtr<USkeletalMeshComponent> IndoraptorEyesMesh;

	/** Subtle glowing predator eye lenses attached directly to def_eye_joint_L_079 and def_eye_joint_R_086. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Raptor|Visuals")
	TObjectPtr<UStaticMeshComponent> LeftPredatorEyeLens;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Raptor|Visuals")
	TObjectPtr<UStaticMeshComponent> RightPredatorEyeLens;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> PredatorEyeLensMat;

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
	float LastChaseShriekTime = -100.f;
	bool bBreathLoopAttempted = false;
	float LastAppliedBreathVolume = 0.f;
	bool bIsChaseTelegraphing = false;
	float DoorRamPulseTimer = 0.f;
	bool bCaptureTriggered = false;

	// Crouch-stalking (quadrupedal crawl) state
	bool bIsCrouchStalking = false;
	float CurrentCrouchStalkAlpha = 0.f;

	// World-space distance-driven stride & foot-locking IK state
	FVector PrevActorLocation = FVector::ZeroVector;
	bool bHasPrevActorLocation = false;
	FVector PinnedRightFootWorld = FVector::ZeroVector;
	FVector PinnedLeftFootWorld = FVector::ZeroVector;
	FVector SwingStartRightFootWorld = FVector::ZeroVector;
	FVector SwingStartLeftFootWorld = FVector::ZeroVector;
	bool bFootTargetsInitialized = false;
	bool bPrevRightInStance = true;
	bool bPrevLeftInStance = true;

	// Cached ref-pose skeleton data for 2-bone analytic IK
	bool bSkeletonCacheInitialized = false;
	TArray<FTransform> CachedRefPoseCS;
	FPSRaptorLegChainIndices RightLegChain;
	FPSRaptorLegChainIndices LeftLegChain;
	FPSRaptorArmChainIndices RightArmChain;
	FPSRaptorArmChainIndices LeftArmChain;

	// Dynamic banking (computed from Actor yaw angular velocity)
	float PrevActorYaw = 0.f;
	bool bHasPrevActorYaw = false;
	float SmoothedYawRate = 0.f;

	// Organic Patrol head wandering & posture shifts (default ~75-80% quadruped, ~20-25% upright bipedal burst)
	float PatrolLookTimer = 1.5f;
	float PatrolLookTargetYaw = 0.f;
	float PatrolLookTargetPitch = 0.f;
	float PatrolLookTargetRoll = 0.f;
	float PatrolPostureTimer = 8.0f;
	int32 PatrolPostureMode = 1; // 1 = Quadruped Prowl (default), 2 = Upright Bipedal Scan/Walk burst
	float SuspiciousTiltSign = 1.f;

	// Dynamic Patrol speed override (for AI random trot bursts up to 352 cm/s)
	float ActivePatrolSpeed = 200.f;

	// Bent-down camp/ambush state (closed jaw, eyes locked on target)
	bool bIsBentDownCamping = false;
	FVector BentDownLookTarget = FVector::ZeroVector;

	// Full 1.85s Roar envelope (rise 0-0.25s, hold 0.25-1.25s, smooth return 1.25-1.85s)
	float RoarPoseTimer = 0.f;
	float RoarPoseDuration = 1.85f;
	static float EvaluateRoarEnvelope(float ElapsedSeconds);

	// 3-phase charge-slam sequence (0.45s wind-up + 0.40s charge/impact + 0.95s recoil/disappointed shake = 1.80s)
	float GlassSlamTimer = 0.f;
	float GlassSlamDuration = 1.80f;
	bool bGlassSlamImpactPlayed = false;
	bool bGlassSlamShakeQueued = false;

	// Capture top-down bite elapsed timer
	float CaptureElapsed = 0.f;

	// Curious head-tilt alternation timer & Search stationary stand-up scan timer
	float CuriousTiltSwitchTimer = 2.6f;
	float SearchStandScanTimer = 4.0f;
	bool bSearchStandingScan = false;

	// Subtle organic brief 2-3s mouth-open snarl/breath (~18-26 deg) every 9-16s
	float OrganicJawClickTimer = 11.0f;
	float OrganicJawClickElapsed = 0.f;
	float OrganicJawClickDuration = 0.f;
	float OrganicJawClickPeakDeg = 22.f;

	// Sound-synced wide-open mouth envelope (Call / Hiss / Scream / Screech)
	float VocalMouthTimer = 0.f;
	float VocalMouthDuration = 1.25f;
	float VocalMouthTargetDeg = 46.f;

	// Fast crisp 2-shake horizontal disappointed head shake (~0.8s)
	float DisappointedShakeTimer = 0.f;
	float DisappointedShakeDuration = 0.8f;

	// Forward wall-clip pullback (multi-height 14-ray fan up to -190 cm so snout/head/arms never clip walls or glass doors)
	float CurrentWallPullbackX = 0.f;

	// Showcase Gym mode state
	bool bShowcaseMode = false;
	bool bShowcaseWalkInPlace = false;
	int32 ActiveShowcaseAction = 1;
	float ShowcaseActionElapsed = 0.f;
	bool bShowcaseSneakHissTriggered = false;

	// Intermittent ambient/chase vocalizations & jaw-roar burst envelope
	float AmbientVocalTimer = 6.5f;
	float ChaseVocalTimer = 5.0f;
	float VocalJawPulseTimer = 0.f;
	float JawRoarBurstTimer = 0.f;
	float JawRoarBurstDuration = 1.15f;

	// Periodic Chase snap-bite impulse (0.00-0.14s snap closed 44->4 deg, 0.14-0.20s clench at 4 deg, 0.20-0.32s fling open 4->44 deg)
	float ChaseSnapBiteCooldown = 1.35f;
	float ChaseSnapBiteElapsed = -1.f;
	static constexpr float ChaseSnapBiteDuration = 0.32f;

	float ArmOrganicTime = 0.f;

	float CurrentBodyPitch = 0.f;
	float CurrentBodyYaw = 0.f;
	float CurrentBodyRoll = 0.f;
	float CurrentSpinePitch = 0.f;
	float CurrentSpineYaw = 0.f;
	float CurrentHeadLevelCompPitch = 0.f;
	float CurrentLungeOffset = 0.f;
	float CurrentJawOpen = 3.f;
	float CurrentStrideWeight = 0.f;
	float CurrentArmSprintPumpAlpha = 0.f;
	float CurrentTailPitchBias = 0.f;
	float TailWaveTime = 0.f;
};
