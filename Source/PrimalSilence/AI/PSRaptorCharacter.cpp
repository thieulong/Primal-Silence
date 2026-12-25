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

	GetCapsuleComponent()->InitCapsuleSize(62.f, 148.f);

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
	// Pivot grounded at the bottom of the capsule (-148cm) in standard Actor space (+X Forward, +Y Right, +Z Up).
	const float CapsuleHalfHeight = GetCapsuleComponent() ? GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight() : 148.f;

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

	PrevActorYaw = GetActorRotation().Yaw;
	bHasPrevActorYaw = true;
	PrevActorLocation = GetActorLocation();
	bHasPrevActorLocation = true;
	AmbientVocalTimer = FMath::FRandRange(5.0f, 10.0f);
	ChaseVocalTimer = FMath::FRandRange(4.5f, 7.5f);
	ArmOrganicTime = FMath::FRandRange(0.f, 10.f);
	PatrolLookTimer = FMath::FRandRange(1.2f, 2.8f);
	PatrolPostureMode = bPreferQuadruped ? 1 : 2;
	PatrolPostureTimer = bPreferQuadruped ? FMath::FRandRange(7.5f, 11.5f) : FMath::FRandRange(2.5f, 4.0f);
	bIsCrouchStalking = bPreferQuadruped;
	CurrentCrouchStalkAlpha = bPreferQuadruped ? 1.f : 0.f;
	SuspiciousTiltSign = FMath::RandBool() ? 1.f : -1.f;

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
		EnsureSkeletonCache();
		ResetFootTargets(ComputeGroundZ());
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

	if (VocalJawPulseTimer > 0.f)
	{
		VocalJawPulseTimer = FMath::Max(0.f, VocalJawPulseTimer - DeltaTime);
	}

	if (JawRoarBurstTimer > 0.f)
	{
		JawRoarBurstTimer = FMath::Max(0.f, JawRoarBurstTimer - DeltaTime);
	}

	if (DisappointedShakeTimer > 0.f)
	{
		DisappointedShakeTimer = FMath::Max(0.f, DisappointedShakeTimer - DeltaTime);
	}

	if (bShowcaseMode)
	{
		ShowcaseActionElapsed += DeltaTime;
	}

	const EPSRaptorState CurrentState = GetCurrentState();
	UpdateProceduralAnimation(DeltaTime);
	if (!bShowcaseMode)
	{
		UpdateAmbientVocalizations(DeltaTime, CurrentState);
		UpdateBreathAudio(CurrentState);
		CheckCaptureOverlap();
	}
	else
	{
		UpdateBreathAudio(CurrentState);
	}
}

void APSRaptorCharacter::SetCrouchStalking(bool bInCrouchStalking)
{
	SetQuadrupedStance(bInCrouchStalking);
}

void APSRaptorCharacter::SetQuadrupedStance(bool bEnableQuadruped)
{
	bIsCrouchStalking = bEnableQuadruped;
	PatrolPostureMode = bEnableQuadruped ? 1 : 2;
	PatrolPostureTimer = bEnableQuadruped ? FMath::FRandRange(7.5f, 12.0f) : FMath::FRandRange(2.4f, 4.0f);
}

void APSRaptorCharacter::PlaySpotVocal(float Distance)
{
	UPSAudioHelper::PlayRaptorSpotVocal(this, GetHeadAudioLocation(), Distance, 1.05f);
	VocalJawPulseTimer = 0.85f;
}

void APSRaptorCharacter::TriggerSneakAmbushHiss()
{
	UPSAudioHelper::PlayRaptorAttackHiss(this, GetHeadAudioLocation(), 1.25f);
	TriggerJawRoarBurst(1.15f);
}

void APSRaptorCharacter::TriggerDisappointedHeadShake()
{
	DisappointedShakeDuration = 1.4f;
	DisappointedShakeTimer = DisappointedShakeDuration;
}

void APSRaptorCharacter::SetShowcaseMode(bool bEnabled, bool bWalkInPlace)
{
	bShowcaseMode = bEnabled;
	bShowcaseWalkInPlace = bWalkInPlace;
	if (bShowcaseMode)
	{
		bCaptureTriggered = false;
		if (BreathAudioComp && BreathAudioComp->IsPlaying())
		{
			BreathAudioComp->FadeOut(0.25f, 0.f);
		}
	}
}

void APSRaptorCharacter::TriggerShowcaseAction(int32 ActionIndex)
{
	bShowcaseMode = true;
	ActiveShowcaseAction = ActionIndex;
	ShowcaseActionElapsed = 0.f;
	bShowcaseSneakHissTriggered = false;
	bIsChaseTelegraphing = false;
	DisappointedShakeTimer = 0.f;

	switch (ActionIndex)
	{
	case 1: // Quadruped Patrol
		bPreferQuadruped = true;
		SetQuadrupedStance(true);
		UPSAudioHelper::PlayRandomRaptorPatrolVocal(this, GetHeadAudioLocation(), 1.0f);
		VocalJawPulseTimer = 0.75f;
		break;

	case 2: // Biped Patrol
		bPreferQuadruped = false;
		SetQuadrupedStance(false);
		UPSAudioHelper::PlayRandomRaptorPatrolVocal(this, GetHeadAudioLocation(), 1.0f);
		VocalJawPulseTimer = 0.75f;
		break;

	case 3: // Biped Chase Run
		SetQuadrupedStance(false);
		TriggerJawRoarBurst(1.25f);
		UPSAudioHelper::PlayRandomRaptorChaseVocal(this, GetHeadAudioLocation(), 1.15f);
		break;

	case 4: // Attack Hiss Lunge
		SetQuadrupedStance(false);
		TriggerSneakAmbushHiss();
		break;

	case 5: // Search Scan + Growl
		SetQuadrupedStance(true);
		UPSAudioHelper::PlayRandomRaptorSearchVocal(this, GetHeadAudioLocation(), 1.0f);
		VocalJawPulseTimer = 0.85f;
		break;

	case 6: // SneakAttack Stalk + Jumpscare
		SetQuadrupedStance(true);
		break;

	case 7: // Roar Scream / Screech
		SetQuadrupedStance(false);
		TriggerJawRoarBurst(1.50f);
		UPSAudioHelper::PlayRandomRaptorChaseVocal(this, GetHeadAudioLocation(), 1.20f);
		break;

	case 8: // Curious Head-Tilt + Tail Wiggle
		SetQuadrupedStance(true);
		SuspiciousTiltSign = (FMath::RandBool()) ? 1.f : -1.f;
		TargetHeadRoll = SuspiciousTiltSign * 28.f;
		PlaySpotVocal(800.f);
		break;

	case 9: // Bend Down Low Quadruped Look-Up
		SetQuadrupedStance(true);
		UPSAudioHelper::PlayRandomRaptorPatrolVocal(this, GetHeadAudioLocation(), 1.0f);
		break;

	case 0: // Stand Up Tall Bipedal Scan
		SetQuadrupedStance(false);
		UPSAudioHelper::PlayRandomRaptorPatrolVocal(this, GetHeadAudioLocation(), 0.95f);
		break;

	case 10: // Disappointed Head Shake
		TriggerDisappointedHeadShake();
		UPSAudioHelper::PlayRandomRaptorSearchVocal(this, GetHeadAudioLocation(), 1.0f);
		break;

	case 11: // Glass-Door Strike / Reroute
		SetQuadrupedStance(false);
		PlayDoorRamFeedback();
		TriggerJawRoarBurst(0.9f);
		break;

	default:
		break;
	}
}

void APSRaptorCharacter::EnsureSkeletonCache()
{
	if (bSkeletonCacheInitialized || !IndoraptorPoseableMesh)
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

	CachedRefPoseCS.SetNumUninitialized(NumBones);
	for (int32 i = 0; i < NumBones; ++i)
	{
		const int32 ParentIdx = RefSkeleton.GetParentIndex(i);
		CachedRefPoseCS[i] = (ParentIdx == INDEX_NONE) ? RefPose[i] : (RefPose[i] * CachedRefPoseCS[ParentIdx]);
	}

	auto InitLegChain = [&](
		FPSRaptorLegChainIndices& Chain,
		const FName ThighName,
		const FName KneeName,
		const FName HorselinkName,
		const FName AnkleName,
		const FName ToeAName,
		const FName ToeBName,
		const FName ToeCName)
	{
		Chain.Thigh = IndoraptorPoseableMesh->GetBoneIndex(ThighName);
		Chain.Knee = IndoraptorPoseableMesh->GetBoneIndex(KneeName);
		Chain.Horselink = IndoraptorPoseableMesh->GetBoneIndex(HorselinkName);
		Chain.Ankle = IndoraptorPoseableMesh->GetBoneIndex(AnkleName);
		Chain.ToeTips[0] = IndoraptorPoseableMesh->GetBoneIndex(ToeAName);
		Chain.ToeTips[1] = IndoraptorPoseableMesh->GetBoneIndex(ToeBName);
		Chain.ToeTips[2] = IndoraptorPoseableMesh->GetBoneIndex(ToeCName);
		Chain.bValid = (Chain.Thigh >= 0 && Chain.Knee >= 0 && Chain.Horselink >= 0 && Chain.Ankle >= 0);
		if (Chain.bValid)
		{
			const FVector ThighLoc = CachedRefPoseCS[Chain.Thigh].GetLocation();
			const FVector KneeLoc = CachedRefPoseCS[Chain.Knee].GetLocation();
			const FVector AnkleLoc = CachedRefPoseCS[Chain.Ankle].GetLocation();
			Chain.UpperLenCS = FVector::Dist(KneeLoc, ThighLoc);
			Chain.LowerLenCS = FVector::Dist(AnkleLoc, KneeLoc);
			// In Object_178 CS, -Y is up; rest-pose ground is at Y = 0
			Chain.RefAnkleHeightCS = FMath::Max(6.f, -AnkleLoc.Y);
		}
	};

	InitLegChain(
		RightLegChain,
		TEXT("leg-right-thigh_090"),
		TEXT("leg-right-knee_091"),
		TEXT("leg-right-horselink_092"),
		TEXT("leg-right-ankle_093"),
		TEXT("leg-right-toe-a-2_end_0163"),
		TEXT("leg-right-toe-b-3_end_0162"),
		TEXT("leg-right-toe-c-3_end_0161"));

	InitLegChain(
		LeftLegChain,
		TEXT("leg-left-thigh_0107"),
		TEXT("leg-left-knee_0108"),
		TEXT("leg-left-horselink_0109"),
		TEXT("leg-left-ankle_0110"),
		TEXT("leg-left-toe-a-2_end_0168"),
		TEXT("leg-left-toe-b-3_end_0166"),
		TEXT("leg-left-toe-c-3_end_0167"));

	auto InitArmChain = [&](
		FPSRaptorArmChainIndices& Chain,
		const FName Sh2, const FName Elb, const FName Wr,
		const FName P1, const FName P2, const FName P3, const FName P4,
		const FName Fa1, const FName Fa2, const FName FaEnd,
		const FName Fb1, const FName Fb2, const FName Fb3, const FName FbEnd,
		const FName Fc1, const FName Fc2, const FName Fc3, const FName FcEnd,
		const FName Fd1, const FName Fd2, const FName Fd3, const FName FdEnd)
	{
		Chain.Shoulder2 = IndoraptorPoseableMesh->GetBoneIndex(Sh2);
		Chain.Elbow = IndoraptorPoseableMesh->GetBoneIndex(Elb);
		Chain.Wrist = IndoraptorPoseableMesh->GetBoneIndex(Wr);
		Chain.Palms[0] = IndoraptorPoseableMesh->GetBoneIndex(P1);
		Chain.Palms[1] = IndoraptorPoseableMesh->GetBoneIndex(P2);
		Chain.Palms[2] = IndoraptorPoseableMesh->GetBoneIndex(P3);
		Chain.Palms[3] = IndoraptorPoseableMesh->GetBoneIndex(P4);
		Chain.Finger1[0] = IndoraptorPoseableMesh->GetBoneIndex(Fa1);
		Chain.Finger1[1] = IndoraptorPoseableMesh->GetBoneIndex(Fb1);
		Chain.Finger1[2] = IndoraptorPoseableMesh->GetBoneIndex(Fc1);
		Chain.Finger1[3] = IndoraptorPoseableMesh->GetBoneIndex(Fd1);
		Chain.Finger2[0] = IndoraptorPoseableMesh->GetBoneIndex(Fa2);
		Chain.Finger2[1] = IndoraptorPoseableMesh->GetBoneIndex(Fb2);
		Chain.Finger2[2] = IndoraptorPoseableMesh->GetBoneIndex(Fc2);
		Chain.Finger2[3] = IndoraptorPoseableMesh->GetBoneIndex(Fd2);
		Chain.Finger3[0] = INDEX_NONE;
		Chain.Finger3[1] = IndoraptorPoseableMesh->GetBoneIndex(Fb3);
		Chain.Finger3[2] = IndoraptorPoseableMesh->GetBoneIndex(Fc3);
		Chain.Finger3[3] = IndoraptorPoseableMesh->GetBoneIndex(Fd3);
		Chain.FingerEnds[0] = IndoraptorPoseableMesh->GetBoneIndex(FaEnd);
		Chain.FingerEnds[1] = IndoraptorPoseableMesh->GetBoneIndex(FbEnd);
		Chain.FingerEnds[2] = IndoraptorPoseableMesh->GetBoneIndex(FcEnd);
		Chain.FingerEnds[3] = IndoraptorPoseableMesh->GetBoneIndex(FdEnd);
		Chain.bValid = (Chain.Shoulder2 >= 0 && Chain.Elbow >= 0 && Chain.Wrist >= 0);
		if (Chain.bValid)
		{
			const FVector ShLoc = CachedRefPoseCS[Chain.Shoulder2].GetLocation();
			const FVector ElbLoc = CachedRefPoseCS[Chain.Elbow].GetLocation();
			const FVector WrLoc = CachedRefPoseCS[Chain.Wrist].GetLocation();
			Chain.UpperLenCS = FVector::Dist(ElbLoc, ShLoc);
			Chain.LowerLenCS = FVector::Dist(WrLoc, ElbLoc);
		}
	};

	InitArmChain(
		RightArmChain,
		TEXT("arm-right-shoulder-2_039"), TEXT("arm-right-elbow_040"), TEXT("arm-right-wrist_041"),
		TEXT("arm-right-palm-1_042"), TEXT("arm-right-palm-2_045"), TEXT("arm-right-palm-3_049"), TEXT("arm-right-palm-4_053"),
		TEXT("arm-right-finger-a-1_043"), TEXT("arm-right-finger-a-2_044"), TEXT("arm-right-finger-a-2_end_0147"),
		TEXT("arm-right-finger-b-1_046"), TEXT("arm-right-finger-b-2_047"), TEXT("arm-right-finger-b-3_048"), TEXT("arm-right-finger-b-3_end_0148"),
		TEXT("arm-right-finger-c-1_050"), TEXT("arm-right-finger-c-2_051"), TEXT("arm-right-finger-c-3_052"), TEXT("arm-right-finger-c-3_end_0149"),
		TEXT("arm-right-finger-d-1_054"), TEXT("arm-right-finger-d-2_055"), TEXT("arm-right-finger-d-3_056"), TEXT("arm-right-finger-d-3_end_0150"));

	InitArmChain(
		LeftArmChain,
		TEXT("arm-left-shoulder-2_061"), TEXT("arm-left-elbow_062"), TEXT("arm-left-wrist_063"),
		TEXT("arm-left-palm-1_064"), TEXT("arm-left-palm-2_067"), TEXT("arm-left-palm-3_071"), TEXT("arm-left-palm-4_075"),
		TEXT("arm-left-finger-a-1_065"), TEXT("arm-left-finger-a-2_066"), TEXT("arm-left-finger-a-2_end_0154"),
		TEXT("arm-left-finger-b-1_068"), TEXT("arm-left-finger-b-2_069"), TEXT("arm-left-finger-b-3_070"), TEXT("arm-left-finger-b-3_end_0155"),
		TEXT("arm-left-finger-c-1_072"), TEXT("arm-left-finger-c-2_073"), TEXT("arm-left-finger-c-3_074"), TEXT("arm-left-finger-c-3_end_0156"),
		TEXT("arm-left-finger-d-1_076"), TEXT("arm-left-finger-d-2_077"), TEXT("arm-left-finger-d-3_078"), TEXT("arm-left-finger-d-3_end_0157"));

	bSkeletonCacheInitialized = true;
}

float APSRaptorCharacter::ComputeGroundZ() const
{
	const float CapsuleHalfHeight = GetCapsuleComponent() ? GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight() : 148.f;
	const FVector ActorLoc = GetActorLocation();
	const float CapsuleBottomZ = ActorLoc.Z - CapsuleHalfHeight;

	if (const UWorld* World = GetWorld())
	{
		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(RaptorGroundZ), false, this);
		const FVector TraceStart(ActorLoc.X, ActorLoc.Y, ActorLoc.Z);
		const FVector TraceEnd(ActorLoc.X, ActorLoc.Y, CapsuleBottomZ - 35.f);
		if (World->LineTraceSingleByChannel(Hit, TraceStart, TraceEnd, ECC_WorldStatic, Params))
		{
			if (FMath::Abs(Hit.ImpactPoint.Z - CapsuleBottomZ) <= 35.f)
			{
				return Hit.ImpactPoint.Z;
			}
		}
	}

	return CapsuleBottomZ;
}

float APSRaptorCharacter::ComputeForwardWallPullback() const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return 0.f;
	}

	const FVector Start = GetActorLocation();
	const FVector Forward = GetActorForwardVector().GetSafeNormal2D();
	if (Forward.IsNearlyZero())
	{
		return 0.f;
	}

	const FVector End = Start + Forward * 160.f;
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(RaptorWallClipSweep), false, this);
	if (World->SweepSingleByChannel(Hit, Start, End, FQuat::Identity, ECC_WorldStatic, FCollisionShape::MakeSphere(40.f), Params))
	{
		const float PenetrationAlpha = FMath::Clamp(1.f - (Hit.Distance / 160.f), 0.f, 1.f);
		return -85.f * PenetrationAlpha;
	}

	return 0.f;
}

void APSRaptorCharacter::ResetFootTargets(float GroundZ)
{
	const FVector ActorLoc = GetActorLocation();
	const FVector Forward2D = GetActorForwardVector().GetSafeNormal2D();
	const FVector Right2D = GetActorRightVector().GetSafeNormal2D();
	const float FootLateralOffset = 11.2f * IndoraptorMeshScale;
	const float NeutralForward = -1.5f * IndoraptorMeshScale;

	const FVector BaseFloor(ActorLoc.X, ActorLoc.Y, GroundZ);
	PinnedRightFootWorld = BaseFloor + Forward2D * NeutralForward + Right2D * FootLateralOffset;
	PinnedLeftFootWorld = BaseFloor + Forward2D * NeutralForward - Right2D * FootLateralOffset;
	SwingStartRightFootWorld = PinnedRightFootWorld;
	SwingStartLeftFootWorld = PinnedLeftFootWorld;
	bPrevRightInStance = true;
	bPrevLeftInStance = true;
	bFootTargetsInitialized = true;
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

void APSRaptorCharacter::OnFootPlant(bool bIsRightFoot)
{
	if (bCaptureTriggered || IsFlinching())
	{
		return;
	}

	const UCharacterMovementComponent* MoveComp = GetCharacterMovement();
	if (!bShowcaseMode && MoveComp && !MoveComp->IsMovingOnGround())
	{
		return;
	}

	if (!bShowcaseMode && GetVelocity().Size2D() <= 25.f)
	{
		return;
	}

	const EPSRaptorState State = GetCurrentState();

	// Silent during SneakAttack (and during Showcase Action 6 stealth stalk phase)
	if (State == EPSRaptorState::SneakAttack || (bShowcaseMode && ActiveShowcaseAction == 6 && !bShowcaseSneakHissTriggered))
	{
		return;
	}

	const bool bIsRunning = bShowcaseMode
		? (ActiveShowcaseAction == 3)
		: (State == EPSRaptorState::Chase);

	// +50% louder heavy footsteps: 1.5f walk/patrol, 1.65f chase
	const float StepVolume = bIsRunning ? 1.65f : 1.5f;

	const float CapsuleHalfHeight = GetCapsuleComponent() ? GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight() : 148.f;
	const FVector FootOffset = GetActorRightVector() * (bIsRightFoot ? 34.f : -34.f) - FVector(0.f, 0.f, CapsuleHalfHeight);
	const FVector FootLoc = GetActorLocation() + FootOffset;
	UPSAudioHelper::PlayRandomRaptorFootstep(this, FootLoc, bIsRunning, StepVolume);

	// Subtle close-range footstep camera shake (<= 1200 cm from player, scaled gently by distance & walk vs chase)
	if (const UWorld* World = GetWorld())
	{
		if (APSPlayerCharacter* PlayerChar = Cast<APSPlayerCharacter>(UGameplayStatics::GetPlayerPawn(World, 0)))
		{
			const float DistToPlayer = FVector::Dist(GetActorLocation(), PlayerChar->GetActorLocation());
			if (DistToPlayer <= FootstepShakeRadius)
			{
				const float DistAlpha = FMath::Clamp(1.f - (DistToPlayer / FootstepShakeRadius), 0.f, 1.f);
				const float BaseIntensity = bIsRunning ? 0.36f : 0.16f;
				const float ShakeIntensity = BaseIntensity * FMath::Pow(DistAlpha, 1.25f);
				if (ShakeIntensity > 0.02f)
				{
					PlayerChar->TriggerCameraShake(ShakeIntensity, bIsRunning ? 0.22f : 0.16f);
				}
			}
		}
	}
}

void APSRaptorCharacter::TriggerJawRoarBurst(float Duration)
{
	JawRoarBurstDuration = FMath::Max(0.35f, Duration);
	JawRoarBurstTimer = JawRoarBurstDuration;
}

void APSRaptorCharacter::UpdateAmbientVocalizations(float DeltaTime, EPSRaptorState State)
{
	if (bCaptureTriggered || IsFlinching() || bIsChaseTelegraphing || State == EPSRaptorState::SneakAttack)
	{
		return;
	}

	if (const UWorld* World = GetWorld())
	{
		if (const APSGameMode* GM = World->GetAuthGameMode<APSGameMode>())
		{
			if (GM->GetMatchState() != EPSMatchState::Playing)
			{
				return;
			}
		}
	}

	// Intermittent chase screams/screeches every 4.5-7.5s while actively pursuing (triggers wide jaw-roar burst)
	if (State == EPSRaptorState::Chase)
	{
		ChaseVocalTimer -= DeltaTime;
		if (ChaseVocalTimer <= 0.f)
		{
			ChaseVocalTimer = FMath::FRandRange(4.5f, 7.5f);
			UPSAudioHelper::PlayRandomRaptorChaseVocal(this, GetHeadAudioLocation(), 1.15f);
			TriggerJawRoarBurst(FMath::FRandRange(1.05f, 1.40f));
		}
		return;
	}

	if (State != EPSRaptorState::Patrol && State != EPSRaptorState::Investigate && State != EPSRaptorState::Search)
	{
		return;
	}

	AmbientVocalTimer -= DeltaTime;
	if (AmbientVocalTimer <= 0.f)
	{
		AmbientVocalTimer = FMath::FRandRange(5.0f, 10.0f);
		if (State == EPSRaptorState::Patrol)
		{
			UPSAudioHelper::PlayRandomRaptorPatrolVocal(this, GetHeadAudioLocation(), 1.0f);
		}
		else
		{
			UPSAudioHelper::PlayRandomRaptorSearchVocal(this, GetHeadAudioLocation(), 1.0f);
		}
		VocalJawPulseTimer = 0.85f;
	}
}

void APSRaptorCharacter::UpdateBreathAudio(EPSRaptorState State)
{
	bool bMatchPlaying = true;
	const UWorld* World = GetWorld();
	if (World)
	{
		if (const APSGameMode* GM = World->GetAuthGameMode<APSGameMode>())
		{
			bMatchPlaying = (GM->GetMatchState() == EPSMatchState::Playing);
		}
	}

	float TargetVolume = 0.f;
	if (!bShowcaseMode && bMatchPlaying && !bCaptureTriggered && !IsFlinching() && State != EPSRaptorState::SneakAttack && World)
	{
		if (const APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(World, 0))
		{
			const float DistToPlayer = FVector::Dist(GetActorLocation(), PlayerPawn->GetActorLocation());
			if (DistToPlayer <= 1000.f)
			{
				const float ProximityAlpha = FMath::Clamp(1.f - (DistToPlayer / 1000.f), 0.f, 1.f);
				const float StateScale = (State == EPSRaptorState::Chase) ? 0.75f : 1.0f;
				TargetVolume = FMath::Lerp(0.45f, 0.95f, ProximityAlpha) * StateScale;
			}
			else if (DistToPlayer <= 1200.f && BreathAudioComp && BreathAudioComp->IsPlaying())
			{
				// Hysteresis fade zone (1000..1200 cm) to prevent abrupt cutoffs
				const float FadeAlpha = FMath::Clamp(1.f - ((DistToPlayer - 1000.f) / 200.f), 0.f, 1.f);
				TargetVolume = 0.45f * FadeAlpha;
			}
		}
	}

	if (TargetVolume > 0.02f)
	{
		if (!BreathAudioComp && !bBreathLoopAttempted)
		{
			bBreathLoopAttempted = true;
			USceneComponent* AttachTarget = IndoraptorPivot ? IndoraptorPivot.Get() : (HeadPivot ? HeadPivot.Get() : GetRootComponent());
			BreathAudioComp = UPSAudioHelper::SpawnAttachedLoop(AttachTarget, UPSAudioHelper::GetRaptorRumbleLoopPath(), true, TargetVolume);
			if (BreathAudioComp)
			{
				BreathAudioComp->bAllowSpatialization = true;
				BreathAudioComp->bOverrideAttenuation = true;
				BreathAudioComp->AttenuationOverrides.bSpatialize = true;
				BreathAudioComp->AttenuationOverrides.bEnableOcclusion = true;
				BreathAudioComp->AttenuationOverrides.AttenuationShapeExtents = FVector(260.f, 0.f, 0.f);
				BreathAudioComp->AttenuationOverrides.FalloffDistance = 1350.f;
				LastAppliedBreathVolume = TargetVolume;
			}
		}
		else if (BreathAudioComp)
		{
			if (!BreathAudioComp->IsPlaying())
			{
				BreathAudioComp->FadeIn(0.45f, TargetVolume);
				LastAppliedBreathVolume = TargetVolume;
			}
			else if (!FMath::IsNearlyEqual(LastAppliedBreathVolume, TargetVolume, 0.02f))
			{
				BreathAudioComp->AdjustVolume(0.30f, TargetVolume);
				LastAppliedBreathVolume = TargetVolume;
			}
		}
	}
	else if (BreathAudioComp && BreathAudioComp->IsPlaying())
	{
		BreathAudioComp->FadeOut(0.45f, 0.f);
		LastAppliedBreathVolume = 0.f;
	}
}

void APSRaptorCharacter::ApplySkeletalBonePose(const FPSRaptorBonePoseParams& Pose)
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

	EnsureSkeletonCache();

	// Component-space anatomical axes of Object_178 (+Z forward, -Y up, +X left, -X right):
	//  AxisPitch (+X): +Angle pitches +Z (snout) UP (-Y) and swings +Y (limb) FORWARD (+Z).
	//  AxisYaw   (-Y): +Angle yaws +Z (snout) RIGHT (-X).
	//  AxisRoll  (+Z): +Angle rolls top (-Y) LEFT (+X).
	static const FVector AxisPitch(1.f, 0.f, 0.f);
	static const FVector AxisYaw(0.f, -1.f, 0.f);
	static const FVector AxisRoll(0.f, 0.f, 1.f);

	TArray<FQuat> BoneDeltaCS;
	BoneDeltaCS.Init(FQuat::Identity, NumBones);

	auto SetBoneDeltaByIdx = [&](const int32 Idx, const float PitchDeg, const float YawDeg, const float RollDeg)
	{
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

	auto SetBoneDelta = [&](const FName BoneName, const float PitchDeg, const float YawDeg, const float RollDeg)
	{
		SetBoneDeltaByIdx(IndoraptorPoseableMesh->GetBoneIndex(BoneName), PitchDeg, YawDeg, RollDeg);
	};

	const float GaitRad = Pose.GaitPhaseRad;
	const float StrideW = Pose.StrideWeight;
	const float CrouchA = FMath::Clamp(Pose.CrouchStalkAlpha, 0.f, 1.f);
	const float SprintPumpA = FMath::Clamp(Pose.ArmSprintPumpAlpha, 0.f, 1.f);
	const float SinGait = FMath::Sin(GaitRad);
	const float CosGait = FMath::Cos(GaitRad);
	const float BreathWave = FMath::Sin(IdleBreathTime);

	// 1. Pelvis weight shift & grounded lean over the planted leg + turn banking
	const float PelvisPitch = -Pose.SpinePitchDeg * 0.16f - FMath::Max(0.f, FMath::Sin(2.f * GaitRad + 0.35f)) * 2.8f * StrideW;
	const float PelvisYaw = -CosGait * 6.5f * StrideW + Pose.SpineYawDeg * 0.2f;
	const float PelvisRoll = (-SinGait * 6.0f * StrideW) - Pose.TurnBankDeg * 0.45f;
	SetBoneDelta(TEXT("pelvis_01"), PelvisPitch, PelvisYaw, PelvisRoll);

	// 2. Fallback FK leg stride (only used if 2-bone Foot IK is disabled or chains unavailable)
	if (!Pose.bUseFootIK || !RightLegChain.bValid || !LeftLegChain.bValid)
	{
		auto ApplyFallbackLegStride = [&](const float LegPhase, const FPSRaptorLegChainIndices& Chain)
		{
			const float ForeBack = FMath::Cos(LegPhase);
			const float SinLeg = FMath::Sin(LegPhase);
			const float Lift = FMath::Max(0.f, -SinLeg);
			const float StanceMid = FMath::Max(0.f, SinLeg);
			const float PushOff = FMath::Max(0.f, -ForeBack) * (1.f - Lift * 0.5f);
			const float PlantImpact = FMath::Max(0.f, ForeBack) * StanceMid;

			SetBoneDeltaByIdx(Chain.Thigh, (ForeBack * 26.f + Lift * 22.f) * StrideW, 0.f, 0.f);
			SetBoneDeltaByIdx(Chain.Knee, (-Lift * 44.f - PlantImpact * 12.f + PushOff * 14.f) * StrideW, 0.f, 0.f);
			SetBoneDeltaByIdx(Chain.Horselink, (Lift * 36.f - PushOff * 16.f + StanceMid * 6.f) * StrideW, 0.f, 0.f);
			SetBoneDeltaByIdx(Chain.Ankle, (-Lift * 24.f + PushOff * 10.f - ForeBack * 8.f) * StrideW, 0.f, 0.f);
		};
		ApplyFallbackLegStride(GaitRad, RightLegChain);
		ApplyFallbackLegStride(GaitRad + PI, LeftLegChain);
	}

	// 3. Subtle heavy 9-bone tail counterbalance wave (+ slight predatory tail-tip wiggle during Curious/SuspiciousLockOn)
	static const FName TailBones[9] = {
		TEXT("tail-1_081"), TEXT("tail-2_082"), TEXT("tail-3_083"),
		TEXT("tail-4_084"), TEXT("tail-5_085"), TEXT("tail-6_086"),
		TEXT("tail-7_087"), TEXT("tail-8_088"), TEXT("tail-9_089")
	};
	for (int32 k = 0; k < 9; ++k)
	{
		const float SegFrac = static_cast<float>(k) / 8.f;
		const float SegPhase = Pose.TailWavePhaseRad - static_cast<float>(k) * 0.46f;
		const float BaseWeight = 0.35f + 0.10f * static_cast<float>(k);
		const float CuriousTipBoost = Pose.TailTipWiggleWeight * (0.25f + 1.15f * SegFrac * SegFrac);
		const float SegYaw = FMath::Sin(SegPhase) * Pose.TailAmpDeg * (BaseWeight + CuriousTipBoost)
			- Pose.TurnBankDeg * (0.12f + 0.025f * static_cast<float>(k));
		const float SegPitch = FMath::Cos(SegPhase * 0.5f) * (Pose.TailAmpDeg * 0.10f)
			+ Pose.SpinePitchDeg * 0.02f
			+ Pose.TailPitchBiasDeg * (0.24f - 0.012f * static_cast<float>(k));
		SetBoneDelta(TailBones[k], SegPitch, SegYaw, 0.f);
	}

	// 4. Expressive Spine, Neck, Head & Jaw (aggressive horizontal sprint line + head-leveling eye lock)
	const float SpineCounterYaw = CosGait * 4.5f * StrideW + Pose.SpineYawDeg;
	const float SpineStepRoll = (SinGait * 2.4f * StrideW) - Pose.TurnBankDeg * 0.14f;
	SetBoneDelta(TEXT("spine-lower_04"), Pose.SpinePitchDeg * 0.25f + BreathWave * 0.7f, SpineCounterYaw * 0.35f, SpineStepRoll);
	SetBoneDelta(TEXT("spine-middle-1_05"), Pose.SpinePitchDeg * 0.25f + BreathWave * 0.8f, SpineCounterYaw * 0.30f, SpineStepRoll);
	SetBoneDelta(TEXT("spine-middle-2_06"), Pose.SpinePitchDeg * 0.25f + BreathWave * 0.6f, SpineCounterYaw * 0.20f, SpineStepRoll * 0.8f);
	SetBoneDelta(TEXT("spine-upper_07"), Pose.SpinePitchDeg * 0.25f, SpineCounterYaw * 0.15f, SpineStepRoll * 0.5f);

	SetBoneDelta(TEXT("head-neck-lower_011"), Pose.NeckPitchDeg * 0.30f, Pose.NeckYawDeg * 0.18f, Pose.HeadRollDeg * 0.10f);
	SetBoneDelta(TEXT("head-neck-middle-1_012"), Pose.NeckPitchDeg * 0.26f, Pose.NeckYawDeg * 0.18f, Pose.HeadRollDeg * 0.15f);
	SetBoneDelta(TEXT("head-neck-middle-2_013"), Pose.NeckPitchDeg * 0.22f, Pose.NeckYawDeg * 0.16f, Pose.HeadRollDeg * 0.20f);
	SetBoneDelta(TEXT("head-neck-middle-3_014"), Pose.NeckPitchDeg * 0.14f, Pose.NeckYawDeg * 0.16f, Pose.HeadRollDeg * 0.20f);
	SetBoneDelta(TEXT("head-neck-upper_015"), Pose.NeckPitchDeg * 0.08f + Pose.HeadLevelCompPitchDeg, Pose.NeckYawDeg * 0.32f, Pose.HeadRollDeg * 0.35f);

	// Jaw opens downward (-Pitch around +X axis)
	SetBoneDelta(TEXT("head-jaw_016"), -FMath::Clamp(Pose.JawOpenDeg, 0.f, 52.f), 0.f, 0.f);

	// 5. Natural Anatomical Forearms & Hands (NO exaggerated claw-splaying, NO forced straight-forward pointing!)
	//    - Bipedal Patrol/Idle: Elbows comfortably bent & tucked with subtle organic sway.
	//    - Bipedal Chase Sprint: Natural athletic pumping arm motion synchronized with stride.
	auto ApplyArmAndHandFK = [&](const FPSRaptorArmChainIndices& Arm, const bool bIsRight)
	{
		if (!Arm.bValid)
		{
			return;
		}
		const float SideSign = bIsRight ? 1.f : -1.f;
		const float ArmStrideOsc = (bIsRight ? -CosGait : CosGait) * FMath::Min(1.f, StrideW);

		// Subtle organic non-harmonic forearm drift during Patrol/Idle (fades out during sprint)
		const float OrganicWeight = 1.f - SprintPumpA;
		const float OrganicPhase = Pose.ArmOrganicPhase * (bIsRight ? 0.73f : 0.89f) + (bIsRight ? 0.f : 1.9f);
		const float OrganicShPitch = FMath::Sin(OrganicPhase) * 3.2f * OrganicWeight;
		const float OrganicElbPitch = FMath::Cos(OrganicPhase * 0.78f + 0.6f) * 4.0f * OrganicWeight;
		const float OrganicWrPitch = FMath::Sin(OrganicPhase * 1.15f + 1.1f) * 4.2f * OrganicWeight;
		const float OrganicWrRoll = SideSign * FMath::Cos(OrganicPhase * 0.65f) * 3.5f * OrganicWeight;

		const float ShPitch = FMath::Lerp(
			2.f + ArmStrideOsc * 6.f + OrganicShPitch,
			-6.f + ArmStrideOsc * 20.f,
			SprintPumpA);
		const float ShYaw = SideSign * FMath::Lerp(-3.f, 6.f, SprintPumpA);
		const float ShRoll = SideSign * FMath::Lerp(8.f, 11.f, SprintPumpA);

		const float ElbPitch = FMath::Lerp(
			58.f + BreathWave * 2.0f + OrganicElbPitch,
			72.f + ArmStrideOsc * 11.f,
			SprintPumpA);
		const float ElbYaw = SideSign * FMath::Lerp(-4.f, -5.f, SprintPumpA);

		const float WrPitch = FMath::Lerp(-18.f + OrganicWrPitch, -20.f + ArmStrideOsc * 5.f, SprintPumpA);
		const float WrYaw = SideSign * FMath::Lerp(-5.f, -6.f, SprintPumpA);
		const float WrRoll = SideSign * FMath::Lerp(16.f, 20.f, SprintPumpA) + OrganicWrRoll;

		SetBoneDeltaByIdx(Arm.Shoulder2, ShPitch, ShYaw, ShRoll);
		SetBoneDeltaByIdx(Arm.Elbow, ElbPitch, ElbYaw, 0.f);
		SetBoneDeltaByIdx(Arm.Wrist, WrPitch, WrYaw, WrRoll);

		// Natural relaxed anatomical finger curvature (zero exaggerated claw splaying)
		static const float NaturalFingerYaw[4] = { 4.f, 1.5f, -1.5f, -4.f };
		for (int32 f = 0; f < 4; ++f)
		{
			const float FingerYaw = SideSign * NaturalFingerYaw[f];
			SetBoneDeltaByIdx(Arm.Palms[f], -3.f, FingerYaw * 0.5f, 0.f);
			SetBoneDeltaByIdx(Arm.Finger1[f], -7.f, FingerYaw * 0.5f, 0.f);
			SetBoneDeltaByIdx(Arm.Finger2[f], -14.f, 0.f, 0.f);
			if (Arm.Finger3[f] >= 0)
			{
				SetBoneDeltaByIdx(Arm.Finger3[f], -18.f, 0.f, 0.f);
			}
		}
	};

	ApplyArmAndHandFK(RightArmChain, true);
	ApplyArmAndHandFK(LeftArmChain, false);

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

	// Helper to recompute CurrentCS for a modified bone and all of its descendants (topologically sorted)
	TArray<uint8> DirtyMask;
	DirtyMask.SetNumZeroed(NumBones);
	auto RecomputeSubtree = [&](const int32 RootBoneIdx)
	{
		if (RootBoneIdx < 0 || RootBoneIdx >= NumBones)
		{
			return;
		}
		FMemory::Memzero(DirtyMask.GetData(), NumBones);
		DirtyMask[RootBoneIdx] = 1;
		const int32 RootParent = RefSkeleton.GetParentIndex(RootBoneIdx);
		CurrentCS[RootBoneIdx] = (RootParent == INDEX_NONE)
			? IndoraptorPoseableMesh->BoneSpaceTransforms[RootBoneIdx]
			: (IndoraptorPoseableMesh->BoneSpaceTransforms[RootBoneIdx] * CurrentCS[RootParent]);

		for (int32 i = RootBoneIdx + 1; i < NumBones; ++i)
		{
			const int32 ParentIdx = RefSkeleton.GetParentIndex(i);
			if (ParentIdx >= 0 && DirtyMask[ParentIdx])
			{
				DirtyMask[i] = 1;
				CurrentCS[i] = IndoraptorPoseableMesh->BoneSpaceTransforms[i] * CurrentCS[ParentIdx];
			}
		}
	};

	auto ApplyCSRotationDeltaToBone = [&](const int32 BoneIdx, const FQuat& DeltaCS)
	{
		if (BoneIdx < 0 || BoneIdx >= NumBones || DeltaCS.IsIdentity())
		{
			return;
		}
		const int32 ParentIdx = RefSkeleton.GetParentIndex(BoneIdx);
		if (ParentIdx == INDEX_NONE)
		{
			IndoraptorPoseableMesh->BoneSpaceTransforms[BoneIdx].SetRotation(
				(DeltaCS * IndoraptorPoseableMesh->BoneSpaceTransforms[BoneIdx].GetRotation()).GetNormalized());
		}
		else
		{
			const FQuat ParentQ = CurrentCS[ParentIdx].GetRotation();
			const FQuat LocalDelta = ParentQ.Inverse() * DeltaCS * ParentQ;
			IndoraptorPoseableMesh->BoneSpaceTransforms[BoneIdx].SetRotation(
				(LocalDelta * IndoraptorPoseableMesh->BoneSpaceTransforms[BoneIdx].GetRotation()).GetNormalized());
		}
		RecomputeSubtree(BoneIdx);
	};

	const FTransform MeshToWorld = IndoraptorPoseableMesh->GetComponentTransform();
	const FQuat UprightMeshWorldRot = FQuat(FRotator(0.f, GetActorRotation().Yaw, 0.f)) * FQuat(FRotator(0.f, -90.f, 90.f));

	// 6. World-Space Foot-Locking 2-Bone Analytic Leg IK (Law of Cosines) + Hard Zero-Toe-Clipping Floor Clamp
	if (Pose.bUseFootIK && RightLegChain.bValid && LeftLegChain.bValid && CachedRefPoseCS.Num() == NumBones)
	{
		auto SolveLeg2BoneIK = [&](
			const FPSRaptorLegChainIndices& Chain,
			const FVector& FootSoleTargetWorld,
			const bool bIsPlanted,
			const float SwingLiftAlpha)
		{
			const FTransform SavedThigh = IndoraptorPoseableMesh->BoneSpaceTransforms[Chain.Thigh];
			const FTransform SavedKnee = IndoraptorPoseableMesh->BoneSpaceTransforms[Chain.Knee];
			const FTransform SavedHorselink = IndoraptorPoseableMesh->BoneSpaceTransforms[Chain.Horselink];
			const FTransform SavedAnkle = IndoraptorPoseableMesh->BoneSpaceTransforms[Chain.Ankle];

			const float AnkleHeightWorld = Chain.RefAnkleHeightCS * IndoraptorMeshScale;
			const FVector BaseAnkleTargetWorld = FootSoleTargetWorld + FVector(0.f, 0.f, AnkleHeightWorld);

			auto SolveOnce = [&](const FVector& AnkleTargetWorld)
			{
				const FVector AnkleTargetCS = MeshToWorld.InverseTransformPosition(AnkleTargetWorld);
				const FVector HipCS = CurrentCS[Chain.Thigh].GetLocation();
				const float L1 = Chain.UpperLenCS;
				const float L2 = Chain.LowerLenCS;

				const FVector V = AnkleTargetCS - HipCS;
				const float MinDist = FMath::Abs(L1 - L2) + 1.5f;
				const float MaxDist = (L1 + L2) - 0.5f;
				const float D = FMath::Clamp(V.Size(), MinDist, MaxDist);
				const FVector DirV = V.IsNearlyZero() ? FVector(0.f, 1.f, 0.f) : V.GetSafeNormal();

				const float CosAlpha = FMath::Clamp((L1 * L1 + D * D - L2 * L2) / (2.f * L1 * D), -1.f, 1.f);
				const float Alpha = FMath::Acos(CosAlpha);

				// Dinosaur knee bends forward (+Z in Object_178 CS)
				static const FVector KneePoleCS(0.f, 0.f, 1.f);
				FVector BendDir = KneePoleCS - DirV * FVector::DotProduct(KneePoleCS, DirV);
				BendDir = BendDir.IsNearlyZero() ? KneePoleCS : BendDir.GetSafeNormal();

				const FVector SolvedKneeCS = HipCS + (DirV * FMath::Cos(Alpha) + BendDir * FMath::Sin(Alpha)) * L1;
				const FVector SolvedAnkleCS = HipCS + DirV * D;

				// Thigh pitch/alignment
				const FVector CurrUpperDir = (CurrentCS[Chain.Knee].GetLocation() - HipCS).GetSafeNormal();
				const FVector DesUpperDir = (SolvedKneeCS - HipCS).GetSafeNormal();
				if (!CurrUpperDir.IsNearlyZero() && !DesUpperDir.IsNearlyZero())
				{
					ApplyCSRotationDeltaToBone(Chain.Thigh, FQuat::FindBetweenNormals(CurrUpperDir, DesUpperDir));
				}

				// Knee pitch/alignment
				const FVector PostThighKneeCS = CurrentCS[Chain.Knee].GetLocation();
				const FVector CurrLowerDir = (CurrentCS[Chain.Ankle].GetLocation() - PostThighKneeCS).GetSafeNormal();
				const FVector DesLowerDir = (SolvedAnkleCS - PostThighKneeCS).GetSafeNormal();
				if (!CurrLowerDir.IsNearlyZero() && !DesLowerDir.IsNearlyZero())
				{
					ApplyCSRotationDeltaToBone(Chain.Knee, FQuat::FindBetweenNormals(CurrLowerDir, DesLowerDir));
				}

				// Level foot flat on the concrete during stance; graceful sickle-claw curl during swing
				const FQuat LevelAnkleRotCS = (MeshToWorld.GetRotation().Inverse() * UprightMeshWorldRot * CachedRefPoseCS[Chain.Ankle].GetRotation()).GetNormalized();
				const FQuat DesiredAnkleRotCS = (!bIsPlanted && SwingLiftAlpha > 0.01f)
					? (FQuat(AxisPitch, FMath::DegreesToRadians(-26.f * SwingLiftAlpha)) * LevelAnkleRotCS).GetNormalized()
					: LevelAnkleRotCS;

				const int32 AnkleParentIdx = RefSkeleton.GetParentIndex(Chain.Ankle);
				if (AnkleParentIdx >= 0)
				{
					const FQuat ParentRotCS = CurrentCS[AnkleParentIdx].GetRotation();
					IndoraptorPoseableMesh->BoneSpaceTransforms[Chain.Ankle].SetRotation((ParentRotCS.Inverse() * DesiredAnkleRotCS).GetNormalized());
					RecomputeSubtree(Chain.Ankle);
				}
			};

			SolveOnce(BaseAnkleTargetWorld);

			// Hard Zero-Toe-Clipping Floor Clamp: verify every toe tip sits strictly at or above GroundZ + 4.0 cm
			float MinToeWorldZ = TNumericLimits<float>::Max();
			for (int32 t = 0; t < 3; ++t)
			{
				const int32 ToeIdx = Chain.ToeTips[t];
				if (ToeIdx >= 0 && ToeIdx < NumBones)
				{
					const float ToeZ = MeshToWorld.TransformPosition(CurrentCS[ToeIdx].GetLocation()).Z;
					MinToeWorldZ = FMath::Min(MinToeWorldZ, ToeZ);
				}
			}

			const float MinAllowedToeZ = Pose.GroundZ + 3.5f;
			if (MinToeWorldZ < MinAllowedToeZ)
			{
				const float LiftCorrectionZ = MinAllowedToeZ - MinToeWorldZ;
				IndoraptorPoseableMesh->BoneSpaceTransforms[Chain.Thigh] = SavedThigh;
				IndoraptorPoseableMesh->BoneSpaceTransforms[Chain.Knee] = SavedKnee;
				IndoraptorPoseableMesh->BoneSpaceTransforms[Chain.Horselink] = SavedHorselink;
				IndoraptorPoseableMesh->BoneSpaceTransforms[Chain.Ankle] = SavedAnkle;
				RecomputeSubtree(Chain.Thigh);
				SolveOnce(BaseAnkleTargetWorld + FVector(0.f, 0.f, LiftCorrectionZ));
			}
			else if (bIsPlanted && MinToeWorldZ > Pose.GroundZ + 5.5f && MinToeWorldZ < Pose.GroundZ + 35.f)
			{
				// Seat planted foot firmly onto GroundZ so there is zero floating/hovering off the floor
				const float DropCorrectionZ = MinAllowedToeZ - MinToeWorldZ;
				IndoraptorPoseableMesh->BoneSpaceTransforms[Chain.Thigh] = SavedThigh;
				IndoraptorPoseableMesh->BoneSpaceTransforms[Chain.Knee] = SavedKnee;
				IndoraptorPoseableMesh->BoneSpaceTransforms[Chain.Horselink] = SavedHorselink;
				IndoraptorPoseableMesh->BoneSpaceTransforms[Chain.Ankle] = SavedAnkle;
				RecomputeSubtree(Chain.Thigh);
				SolveOnce(BaseAnkleTargetWorld + FVector(0.f, 0.f, DropCorrectionZ));
			}
		};

		SolveLeg2BoneIK(RightLegChain, Pose.RightFootTargetWorld, Pose.bRightFootPlanted, Pose.RightSwingLiftAlpha);
		SolveLeg2BoneIK(LeftLegChain, Pose.LeftFootTargetWorld, Pose.bLeftFootPlanted, Pose.LeftSwingLiftAlpha);
	}

	// 7. Quadrupedal Forearm Floor-Planting 2-Bone IK during Low Crouch-Stalking (Z >= GroundZ, zero floor clipping!)
	if (CrouchA > 0.01f && RightArmChain.bValid && LeftArmChain.bValid && CachedRefPoseCS.Num() == NumBones)
	{
		const FVector ActorLoc = GetActorLocation();
		const FVector Forward2D = GetActorForwardVector().GetSafeNormal2D();
		const FVector Right2D = GetActorRightVector().GetSafeNormal2D();

		auto SolveQuadrupedalArmIK = [&](const FPSRaptorArmChainIndices& Arm, const bool bIsRight)
		{
			const FQuat UprightShRot = IndoraptorPoseableMesh->BoneSpaceTransforms[Arm.Shoulder2].GetRotation();
			const FQuat UprightElbRot = IndoraptorPoseableMesh->BoneSpaceTransforms[Arm.Elbow].GetRotation();
			const FQuat UprightWrRot = IndoraptorPoseableMesh->BoneSpaceTransforms[Arm.Wrist].GetRotation();

			// Reset arm joints to RefPose before solving clean 2-bone floor IK
			IndoraptorPoseableMesh->BoneSpaceTransforms[Arm.Shoulder2] = RefPose[Arm.Shoulder2];
			IndoraptorPoseableMesh->BoneSpaceTransforms[Arm.Elbow] = RefPose[Arm.Elbow];
			IndoraptorPoseableMesh->BoneSpaceTransforms[Arm.Wrist] = RefPose[Arm.Wrist];
			RecomputeSubtree(Arm.Shoulder2);

			// Anchor front hand directly under/slightly ahead of the actual shoulder world XY for true weight-bearing quadruped contact!
			const FVector ShWorld = MeshToWorld.TransformPosition(CurrentCS[Arm.Shoulder2].GetLocation());

			// Diagonal quadrupedal gait: right hand moves with left leg, left hand moves with right leg
			const float HandPhase = bIsRight ? (GaitRad + PI) : GaitRad;
			const float HandSin = FMath::Sin(HandPhase);
			const float HandCos = FMath::Cos(HandPhase);
			const float HandLift = FMath::Max(0.f, -HandSin) * (7.5f * IndoraptorMeshScale) * FMath::Min(1.f, StrideW);
			const float HandFwdOffset = (10.f * IndoraptorMeshScale) + HandCos * (11.f * IndoraptorMeshScale) * FMath::Min(1.f, StrideW);
			const float HandLatOut = (bIsRight ? 1.f : -1.f) * (4.0f * IndoraptorMeshScale);
			const float WristHeightAboveFloor = 9.5f * IndoraptorMeshScale; // ~27 cm at 2.83 scale (palm+fingers reach GroundZ+3.5cm)

			const float MaxWristZ = FMath::Max(Pose.GroundZ + 18.f, ShWorld.Z - 28.f);
			const FVector BaseWristTargetWorld = FVector(
				ShWorld.X,
				ShWorld.Y,
				FMath::Min(Pose.GroundZ + WristHeightAboveFloor + HandLift, MaxWristZ))
				+ Forward2D * HandFwdOffset + Right2D * HandLatOut;

			auto SolveArmOnce = [&](const FVector& WristTargetWorld)
			{
				const FVector WristTargetCS = MeshToWorld.InverseTransformPosition(WristTargetWorld);
				const FVector ShCS = CurrentCS[Arm.Shoulder2].GetLocation();
				const float L1 = Arm.UpperLenCS;
				const float L2 = Arm.LowerLenCS;

				const FVector V = WristTargetCS - ShCS;
				const float MinDist = FMath::Abs(L1 - L2) + 1.5f;
				const float MaxDist = (L1 + L2) - 0.5f;
				const float D = FMath::Clamp(V.Size(), MinDist, MaxDist);
				const FVector DirV = V.IsNearlyZero() ? FVector(0.f, 1.f, 0.f) : V.GetSafeNormal();

				const float CosAlpha = FMath::Clamp((L1 * L1 + D * D - L2 * L2) / (2.f * L1 * D), -1.f, 1.f);
				const float Alpha = FMath::Acos(CosAlpha);

				// Forearm elbow bends backward, slightly upward (-Y), and slightly outward so Hand.Z < Elbow.Z < Shoulder.Z always!
				const FVector ElbowPoleCS = FVector(bIsRight ? -0.35f : 0.35f, -0.35f, -1.f).GetSafeNormal();
				FVector BendDir = ElbowPoleCS - DirV * FVector::DotProduct(ElbowPoleCS, DirV);
				BendDir = BendDir.IsNearlyZero() ? ElbowPoleCS : BendDir.GetSafeNormal();

				const FVector SolvedElbowCS = ShCS + (DirV * FMath::Cos(Alpha) + BendDir * FMath::Sin(Alpha)) * L1;
				const FVector SolvedWristCS = ShCS + DirV * D;

				const FVector CurrUpperDir = (CurrentCS[Arm.Elbow].GetLocation() - ShCS).GetSafeNormal();
				const FVector DesUpperDir = (SolvedElbowCS - ShCS).GetSafeNormal();
				if (!CurrUpperDir.IsNearlyZero() && !DesUpperDir.IsNearlyZero())
				{
					ApplyCSRotationDeltaToBone(Arm.Shoulder2, FQuat::FindBetweenNormals(CurrUpperDir, DesUpperDir));
				}

				const FVector PostShElbCS = CurrentCS[Arm.Elbow].GetLocation();
				const FVector CurrLowerDir = (CurrentCS[Arm.Wrist].GetLocation() - PostShElbCS).GetSafeNormal();
				const FVector DesLowerDir = (SolvedWristCS - PostShElbCS).GetSafeNormal();
				if (!CurrLowerDir.IsNearlyZero() && !DesLowerDir.IsNearlyZero())
				{
					ApplyCSRotationDeltaToBone(Arm.Elbow, FQuat::FindBetweenNormals(CurrLowerDir, DesLowerDir));
				}

				// Plant palm/wrist cleanly forward onto the floor
				const FQuat PlantedWristRotCS = (FQuat(AxisPitch, FMath::DegreesToRadians(32.f)) * MeshToWorld.GetRotation().Inverse() * UprightMeshWorldRot * CachedRefPoseCS[Arm.Wrist].GetRotation()).GetNormalized();
				const int32 WristParentIdx = RefSkeleton.GetParentIndex(Arm.Wrist);
				if (WristParentIdx >= 0)
				{
					const FQuat ParentRotCS = CurrentCS[WristParentIdx].GetRotation();
					IndoraptorPoseableMesh->BoneSpaceTransforms[Arm.Wrist].SetRotation((ParentRotCS.Inverse() * PlantedWristRotCS).GetNormalized());
					RecomputeSubtree(Arm.Wrist);
				}
			};

			SolveArmOnce(BaseWristTargetWorld);

			// Clamp finger tips strictly above GroundZ + 3.5 cm (zero hand/toe floor clipping, bounded so wrist never flips upward!)
			float MinFingerWorldZ = TNumericLimits<float>::Max();
			for (int32 f = 0; f < 4; ++f)
			{
				const int32 EndIdx = Arm.FingerEnds[f];
				if (EndIdx >= 0 && EndIdx < NumBones)
				{
					const float TipZ = MeshToWorld.TransformPosition(CurrentCS[EndIdx].GetLocation()).Z;
					MinFingerWorldZ = FMath::Min(MinFingerWorldZ, TipZ);
				}
			}

			const float MinAllowedFingerZ = Pose.GroundZ + 3.5f;
			if (MinFingerWorldZ < MinAllowedFingerZ)
			{
				const float LiftZ = FMath::Clamp(MinAllowedFingerZ - MinFingerWorldZ, 0.f, 26.f);
				const float ClampedZ = FMath::Min(BaseWristTargetWorld.Z + LiftZ, MaxWristZ);
				IndoraptorPoseableMesh->BoneSpaceTransforms[Arm.Shoulder2] = RefPose[Arm.Shoulder2];
				IndoraptorPoseableMesh->BoneSpaceTransforms[Arm.Elbow] = RefPose[Arm.Elbow];
				IndoraptorPoseableMesh->BoneSpaceTransforms[Arm.Wrist] = RefPose[Arm.Wrist];
				RecomputeSubtree(Arm.Shoulder2);
				SolveArmOnce(FVector(BaseWristTargetWorld.X, BaseWristTargetWorld.Y, ClampedZ));
			}
			else if (HandLift < 1.0f && MinFingerWorldZ > Pose.GroundZ + 6.0f && MinFingerWorldZ < Pose.GroundZ + 40.f)
			{
				// Seat planted hand cleanly onto GroundZ so there is zero hovering in quadrupedal stance
				const float DropZ = FMath::Clamp(MinAllowedFingerZ - MinFingerWorldZ, -22.f, 0.f);
				const float ClampedZ = FMath::Max(BaseWristTargetWorld.Z + DropZ, Pose.GroundZ + 10.f);
				IndoraptorPoseableMesh->BoneSpaceTransforms[Arm.Shoulder2] = RefPose[Arm.Shoulder2];
				IndoraptorPoseableMesh->BoneSpaceTransforms[Arm.Elbow] = RefPose[Arm.Elbow];
				IndoraptorPoseableMesh->BoneSpaceTransforms[Arm.Wrist] = RefPose[Arm.Wrist];
				RecomputeSubtree(Arm.Shoulder2);
				SolveArmOnce(FVector(BaseWristTargetWorld.X, BaseWristTargetWorld.Y, ClampedZ));
			}

			// Smoothly blend between upright FK forearm and quadrupedal floor-planted IK by CrouchStalkAlpha
			if (CrouchA < 0.999f)
			{
				IndoraptorPoseableMesh->BoneSpaceTransforms[Arm.Shoulder2].SetRotation(
					FQuat::Slerp(UprightShRot, IndoraptorPoseableMesh->BoneSpaceTransforms[Arm.Shoulder2].GetRotation(), CrouchA).GetNormalized());
				IndoraptorPoseableMesh->BoneSpaceTransforms[Arm.Elbow].SetRotation(
					FQuat::Slerp(UprightElbRot, IndoraptorPoseableMesh->BoneSpaceTransforms[Arm.Elbow].GetRotation(), CrouchA).GetNormalized());
				IndoraptorPoseableMesh->BoneSpaceTransforms[Arm.Wrist].SetRotation(
					FQuat::Slerp(UprightWrRot, IndoraptorPoseableMesh->BoneSpaceTransforms[Arm.Wrist].GetRotation(), CrouchA).GetNormalized());
				RecomputeSubtree(Arm.Shoulder2);
			}
		};

		SolveQuadrupedalArmIK(RightArmChain, true);
		SolveQuadrupedalArmIK(LeftArmChain, false);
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

	const float ScaleRatio = IndoraptorMeshScale / 2.18f;
	const float PhaseRad = GaitPhase * 2.f * PI;
	const float ImpactCompZ = -FMath::Max(0.f, FMath::Sin(2.f * PhaseRad + 0.35f)) * (5.0f * ScaleRatio);
	const float LateralShiftY = FMath::Sin(PhaseRad) * (5.5f * ScaleRatio);
	const float GroundZ = ComputeGroundZ();
	const float WallPullbackX = ComputeForwardWallPullback();

	if (IndoraptorPivot)
	{
		const float CapsuleHalfHeight = GetCapsuleComponent() ? GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight() : 148.f;
		const float ForwardX = (WallPullbackX < -0.5f) ? WallPullbackX : 8.f;
		// Heavy grounded 2-legged sprint with zero floating & wall-clip pullback
		IndoraptorPivot->SetRelativeLocation(FVector(ForwardX, LateralShiftY, -CapsuleHalfHeight - 13.f + ImpactCompZ));
		IndoraptorPivot->SetRelativeRotation(FRotator(-11.f, 0.f, 4.f));
		IndoraptorPivot->UpdateComponentToWorld();
		IndoraptorPoseableMesh->UpdateComponentToWorld();
	}

	const FVector ActorLoc = GetActorLocation();
	const FVector Forward2D = GetActorForwardVector().GetSafeNormal2D();
	const FVector Right2D = GetActorRightVector().GetSafeNormal2D();
	const float FootLateralOffset = 11.2f * IndoraptorMeshScale;
	const FVector FloorCenter(ActorLoc.X, ActorLoc.Y, GroundZ);

	// Right leg planted solidly on GroundZ (stance, zero toe clipping/floating); Left leg lifted cleanly in mid-swing
	const FVector PreviewRightFoot = FloorCenter + Forward2D * (16.f * ScaleRatio) + Right2D * FootLateralOffset;
	const FVector PreviewLeftFoot = FloorCenter + Forward2D * (36.f * ScaleRatio) - Right2D * FootLateralOffset + FVector(0.f, 0.f, 46.f * ScaleRatio);

	FPSRaptorBonePoseParams Pose;
	Pose.GaitPhaseRad = PhaseRad;
	Pose.StrideWeight = 1.18f;
	Pose.TurnBankDeg = 4.f;
	Pose.TailAmpDeg = 3.0f;                   // Calm, heavy counterbalance tail
	Pose.TailWavePhaseRad = PhaseRad + 0.55f;
	Pose.TailPitchBiasDeg = -10.f;
	Pose.TailTipWiggleWeight = 0.f;
	Pose.SpinePitchDeg = -22.f;               // Aggressive horizontal sprint spine
	Pose.SpineYawDeg = 4.f;
	Pose.NeckPitchDeg = -16.f;                // Lowered forward sprint neck
	Pose.HeadLevelCompPitchDeg = 16.f;        // Keep head/eyes locked level forward on prey
	Pose.NeckYawDeg = 4.f;
	Pose.HeadRollDeg = -4.f;
	Pose.JawOpenDeg = bOpenJaw ? 38.f : 6.f;
	Pose.ArmSprintPumpAlpha = 1.0f;           // Natural pumping sprint arms (NO claw splaying / NO forward pointing)
	Pose.CrouchStalkAlpha = 0.f;
	Pose.bUseFootIK = true;
	Pose.GroundZ = GroundZ;
	Pose.RightFootTargetWorld = PreviewRightFoot;
	Pose.LeftFootTargetWorld = PreviewLeftFoot;
	Pose.bRightFootPlanted = true;
	Pose.bLeftFootPlanted = false;
	Pose.RightSwingLiftAlpha = 0.f;
	Pose.LeftSwingLiftAlpha = 0.85f;

	ApplySkeletalBonePose(Pose);
}

void APSRaptorCharacter::ApplyPreviewQuadrupedPose(float GaitPhase)
{
	if (!bHasIndoraptorMesh || !IndoraptorPoseableMesh)
	{
		return;
	}

	const float ScaleRatio = IndoraptorMeshScale / 2.18f;
	const float PhaseRad = GaitPhase * 2.f * PI;
	const float GroundZ = ComputeGroundZ();
	const float WallPullbackX = ComputeForwardWallPullback();

	if (IndoraptorPivot)
	{
		const float CapsuleHalfHeight = GetCapsuleComponent() ? GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight() : 148.f;
		// Balanced 4-legged crouched stalker posture: chest ~70cm off floor, shoulders ~100cm so forelimbs plant cleanly on GroundZ!
		IndoraptorPivot->SetRelativeLocation(FVector(WallPullbackX, 0.f, -CapsuleHalfHeight - 56.f));
		IndoraptorPivot->SetRelativeRotation(FRotator(-17.f, 0.f, 0.f));
		IndoraptorPivot->UpdateComponentToWorld();
		IndoraptorPoseableMesh->UpdateComponentToWorld();
	}

	const FVector ActorLoc = GetActorLocation();
	const FVector Forward2D = GetActorForwardVector().GetSafeNormal2D();
	const FVector Right2D = GetActorRightVector().GetSafeNormal2D();
	const float FootLateralOffset = 11.2f * IndoraptorMeshScale;
	const FVector FloorCenter(ActorLoc.X, ActorLoc.Y, GroundZ);

	// Grounded 4-legged stalk stance: both hind feet firmly planted (zero toe clipping!)
	const FVector PreviewRightFoot = FloorCenter - Forward2D * (4.f * ScaleRatio) + Right2D * FootLateralOffset;
	const FVector PreviewLeftFoot = FloorCenter - Forward2D * (22.f * ScaleRatio) - Right2D * FootLateralOffset;

	FPSRaptorBonePoseParams Pose;
	Pose.GaitPhaseRad = PhaseRad;
	Pose.StrideWeight = 0.0f;                 // Both front hands firmly planted on GroundZ (no mid-air lift in preview)
	Pose.TurnBankDeg = 0.f;
	Pose.TailAmpDeg = 2.6f;                   // Calm, sleek horizontal tail
	Pose.TailWavePhaseRad = PhaseRad;
	Pose.TailPitchBiasDeg = 10.f;             // Counteract forward body pitch so tail stays level behind the stalker
	Pose.TailTipWiggleWeight = 0.f;
	Pose.SpinePitchDeg = -24.f;               // Low bent-down quadrupedal back bringing shoulders to ~100cm
	Pose.SpineYawDeg = 2.f;
	Pose.NeckPitchDeg = 28.f;                 // Head lowered forward, angled UPWARD looking menacingly ahead!
	Pose.HeadLevelCompPitchDeg = 24.f;
	Pose.NeckYawDeg = 4.f;
	Pose.HeadRollDeg = -6.f;
	Pose.JawOpenDeg = 12.f;
	Pose.ArmSprintPumpAlpha = 0.f;
	Pose.CrouchStalkAlpha = 1.0f;             // Full 4-leg forearm floor-planting IK (Z >= GroundZ!)
	Pose.bUseFootIK = true;
	Pose.GroundZ = GroundZ;
	Pose.RightFootTargetWorld = PreviewRightFoot;
	Pose.LeftFootTargetWorld = PreviewLeftFoot;
	Pose.bRightFootPlanted = true;
	Pose.bLeftFootPlanted = true;
	Pose.RightSwingLiftAlpha = 0.f;
	Pose.LeftSwingLiftAlpha = 0.f;

	ApplySkeletalBonePose(Pose);
}

void APSRaptorCharacter::UpdateProceduralAnimation(float DeltaTime)
{
	const float RealSpeed2D = GetVelocity().Size2D();
	const EPSRaptorState State = GetCurrentState();
	const float ScaleRatio = IndoraptorMeshScale / 2.18f;
	IdleBreathTime += DeltaTime * 2.2f;
	ArmOrganicTime += DeltaTime;

	// Compute smooth Actor yaw angular velocity for dynamic chase/sprint turn banking
	const float CurrentYaw = GetActorRotation().Yaw;
	if (!bHasPrevActorYaw)
	{
		PrevActorYaw = CurrentYaw;
		bHasPrevActorYaw = true;
	}
	const float DeltaYaw = FMath::FindDeltaAngleDegrees(PrevActorYaw, CurrentYaw);
	PrevActorYaw = CurrentYaw;
	const float RawYawRate = (DeltaTime > KINDA_SMALL_NUMBER) ? FMath::Clamp(DeltaYaw / DeltaTime, -240.f, 240.f) : 0.f;
	SmoothedYawRate = FMath::FInterpTo(SmoothedYawRate, RawYawRate, DeltaTime, 8.f);

	// Distance-driven stride phase (DeltaDist / StrideLength) — ZERO foot skating or floating!
	const float GroundZ = ComputeGroundZ();
	const FVector CurrLoc = GetActorLocation();
	if (!bHasPrevActorLocation)
	{
		PrevActorLocation = CurrLoc;
		bHasPrevActorLocation = true;
	}
	const float DeltaDist = FVector::Dist2D(CurrLoc, PrevActorLocation);
	PrevActorLocation = CurrLoc;

	if (!bFootTargetsInitialized || DeltaDist > 240.f)
	{
		ResetFootTargets(GroundZ);
	}

	// Showcase mode virtual locomotion when walking in place
	const bool bShowcaseMovingAction = bShowcaseMode && bShowcaseWalkInPlace
		&& (ActiveShowcaseAction == 1 || ActiveShowcaseAction == 2 || ActiveShowcaseAction == 3
			|| ActiveShowcaseAction == 5 || (ActiveShowcaseAction == 6 && ShowcaseActionElapsed < 1.8f));
	const float ShowcaseVirtualSpeed = (ActiveShowcaseAction == 3) ? ChaseSpeed
		: ((ActiveShowcaseAction == 6) ? SneakAttackSpeed : PatrolSpeed);

	const float EffectiveSpeed2D = bShowcaseMovingAction ? FMath::Max(RealSpeed2D, ShowcaseVirtualSpeed) : RealSpeed2D;
	const float EffectiveDeltaDist = bShowcaseMovingAction ? FMath::Max(DeltaDist, ShowcaseVirtualSpeed * DeltaTime) : DeltaDist;

	const bool bMoving = (EffectiveSpeed2D > 15.f && !IsFlinching() && !bCaptureTriggered);
	const bool bChasing = bShowcaseMode
		? (ActiveShowcaseAction == 3)
		: (State == EPSRaptorState::Chase);
	const float SprintAlpha = bChasing ? 1.f : FMath::Clamp((EffectiveSpeed2D - 280.f) / 360.f, 0.f, 1.f);

	if (bMoving && EffectiveDeltaDist > KINDA_SMALL_NUMBER && EffectiveDeltaDist <= 240.f)
	{
		const float StrideLength = 210.f * ScaleRatio; // ~273 cm per full 2-step stride cycle at +30% scale
		const float PrevGait = GaitCycleTime;
		GaitCycleTime += (EffectiveDeltaDist / StrideLength) * (2.f * PI);

		const int32 PrevHalf = FMath::FloorToInt(PrevGait / PI);
		const int32 NewHalf = FMath::FloorToInt(GaitCycleTime / PI);
		if (NewHalf > PrevHalf)
		{
			const bool bIsRightFoot = ((NewHalf & 1) == 0);
			OnFootPlant(bIsRightFoot);
		}
	}

	// Organic Patrol head/neck wandering & default ~75-80% quadruped / ~20-25% upright bipedal bursts
	if (!bShowcaseMode && State == EPSRaptorState::Patrol && !IsFlinching() && !bCaptureTriggered)
	{
		PatrolLookTimer -= DeltaTime;
		if (PatrolLookTimer <= 0.f)
		{
			PatrolLookTimer = FMath::FRandRange(1.4f, 3.2f);
			PatrolLookTargetYaw = FMath::FRandRange(-42.f, 42.f);
			PatrolLookTargetPitch = FMath::FRandRange(-10.f, 22.f);
			PatrolLookTargetRoll = FMath::FRandRange(-16.f, 16.f);
		}

		PatrolPostureTimer -= DeltaTime;
		if (PatrolPostureTimer <= 0.f)
		{
			if (bPreferQuadruped)
			{
				if (PatrolPostureMode == 1)
				{
					// ~22% chance to transition briefly onto 2 legs for upright scan/walk burst
					if (FMath::FRand() < 0.35f)
					{
						PatrolPostureMode = 2;
						PatrolPostureTimer = FMath::FRandRange(2.4f, 3.8f);
					}
					else
					{
						PatrolPostureTimer = FMath::FRandRange(6.5f, 10.5f);
					}
				}
				else
				{
					PatrolPostureMode = 1;
					PatrolPostureTimer = FMath::FRandRange(8.0f, 12.5f);
				}
			}
			else
			{
				PatrolPostureMode = 2;
				PatrolPostureTimer = FMath::FRandRange(6.0f, 10.0f);
			}
		}
	}
	else if (!bShowcaseMode && State != EPSRaptorState::Patrol)
	{
		PatrolPostureMode = bPreferQuadruped ? 1 : 2;
	}

	if (bHasIndoraptorMesh && IndoraptorPivot)
	{
		const float CapsuleHalfHeight = GetCapsuleComponent() ? GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight() : 148.f;

		// Determine quadruped target alpha:
		// - Not chasing (Patrol, Search, Investigate, SneakAttack, StalkAmbush, SuspiciousLockOn): ~75-80% quadruped by default
		// - Chasing: smoothly stands up onto 2 legs for heavy bipedal sprint
		bool bWantQuadruped = false;
		if (bShowcaseMode)
		{
			bWantQuadruped = (ActiveShowcaseAction == 1 || ActiveShowcaseAction == 5
				|| ActiveShowcaseAction == 6 || ActiveShowcaseAction == 8 || ActiveShowcaseAction == 9);
			if (ActiveShowcaseAction == 6 && bShowcaseSneakHissTriggered)
			{
				bWantQuadruped = false; // Burst upward for SneakAttack ambush jumpscare!
			}
		}
		else if (!bChasing && !IsFlinching() && !bCaptureTriggered && !bIsChaseTelegraphing)
		{
			if (State == EPSRaptorState::SneakAttack || State == EPSRaptorState::StalkAmbush)
			{
				bWantQuadruped = true;
			}
			else if (State == EPSRaptorState::Patrol)
			{
				bWantQuadruped = (PatrolPostureMode == 1);
			}
			else
			{
				// Investigate, Search, SuspiciousLockOn default to quadruped when bPreferQuadruped is true
				bWantQuadruped = bPreferQuadruped || bIsCrouchStalking;
			}
		}
		CurrentCrouchStalkAlpha = FMath::FInterpTo(CurrentCrouchStalkAlpha, bWantQuadruped ? 1.f : 0.f, DeltaTime, 4.5f);

		const float TargetStrideWeight = bMoving
			? FMath::Clamp(EffectiveSpeed2D / (bChasing ? 500.f : 310.f), 0.45f, bChasing ? 1.22f : 0.90f)
			: 0.f;
		CurrentStrideWeight = FMath::FInterpTo(CurrentStrideWeight, TargetStrideWeight, DeltaTime, 8.f);

		const bool bCuriousTailMode = bShowcaseMode
			? (ActiveShowcaseAction == 8)
			: (State == EPSRaptorState::SuspiciousLockOn);

		const float TailFreq = bCuriousTailMode ? 5.2f : (bChasing ? 4.2f : (bMoving ? 2.2f : 1.1f));
		TailWaveTime += DeltaTime * TailFreq;

		// Dynamic body banking into left/right turns during Chase/Sprint
		const float BankScale = bChasing ? 0.085f : (bMoving ? 0.028f : 0.f);
		const float TurnBankDeg = FMath::Clamp(SmoothedYawRate * BankScale, -16.f, 16.f);
		const float TurnLeadYaw = bMoving ? FMath::Clamp(SmoothedYawRate * (bChasing ? 0.070f : 0.038f), -16.f, 16.f) : 0.f;

		float DesiredCrouch = 0.f;
		float DesiredPitch = FMath::Sin(IdleBreathTime) * 0.9f;
		float DesiredRoll = TurnBankDeg;
		float DesiredYaw = 0.f;
		float DesiredLungeX = 0.f;

		float DesiredSpinePitch = 0.f;
		float DesiredSpineYaw = TurnLeadYaw * 0.45f;
		float DesiredNeckPitch = 0.f;
		float DesiredHeadLevelCompPitch = 0.f;
		float DesiredNeckYaw = TargetHeadYaw + TurnLeadYaw * 0.55f;
		float DesiredHeadRoll = TargetHeadRoll;
		float DesiredJawOpen = 3.5f + FMath::Max(0.f, FMath::Sin(IdleBreathTime)) * 2.0f;
		float DesiredArmSprintPumpAlpha = 0.f;
		float DesiredTailPitchBias = 2.f;
		float TailAmpDeg = bMoving ? 3.5f : 2.2f;
		float TailTipWiggleWeight = 0.f;

		if (bShowcaseMode)
		{
			switch (ActiveShowcaseAction)
			{
			case 1: // Quadruped Patrol
				DesiredNeckYaw = FMath::Sin(IdleBreathTime * 0.55f) * 24.f;
				DesiredHeadRoll = FMath::Sin(IdleBreathTime * 0.42f) * 8.f;
				TailAmpDeg = 3.0f;
				break;

			case 2: // Biped Patrol
				DesiredPitch = -2.f;
				DesiredSpinePitch = -4.f;
				DesiredNeckYaw = FMath::Sin(IdleBreathTime * 0.55f) * 26.f;
				DesiredHeadRoll = FMath::Sin(IdleBreathTime * 0.45f) * 10.f;
				TailAmpDeg = 3.2f;
				break;

			case 3: // Biped Chase Run
				DesiredPitch = -11.f + (bMoving ? -FMath::Max(0.f, FMath::Sin(2.f * GaitCycleTime + 0.35f)) * 2.8f : 0.f);
				DesiredCrouch = -13.f;
				DesiredSpinePitch = -22.f;
				DesiredNeckPitch = -16.f;
				DesiredHeadLevelCompPitch = 16.f;
				DesiredJawOpen = 8.f + FMath::Max(0.f, FMath::Sin(IdleBreathTime * 3.8f)) * 4.f;
				DesiredArmSprintPumpAlpha = 1.0f;
				DesiredTailPitchBias = -10.f;
				TailAmpDeg = 2.8f;
				break;

			case 4: // Attack Hiss Lunge
			{
				const float LungeEnv = FMath::Clamp(1.f - (ShowcaseActionElapsed / 1.4f), 0.f, 1.f);
				DesiredPitch = -14.f * LungeEnv;
				DesiredLungeX = 28.f * LungeEnv;
				DesiredCrouch = -14.f * LungeEnv;
				DesiredSpinePitch = -22.f * LungeEnv;
				DesiredNeckPitch = -12.f * LungeEnv;
				DesiredHeadLevelCompPitch = 14.f * LungeEnv;
				DesiredJawOpen = FMath::Lerp(8.f, 44.f, LungeEnv);
				DesiredArmSprintPumpAlpha = 0.85f * LungeEnv;
				DesiredTailPitchBias = -10.f;
				TailAmpDeg = 3.2f;
				break;
			}

			case 5: // Search Scan + Growl
				DesiredNeckYaw = FMath::Sin(ShowcaseActionElapsed * 1.8f) * 44.f;
				DesiredHeadRoll = FMath::Sin(ShowcaseActionElapsed * 1.1f) * 18.f;
				DesiredJawOpen = 10.f;
				TailAmpDeg = 3.2f;
				break;

			case 6: // SneakAttack Stalk + Jumpscare
				if (ShowcaseActionElapsed >= 1.8f && !bShowcaseSneakHissTriggered)
				{
					bShowcaseSneakHissTriggered = true;
					TriggerSneakAmbushHiss();
				}
				if (bShowcaseSneakHissTriggered)
				{
					const float BurstAlpha = FMath::Clamp(1.f - ((ShowcaseActionElapsed - 1.8f) / 1.2f), 0.f, 1.f);
					DesiredLungeX = 28.f * BurstAlpha;
					DesiredPitch = -13.f * BurstAlpha;
					DesiredSpinePitch = -18.f * BurstAlpha;
					DesiredJawOpen = FMath::Lerp(8.f, 46.f, BurstAlpha);
					DesiredArmSprintPumpAlpha = 0.9f * BurstAlpha;
					TailAmpDeg = 3.2f;
				}
				else
				{
					DesiredJawOpen = 5.f;
					TailAmpDeg = 1.8f;
				}
				break;

			case 7: // Roar Scream / Screech
				DesiredPitch = 6.f;
				DesiredSpinePitch = 12.f;
				DesiredNeckPitch = 16.f;
				DesiredHeadRoll = FMath::Sin(ShowcaseActionElapsed * 8.f) * 6.f;
				DesiredJawOpen = 42.f;
				DesiredTailPitchBias = -8.f;
				TailAmpDeg = 3.5f;
				break;

			case 8: // Curious Head-Tilt + Predatory Tail Wiggle
				DesiredHeadRoll = SuspiciousTiltSign * 28.f;
				DesiredNeckYaw = FMath::Sin(ShowcaseActionElapsed * 1.2f) * 12.f;
				DesiredJawOpen = 9.f;
				TailAmpDeg = 7.2f;
				TailTipWiggleWeight = 1.0f;
				break;

			case 9: // Bend Down Low Quadruped Look-Up
				DesiredNeckPitch = 22.f;
				DesiredHeadLevelCompPitch = 22.f;
				DesiredHeadRoll = -6.f;
				DesiredJawOpen = 12.f;
				TailAmpDeg = 2.4f;
				break;

			case 0: // Stand Up Tall Bipedal Scan
				DesiredCrouch = 4.f;
				DesiredPitch = 5.f;
				DesiredSpinePitch = 12.f;
				DesiredNeckPitch = 10.f;
				DesiredNeckYaw = FMath::Sin(ShowcaseActionElapsed * 1.4f) * 38.f;
				DesiredHeadRoll = FMath::Sin(ShowcaseActionElapsed * 0.9f) * 12.f;
				DesiredTailPitchBias = -6.f;
				TailAmpDeg = 2.6f;
				break;

			case 10: // Disappointed Head Shake
				TailAmpDeg = 2.2f;
				break;

			case 11: // Glass-Door Strike / Reroute
				DesiredNeckYaw = (ShowcaseActionElapsed > 0.45f) ? 45.f : 0.f;
				DesiredPitch = (ShowcaseActionElapsed <= 0.35f) ? -10.f : 0.f;
				DesiredJawOpen = (ShowcaseActionElapsed <= 0.55f) ? 32.f : 6.f;
				TailAmpDeg = 3.5f;
				break;

			default:
				break;
			}
		}
		else if (bCaptureTriggered)
		{
			DesiredPitch = -14.f;
			DesiredLungeX = 26.f;
			DesiredCrouch = -12.f;
			DesiredSpinePitch = -20.f;
			DesiredNeckPitch = -14.f;
			DesiredHeadLevelCompPitch = 14.f;
			DesiredJawOpen = 46.f;
			DesiredArmSprintPumpAlpha = 1.0f;
			DesiredTailPitchBias = -10.f;
			TailAmpDeg = 3.8f;
		}
		else if (IsFlinching())
		{
			DesiredPitch = 10.f;
			DesiredSpinePitch = 14.f;
			DesiredNeckPitch = 20.f;
			DesiredNeckYaw = FMath::Sin(FlinchRemainingTime * 22.f) * 26.f;
			DesiredHeadRoll = -22.f;
			DesiredJawOpen = 30.f;
			DesiredArmSprintPumpAlpha = 0.f;
			TailAmpDeg = 5.5f;
		}
		else if (bIsChaseTelegraphing)
		{
			DesiredCrouch = -22.f;
			DesiredPitch = -11.f;
			DesiredSpinePitch = -18.f;
			DesiredNeckPitch = -14.f;
			DesiredHeadLevelCompPitch = 14.f;
			DesiredJawOpen = 36.f;
			DesiredArmSprintPumpAlpha = 0.75f;
			DesiredTailPitchBias = -8.f;
			TailAmpDeg = 3.5f;
		}
		else if (bChasing)
		{
			// Heavy grounded bipedal sprint: aggressive horizontal spine/neck line, calm heavy tail, natural pumping arms
			DesiredPitch = -11.f + (bMoving ? -FMath::Max(0.f, FMath::Sin(2.f * GaitCycleTime + 0.35f)) * 2.8f : 0.f);
			DesiredCrouch = -13.f;
			DesiredSpinePitch = -22.f;
			DesiredNeckPitch = -16.f;
			DesiredHeadLevelCompPitch = 16.f;
			DesiredJawOpen = 7.5f + FMath::Max(0.f, FMath::Sin(IdleBreathTime * 3.8f)) * 3.5f;
			DesiredArmSprintPumpAlpha = 1.0f;
			DesiredTailPitchBias = -10.f;
			TailAmpDeg = 2.8f;
		}
		else if (State == EPSRaptorState::SneakAttack || State == EPSRaptorState::StalkAmbush)
		{
			DesiredJawOpen = 6.f;
			DesiredTailPitchBias = -3.f;
			TailAmpDeg = 2.0f;
		}
		else if (State == EPSRaptorState::SuspiciousLockOn)
		{
			DesiredHeadRoll = FMath::IsNearlyZero(TargetHeadRoll) ? (SuspiciousTiltSign * 26.f) : TargetHeadRoll;
			DesiredJawOpen = 10.f + FMath::Sin(IdleBreathTime * 2.5f) * 2.f;
			DesiredTailPitchBias = 1.f;
			// Slight predatory tail wiggle specifically during SuspiciousLockOn / Curious mode!
			TailAmpDeg = 7.2f;
			TailTipWiggleWeight = 1.0f;
		}
		else if (State == EPSRaptorState::Investigate || State == EPSRaptorState::Search)
		{
			DesiredNeckYaw = TargetHeadYaw + TurnLeadYaw * 0.4f;
			DesiredHeadRoll = FMath::IsNearlyZero(TargetHeadRoll)
				? (FMath::Sin(IdleBreathTime * 0.65f) * 20.f)
				: TargetHeadRoll;
			DesiredJawOpen = 8.f + FMath::Max(0.f, FMath::Sin(IdleBreathTime * 2.f)) * 2.5f;
			DesiredTailPitchBias = 1.f;
			TailAmpDeg = 3.2f;
		}
		else // Patrol
		{
			const bool bAIHasExplicitHeadYaw = !FMath::IsNearlyZero(TargetHeadYaw, 0.5f);
			const bool bAIHasExplicitHeadRoll = !FMath::IsNearlyZero(TargetHeadRoll, 0.5f);
			DesiredNeckYaw = (bAIHasExplicitHeadYaw ? TargetHeadYaw : PatrolLookTargetYaw) + TurnLeadYaw * 0.4f;
			DesiredHeadRoll = bAIHasExplicitHeadRoll ? TargetHeadRoll : PatrolLookTargetRoll;
			DesiredNeckPitch = PatrolLookTargetPitch;
			DesiredTailPitchBias = 2.f;
			TailAmpDeg = bMoving ? 3.5f : 2.2f;

			if (PatrolPostureMode == 2 && !bWantQuadruped)
			{
				// Occasional upright bipedal scan/walk burst (~20-25% of patrol time)
				DesiredCrouch = 2.f;
				DesiredPitch = 4.f;
				DesiredSpinePitch = 10.f;
				DesiredNeckPitch = 10.f + FMath::Sin(IdleBreathTime * 3.8f) * 3.f;
				DesiredJawOpen = 6.f + FMath::Max(0.f, FMath::Sin(IdleBreathTime * 3.8f)) * 2.5f;
				DesiredTailPitchBias = -5.f;
			}
		}

		// Apply smooth quadrupedal body lowering: balanced crouch & forward pitch so shoulders sit at ~100cm and hands plant cleanly on GroundZ,
		// while head is lowered forward and angled UPWARD looking menacingly ahead!
		if (CurrentCrouchStalkAlpha > 0.01f)
		{
			DesiredCrouch = FMath::Lerp(DesiredCrouch, -56.f, CurrentCrouchStalkAlpha);
			DesiredPitch = FMath::Lerp(DesiredPitch, -17.f, CurrentCrouchStalkAlpha);
			DesiredSpinePitch = FMath::Lerp(DesiredSpinePitch, -24.f, CurrentCrouchStalkAlpha);
			DesiredTailPitchBias = FMath::Lerp(DesiredTailPitchBias, 10.f, CurrentCrouchStalkAlpha);
			const float QuadNeckPitch = (bShowcaseMode && ActiveShowcaseAction == 9) ? 32.f : 28.f;
			const float QuadHeadComp = (bShowcaseMode && ActiveShowcaseAction == 9) ? 28.f : 24.f;
			DesiredNeckPitch = FMath::Lerp(DesiredNeckPitch, QuadNeckPitch, CurrentCrouchStalkAlpha);
			DesiredHeadLevelCompPitch = FMath::Lerp(DesiredHeadLevelCompPitch, QuadHeadComp, CurrentCrouchStalkAlpha);
		}

		// Smooth horizontal left-right-left disappointed head shake (~1.4s when losing player or finishing search)
		if (DisappointedShakeTimer > 0.f && DisappointedShakeDuration > KINDA_SMALL_NUMBER)
		{
			const float Progress = 1.f - FMath::Clamp(DisappointedShakeTimer / DisappointedShakeDuration, 0.f, 1.f);
			const float Envelope = FMath::Sin(PI * Progress);
			const float ShakeWave = FMath::Sin(Progress * 3.0f * PI);
			DesiredNeckYaw = ShakeWave * 38.f * Envelope;
			DesiredHeadRoll = -8.f * ShakeWave * Envelope;
			DesiredNeckPitch -= 6.f * Envelope;
		}

		// Smooth intermittent jaw-roar burst envelope (triggered on Chase entry, ambush hiss & periodic chase roars)
		if (JawRoarBurstTimer > 0.f && JawRoarBurstDuration > KINDA_SMALL_NUMBER)
		{
			const float BurstProgress = 1.f - FMath::Clamp(JawRoarBurstTimer / JawRoarBurstDuration, 0.f, 1.f);
			const float RoarEnvelope = FMath::Pow(FMath::Sin(PI * BurstProgress), 0.65f);
			DesiredJawOpen = FMath::Max(DesiredJawOpen, FMath::Lerp(10.f, 44.f, RoarEnvelope));
		}

		if (VocalJawPulseTimer > 0.f)
		{
			const float AmbientEnv = FMath::Sin(PI * FMath::Clamp(VocalJawPulseTimer / 0.85f, 0.f, 1.f));
			DesiredJawOpen = FMath::Max(DesiredJawOpen, 22.f * AmbientEnv);
		}

		if (bMoving)
		{
			const float StrideRollAmp = bChasing ? 5.0f : 2.0f;
			const float StrideYawAmp = bChasing ? 2.6f : 1.4f;
			DesiredRoll += FMath::Sin(GaitCycleTime) * StrideRollAmp;
			DesiredYaw += FMath::Cos(GaitCycleTime) * StrideYawAmp;
		}

		// Permanent Forward Wall-Clip Sweep: pull pivot X back up to -85 cm & clamp forward lunge if wall/door is ahead
		const float TargetWallPullbackX = ComputeForwardWallPullback();
		const float PullbackInterpSpeed = (TargetWallPullbackX < CurrentWallPullbackX) ? 18.f : 8.f;
		CurrentWallPullbackX = FMath::FInterpTo(CurrentWallPullbackX, TargetWallPullbackX, DeltaTime, PullbackInterpSpeed);

		CurrentCrouchOffset = FMath::FInterpTo(CurrentCrouchOffset, DesiredCrouch, DeltaTime, 7.f);
		CurrentBodyPitch = FMath::FInterpTo(CurrentBodyPitch, DesiredPitch, DeltaTime, 8.f);
		CurrentBodyRoll = FMath::FInterpTo(CurrentBodyRoll, DesiredRoll, DeltaTime, 7.f);
		CurrentBodyYaw = FMath::FInterpTo(CurrentBodyYaw, DesiredYaw, DeltaTime, 7.f);
		CurrentSpinePitch = FMath::FInterpTo(CurrentSpinePitch, DesiredSpinePitch, DeltaTime, 7.f);
		CurrentSpineYaw = FMath::FInterpTo(CurrentSpineYaw, DesiredSpineYaw, DeltaTime, 7.f);
		CurrentHeadLevelCompPitch = FMath::FInterpTo(CurrentHeadLevelCompPitch, DesiredHeadLevelCompPitch, DeltaTime, 7.f);
		CurrentLungeOffset = FMath::FInterpTo(CurrentLungeOffset, DesiredLungeX, DeltaTime, 12.f);
		CurrentHeadRoll = FMath::FInterpTo(CurrentHeadRoll, DesiredHeadRoll, DeltaTime, 6.f);
		CurrentHeadYaw = FMath::FInterpTo(CurrentHeadYaw, DesiredNeckYaw, DeltaTime, 7.f);
		CurrentHeadPitch = FMath::FInterpTo(CurrentHeadPitch, DesiredNeckPitch, DeltaTime, 7.f);
		CurrentJawOpen = FMath::FInterpTo(CurrentJawOpen, DesiredJawOpen, DeltaTime, 12.f);
		CurrentArmSprintPumpAlpha = FMath::FInterpTo(CurrentArmSprintPumpAlpha, DesiredArmSprintPumpAlpha, DeltaTime, 7.f);
		CurrentTailPitchBias = FMath::FInterpTo(CurrentTailPitchBias, DesiredTailPitchBias, DeltaTime, 5.f);

		// Heavy grounded foot-plant compression (strictly <= 0 while moving so planted leg NEVER floats off GroundZ!)
		const float ImpactWave = FMath::Max(0.f, FMath::Sin(2.f * GaitCycleTime + 0.35f));
		const float ImpactAmp = (bChasing ? 11.5f : 4.5f) * (1.f - 0.45f * CurrentCrouchStalkAlpha);
		const float PelvisBounceZ = bMoving
			? (-ImpactWave * ImpactAmp)
			: (FMath::Sin(IdleBreathTime) * 0.8f);
		const float LateralShiftY = bMoving
			? (FMath::Sin(GaitCycleTime) * (bChasing ? 7.5f : 3.2f))
			: 0.f;
		const float RamKickX = (DoorRamPulseTimer > 0.f) ? FMath::Sin(DoorRamPulseTimer * 25.f) * 14.f : 0.f;

		// Clamp forward offset against wall pullback so snout, neck & torso NEVER clip through walls or closed doors
		const float RawForwardX = RamKickX + CurrentLungeOffset;
		const float ClampedForwardX = (CurrentWallPullbackX < -0.5f)
			? FMath::Min(RawForwardX, 0.f) + CurrentWallPullbackX
			: RawForwardX;

		IndoraptorPivot->SetRelativeLocation(FVector(
			ClampedForwardX,
			LateralShiftY,
			-CapsuleHalfHeight + PelvisBounceZ + CurrentCrouchOffset));
		IndoraptorPivot->SetRelativeRotation(FRotator(CurrentBodyPitch, CurrentBodyYaw, CurrentBodyRoll));
		IndoraptorPivot->UpdateComponentToWorld();
		IndoraptorPoseableMesh->UpdateComponentToWorld();

		// Compute World-Space Stance Foot-Pinning & Swing Arc targets (scaled proportionally for +30% Indoraptor!)
		const FVector Forward2D = GetActorForwardVector().GetSafeNormal2D();
		const FVector Right2D = GetActorRightVector().GetSafeNormal2D();
		const float FootLateralOffset = 11.2f * IndoraptorMeshScale;
		const float NeutralForward = -1.5f * IndoraptorMeshScale;
		const float StepLead = FMath::Lerp(42.f, 66.f, SprintAlpha) * ScaleRatio * (1.f - 0.25f * CurrentCrouchStalkAlpha);
		const float LiftHeight = FMath::Lerp(30.f, 46.f, SprintAlpha) * ScaleRatio * (1.f - 0.35f * CurrentCrouchStalkAlpha);
		const float MaxFootReach2D = 104.f * ScaleRatio;
		const FVector FloorCenter(CurrLoc.X, CurrLoc.Y, GroundZ);

		FVector RightFootTargetWorld = PinnedRightFootWorld;
		FVector LeftFootTargetWorld = PinnedLeftFootWorld;
		bool bRightPlanted = true;
		bool bLeftPlanted = true;
		float RightSwingLiftAlpha = 0.f;
		float LeftSwingLiftAlpha = 0.f;

		if (bMoving)
		{
			float PhaseMod = FMath::Fmod(GaitCycleTime, 2.f * PI);
			if (PhaseMod < 0.f) PhaseMod += 2.f * PI;

			// Right leg: Stance [0, PI), Swing [PI, 2*PI)
			// Left leg:  Swing [0, PI), Stance [PI, 2*PI)
			bRightPlanted = (PhaseMod < PI);
			bLeftPlanted = !bRightPlanted;

			if (bShowcaseMovingAction)
			{
				// Treadmill in-place stride targets for Showcase Gym inspection
				const float RightCycle = bRightPlanted ? (PhaseMod / PI) : ((PhaseMod - PI) / PI);
				const float LeftCycle = bLeftPlanted ? ((PhaseMod - PI) / PI) : (PhaseMod / PI);

				const float RightFore = bRightPlanted ? FMath::Lerp(StepLead, -StepLead * 0.7f, RightCycle) : FMath::Lerp(-StepLead * 0.7f, StepLead, RightCycle);
				const float LeftFore = bLeftPlanted ? FMath::Lerp(StepLead, -StepLead * 0.7f, LeftCycle) : FMath::Lerp(-StepLead * 0.7f, StepLead, LeftCycle);

				RightSwingLiftAlpha = bRightPlanted ? 0.f : FMath::Sin(PI * RightCycle);
				LeftSwingLiftAlpha = bLeftPlanted ? 0.f : FMath::Sin(PI * LeftCycle);

				RightFootTargetWorld = FloorCenter + Forward2D * RightFore + Right2D * FootLateralOffset + FVector(0.f, 0.f, LiftHeight * RightSwingLiftAlpha);
				LeftFootTargetWorld = FloorCenter + Forward2D * LeftFore - Right2D * FootLateralOffset + FVector(0.f, 0.f, LiftHeight * LeftSwingLiftAlpha);
				PinnedRightFootWorld = RightFootTargetWorld;
				PinnedLeftFootWorld = LeftFootTargetWorld;
			}
			else
			{
				auto UpdateFootTarget = [&](
					const bool bPlanted,
					bool& bPrevPlanted,
					const float SwingAlpha,
					const float SideSign,
					FVector& PinnedWorld,
					FVector& SwingStartWorld,
					FVector& OutTargetWorld,
					float& OutLiftAlpha)
				{
					const FVector PredictedPlant = FloorCenter + Forward2D * StepLead + Right2D * (SideSign * FootLateralOffset);

					if (bPlanted && !bPrevPlanted)
					{
						// Foot just planted: lock exact world-space contact point strictly at GroundZ
						PinnedWorld = PredictedPlant;
						PinnedWorld.Z = GroundZ;
					}
					else if (!bPlanted && bPrevPlanted)
					{
						// Foot just lifted off: record swing start point
						SwingStartWorld = PinnedWorld;
					}
					bPrevPlanted = bPlanted;

					if (bPlanted)
					{
						// Keep pinned foot locked in world XY; clamp only if body outran reach
						PinnedWorld.Z = FMath::Max(PinnedWorld.Z, GroundZ);
						const FVector ToFoot2D(PinnedWorld.X - CurrLoc.X, PinnedWorld.Y - CurrLoc.Y, 0.f);
						if (ToFoot2D.Size() > MaxFootReach2D)
						{
							const FVector Clamped2D = ToFoot2D.GetSafeNormal() * MaxFootReach2D;
							PinnedWorld.X = CurrLoc.X + Clamped2D.X;
							PinnedWorld.Y = CurrLoc.Y + Clamped2D.Y;
						}
						OutTargetWorld = PinnedWorld;
						OutTargetWorld.Z = GroundZ;
						OutLiftAlpha = 0.f;
					}
					else
					{
						const float SmoothAlpha = FMath::SmoothStep(0.f, 1.f, FMath::Clamp(SwingAlpha, 0.f, 1.f));
						OutTargetWorld = FMath::Lerp(SwingStartWorld, PredictedPlant, SmoothAlpha);
						OutLiftAlpha = FMath::Sin(PI * FMath::Clamp(SwingAlpha, 0.f, 1.f));
						OutTargetWorld.Z = GroundZ + LiftHeight * OutLiftAlpha;
					}
				};

				const float RightSwingAlpha = bRightPlanted ? 0.f : ((PhaseMod - PI) / PI);
				const float LeftSwingAlpha = bLeftPlanted ? 0.f : (PhaseMod / PI);

				UpdateFootTarget(bRightPlanted, bPrevRightInStance, RightSwingAlpha, +1.f, PinnedRightFootWorld, SwingStartRightFootWorld, RightFootTargetWorld, RightSwingLiftAlpha);
				UpdateFootTarget(bLeftPlanted, bPrevLeftInStance, LeftSwingAlpha, -1.f, PinnedLeftFootWorld, SwingStartLeftFootWorld, LeftFootTargetWorld, LeftSwingLiftAlpha);
			}
		}
		else
		{
			// Stopped/Idle: settle both feet cleanly to grounded neutral stance on GroundZ
			const FVector NeutralRight = FloorCenter + Forward2D * NeutralForward + Right2D * FootLateralOffset;
			const FVector NeutralLeft = FloorCenter + Forward2D * NeutralForward - Right2D * FootLateralOffset;
			PinnedRightFootWorld = FMath::VInterpTo(PinnedRightFootWorld, NeutralRight, DeltaTime, 8.f);
			PinnedLeftFootWorld = FMath::VInterpTo(PinnedLeftFootWorld, NeutralLeft, DeltaTime, 8.f);
			PinnedRightFootWorld.Z = GroundZ;
			PinnedLeftFootWorld.Z = GroundZ;
			RightFootTargetWorld = PinnedRightFootWorld;
			LeftFootTargetWorld = PinnedLeftFootWorld;
			bPrevRightInStance = true;
			bPrevLeftInStance = true;
		}

		FPSRaptorBonePoseParams Pose;
		Pose.GaitPhaseRad = GaitCycleTime;
		Pose.StrideWeight = CurrentStrideWeight;
		Pose.TurnBankDeg = TurnBankDeg;
		Pose.TailAmpDeg = TailAmpDeg;
		Pose.TailWavePhaseRad = TailWaveTime;
		Pose.TailPitchBiasDeg = CurrentTailPitchBias;
		Pose.TailTipWiggleWeight = TailTipWiggleWeight;
		Pose.SpinePitchDeg = CurrentSpinePitch;
		Pose.SpineYawDeg = CurrentSpineYaw;
		Pose.NeckPitchDeg = CurrentHeadPitch;
		Pose.HeadLevelCompPitchDeg = CurrentHeadLevelCompPitch;
		Pose.NeckYawDeg = CurrentHeadYaw;
		Pose.HeadRollDeg = CurrentHeadRoll;
		Pose.JawOpenDeg = CurrentJawOpen;
		Pose.ArmSprintPumpAlpha = CurrentArmSprintPumpAlpha;
		Pose.ArmOrganicPhase = ArmOrganicTime;
		Pose.CrouchStalkAlpha = CurrentCrouchStalkAlpha;
		Pose.bUseFootIK = true;
		Pose.GroundZ = GroundZ;
		Pose.RightFootTargetWorld = RightFootTargetWorld;
		Pose.LeftFootTargetWorld = LeftFootTargetWorld;
		Pose.bRightFootPlanted = bRightPlanted;
		Pose.bLeftFootPlanted = bLeftPlanted;
		Pose.RightSwingLiftAlpha = RightSwingLiftAlpha;
		Pose.LeftSwingLiftAlpha = LeftSwingLiftAlpha;

		ApplySkeletalBonePose(Pose);
		return;
	}

	const float LegSwing = (EffectiveSpeed2D > 20.f && !IsFlinching()) ? FMath::Sin(GaitCycleTime) * 28.f : 0.f;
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
		const float BobZ = (EffectiveSpeed2D > 20.f && !IsFlinching()) ? FMath::Abs(FMath::Sin(GaitCycleTime)) * 5.f : 0.f;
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
	const EPSRaptorState State = GetCurrentState();
	if (bShowcaseMode || bCaptureTriggered || IsFlinching() || bIsChaseTelegraphing
		|| (State != EPSRaptorState::Chase && State != EPSRaptorState::SneakAttack))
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

	// PERMANENT WALL-BITE FIX: Require clear unobstructed ECC_Visibility LOS from BOTH
	// capsule center (+20 cm Z) AND head (+120 cm Z) to the player's chest (+35 cm Z).
	// Rejects capture if ANY solid wall, glass door, shutter, or closed slam door sits between them!
	const FVector PlayerChest = PlayerPawn->GetActorLocation() + FVector(0.f, 0.f, 35.f);
	const FVector CapsuleCenterStart = GetActorLocation() + FVector(0.f, 0.f, 20.f);
	const FVector HeadStart = GetActorLocation() + FVector(0.f, 0.f, 120.f);

	FCollisionQueryParams TraceParams(SCENE_QUERY_STAT(RaptorCaptureDualLOS), false, this);
	TraceParams.AddIgnoredActor(PlayerPawn);

	FHitResult CenterHit;
	if (World->LineTraceSingleByChannel(CenterHit, CapsuleCenterStart, PlayerChest, ECC_Visibility, TraceParams))
	{
		return;
	}

	FHitResult HeadHit;
	if (World->LineTraceSingleByChannel(HeadHit, HeadStart, PlayerChest, ECC_Visibility, TraceParams))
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

			UPSAudioHelper::PlayRaptorAttackHiss(this, GetHeadAudioLocation(), 1.25f);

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

	// Keep the trace origin safely inside the scaled capsule at +120cm so overhead pipes/lintels never block sight.
	const FVector EyePos = bHasIndoraptorMesh
		? (GetActorLocation() + FVector(0.f, 0.f, 120.f))
		: (HeadPivot ? HeadPivot->GetComponentLocation() : (GetActorLocation() + FVector(0.f, 0.f, 70.f)));
	const FVector TargetPos = TargetActor->GetActorLocation() + FVector(0.f, 0.f, 40.f);
	const FVector ToTarget = TargetPos - EyePos;
	const float Dist = ToTarget.Size();

	if (Dist > 3000.f)
	{
		return false;
	}

	// Within 220 cm, peripheral awareness sees around the raptor; otherwise enforce 130 deg total FOV (65 deg half-angle).
	if (Dist > 220.f)
	{
		const FVector Forward = GetActorForwardVector().GetSafeNormal2D();
		const FVector Dir2D = ToTarget.GetSafeNormal2D();
		const float CosHalfFov = FMath::Cos(FMath::DegreesToRadians(65.f));
		if (FVector::DotProduct(Forward, Dir2D) < CosHalfFov)
		{
			return false;
		}
	}

	if (UPSEQSHelper::HasLineOfSight(GetWorld(), EyePos, TargetPos, this, TargetActor))
	{
		return true;
	}

	// Fallback mid-torso trace (+45 cm Z on raptor -> +35 cm Z on player) so doorways and overhead pipes never blind the raptor.
	const FVector MidTorsoStart = GetActorLocation() + FVector(0.f, 0.f, 45.f);
	const FVector MidTorsoEnd = TargetActor->GetActorLocation() + FVector(0.f, 0.f, 35.f);
	return UPSEQSHelper::HasLineOfSight(GetWorld(), MidTorsoStart, MidTorsoEnd, this, TargetActor);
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
	case EPSRaptorState::SneakAttack:
		MoveComp->MaxWalkSpeed = SneakAttackSpeed;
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
	else
	{
		bIsCrouchStalking = false;
	}
	if (NewState == EPSRaptorState::SneakAttack)
	{
		bIsCrouchStalking = true;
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
		SuspiciousTiltSign = FMath::RandBool() ? 1.f : -1.f;
		TargetHeadRoll = SuspiciousTiltSign * FMath::FRandRange(22.f, 30.f);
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
			float DistToPlayer = 900.f;
			if (const UWorld* World = GetWorld())
			{
				if (const APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(World, 0))
				{
					DistToPlayer = FVector::Dist(GetActorLocation(), PlayerPawn->GetActorLocation());
				}
			}
			PlaySpotVocal(DistToPlayer);
		}
		UE_LOG(LogTemp, Log, TEXT("[Raptor] *SPOT VOCAL* -> SuspiciousLockOn (tilt=%.1f deg)"), TargetHeadRoll);
	}
	else if (NewState == EPSRaptorState::Chase)
	{
		ChaseVocalTimer = FMath::FRandRange(4.5f, 7.5f);

		if (EyeMat)
		{
			EyeMat->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.0f, 0.08f, 0.02f, 1.f));
			EyeMat->SetVectorParameterValue(TEXT("BaseColor"), FLinearColor(1.0f, 0.08f, 0.02f, 1.f));
		}
		const float Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
		if (OldState != NewState && (Now - LastChaseShriekTime >= ChaseShriekCooldown))
		{
			LastChaseShriekTime = Now;
			TriggerJawRoarBurst(1.30f);
			if (ScreechSound)
			{
				UGameplayStatics::PlaySoundAtLocation(this, ScreechSound, GetHeadAudioLocation());
			}
			else
			{
				UPSAudioHelper::PlayRandomRaptorChaseVocal(this, GetHeadAudioLocation(), 1.15f);
			}
		}
		UE_LOG(LogTemp, Log, TEXT("[Raptor] *CHASE SCREAM/SCREECH* -> Chase!"));
	}
	else if (NewState == EPSRaptorState::Search)
	{
		if (EyeMat)
		{
			EyeMat->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.0f, 0.78f, 0.05f, 1.f));
			EyeMat->SetVectorParameterValue(TEXT("BaseColor"), FLinearColor(1.0f, 0.78f, 0.05f, 1.f));
		}
		if (OldState != NewState)
		{
			UPSAudioHelper::PlayRandomRaptorSearchVocal(this, GetHeadAudioLocation(), 1.0f);
			VocalJawPulseTimer = 0.85f;
		}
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
