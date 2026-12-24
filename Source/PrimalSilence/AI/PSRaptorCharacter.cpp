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

	PrevActorYaw = GetActorRotation().Yaw;
	bHasPrevActorYaw = true;
	AmbientVocalTimer = FMath::FRandRange(5.0f, 11.0f);
	PatrolLookTimer = FMath::FRandRange(1.2f, 2.8f);
	PatrolPostureTimer = FMath::FRandRange(6.0f, 11.0f);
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

	if (bIsPouncing)
	{
		PounceAirTime += DeltaTime;
		const UCharacterMovementComponent* MoveComp = GetCharacterMovement();
		if (PounceAirTime > 0.15f && MoveComp && !MoveComp->IsFalling())
		{
			bIsPouncing = false;
			PounceAirTime = 0.f;
		}
	}

	const EPSRaptorState CurrentState = GetCurrentState();
	UpdateProceduralAnimation(DeltaTime);
	UpdateAmbientVocalizations(DeltaTime, CurrentState);
	UpdateBreathAudio(CurrentState);
	CheckCaptureOverlap();
}

void APSRaptorCharacter::Landed(const FHitResult& Hit)
{
	Super::Landed(Hit);

	if (bIsPouncing)
	{
		bIsPouncing = false;
		PounceAirTime = 0.f;
		const FVector FootLoc = GetActorLocation() - FVector(0.f, 0.f, 95.f);
		UPSAudioHelper::PlaySpatialSound(this, PSAudioPaths::SFX_Raptor_ClawStep_Run, FootLoc, 1.15f, FMath::FRandRange(0.86f, 0.96f));
	}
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
	if (MoveComp && !MoveComp->IsMovingOnGround())
	{
		return;
	}

	if (GetVelocity().Size2D() <= 25.f)
	{
		return;
	}

	const EPSRaptorState State = GetCurrentState();
	const TCHAR* StepAsset = (State == EPSRaptorState::Chase)
		? PSAudioPaths::SFX_Raptor_ClawStep_Run
		: PSAudioPaths::SFX_Raptor_ClawStep_Walk;

	float StepVolume = 0.80f;
	switch (State)
	{
	case EPSRaptorState::Chase:
		StepVolume = 1.05f;
		break;
	case EPSRaptorState::Investigate:
	case EPSRaptorState::Search:
		StepVolume = 0.85f;
		break;
	case EPSRaptorState::SuspiciousLockOn:
	case EPSRaptorState::StalkAmbush:
		StepVolume = 0.65f;
		break;
	case EPSRaptorState::Patrol:
	default:
		StepVolume = 0.78f;
		break;
	}

	const float PitchJitter = (State == EPSRaptorState::Chase)
		? FMath::FRandRange(0.94f, 1.08f)
		: FMath::FRandRange(0.92f, 1.06f);
	const FVector FootOffset = GetActorRightVector() * (bIsRightFoot ? 26.f : -26.f) - FVector(0.f, 0.f, 95.f);
	UPSAudioHelper::PlaySpatialSound(this, StepAsset, GetActorLocation() + FootOffset, StepVolume, PitchJitter);
}

void APSRaptorCharacter::UpdateAmbientVocalizations(float DeltaTime, EPSRaptorState State)
{
	if (bCaptureTriggered || IsFlinching() || bIsChaseTelegraphing)
	{
		return;
	}

	if (State != EPSRaptorState::Patrol && State != EPSRaptorState::Investigate && State != EPSRaptorState::Search)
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

	AmbientVocalTimer -= DeltaTime;
	if (AmbientVocalTimer <= 0.f)
	{
		AmbientVocalTimer = FMath::FRandRange(5.0f, 11.0f);
		const bool bPlaySnarl = (State == EPSRaptorState::Search)
			? (FMath::FRand() < 0.65f)
			: FMath::RandBool();
		const TCHAR* VocalPath = bPlaySnarl
			? PSAudioPaths::SFX_Raptor_SearchSnarl
			: PSAudioPaths::SFX_Raptor_AmbientHiss;
		const float Vol = (State == EPSRaptorState::Patrol) ? 0.78f : 0.90f;
		UPSAudioHelper::PlaySpatialSound(this, VocalPath, GetHeadAudioLocation(), Vol, FMath::FRandRange(0.94f, 1.06f));
		VocalJawPulseTimer = 0.75f;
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
	if (bMatchPlaying && !bCaptureTriggered && !IsFlinching() && World)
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
			BreathAudioComp = UPSAudioHelper::SpawnAttachedLoop(AttachTarget, PSAudioPaths::SFX_Raptor_Breath_Close, true, TargetVolume);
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

	const float GaitRad = Pose.GaitPhaseRad;
	const float StrideW = Pose.StrideWeight;
	const float PounceA = FMath::Clamp(Pose.PounceAlpha, 0.f, 1.f);
	const float SinGait = FMath::Sin(GaitRad);
	const float CosGait = FMath::Cos(GaitRad);
	const float BreathWave = FMath::Sin(IdleBreathTime);

	// 1. Pelvis weight shift & roll over the planted leg + turn banking
	//    Right stance (0..PI): SinGait > 0 -> hip rolls slightly right (-Roll in Object_178 CS).
	//    Left stance (PI..2PI): SinGait < 0 -> hip rolls slightly left (+Roll in Object_178 CS).
	const float PelvisPitch = -Pose.SpinePitchDeg * 0.16f - FMath::Sin(2.f * GaitRad + 0.5f) * 2.2f * StrideW * (1.f - PounceA);
	const float PelvisYaw = -CosGait * 6.5f * StrideW * (1.f - PounceA) + Pose.SpineYawDeg * 0.2f;
	const float PelvisRoll = (-SinGait * 4.8f * StrideW * (1.f - PounceA)) - Pose.TurnBankDeg * 0.45f;
	SetBoneDelta(TEXT("pelvis_01"), PelvisPitch, PelvisYaw, PelvisRoll);

	// 2. Grounded bipedal stride kinematics (Right = GaitRad, Left = GaitRad + PI)
	//    Foot plant at LegPhase = 0 (mod 2*PI):
	//      Stance [0..PI]: Sin >= 0 (Lift = 0, foot grounded, sweeps forward-to-back via Cos)
	//      Swing  [PI..2PI]: Sin < 0 (Lift = -Sin > 0, high knee bend + horselink flex + claw curl)
	auto ApplyLegStride = [&](
		const float LegPhase,
		const float PounceThighTarget,
		const FName ThighBone,
		const FName KneeBone,
		const FName HorselinkBone,
		const FName AnkleBone)
	{
		const float ForeBack = FMath::Cos(LegPhase);               // +1 plant forward, -1 push-off back
		const float SinLeg = FMath::Sin(LegPhase);
		const float Lift = FMath::Max(0.f, -SinLeg);               // peaks at 3*PI/2 (mid-swing)
		const float StanceMid = FMath::Max(0.f, SinLeg);           // peaks at PI/2 (mid-stance)
		const float PushOff = FMath::Max(0.f, -ForeBack) * (1.f - Lift * 0.5f);
		const float PlantImpact = FMath::Max(0.f, ForeBack) * StanceMid;

		const float WalkThigh = (ForeBack * 28.f + Lift * 24.f) * StrideW + BreathWave * 1.1f * (1.f - FMath::Min(1.f, StrideW));
		const float WalkKnee = (-Lift * 48.f - PlantImpact * 14.f + PushOff * 16.f) * StrideW;
		const float WalkHorselink = (Lift * 42.f - PushOff * 18.f + StanceMid * 8.f) * StrideW;
		const float WalkAnkle = (-Lift * 30.f + PushOff * 14.f - ForeBack * 10.f) * StrideW;

		const float ThighPitch = FMath::Lerp(WalkThigh, PounceThighTarget, PounceA);
		const float KneePitch = FMath::Lerp(WalkKnee, -14.f, PounceA);
		const float HorselinkPitch = FMath::Lerp(WalkHorselink, 20.f, PounceA);
		const float AnklePitch = FMath::Lerp(WalkAnkle, -22.f, PounceA);

		SetBoneDelta(ThighBone, ThighPitch, 0.f, 0.f);
		SetBoneDelta(KneeBone, KneePitch, 0.f, 0.f);
		SetBoneDelta(HorselinkBone, HorselinkPitch, 0.f, 0.f);
		SetBoneDelta(AnkleBone, AnklePitch, 0.f, 0.f);
	};

	ApplyLegStride(GaitRad, 30.f, TEXT("leg-right-thigh_090"), TEXT("leg-right-knee_091"), TEXT("leg-right-horselink_092"), TEXT("leg-right-ankle_093"));
	ApplyLegStride(GaitRad + PI, 20.f, TEXT("leg-left-thigh_0107"), TEXT("leg-left-knee_0108"), TEXT("leg-left-horselink_0109"), TEXT("leg-left-ankle_0110"));

	// 3. Dynamic 9-bone tail counterbalance wave (high fluid wiggle on Patrol, extended straight counterbalance on Chase/Pounce)
	static const FName TailBones[9] = {
		TEXT("tail-1_081"), TEXT("tail-2_082"), TEXT("tail-3_083"),
		TEXT("tail-4_084"), TEXT("tail-5_085"), TEXT("tail-6_086"),
		TEXT("tail-7_087"), TEXT("tail-8_088"), TEXT("tail-9_089")
	};
	const float EffectiveTailAmp = Pose.TailAmpDeg * (1.f - 0.65f * PounceA);
	for (int32 k = 0; k < 9; ++k)
	{
		const float SegPhase = Pose.TailWavePhaseRad - static_cast<float>(k) * 0.52f;
		const float SegWeight = 0.50f + 0.12f * static_cast<float>(k);
		const float SegYaw = FMath::Sin(SegPhase) * EffectiveTailAmp * SegWeight - Pose.TurnBankDeg * (0.14f + 0.03f * static_cast<float>(k));
		const float SegPitch = FMath::Cos(SegPhase * 0.5f) * (EffectiveTailAmp * 0.16f)
			- Pose.SpinePitchDeg * 0.07f
			+ Pose.TailPitchBiasDeg * (0.20f - 0.015f * static_cast<float>(k));
		SetBoneDelta(TailBones[k], SegPitch, SegYaw, 0.f);
	}

	// 4. Expressive Spine, Neck, Head & Jaw (with turn-lead yaw & banking roll)
	const float SpineCounterYaw = CosGait * 4.0f * StrideW * (1.f - PounceA) + Pose.SpineYawDeg;
	const float SpineBankRoll = -Pose.TurnBankDeg * 0.12f;
	SetBoneDelta(TEXT("spine-lower_04"), Pose.SpinePitchDeg * 0.25f + BreathWave * 0.8f, SpineCounterYaw * 0.35f, SpineBankRoll);
	SetBoneDelta(TEXT("spine-middle-1_05"), Pose.SpinePitchDeg * 0.25f + BreathWave * 0.9f, SpineCounterYaw * 0.30f, SpineBankRoll);
	SetBoneDelta(TEXT("spine-middle-2_06"), Pose.SpinePitchDeg * 0.25f + BreathWave * 0.7f, SpineCounterYaw * 0.20f, SpineBankRoll);
	SetBoneDelta(TEXT("spine-upper_07"), Pose.SpinePitchDeg * 0.25f, SpineCounterYaw * 0.15f, SpineBankRoll * 0.5f);

	SetBoneDelta(TEXT("head-neck-lower_011"), Pose.NeckPitchDeg * 0.28f, Pose.NeckYawDeg * 0.18f, Pose.HeadRollDeg * 0.10f);
	SetBoneDelta(TEXT("head-neck-middle-1_012"), Pose.NeckPitchDeg * 0.24f, Pose.NeckYawDeg * 0.18f, Pose.HeadRollDeg * 0.15f);
	SetBoneDelta(TEXT("head-neck-middle-2_013"), Pose.NeckPitchDeg * 0.20f, Pose.NeckYawDeg * 0.16f, Pose.HeadRollDeg * 0.20f);
	SetBoneDelta(TEXT("head-neck-middle-3_014"), Pose.NeckPitchDeg * 0.14f, Pose.NeckYawDeg * 0.16f, Pose.HeadRollDeg * 0.20f);
	SetBoneDelta(TEXT("head-neck-upper_015"), Pose.NeckPitchDeg * 0.14f, Pose.NeckYawDeg * 0.32f, Pose.HeadRollDeg * 0.35f);

	// Jaw opens downward (-Pitch around +X axis)
	SetBoneDelta(TEXT("head-jaw_016"), -FMath::Clamp(Pose.JawOpenDeg, 0.f, 52.f), 0.f, 0.f);

	// 5. Active Forearms & Claws (restless fidget in Patrol, reaching/swiping/clawing in Chase, outstretched grab in Pounce)
	const float Swipe = FMath::Clamp(Pose.ArmSwipeIntensity, 0.f, 1.f);
	const float RightSwipeWave = FMath::Sin(GaitRad + 0.45f);
	const float LeftSwipeWave = FMath::Sin(GaitRad + PI + 0.45f);
	const float FidgetRight = FMath::Sin(Pose.ArmFidgetPhase * 1.35f);
	const float FidgetLeft = FMath::Sin(Pose.ArmFidgetPhase * 1.65f + 1.9f);

	const float WalkRightShPitch = -CosGait * 16.f * StrideW + Pose.ArmReachDeg + FMath::Max(0.f, RightSwipeWave) * 24.f * Swipe + FidgetRight * 4.5f;
	const float WalkRightShYaw = (-6.f + RightSwipeWave * 15.f) * Swipe + FidgetRight * 3.f;
	const float WalkRightElbPitch = (-10.f + RightSwipeWave * 22.f) * Swipe - Pose.ArmReachDeg * 0.22f + FidgetRight * 5.f;
	const float WalkRightWrPitch = (-14.f - FMath::Max(0.f, RightSwipeWave) * 24.f) * (0.35f + 0.65f * Swipe) + FidgetRight * 8.f;
	const float WalkRightWrRoll = RightSwipeWave * 18.f * Swipe;

	const float WalkLeftShPitch = CosGait * 16.f * StrideW + Pose.ArmReachDeg + FMath::Max(0.f, LeftSwipeWave) * 24.f * Swipe + FidgetLeft * 4.5f;
	const float WalkLeftShYaw = (6.f - LeftSwipeWave * 15.f) * Swipe - FidgetLeft * 3.f;
	const float WalkLeftElbPitch = (-10.f + LeftSwipeWave * 22.f) * Swipe - Pose.ArmReachDeg * 0.22f + FidgetLeft * 5.f;
	const float WalkLeftWrPitch = (-14.f - FMath::Max(0.f, LeftSwipeWave) * 24.f) * (0.35f + 0.65f * Swipe) + FidgetLeft * 8.f;
	const float WalkLeftWrRoll = -LeftSwipeWave * 18.f * Swipe;

	SetBoneDelta(TEXT("arm-right-shoulder-2_039"), FMath::Lerp(WalkRightShPitch, 48.f, PounceA), FMath::Lerp(WalkRightShYaw, -14.f, PounceA), 0.f);
	SetBoneDelta(TEXT("arm-right-elbow_040"), FMath::Lerp(WalkRightElbPitch, 22.f, PounceA), 0.f, 0.f);
	SetBoneDelta(TEXT("arm-right-wrist_041"), FMath::Lerp(WalkRightWrPitch, -30.f, PounceA), 0.f, FMath::Lerp(WalkRightWrRoll, -12.f, PounceA));

	SetBoneDelta(TEXT("arm-left-shoulder-2_061"), FMath::Lerp(WalkLeftShPitch, 46.f, PounceA), FMath::Lerp(WalkLeftShYaw, 14.f, PounceA), 0.f);
	SetBoneDelta(TEXT("arm-left-elbow_062"), FMath::Lerp(WalkLeftElbPitch, 20.f, PounceA), 0.f, 0.f);
	SetBoneDelta(TEXT("arm-left-wrist_063"), FMath::Lerp(WalkLeftWrPitch, -30.f, PounceA), 0.f, FMath::Lerp(WalkLeftWrRoll, 12.f, PounceA));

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

	const float PhaseRad = GaitPhase * 2.f * PI;
	const float PelvisBounceZ = -FMath::Sin(2.f * PhaseRad + 0.5f) * 3.0f;
	const float LateralShiftY = FMath::Sin(PhaseRad) * 3.5f;

	if (IndoraptorPivot)
	{
		const float CapsuleHalfHeight = GetCapsuleComponent() ? GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight() : 105.f;
		// Keep planted foot squarely grounded on the concrete (no floating or floor-clipping)
		IndoraptorPivot->SetRelativeLocation(FVector(8.f, LateralShiftY, -CapsuleHalfHeight + PelvisBounceZ));
		IndoraptorPivot->SetRelativeRotation(FRotator(-7.f, 0.f, 4.f));
	}

	FPSRaptorBonePoseParams Pose;
	Pose.GaitPhaseRad = PhaseRad;
	Pose.StrideWeight = 1.18f;                // Grounded planted right foot + high lifted swinging left knee/claws
	Pose.TurnBankDeg = 5.f;                   // Dynamic predatory lean
	Pose.TailAmpDeg = 10.5f;                  // Extended sinuous tail counterbalance
	Pose.TailWavePhaseRad = PhaseRad + 0.55f;
	Pose.TailPitchBiasDeg = 2.f;
	Pose.SpinePitchDeg = -11.f;               // Aggressive forward chase lean
	Pose.SpineYawDeg = 4.f;
	Pose.NeckPitchDeg = -5.f;                 // Focused lunging neck
	Pose.NeckYawDeg = 7.f;
	Pose.HeadRollDeg = -5.f;
	Pose.JawOpenDeg = bOpenJaw ? 42.f : 4.f;  // Wide-open roaring jaw
	Pose.ArmReachDeg = 24.f;                  // Active reaching/swiping forearms & claws
	Pose.ArmSwipeIntensity = 1.0f;
	Pose.ArmFidgetPhase = 0.f;
	Pose.PounceAlpha = 0.f;

	ApplySkeletalBonePose(Pose);
}

void APSRaptorCharacter::UpdateProceduralAnimation(float DeltaTime)
{
	const float Speed2D = GetVelocity().Size2D();
	const EPSRaptorState State = GetCurrentState();
	const UCharacterMovementComponent* MoveComp = GetCharacterMovement();
	const bool bAirborne = (MoveComp && MoveComp->IsFalling()) || bIsPouncing;
	IdleBreathTime += DeltaTime * 2.2f;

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

	// Advance gait cycle and detect exact foot-plant crossings at 0.0 (Right) and PI (Left)
	if (Speed2D > 20.f && !IsFlinching() && !bAirborne)
	{
		const float PrevGait = GaitCycleTime;
		const float GaitFreq = (State == EPSRaptorState::Chase)
			? FMath::Clamp(Speed2D / 76.f, 5.0f, 11.5f)
			: FMath::Clamp(Speed2D / 92.f, 2.6f, 7.5f);
		GaitCycleTime += DeltaTime * GaitFreq;

		const int32 PrevHalf = FMath::FloorToInt(PrevGait / PI);
		const int32 NewHalf = FMath::FloorToInt(GaitCycleTime / PI);
		if (NewHalf > PrevHalf)
		{
			const bool bIsRightFoot = ((NewHalf & 1) == 0);
			OnFootPlant(bIsRightFoot);
		}
	}

	// Organic Patrol head/neck wandering & occasional posture shifts (stalking crouch vs upright bipedal scan/sniff)
	if (State == EPSRaptorState::Patrol && !IsFlinching() && !bCaptureTriggered)
	{
		PatrolLookTimer -= DeltaTime;
		if (PatrolLookTimer <= 0.f)
		{
			PatrolLookTimer = FMath::FRandRange(1.6f, 3.6f);
			PatrolLookTargetYaw = FMath::FRandRange(-32.f, 32.f);
			PatrolLookTargetPitch = FMath::FRandRange(-8.f, 16.f);
			PatrolLookTargetRoll = FMath::FRandRange(-10.f, 10.f);
		}

		PatrolPostureTimer -= DeltaTime;
		if (PatrolPostureTimer <= 0.f)
		{
			if (PatrolPostureMode == 0)
			{
				const float Roll = FMath::FRand();
				PatrolPostureMode = (Roll < 0.32f) ? 1 : ((Roll < 0.60f) ? 2 : 0);
				PatrolPostureTimer = (PatrolPostureMode == 0) ? FMath::FRandRange(5.0f, 9.0f) : FMath::FRandRange(2.4f, 4.4f);
			}
			else
			{
				PatrolPostureMode = 0;
				PatrolPostureTimer = FMath::FRandRange(6.0f, 11.0f);
			}
		}
	}
	else
	{
		PatrolPostureMode = 0;
	}

	if (bHasIndoraptorMesh && IndoraptorPivot)
	{
		const float CapsuleHalfHeight = GetCapsuleComponent() ? GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight() : 105.f;
		const bool bMoving = (Speed2D > 20.f && !IsFlinching() && !bCaptureTriggered && !bAirborne);
		const bool bChasing = (State == EPSRaptorState::Chase);

		const float TargetStrideWeight = bMoving
			? FMath::Clamp(Speed2D / (bChasing ? 500.f : 310.f), 0.45f, bChasing ? 1.22f : 0.90f)
			: 0.f;
		CurrentStrideWeight = FMath::FInterpTo(CurrentStrideWeight, TargetStrideWeight, DeltaTime, 8.f);

		const float TargetPounceAlpha = bAirborne ? 1.f : 0.f;
		CurrentPounceAlpha = FMath::FInterpTo(CurrentPounceAlpha, TargetPounceAlpha, DeltaTime, bAirborne ? 14.f : 10.f);

		const float TailFreq = bChasing ? 6.8f : (bMoving ? 3.8f : 1.9f);
		TailWaveTime += DeltaTime * TailFreq;

		// Dynamic body banking into left/right turns during Chase/Sprint (and lighter banking when trotting)
		const float BankScale = bChasing ? 0.090f : (bMoving ? 0.032f : 0.f);
		const float TurnBankDeg = FMath::Clamp(SmoothedYawRate * BankScale, -18.f, 18.f);
		const float TurnLeadYaw = bMoving ? FMath::Clamp(SmoothedYawRate * (bChasing ? 0.075f : 0.04f), -16.f, 16.f) : 0.f;

		float DesiredCrouch = 0.f;
		float DesiredPitch = FMath::Sin(IdleBreathTime) * 1.1f;
		float DesiredRoll = TurnBankDeg;
		float DesiredYaw = 0.f;
		float DesiredLungeX = 0.f;

		float DesiredSpinePitch = 0.f;
		float DesiredSpineYaw = TurnLeadYaw * 0.45f;
		float DesiredNeckPitch = 0.f;
		float DesiredNeckYaw = TargetHeadYaw + TurnLeadYaw * 0.55f;
		float DesiredHeadRoll = TargetHeadRoll;
		float DesiredJawOpen = 3.5f + FMath::Max(0.f, FMath::Sin(IdleBreathTime)) * 2.2f;
		float DesiredArmReach = 0.f;
		float DesiredArmSwipe = 0.f;
		float DesiredTailPitchBias = 4.f;
		float TailAmpDeg = bMoving ? 11.5f : 6.5f;

		if (bCaptureTriggered)
		{
			DesiredPitch = -14.f;
			DesiredLungeX = 26.f;
			DesiredCrouch = -8.f;
			DesiredSpinePitch = -14.f;
			DesiredNeckPitch = -10.f;
			DesiredJawOpen = 46.f;
			DesiredArmReach = 32.f;
			DesiredArmSwipe = 1.0f;
			DesiredTailPitchBias = 2.f;
			TailAmpDeg = 13.f;
		}
		else if (IsFlinching())
		{
			DesiredPitch = 10.f;
			DesiredSpinePitch = 14.f;
			DesiredNeckPitch = 20.f;
			DesiredNeckYaw = FMath::Sin(FlinchRemainingTime * 22.f) * 26.f;
			DesiredHeadRoll = -22.f;
			DesiredJawOpen = 30.f;
			DesiredArmReach = -8.f;
			TailAmpDeg = 15.f;
		}
		else if (bAirborne)
		{
			// Full airborne predatory pounce lunge pose
			DesiredPitch = -12.f;
			DesiredLungeX = 16.f;
			DesiredSpinePitch = -14.f;
			DesiredNeckPitch = -8.f;
			DesiredJawOpen = 46.f;
			DesiredArmReach = 38.f;
			DesiredArmSwipe = 0.85f;
			DesiredTailPitchBias = 4.f;
			TailAmpDeg = 5.0f;
		}
		else if (bIsChaseTelegraphing)
		{
			DesiredCrouch = -18.f;
			DesiredPitch = -10.f;
			DesiredSpinePitch = -16.f;
			DesiredNeckPitch = -14.f;
			DesiredJawOpen = 38.f;
			DesiredArmReach = 24.f;
			DesiredArmSwipe = 0.45f;
			DesiredTailPitchBias = -2.f;
			TailAmpDeg = 13.f;
		}
		else if (bChasing)
		{
			// Aggressive sprint: banked turns, straight counterbalance tail, active reaching/swiping forearms
			DesiredPitch = -8.f + (bMoving ? -FMath::Sin(2.f * GaitCycleTime + 0.5f) * 2.4f : 0.f);
			DesiredCrouch = -5.f;
			DesiredSpinePitch = -13.f;
			DesiredNeckPitch = -6.f;
			DesiredJawOpen = 28.f + FMath::Sin(IdleBreathTime * 3.8f) * 7.f;
			DesiredArmReach = 22.f;
			DesiredArmSwipe = 1.0f;
			DesiredTailPitchBias = -2.f;
			TailAmpDeg = 5.5f;
		}
		else if (State == EPSRaptorState::StalkAmbush)
		{
			DesiredPitch = -5.f;
			DesiredCrouch = -12.f;
			DesiredSpinePitch = -12.f;
			DesiredNeckPitch = -6.f;
			DesiredJawOpen = 9.f;
			DesiredArmReach = 12.f;
			DesiredArmSwipe = 0.25f;
			DesiredTailPitchBias = 2.f;
			TailAmpDeg = 9.0f;
		}
		else if (State == EPSRaptorState::SuspiciousLockOn)
		{
			// Distinct curious head tilt (22-30 deg), neck craning forward, slightly parted jaw
			DesiredPitch = -3.f + FMath::Sin(IdleBreathTime * 1.3f) * 1.0f;
			DesiredSpinePitch = -6.f;
			DesiredNeckPitch = -7.f;
			DesiredHeadRoll = FMath::IsNearlyZero(TargetHeadRoll) ? (SuspiciousTiltSign * 26.f) : TargetHeadRoll;
			DesiredJawOpen = 11.f + FMath::Sin(IdleBreathTime * 2.5f) * 2.f;
			DesiredArmReach = 6.f;
			DesiredTailPitchBias = 5.f;
			TailAmpDeg = 7.5f;
		}
		else if (State == EPSRaptorState::Investigate || State == EPSRaptorState::Search)
		{
			// Curious head tilt + forward craning neck + parted jaw while scanning
			DesiredPitch = -3.f;
			DesiredSpinePitch = -6.f;
			DesiredNeckPitch = -6.f;
			DesiredNeckYaw = TargetHeadYaw + TurnLeadYaw * 0.4f;
			DesiredHeadRoll = FMath::IsNearlyZero(TargetHeadRoll)
				? (FMath::Sin(IdleBreathTime * 0.65f) * 22.f)
				: TargetHeadRoll;
			DesiredJawOpen = 10.f + FMath::Max(0.f, FMath::Sin(IdleBreathTime * 2.f)) * 2.5f;
			DesiredArmReach = 5.f;
			DesiredTailPitchBias = 5.f;
			TailAmpDeg = 11.5f;
		}
		else // Patrol: natural wandering head/neck, high wiggling tail, occasional low crouch or upright scan/sniff
		{
			const bool bAIHasExplicitHeadYaw = !FMath::IsNearlyZero(TargetHeadYaw, 0.5f);
			const bool bAIHasExplicitHeadRoll = !FMath::IsNearlyZero(TargetHeadRoll, 0.5f);
			DesiredNeckYaw = (bAIHasExplicitHeadYaw ? TargetHeadYaw : PatrolLookTargetYaw) + TurnLeadYaw * 0.4f;
			DesiredHeadRoll = bAIHasExplicitHeadRoll ? TargetHeadRoll : PatrolLookTargetRoll;
			DesiredNeckPitch = PatrolLookTargetPitch;
			DesiredTailPitchBias = 8.f;
			TailAmpDeg = bMoving ? 13.5f : 8.5f;

			if (PatrolPostureMode == 1)
			{
				// Brief low stalking crouch
				DesiredCrouch = -13.f;
				DesiredPitch = -5.f;
				DesiredSpinePitch = -13.f;
				DesiredNeckPitch = -6.f;
				DesiredArmReach = 10.f;
				DesiredTailPitchBias = 3.f;
			}
			else if (PatrolPostureMode == 2)
			{
				// Brief upright bipedal scan/sniff posture
				DesiredCrouch = 2.f;
				DesiredPitch = 5.f;
				DesiredSpinePitch = 12.f;
				DesiredNeckPitch = 11.f + FMath::Sin(IdleBreathTime * 4.2f) * 3.5f;
				DesiredJawOpen = 6.5f + FMath::Max(0.f, FMath::Sin(IdleBreathTime * 4.2f)) * 3.f;
				DesiredTailPitchBias = -4.f;
			}
		}

		// Brief jaw-part pulse whenever an ambient hiss/snarl fires
		if (VocalJawPulseTimer > 0.f)
		{
			DesiredJawOpen = FMath::Max(DesiredJawOpen, 18.f * FMath::Clamp(VocalJawPulseTimer / 0.75f, 0.f, 1.f));
		}

		if (bMoving)
		{
			const float StrideRollAmp = bChasing ? 3.2f : 2.0f;
			const float StrideYawAmp = bChasing ? 2.4f : 1.4f;
			DesiredRoll += FMath::Sin(GaitCycleTime) * StrideRollAmp;
			DesiredYaw += FMath::Cos(GaitCycleTime) * StrideYawAmp;
		}

		CurrentCrouchOffset = FMath::FInterpTo(CurrentCrouchOffset, DesiredCrouch, DeltaTime, 8.f);
		CurrentBodyPitch = FMath::FInterpTo(CurrentBodyPitch, DesiredPitch, DeltaTime, 8.f);
		CurrentBodyRoll = FMath::FInterpTo(CurrentBodyRoll, DesiredRoll, DeltaTime, 7.f);
		CurrentBodyYaw = FMath::FInterpTo(CurrentBodyYaw, DesiredYaw, DeltaTime, 7.f);
		CurrentSpinePitch = FMath::FInterpTo(CurrentSpinePitch, DesiredSpinePitch, DeltaTime, 7.f);
		CurrentSpineYaw = FMath::FInterpTo(CurrentSpineYaw, DesiredSpineYaw, DeltaTime, 7.f);
		CurrentLungeOffset = FMath::FInterpTo(CurrentLungeOffset, DesiredLungeX, DeltaTime, 12.f);
		CurrentHeadRoll = FMath::FInterpTo(CurrentHeadRoll, DesiredHeadRoll, DeltaTime, 6.f);
		CurrentHeadYaw = FMath::FInterpTo(CurrentHeadYaw, DesiredNeckYaw, DeltaTime, 6.f);
		CurrentHeadPitch = FMath::FInterpTo(CurrentHeadPitch, DesiredNeckPitch, DeltaTime, 7.f);
		CurrentJawOpen = FMath::FInterpTo(CurrentJawOpen, DesiredJawOpen, DeltaTime, 11.f);
		CurrentArmReach = FMath::FInterpTo(CurrentArmReach, DesiredArmReach, DeltaTime, 9.f);
		CurrentArmSwipe = FMath::FInterpTo(CurrentArmSwipe, DesiredArmSwipe, DeltaTime, 9.f);
		CurrentTailPitchBias = FMath::FInterpTo(CurrentTailPitchBias, DesiredTailPitchBias, DeltaTime, 5.f);

		// True vertical pelvis bounce synced to foot strikes: -sin(2 * GaitCycle + 0.5) dips on plant, rises on push-off
		const float BounceAmp = bChasing ? 6.5f : 3.4f;
		const float PelvisBounceZ = bMoving
			? (-FMath::Sin(2.f * GaitCycleTime + 0.5f) * BounceAmp)
			: (FMath::Sin(IdleBreathTime) * 0.9f);
		// Lateral hip shift over the planted leg (+Y Right during Right stance Sin > 0, -Y Left during Left stance Sin < 0)
		const float LateralShiftY = bMoving
			? (FMath::Sin(GaitCycleTime) * (bChasing ? 4.8f : 2.8f))
			: 0.f;
		const float RamKickX = (DoorRamPulseTimer > 0.f) ? FMath::Sin(DoorRamPulseTimer * 25.f) * 14.f : 0.f;

		IndoraptorPivot->SetRelativeLocation(FVector(
			RamKickX + CurrentLungeOffset,
			LateralShiftY,
			-CapsuleHalfHeight + PelvisBounceZ + CurrentCrouchOffset));
		IndoraptorPivot->SetRelativeRotation(FRotator(CurrentBodyPitch, CurrentBodyYaw, CurrentBodyRoll));

		FPSRaptorBonePoseParams Pose;
		Pose.GaitPhaseRad = GaitCycleTime;
		Pose.StrideWeight = CurrentStrideWeight;
		Pose.TurnBankDeg = TurnBankDeg;
		Pose.TailAmpDeg = TailAmpDeg;
		Pose.TailWavePhaseRad = TailWaveTime;
		Pose.TailPitchBiasDeg = CurrentTailPitchBias;
		Pose.SpinePitchDeg = CurrentSpinePitch;
		Pose.SpineYawDeg = CurrentSpineYaw;
		Pose.NeckPitchDeg = CurrentHeadPitch;
		Pose.NeckYawDeg = CurrentHeadYaw;
		Pose.HeadRollDeg = CurrentHeadRoll;
		Pose.JawOpenDeg = CurrentJawOpen;
		Pose.ArmReachDeg = CurrentArmReach;
		Pose.ArmSwipeIntensity = CurrentArmSwipe;
		Pose.ArmFidgetPhase = IdleBreathTime;
		Pose.PounceAlpha = CurrentPounceAlpha;

		ApplySkeletalBonePose(Pose);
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

bool APSRaptorCharacter::TriggerPounceLunge(const FVector& TargetLocation)
{
	if (bCaptureTriggered || IsFlinching() || bIsChaseTelegraphing)
	{
		return false;
	}

	UCharacterMovementComponent* MoveComp = GetCharacterMovement();
	if (!MoveComp || MoveComp->IsFalling())
	{
		return false;
	}

	const UWorld* World = GetWorld();
	const float Now = World ? World->GetTimeSeconds() : 0.f;
	if (Now - LastPounceTime < PounceCooldown)
	{
		return false;
	}

	FVector Dir = (TargetLocation - GetActorLocation()).GetSafeNormal2D();
	if (Dir.IsNearlyZero())
	{
		Dir = GetActorForwardVector().GetSafeNormal2D();
	}

	SetActorRotation(FRotator(0.f, Dir.Rotation().Yaw, 0.f));
	LaunchCharacter(Dir * 680.f + FVector(0.f, 0.f, 340.f), true, true);

	LastPounceTime = Now;
	bIsPouncing = true;
	PounceAirTime = 0.f;

	const TCHAR* RoarPath = FMath::RandBool() ? PSAudioPaths::SFX_Raptor_ChaseRoar_A : PSAudioPaths::SFX_Raptor_ChaseRoar_B;
	UPSAudioHelper::PlaySpatialSound(this, RoarPath, GetHeadAudioLocation(), 1.1f, FMath::FRandRange(0.96f, 1.06f));

	UE_LOG(LogTemp, Log, TEXT("[Raptor] *POUNCE LUNGE* toward %s"), *TargetLocation.ToCompactString());
	return true;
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
			UPSAudioHelper::PlaySpatialSound(this, PSAudioPaths::SFX_Raptor_CuriousClick, GetHeadAudioLocation(), 1.0f, FMath::FRandRange(0.95f, 1.06f));
		}
		UE_LOG(LogTemp, Log, TEXT("[Raptor] *CURIOUS CLICK* -> SuspiciousLockOn (tilt=%.1f deg)"), TargetHeadRoll);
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
				const TCHAR* RoarPath = FMath::RandBool() ? PSAudioPaths::SFX_Raptor_ChaseRoar_A : PSAudioPaths::SFX_Raptor_ChaseRoar_B;
				UPSAudioHelper::PlaySpatialSound(this, RoarPath, GetHeadAudioLocation(), 1.15f, FMath::FRandRange(0.95f, 1.05f));
			}
		}
		UE_LOG(LogTemp, Log, TEXT("[Raptor] *CHASE ROAR* -> Chase!"));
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
