#include "AI/PSTRexCharacter.h"

#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInterface.h"
#include "Player/PSPlayerCharacter.h"
#include "UObject/ConstructorHelpers.h"

APSTRexCharacter::APSTRexCharacter()
{
	PrimaryActorTick.bCanEverTick = true;

	// Apex T-Rex collider: ~5.2 m standing height, grounded cleanly on floor
	GetCapsuleComponent()->InitCapsuleSize(115.0f, 220.0f);
	GetCapsuleComponent()->SetCollisionProfileName(TEXT("Pawn"));

	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;

	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
	{
		MoveComp->bOrientRotationToMovement = true;
		MoveComp->RotationRate = FRotator(0.0f, 180.0f, 0.0f);
		MoveComp->MaxWalkSpeed = PatrolWalkSpeed;
		MoveComp->MaxAcceleration = 1400.0f;
		MoveComp->BrakingDecelerationWalking = 1200.0f;
		MoveComp->MaxStepHeight = 60.0f;
		MoveComp->SetWalkableFloorAngle(48.0f);
	}

	if (USkeletalMeshComponent* SkelComp = GetMesh())
	{
		// SK_TRex_Turok native bounds: Z=[-2.19..512.58] (514.78 cm), head faces +Y -> Yaw=-90 aligns head to +X
		SkelComp->SetRelativeLocation(FVector(0.0f, 0.0f, -218.0f));
		SkelComp->SetRelativeRotation(FRotator(0.0f, -90.0f, 0.0f));
		SkelComp->SetRelativeScale3D(FVector(TRexMeshScale));
		SkelComp->SetAnimationMode(EAnimationMode::AnimationSingleNode);
		SkelComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		SkelComp->SetCastShadow(true);

		static ConstructorHelpers::FObjectFinder<USkeletalMesh> TRexMeshFinder(
			TEXT("/Game/Characters/TRex/SK_TRex_Turok.SK_TRex_Turok"));
		if (TRexMeshFinder.Succeeded())
		{
			SkelComp->SetSkeletalMesh(TRexMeshFinder.Object);
		}

		static ConstructorHelpers::FObjectFinder<UMaterialInterface> WetMatFinder(
			TEXT("/Game/Characters/TRex/M_TRex_Turok_Wet.M_TRex_Turok_Wet"));
		if (WetMatFinder.Succeeded())
		{
			SkelComp->SetMaterial(0, WetMatFinder.Object);
		}
	}
}

void APSTRexCharacter::BeginPlay()
{
	Super::BeginPlay();

	ShowcaseHomeLocation = GetActorLocation();
	bHasHomeLocation = true;

	EnsureAnimationsLoaded();
	TriggerShowcaseAction(ActiveActionIndex);
}

void APSTRexCharacter::EnsureAnimationsLoaded()
{
	if (bAnimationsLoaded)
	{
		return;
	}

	auto LoadTRexAnim = [](const TCHAR* AssetName) -> UAnimSequence*
	{
		const FString FullPath = FString::Printf(
			TEXT("/Game/Characters/TRex/t-rex_2/SkeletalMeshes/t-rex_2%s.t-rex_2%s"),
			AssetName, AssetName);
		return LoadObject<UAnimSequence>(nullptr, *FullPath);
	};

	AnimWalkLoop            = LoadTRexAnim(TEXT("walk_loop"));
	AnimWalkSlowLoop        = LoadTRexAnim(TEXT("walk_slow_loop"));
	AnimWalkHeadLow         = LoadTRexAnim(TEXT("walk_head_low"));
	AnimSprintLoop          = LoadTRexAnim(TEXT("sprint_loop"));
	AnimSprintHeadLeft      = LoadTRexAnim(TEXT("sprint_head_left"));
	AnimSprintHeadRight     = LoadTRexAnim(TEXT("sprint_head_right"));
	AnimIdleInvestigate     = LoadTRexAnim(TEXT("idle_investigate"));
	AnimIdleInvestigateLoop = LoadTRexAnim(TEXT("idle_investigate_loop"));
	AnimLookForward         = LoadTRexAnim(TEXT("look_forward"));
	AnimLookLeft            = LoadTRexAnim(TEXT("look_left"));
	AnimLookRight           = LoadTRexAnim(TEXT("look_right"));
	AnimRoar                = LoadTRexAnim(TEXT("ROAR"));
	AnimBigRoarStep         = LoadTRexAnim(TEXT("Big_roar_step"));
	AnimChaseBite           = LoadTRexAnim(TEXT("chase_bite"));
	AnimWalkBite            = LoadTRexAnim(TEXT("walk_bite"));
	AnimHumanBite           = LoadTRexAnim(TEXT("human_bite"));
	AnimHumanShake          = LoadTRexAnim(TEXT("human_shake"));
	AnimHumanKill           = LoadTRexAnim(TEXT("human_kill"));
	AnimRunHeadButtRight    = LoadTRexAnim(TEXT("run_head_butt_right"));
	AnimHeadButtLeft        = LoadTRexAnim(TEXT("head_butt_left"));
	AnimStunned             = LoadTRexAnim(TEXT("stunned"));
	AnimHitHead1            = LoadTRexAnim(TEXT("hit_head_1"));
	AnimTurn90Left          = LoadTRexAnim(TEXT("turn_90_left"));
	AnimTurn90Right         = LoadTRexAnim(TEXT("turn_90_right"));
	AnimLongDeath           = LoadTRexAnim(TEXT("long_death"));

	bAnimationsLoaded = true;
}

void APSTRexCharacter::PlayTRexAnim(UAnimSequence* Seq, bool bLooping, float PlayRate)
{
	USkeletalMeshComponent* SkelComp = GetMesh();
	if (!SkelComp || !Seq)
	{
		return;
	}

	SkelComp->SetRelativeScale3D(FVector(TRexMeshScale));
	SkelComp->SetAnimationMode(EAnimationMode::AnimationSingleNode);
	SkelComp->PlayAnimation(Seq, bLooping);
	SkelComp->SetPlayRate(PlayRate);
}

void APSTRexCharacter::SetShowcaseMode(bool bEnabled, bool bInWalkInPlace)
{
	bShowcaseMode = bEnabled;
	bWalkInPlace = bInWalkInPlace;
}

FString APSTRexCharacter::GetShowcaseActionName(int32 ActionIndex)
{
	switch (ActionIndex)
	{
	case 1:  return TEXT("Patrol Walk");
	case 2:  return TEXT("Slow Stalk / Low-Head Patrol");
	case 3:  return TEXT("Sprint / Chase Run");
	case 4:  return TEXT("Search / Investigate");
	case 5:  return TEXT("Scan / Look Around");
	case 6:  return TEXT("Apex Roar");
	case 7:  return TEXT("Bite / Lunge");
	case 8:  return TEXT("Kill / Thrash");
	case 9:  return TEXT("Smash / Headbutt");
	case 0:  return TEXT("Stunned / Flare Flinch");
	case 10: return TEXT("Camping / Ambush Wait");
	case 11: return TEXT("Sleeping / Resting");
	default: return TEXT("Patrol Walk");
	}
}

FString APSTRexCharacter::GetActiveActionName() const
{
	return GetShowcaseActionName(ActiveActionIndex);
}

void APSTRexCharacter::TriggerShowcaseAction(int32 ActionIndex)
{
	EnsureAnimationsLoaded();

	ActiveActionIndex = ActionIndex;
	ActionElapsed = 0.0f;
	PendingFollowupTimer = -1.0f;
	FootstepShakeTimer = 0.35f;
	ActionVariantToggle = (ActionVariantToggle + 1) % 2;

	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
	{
		MoveComp->StopMovementImmediately();
	}

	switch (ActionIndex)
	{
	case 1: // Patrol Walk
		if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
		{
			MoveComp->MaxWalkSpeed = PatrolWalkSpeed;
		}
		PlayTRexAnim(AnimWalkLoop ? AnimWalkLoop.Get() : AnimWalkSlowLoop.Get(), true, 1.0f);
		break;

	case 2: // Slow Stalk / Low-Head Patrol
		if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
		{
			MoveComp->MaxWalkSpeed = SlowStalkSpeed;
		}
		PlayTRexAnim(AnimWalkHeadLow ? AnimWalkHeadLow.Get() : AnimWalkSlowLoop.Get(), true, 0.88f);
		break;

	case 3: // Sprint / Chase Run
		if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
		{
			MoveComp->MaxWalkSpeed = SprintChaseSpeed;
		}
		PlayTRexAnim(AnimSprintLoop ? AnimSprintLoop.Get() : AnimWalkLoop.Get(), true, 1.12f);
		TriggerHeavyCameraShake(0.65f, 0.45f);
		break;

	case 4: // Search / Investigate (intro -> loop)
		if (AnimIdleInvestigate)
		{
			PlayTRexAnim(AnimIdleInvestigate, false, 1.0f);
			PendingFollowupTimer = FMath::Max(0.5f, AnimIdleInvestigate->GetPlayLength() - 0.1f);
		}
		else
		{
			PlayTRexAnim(AnimIdleInvestigateLoop, true, 1.0f);
		}
		break;

	case 5: // Scan / Look Around (cycle left -> right -> forward)
	{
		ScanCycleStep = 0;
		UAnimSequence* FirstScan = AnimLookLeft ? AnimLookLeft.Get() : AnimLookForward.Get();
		PlayTRexAnim(FirstScan, false, 1.0f);
		PendingFollowupTimer = FirstScan ? FMath::Max(0.5f, FirstScan->GetPlayLength() - 0.1f) : 3.5f;
		break;
	}

	case 6: // Apex Roar
	{
		UAnimSequence* RoarSeq = (ActionVariantToggle == 0 && AnimRoar) ? AnimRoar.Get() : (AnimBigRoarStep ? AnimBigRoarStep.Get() : AnimRoar.Get());
		PlayTRexAnim(RoarSeq, false, 1.0f);
		TriggerHeavyCameraShake(1.15f, 1.25f);
		break;
	}

	case 7: // Bite / Lunge
	{
		UAnimSequence* BiteSeq = (ActionVariantToggle == 0 && AnimChaseBite) ? AnimChaseBite.Get() : (AnimWalkBite ? AnimWalkBite.Get() : AnimChaseBite.Get());
		PlayTRexAnim(BiteSeq, false, 1.05f);
		TriggerHeavyCameraShake(0.75f, 0.40f);
		break;
	}

	case 8: // Kill / Thrash (human bite -> human shake)
	{
		UAnimSequence* KillSeq = AnimHumanBite ? AnimHumanBite.Get() : AnimHumanKill.Get();
		PlayTRexAnim(KillSeq, false, 1.0f);
		PendingFollowupTimer = KillSeq ? FMath::Max(0.5f, KillSeq->GetPlayLength() - 0.15f) : 3.5f;
		TriggerHeavyCameraShake(0.95f, 0.70f);
		break;
	}

	case 9: // Smash / Headbutt
	{
		UAnimSequence* SmashSeq = (ActionVariantToggle == 0 && AnimRunHeadButtRight) ? AnimRunHeadButtRight.Get() : (AnimHeadButtLeft ? AnimHeadButtLeft.Get() : AnimRunHeadButtRight.Get());
		PlayTRexAnim(SmashSeq, false, 1.05f);
		TriggerHeavyCameraShake(1.25f, 0.65f);
		break;
	}

	case 0: // Stunned / Flare Flinch
	{
		UAnimSequence* StunSeq = (ActionVariantToggle == 0 && AnimStunned) ? AnimStunned.Get() : (AnimHitHead1 ? AnimHitHead1.Get() : AnimStunned.Get());
		PlayTRexAnim(StunSeq, false, 1.0f);
		break;
	}

	case 10: // [-] Camping / Ambush Wait (low predatory hold with slow breathing + player tracking)
		PlayTRexAnim(AnimWalkHeadLow ? AnimWalkHeadLow.Get() : AnimIdleInvestigateLoop.Get(), true, 0.14f);
		break;

	case 11: // [=] Sleeping / Resting (settled grounded final frame of long_death + gentle breathing)
		if (USkeletalMeshComponent* SkelComp = GetMesh())
		{
			if (AnimLongDeath)
			{
				SkelComp->SetAnimationMode(EAnimationMode::AnimationSingleNode);
				SkelComp->PlayAnimation(AnimLongDeath, false);
				if (UAnimSingleNodeInstance* SingleNode = SkelComp->GetSingleNodeInstance())
				{
					const float SettledTime = FMath::Max(0.0f, AnimLongDeath->GetPlayLength() - 0.15f);
					SingleNode->SetPosition(SettledTime, false);
					SingleNode->SetPlaying(false);
				}
				SkelComp->TickAnimation(0.0f, false);
				SkelComp->RefreshBoneTransforms();
			}
		}
		break;

	default:
		PlayTRexAnim(AnimWalkLoop, true, 1.0f);
		break;
	}
}

void APSTRexCharacter::TriggerHeavyCameraShake(float BaseIntensity, float Duration)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	APlayerController* PC = World->GetFirstPlayerController();
	if (!PC)
	{
		return;
	}

	APSPlayerCharacter* PlayerChar = Cast<APSPlayerCharacter>(PC->GetPawn());
	if (!PlayerChar)
	{
		return;
	}

	const float Dist = FVector::Dist(GetActorLocation(), PlayerChar->GetActorLocation());
	if (Dist > FootstepShakeRadiusCm)
	{
		return;
	}

	const float Falloff = FMath::Clamp(1.0f - (Dist / FootstepShakeRadiusCm), 0.15f, 1.0f);
	PlayerChar->TriggerCameraShake(BaseIntensity * Falloff, Duration);
}

void APSTRexCharacter::UpdateShowcaseRoaming(float DeltaTime)
{
	if (!bShowcaseMode || bWalkInPlace || !bHasHomeLocation)
	{
		return;
	}

	// Only locomote during movement actions (1 = Patrol Walk, 2 = Slow Stalk, 3 = Sprint)
	float TargetSpeed = 0.0f;
	float OrbitRadius = 850.0f;
	if (ActiveActionIndex == 1)
	{
		TargetSpeed = PatrolWalkSpeed;
		OrbitRadius = 820.0f;
	}
	else if (ActiveActionIndex == 2)
	{
		TargetSpeed = SlowStalkSpeed;
		OrbitRadius = 700.0f;
	}
	else if (ActiveActionIndex == 3)
	{
		TargetSpeed = SprintChaseSpeed;
		OrbitRadius = 1150.0f;
	}
	else
	{
		return;
	}

	const float AngularRate = TargetSpeed / FMath::Max(250.0f, OrbitRadius);
	RoamAngleRad = FMath::Fmod(RoamAngleRad + AngularRate * DeltaTime, UE_TWO_PI);

	const FVector OrbitCenter = ShowcaseHomeLocation + FVector(-200.0f, 0.0f, 0.0f);
	const FVector DesiredLoc = OrbitCenter + FVector(
		FMath::Cos(RoamAngleRad) * OrbitRadius,
		FMath::Sin(RoamAngleRad) * OrbitRadius,
		0.0f);

	const FVector ToTarget = (DesiredLoc - GetActorLocation()).GetSafeNormal2D();
	if (!ToTarget.IsNearlyZero())
	{
		AddMovementInput(ToTarget, 1.0f);
	}
}

void APSTRexCharacter::UpdateFootstepShakes(float DeltaTime)
{
	float Interval = 0.0f;
	float ShakeStrength = 0.0f;
	if (ActiveActionIndex == 1)
	{
		Interval = 0.80f;
		ShakeStrength = 0.42f;
	}
	else if (ActiveActionIndex == 2)
	{
		Interval = 1.15f;
		ShakeStrength = 0.28f;
	}
	else if (ActiveActionIndex == 3)
	{
		Interval = 0.44f;
		ShakeStrength = 0.78f;
	}
	else
	{
		return;
	}

	FootstepShakeTimer -= DeltaTime;
	if (FootstepShakeTimer <= 0.0f)
	{
		FootstepShakeTimer = Interval;
		TriggerHeavyCameraShake(ShakeStrength, 0.26f);
	}
}

void APSTRexCharacter::UpdateActiveActionTransitions(float DeltaTime)
{
	if (PendingFollowupTimer < 0.0f)
	{
		return;
	}

	PendingFollowupTimer -= DeltaTime;
	if (PendingFollowupTimer > 0.0f)
	{
		return;
	}

	PendingFollowupTimer = -1.0f;

	if (ActiveActionIndex == 4 && AnimIdleInvestigateLoop)
	{
		PlayTRexAnim(AnimIdleInvestigateLoop, true, 1.0f);
	}
	else if (ActiveActionIndex == 5)
	{
		ScanCycleStep = (ScanCycleStep + 1) % 3;
		UAnimSequence* NextScan = AnimLookForward.Get();
		if (ScanCycleStep == 0 && AnimLookLeft)
		{
			NextScan = AnimLookLeft.Get();
		}
		else if (ScanCycleStep == 1 && AnimLookRight)
		{
			NextScan = AnimLookRight.Get();
		}
		if (NextScan)
		{
			PlayTRexAnim(NextScan, false, 1.0f);
			PendingFollowupTimer = FMath::Max(0.5f, NextScan->GetPlayLength() - 0.1f);
		}
	}
	else if (ActiveActionIndex == 8 && AnimHumanShake)
	{
		PlayTRexAnim(AnimHumanShake, false, 1.0f);
		TriggerHeavyCameraShake(1.05f, 0.85f);
	}
}

void APSTRexCharacter::UpdateSleepingAndCampingPose(float DeltaTime)
{
	BreathingElapsed += DeltaTime;

	if (ActiveActionIndex == 11)
	{
		// Gentle rhythmic sleeping breath expansion on the settled grounded resting pose
		if (USkeletalMeshComponent* SkelComp = GetMesh())
		{
			const float Breath = FMath::Sin(BreathingElapsed * 1.45f);
			const float ScaleZ = TRexMeshScale * (1.0f + 0.024f * Breath);
			const float ScaleXY = TRexMeshScale * (1.0f + 0.012f * Breath);
			SkelComp->SetRelativeScale3D(FVector(ScaleXY, ScaleXY, ScaleZ));
		}
	}
	else if (ActiveActionIndex == 10)
	{
		// Subtle predatory player tracking while holding low ambush stance
		if (UWorld* World = GetWorld())
		{
			if (APlayerController* PC = World->GetFirstPlayerController())
			{
				if (APawn* PlayerPawn = PC->GetPawn())
				{
					const FVector ToPlayer = (PlayerPawn->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
					if (!ToPlayer.IsNearlyZero())
					{
						const FRotator TargetRot(0.0f, ToPlayer.Rotation().Yaw, 0.0f);
						SetActorRotation(FMath::RInterpTo(GetActorRotation(), TargetRot, DeltaTime, 1.8f));
					}
				}
			}
		}
	}
}

void APSTRexCharacter::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	ActionElapsed += DeltaTime;
	UpdateActiveActionTransitions(DeltaTime);
	UpdateShowcaseRoaming(DeltaTime);
	UpdateFootstepShakes(DeltaTime);
	UpdateSleepingAndCampingPose(DeltaTime);
}
