#include "AI/PSTRexCharacter.h"

#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Components/CapsuleComponent.h"
#include "Components/PoseableMeshComponent.h"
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

	// Apex Ember 2025 T-Rex collider: ~5.20 m standing height, grounded cleanly on floor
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

	static ConstructorHelpers::FObjectFinder<USkeletalMesh> EmberMeshFinder(
		TEXT("/Game/Characters/TRexEmber/SK_TRex_Ember.SK_TRex_Ember"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> SkinMatFinder(
		TEXT("/Game/Characters/TRexEmber/M_TRex_Ember_Skin.M_TRex_Ember_Skin"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> EyeMatFinder(
		TEXT("/Game/Characters/TRexEmber/M_TRex_Ember_Eye.M_TRex_Ember_Eye"));

	// SK_TRex_Ember native bounds: Z=[-3.07..492.94] (496.0 cm), head faces +Y -> Yaw=-90 aligns head to +X
	const FVector MeshRelLoc(0.0f, 0.0f, -217.0f);
	const FRotator MeshRelRot(0.0f, -90.0f, 0.0f);
	const FVector MeshRelScale(TRexMeshScale);

	if (USkeletalMeshComponent* SkelComp = GetMesh())
	{
		SkelComp->SetRelativeLocation(MeshRelLoc);
		SkelComp->SetRelativeRotation(MeshRelRot);
		SkelComp->SetRelativeScale3D(MeshRelScale);
		SkelComp->SetAnimationMode(EAnimationMode::AnimationSingleNode);
		SkelComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		SkelComp->SetCastShadow(true);

		if (EmberMeshFinder.Succeeded())
		{
			SkelComp->SetSkeletalMesh(EmberMeshFinder.Object);
		}
		if (SkinMatFinder.Succeeded())
		{
			SkelComp->SetMaterial(0, SkinMatFinder.Object);
		}
		if (EyeMatFinder.Succeeded())
		{
			SkelComp->SetMaterial(1, EyeMatFinder.Object);
		}
	}

	// Dedicated UPoseableMeshComponent for procedural poses (Curled Sleep, Sniff, Car Peek, Stomp, Wake-Up)
	PoseMesh = CreateDefaultSubobject<UPoseableMeshComponent>(TEXT("PoseMesh"));
	PoseMesh->SetupAttachment(GetCapsuleComponent());
	PoseMesh->SetRelativeLocation(MeshRelLoc);
	PoseMesh->SetRelativeRotation(MeshRelRot);
	PoseMesh->SetRelativeScale3D(MeshRelScale);
	PoseMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PoseMesh->SetCastShadow(true);
	PoseMesh->SetVisibility(false);
	if (EmberMeshFinder.Succeeded())
	{
		PoseMesh->SetSkinnedAssetAndUpdate(EmberMeshFinder.Object);
	}
	if (SkinMatFinder.Succeeded())
	{
		PoseMesh->SetMaterial(0, SkinMatFinder.Object);
	}
	if (EyeMatFinder.Succeeded())
	{
		PoseMesh->SetMaterial(1, EyeMatFinder.Object);
	}
}

void APSTRexCharacter::BeginPlay()
{
	Super::BeginPlay();

	ShowcaseHomeLocation = GetActorLocation();
	bHasHomeLocation = true;

	EnsureAnimationsLoaded();
	CalibrateStrideSpeeds();
	TriggerShowcaseAction(ActiveActionIndex);
}

void APSTRexCharacter::EnsureAnimationsLoaded()
{
	if (bAnimationsLoaded)
	{
		return;
	}

	auto LoadEmberAnim = [](const TCHAR* AssetName) -> UAnimSequence*
	{
		const FString FullPath = FString::Printf(
			TEXT("/Game/Characters/TRexEmber/Animations/Anim_TRexEmber_%s.Anim_TRexEmber_%s"),
			AssetName, AssetName);
		return LoadObject<UAnimSequence>(nullptr, *FullPath);
	};

	AnimWalkLoop            = LoadEmberAnim(TEXT("walk_loop"));
	AnimWalkSlowLoop        = LoadEmberAnim(TEXT("walk_slow_loop"));
	AnimWalkHeadLow         = LoadEmberAnim(TEXT("walk_head_low"));
	AnimSprintLoop          = LoadEmberAnim(TEXT("sprint_loop"));
	AnimSprintHeadLeft      = LoadEmberAnim(TEXT("sprint_head_left"));
	AnimSprintHeadRight     = LoadEmberAnim(TEXT("sprint_head_right"));
	AnimIdleInvestigate     = LoadEmberAnim(TEXT("idle_investigate"));
	AnimIdleInvestigateLoop = LoadEmberAnim(TEXT("idle_investigate_loop"));
	AnimLookForward         = LoadEmberAnim(TEXT("look_forward"));
	AnimLookLeft            = LoadEmberAnim(TEXT("look_left"));
	AnimLookRight           = LoadEmberAnim(TEXT("look_right"));
	AnimRoar                = LoadEmberAnim(TEXT("ROAR"));
	AnimBigRoarStep         = LoadEmberAnim(TEXT("Big_roar_step"));
	AnimChaseBite           = LoadEmberAnim(TEXT("chase_bite"));
	AnimWalkBite            = LoadEmberAnim(TEXT("walk_bite"));
	AnimHumanBite           = LoadEmberAnim(TEXT("human_bite"));
	AnimHumanShake          = LoadEmberAnim(TEXT("human_shake"));
	AnimHumanKill           = LoadEmberAnim(TEXT("human_kill"));
	AnimRunHeadButtRight    = LoadEmberAnim(TEXT("run_head_butt_right"));
	AnimHeadButtLeft        = LoadEmberAnim(TEXT("head_butt_left"));
	AnimStunned             = LoadEmberAnim(TEXT("stunned"));
	AnimHitHead1            = LoadEmberAnim(TEXT("hit_head_1"));
	AnimTurn90Left          = LoadEmberAnim(TEXT("turn_90_left"));
	AnimTurn90Right         = LoadEmberAnim(TEXT("turn_90_right"));
	AnimStepBack            = LoadEmberAnim(TEXT("step_back"));

	bAnimationsLoaded = true;
}

void APSTRexCharacter::CalibrateStrideSpeeds()
{
	if (bStrideCalibrated)
	{
		return;
	}
	bStrideCalibrated = true;

	USkeletalMeshComponent* SkelComp = GetMesh();
	if (!SkelComp)
	{
		return;
	}

	auto MeasureClipGroundSpeed = [this, SkelComp](UAnimSequence* Seq, float FallbackSpeed) -> float
	{
		if (!Seq)
		{
			return FallbackSpeed;
		}
		const float Dur = Seq->GetPlayLength();
		if (Dur <= 0.1f)
		{
			return FallbackSpeed;
		}

		SkelComp->SetAnimationMode(EAnimationMode::AnimationSingleNode);
		SkelComp->PlayAnimation(Seq, false);
		UAnimSingleNodeInstance* SingleNode = SkelComp->GetSingleNodeInstance();
		if (!SingleNode)
		{
			return FallbackSpeed;
		}

		float MinY = FLT_MAX;
		float MaxY = -FLT_MAX;
		constexpr int32 NumSamples = 20;
		for (int32 i = 0; i < NumSamples; ++i)
		{
			const float T = Dur * (static_cast<float>(i) / static_cast<float>(NumSamples));
			SingleNode->SetPosition(T, false);
			SkelComp->TickAnimation(0.0f, false);
			SkelComp->RefreshBoneTransforms();
			const FVector FootCS = SkelComp->GetBoneLocation(FName(TEXT("def_foot_joint_L")), EBoneSpaces::ComponentSpace);
			MinY = FMath::Min(MinY, FootCS.Y);
			MaxY = FMath::Max(MaxY, FootCS.Y);
		}

		const float SingleFootSweep = FMath::Max(0.0f, MaxY - MinY) * TRexMeshScale;
		if (SingleFootSweep < 30.0f)
		{
			return FallbackSpeed;
		}

		// Two alternating steps per full walk/sprint cycle -> distance = 2 * single-foot sweep
		const float Measured = (SingleFootSweep * 2.0f) / Dur;
		return FMath::Clamp(Measured, 80.0f, 760.0f);
	};

	RefWalkSpeed   = MeasureClipGroundSpeed(AnimWalkLoop, 195.0f);
	RefStalkSpeed  = MeasureClipGroundSpeed(AnimWalkHeadLow, 135.0f);
	RefSprintSpeed = MeasureClipGroundSpeed(AnimSprintLoop, 485.0f);

	PatrolWalkSpeed  = RefWalkSpeed;
	SlowStalkSpeed   = RefStalkSpeed;
	SprintChaseSpeed = RefSprintSpeed;

	UE_LOG(LogTemp, Log, TEXT("[PSTRexCharacter] Calibrated zero-skate stride speeds @ %.2fx: Walk=%.1f, Stalk=%.1f, Sprint=%.1f cm/s"),
		TRexMeshScale, RefWalkSpeed, RefStalkSpeed, RefSprintSpeed);
}

void APSTRexCharacter::SetUseProceduralPoseMesh(bool bUsePoseMesh)
{
	bUsingPoseMesh = bUsePoseMesh;
	if (USkeletalMeshComponent* SkelComp = GetMesh())
	{
		SkelComp->SetVisibility(!bUsePoseMesh, true);
	}
	if (PoseMesh)
	{
		PoseMesh->SetVisibility(bUsePoseMesh, true);
	}
}

void APSTRexCharacter::PlayTRexAnim(UAnimSequence* Seq, bool bLooping, float PlayRate)
{
	SetUseProceduralPoseMesh(false);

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
	case 1:  return TEXT("Patrol Walk (Zero-Skate)");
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
	case 11: return TEXT("Sleeping / Resting (Curled Flat)");
	case 12: return TEXT("Ground & Air Sniffing");
	case 13: return TEXT("Curious Cover / Car Peek");
	case 14: return TEXT("Territorial Foot-Stomp & Growl");
	case 15: return TEXT("Sleep -> Wake-Up Stand & Roar");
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
	CalibrateStrideSpeeds();

	ActiveActionIndex = ActionIndex;
	ActionElapsed = 0.0f;
	PendingFollowupTimer = -1.0f;
	FootstepShakeTimer = 0.35f;
	bStompImpactFired = false;
	bWakeRoarTriggered = false;
	ActionVariantToggle = (ActionVariantToggle + 1) % 2;

	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
	{
		MoveComp->StopMovementImmediately();
	}

	switch (ActionIndex)
	{
	case 1: // Patrol Walk (stride-synced)
		if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
		{
			MoveComp->MaxWalkSpeed = PatrolWalkSpeed;
		}
		PlayTRexAnim(AnimWalkLoop ? AnimWalkLoop.Get() : AnimWalkSlowLoop.Get(), true, 1.0f);
		break;

	case 2: // Slow Stalk / Low-Head Patrol (stride-synced)
		if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
		{
			MoveComp->MaxWalkSpeed = SlowStalkSpeed;
		}
		PlayTRexAnim(AnimWalkHeadLow ? AnimWalkHeadLow.Get() : AnimWalkSlowLoop.Get(), true, 1.0f);
		break;

	case 3: // Sprint / Chase Run (stride-synced)
		if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
		{
			MoveComp->MaxWalkSpeed = SprintChaseSpeed;
		}
		PlayTRexAnim(AnimSprintLoop ? AnimSprintLoop.Get() : AnimWalkLoop.Get(), true, 1.0f);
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

	case 11: // [=] Sleeping / Resting — TRUE Grounded Curled-Up Flat Sleep Pose!
		SetUseProceduralPoseMesh(true);
		ApplyCurledSleepPose(1.0f, 0.0f, 0.0f);
		break;

	case 12: // [U] Ground & Air Sniffing
		SetUseProceduralPoseMesh(true);
		ApplySniffTrailPose(0.0f);
		break;

	case 13: // [I] Curious Cover / Car Peek
		SetUseProceduralPoseMesh(true);
		ApplyCuriousCarPeekPose(0.0f);
		break;

	case 14: // [O] Territorial Foot-Stomp & Warning Growl
		SetUseProceduralPoseMesh(true);
		ApplyTerritorialStompPose(0.0f);
		break;

	case 15: // [P] Sleep -> Wake-Up Stand & Roar
		SetUseProceduralPoseMesh(true);
		ApplyCurledSleepPose(1.0f, 0.0f, 0.0f);
		break;

	default:
		PlayTRexAnim(AnimWalkLoop, true, 1.0f);
		break;
	}
}

void APSTRexCharacter::ResetPoseMeshToReference()
{
	if (!PoseMesh || !PoseMesh->GetSkinnedAsset())
	{
		return;
	}
	const FReferenceSkeleton& RefSkel = PoseMesh->GetSkinnedAsset()->GetRefSkeleton();
	PoseMesh->BoneSpaceTransforms = RefSkel.GetRefBonePose();
	PoseMesh->MarkRefreshTransformDirty();
	PoseMesh->RefreshBoneTransforms();
}

void APSTRexCharacter::AddLocalBoneRotation(const FName& BoneName, const FRotator& DeltaRot)
{
	if (!PoseMesh)
	{
		return;
	}
	const int32 BoneIdx = PoseMesh->GetBoneIndex(BoneName);
	if (BoneIdx == INDEX_NONE)
	{
		return;
	}
	FTransform CurCS = PoseMesh->GetBoneTransformByName(BoneName, EBoneSpaces::ComponentSpace);
	const FQuat DeltaQ = DeltaRot.Quaternion();
	CurCS.SetRotation(DeltaQ * CurCS.GetRotation());
	PoseMesh->SetBoneTransformByName(BoneName, CurCS, EBoneSpaces::ComponentSpace);
}

void APSTRexCharacter::AddLocalBoneOffset(const FName& BoneName, const FVector& DeltaLoc)
{
	if (!PoseMesh)
	{
		return;
	}
	const int32 BoneIdx = PoseMesh->GetBoneIndex(BoneName);
	if (BoneIdx == INDEX_NONE)
	{
		return;
	}
	FTransform CurCS = PoseMesh->GetBoneTransformByName(BoneName, EBoneSpaces::ComponentSpace);
	CurCS.SetLocation(CurCS.GetLocation() + DeltaLoc);
	PoseMesh->SetBoneTransformByName(BoneName, CurCS, EBoneSpaces::ComponentSpace);
}

void APSTRexCharacter::ApplyCurledSleepPose(float SleepAlpha, float BreathPhase, float BellyShiftDeg)
{
	if (!PoseMesh || !PoseMesh->GetSkinnedAsset())
	{
		return;
	}

	ResetPoseMeshToReference();
	const float A = FMath::Clamp(SleepAlpha, 0.0f, 1.0f);

	// 1. Drop pelvis flat to the ground (native def_c_hips_joint Z=355 -> drop -255 cm so belly/hips rest on floor!)
	//    and roll body onto its side/belly with slow periodic belly-shift oscillation
	const FName HipsBone(TEXT("def_c_hips_joint"));
	if (PoseMesh->GetBoneIndex(HipsBone) != INDEX_NONE)
	{
		FTransform HipsCS = PoseMesh->GetBoneTransformByName(HipsBone, EBoneSpaces::ComponentSpace);
		HipsCS.SetLocation(HipsCS.GetLocation() + FVector(0.0f, 0.0f, -255.0f * A));
		const FQuat SideRollQ(FVector(0.0f, 1.0f, 0.0f), FMath::DegreesToRadians((62.0f + BellyShiftDeg) * A));
		const FQuat SlightPitchQ(FVector(1.0f, 0.0f, 0.0f), FMath::DegreesToRadians(-10.0f * A));
		HipsCS.SetRotation(SideRollQ * SlightPitchQ * HipsCS.GetRotation());
		PoseMesh->SetBoneTransformByName(HipsBone, HipsCS, EBoneSpaces::ComponentSpace);
		PoseMesh->RefreshBoneTransforms();
	}

	// Helper to curl a chain hierarchically around each bone's updated component-space pivot
	auto RotateChain = [this](const TArray<FName>& Bones, float YawPerBoneDeg, float PitchPerBoneDeg, float RollPerBoneDeg)
	{
		for (const FName& BN : Bones)
		{
			if (PoseMesh->GetBoneIndex(BN) == INDEX_NONE)
			{
				continue;
			}
			FTransform B = PoseMesh->GetBoneTransformByName(BN, EBoneSpaces::ComponentSpace);
			const FQuat QY(FVector(0.0f, 0.0f, 1.0f), FMath::DegreesToRadians(YawPerBoneDeg));
			const FQuat QX(FVector(1.0f, 0.0f, 0.0f), FMath::DegreesToRadians(PitchPerBoneDeg));
			const FQuat QZ(FVector(0.0f, 1.0f, 0.0f), FMath::DegreesToRadians(RollPerBoneDeg));
			B.SetRotation(QY * QX * QZ * B.GetRotation());
			PoseMesh->SetBoneTransformByName(BN, B, EBoneSpaces::ComponentSpace);
			PoseMesh->RefreshBoneTransforms();
		}
	};

	// 2. Curl spine & neck into a natural sleeping C-arc with head resting flat on the floor
	RotateChain(
		{ FName(TEXT("def_c_spine1_joint")), FName(TEXT("def_c_spine2_joint")), FName(TEXT("def_c_spine3_joint")), FName(TEXT("def_c_chest_joint")) },
		8.0f * A, -4.0f * A, 0.0f);
	RotateChain(
		{ FName(TEXT("def_c_neck1_joint")), FName(TEXT("def_c_neck2_joint")), FName(TEXT("def_c_neck3_joint")), FName(TEXT("def_c_neck4_joint")) },
		11.0f * A, -7.0f * A, -6.0f * A);
	RotateChain({ FName(TEXT("def_c_head_joint")) }, 10.0f * A, -12.0f * A, -18.0f * A);

	// 3. Curl tail smoothly around the body along the floor
	RotateChain(
		{
			FName(TEXT("def_c_tail1_joint")), FName(TEXT("def_c_tail2_joint")), FName(TEXT("def_c_tail3_joint")),
			FName(TEXT("def_c_tail4_joint")), FName(TEXT("def_c_tail5_joint")), FName(TEXT("def_c_tail6_joint")),
			FName(TEXT("def_c_tail7_joint")), FName(TEXT("def_c_tail8_joint")), FName(TEXT("def_c_tail9_joint")),
		},
		12.5f * A, -2.5f * A, 0.0f);

	// 4. Fold both hind legs comfortably tucked underneath the resting body
	RotateChain({ FName(TEXT("bip_hip_l")), FName(TEXT("bip_hip_r")) }, 0.0f, 58.0f * A, 0.0f);
	RotateChain({ FName(TEXT("bip_knee_l")), FName(TEXT("bip_knee_r")) }, 0.0f, -88.0f * A, 0.0f);
	RotateChain({ FName(TEXT("def_horselink_joint_L")), FName(TEXT("def_horselink_joint_R")) }, 0.0f, 68.0f * A, 0.0f);

	// 5. Slow deep rhythmic breathing on def_c_chestBreath_joint & ribcage breath joints
	const float Breath = FMath::Sin(BreathPhase);
	for (const TCHAR* BreathBoneStr : { TEXT("def_c_chestBreath_joint"), TEXT("def_chestBreath_joint_L"), TEXT("def_chestBreath_joint_R") })
	{
		const FName BN(BreathBoneStr);
		if (PoseMesh->GetBoneIndex(BN) != INDEX_NONE)
		{
			FTransform B = PoseMesh->GetBoneTransformByName(BN, EBoneSpaces::ComponentSpace);
			B.SetScale3D(FVector(1.0f + 0.08f * Breath * A));
			PoseMesh->SetBoneTransformByName(BN, B, EBoneSpaces::ComponentSpace);
		}
	}

	PoseMesh->MarkRefreshTransformDirty();
	PoseMesh->RefreshBoneTransforms();
}

void APSTRexCharacter::ApplySniffTrailPose(float Elapsed)
{
	if (!PoseMesh || !PoseMesh->GetSkinnedAsset())
	{
		return;
	}
	ResetPoseMeshToReference();

	// Alternate between low ground-trail sniffing and mid-air scent-catching every ~3.6s
	const float ModeBlend = 0.5f + 0.5f * FMath::Sin(Elapsed * 0.85f);
	const float SniffBob = FMath::Sin(Elapsed * 14.0f) * 3.5f;
	const float SweepYaw = FMath::Sin(Elapsed * 1.35f) * 16.0f;

	auto RotBone = [this](const TCHAR* Name, float PitchDeg, float YawDeg, float RollDeg)
	{
		const FName BN(Name);
		if (PoseMesh->GetBoneIndex(BN) == INDEX_NONE) return;
		FTransform B = PoseMesh->GetBoneTransformByName(BN, EBoneSpaces::ComponentSpace);
		const FQuat Q = FQuat(FVector(0, 0, 1), FMath::DegreesToRadians(YawDeg))
			* FQuat(FVector(1, 0, 0), FMath::DegreesToRadians(PitchDeg))
			* FQuat(FVector(0, 1, 0), FMath::DegreesToRadians(RollDeg));
		B.SetRotation(Q * B.GetRotation());
		PoseMesh->SetBoneTransformByName(BN, B, EBoneSpaces::ComponentSpace);
	};

	const float LowPitch = FMath::Lerp(-14.0f, 6.0f, ModeBlend);
	RotBone(TEXT("def_c_spine1_joint"), LowPitch * 0.4f, SweepYaw * 0.25f, 0.0f);
	RotBone(TEXT("def_c_spine2_joint"), LowPitch * 0.4f, SweepYaw * 0.25f, 0.0f);
	RotBone(TEXT("def_c_neck1_joint"),  LowPitch * 0.6f, SweepYaw * 0.45f, 0.0f);
	RotBone(TEXT("def_c_neck2_joint"),  LowPitch * 0.5f, SweepYaw * 0.35f, 0.0f);
	RotBone(TEXT("def_c_neck3_joint"),  LowPitch * 0.4f + SniffBob * 0.5f, SweepYaw * 0.25f, 0.0f);
	RotBone(TEXT("def_c_head_joint"),   SniffBob, SweepYaw * 0.2f, FMath::Sin(Elapsed * 1.1f) * 6.0f);
	RotBone(TEXT("def_c_jaw_joint"),    -4.0f - FMath::Abs(SniffBob) * 0.6f, 0.0f, 0.0f);

	PoseMesh->MarkRefreshTransformDirty();
	PoseMesh->RefreshBoneTransforms();
}

void APSTRexCharacter::ApplyCuriousCarPeekPose(float Elapsed)
{
	if (!PoseMesh || !PoseMesh->GetSkinnedAsset())
	{
		return;
	}
	ResetPoseMeshToReference();

	// Smoothly shift head tilt between +36 deg (left amber eye peering) and -36 deg (right eye peering)
	const float SideSign = FMath::Sin(Elapsed * 0.95f);
	const float SkullRoll = SideSign * 36.0f;
	const float NeckYaw = SideSign * 14.0f;
	const float MicroBreath = FMath::Sin(Elapsed * 2.2f) * 1.8f;

	auto RotBone = [this](const TCHAR* Name, float PitchDeg, float YawDeg, float RollDeg)
	{
		const FName BN(Name);
		if (PoseMesh->GetBoneIndex(BN) == INDEX_NONE) return;
		FTransform B = PoseMesh->GetBoneTransformByName(BN, EBoneSpaces::ComponentSpace);
		const FQuat Q = FQuat(FVector(0, 0, 1), FMath::DegreesToRadians(YawDeg))
			* FQuat(FVector(1, 0, 0), FMath::DegreesToRadians(PitchDeg))
			* FQuat(FVector(0, 1, 0), FMath::DegreesToRadians(RollDeg));
		B.SetRotation(Q * B.GetRotation());
		PoseMesh->SetBoneTransformByName(BN, B, EBoneSpaces::ComponentSpace);
	};

	// Lower pelvis & crouch slightly to peer intently at vehicle/cover window height
	AddLocalBoneOffset(FName(TEXT("def_c_hips_joint")), FVector(0.0f, 0.0f, -65.0f));
	RotBone(TEXT("bip_hip_l"), 22.0f, 0.0f, 0.0f);
	RotBone(TEXT("bip_hip_r"), 22.0f, 0.0f, 0.0f);
	RotBone(TEXT("bip_knee_l"), -32.0f, 0.0f, 0.0f);
	RotBone(TEXT("bip_knee_r"), -32.0f, 0.0f, 0.0f);

	RotBone(TEXT("def_c_spine2_joint"), -10.0f, NeckYaw * 0.3f, 0.0f);
	RotBone(TEXT("def_c_neck1_joint"),  -12.0f, NeckYaw * 0.4f, SkullRoll * 0.25f);
	RotBone(TEXT("def_c_neck3_joint"),  -8.0f + MicroBreath, NeckYaw * 0.35f, SkullRoll * 0.35f);
	RotBone(TEXT("def_c_head_joint"),   6.0f + MicroBreath, NeckYaw * 0.25f, SkullRoll * 0.65f);

	PoseMesh->MarkRefreshTransformDirty();
	PoseMesh->RefreshBoneTransforms();
}

void APSTRexCharacter::ApplyTerritorialStompPose(float Elapsed)
{
	if (!PoseMesh || !PoseMesh->GetSkinnedAsset())
	{
		return;
	}
	ResetPoseMeshToReference();

	// 2.4s repeating territorial stomp cycle: 0..0.7s leg raise, 0.7..0.95s heavy slam impact, 0.95..2.4s aggressive warning growl
	const float CycleT = FMath::Fmod(Elapsed, 2.4f);
	float LegLift = 0.0f;
	float WarningThrust = 0.0f;
	if (CycleT < 0.70f)
	{
		LegLift = FMath::Sin((CycleT / 0.70f) * PI * 0.5f);
		bStompImpactFired = false;
	}
	else if (CycleT < 0.95f)
	{
		LegLift = 1.0f - ((CycleT - 0.70f) / 0.25f);
		WarningThrust = (CycleT - 0.70f) / 0.25f;
	}
	else
	{
		if (!bStompImpactFired)
		{
			bStompImpactFired = true;
			TriggerHeavyCameraShake(1.35f, 0.65f);
		}
		WarningThrust = FMath::Clamp(1.0f - ((CycleT - 0.95f) / 1.45f), 0.0f, 1.0f);
	}

	auto RotBone = [this](const TCHAR* Name, float PitchDeg, float YawDeg, float RollDeg)
	{
		const FName BN(Name);
		if (PoseMesh->GetBoneIndex(BN) == INDEX_NONE) return;
		FTransform B = PoseMesh->GetBoneTransformByName(BN, EBoneSpaces::ComponentSpace);
		const FQuat Q = FQuat(FVector(0, 0, 1), FMath::DegreesToRadians(YawDeg))
			* FQuat(FVector(1, 0, 0), FMath::DegreesToRadians(PitchDeg))
			* FQuat(FVector(0, 1, 0), FMath::DegreesToRadians(RollDeg));
		B.SetRotation(Q * B.GetRotation());
		PoseMesh->SetBoneTransformByName(BN, B, EBoneSpaces::ComponentSpace);
	};

	RotBone(TEXT("bip_hip_r"),  48.0f * LegLift, 0.0f, 0.0f);
	RotBone(TEXT("bip_knee_r"), -55.0f * LegLift, 0.0f, 0.0f);
	RotBone(TEXT("def_c_spine2_joint"), -14.0f * WarningThrust, 0.0f, 0.0f);
	RotBone(TEXT("def_c_neck2_joint"),  -10.0f * WarningThrust, 0.0f, 0.0f);
	RotBone(TEXT("def_c_head_joint"),   12.0f * WarningThrust, 0.0f, 0.0f);
	RotBone(TEXT("def_c_jaw_joint"),    -34.0f * WarningThrust, 0.0f, 0.0f);

	PoseMesh->MarkRefreshTransformDirty();
	PoseMesh->RefreshBoneTransforms();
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

void APSTRexCharacter::UpdateStridePlayRateSync()
{
	if (bUsingPoseMesh || bWalkInPlace)
	{
		return;
	}

	float ClipRefSpeed = 0.0f;
	if (ActiveActionIndex == 1)
	{
		ClipRefSpeed = RefWalkSpeed;
	}
	else if (ActiveActionIndex == 2)
	{
		ClipRefSpeed = RefStalkSpeed;
	}
	else if (ActiveActionIndex == 3)
	{
		ClipRefSpeed = RefSprintSpeed;
	}
	else
	{
		return;
	}

	if (USkeletalMeshComponent* SkelComp = GetMesh())
	{
		const float CurrentSpeed2D = GetVelocity().Size2D();
		if (CurrentSpeed2D > 10.0f && ClipRefSpeed > 10.0f)
		{
			const float SyncedRate = FMath::Clamp(CurrentSpeed2D / ClipRefSpeed, 0.35f, 1.85f);
			SkelComp->SetPlayRate(SyncedRate);
		}
	}
}

void APSTRexCharacter::UpdateFootstepShakes(float DeltaTime)
{
	float Interval = 0.0f;
	float ShakeStrength = 0.0f;
	if (ActiveActionIndex == 1)
	{
		Interval = 0.85f;
		ShakeStrength = 0.42f;
	}
	else if (ActiveActionIndex == 2)
	{
		Interval = 1.20f;
		ShakeStrength = 0.28f;
	}
	else if (ActiveActionIndex == 3)
	{
		Interval = 0.46f;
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

void APSTRexCharacter::UpdateProceduralBehaviors(float DeltaTime)
{
	BreathingElapsed += DeltaTime;

	if (ActiveActionIndex == 11)
	{
		// Grounded Curled Sleep: slow deep breathing + gentle occasional belly-shift every ~14s
		const float BellyShiftDeg = FMath::Sin(BreathingElapsed * (UE_TWO_PI / 14.0f)) * 10.0f;
		ApplyCurledSleepPose(1.0f, BreathingElapsed * 1.35f, BellyShiftDeg);
	}
	else if (ActiveActionIndex == 12)
	{
		ApplySniffTrailPose(ActionElapsed);
	}
	else if (ActiveActionIndex == 13)
	{
		ApplyCuriousCarPeekPose(ActionElapsed);
	}
	else if (ActiveActionIndex == 14)
	{
		ApplyTerritorialStompPose(ActionElapsed);
	}
	else if (ActiveActionIndex == 15)
	{
		// [P] Sleep -> Wake-Up Stand & Roar (2.6s rise from curled sleep -> full apex ROAR!)
		if (ActionElapsed < 2.6f)
		{
			const float T = FMath::Clamp(ActionElapsed / 2.6f, 0.0f, 1.0f);
			const float SmoothSleepAlpha = 1.0f - (T * T * (3.0f - 2.0f * T));
			ApplyCurledSleepPose(SmoothSleepAlpha, BreathingElapsed * 1.8f, 0.0f);
		}
		else if (!bWakeRoarTriggered)
		{
			bWakeRoarTriggered = true;
			PlayTRexAnim(AnimRoar ? AnimRoar.Get() : AnimBigRoarStep.Get(), false, 1.0f);
			TriggerHeavyCameraShake(1.25f, 1.35f);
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
	UpdateStridePlayRateSync();
	UpdateFootstepShakes(DeltaTime);
	UpdateProceduralBehaviors(DeltaTime);
}
