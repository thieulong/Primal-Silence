#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "PSTRexCharacter.generated.h"

class UAnimSequence;
class UPoseableMeshComponent;

UENUM(BlueprintType)
enum class EPSTRexShowcaseAction : uint8
{
	PatrolWalk        = 1,
	SlowStalk         = 2,
	SprintCharge      = 3,
	SearchInvestigate = 4,
	ScanLookAround    = 5,
	ApexRoar          = 6,
	BiteLunge         = 7,
	KillThrash        = 8,
	SmashHeadbutt     = 9,
	StunnedFlinch     = 0,
	CampingAmbush     = 10,
	SleepingResting   = 11,
	SniffTrail        = 12,
	CuriousCarPeek    = 13,
	TerritorialStomp  = 14,
	WakeUpAndRoar     = 15
};

/**
 * Reusable Apex T-Rex (Jurassic World Rebirth Ember 2025) Character for Map 2 & DinoGym Showcase.
 * Drives SK_TRex_Ember (~5.20 m standing height) with realistic non-plastic leathery skin PBR
 * (M_TRex_Ember_Skin), photoreal amber eyes (M_TRex_Ember_Eye), 25 IK-retargeted animations,
 * stride-matched zero foot-skating locomotion, grounded curled-up sleeping, and 16 interactive
 * DinoGym showcase actions ([1]-[0], [-], [=], [U], [I], [O], [P]).
 */
UCLASS(Blueprintable)
class PRIMALSILENCE_API APSTRexCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	APSTRexCharacter();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;

	/** Enable/disable DinoGym showcase mode and roaming vs. walk-in-place treadmill. */
	UFUNCTION(BlueprintCallable, Category = "TRex|Showcase")
	void SetShowcaseMode(bool bEnabled, bool bInWalkInPlace);

	/**
	 * Trigger one of the 16 interactive Ember 2025 T-Rex showcase actions:
	 *  1 = Patrol Walk, 2 = Slow Stalk / Low-Head, 3 = Sprint / Chase Run,
	 *  4 = Search / Investigate, 5 = Scan / Look Around, 6 = Apex Roar,
	 *  7 = Bite / Lunge, 8 = Kill / Thrash, 9 = Smash / Headbutt,
	 *  0 = Stunned / Flare Flinch, 10 (-) = Camping / Ambush Wait,
	 *  11 (=) = Sleeping / Resting (Grounded Curled Flat),
	 *  12 (U) = Ground & Air Sniffing, 13 (I) = Curious Cover / Car Peek,
	 *  14 (O) = Territorial Foot-Stomp & Growl, 15 (P) = Sleep -> Wake-Up Stand & Roar.
	 */
	UFUNCTION(BlueprintCallable, Category = "TRex|Showcase")
	void TriggerShowcaseAction(int32 ActionIndex);

	UFUNCTION(BlueprintPure, Category = "TRex|Showcase")
	int32 GetActiveActionIndex() const { return ActiveActionIndex; }

	UFUNCTION(BlueprintPure, Category = "TRex|Showcase")
	FString GetActiveActionName() const;

	static FString GetShowcaseActionName(int32 ActionIndex);

	/** SK_TRex_Ember native height = 496.0 cm -> scale 1.0484 = 5.20 m apex height. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TRex|Proportions")
	float TRexMeshScale = 1.0484f;

	/** Calibrated ground speeds synchronized with retargeted clip stride length (zero foot-skating). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TRex|Movement")
	float PatrolWalkSpeed = 195.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TRex|Movement")
	float SlowStalkSpeed = 135.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TRex|Movement")
	float SprintChaseSpeed = 485.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TRex|Feedback")
	float FootstepShakeRadiusCm = 2400.0f;

protected:
	void EnsureAnimationsLoaded();
	void CalibrateStrideSpeeds();
	void SetUseProceduralPoseMesh(bool bUsePoseMesh);
	void PlayTRexAnim(UAnimSequence* Seq, bool bLooping, float PlayRate = 1.0f);
	void TriggerHeavyCameraShake(float BaseIntensity, float Duration);
	void UpdateShowcaseRoaming(float DeltaTime);
	void UpdateStridePlayRateSync();
	void UpdateFootstepShakes(float DeltaTime);
	void UpdateActiveActionTransitions(float DeltaTime);
	void UpdateProceduralBehaviors(float DeltaTime);

	/** Applies a clean procedural bone pose on PoseMesh (for Curled Sleep, Sniff, Car Peek, Stomp, Wake-Up). */
	void ApplyCurledSleepPose(float SleepAlpha, float BreathPhase, float BellyShiftDeg);
	void ApplySniffTrailPose(float Elapsed);
	void ApplyCuriousCarPeekPose(float Elapsed);
	void ApplyTerritorialStompPose(float Elapsed);
	void ResetPoseMeshToReference();
	void AddLocalBoneRotation(const FName& BoneName, const FRotator& DeltaRot);
	void AddLocalBoneOffset(const FName& BoneName, const FVector& DeltaLoc);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UPoseableMeshComponent> PoseMesh;

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> AnimWalkLoop;
	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> AnimWalkSlowLoop;
	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> AnimWalkHeadLow;
	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> AnimSprintLoop;
	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> AnimSprintHeadLeft;
	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> AnimSprintHeadRight;
	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> AnimIdleInvestigate;
	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> AnimIdleInvestigateLoop;
	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> AnimLookForward;
	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> AnimLookLeft;
	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> AnimLookRight;
	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> AnimRoar;
	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> AnimBigRoarStep;
	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> AnimChaseBite;
	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> AnimWalkBite;
	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> AnimHumanBite;
	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> AnimHumanShake;
	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> AnimHumanKill;
	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> AnimRunHeadButtRight;
	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> AnimHeadButtLeft;
	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> AnimStunned;
	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> AnimHitHead1;
	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> AnimTurn90Left;
	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> AnimTurn90Right;
	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> AnimStepBack;

private:
	bool bAnimationsLoaded = false;
	bool bStrideCalibrated = false;
	bool bUsingPoseMesh = false;
	bool bShowcaseMode = true;
	bool bWalkInPlace = false;
	int32 ActiveActionIndex = 1;
	int32 ActionVariantToggle = 0;
	int32 ScanCycleStep = 0;

	float RefWalkSpeed = 195.0f;
	float RefStalkSpeed = 135.0f;
	float RefSprintSpeed = 485.0f;

	float ActionElapsed = 0.0f;
	float PendingFollowupTimer = -1.0f;
	float FootstepShakeTimer = 0.0f;
	float BreathingElapsed = 0.0f;
	float RoamAngleRad = 0.0f;
	bool bStompImpactFired = false;
	bool bWakeRoarTriggered = false;
	FVector ShowcaseHomeLocation = FVector::ZeroVector;
	bool bHasHomeLocation = false;
};
