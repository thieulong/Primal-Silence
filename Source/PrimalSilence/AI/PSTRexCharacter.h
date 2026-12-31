#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "PSTRexCharacter.generated.h"

class UAnimSequence;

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
	SleepingResting   = 11
};

/**
 * Reusable Apex T-Rex (Turok) Character for Map 2 (Redwood Forest) & DinoGym Showcase.
 * Drives SK_TRex_Turok (~5.2 m standing height) with wet-skin PBR material (M_TRex_Turok_Wet),
 * 70 imported skeletal animations, heavy proximity footstep camera shakes, and all 12
 * interactive DinoGym showcase behaviors.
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
	 * Trigger one of the 12 interactive T-Rex showcase actions:
	 *  1 = Patrol Walk, 2 = Slow Stalk / Low-Head, 3 = Sprint / Chase Run,
	 *  4 = Search / Investigate, 5 = Scan / Look Around, 6 = Apex Roar,
	 *  7 = Bite / Lunge, 8 = Kill / Thrash, 9 = Smash / Headbutt,
	 *  0 = Stunned / Flare Flinch, 10 (-) = Camping / Ambush Wait, 11 (=) = Sleeping / Resting.
	 */
	UFUNCTION(BlueprintCallable, Category = "TRex|Showcase")
	void TriggerShowcaseAction(int32 ActionIndex);

	UFUNCTION(BlueprintPure, Category = "TRex|Showcase")
	int32 GetActiveActionIndex() const { return ActiveActionIndex; }

	UFUNCTION(BlueprintPure, Category = "TRex|Showcase")
	FString GetActiveActionName() const;

	static FString GetShowcaseActionName(int32 ActionIndex);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TRex|Proportions")
	float TRexMeshScale = 1.01f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TRex|Movement")
	float PatrolWalkSpeed = 240.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TRex|Movement")
	float SlowStalkSpeed = 145.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TRex|Movement")
	float SprintChaseSpeed = 620.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TRex|Feedback")
	float FootstepShakeRadiusCm = 2400.0f;

protected:
	void EnsureAnimationsLoaded();
	void PlayTRexAnim(UAnimSequence* Seq, bool bLooping, float PlayRate = 1.0f);
	void TriggerHeavyCameraShake(float BaseIntensity, float Duration);
	void UpdateShowcaseRoaming(float DeltaTime);
	void UpdateFootstepShakes(float DeltaTime);
	void UpdateActiveActionTransitions(float DeltaTime);
	void UpdateSleepingAndCampingPose(float DeltaTime);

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
	TObjectPtr<UAnimSequence> AnimLongDeath;

private:
	bool bAnimationsLoaded = false;
	bool bShowcaseMode = true;
	bool bWalkInPlace = false;
	int32 ActiveActionIndex = 1;
	int32 ActionVariantToggle = 0;
	int32 ScanCycleStep = 0;

	float ActionElapsed = 0.0f;
	float PendingFollowupTimer = -1.0f;
	float FootstepShakeTimer = 0.0f;
	float BreathingElapsed = 0.0f;
	float RoamAngleRad = 0.0f;
	FVector ShowcaseHomeLocation = FVector::ZeroVector;
	bool bHasHomeLocation = false;
};
