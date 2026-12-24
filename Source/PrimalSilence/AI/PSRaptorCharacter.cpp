#include "AI/PSRaptorCharacter.h"

#include "AI/PSEQSHelper.h"
#include "AI/PSRaptorAIController.h"
#include "Components/AudioComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/PSAudioHelper.h"
#include "Core/PSGameMode.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SkinnedAsset.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Player/PSPlayerCharacter.h"
#include "Player/PSVisibilityComponent.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"

APSRaptorCharacter::APSRaptorCharacter()
{
	PrimaryActorTick.bCanEverTick = true;

	AIControllerClass = APSRaptorAIController::StaticClass();
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;

	GetCapsuleComponent()->InitCapsuleSize(48.f, 105.f);

	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;

	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
	{
		MoveComp->bOrientRotationToMovement = true;
		MoveComp->RotationRate = FRotator(0.f, 540.f, 0.f);
		MoveComp->MaxWalkSpeed = PatrolSpeed;
		MoveComp->MaxAcceleration = 1800.f;
		MoveComp->BrakingDecelerationWalking = 1400.f;
		MoveComp->bUseControllerDesiredRotation = false;
	}

	BuildProxyGeometry();
	SetupIndoraptorMesh();
}

void APSRaptorCharacter::SetupIndoraptorMesh()
{
	// Pivot grounded at the bottom of the capsule (-105cm) in standard Actor space (+X Forward, +Y Right, +Z Up).
	const float CapsuleHalfHeight = GetCapsuleComponent() ? GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight() : 105.f;

	IndoraptorPivot = CreateDefaultSubobject<USceneComponent>(TEXT("IndoraptorPivot"));
	IndoraptorPivot->SetupAttachment(GetRootComponent());
	IndoraptorPivot->SetRelativeLocation(FVector(0.f, 0.f, -CapsuleHalfHeight));

	IndoraptorPoseableMesh = CreateDefaultSubobject<UPoseableMeshComponent>(TEXT("IndoraptorPoseableMesh"));
	IndoraptorPoseableMesh->SetupAttachment(IndoraptorPivot);
	IndoraptorPoseableMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	IndoraptorPoseableMesh->SetGenerateOverlapEvents(false);
	IndoraptorPoseableMesh->SetCastShadow(true);

	IndoraptorEyesMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("IndoraptorEyesMesh"));
	IndoraptorEyesMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	IndoraptorEyesMesh->SetGenerateOverlapEvents(false);
	IndoraptorEyesMesh->SetCastShadow(false);

	// Mouth-light bug fix: permanently disable EyeGlowLight so no point light illuminates the inside of the mouth/teeth.
	// Only the subtle emissive amber eyes on Object_180 (M_Indoraptor_Eyes) should glow.
	if (EyeGlowLight)
	{
		EyeGlowLight->SetIntensity(0.f);
		EyeGlowLight->SetVisibility(false, false);
		EyeGlowLight->SetHiddenInGame(true);
		EyeGlowLight->SetActive(false);
	}

	static ConstructorHelpers::FObjectFinder<USkeletalMesh> BodyMeshFinder(
		TEXT("/Game/Characters/Indoraptor/indoraptor_jwe/SkeletalMeshes/Object_178.Object_178"));
	static ConstructorHelpers::FObjectFinder<USkeletalMesh> EyesMeshFinder(
		TEXT("/Game/Characters/Indoraptor/indoraptor_jwe/SkeletalMeshes/Object_180.Object_180"));

	USkeletalMeshComponent* DefaultMeshComp = GetMesh();
	if (DefaultMeshComp)
	{
		// Hide ACharacter's default mesh so we never double-render alongside IndoraptorPoseableMesh.
		DefaultMeshComp->SetVisibility(false, false);
		DefaultMeshComp->SetHiddenInGame(true);
		DefaultMeshComp->SetCastShadow(false);
		DefaultMeshComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		DefaultMeshComp->SetComponentTickEnabled(false);
	}

	if (BodyMeshFinder.Succeeded() && BodyMeshFinder.Object && IndoraptorPoseableMesh)
	{
		bHasIndoraptorMesh = true;

		// Imported GLB SkeletalMesh local axes: +Z = snout forward, -Y = up (height 122.22cm), +X = left, -X = right.
		// FRotator(0, -90, 90) maps local +Z -> Actor +X, local -Y -> Actor +Z, local +X -> Actor -Y (det = +1).
		IndoraptorPoseableMesh->SetSkinnedAssetAndUpdate(BodyMeshFinder.Object, true);
		IndoraptorPoseableMesh->SetRelativeLocation(FVector::ZeroVector);
		IndoraptorPoseableMesh->SetRelativeRotation(FRotator(0.f, -90.f, 90.f));
		IndoraptorPoseableMesh->SetRelativeScale3D(FVector(IndoraptorMeshScale));
		IndoraptorPoseableMesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;

		IndoraptorEyesMesh->SetupAttachment(IndoraptorPoseableMesh);
		IndoraptorEyesMesh->SetRelativeLocation(FVector::ZeroVector);
		IndoraptorEyesMesh->SetRelativeRotation(FRotator::ZeroRotator);
		IndoraptorEyesMesh->SetRelativeScale3D(FVector::OneVector);
		if (EyesMeshFinder.Succeeded() && EyesMeshFinder.Object)
		{
			IndoraptorEyesMesh->SetSkeletalMesh(EyesMeshFinder.Object);
			IndoraptorEyesMesh->SetLeaderPoseComponent(IndoraptorPoseableMesh);
		}
		else
		{
			IndoraptorEyesMesh->SetVisibility(false, false);
			IndoraptorEyesMesh->SetHiddenInGame(true);
		}

		HideProxyGeometry();
	}
	else
	{
		IndoraptorPoseableMesh->SetVisibility(false, false);
		IndoraptorPoseableMesh->SetHiddenInGame(true);
		IndoraptorEyesMesh->SetupAttachment(IndoraptorPivot);
		IndoraptorEyesMesh->SetVisibility(false, false);
		IndoraptorEyesMesh->SetHiddenInGame(true);
	}
}

void APSRaptorCharacter::HideProxyGeometry()
{
	auto HideMesh = [](UStaticMeshComponent* Comp)
	{
		if (Comp)
		{
			Comp->SetVisibility(false, false);
			Comp->SetHiddenInGame(true);
			Comp->SetCastShadow(false);
			Comp->SetComponentTickEnabled(false);
		}
	};

	HideMesh(TorsoMesh);
	HideMesh(TailBaseMesh);
	HideMesh(TailTipMesh);
	HideMesh(LeftLegMesh);
	HideMesh(RightLegMesh);
	HideMesh(NeckMesh);
	HideMesh(HeadMesh);
	HideMesh(SnoutMesh);
	HideMesh(LeftEyeMesh);
	HideMesh(RightEyeMesh);
}

void APSRaptorCharacter::BuildProxyGeometry()
{
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMeshFinder(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereMeshFinder(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderMeshFinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));

	UStaticMesh* CubeMesh = CubeMeshFinder.Succeeded() ? CubeMeshFinder.Object : nullptr;
	UStaticMesh* SphereMesh = SphereMeshFinder.Succeeded() ? SphereMeshFinder.Object : nullptr;
	UStaticMesh* CylinderMesh = CylinderMeshFinder.Succeeded() ? CylinderMeshFinder.Object : nullptr;

	auto ConfigureProxyMesh = [](UStaticMeshComponent* MeshComp, UStaticMesh* Asset)
	{
		if (!MeshComp)
		{
			return;
		}
		if (Asset)
		{
			MeshComp->SetStaticMesh(Asset);
		}
		MeshComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		MeshComp->SetGenerateOverlapEvents(false);
		MeshComp->SetCastShadow(true);
	};

	BodyRoot = CreateDefaultSubobject<USceneComponent>(TEXT("BodyRoot"));
	BodyRoot->SetupAttachment(GetRootComponent());
	BodyRoot->SetRelativeLocation(FVector(0.f, 0.f, -20.f));

	// Elongated dark-grey torso
	TorsoMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TorsoMesh"));
	TorsoMesh->SetupAttachment(BodyRoot);
	TorsoMesh->SetRelativeLocation(FVector(0.f, 0.f, 22.f));
	TorsoMesh->SetRelativeRotation(FRotator(-6.f, 0.f, 0.f));
	TorsoMesh->SetRelativeScale3D(FVector(1.15f, 0.42f, 0.46f));
	ConfigureProxyMesh(TorsoMesh, CubeMesh);

	// Long counterbalance tail
	TailBaseMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TailBaseMesh"));
	TailBaseMesh->SetupAttachment(BodyRoot);
	TailBaseMesh->SetRelativeLocation(FVector(-86.f, 0.f, 26.f));
	TailBaseMesh->SetRelativeRotation(FRotator(4.f, 0.f, 0.f));
	TailBaseMesh->SetRelativeScale3D(FVector(0.95f, 0.22f, 0.24f));
	ConfigureProxyMesh(TailBaseMesh, CubeMesh);

	TailTipMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TailTipMesh"));
	TailTipMesh->SetupAttachment(BodyRoot);
	TailTipMesh->SetRelativeLocation(FVector(-166.f, 0.f, 30.f));
	TailTipMesh->SetRelativeRotation(FRotator(2.f, 0.f, 0.f));
	TailTipMesh->SetRelativeScale3D(FVector(0.85f, 0.11f, 0.12f));
	ConfigureProxyMesh(TailTipMesh, CubeMesh);

	// Muscular hind legs
	LeftLegMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("LeftLegMesh"));
	LeftLegMesh->SetupAttachment(BodyRoot);
	LeftLegMesh->SetRelativeLocation(FVector(-6.f, -22.f, -24.f));
	LeftLegMesh->SetRelativeRotation(FRotator(10.f, 0.f, 0.f));
	LeftLegMesh->SetRelativeScale3D(FVector(0.18f, 0.18f, 0.74f));
	ConfigureProxyMesh(LeftLegMesh, CylinderMesh);

	RightLegMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RightLegMesh"));
	RightLegMesh->SetupAttachment(BodyRoot);
	RightLegMesh->SetRelativeLocation(FVector(-6.f, 22.f, -24.f));
	RightLegMesh->SetRelativeRotation(FRotator(-10.f, 0.f, 0.f));
	RightLegMesh->SetRelativeScale3D(FVector(0.18f, 0.18f, 0.74f));
	ConfigureProxyMesh(RightLegMesh, CylinderMesh);

	// Angled neck
	NeckPivot = CreateDefaultSubobject<USceneComponent>(TEXT("NeckPivot"));
	NeckPivot->SetupAttachment(BodyRoot);
	NeckPivot->SetRelativeLocation(FVector(48.f, 0.f, 34.f));

	NeckMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("NeckMesh"));
	NeckMesh->SetupAttachment(NeckPivot);
	NeckMesh->SetRelativeLocation(FVector(14.f, 0.f, 18.f));
	NeckMesh->SetRelativeRotation(FRotator(-38.f, 0.f, 0.f));
	NeckMesh->SetRelativeScale3D(FVector(0.24f, 0.22f, 0.56f));
	ConfigureProxyMesh(NeckMesh, CylinderMesh);

	// Head pivot (tilts during SuspiciousLockOn, scans during Investigate/Search, recoils on Flare flinch)
	HeadPivot = CreateDefaultSubobject<USceneComponent>(TEXT("HeadPivot"));
	HeadPivot->SetupAttachment(NeckPivot);
	HeadPivot->SetRelativeLocation(FVector(26.f, 0.f, 36.f));

	HeadMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("HeadMesh"));
	HeadMesh->SetupAttachment(HeadPivot);
	HeadMesh->SetRelativeLocation(FVector(8.f, 0.f, 0.f));
	HeadMesh->SetRelativeScale3D(FVector(0.36f, 0.26f, 0.26f));
	ConfigureProxyMesh(HeadMesh, SphereMesh);

	// Crimson-accented snout
	SnoutMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SnoutMesh"));
	SnoutMesh->SetupAttachment(HeadPivot);
	SnoutMesh->SetRelativeLocation(FVector(32.f, 0.f, -3.f));
	SnoutMesh->SetRelativeScale3D(FVector(0.44f, 0.18f, 0.16f));
	ConfigureProxyMesh(SnoutMesh, CubeMesh);

	// Bright yellow/red eyes
	LeftEyeMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("LeftEyeMesh"));
	LeftEyeMesh->SetupAttachment(HeadPivot);
	LeftEyeMesh->SetRelativeLocation(FVector(18.f, -12.f, 6.f));
	LeftEyeMesh->SetRelativeScale3D(FVector(0.085f, 0.085f, 0.085f));
	ConfigureProxyMesh(LeftEyeMesh, SphereMesh);

	RightEyeMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RightEyeMesh"));
	RightEyeMesh->SetupAttachment(HeadPivot);
	RightEyeMesh->SetRelativeLocation(FVector(18.f, 12.f, 6.f));
	RightEyeMesh->SetRelativeScale3D(FVector(0.085f, 0.085f, 0.085f));
	ConfigureProxyMesh(RightEyeMesh, SphereMesh);

	// Disabled point light (kept as subobject only for UPROPERTY/CDO compatibility; intensity 0 & hidden to avoid mouth-light artifact)
	EyeGlowLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("EyeGlowLight"));
	EyeGlowLight->SetupAttachment(HeadPivot);
	EyeGlowLight->SetRelativeLocation(FVector(34.f, 0.f, 6.f));
	EyeGlowLight->SetIntensity(0.f);
	EyeGlowLight->SetAttenuationRadius(180.f);
	EyeGlowLight->SetLightColor(FLinearColor(1.0f, 0.65f, 0.08f, 1.f));
	EyeGlowLight->SetCastShadows(false);
	EyeGlowLight->SetVisibility(false, false);
	EyeGlowLight->SetHiddenInGame(true);
	EyeGlowLight->SetActive(false);
}

void APSRaptorCharacter::BeginPlay()
{
	Super::BeginPlay();

	if (EyeGlowLight)
	{
		EyeGlowLight->SetIntensity(0.f);
		EyeGlowLight->SetVisibility(false, false);
		EyeGlowLight->SetHiddenInGame(true);
		EyeGlowLight->SetActive(false);
	}

	if (bHasIndoraptorMesh)
	{
		HideProxyGeometry();
		if (IndoraptorPoseableMesh && IndoraptorPoseableMesh->GetSkinnedAsset())
		{
			if (IndoraptorPoseableMesh->BoneSpaceTransforms.Num() != IndoraptorPoseableMesh->GetSkinnedAsset()->GetRefSkeleton().GetNum())
			{
				IndoraptorPoseableMesh->AllocateTransformData();
			}
			if (IndoraptorEyesMesh)
			{
				IndoraptorEyesMesh->SetLeaderPoseComponent(IndoraptorPoseableMesh, true);
			}
		}
	}
	else
	{
		ApplyDynamicProxyMaterials();
	}
}

void APSRaptorCharacter::ApplyDynamicProxyMaterials()
{
	UMaterialInterface* BaseMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	if (!BaseMat && TorsoMesh)
	{
		BaseMat = TorsoMesh->GetMaterial(0);
	}
	if (!BaseMat)
	{
		return;
	}

	auto SetMatColor = [](UMaterialInstanceDynamic* Mat, const FLinearColor& Color)
	{
		if (Mat)
		{
			Mat->SetVectorParameterValue(TEXT("Color"), Color);
			Mat->SetVectorParameterValue(TEXT("BaseColor"), Color);
		}
	};

	DarkGreyMat = UMaterialInstanceDynamic::Create(BaseMat, this);
	SetMatColor(DarkGreyMat, FLinearColor(0.08f, 0.09f, 0.11f, 1.f));

	CrimsonAccentMat = UMaterialInstanceDynamic::Create(BaseMat, this);
	SetMatColor(CrimsonAccentMat, FLinearColor(0.62f, 0.05f, 0.04f, 1.f));

	EyeMat = UMaterialInstanceDynamic::Create(BaseMat, this);
	SetMatColor(EyeMat, FLinearColor(1.0f, 0.78f, 0.05f, 1.f));

	if (TorsoMesh) TorsoMesh->SetMaterial(0, DarkGreyMat);
	if (TailBaseMesh) TailBaseMesh->SetMaterial(0, DarkGreyMat);
	if (LeftLegMesh) LeftLegMesh->SetMaterial(0, DarkGreyMat);
	if (RightLegMesh) RightLegMesh->SetMaterial(0, DarkGreyMat);
	if (NeckMesh) NeckMesh->SetMaterial(0, DarkGreyMat);
	if (HeadMesh) HeadMesh->SetMaterial(0, DarkGreyMat);

	if (SnoutMesh) SnoutMesh->SetMaterial(0, CrimsonAccentMat);
	if (TailTipMesh) TailTipMesh->SetMaterial(0, CrimsonAccentMat);

	if (LeftEyeMesh) LeftEyeMesh->SetMaterial(0, EyeMat);
	if (RightEyeMesh) RightEyeMesh->SetMaterial(0, EyeMat);
}

void APSRaptorCharacter::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (FlinchRemainingTime > 0.f)
	{
		FlinchRemainingTime = FMath::Max(0.f, FlinchRemainingTime - DeltaTime);
	}

	if (DoorRamPulseTimer > 0.f)
	{
		DoorRamPulseTimer = FMath::Max(0.f, DoorRamPulseTimer - DeltaTime);
	}

	UpdateProceduralAnimation(DeltaTime);
	UpdateFootstepAudio(DeltaTime);
	UpdateBreathAudio(GetCurrentState());
	CheckCaptureOverlap();
}

FVector APSRaptorCharacter::GetHeadAudioLocation() const
{
	if (bHasIndoraptorMesh && IndoraptorPivot)
	{
		return IndoraptorPivot->GetComponentTransform().TransformPosition(
			FVector(79.f * IndoraptorMeshScale, 0.f, 114.6f * IndoraptorMeshScale));
	}
	return HeadPivot ? HeadPivot->GetComponentLocation() : (GetActorLocation() + FVector(0.f, 0.f, 70.f));
}

void APSRaptorCharacter::UpdateFootstepAudio(float DeltaTime)
{
	if (bCaptureTriggered || IsFlinching())
	{
		StepDistanceAccum = 0.f;
		return;
	}

	const UCharacterMovementComponent* MoveComp = GetCharacterMovement();
	if (MoveComp && !MoveComp->IsMovingOnGround())
	{
		return;
	}

	const float Speed2D = GetVelocity().Size2D();
	if (Speed2D <= 25.f)
	{
		StepDistanceAccum = FMath::Max(0.f, StepDistanceAccum - DeltaTime * 120.f);
		return;
	}

	const EPSRaptorState State = GetCurrentState();
	float StrideDistance = 175.f;
	float StepVolume = 0.8f;

	switch (State)
	{
	case EPSRaptorState::Chase:
		StrideDistance = 135.f;
		StepVolume = 1.0f;
		break;
	case EPSRaptorState::SuspiciousLockOn:
		StrideDistance = 85.f;
		StepVolume = 0.7f;
		break;
	case EPSRaptorState::StalkAmbush:
		StrideDistance = 165.f;
		StepVolume = 0.6f;
		break;
	case EPSRaptorState::Investigate:
	case EPSRaptorState::Search:
		StrideDistance = 165.f;
		StepVolume = 0.8f;
		break;
	case EPSRaptorState::Patrol:
	default:
		StrideDistance = 175.f;
		StepVolume = 0.75f;
		break;
	}

	StepDistanceAccum += Speed2D * DeltaTime;
	if (StepDistanceAccum >= StrideDistance)
	{
		StepDistanceAccum -= StrideDistance;
		const float PitchJitter = FMath::FRandRange(0.92f, 1.08f);
		const FVector FootLoc = GetActorLocation() - FVector(0.f, 0.f, 75.f);
		UPSAudioHelper::PlaySpatialSound(this, PSAudioPaths::SFX_Raptor_Step, FootLoc, StepVolume, PitchJitter);
	}
}

void APSRaptorCharacter::UpdateBreathAudio(EPSRaptorState State)
{
	bool bMatchPlaying = true;
	if (const UWorld* World = GetWorld())
	{
		if (const APSGameMode* GM = World->GetAuthGameMode<APSGameMode>())
		{
			bMatchPlaying = (GM->GetMatchState() == EPSMatchState::Playing);
		}
	}

	float TargetVolume = 0.f;
	if (bMatchPlaying && !bCaptureTriggered && !IsFlinching())
	{
		switch (State)
		{
		case EPSRaptorState::Patrol:
			TargetVolume = 0.45f;
			break;
		case EPSRaptorState::Investigate:
		case EPSRaptorState::Search:
		case EPSRaptorState::StalkAmbush:
		case EPSRaptorState::SuspiciousLockOn:
			TargetVolume = 1.0f;
			break;
		case EPSRaptorState::Chase:
		default:
			TargetVolume = 0.f;
			break;
		}
	}

	if (TargetVolume > 0.f)
	{
		if (!BreathAudioComp && !bBreathLoopAttempted)
		{
			bBreathLoopAttempted = true;
			USceneComponent* AttachTarget = HeadPivot ? HeadPivot.Get() : GetRootComponent();
			BreathAudioComp = UPSAudioHelper::SpawnAttachedLoop(AttachTarget, PSAudioPaths::SFX_Raptor_BreathSniff, true, TargetVolume);
			if (BreathAudioComp)
			{
				BreathAudioComp->bAllowSpatialization = true;
				BreathAudioComp->bOverrideAttenuation = true;
				BreathAudioComp->AttenuationOverrides.bSpatialize = true;
				BreathAudioComp->AttenuationOverrides.bEnableOcclusion = true;
				BreathAudioComp->AttenuationOverrides.AttenuationShapeExtents = FVector(450.f, 0.f, 0.f);
				BreathAudioComp->AttenuationOverrides.FalloffDistance = 2600.f;
				LastAppliedBreathVolume = TargetVolume;
			}
		}
		else if (BreathAudioComp)
		{
			if (!BreathAudioComp->IsPlaying())
			{
				BreathAudioComp->FadeIn(0.4f, TargetVolume);
				LastAppliedBreathVolume = TargetVolume;
			}
			else if (!FMath::IsNearlyEqual(LastAppliedBreathVolume, TargetVolume, 0.01f))
			{
				BreathAudioComp->AdjustVolume(0.35f, TargetVolume);
				LastAppliedBreathVolume = TargetVolume;
			}
		}
	}
	else if (BreathAudioComp && BreathAudioComp->IsPlaying())
	{
		BreathAudioComp->FadeOut(0.25f, 0.f);
		LastAppliedBreathVolume = 0.f;
	}
}

void APSRaptorCharacter::ApplySkeletalBonePose(
	float GaitPhaseRad,
	float StrideWeight,
	float TailAmpDeg,
	float TailWavePhaseRad,
	float SpinePitchDeg,
	float NeckPitchDeg,
	float NeckYawDeg,
	float HeadRollDeg,
	float JawOpenDeg,
	float ArmReachDeg)
{
	if (!IndoraptorPoseableMesh)
	{
		return;
	}

	USkinnedAsset* SkinnedAsset = IndoraptorPoseableMesh->GetSkinnedAsset();
	if (!SkinnedAsset)
	{
		return;
	}

	const FReferenceSkeleton& RefSkeleton = SkinnedAsset->GetRefSkeleton();
	const TArray<FTransform>& RefPose = RefSkeleton.GetRefBonePose();
	const int32 NumBones = RefPose.Num();
	if (NumBones <= 0)
	{
		return;
	}

	if (IndoraptorPoseableMesh->BoneSpaceTransforms.Num() != NumBones)
	{
		IndoraptorPoseableMesh->AllocateTransformData();
		if (IndoraptorPoseableMesh->BoneSpaceTransforms.Num() != NumBones)
		{
			return;
		}
	}

	// Component-space anatomical axes of Object_178 (+Z forward, -Y up, +X left, -X right):
	//  AxisPitch (+X): +Angle pitches +Z (snout) UP (-Y) and swings +Y (thigh) FORWARD (+Z).
	//  AxisYaw   (-Y): +Angle yaws +Z (snout) RIGHT (-X).
	//  AxisRoll  (+Z): +Angle rolls top (-Y) LEFT (+X).
	static const FVector AxisPitch(1.f, 0.f, 0.f);
	static const FVector AxisYaw(0.f, -1.f, 0.f);
	static const FVector AxisRoll(0.f, 0.f, 1.f);

	TArray<FQuat> BoneDeltaCS;
	BoneDeltaCS.Init(FQuat::Identity, NumBones);

	auto SetBoneDelta = [&](const FName BoneName, const float PitchDeg, const float YawDeg, const float RollDeg)
	{
		const int32 Idx = IndoraptorPoseableMesh->GetBoneIndex(BoneName);
		if (Idx >= 0 && Idx < NumBones)
		{
			FQuat Delta = FQuat::Identity;
			if (!FMath::IsNearlyZero(YawDeg))
			{
				Delta = FQuat(AxisYaw, FMath::DegreesToRadians(YawDeg)) * Delta;
			}
			if (!FMath::IsNearlyZero(PitchDeg))
			{
				Delta = FQuat(AxisPitch, FMath::DegreesToRadians(PitchDeg)) * Delta;
			}
			if (!FMath::IsNearlyZero(RollDeg))
			{
				Delta = FQuat(AxisRoll, FMath::DegreesToRadians(RollDeg)) * Delta;
			}
			BoneDeltaCS[Idx] = Delta;
		}
	};

	const float SinGait = FMath::Sin(GaitPhaseRad);
	const float BreathWave = FMath::Sin(IdleBreathTime);

	// 1. Pelvis counter-sway & alternating bipedal stride (Right = GaitPhaseRad, Left = GaitPhaseRad + PI)
	SetBoneDelta(TEXT("pelvis_01"), -SpinePitchDeg * 0.15f, -SinGait * 5.0f * StrideWeight, SinGait * 3.5f * StrideWeight);

	auto ApplyLegStride = [&](
		const float LegPhase,
		const FName ThighBone,
		const FName KneeBone,
		const FName HorselinkBone,
		const FName AnkleBone)
	{
		const float Swing = FMath::Sin(LegPhase);                  // +1 forward, -1 push-off back
		const float Lift = FMath::Max(0.f, FMath::Cos(LegPhase));  // peaks during forward swing lift
		const float StanceBack = FMath::Max(0.f, -Swing);

		const float ThighPitch = (Swing * 30.f + Lift * 16.f) * StrideWeight + BreathWave * 1.2f * (1.f - FMath::Min(1.f, StrideWeight));
		const float KneePitch = (-Lift * 38.f + StanceBack * 12.f) * StrideWeight;
		const float HorselinkPitch = (Lift * 32.f - Swing * 10.f) * StrideWeight;
		const float AnklePitch = (-Lift * 24.f - Swing * 8.f) * StrideWeight;

		SetBoneDelta(ThighBone, ThighPitch, 0.f, 0.f);
		SetBoneDelta(KneeBone, KneePitch, 0.f, 0.f);
		SetBoneDelta(HorselinkBone, HorselinkPitch, 0.f, 0.f);
		SetBoneDelta(AnkleBone, AnklePitch, 0.f, 0.f);
	};

	ApplyLegStride(GaitPhaseRad, TEXT("leg-right-thigh_090"), TEXT("leg-right-knee_091"), TEXT("leg-right-horselink_092"), TEXT("leg-right-ankle_093"));
	ApplyLegStride(GaitPhaseRad + PI, TEXT("leg-left-thigh_0107"), TEXT("leg-left-knee_0108"), TEXT("leg-left-horselink_0109"), TEXT("leg-left-ankle_0110"));

	// 2. Dynamic 9-bone tail counterbalance sinusoidal wave
	static const FName TailBones[9] = {
		TEXT("tail-1_081"), TEXT("tail-2_082"), TEXT("tail-3_083"),
		TEXT("tail-4_084"), TEXT("tail-5_085"), TEXT("tail-6_086"),
		TEXT("tail-7_087"), TEXT("tail-8_088"), TEXT("tail-9_089")
	};
	for (int32 k = 0; k < 9; ++k)
	{
		const float SegPhase = TailWavePhaseRad - static_cast<float>(k) * 0.55f;
		const float SegWeight = 0.55f + 0.12f * static_cast<float>(k);
		const float SegYaw = FMath::Sin(SegPhase) * TailAmpDeg * SegWeight;
		const float SegPitch = FMath::Cos(SegPhase * 0.5f) * (TailAmpDeg * 0.18f) - SpinePitchDeg * 0.08f;
		SetBoneDelta(TailBones[k], SegPitch, SegYaw, 0.f);
	}

	// 3. Expressive Spine, Neck, Head & Jaw
	const float SpineCounterYaw = SinGait * 3.5f * StrideWeight;
	SetBoneDelta(TEXT("spine-lower_04"), SpinePitchDeg * 0.25f + BreathWave * 0.8f, SpineCounterYaw * 0.4f, 0.f);
	SetBoneDelta(TEXT("spine-middle-1_05"), SpinePitchDeg * 0.25f + BreathWave * 0.9f, SpineCounterYaw * 0.35f, 0.f);
	SetBoneDelta(TEXT("spine-middle-2_06"), SpinePitchDeg * 0.25f + BreathWave * 0.7f, SpineCounterYaw * 0.25f, 0.f);
	SetBoneDelta(TEXT("spine-upper_07"), SpinePitchDeg * 0.25f, 0.f, 0.f);

	SetBoneDelta(TEXT("head-neck-lower_011"), NeckPitchDeg * 0.28f, NeckYawDeg * 0.18f, HeadRollDeg * 0.10f);
	SetBoneDelta(TEXT("head-neck-middle-1_012"), NeckPitchDeg * 0.24f, NeckYawDeg * 0.18f, HeadRollDeg * 0.15f);
	SetBoneDelta(TEXT("head-neck-middle-2_013"), NeckPitchDeg * 0.20f, NeckYawDeg * 0.16f, HeadRollDeg * 0.20f);
	SetBoneDelta(TEXT("head-neck-middle-3_014"), NeckPitchDeg * 0.14f, NeckYawDeg * 0.16f, HeadRollDeg * 0.20f);
	SetBoneDelta(TEXT("head-neck-upper_015"), NeckPitchDeg * 0.14f, NeckYawDeg * 0.32f, HeadRollDeg * 0.35f);

	// Jaw opens downward (-Pitch around +X axis)
	SetBoneDelta(TEXT("head-jaw_016"), -FMath::Clamp(JawOpenDeg, 0.f, 52.f), 0.f, 0.f);

	// 4. Predatory forearm sway & reach
	const float RightArmSwing = -SinGait * 12.f * StrideWeight + ArmReachDeg;
	const float LeftArmSwing = SinGait * 12.f * StrideWeight + ArmReachDeg;
	SetBoneDelta(TEXT("arm-right-shoulder-2_039"), RightArmSwing * 0.65f, 0.f, 0.f);
	SetBoneDelta(TEXT("arm-right-elbow_040"), RightArmSwing * 0.35f - ArmReachDeg * 0.3f, 0.f, 0.f);
	SetBoneDelta(TEXT("arm-right-wrist_041"), -ArmReachDeg * 0.25f, 0.f, 0.f);

	SetBoneDelta(TEXT("arm-left-shoulder-2_061"), LeftArmSwing * 0.65f, 0.f, 0.f);
	SetBoneDelta(TEXT("arm-left-elbow_062"), LeftArmSwing * 0.35f - ArmReachDeg * 0.3f, 0.f, 0.f);
	SetBoneDelta(TEXT("arm-left-wrist_063"), -ArmReachDeg * 0.25f, 0.f, 0.f);

	// Single parent-to-child FK pass applying CS delta rotations cleanly on top of RefPose
	TArray<FTransform> CurrentCS;
	CurrentCS.SetNumUninitialized(NumBones);

	for (int32 i = 0; i < NumBones; ++i)
	{
		const int32 ParentIdx = RefSkeleton.GetParentIndex(i);
		const FTransform& RefLocal = RefPose[i];
		FTransform NewLocal = RefLocal;
		const FQuat& DeltaCS = BoneDeltaCS[i];

		if (ParentIdx == INDEX_NONE)
		{
			if (!DeltaCS.IsIdentity())
			{
				NewLocal.SetRotation((DeltaCS * RefLocal.GetRotation()).GetNormalized());
			}
			CurrentCS[i] = NewLocal;
		}
		else
		{
			const FTransform& ParentCS = CurrentCS[ParentIdx];
			if (!DeltaCS.IsIdentity())
			{
				const FQuat ParentQ = ParentCS.GetRotation();
				const FQuat LocalDelta = ParentQ.Inverse() * DeltaCS * ParentQ;
				NewLocal.SetRotation((LocalDelta * RefLocal.GetRotation()).GetNormalized());
			}
			CurrentCS[i] = NewLocal * ParentCS;
		}

		IndoraptorPoseableMesh->BoneSpaceTransforms[i] = NewLocal;
	}

	IndoraptorPoseableMesh->RefreshBoneTransforms();
	if (IndoraptorEyesMesh && IndoraptorEyesMesh->LeaderPoseComponent.Get() == IndoraptorPoseableMesh)
	{
		IndoraptorEyesMesh->MarkRenderDynamicDataDirty();
	}
}

void APSRaptorCharacter::ApplyPreviewStridePose(float GaitPhase, bool bOpenJaw)
{
	if (!bHasIndoraptorMesh || !IndoraptorPoseableMesh)
	{
		return;
	}

	if (IndoraptorPivot)
	{
		const float CapsuleHalfHeight = GetCapsuleComponent() ? GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight() : 105.f;
		IndoraptorPivot->SetRelativeLocation(FVector(10.f, 0.f, -CapsuleHalfHeight - 6.f));
		IndoraptorPivot->SetRelativeRotation(FRotator(-8.f, 0.f, 3.f));
	}

	const float PhaseRad = GaitPhase * 2.f * PI;
	ApplySkeletalBonePose(
		PhaseRad,
		1.15f,                    // Bold bipedal stride: high knee lift + planted rear leg
		13.5f,                    // Dynamic sinuous tail counterbalance wave
		PhaseRad + 0.6f,          // Tail phase synced to stride
		-10.f,                    // Forward predatory spine lean
		-6.f,                     // Focused low neck lunge
		8.f,                      // Subtle stalking head turn
		-6.f,                     // Predatory tilt
		bOpenJaw ? 38.f : 4.f,    // Wide-open fangs & jaw
		18.f);                    // Forward claw reach
}

void APSRaptorCharacter::UpdateProceduralAnimation(float DeltaTime)
{
	const float Speed2D = GetVelocity().Size2D();
	const EPSRaptorState State = GetCurrentState();
	IdleBreathTime += DeltaTime * 2.2f;

	if (Speed2D > 20.f && !IsFlinching())
	{
		GaitCycleTime += DeltaTime * FMath::Clamp(Speed2D / 90.f, 2.5f, 11.f);
	}

	if (bHasIndoraptorMesh && IndoraptorPivot)
	{
		const float CapsuleHalfHeight = GetCapsuleComponent() ? GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight() : 105.f;
		const bool bMoving = (Speed2D > 20.f && !IsFlinching() && !bCaptureTriggered);
		const bool bChasing = (State == EPSRaptorState::Chase);

		const float TargetStrideWeight = bMoving
			? FMath::Clamp(Speed2D / (bChasing ? 520.f : 320.f), 0.45f, bChasing ? 1.15f : 0.85f)
			: 0.f;
		CurrentStrideWeight = FMath::FInterpTo(CurrentStrideWeight, TargetStrideWeight, DeltaTime, 8.f);

		const float TailFreq = bChasing ? 6.5f : (bMoving ? 3.4f : 1.6f);
		TailWaveTime += DeltaTime * TailFreq;

		float DesiredCrouch = 0.f;
		float DesiredPitch = FMath::Sin(IdleBreathTime) * 1.2f;
		float DesiredRoll = 0.f;
		float DesiredYaw = 0.f;
		float DesiredLungeX = 0.f;

		float DesiredSpinePitch = 0.f;
		float DesiredNeckPitch = 0.f;
		float DesiredNeckYaw = TargetHeadYaw;
		float DesiredHeadRoll = TargetHeadRoll;
		float DesiredJawOpen = 3.f + FMath::Max(0.f, FMath::Sin(IdleBreathTime)) * 2.f;
		float DesiredArmReach = 0.f;
		float TailAmpDeg = bMoving ? 10.5f : 5.5f;

		if (bCaptureTriggered)
		{
			// Ferocious forward lunge & wide-open bite on capture
			DesiredPitch = -14.f;
			DesiredLungeX = 26.f;
			DesiredCrouch = -8.f;
			DesiredSpinePitch = -14.f;
			DesiredNeckPitch = -10.f;
			DesiredJawOpen = 44.f;
			DesiredArmReach = 28.f;
			TailAmpDeg = 14.f;
		}
		else if (IsFlinching())
		{
			// Recoil backward & shake head away from flare glare
			DesiredPitch = 10.f;
			DesiredSpinePitch = 14.f;
			DesiredNeckPitch = 20.f;
			DesiredNeckYaw = FMath::Sin(FlinchRemainingTime * 22.f) * 26.f;
			DesiredHeadRoll = -22.f;
			DesiredJawOpen = 28.f;
			TailAmpDeg = 15.f;
		}
		else if (bIsChaseTelegraphing)
		{
			// Coiled 0.75s crouch-windup with wide-open shriek before sprinting lunge
			DesiredCrouch = -18.f;
			DesiredPitch = -10.f;
			DesiredSpinePitch = -16.f;
			DesiredNeckPitch = -14.f;
			DesiredJawOpen = 36.f;
			DesiredArmReach = 22.f;
			TailAmpDeg = 13.f;
		}
		else if (bChasing)
		{
			// Low, aggressive forward sprint lean with open-jaw shriek/pant & stiffer tail counterbalance
			DesiredPitch = -7.f + (bMoving ? FMath::Cos(GaitCycleTime * 2.f) * 2.2f : 0.f);
			DesiredCrouch = -6.f;
			DesiredSpinePitch = -12.f;
			DesiredNeckPitch = -6.f;
			DesiredJawOpen = 26.f + FMath::Sin(IdleBreathTime * 3.5f) * 6.f;
			DesiredArmReach = 16.f;
			TailAmpDeg = 8.5f;
		}
		else if (State == EPSRaptorState::StalkAmbush)
		{
			DesiredPitch = -4.f;
			DesiredCrouch = -10.f;
			DesiredSpinePitch = -10.f;
			DesiredNeckPitch = -5.f;
			DesiredJawOpen = 8.f;
			DesiredArmReach = 10.f;
			TailAmpDeg = 9.5f;
		}
		else if (State == EPSRaptorState::SuspiciousLockOn)
		{
			// Eerie predator head-tilt curiosity pose
			DesiredPitch = -2.f + FMath::Sin(IdleBreathTime * 1.3f) * 1.0f;
			DesiredSpinePitch = -4.f;
			DesiredNeckPitch = 4.f;
			DesiredHeadRoll = TargetHeadRoll;
			DesiredJawOpen = 7.f;
			TailAmpDeg = 7.5f;
		}
		else if (State == EPSRaptorState::Investigate || State == EPSRaptorState::Search)
		{
			DesiredPitch = -2.f;
			DesiredSpinePitch = -3.f;
			DesiredNeckYaw = TargetHeadYaw;
			DesiredJawOpen = 6.f;
			TailAmpDeg = 11.5f;
		}

		if (bMoving)
		{
			const float StrideRollAmp = bChasing ? 3.5f : 2.2f;
			const float StrideYawAmp = bChasing ? 2.5f : 1.5f;
			DesiredRoll += FMath::Sin(GaitCycleTime) * StrideRollAmp;
			DesiredYaw += FMath::Sin(GaitCycleTime) * StrideYawAmp;
		}

		CurrentCrouchOffset = FMath::FInterpTo(CurrentCrouchOffset, DesiredCrouch, DeltaTime, 9.f);
		CurrentBodyPitch = FMath::FInterpTo(CurrentBodyPitch, DesiredPitch, DeltaTime, 9.f);
		CurrentBodyRoll = FMath::FInterpTo(CurrentBodyRoll, DesiredRoll, DeltaTime, 7.f);
		CurrentBodyYaw = FMath::FInterpTo(CurrentBodyYaw, DesiredYaw, DeltaTime, 7.f);
		CurrentLungeOffset = FMath::FInterpTo(CurrentLungeOffset, DesiredLungeX, DeltaTime, 12.f);
		CurrentHeadRoll = FMath::FInterpTo(CurrentHeadRoll, DesiredHeadRoll, DeltaTime, 7.f);
		CurrentHeadYaw = FMath::FInterpTo(CurrentHeadYaw, DesiredNeckYaw, DeltaTime, 7.f);
		CurrentHeadPitch = FMath::FInterpTo(CurrentHeadPitch, DesiredNeckPitch, DeltaTime, 9.f);
		CurrentJawOpen = FMath::FInterpTo(CurrentJawOpen, DesiredJawOpen, DeltaTime, 11.f);

		const float BobAmp = bChasing ? 7.5f : 3.8f;
		const float BobZ = bMoving ? FMath::Abs(FMath::Sin(GaitCycleTime)) * BobAmp : FMath::Sin(IdleBreathTime) * 1.0f;
		const float SwayY = bMoving ? FMath::Sin(GaitCycleTime) * (bChasing ? 4.0f : 2.2f) : 0.f;
		const float RamKickX = (DoorRamPulseTimer > 0.f) ? FMath::Sin(DoorRamPulseTimer * 25.f) * 14.f : 0.f;

		IndoraptorPivot->SetRelativeLocation(FVector(
			RamKickX + CurrentLungeOffset,
			SwayY,
			-CapsuleHalfHeight + BobZ + CurrentCrouchOffset));
		IndoraptorPivot->SetRelativeRotation(FRotator(CurrentBodyPitch, CurrentBodyYaw, CurrentBodyRoll));

		ApplySkeletalBonePose(
			GaitCycleTime,
			CurrentStrideWeight,
			TailAmpDeg,
			TailWaveTime,
			DesiredSpinePitch,
			CurrentHeadPitch,
			CurrentHeadYaw,
			CurrentHeadRoll,
			CurrentJawOpen,
			DesiredArmReach);
		return;
	}

	const float LegSwing = (Speed2D > 20.f && !IsFlinching()) ? FMath::Sin(GaitCycleTime) * 28.f : 0.f;
	if (LeftLegMesh)
	{
		LeftLegMesh->SetRelativeRotation(FRotator(LegSwing, 0.f, 0.f));
	}
	if (RightLegMesh)
	{
		RightLegMesh->SetRelativeRotation(FRotator(-LegSwing, 0.f, 0.f));
	}

	const float DesiredCrouchOffset = (bIsChaseTelegraphing && !IsFlinching()) ? -14.f : 0.f;
	CurrentCrouchOffset = FMath::FInterpTo(CurrentCrouchOffset, DesiredCrouchOffset, DeltaTime, 10.f);

	if (BodyRoot)
	{
		const float BobZ = (Speed2D > 20.f && !IsFlinching()) ? FMath::Abs(FMath::Sin(GaitCycleTime)) * 5.f : 0.f;
		const float RamKickX = (DoorRamPulseTimer > 0.f) ? FMath::Sin(DoorRamPulseTimer * 25.f) * 10.f : 0.f;
		BodyRoot->SetRelativeLocation(FVector(RamKickX, 0.f, -20.f + BobZ + CurrentCrouchOffset));
	}

	// Head pose interpolation
	float DesiredPitch = 0.f;
	float DesiredRoll = TargetHeadRoll;
	float DesiredYaw = TargetHeadYaw;

	if (IsFlinching())
	{
		DesiredPitch = 36.f;
		DesiredYaw = FMath::Sin(FlinchRemainingTime * 22.f) * 18.f;
		DesiredRoll = -16.f;
	}
	else if (bIsChaseTelegraphing)
	{
		// Menacing crouch-windup pose: snout dipped low before the lunge
		DesiredPitch = -26.f;
	}
	else if (State == EPSRaptorState::Chase)
	{
		DesiredPitch = -10.f;
	}

	CurrentHeadRoll = FMath::FInterpTo(CurrentHeadRoll, DesiredRoll, DeltaTime, 7.f);
	CurrentHeadYaw = FMath::FInterpTo(CurrentHeadYaw, DesiredYaw, DeltaTime, 7.f);
	CurrentHeadPitch = FMath::FInterpTo(CurrentHeadPitch, DesiredPitch, DeltaTime, 9.f);

	if (HeadPivot)
	{
		HeadPivot->SetRelativeRotation(FRotator(CurrentHeadPitch, CurrentHeadYaw, CurrentHeadRoll));
	}
}

void APSRaptorCharacter::CheckCaptureOverlap()
{
	if (bCaptureTriggered || IsFlinching() || bIsChaseTelegraphing || GetCurrentState() != EPSRaptorState::Chase)
	{
		return;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(World, 0);
	if (!PlayerPawn)
	{
		return;
	}

	if (const APSPlayerCharacter* PlayerChar = Cast<APSPlayerCharacter>(PlayerPawn))
	{
		if (PlayerChar->IsGhostModeInvisible())
		{
			return;
		}
	}

	const float Dist = FVector::Dist(GetActorLocation(), PlayerPawn->GetActorLocation());
	if (Dist > CaptureRadius)
	{
		return;
	}

	// Respect unseen hiding spot escape valve: if player entered hide unseen and wasn't spotted entering, don't capture.
	if (const UPSVisibilityComponent* VisComp = PlayerPawn->FindComponentByClass<UPSVisibilityComponent>())
	{
		const FPSPlayerStealthSnapshot Snapshot = VisComp->GetStealthSnapshot();
		if (Snapshot.bIsHidden && Snapshot.bEnteredHideUnseen)
		{
			return;
		}
	}

	// CRITICAL: Prevent biting through solid walls, closed shutters, or closed slam doors.
	// Require a verified unobstructed visibility line-of-sight from the raptor's head to the player's chest.
	const FVector CaptureTraceStart = GetActorLocation() + FVector(0.f, 0.f, 140.f);
	const FVector CaptureTraceEnd = PlayerPawn->GetActorLocation() + FVector(0.f, 0.f, 35.f);
	if (!UPSEQSHelper::HasLineOfSight(World, CaptureTraceStart, CaptureTraceEnd, this, PlayerPawn))
	{
		return;
	}

	if (APSGameMode* GM = World->GetAuthGameMode<APSGameMode>())
	{
		if (GM->GetMatchState() == EPSMatchState::Playing)
		{
			bCaptureTriggered = true;

			if (BreathAudioComp && BreathAudioComp->IsPlaying())
			{
				BreathAudioComp->Stop();
			}

			UPSAudioHelper::PlaySpatialSound(this, PSAudioPaths::SFX_Raptor_CaptureJumpScare, GetHeadAudioLocation(), 1.25f, 1.0f);

			if (APSPlayerCharacter* PlayerChar = Cast<APSPlayerCharacter>(PlayerPawn))
			{
				PlayerChar->TriggerCaptureJumpScare(this);
			}

			GM->NotifyPlayerCaptured();
		}
	}
}

void APSRaptorCharacter::TriggerFlareFlinch(FVector FlareLocation)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const float Now = World->GetTimeSeconds();
	if (Now - LastFlinchTriggerTime < FlinchCooldown)
	{
		return;
	}

	LastFlinchTriggerTime = Now;
	FlinchRemainingTime = FlinchDuration;
	LastFlinchSourceLocation = FlareLocation;

	if (BreathAudioComp && BreathAudioComp->IsPlaying())
	{
		BreathAudioComp->FadeOut(0.15f, 0.f);
	}

	UPSAudioHelper::PlaySpatialSound(this, PSAudioPaths::SFX_Raptor_FlinchRecoil, GetHeadAudioLocation(), 1.05f, FMath::FRandRange(0.95f, 1.05f));

	UE_LOG(LogTemp, Log, TEXT("[Raptor] FLARE FLINCH triggered for %.1fs by flare at %s"), FlinchDuration, *FlareLocation.ToCompactString());

	if (APSRaptorAIController* AI = Cast<APSRaptorAIController>(GetController()))
	{
		AI->NotifyFlareFlinch(FlareLocation);
	}
}

EPSRaptorState APSRaptorCharacter::GetCurrentState() const
{
	if (const APSRaptorAIController* AI = Cast<APSRaptorAIController>(GetController()))
	{
		return AI->GetCurrentState();
	}
	return EPSRaptorState::Patrol;
}

bool APSRaptorCharacter::HasLineOfSightToActor(const AActor* TargetActor) const
{
	if (!TargetActor || !GetWorld())
	{
		return false;
	}

	// Keep the trace origin safely inside the capsule so the Indoraptor's long snout never pokes past thin walls/doors.
	const FVector EyePos = bHasIndoraptorMesh
		? (GetActorLocation() + FVector(0.f, 0.f, 140.f))
		: (HeadPivot ? HeadPivot->GetComponentLocation() : (GetActorLocation() + FVector(0.f, 0.f, 70.f)));
	const FVector TargetPos = TargetActor->GetActorLocation() + FVector(0.f, 0.f, 40.f);
	const FVector ToTarget = TargetPos - EyePos;
	const float Dist = ToTarget.Size();

	if (Dist > 2400.f)
	{
		return false;
	}

	// Within 220 cm, peripheral awareness sees around the raptor; otherwise enforce 110 deg total FOV (55 deg half-angle).
	if (Dist > 220.f)
	{
		const FVector Forward = GetActorForwardVector().GetSafeNormal2D();
		const FVector Dir2D = ToTarget.GetSafeNormal2D();
		const float CosHalfFov = FMath::Cos(FMath::DegreesToRadians(55.f));
		if (FVector::DotProduct(Forward, Dir2D) < CosHalfFov)
		{
			return false;
		}
	}

	return UPSEQSHelper::HasLineOfSight(GetWorld(), EyePos, TargetPos, this, TargetActor);
}

void APSRaptorCharacter::SetMovementSpeedForState(EPSRaptorState State)
{
	UCharacterMovementComponent* MoveComp = GetCharacterMovement();
	if (!MoveComp)
	{
		return;
	}

	switch (State)
	{
	case EPSRaptorState::Patrol:
		MoveComp->MaxWalkSpeed = PatrolSpeed;
		break;
	case EPSRaptorState::Investigate:
		MoveComp->MaxWalkSpeed = InvestigateSpeed;
		break;
	case EPSRaptorState::SuspiciousLockOn:
		MoveComp->MaxWalkSpeed = SuspiciousStepSpeed;
		break;
	case EPSRaptorState::StalkAmbush:
		MoveComp->MaxWalkSpeed = StalkAmbushSpeed;
		break;
	case EPSRaptorState::Chase:
		MoveComp->MaxWalkSpeed = ChaseSpeed;
		break;
	case EPSRaptorState::Search:
		MoveComp->MaxWalkSpeed = SearchSpeed;
		break;
	}
}

void APSRaptorCharacter::SetChaseTelegraphing(bool bInTelegraphing)
{
	bIsChaseTelegraphing = bInTelegraphing;
	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
	{
		if (bIsChaseTelegraphing)
		{
			MoveComp->MaxWalkSpeed = 0.f;
		}
		else
		{
			SetMovementSpeedForState(GetCurrentState());
		}
	}
}

void APSRaptorCharacter::OnAIStateChanged(EPSRaptorState OldState, EPSRaptorState NewState)
{
	if (NewState != EPSRaptorState::Chase)
	{
		bIsChaseTelegraphing = false;
	}
	SetMovementSpeedForState(NewState);

	// Reset head pose unless the new state sets its own
	if (NewState != EPSRaptorState::SuspiciousLockOn)
	{
		TargetHeadRoll = 0.f;
	}
	if (NewState != EPSRaptorState::Investigate && NewState != EPSRaptorState::Search)
	{
		TargetHeadYaw = 0.f;
	}

	// Visual & audio cue feedback (EyeGlowLight stays permanently disabled to prevent mouth-light artifact)
	if (NewState == EPSRaptorState::SuspiciousLockOn)
	{
		TargetHeadRoll = 28.f;
		if (EyeMat)
		{
			EyeMat->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.0f, 0.55f, 0.02f, 1.f));
			EyeMat->SetVectorParameterValue(TEXT("BaseColor"), FLinearColor(1.0f, 0.55f, 0.02f, 1.f));
		}
		if (HissSound)
		{
			UGameplayStatics::PlaySoundAtLocation(this, HissSound, GetHeadAudioLocation());
		}
		else if (OldState != NewState)
		{
			UPSAudioHelper::PlaySpatialSound(this, PSAudioPaths::SFX_Raptor_LockOnHiss, GetHeadAudioLocation(), 1.0f, FMath::FRandRange(0.95f, 1.05f));
		}
		UE_LOG(LogTemp, Log, TEXT("[Raptor] *HISS* -> SuspiciousLockOn"));
	}
	else if (NewState == EPSRaptorState::Chase)
	{
		if (EyeMat)
		{
			EyeMat->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.0f, 0.08f, 0.02f, 1.f));
			EyeMat->SetVectorParameterValue(TEXT("BaseColor"), FLinearColor(1.0f, 0.08f, 0.02f, 1.f));
		}
		const float Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
		if (OldState != NewState && (Now - LastChaseShriekTime >= ChaseShriekCooldown))
		{
			LastChaseShriekTime = Now;
			if (ScreechSound)
			{
				UGameplayStatics::PlaySoundAtLocation(this, ScreechSound, GetHeadAudioLocation());
			}
			else
			{
				UPSAudioHelper::PlaySpatialSound(this, PSAudioPaths::SFX_Raptor_ChaseShriek, GetHeadAudioLocation(), 1.15f, FMath::FRandRange(0.96f, 1.04f));
			}
		}
		UE_LOG(LogTemp, Log, TEXT("[Raptor] *SCREECH* -> Chase!"));
	}
	else
	{
		if (EyeMat)
		{
			EyeMat->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.0f, 0.78f, 0.05f, 1.f));
			EyeMat->SetVectorParameterValue(TEXT("BaseColor"), FLinearColor(1.0f, 0.78f, 0.05f, 1.f));
		}
	}

	UpdateBreathAudio(NewState);
}

void APSRaptorCharacter::SetTargetHeadTilt(float RollDegrees)
{
	TargetHeadRoll = RollDegrees;
}

void APSRaptorCharacter::SetTargetHeadScanYaw(float YawDegrees)
{
	TargetHeadYaw = YawDegrees;
}

void APSRaptorCharacter::PlayDoorRamFeedback()
{
	DoorRamPulseTimer = 0.25f;
	if (DoorRamSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, DoorRamSound, GetActorLocation());
	}
	else
	{
		UPSAudioHelper::PlaySpatialSound(this, PSAudioPaths::SFX_Raptor_DoorRam, GetActorLocation(), 1.1f, FMath::FRandRange(0.92f, 1.06f));
	}

	if (UWorld* World = GetWorld())
	{
		if (APSPlayerCharacter* PlayerChar = Cast<APSPlayerCharacter>(UGameplayStatics::GetPlayerPawn(World, 0)))
		{
			if (FVector::Dist(GetActorLocation(), PlayerChar->GetActorLocation()) <= DoorRamShakeRadius)
			{
				PlayerChar->TriggerCameraShake(1.1f, 0.35f);
			}
		}
	}

	UE_LOG(LogTemp, Log, TEXT("[Raptor] *THUD* Ramming slammed door!"));
}
