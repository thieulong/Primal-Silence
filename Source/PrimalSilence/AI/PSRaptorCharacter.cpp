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

	GetCapsuleComponent()->InitCapsuleSize(56.f, 134.f);

	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;

	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
	{
		ActivePatrolSpeed = PatrolSpeed;
		MoveComp->bOrientRotationToMovement = true;
		MoveComp->RotationRate = FRotator(0.f, 420.f, 0.f);
		MoveComp->MaxWalkSpeed = ActivePatrolSpeed;
		MoveComp->MaxAcceleration = 1980.f;
		MoveComp->BrakingDecelerationWalking = 1400.f;
		MoveComp->bUseControllerDesiredRotation = false;
		MoveComp->DefaultLandMovementMode = MOVE_Walking;
		MoveComp->MaxStepHeight = 45.f;
		MoveComp->SetWalkableFloorAngle(48.f);
		MoveComp->GravityScale = 1.5f;
	}

	BuildProxyGeometry();
	SetupIndoraptorMesh();
}

void APSRaptorCharacter::SetupIndoraptorMesh()
{
	// Pivot grounded at the bottom of the capsule (-122cm) in standard Actor space (+X Forward, +Y Right, +Z Up).
	const float CapsuleHalfHeight = GetCapsuleComponent() ? GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight() : 122.f;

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

	LeftPredatorEyeLens = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("LeftPredatorEyeLens"));
	LeftPredatorEyeLens->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	LeftPredatorEyeLens->SetGenerateOverlapEvents(false);
	LeftPredatorEyeLens->SetCastShadow(false);

	RightPredatorEyeLens = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RightPredatorEyeLens"));
	RightPredatorEyeLens->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	RightPredatorEyeLens->SetGenerateOverlapEvents(false);
	RightPredatorEyeLens->SetCastShadow(false);

	// Mouth-light bug fix: permanently disable EyeGlowLight so no point light illuminates the inside of the mouth/teeth.
	// Only the subtle emissive amber eye lenses attached to def_eye_joint_L_079 / def_eye_joint_R_086 should glow.
	if (EyeGlowLight)
	{
		EyeGlowLight->SetIntensity(0.f);
		EyeGlowLight->SetVisibility(false, false);
		EyeGlowLight->SetHiddenInGame(true);
		EyeGlowLight->SetActive(false);
	}

	static ConstructorHelpers::FObjectFinder<USkeletalMesh> BodyMeshFinder(
		TEXT("/Game/Characters/Raptor/JWE2/jwe2__indoraptor__1_/SkeletalMeshes/jwe2__indoraptor__1_.jwe2__indoraptor__1_"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> EyeSphereFinder(
		TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> EyeGlowMatFinder(
		TEXT("/Game/Characters/Raptor/JWE2/M_Indoraptor_JWE2_EyeGlow.M_Indoraptor_JWE2_EyeGlow"));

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

		// Imported JWE2 GLB SkeletalMesh local axes: +Z = snout forward, -Y = up (native height 329.69 cm), +X = left, -X = right.
		// FRotator(0, -90, 90) maps local +Z -> Actor +X, local -Y -> Actor +Z, local +X -> Actor -Y (det = +1).
		// Map Actor-space IndoraptorMeshScale3D (X=length 0.95, Y=width 0.98, Z=height 0.95 -> ~3.13m tall) into mesh-local (X=width, Y=height, Z=length).
		IndoraptorPoseableMesh->SetSkinnedAssetAndUpdate(BodyMeshFinder.Object, true);
		IndoraptorPoseableMesh->SetRelativeLocation(FVector::ZeroVector);
		IndoraptorPoseableMesh->SetRelativeRotation(FRotator(0.f, -90.f, 90.f));
		IndoraptorPoseableMesh->SetRelativeScale3D(FVector(IndoraptorMeshScale3D.Y, IndoraptorMeshScale3D.Z, IndoraptorMeshScale3D.X));
		IndoraptorPoseableMesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;

		// Single-mesh JWE2 rig does not use legacy Object_180 companion eye mesh
		IndoraptorEyesMesh->SetupAttachment(IndoraptorPoseableMesh);
		IndoraptorEyesMesh->SetVisibility(false, false);
		IndoraptorEyesMesh->SetHiddenInGame(true);

		// Hide legacy sphere eye lenses — M_Indoraptor_JWE2_PBR_V2 drives the sculpted JWE2 eye UVs directly with a
		// razor-sharp dark vertical slit pupil and piercing golden-yellow emissive iris!
		LeftPredatorEyeLens->SetupAttachment(IndoraptorPoseableMesh, TEXT("def_eye_joint_L_079"));
		LeftPredatorEyeLens->SetVisibility(false, false);
		LeftPredatorEyeLens->SetHiddenInGame(true);

		RightPredatorEyeLens->SetupAttachment(IndoraptorPoseableMesh, TEXT("def_eye_joint_R_086"));
		RightPredatorEyeLens->SetVisibility(false, false);
		RightPredatorEyeLens->SetHiddenInGame(true);

		HideProxyGeometry();
	}
	else
	{
		IndoraptorPoseableMesh->SetVisibility(false, false);
		IndoraptorPoseableMesh->SetHiddenInGame(true);
		IndoraptorEyesMesh->SetupAttachment(IndoraptorPivot);
		IndoraptorEyesMesh->SetVisibility(false, false);
		IndoraptorEyesMesh->SetHiddenInGame(true);
		LeftPredatorEyeLens->SetupAttachment(IndoraptorPivot);
		LeftPredatorEyeLens->SetVisibility(false, false);
		LeftPredatorEyeLens->SetHiddenInGame(true);
		RightPredatorEyeLens->SetupAttachment(IndoraptorPivot);
		RightPredatorEyeLens->SetVisibility(false, false);
		RightPredatorEyeLens->SetHiddenInGame(true);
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
	AmbientVocalTimer = FMath::FRandRange(10.0f, 16.0f);
	ChaseVocalTimer = FMath::FRandRange(4.5f, 7.5f);
	ArmOrganicTime = FMath::FRandRange(0.f, 10.f);
	PatrolLookTimer = FMath::FRandRange(1.2f, 2.8f);
	PatrolPostureMode = bPreferQuadruped ? 1 : 2;
	PatrolPostureTimer = bPreferQuadruped ? FMath::FRandRange(7.5f, 11.5f) : FMath::FRandRange(2.5f, 4.0f);
	bIsCrouchStalking = bPreferQuadruped;
	CurrentCrouchStalkAlpha = bPreferQuadruped ? 1.f : 0.f;
	SuspiciousTiltSign = FMath::RandBool() ? 1.f : -1.f;
	ActivePatrolSpeed = PatrolSpeed;
	CuriousTiltSwitchTimer = FMath::FRandRange(2.2f, 3.2f);
	SearchStandScanTimer = FMath::FRandRange(3.0f, 5.5f);
	OrganicJawClickTimer = FMath::FRandRange(9.0f, 16.0f);

	if (EyeGlowLight)
	{
		EyeGlowLight->SetIntensity(0.f);
		EyeGlowLight->SetVisibility(false, false);
		EyeGlowLight->SetHiddenInGame(true);
		EyeGlowLight->SetActive(false);
	}

	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
	{
		MoveComp->SetMovementMode(MOVE_Walking);
	}

	// Ground-snap capsule cleanly onto ECC_WorldStatic floor on BeginPlay so the raptor NEVER spawns floating
	if (UWorld* World = GetWorld())
	{
		const float CapsuleHalfHeight = GetCapsuleComponent() ? GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 122.f;
		const FVector Loc = GetActorLocation();
		FCollisionQueryParams GroundParams(SCENE_QUERY_STAT(RaptorBeginPlayGroundSnap), false, this);
		FCollisionObjectQueryParams StaticObjParams;
		StaticObjParams.AddObjectTypesToQuery(ECC_WorldStatic);
		TArray<FHitResult> GroundHits;
		if (World->LineTraceMultiByObjectType(
			GroundHits,
			FVector(Loc.X, Loc.Y, Loc.Z + 40.f),
			FVector(Loc.X, Loc.Y, Loc.Z - CapsuleHalfHeight - 250.f),
			StaticObjParams,
			GroundParams))
		{
			bool bFoundFloor = false;
			float BestFloorZ = -TNumericLimits<float>::Max();
			for (const FHitResult& Hit : GroundHits)
			{
				if (Hit.GetActor() && Hit.GetActor()->IsA<APawn>())
				{
					continue;
				}
				if (Hit.ImpactNormal.Z >= 0.65f && Hit.ImpactPoint.Z <= Loc.Z + 10.f)
				{
					if (!bFoundFloor || Hit.ImpactPoint.Z > BestFloorZ)
					{
						BestFloorZ = Hit.ImpactPoint.Z;
						bFoundFloor = true;
					}
				}
			}
			if (bFoundFloor)
			{
				const float TargetZ = BestFloorZ + CapsuleHalfHeight;
				if (FMath::Abs(Loc.Z - TargetZ) > 3.f)
				{
					SetActorLocation(FVector(Loc.X, Loc.Y, TargetZ), false, nullptr, ETeleportType::TeleportPhysics);
					PrevActorLocation = GetActorLocation();
				}
			}
		}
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
			EnsurePredatorEyeLensMaterial(28.0f);
		}
		EnsureSkeletonCache();
		ResetFootTargets(ComputeGroundZ());
	}
	else
	{
		ApplyDynamicProxyMaterials();
	}
}

void APSRaptorCharacter::EnsurePredatorEyeLensMaterial(float EmissiveStrength)
{
	if (!IndoraptorPoseableMesh)
	{
		return;
	}
	if (!PredatorEyeLensMat)
	{
		UMaterialInterface* BaseBodyMat = IndoraptorPoseableMesh->GetMaterial(0);
		if (!BaseBodyMat)
		{
			BaseBodyMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Characters/Raptor/JWE2/M_Indoraptor_JWE2_PBR_V2.M_Indoraptor_JWE2_PBR_V2"));
		}
		if (BaseBodyMat)
		{
			PredatorEyeLensMat = UMaterialInstanceDynamic::Create(BaseBodyMat, this);
		}
	}
	if (PredatorEyeLensMat)
	{
		PredatorEyeLensMat->SetVectorParameterValue(TEXT("EyeGlowColor"), FLinearColor(1.0f, 0.78f, 0.04f, 1.f));
		PredatorEyeLensMat->SetScalarParameterValue(TEXT("EyeEmissiveStrength"), EmissiveStrength);
		IndoraptorPoseableMesh->SetMaterial(0, PredatorEyeLensMat);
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

	if (!bCaptureTriggered)
	{
		if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
		{
			if (MoveComp->MovementMode == MOVE_Flying || MoveComp->MovementMode == MOVE_None)
			{
				MoveComp->SetMovementMode(MOVE_Walking);
			}
		}
	}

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

	if (VocalMouthTimer > 0.f)
	{
		VocalMouthTimer = FMath::Max(0.f, VocalMouthTimer - DeltaTime);
	}

	if (JawRoarBurstTimer > 0.f)
	{
		JawRoarBurstTimer = FMath::Max(0.f, JawRoarBurstTimer - DeltaTime);
	}

	if (DisappointedShakeTimer > 0.f)
	{
		DisappointedShakeTimer = FMath::Max(0.f, DisappointedShakeTimer - DeltaTime);
	}

	if (RoarPoseTimer > 0.f)
	{
		RoarPoseTimer = FMath::Max(0.f, RoarPoseTimer - DeltaTime);
	}

	if (GlassSlamTimer > 0.f)
	{
		GlassSlamTimer = FMath::Max(0.f, GlassSlamTimer - DeltaTime);
		const float SlamElapsed = GlassSlamDuration - GlassSlamTimer;
		// Auto-fire impact in Showcase mode (or if AI controller didn't trigger it early on contact)
		if (!bGlassSlamImpactPlayed && SlamElapsed >= 0.80f)
		{
			TriggerGlassSlamImpact();
		}
		if (bGlassSlamShakeQueued && SlamElapsed >= 0.95f)
		{
			bGlassSlamShakeQueued = false;
			TriggerDisappointedHeadShake();
		}
		if (GlassSlamTimer <= 0.f)
		{
			bGlassSlamImpactPlayed = false;
			bGlassSlamShakeQueued = false;
		}
	}

	if (bCaptureTriggered)
	{
		CaptureElapsed += DeltaTime;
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
	PatrolPostureTimer = bEnableQuadruped ? FMath::FRandRange(7.5f, 12.0f) : FMath::FRandRange(3.6f, 4.5f);
}

void APSRaptorCharacter::PlaySpotVocal(float Distance)
{
	// Mid-Chase continuous vocals stay suppressed; Chase entry fires its own engagement cue in OnAIStateChanged
	if (!bShowcaseMode && GetCurrentState() == EPSRaptorState::Chase)
	{
		return;
	}
	UPSAudioHelper::PlayRaptorSpotVocal(this, GetHeadAudioLocation(), Distance, 1.85f);
	TriggerVocalMouthOpen(28.f, 0.95f);
}

void APSRaptorCharacter::PlayChaseStartScreech()
{
	const float Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
	if (!bShowcaseMode && (Now - LastChaseShriekTime) < ChaseShriekCooldown)
	{
		return;
	}
	LastChaseShriekTime = Now;
	UPSAudioHelper::PlayRaptorScreech(this, GetHeadAudioLocation(), 1.95f);
	TriggerVocalMouthOpen(44.f, 1.35f);
}

void APSRaptorCharacter::TriggerSneakAmbushHiss()
{
	UPSAudioHelper::PlayRaptorAttackHiss(this, GetHeadAudioLocation(), 1.85f);
	TriggerVocalMouthOpen(48.f, 1.45f);
}

void APSRaptorCharacter::TriggerDisappointedHeadShake()
{
	DisappointedShakeDuration = 0.80f;
	DisappointedShakeTimer = DisappointedShakeDuration;
}

void APSRaptorCharacter::TriggerGlassDoorSlam()
{
	GlassSlamDuration = 1.80f;
	GlassSlamTimer = GlassSlamDuration;
	bGlassSlamImpactPlayed = false;
	bGlassSlamShakeQueued = true;
	DisappointedShakeTimer = 0.f;
}

void APSRaptorCharacter::TriggerGlassSlamImpact()
{
	if (bGlassSlamImpactPlayed)
	{
		return;
	}
	bGlassSlamImpactPlayed = true;
	DoorRamPulseTimer = 0.28f;

	if (DoorRamSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, DoorRamSound, GetActorLocation(), FRotator::ZeroRotator, 1.85f, 1.0f, 0.0f, UPSAudioHelper::GetRaptorSpatialAttenuation());
	}
	else
	{
		UPSAudioHelper::PlayRaptorSpatialSound(this, PSAudioPaths::SFX_Raptor_DoorRam, GetActorLocation(), 1.85f, FMath::FRandRange(0.88f, 1.02f));
	}

	if (UWorld* World = GetWorld())
	{
		if (APSPlayerCharacter* PlayerChar = Cast<APSPlayerCharacter>(UGameplayStatics::GetPlayerPawn(World, 0)))
		{
			const float DistToPlayer = FVector::Dist(GetActorLocation(), PlayerChar->GetActorLocation());
			if (DistToPlayer <= GlassSlamShakeRadius)
			{
				const float DistAlpha = FMath::Clamp(1.f - (DistToPlayer / GlassSlamShakeRadius), 0.f, 1.f);
				const float ShakeIntensity = 1.35f * FMath::Pow(DistAlpha, 1.15f);
				if (ShakeIntensity > 0.04f)
				{
					PlayerChar->TriggerCameraShake(ShakeIntensity, 0.40f);
				}
			}
		}
	}

	UE_LOG(LogTemp, Log, TEXT("[Raptor] *CHARGE-SLAM IMPACT* on glass/obstacle!"));
}

void APSRaptorCharacter::TriggerAmbientRoar()
{
	RoarPoseDuration = 1.85f;
	RoarPoseTimer = RoarPoseDuration;
	// Strictly gate Raptor_Call to 2-legged bipedal stance only (never fire Raptor_Call while on 4 legs during Patrol!)
	if (!bShowcaseMode && GetCurrentState() == EPSRaptorState::Patrol && IsQuadrupedStance())
	{
		UPSAudioHelper::PlayRaptorSpatialSound(this, PSAudioPaths::Raptor_Scream, GetHeadAudioLocation(), 1.85f, FMath::FRandRange(0.96f, 1.04f));
		TriggerVocalMouthOpen(50.f, 1.85f);
	}
	else
	{
		UPSAudioHelper::PlayRaptorRoarRandom(this, GetHeadAudioLocation(), 1.85f);
		TriggerVocalMouthOpen(48.f, 1.85f);
	}
}

void APSRaptorCharacter::TriggerVocalMouthOpen(float TargetDeg, float DurationSec)
{
	VocalMouthTargetDeg = FMath::Clamp(TargetDeg, 8.f, 56.f);
	VocalMouthDuration = FMath::Max(0.35f, DurationSec);
	VocalMouthTimer = VocalMouthDuration;
}

void APSRaptorCharacter::SetCurrentPatrolSpeed(float NewSpeed)
{
	ActivePatrolSpeed = FMath::Clamp(NewSpeed, 80.f, 528.f);
	if (GetCurrentState() == EPSRaptorState::Patrol && !bIsChaseTelegraphing)
	{
		if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
		{
			MoveComp->MaxWalkSpeed = ActivePatrolSpeed;
		}
	}
}

void APSRaptorCharacter::SetBentDownCamp(bool bEnable, FVector LookTarget, bool bSilent)
{
	const bool bWasCamping = bIsBentDownCamping;
	bIsBentDownCamping = bEnable;
	BentDownLookTarget = LookTarget;
	if (bEnable)
	{
		SetQuadrupedStance(true);
		VocalJawPulseTimer = 0.f;
		JawRoarBurstTimer = 0.f;

		// Engagement Spot vocal when dropping into non-silent Bend-Down Lock-On
		if (!bWasCamping && !bShowcaseMode && !bSilent)
		{
			float DistToPlayer = 900.f;
			if (const UWorld* World = GetWorld())
			{
				if (const APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(World, 0))
				{
					DistToPlayer = FVector::Dist(GetActorLocation(), PlayerPawn->GetActorLocation());
				}
			}
			UPSAudioHelper::PlayRaptorSpotVocal(this, GetHeadAudioLocation(), DistToPlayer, 1.85f);
		}
	}
}

FVector APSRaptorCharacter::GetAnimatedHeadForwardVector() const
{
	return GetActorForwardVector().RotateAngleAxis(CurrentHeadYaw, FVector::UpVector).GetSafeNormal();
}

float APSRaptorCharacter::EvaluateRoarEnvelope(float ElapsedSeconds)
{
	if (ElapsedSeconds <= 0.f || ElapsedSeconds >= 1.85f)
	{
		return 0.f;
	}
	if (ElapsedSeconds < 0.25f)
	{
		return FMath::SmoothStep(0.f, 0.25f, ElapsedSeconds);
	}
	if (ElapsedSeconds <= 1.25f)
	{
		return 1.f;
	}
	return 1.f - FMath::SmoothStep(1.25f, 1.85f, ElapsedSeconds);
}

void APSRaptorCharacter::SetShowcaseMode(bool bEnabled, bool bWalkInPlace)
{
	bShowcaseMode = bEnabled;
	bShowcaseWalkInPlace = bWalkInPlace;
	if (bShowcaseMode)
	{
		bCaptureTriggered = false;
		CaptureElapsed = 0.f;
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
	RoarPoseTimer = 0.f;
	GlassSlamTimer = 0.f;
	bGlassSlamImpactPlayed = false;
	bGlassSlamShakeQueued = false;
	JawRoarBurstTimer = 0.f;
	ChaseSnapBiteElapsed = -1.f;
	ChaseSnapBiteCooldown = 1.35f;

	switch (ActionIndex)
	{
	case 1: // Quadruped Patrol
		bPreferQuadruped = true;
		SetQuadrupedStance(true);
		UPSAudioHelper::PlayRandomRaptorPatrolVocal(this, GetHeadAudioLocation(), 1.55f);
		VocalJawPulseTimer = 0.75f;
		break;

	case 2: // Biped Patrol
		bPreferQuadruped = false;
		SetQuadrupedStance(false);
		UPSAudioHelper::PlayRandomRaptorPatrolVocal(this, GetHeadAudioLocation(), 1.55f);
		VocalJawPulseTimer = 0.75f;
		break;

	case 3: // Biped Chase Run
		SetQuadrupedStance(false);
		ChaseSnapBiteElapsed = -1.f;
		ChaseSnapBiteCooldown = 0.90f;
		TriggerVocalMouthOpen(44.f, 1.35f);
		UPSAudioHelper::PlayRaptorScreech(this, GetHeadAudioLocation(), 1.95f);
		break;

	case 4: // Attack Top-Down Bite Lunge
		SetQuadrupedStance(false);
		TriggerVocalMouthOpen(48.f, 1.35f);
		UPSAudioHelper::PlayRaptorAttackHiss(this, GetHeadAudioLocation(), 1.85f);
		break;

	case 5: // Search Scan + Growl
		SetQuadrupedStance(true);
		UPSAudioHelper::PlayRandomRaptorSearchVocal(this, GetHeadAudioLocation(), 1.55f);
		TriggerVocalMouthOpen(22.f, 0.90f);
		break;

	case 6: // SneakAttack Stalk + Jumpscare
		SetQuadrupedStance(true);
		break;

	case 7: // Roar Scream / Call (50/50 random, 1.85s envelope with smooth return to neutral)
		SetQuadrupedStance(false);
		RoarPoseDuration = 1.85f;
		RoarPoseTimer = RoarPoseDuration;
		TriggerVocalMouthOpen(50.f, 1.85f);
		UPSAudioHelper::PlayRaptorRoarRandom(this, GetHeadAudioLocation(), 1.85f);
		break;

	case 8: // Curious Head-Tilt + Alert Upward Tail
		SetQuadrupedStance(true);
		SuspiciousTiltSign = (FMath::RandBool()) ? 1.f : -1.f;
		TargetHeadRoll = SuspiciousTiltSign * 31.f;
		CuriousTiltSwitchTimer = FMath::FRandRange(2.2f, 3.0f);
		PlaySpotVocal(800.f);
		break;

	case 9: // Bend Down Ambush Lock-On (closed jaw, eyes locked on player)
		SetQuadrupedStance(true);
		VocalJawPulseTimer = 0.f;
		JawRoarBurstTimer = 0.f;
		break;

	case 0: // Stand Up Tall Bipedal Scan
		SetQuadrupedStance(false);
		UPSAudioHelper::PlayRandomRaptorPatrolVocal(this, GetHeadAudioLocation(), 1.55f);
		break;

	case 10: // Disappointed Head Shake (fast 2-shake over ~0.8s)
		TriggerDisappointedHeadShake();
		UPSAudioHelper::PlayRandomRaptorSearchVocal(this, GetHeadAudioLocation(), 1.55f);
		break;

	case 11: // Glass-Door Slam + Immediate Disappointed Head Shake
		SetQuadrupedStance(false);
		TriggerGlassDoorSlam();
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
		const FName ThighPivotName,
		const FName KneeName,
		const FName KneePivotName,
		const FName HorselinkName,
		const FName AnkleName,
		const FName ToeAName,
		const FName ToeBName,
		const FName ToeCName)
	{
		Chain.Thigh = IndoraptorPoseableMesh->GetBoneIndex(ThighName);
		Chain.ThighPivot = IndoraptorPoseableMesh->GetBoneIndex(ThighPivotName);
		Chain.Knee = IndoraptorPoseableMesh->GetBoneIndex(KneeName);
		Chain.KneePivot = IndoraptorPoseableMesh->GetBoneIndex(KneePivotName);
		Chain.Horselink = IndoraptorPoseableMesh->GetBoneIndex(HorselinkName);
		Chain.Ankle = IndoraptorPoseableMesh->GetBoneIndex(AnkleName);
		Chain.ToeTips[0] = IndoraptorPoseableMesh->GetBoneIndex(ToeAName);
		Chain.ToeTips[1] = IndoraptorPoseableMesh->GetBoneIndex(ToeBName);
		Chain.ToeTips[2] = IndoraptorPoseableMesh->GetBoneIndex(ToeCName);
		if (Chain.ThighPivot < 0) Chain.ThighPivot = Chain.Thigh;
		if (Chain.KneePivot < 0) Chain.KneePivot = Chain.Knee;
		Chain.bValid = (Chain.Thigh >= 0 && Chain.Knee >= 0 && Chain.Horselink >= 0 && Chain.Ankle >= 0);
		if (Chain.bValid)
		{
			const FVector ThighLoc = CachedRefPoseCS[Chain.ThighPivot].GetLocation();
			const FVector KneeLoc = CachedRefPoseCS[Chain.KneePivot].GetLocation();
			const FVector AnkleLoc = CachedRefPoseCS[Chain.Ankle].GetLocation();
			Chain.UpperLenCS = FVector::Dist(KneeLoc, ThighLoc);
			Chain.LowerLenCS = FVector::Dist(AnkleLoc, KneeLoc);
			// In JWE2 CS, -Y is up; rest-pose ground is at Y = 0
			Chain.RefAnkleHeightCS = FMath::Max(6.f, -AnkleLoc.Y);
		}
	};

	InitLegChain(
		RightLegChain,
		TEXT("def_legUpr_joint_R_037"),
		TEXT("def_legUprHalfTwist_joint_R_057"),
		TEXT("def_legLwr_joint_R_038"),
		TEXT("def_legLwrHalfTwist_joint_R_053"),
		TEXT("def_horselink_joint_R_039"),
		TEXT("def_foot_joint_R_040"),
		TEXT("def_toeIndex3_joint_R_043"),
		TEXT("def_toeMid4_joint_R_047"),
		TEXT("def_toePinky4_joint_R_051"));

	InitLegChain(
		LeftLegChain,
		TEXT("def_legUpr_joint_L_012"),
		TEXT("def_legUprHalfTwist_joint_L_032"),
		TEXT("def_legLwr_joint_L_013"),
		TEXT("def_legLwrHalfTwist_joint_L_028"),
		TEXT("def_horselink_joint_L_014"),
		TEXT("def_foot_joint_L_015"),
		TEXT("def_toeIndex3_joint_L_018"),
		TEXT("def_toeMid4_joint_L_022"),
		TEXT("def_toePinky4_joint_L_026"));

	auto InitArmChain = [&](
		FPSRaptorArmChainIndices& Chain,
		const FName Sh2, const FName ShPivot, const FName Elb, const FName ElbPivot, const FName Wr,
		const FName P1, const FName P2, const FName P3, const FName P4,
		const FName Fa1, const FName FaEnd,
		const FName Fb1, const FName Fb2, const FName FbEnd,
		const FName Fc1, const FName Fc2, const FName FcEnd,
		const FName Fd1, const FName Fd2, const FName FdEnd)
	{
		Chain.Shoulder2 = IndoraptorPoseableMesh->GetBoneIndex(Sh2);
		Chain.ShoulderPivot = IndoraptorPoseableMesh->GetBoneIndex(ShPivot);
		Chain.Elbow = IndoraptorPoseableMesh->GetBoneIndex(Elb);
		Chain.ElbowPivot = IndoraptorPoseableMesh->GetBoneIndex(ElbPivot);
		Chain.Wrist = IndoraptorPoseableMesh->GetBoneIndex(Wr);
		if (Chain.ShoulderPivot < 0) Chain.ShoulderPivot = Chain.Shoulder2;
		if (Chain.ElbowPivot < 0) Chain.ElbowPivot = Chain.Elbow;
		Chain.Palms[0] = IndoraptorPoseableMesh->GetBoneIndex(P1);
		Chain.Palms[1] = IndoraptorPoseableMesh->GetBoneIndex(P2);
		Chain.Palms[2] = IndoraptorPoseableMesh->GetBoneIndex(P3);
		Chain.Palms[3] = IndoraptorPoseableMesh->GetBoneIndex(P4);
		Chain.Finger1[0] = IndoraptorPoseableMesh->GetBoneIndex(Fa1);
		Chain.Finger1[1] = IndoraptorPoseableMesh->GetBoneIndex(Fb1);
		Chain.Finger1[2] = IndoraptorPoseableMesh->GetBoneIndex(Fc1);
		Chain.Finger1[3] = IndoraptorPoseableMesh->GetBoneIndex(Fd1);
		Chain.Finger2[0] = INDEX_NONE;
		Chain.Finger2[1] = IndoraptorPoseableMesh->GetBoneIndex(Fb2);
		Chain.Finger2[2] = IndoraptorPoseableMesh->GetBoneIndex(Fc2);
		Chain.Finger2[3] = IndoraptorPoseableMesh->GetBoneIndex(Fd2);
		Chain.Finger3[0] = INDEX_NONE;
		Chain.Finger3[1] = INDEX_NONE;
		Chain.Finger3[2] = INDEX_NONE;
		Chain.Finger3[3] = INDEX_NONE;
		Chain.FingerEnds[0] = IndoraptorPoseableMesh->GetBoneIndex(FaEnd);
		Chain.FingerEnds[1] = IndoraptorPoseableMesh->GetBoneIndex(FbEnd);
		Chain.FingerEnds[2] = IndoraptorPoseableMesh->GetBoneIndex(FcEnd);
		Chain.FingerEnds[3] = IndoraptorPoseableMesh->GetBoneIndex(FdEnd);
		Chain.bValid = (Chain.Shoulder2 >= 0 && Chain.Elbow >= 0 && Chain.Wrist >= 0);
		if (Chain.bValid)
		{
			const FVector ShLoc = CachedRefPoseCS[Chain.ShoulderPivot].GetLocation();
			const FVector ElbLoc = CachedRefPoseCS[Chain.ElbowPivot].GetLocation();
			const FVector WrLoc = CachedRefPoseCS[Chain.Wrist].GetLocation();
			Chain.UpperLenCS = FVector::Dist(ElbLoc, ShLoc);
			Chain.LowerLenCS = FVector::Dist(WrLoc, ElbLoc);
		}
	};

	InitArmChain(
		RightArmChain,
		TEXT("def_armUpr_joint_R_0119"), TEXT("def_armUprHalfTwist_joint_R_0141"),
		TEXT("def_armLwr_joint_R_0121"), TEXT("def_armLwrHalfTwist_joint_R_0123"),
		TEXT("def_hand_joint_R_0124"),
		TEXT("def_fingerThumb1_joint_R_0137"), TEXT("def_fingerIndex1_joint_R_0125"), TEXT("def_fingerMid1_joint_R_0129"), TEXT("def_fingerPinky1_joint_R_0133"),
		TEXT("def_fingerThumb2_joint_R_0138"), TEXT("def_fingerThumb4_joint_R_0139"),
		TEXT("def_fingerIndex2_joint_R_0126"), TEXT("def_fingerIndex3_joint_R_0127"), TEXT("def_fingerIndex4_joint_R_0128"),
		TEXT("def_fingerMid2_joint_R_0130"), TEXT("def_fingerMid3_joint_R_0131"), TEXT("def_fingerMid4_joint_R_0132"),
		TEXT("def_fingerPinky2_joint_R_0134"), TEXT("def_fingerPinky3_joint_R_0135"), TEXT("def_fingerPinky4_joint_R_0136"));

	InitArmChain(
		LeftArmChain,
		TEXT("def_armUpr_joint_L_096"), TEXT("def_armUprHalfTwist_joint_L_0116"),
		TEXT("def_armLwr_joint_L_098"), TEXT("def_armLwrHalfTwist_joint_L_0100"),
		TEXT("def_hand_joint_L_0101"),
		TEXT("def_fingerThumb1_joint_L_0112"), TEXT("def_fingerIndex1_joint_L_0102"), TEXT("def_fingerMid1_joint_L_0106"), TEXT("def_fingerPinky1_joint_L_0110"),
		TEXT("def_fingerThumb2_joint_L_0113"), TEXT("def_fingerThumb4_joint_L_0114"),
		TEXT("def_fingerIndex2_joint_L_0103"), TEXT("def_fingerIndex3_joint_L_0104"), TEXT("def_fingerIndex4_joint_L_0105"),
		TEXT("def_fingerMid2_joint_L_0107"), TEXT("def_fingerMid3_joint_L_0108"), TEXT("def_fingerMid4_joint_L_0109"),
		TEXT("def_fingerPinky2_joint_L_00"), TEXT("def_fingerPinky3_joint_L_01"), TEXT("def_fingerPinky4_joint_L_0111"));

	bSkeletonCacheInitialized = true;
}

float APSRaptorCharacter::ComputeGroundZ() const
{
	const float CapsuleHalfHeight = GetCapsuleComponent() ? GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 122.f;
	const FVector ActorLoc = GetActorLocation();
	const float CapsuleBottomZ = ActorLoc.Z - CapsuleHalfHeight;

	// Downward ECC_WorldStatic object-type multi-trace ignoring pawns/decals/non-walkable geometry,
	// capped at CapsuleBottomZ + 18 cm so ComputeGroundZ() NEVER returns a bogus high Z!
	if (const UWorld* World = GetWorld())
	{
		TArray<FHitResult> Hits;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(RaptorGroundZ), false, this);
		FCollisionObjectQueryParams StaticObjParams;
		StaticObjParams.AddObjectTypesToQuery(ECC_WorldStatic);

		const FVector TraceStart(ActorLoc.X, ActorLoc.Y, CapsuleBottomZ + 55.f);
		const FVector TraceEnd(ActorLoc.X, ActorLoc.Y, CapsuleBottomZ - 120.f);
		if (World->LineTraceMultiByObjectType(Hits, TraceStart, TraceEnd, StaticObjParams, Params))
		{
			bool bFoundFloor = false;
			float BestFloorZ = -TNumericLimits<float>::Max();
			for (const FHitResult& Hit : Hits)
			{
				if (Hit.GetActor() && Hit.GetActor()->IsA<APawn>())
				{
					continue;
				}
				if (Hit.ImpactNormal.Z < 0.65f)
				{
					continue;
				}
				if (Hit.ImpactPoint.Z <= CapsuleBottomZ + 18.f)
				{
					if (!bFoundFloor || Hit.ImpactPoint.Z > BestFloorZ)
					{
						BestFloorZ = Hit.ImpactPoint.Z;
						bFoundFloor = true;
					}
				}
			}

			if (bFoundFloor)
			{
				return BestFloorZ;
			}
		}
	}

	return CapsuleBottomZ;
}

float APSRaptorCharacter::ComputeForwardWallPullback() const
{
	if (bCaptureTriggered)
	{
		return 0.f;
	}

	const UWorld* World = GetWorld();
	if (!World)
	{
		return 0.f;
	}

	const FVector ActorLoc = GetActorLocation();
	const FVector Forward = GetActorForwardVector().GetSafeNormal2D();
	if (Forward.IsNearlyZero())
	{
		return 0.f;
	}

	// Multi-height, multi-angle fan scaled cleanly for bulkier JWE2 Indoraptor:
	// Yaw angles 0, +/-18, +/-36, +/-55 deg at head/snout height (Z + 135) and chest height (Z + 70)
	static constexpr float Heights[2] = { 135.f, 70.f };
	static constexpr float YawAngles[7] = { 0.f, -18.f, 18.f, -36.f, 36.f, -55.f, 55.f };
	static constexpr float SweepDistance = 260.f;
	static constexpr float MaxPullbackCm = 175.f;

	FCollisionQueryParams Params(SCENE_QUERY_STAT(RaptorWallClipFan), false, this);
	FCollisionObjectQueryParams StaticObjParams;
	StaticObjParams.AddObjectTypesToQuery(ECC_WorldStatic);
	const FCollisionShape SphereShape = FCollisionShape::MakeSphere(18.f);

	float MinHitDistance = SweepDistance;
	bool bAnyHit = false;

	auto EvaluateHit = [&](const FHitResult& Hit)
	{
		if (Hit.GetActor() && Hit.GetActor()->IsA<APawn>())
		{
			return;
		}
		// Ignore walkable horizontal floors/ramps so floors never trigger wall pullback
		if (Hit.ImpactNormal.Z > 0.65f)
		{
			return;
		}
		bAnyHit = true;
		MinHitDistance = FMath::Min(MinHitDistance, Hit.Distance);
	};

	for (int32 h = 0; h < 2; ++h)
	{
		const FVector Start = ActorLoc + FVector(0.f, 0.f, Heights[h]);
		for (int32 a = 0; a < 7; ++a)
		{
			const FVector RayDir = Forward.RotateAngleAxis(YawAngles[a], FVector::UpVector).GetSafeNormal2D();
			const FVector End = Start + RayDir * SweepDistance;

			FHitResult StaticHit;
			if (World->SweepSingleByObjectType(StaticHit, Start, End, FQuat::Identity, StaticObjParams, SphereShape, Params))
			{
				EvaluateHit(StaticHit);
			}

			FHitResult VisHit;
			if (World->SweepSingleByChannel(VisHit, Start, End, FQuat::Identity, ECC_Visibility, SphereShape, Params))
			{
				EvaluateHit(VisHit);
			}
		}
	}

	float Pullback = 0.f;
	if (bAnyHit)
	{
		const float PenetrationAlpha = FMath::Clamp(1.f - (MinHitDistance / SweepDistance), 0.f, 1.f);
		Pullback = FMath::Clamp(-MaxPullbackCm * PenetrationAlpha, -MaxPullbackCm, 0.f);
	}

	// Live head-bone-to-snout sphere sweep from def_c_head_joint_071 forward (~95 cm) so snout NEVER pokes through walls/doorways
	if (bHasIndoraptorMesh && IndoraptorPoseableMesh && IndoraptorPoseableMesh->GetBoneIndex(TEXT("def_c_head_joint_071")) != INDEX_NONE)
	{
		const FVector HeadWorld = IndoraptorPoseableMesh->GetSocketLocation(TEXT("def_c_head_joint_071"));
		const FVector HeadFwd = GetAnimatedHeadForwardVector();
		if (!HeadWorld.IsNearlyZero() && !HeadFwd.IsNearlyZero())
		{
			static constexpr float SnoutSweepDist = 95.f;
			const FVector SnoutEnd = HeadWorld + HeadFwd * SnoutSweepDist;
			float SnoutMinDist = SnoutSweepDist;
			bool bSnoutHit = false;

			auto EvalSnoutHit = [&](const FHitResult& Hit)
			{
				if (Hit.GetActor() && Hit.GetActor()->IsA<APawn>()) return;
				if (Hit.ImpactNormal.Z > 0.65f) return;
				bSnoutHit = true;
				SnoutMinDist = FMath::Min(SnoutMinDist, Hit.Distance);
			};

			FHitResult SnoutStaticHit;
			if (World->SweepSingleByObjectType(SnoutStaticHit, HeadWorld, SnoutEnd, FQuat::Identity, StaticObjParams, SphereShape, Params))
			{
				EvalSnoutHit(SnoutStaticHit);
			}
			FHitResult SnoutVisHit;
			if (World->SweepSingleByChannel(SnoutVisHit, HeadWorld, SnoutEnd, FQuat::Identity, ECC_Visibility, SphereShape, Params))
			{
				EvalSnoutHit(SnoutVisHit);
			}

			if (bSnoutHit)
			{
				const float SnoutPullback = -FMath::Clamp(SnoutSweepDist - SnoutMinDist + 16.f, 0.f, MaxPullbackCm);
				Pullback = FMath::Min(Pullback, SnoutPullback);
			}
		}
	}

	return Pullback;
}

void APSRaptorCharacter::ComputeLateralWallYawLimits(float& OutMinYawDeg, float& OutMaxYawDeg) const
{
	OutMinYawDeg = -70.f;
	OutMaxYawDeg = 70.f;

	const UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const FVector ActorLoc = GetActorLocation();
	const FVector Right = GetActorRightVector().GetSafeNormal2D();
	if (Right.IsNearlyZero())
	{
		return;
	}

	// Short left/right lateral wall checks (+/-90 deg, 120 cm) at head/snout & chest heights (scaled for 2.38f)
	static constexpr float Heights[2] = { 126.f, 66.f };
	static constexpr float LateralCheckDist = 120.f;

	FCollisionQueryParams Params(SCENE_QUERY_STAT(RaptorLateralWallCheck), false, this);
	FCollisionObjectQueryParams StaticObjParams;
	StaticObjParams.AddObjectTypesToQuery(ECC_WorldStatic);
	const FCollisionShape SphereShape = FCollisionShape::MakeSphere(14.f);

	auto CheckSideMinDist = [&](const FVector& SideDir) -> float
	{
		float MinDist = LateralCheckDist;
		for (int32 h = 0; h < 2; ++h)
		{
			const FVector Start = ActorLoc + FVector(0.f, 0.f, Heights[h]);
			const FVector End = Start + SideDir * LateralCheckDist;

			FHitResult StaticHit;
			if (World->SweepSingleByObjectType(StaticHit, Start, End, FQuat::Identity, StaticObjParams, SphereShape, Params))
			{
				if ((!StaticHit.GetActor() || !StaticHit.GetActor()->IsA<APawn>()) && StaticHit.ImpactNormal.Z <= 0.65f)
				{
					MinDist = FMath::Min(MinDist, StaticHit.Distance);
				}
			}

			FHitResult VisHit;
			if (World->SweepSingleByChannel(VisHit, Start, End, FQuat::Identity, ECC_Visibility, SphereShape, Params))
			{
				if ((!VisHit.GetActor() || !VisHit.GetActor()->IsA<APawn>()) && VisHit.ImpactNormal.Z <= 0.65f)
				{
					MinDist = FMath::Min(MinDist, VisHit.Distance);
				}
			}
		}
		return MinDist;
	};

	// +Yaw turns head RIGHT (+Right); -Yaw turns head LEFT (-Right)
	const float RightWallDist = CheckSideMinDist(Right);
	if (RightWallDist < LateralCheckDist)
	{
		const float ClearAlpha = FMath::Clamp((RightWallDist - 60.f) / (LateralCheckDist - 60.f), 0.f, 1.f);
		OutMaxYawDeg = FMath::Lerp(0.f, 70.f, ClearAlpha);
	}

	const float LeftWallDist = CheckSideMinDist(-Right);
	if (LeftWallDist < LateralCheckDist)
	{
		const float ClearAlpha = FMath::Clamp((LeftWallDist - 60.f) / (LateralCheckDist - 60.f), 0.f, 1.f);
		OutMinYawDeg = -FMath::Lerp(0.f, 70.f, ClearAlpha);
	}
}

void APSRaptorCharacter::ResetFootTargets(float GroundZ)
{
	const FVector ActorLoc = GetActorLocation();
	const FVector Forward2D = GetActorForwardVector().GetSafeNormal2D();
	const FVector Right2D = GetActorRightVector().GetSafeNormal2D();
	const float FootLateralOffset = 30.5f * IndoraptorMeshScale3D.Y;
	const float NeutralForward = -5.6f * IndoraptorMeshScale3D.X;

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
	if (bHasIndoraptorMesh && IndoraptorPoseableMesh && IndoraptorPoseableMesh->GetSkinnedAsset())
	{
		static const FName JawBoneName(TEXT("def_c_jaw_joint_072"));
		static const FName HeadBoneName(TEXT("def_c_head_joint_071"));
		if (IndoraptorPoseableMesh->GetBoneIndex(JawBoneName) != INDEX_NONE)
		{
			const FVector JawWorld = IndoraptorPoseableMesh->GetSocketLocation(JawBoneName);
			if (!JawWorld.IsNearlyZero())
			{
				return JawWorld + GetAnimatedHeadForwardVector() * (22.f * IndoraptorMeshScale);
			}
		}
		if (IndoraptorPoseableMesh->GetBoneIndex(HeadBoneName) != INDEX_NONE)
		{
			const FVector HeadWorld = IndoraptorPoseableMesh->GetSocketLocation(HeadBoneName);
			if (!HeadWorld.IsNearlyZero())
			{
				return HeadWorld;
			}
		}
	}
	if (bHasIndoraptorMesh && IndoraptorPivot)
	{
		return IndoraptorPivot->GetComponentTransform().TransformPosition(
			FVector(210.f * IndoraptorMeshScale3D.X, 0.f, 290.f * IndoraptorMeshScale3D.Z));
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

	const float RealSpeed2D = GetVelocity().Size2D();
	const bool bChasing = bShowcaseMode
		? (ActiveShowcaseAction == 3)
		: (State == EPSRaptorState::Chase);
	const bool bIsRunning = bChasing || (!bShowcaseMode && RealSpeed2D > 360.f);

	// Heavy, clearly audible 3D spatial predator footsteps: 2.8f walk/stalk, 4.0f running/charging
	const float StepVolume = bIsRunning ? 4.0f : 2.8f;

	const float CapsuleHalfHeight = GetCapsuleComponent() ? GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 122.f;
	const FVector FootOffset = GetActorRightVector() * (bIsRightFoot ? 26.f : -26.f) - FVector(0.f, 0.f, CapsuleHalfHeight);
	const FVector FootLoc = GetActorLocation() + FootOffset;
	UPSAudioHelper::PlayRandomRaptorFootstep(this, FootLoc, bIsRunning, StepVolume);

	// Heavy-weight running ground shake (<= 1600 cm from player, synced to running foot-plant cadence)
	// plus subtle close-range walking thump (<= 900 cm)
	if (const UWorld* World = GetWorld())
	{
		if (APSPlayerCharacter* PlayerChar = Cast<APSPlayerCharacter>(UGameplayStatics::GetPlayerPawn(World, 0)))
		{
			const float DistToPlayer = FVector::Dist(GetActorLocation(), PlayerChar->GetActorLocation());
			if (bIsRunning && DistToPlayer <= FootstepShakeRadius)
			{
				const float DistAlpha = FMath::Clamp(DistToPlayer / FootstepShakeRadius, 0.f, 1.f);
				const float ShakeIntensity = FMath::Lerp(0.42f, 0.08f, DistAlpha) * 0.80f;
				PlayerChar->TriggerCameraShake(ShakeIntensity, 0.16f);
			}
			else if (!bIsRunning && DistToPlayer <= 900.f)
			{
				const float DistAlpha = FMath::Clamp(1.f - (DistToPlayer / 900.f), 0.f, 1.f);
				const float ShakeIntensity = 0.14f * FMath::Pow(DistAlpha, 1.25f) * 0.80f;
				if (ShakeIntensity > 0.02f)
				{
					PlayerChar->TriggerCameraShake(ShakeIntensity, 0.14f);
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

	// Silent Chase: suppress ALL chase vocals/growls/shrieks during Chase (heavy footsteps only!)
	if (State == EPSRaptorState::Chase)
	{
		return;
	}

	if (State != EPSRaptorState::Patrol && State != EPSRaptorState::Investigate && State != EPSRaptorState::Search)
	{
		return;
	}

	AmbientVocalTimer -= DeltaTime;
	if (AmbientVocalTimer <= 0.f)
	{
		AmbientVocalTimer = FMath::FRandRange(11.0f, 18.0f);
		if (State == EPSRaptorState::Patrol)
		{
			// Patrol Raptor_Call strictly in 2-legged bipedal stance only; drastically reduce Raptor_Rumble frequency!
			const float Roll = FMath::FRand();
			if (!IsQuadrupedStance() && Roll < 0.45f)
			{
				UPSAudioHelper::PlayRaptorSpatialSound(this, PSAudioPaths::Raptor_Call, GetHeadAudioLocation(), 1.65f, FMath::FRandRange(0.95f, 1.05f));
				TriggerVocalMouthOpen(42.f, 1.35f);
			}
			else if (Roll < 0.85f)
			{
				UPSAudioHelper::PlayRaptorSpatialSound(this, PSAudioPaths::Raptor_Soft_Growl, GetHeadAudioLocation(), 1.45f, FMath::FRandRange(0.95f, 1.05f));
				TriggerVocalMouthOpen(20.f, 0.85f);
			}
			else
			{
				UPSAudioHelper::PlayRaptorSpatialSound(this, PSAudioPaths::Raptor_Rumble, GetHeadAudioLocation(), 1.35f, FMath::FRandRange(0.95f, 1.05f));
				TriggerVocalMouthOpen(16.f, 0.80f);
			}
		}
		else
		{
			UPSAudioHelper::PlayRandomRaptorSearchVocal(this, GetHeadAudioLocation(), 1.50f);
			TriggerVocalMouthOpen(24.f, 0.90f);
		}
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
	if (!bShowcaseMode && bMatchPlaying && !bCaptureTriggered && !IsFlinching() && State != EPSRaptorState::SneakAttack && State != EPSRaptorState::Chase && World)
	{
		if (const APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(World, 0))
		{
			const float DistToPlayer = FVector::Dist(GetActorLocation(), PlayerPawn->GetActorLocation());
			if (DistToPlayer <= 650.f)
			{
				const float ProximityAlpha = FMath::Clamp(1.f - (DistToPlayer / 650.f), 0.f, 1.f);
				TargetVolume = FMath::Lerp(0.22f, 0.50f, ProximityAlpha);
			}
			else if (DistToPlayer <= 800.f && BreathAudioComp && BreathAudioComp->IsPlaying())
			{
				// Hysteresis fade zone (650..800 cm) to prevent abrupt cutoffs
				const float FadeAlpha = FMath::Clamp(1.f - ((DistToPlayer - 650.f) / 150.f), 0.f, 1.f);
				TargetVolume = 0.22f * FadeAlpha;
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
				BreathAudioComp->AttenuationOverrides.bAttenuate = true;
				BreathAudioComp->AttenuationOverrides.bSpatialize = true;
				BreathAudioComp->AttenuationOverrides.DistanceAlgorithm = EAttenuationDistanceModel::Logarithmic;
				BreathAudioComp->AttenuationOverrides.AttenuationShape = EAttenuationShape::Sphere;
				BreathAudioComp->AttenuationOverrides.AttenuationShapeExtents = FVector(350.f, 0.f, 0.f);
				BreathAudioComp->AttenuationOverrides.FalloffDistance = 1350.f;
				BreathAudioComp->AttenuationOverrides.dBAttenuationAtMax = -42.f;
				BreathAudioComp->AttenuationOverrides.bEnableOcclusion = false;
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
	const float RunStableA = FMath::Clamp(FMath::Max(SprintPumpA, Pose.RunStabilityAlpha), 0.f, 1.f);
	const float RunRollDamp = FMath::Lerp(1.0f, 0.25f, RunStableA);   // Damp pelvis/spine roll by 75% during sprint so lean never stacks
	const float RunYawDamp = FMath::Lerp(1.0f, 0.30f, RunStableA);    // Keep pelvis & spine driving straight forward while sprinting
	const float SinGait = FMath::Sin(GaitRad);
	const float CosGait = FMath::Cos(GaitRad);
	const float BreathWave = FMath::Sin(IdleBreathTime);

	// 1. Pelvis weight shift & smooth weighted vertical compression (zero snappy jitter)
	const float SmoothStridePulse = 0.5f - 0.5f * FMath::Cos(2.f * GaitRad);
	const float PelvisPitch = -Pose.SpinePitchDeg * 0.16f - SmoothStridePulse * 1.8f * StrideW;
	const float PelvisYaw = (-CosGait * 5.0f * StrideW * RunYawDamp) + Pose.SpineYawDeg * 0.2f;
	const float PelvisRoll = ((-SinGait * 1.8f * StrideW) - Pose.TurnBankDeg * 0.18f) * RunRollDamp;
	SetBoneDelta(TEXT("def_c_hips_joint_02"), PelvisPitch, PelvisYaw, PelvisRoll);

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

	// 3. Expressive 9-bone tail counterbalance wave (+ cat-like predatory tail wiggle/sway along def_c_tail1..9)
	static const FName TailBones[9] = {
		TEXT("def_c_tail1_joint_03"), TEXT("def_c_tail2_joint_04"), TEXT("def_c_tail3_joint_05"),
		TEXT("def_c_tail4_joint_06"), TEXT("def_c_tail5_joint_07"), TEXT("def_c_tail6_joint_08"),
		TEXT("def_c_tail7_joint_09"), TEXT("def_c_tail8_joint_010"), TEXT("def_c_tail9_joint_011")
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

	// 4. Expressive Spine, Chest, Neck & Head (hunched predatory forward-pitched spine & neck + running stride lean)
	const float SpineCounterYaw = (CosGait * 4.5f * StrideW * RunYawDamp) + Pose.SpineYawDeg;
	const float SpineStepRoll = ((SinGait * 2.4f * StrideW) - Pose.TurnBankDeg * 0.14f) * RunRollDamp;
	SetBoneDelta(TEXT("def_c_spine1_joint_062"), Pose.SpinePitchDeg * 0.25f + BreathWave * 0.7f, SpineCounterYaw * 0.35f, SpineStepRoll);
	SetBoneDelta(TEXT("def_c_spine2_joint_063"), Pose.SpinePitchDeg * 0.25f + BreathWave * 0.8f, SpineCounterYaw * 0.30f, SpineStepRoll);
	SetBoneDelta(TEXT("def_c_spine3_joint_064"), Pose.SpinePitchDeg * 0.25f + BreathWave * 0.6f, SpineCounterYaw * 0.20f, SpineStepRoll * 0.8f);
	SetBoneDelta(TEXT("def_c_chest_joint_065"), Pose.SpinePitchDeg * 0.25f, SpineCounterYaw * 0.15f, SpineStepRoll * 0.5f);

	SetBoneDelta(TEXT("def_c_neck1_joint_067"), Pose.NeckPitchDeg * 0.30f, Pose.NeckYawDeg * 0.18f, Pose.HeadRollDeg * 0.10f);
	SetBoneDelta(TEXT("def_c_neck2_joint_068"), Pose.NeckPitchDeg * 0.26f, Pose.NeckYawDeg * 0.18f, Pose.HeadRollDeg * 0.15f);
	SetBoneDelta(TEXT("def_c_neck3_joint_069"), Pose.NeckPitchDeg * 0.22f, Pose.NeckYawDeg * 0.16f, Pose.HeadRollDeg * 0.20f);
	SetBoneDelta(TEXT("def_c_neck4_joint_070"), Pose.NeckPitchDeg * 0.14f, Pose.NeckYawDeg * 0.16f, Pose.HeadRollDeg * 0.20f);
	SetBoneDelta(TEXT("def_c_head_joint_071"), Pose.NeckPitchDeg * 0.08f + Pose.HeadLevelCompPitchDeg, Pose.NeckYawDeg * 0.32f, Pose.HeadRollDeg * 0.35f);

	// Note: def_c_jaw_joint_072 is intentionally left at Identity during the initial FK pass and rotated in Step 5b
	// around def_c_head_joint_071's post-rotation local pitch axis so upper & lower jaws stay 100% aligned on head tilt/yaw!

	// 5. Finger curvature FK (arm Shoulder2/Elbow/Wrist FK are applied post-FK via pivot-compensated rotation around true joints!)
	auto ApplyHandFingersFK = [&](const FPSRaptorArmChainIndices& Arm, const bool bIsRight)
	{
		if (!Arm.bValid)
		{
			return;
		}
		const float SideSign = bIsRight ? 1.f : -1.f;
		// Natural relaxed anatomical finger curvature (flattens completely onto floor plane during quadruped palm planting)
		static const float NaturalFingerYaw[4] = { 4.f, 1.5f, -1.5f, -4.f };
		const float PalmPitch = FMath::Lerp(-3.f, 4.f, CrouchA);
		const float F1Pitch = FMath::Lerp(-7.f, 0.f, CrouchA);
		const float F2Pitch = FMath::Lerp(-14.f, 0.f, CrouchA);
		const float F3Pitch = FMath::Lerp(-18.f, 0.f, CrouchA);
		for (int32 f = 0; f < 4; ++f)
		{
			const float FingerYaw = SideSign * NaturalFingerYaw[f];
			SetBoneDeltaByIdx(Arm.Palms[f], PalmPitch, FingerYaw * 0.5f, 0.f);
			SetBoneDeltaByIdx(Arm.Finger1[f], F1Pitch, FingerYaw * 0.5f, 0.f);
			SetBoneDeltaByIdx(Arm.Finger2[f], F2Pitch, 0.f, 0.f);
			if (Arm.Finger3[f] >= 0)
			{
				SetBoneDeltaByIdx(Arm.Finger3[f], F3Pitch, 0.f, 0.f);
			}
		}
	};

	ApplyHandFingersFK(RightArmChain, true);
	ApplyHandFingersFK(LeftArmChain, false);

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

	// Pivot-compensated CS rotation: rotates BoneIdx (and its entire subtree) by DeltaCS around an arbitrary
	// component-space PivotCS. Essential for JWE2's 0.01-scaled limb parent bones (def_armUpr/Lwr, def_legUpr/Lwr)
	// whose own origin sits at (0,0,0) while their HalfTwist child sits at the true anatomical joint!
	auto ApplyCSRotationDeltaAroundPivot = [&](const int32 BoneIdx, const FQuat& DeltaCS, const FVector& PivotCS)
	{
		if (BoneIdx < 0 || BoneIdx >= NumBones || DeltaCS.IsIdentity())
		{
			return;
		}
		const FTransform& BoneCS = CurrentCS[BoneIdx];
		const FQuat NewRotCS = (DeltaCS * BoneCS.GetRotation()).GetNormalized();
		const FVector NewPosCS = PivotCS + DeltaCS.RotateVector(BoneCS.GetLocation() - PivotCS);
		const FTransform NewBoneCS(NewRotCS, NewPosCS, BoneCS.GetScale3D());
		const int32 ParentIdx = RefSkeleton.GetParentIndex(BoneIdx);
		if (ParentIdx == INDEX_NONE)
		{
			IndoraptorPoseableMesh->BoneSpaceTransforms[BoneIdx] = NewBoneCS;
		}
		else
		{
			IndoraptorPoseableMesh->BoneSpaceTransforms[BoneIdx] = NewBoneCS.GetRelativeTransform(CurrentCS[ParentIdx]);
		}
		RecomputeSubtree(BoneIdx);
	};

	// 5a. Pivot-compensated Bipedal Arm FK (applies cleanly around true ShoulderPivot / ElbowPivot joints!)
	auto ApplyBipedalArmFK = [&](const FPSRaptorArmChainIndices& Arm, const bool bIsRight)
	{
		if (!Arm.bValid)
		{
			return;
		}
		const float SideSign = bIsRight ? 1.f : -1.f;
		const float ArmStrideOsc = (bIsRight ? -CosGait : CosGait) * FMath::Min(1.f, StrideW);

		const float OrganicWeight = 1.f - SprintPumpA;
		const float OrganicPhase = Pose.ArmOrganicPhase * (bIsRight ? 0.73f : 0.89f) + (bIsRight ? 0.f : 1.9f);
		const float OrganicShPitch = FMath::Sin(OrganicPhase) * 3.2f * OrganicWeight;
		const float OrganicElbPitch = FMath::Cos(OrganicPhase * 0.78f + 0.6f) * 4.0f * OrganicWeight;
		const float OrganicWrPitch = FMath::Sin(OrganicPhase * 1.15f + 1.1f) * 4.2f * OrganicWeight;
		const float OrganicWrRoll = SideSign * FMath::Cos(OrganicPhase * 0.65f) * 3.5f * OrganicWeight;

		auto MakeDeltaCS = [&](float PitchDeg, float YawDeg, float RollDeg) -> FQuat
		{
			FQuat Q = FQuat::Identity;
			if (!FMath::IsNearlyZero(YawDeg)) Q = FQuat(AxisYaw, FMath::DegreesToRadians(YawDeg)) * Q;
			if (!FMath::IsNearlyZero(PitchDeg)) Q = FQuat(AxisPitch, FMath::DegreesToRadians(PitchDeg)) * Q;
			if (!FMath::IsNearlyZero(RollDeg)) Q = FQuat(AxisRoll, FMath::DegreesToRadians(RollDeg)) * Q;
			return Q;
		};

		const float ShPitch = FMath::Lerp(2.f + ArmStrideOsc * 6.f + OrganicShPitch, -6.f + ArmStrideOsc * 20.f, SprintPumpA);
		const float ShYaw = SideSign * FMath::Lerp(2.f, 0.f, SprintPumpA);
		const float ShRoll = SideSign * FMath::Lerp(2.f, -2.f, SprintPumpA);
		ApplyCSRotationDeltaAroundPivot(Arm.Shoulder2, MakeDeltaCS(ShPitch, ShYaw, ShRoll), CurrentCS[Arm.ShoulderPivot].GetLocation());

		const float ElbPitch = FMath::Lerp(28.f + BreathWave * 2.0f + OrganicElbPitch, 42.f + ArmStrideOsc * 11.f, SprintPumpA);
		const float ElbYaw = SideSign * FMath::Lerp(0.f, -2.f, SprintPumpA);
		ApplyCSRotationDeltaAroundPivot(Arm.Elbow, MakeDeltaCS(ElbPitch, ElbYaw, 0.f), CurrentCS[Arm.ElbowPivot].GetLocation());

		const float WrPitch = FMath::Lerp(-14.f + OrganicWrPitch, -18.f + ArmStrideOsc * 5.f, SprintPumpA);
		const float WrYaw = SideSign * FMath::Lerp(-2.f, -3.f, SprintPumpA);
		const float WrRoll = SideSign * FMath::Lerp(-8.f, -12.f, SprintPumpA) + OrganicWrRoll;
		ApplyCSRotationDeltaToBone(Arm.Wrist, MakeDeltaCS(WrPitch, WrYaw, WrRoll));
	};
	ApplyBipedalArmFK(RightArmChain, true);
	ApplyBipedalArmFK(LeftArmChain, false);

	const FTransform MeshToWorld = IndoraptorPoseableMesh->GetComponentTransform();
	const FQuat UprightMeshWorldRot = FQuat(FRotator(0.f, GetActorRotation().Yaw, 0.f)) * FQuat(FRotator(0.f, -90.f, 90.f));

	// 5b. Balanced Upper + Lower Jaw Mouth Opening (~45% upper skull upward pitch, ~55% lower jaw downward hinge)
	//     Rotated around def_c_head_joint_071's post-rotation local pitch axis so upper & lower jaws stay 100% aligned on ANY head roll/yaw/pitch!
	const int32 HeadUpperIdx = IndoraptorPoseableMesh->GetBoneIndex(TEXT("def_c_head_joint_071"));
	const int32 JawIdx = IndoraptorPoseableMesh->GetBoneIndex(TEXT("def_c_jaw_joint_072"));
	const float ClampedJawOpenDeg = FMath::Clamp(Pose.JawOpenDeg, 0.f, 60.f);
	if (HeadUpperIdx >= 0 && JawIdx >= 0 && CachedRefPoseCS.Num() == NumBones && ClampedJawOpenDeg > 0.01f)
	{
		const FQuat HeadDeltaQuat = (CurrentCS[HeadUpperIdx].GetRotation() * CachedRefPoseCS[HeadUpperIdx].GetRotation().Inverse()).GetNormalized();
		const FVector JawPitchAxisCS = HeadDeltaQuat.RotateVector(AxisPitch).GetSafeNormal();
		if (!JawPitchAxisCS.IsNearlyZero())
		{
			const float UpperSkullLiftDeg = ClampedJawOpenDeg * 0.45f;
			// Pitch upper skull UP (+45% of total gape); since jaw is child of head, hinge jaw DOWN by -100% of total gape
			// so net world-space opening is +45% upper skull / -55% lower jaw with 100% aligned jaw hinge!
			ApplyCSRotationDeltaToBone(HeadUpperIdx, FQuat(JawPitchAxisCS, FMath::DegreesToRadians(UpperSkullLiftDeg)));
			ApplyCSRotationDeltaToBone(JawIdx, FQuat(JawPitchAxisCS, FMath::DegreesToRadians(-ClampedJawOpenDeg)));
		}
	}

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
				const FVector HipCS = CurrentCS[Chain.ThighPivot].GetLocation();
				const float L1 = Chain.UpperLenCS;
				const float L2 = Chain.LowerLenCS;

				const FVector V = AnkleTargetCS - HipCS;
				const float MinDist = FMath::Abs(L1 - L2) + 1.5f;
				const float MaxDist = (L1 + L2) - 0.5f;
				const float D = FMath::Clamp(V.Size(), MinDist, MaxDist);
				const FVector DirV = V.IsNearlyZero() ? FVector(0.f, 1.f, 0.f) : V.GetSafeNormal();

				const float CosAlpha = FMath::Clamp((L1 * L1 + D * D - L2 * L2) / (2.f * L1 * D), -1.f, 1.f);
				const float Alpha = FMath::Acos(CosAlpha);

				// Dinosaur knee bends forward (+Z in JWE2 CS)
				static const FVector KneePoleCS(0.f, 0.f, 1.f);
				FVector BendDir = KneePoleCS - DirV * FVector::DotProduct(KneePoleCS, DirV);
				BendDir = BendDir.IsNearlyZero() ? KneePoleCS : BendDir.GetSafeNormal();

				const FVector SolvedKneeCS = HipCS + (DirV * FMath::Cos(Alpha) + BendDir * FMath::Sin(Alpha)) * L1;
				const FVector SolvedAnkleCS = HipCS + DirV * D;

				// Thigh pitch/alignment around true HipPivot
				const FVector CurrUpperDir = (CurrentCS[Chain.KneePivot].GetLocation() - HipCS).GetSafeNormal();
				const FVector DesUpperDir = (SolvedKneeCS - HipCS).GetSafeNormal();
				if (!CurrUpperDir.IsNearlyZero() && !DesUpperDir.IsNearlyZero())
				{
					ApplyCSRotationDeltaAroundPivot(Chain.Thigh, FQuat::FindBetweenNormals(CurrUpperDir, DesUpperDir), HipCS);
				}

				// Knee pitch/alignment around true post-thigh KneePivot
				const FVector PostThighKneeCS = CurrentCS[Chain.KneePivot].GetLocation();
				const FVector CurrLowerDir = (CurrentCS[Chain.Ankle].GetLocation() - PostThighKneeCS).GetSafeNormal();
				const FVector DesLowerDir = (SolvedAnkleCS - PostThighKneeCS).GetSafeNormal();
				if (!CurrLowerDir.IsNearlyZero() && !DesLowerDir.IsNearlyZero())
				{
					ApplyCSRotationDeltaAroundPivot(Chain.Knee, FQuat::FindBetweenNormals(CurrLowerDir, DesLowerDir), PostThighKneeCS);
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

			const float MinAllowedToeZ = Pose.GroundZ + 0.5f;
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
			else if (bIsPlanted && MinToeWorldZ > Pose.GroundZ + 2.0f && MinToeWorldZ < Pose.GroundZ + 55.f)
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
			const FTransform UprightShXform = IndoraptorPoseableMesh->BoneSpaceTransforms[Arm.Shoulder2];
			const FTransform UprightElbXform = IndoraptorPoseableMesh->BoneSpaceTransforms[Arm.Elbow];
			const FTransform UprightWrXform = IndoraptorPoseableMesh->BoneSpaceTransforms[Arm.Wrist];

			// Reset arm joints to RefPose before solving clean 2-bone floor IK
			IndoraptorPoseableMesh->BoneSpaceTransforms[Arm.Shoulder2] = RefPose[Arm.Shoulder2];
			IndoraptorPoseableMesh->BoneSpaceTransforms[Arm.Elbow] = RefPose[Arm.Elbow];
			IndoraptorPoseableMesh->BoneSpaceTransforms[Arm.Wrist] = RefPose[Arm.Wrist];
			RecomputeSubtree(Arm.Shoulder2);

			// Anchor front hand directly under/slightly ahead of the true anatomical shoulder world XY!
			const FVector ShWorld = MeshToWorld.TransformPosition(CurrentCS[Arm.ShoulderPivot].GetLocation());

			// Diagonal quadrupedal gait: right hand moves with left leg, left hand moves with right leg
			const float HandPhase = bIsRight ? (GaitRad + PI) : GaitRad;
			const float HandSin = FMath::Sin(HandPhase);
			const float HandCos = FMath::Cos(HandPhase);
			const float HandLift = FMath::Max(0.f, -HandSin) * (11.5f * IndoraptorMeshScale) * FMath::Min(1.f, StrideW);
			// Subtle occasional alternating weight-shift paw lift when stationary in quadruped mode (idle / pause / Curious):
			// roughly once every 5.0-7.5s, lift ONE front hand ~6.5-9.0 cm for ~0.92-1.20s with smooth ease-in/out while the opposite stays planted.
			float IdlePawLift = 0.f;
			if (StrideW < 0.08f && CrouchA > 0.7f && GetWorld() && GetWorld()->IsGameWorld())
			{
				const float TimeSec = GetWorld()->GetTimeSeconds();
				const float BasePeriod = 6.25f;
				const int32 CycleIdx = FMath::FloorToInt(TimeSec / BasePeriod);
				const float CyclePhase = TimeSec - static_cast<float>(CycleIdx) * BasePeriod;
				const float Jitter01 = FMath::Frac(FMath::Sin(static_cast<float>(CycleIdx) * 12.9898f + 4.1414f) * 43758.5453f);
				const float LiftStart = 1.2f + Jitter01 * 1.6f;
				const float LiftDuration = 0.92f + Jitter01 * 0.28f;
				const bool bLiftRightThisCycle = ((CycleIdx % 2) == 0);
				if (bIsRight == bLiftRightThisCycle && CyclePhase >= LiftStart && CyclePhase <= (LiftStart + LiftDuration))
				{
					const float T = (CyclePhase - LiftStart) / LiftDuration;
					const float SmoothCurve = FMath::Sin(PI * T);
					const float EaseInOut = SmoothCurve * SmoothCurve;
					const float LiftPeakCm = 6.5f + Jitter01 * 2.5f;
					IdlePawLift = EaseInOut * LiftPeakCm;
				}
			}
			const float TotalHandLift = HandLift + IdlePawLift;
			const float HandFwdOffset = (8.0f * IndoraptorMeshScale) + HandCos * (14.0f * IndoraptorMeshScale) * FMath::Min(1.f, StrideW);
			// Natural shoulder-width hand placement parallel beside ribcage (zero inward crossing, zero frog-splay)
			const float HandLatOut = (bIsRight ? 1.f : -1.f) * (3.5f * IndoraptorMeshScale);
			const float WristHeightAboveFloor = 6.0f * IndoraptorMeshScale; // ~5.7 cm at 0.95 scale; palm/claw seating pass refines to flush GroundZ

			const float MaxWristZ = FMath::Max(Pose.GroundZ + 12.f, ShWorld.Z - 14.f);
			const FVector BaseWristTargetWorld = FVector(
				ShWorld.X,
				ShWorld.Y,
				FMath::Min(Pose.GroundZ + WristHeightAboveFloor + TotalHandLift, MaxWristZ))
				+ Forward2D * HandFwdOffset + Right2D * HandLatOut;

			auto SolveArmOnce = [&](const FVector& WristTargetWorld)
			{
				const FVector WristTargetCS = MeshToWorld.InverseTransformPosition(WristTargetWorld);
				const FVector ShCS = CurrentCS[Arm.ShoulderPivot].GetLocation();
				const float L1 = Arm.UpperLenCS;
				const float L2 = Arm.LowerLenCS;

				const FVector V = WristTargetCS - ShCS;
				const float MinDist = FMath::Abs(L1 - L2) + 1.5f;
				const float MaxDist = (L1 + L2) - 0.5f;
				const float D = FMath::Clamp(V.Size(), MinDist, MaxDist);
				const FVector DirV = V.IsNearlyZero() ? FVector(0.f, 1.f, 0.f) : V.GetSafeNormal();

				const float CosAlpha = FMath::Clamp((L1 * L1 + D * D - L2 * L2) / (2.f * L1 * D), -1.f, 1.f);
				const float Alpha = FMath::Acos(CosAlpha);

				// Keep elbows bent naturally backward & parallel beside the ribcage (no inward crossing)
				const FVector ElbowPoleCS = FVector(bIsRight ? -0.10f : 0.10f, -0.34f, -1.f).GetSafeNormal();
				FVector BendDir = ElbowPoleCS - DirV * FVector::DotProduct(ElbowPoleCS, DirV);
				BendDir = BendDir.IsNearlyZero() ? ElbowPoleCS : BendDir.GetSafeNormal();

				const FVector SolvedElbowCS = ShCS + (DirV * FMath::Cos(Alpha) + BendDir * FMath::Sin(Alpha)) * L1;
				const FVector SolvedWristCS = ShCS + DirV * D;

				const FVector CurrUpperDir = (CurrentCS[Arm.ElbowPivot].GetLocation() - ShCS).GetSafeNormal();
				const FVector DesUpperDir = (SolvedElbowCS - ShCS).GetSafeNormal();
				if (!CurrUpperDir.IsNearlyZero() && !DesUpperDir.IsNearlyZero())
				{
					ApplyCSRotationDeltaAroundPivot(Arm.Shoulder2, FQuat::FindBetweenNormals(CurrUpperDir, DesUpperDir), ShCS);
				}

				const FVector PostShElbCS = CurrentCS[Arm.ElbowPivot].GetLocation();
				const FVector CurrLowerDir = (CurrentCS[Arm.Wrist].GetLocation() - PostShElbCS).GetSafeNormal();
				const FVector DesLowerDir = (SolvedWristCS - PostShElbCS).GetSafeNormal();
				if (!CurrLowerDir.IsNearlyZero() && !DesLowerDir.IsNearlyZero())
				{
					ApplyCSRotationDeltaAroundPivot(Arm.Elbow, FQuat::FindBetweenNormals(CurrLowerDir, DesLowerDir), PostShElbCS);
				}

				// JWE2 ref-pose hand points ~54 deg below horizontal (+Z); pitch UP +52 deg so palms & claws lie dead-flat on GroundZ!
				const FQuat PlantedWristRotCS = (FQuat(AxisPitch, FMath::DegreesToRadians(52.f)) * MeshToWorld.GetRotation().Inverse() * UprightMeshWorldRot * CachedRefPoseCS[Arm.Wrist].GetRotation()).GetNormalized();
				const int32 WristParentIdx = RefSkeleton.GetParentIndex(Arm.Wrist);
				if (WristParentIdx >= 0)
				{
					const FQuat ParentRotCS = CurrentCS[WristParentIdx].GetRotation();
					IndoraptorPoseableMesh->BoneSpaceTransforms[Arm.Wrist].SetRotation((ParentRotCS.Inverse() * PlantedWristRotCS).GetNormalized());
					RecomputeSubtree(Arm.Wrist);
				}
			};

			SolveArmOnce(BaseWristTargetWorld);

			// Seat actual PALM pads (Arm.Palms) directly onto GroundZ + 0.5 cm (do NOT let FingerEnds stop the palm drop early!)
			auto MeasureMinPalmZ = [&]() -> float
			{
				float MinZ = TNumericLimits<float>::Max();
				for (int32 f = 0; f < 4; ++f)
				{
					const int32 PalmIdx = Arm.Palms[f];
					if (PalmIdx >= 0 && PalmIdx < NumBones)
					{
						MinZ = FMath::Min(MinZ, MeshToWorld.TransformPosition(CurrentCS[PalmIdx].GetLocation()).Z);
					}
				}
				return MinZ;
			};

			auto MeasureMinFingerTipZ = [&]() -> float
			{
				float MinZ = TNumericLimits<float>::Max();
				for (int32 f = 0; f < 4; ++f)
				{
					const int32 EndIdx = Arm.FingerEnds[f];
					if (EndIdx >= 0 && EndIdx < NumBones)
					{
						MinZ = FMath::Min(MinZ, MeshToWorld.TransformPosition(CurrentCS[EndIdx].GetLocation()).Z);
					}
				}
				return MinZ;
			};

			float CurrentWristTargetZ = BaseWristTargetWorld.Z;
			const float MinPalmWorldZ = MeasureMinPalmZ();
			const float MinAllowedPalmZ = Pose.GroundZ + 0.5f;

			if (MinPalmWorldZ < MinAllowedPalmZ)
			{
				const float LiftZ = FMath::Clamp(MinAllowedPalmZ - MinPalmWorldZ, 0.f, 45.f);
				CurrentWristTargetZ = FMath::Min(BaseWristTargetWorld.Z + LiftZ, MaxWristZ);
				IndoraptorPoseableMesh->BoneSpaceTransforms[Arm.Shoulder2] = RefPose[Arm.Shoulder2];
				IndoraptorPoseableMesh->BoneSpaceTransforms[Arm.Elbow] = RefPose[Arm.Elbow];
				IndoraptorPoseableMesh->BoneSpaceTransforms[Arm.Wrist] = RefPose[Arm.Wrist];
				RecomputeSubtree(Arm.Shoulder2);
				SolveArmOnce(FVector(BaseWristTargetWorld.X, BaseWristTargetWorld.Y, CurrentWristTargetZ));
			}
			else if (TotalHandLift < 2.5f && MinPalmWorldZ > Pose.GroundZ + 0.8f && MinPalmWorldZ < Pose.GroundZ + 68.f)
			{
				// Seat planted palm flush onto GroundZ (exact same floor plane as hind feet) with zero hover gap
				const float DropZ = FMath::Clamp(MinAllowedPalmZ - MinPalmWorldZ, -55.f, 0.f);
				CurrentWristTargetZ = FMath::Max(BaseWristTargetWorld.Z + DropZ, Pose.GroundZ + 0.5f);
				IndoraptorPoseableMesh->BoneSpaceTransforms[Arm.Shoulder2] = RefPose[Arm.Shoulder2];
				IndoraptorPoseableMesh->BoneSpaceTransforms[Arm.Elbow] = RefPose[Arm.Elbow];
				IndoraptorPoseableMesh->BoneSpaceTransforms[Arm.Wrist] = RefPose[Arm.Wrist];
				RecomputeSubtree(Arm.Shoulder2);
				SolveArmOnce(FVector(BaseWristTargetWorld.X, BaseWristTargetWorld.Y, CurrentWristTargetZ));
			}

			// Safety guard: keep finger tips/claws strictly at or above GroundZ (zero sinking below floor plane)
			const float MinFingerTipZ = MeasureMinFingerTipZ();
			if (MinFingerTipZ < Pose.GroundZ + 0.2f)
			{
				const float TipLiftZ = FMath::Clamp((Pose.GroundZ + 0.4f) - MinFingerTipZ, 0.f, 24.f);
				CurrentWristTargetZ = FMath::Min(CurrentWristTargetZ + TipLiftZ, MaxWristZ);
				IndoraptorPoseableMesh->BoneSpaceTransforms[Arm.Shoulder2] = RefPose[Arm.Shoulder2];
				IndoraptorPoseableMesh->BoneSpaceTransforms[Arm.Elbow] = RefPose[Arm.Elbow];
				IndoraptorPoseableMesh->BoneSpaceTransforms[Arm.Wrist] = RefPose[Arm.Wrist];
				RecomputeSubtree(Arm.Shoulder2);
				SolveArmOnce(FVector(BaseWristTargetWorld.X, BaseWristTargetWorld.Y, CurrentWristTargetZ));
			}

			// Smoothly blend between upright FK forearm and quadrupedal floor-planted IK by CrouchStalkAlpha
			if (CrouchA < 0.999f)
			{
				IndoraptorPoseableMesh->BoneSpaceTransforms[Arm.Shoulder2].Blend(UprightShXform, IndoraptorPoseableMesh->BoneSpaceTransforms[Arm.Shoulder2], CrouchA);
				IndoraptorPoseableMesh->BoneSpaceTransforms[Arm.Elbow].Blend(UprightElbXform, IndoraptorPoseableMesh->BoneSpaceTransforms[Arm.Elbow], CrouchA);
				IndoraptorPoseableMesh->BoneSpaceTransforms[Arm.Wrist].Blend(UprightWrXform, IndoraptorPoseableMesh->BoneSpaceTransforms[Arm.Wrist], CrouchA);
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

	EnsurePredatorEyeLensMaterial(30.0f);

	const float ScaleRatio = IndoraptorMeshScale / 0.79f;
	const float PhaseRad = GaitPhase * 2.f * PI;
	const float SmoothImpact = 0.5f - 0.5f * FMath::Cos(2.f * PhaseRad);
	const float ImpactCompZ = -SmoothImpact * (6.5f * ScaleRatio);
	const float LateralShiftY = FMath::Sin(PhaseRad) * (0.7f * ScaleRatio);
	const float GroundZ = ComputeGroundZ();
	const float WallPullbackX = ComputeForwardWallPullback();

	if (IndoraptorPivot)
	{
		const float CapsuleHalfHeight = GetCapsuleComponent() ? GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 134.f;
		const float ForwardX = (WallPullbackX < -0.5f) ? WallPullbackX : 8.f;
		// Stable physics-grounded 2-legged sprint with very subtle lean (±1.4 deg) and steady head locked forward
		IndoraptorPivot->SetRelativeLocation(FVector(ForwardX, LateralShiftY, -CapsuleHalfHeight - 10.f + ImpactCompZ));
		IndoraptorPivot->SetRelativeRotation(FRotator(-11.f, 0.f, FMath::Sin(PhaseRad) * 1.4f));
		IndoraptorPivot->UpdateComponentToWorld();
		IndoraptorPoseableMesh->UpdateComponentToWorld();
	}

	const FVector ActorLoc = GetActorLocation();
	const FVector Forward2D = GetActorForwardVector().GetSafeNormal2D();
	const FVector Right2D = GetActorRightVector().GetSafeNormal2D();
	const float FootLateralOffset = 30.5f * IndoraptorMeshScale3D.Y;
	const FVector FloorCenter(ActorLoc.X, ActorLoc.Y, GroundZ);

	// Right leg planted solidly on GroundZ (stance, zero toe clipping/floating); Left leg lifted cleanly in mid-swing
	const FVector PreviewRightFoot = FloorCenter + Forward2D * (16.f * ScaleRatio) + Right2D * FootLateralOffset;
	const FVector PreviewLeftFoot = FloorCenter + Forward2D * (36.f * ScaleRatio) - Right2D * FootLateralOffset + FVector(0.f, 0.f, 44.f * ScaleRatio);

	FPSRaptorBonePoseParams Pose;
	Pose.GaitPhaseRad = PhaseRad;
	Pose.StrideWeight = 1.18f;
	Pose.TurnBankDeg = 1.2f;
	Pose.TailAmpDeg = 3.0f;                   // Heavy counterbalance tail
	Pose.TailWavePhaseRad = PhaseRad + 0.55f;
	Pose.TailPitchBiasDeg = -10.f;
	Pose.TailTipWiggleWeight = 0.f;
	Pose.SpinePitchDeg = -22.f;               // Hunched predatory sprint spine
	Pose.SpineYawDeg = 0.5f;
	Pose.NeckPitchDeg = 14.f;                 // Head up, staring menacingly forward
	Pose.HeadLevelCompPitchDeg = 22.f;        // Steady predator head lock
	Pose.NeckYawDeg = 0.f;
	Pose.HeadRollDeg = -FMath::Sin(PhaseRad) * 1.4f;
	Pose.JawOpenDeg = bOpenJaw ? 48.f : 3.f;  // Mostly closed/slightly parted (~3 deg) during silent run; 48 deg when vocalizing
	Pose.ArmSprintPumpAlpha = 1.0f;           // Inward-tucked pumping sprint arms
	Pose.RunStabilityAlpha = 1.0f;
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

void APSRaptorCharacter::ApplyPreviewChaseRunPose(float GaitPhase)
{
	// M23: Stable running pose with mostly closed/slightly parted mouth (~3 deg) and very subtle 1.4 deg lean
	ApplyPreviewStridePose(GaitPhase, false);
}

void APSRaptorCharacter::ApplyPreviewVocalOpenPose(float JawDeg)
{
	if (!bHasIndoraptorMesh || !IndoraptorPoseableMesh)
	{
		return;
	}

	EnsurePredatorEyeLensMaterial(30.0f);

	const float ScaleRatio = IndoraptorMeshScale / 0.79f;
	const float GroundZ = ComputeGroundZ();
	const float WallPullbackX = ComputeForwardWallPullback();

	if (IndoraptorPivot)
	{
		const float CapsuleHalfHeight = GetCapsuleComponent() ? GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 134.f;
		IndoraptorPivot->SetRelativeLocation(FVector(WallPullbackX, 0.f, -CapsuleHalfHeight - 6.f));
		IndoraptorPivot->SetRelativeRotation(FRotator(-6.f, 0.f, 0.f));
		IndoraptorPivot->UpdateComponentToWorld();
		IndoraptorPoseableMesh->UpdateComponentToWorld();
	}

	const FVector ActorLoc = GetActorLocation();
	const FVector Forward2D = GetActorForwardVector().GetSafeNormal2D();
	const FVector Right2D = GetActorRightVector().GetSafeNormal2D();
	const float FootLateralOffset = 30.5f * IndoraptorMeshScale3D.Y;
	const FVector FloorCenter(ActorLoc.X, ActorLoc.Y, GroundZ);

	FPSRaptorBonePoseParams Pose;
	Pose.GaitPhaseRad = 0.f;
	Pose.StrideWeight = 0.f;
	Pose.TurnBankDeg = 0.f;
	Pose.TailAmpDeg = 3.2f;
	Pose.TailWavePhaseRad = 0.4f;
	Pose.TailPitchBiasDeg = -8.f;
	Pose.TailTipWiggleWeight = 0.f;
	Pose.SpinePitchDeg = -10.f;
	Pose.SpineYawDeg = 0.f;
	Pose.NeckPitchDeg = 14.f;
	Pose.HeadLevelCompPitchDeg = 10.f;
	Pose.NeckYawDeg = 0.f;
	Pose.HeadRollDeg = 0.f;
	Pose.JawOpenDeg = FMath::Clamp(JawDeg, 10.f, 56.f); // Fierce sound-synced wide-open balanced 45/55 jaw!
	Pose.ArmSprintPumpAlpha = 0.65f;
	Pose.RunStabilityAlpha = 0.5f;
	Pose.CrouchStalkAlpha = 0.f;
	Pose.bUseFootIK = true;
	Pose.GroundZ = GroundZ;
	Pose.RightFootTargetWorld = FloorCenter + Forward2D * (8.f * ScaleRatio) + Right2D * FootLateralOffset;
	Pose.LeftFootTargetWorld = FloorCenter - Forward2D * (12.f * ScaleRatio) - Right2D * FootLateralOffset;
	Pose.bRightFootPlanted = true;
	Pose.bLeftFootPlanted = true;
	Pose.RightSwingLiftAlpha = 0.f;
	Pose.LeftSwingLiftAlpha = 0.f;

	ApplySkeletalBonePose(Pose);
}

void APSRaptorCharacter::ApplyPreviewQuadrupedPose(float GaitPhase)
{
	if (!bHasIndoraptorMesh || !IndoraptorPoseableMesh)
	{
		return;
	}

	EnsurePredatorEyeLensMaterial(28.0f);

	const float ScaleRatio = IndoraptorMeshScale / 0.79f;
	const float PhaseRad = GaitPhase * 2.f * PI;
	const float GroundZ = ComputeGroundZ();
	const float WallPullbackX = ComputeForwardWallPullback();

	if (IndoraptorPivot)
	{
		const float CapsuleHalfHeight = GetCapsuleComponent() ? GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 134.f;
		const float QuadDropCm = 48.f * (IndoraptorMeshScale / 0.95f);
		// Reverted hunched predatory 4-legged stance: lowered front torso so palms/claws sit dead-flush on GroundZ matching live gameplay 1:1
		IndoraptorPivot->SetRelativeLocation(FVector(WallPullbackX, 0.f, -CapsuleHalfHeight - QuadDropCm));
		IndoraptorPivot->SetRelativeRotation(FRotator(-21.f, 0.f, 0.f));
		IndoraptorPivot->UpdateComponentToWorld();
		IndoraptorPoseableMesh->UpdateComponentToWorld();
	}

	const FVector ActorLoc = GetActorLocation();
	const FVector Forward2D = GetActorForwardVector().GetSafeNormal2D();
	const FVector Right2D = GetActorRightVector().GetSafeNormal2D();
	const float FootLateralOffset = 30.5f * IndoraptorMeshScale3D.Y;
	const FVector FloorCenter(ActorLoc.X, ActorLoc.Y, GroundZ);

	// Grounded 4-legged stalk stance: both hind feet firmly planted (zero toe clipping!)
	const FVector PreviewRightFoot = FloorCenter - Forward2D * (4.f * ScaleRatio) + Right2D * FootLateralOffset;
	const FVector PreviewLeftFoot = FloorCenter - Forward2D * (22.f * ScaleRatio) - Right2D * FootLateralOffset;

	FPSRaptorBonePoseParams Pose;
	Pose.GaitPhaseRad = PhaseRad;
	// GaitPhase <= 0.50: stationary stance preview (both palms flush on GroundZ); > 0.50: mid-walk stride preview
	Pose.StrideWeight = (GaitPhase > 0.5f) ? 0.85f : 0.0f;
	Pose.TurnBankDeg = 0.f;
	Pose.TailAmpDeg = 2.6f;                   // Calm, sleek horizontal tail
	Pose.TailWavePhaseRad = PhaseRad;
	Pose.TailPitchBiasDeg = 12.f;             // Counteract forward body pitch so tail stays level behind the stalker
	Pose.TailTipWiggleWeight = 0.f;
	Pose.SpinePitchDeg = -26.f;               // Hunched predatory forward-pitched spine bringing shoulders cleanly within floor reach
	Pose.SpineYawDeg = 2.f;
	Pose.NeckPitchDeg = 26.f;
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

void APSRaptorCharacter::ApplyPreviewBentDownCampPose()
{
	if (!bHasIndoraptorMesh || !IndoraptorPoseableMesh)
	{
		return;
	}

	EnsurePredatorEyeLensMaterial(28.0f);

	const float ScaleRatio = IndoraptorMeshScale / 0.79f;
	const float GroundZ = ComputeGroundZ();
	const float WallPullbackX = ComputeForwardWallPullback();

	if (IndoraptorPivot)
	{
		const float CapsuleHalfHeight = GetCapsuleComponent() ? GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 134.f;
		const float CampDropCm = 66.f * (IndoraptorMeshScale / 0.95f);
		IndoraptorPivot->SetRelativeLocation(FVector(WallPullbackX, 0.f, -CapsuleHalfHeight - CampDropCm));
		IndoraptorPivot->SetRelativeRotation(FRotator(-27.f, 0.f, 0.f));
		IndoraptorPivot->UpdateComponentToWorld();
		IndoraptorPoseableMesh->UpdateComponentToWorld();
	}

	const FVector ActorLoc = GetActorLocation();
	const FVector Forward2D = GetActorForwardVector().GetSafeNormal2D();
	const FVector Right2D = GetActorRightVector().GetSafeNormal2D();
	const float FootLateralOffset = 30.5f * IndoraptorMeshScale3D.Y;
	const FVector FloorCenter(ActorLoc.X, ActorLoc.Y, GroundZ);

	FPSRaptorBonePoseParams Pose;
	Pose.GaitPhaseRad = 0.f;
	Pose.StrideWeight = 0.f;
	Pose.TurnBankDeg = 0.f;
	Pose.TailAmpDeg = 10.5f;                  // Continuous predatory cat-like tail sway along def_c_tail1..9
	Pose.TailWavePhaseRad = 1.1f;
	Pose.TailPitchBiasDeg = 16.f;
	Pose.TailTipWiggleWeight = 1.15f;
	Pose.SpinePitchDeg = -34.f;               // Deeply crouched predator chest & shoulders
	Pose.SpineYawDeg = 0.f;
	Pose.NeckPitchDeg = 36.f;                 // Head/eyes locked forward onto player
	Pose.HeadLevelCompPitchDeg = 28.f;
	Pose.NeckYawDeg = 0.f;
	Pose.HeadRollDeg = 0.f;
	Pose.JawOpenDeg = 0.f;                    // Closed jaw in stealth bent-down camp
	Pose.ArmSprintPumpAlpha = 0.f;
	Pose.CrouchStalkAlpha = 1.0f;             // Full 4-leg forearm floor-planting IK (palms flush on GroundZ)
	Pose.bUseFootIK = true;
	Pose.GroundZ = GroundZ;
	Pose.RightFootTargetWorld = FloorCenter - Forward2D * (6.f * ScaleRatio) + Right2D * FootLateralOffset;
	Pose.LeftFootTargetWorld = FloorCenter - Forward2D * (22.f * ScaleRatio) - Right2D * FootLateralOffset;
	Pose.bRightFootPlanted = true;
	Pose.bLeftFootPlanted = true;
	Pose.RightSwingLiftAlpha = 0.f;
	Pose.LeftSwingLiftAlpha = 0.f;

	ApplySkeletalBonePose(Pose);
}

void APSRaptorCharacter::ApplyPreviewCuriousPose()
{
	if (!bHasIndoraptorMesh || !IndoraptorPoseableMesh)
	{
		return;
	}

	EnsurePredatorEyeLensMaterial(28.0f);

	const float ScaleRatio = IndoraptorMeshScale / 0.79f;
	const float GroundZ = ComputeGroundZ();
	const float WallPullbackX = ComputeForwardWallPullback();

	if (IndoraptorPivot)
	{
		const float CapsuleHalfHeight = GetCapsuleComponent() ? GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 134.f;
		const float QuadDropCm = 48.f * (IndoraptorMeshScale / 0.95f);
		IndoraptorPivot->SetRelativeLocation(FVector(WallPullbackX, 0.f, -CapsuleHalfHeight - QuadDropCm));
		IndoraptorPivot->SetRelativeRotation(FRotator(-21.f, 0.f, 0.f));
		IndoraptorPivot->UpdateComponentToWorld();
		IndoraptorPoseableMesh->UpdateComponentToWorld();
	}

	const FVector ActorLoc = GetActorLocation();
	const FVector Forward2D = GetActorForwardVector().GetSafeNormal2D();
	const FVector Right2D = GetActorRightVector().GetSafeNormal2D();
	const float FootLateralOffset = 30.5f * IndoraptorMeshScale3D.Y;
	const FVector FloorCenter(ActorLoc.X, ActorLoc.Y, GroundZ);

	FPSRaptorBonePoseParams Pose;
	Pose.GaitPhaseRad = 0.f;
	Pose.StrideWeight = 0.f;
	Pose.TurnBankDeg = 0.f;
	Pose.TailAmpDeg = 1.2f;                   // Alert upward tail (no sideways wag!)
	Pose.TailWavePhaseRad = 0.f;
	Pose.TailPitchBiasDeg = -14.f;            // Point tail alertly upward
	Pose.TailTipWiggleWeight = 0.f;
	Pose.SpinePitchDeg = -26.f;
	Pose.SpineYawDeg = 0.f;
	Pose.NeckPitchDeg = 26.f;
	Pose.HeadLevelCompPitchDeg = 24.f;
	Pose.NeckYawDeg = 6.f;
	Pose.HeadRollDeg = 32.f;                  // Strong 32 deg Curious head tilt to verify 100% jaw alignment
	Pose.JawOpenDeg = 20.f;
	Pose.ArmSprintPumpAlpha = 0.f;
	Pose.CrouchStalkAlpha = 1.0f;
	Pose.bUseFootIK = true;
	Pose.GroundZ = GroundZ;
	Pose.RightFootTargetWorld = FloorCenter - Forward2D * (4.f * ScaleRatio) + Right2D * FootLateralOffset;
	Pose.LeftFootTargetWorld = FloorCenter - Forward2D * (22.f * ScaleRatio) - Right2D * FootLateralOffset;
	Pose.bRightFootPlanted = true;
	Pose.bLeftFootPlanted = true;
	Pose.RightSwingLiftAlpha = 0.f;
	Pose.LeftSwingLiftAlpha = 0.f;

	ApplySkeletalBonePose(Pose);
}

void APSRaptorCharacter::ApplyPreviewRoarRecoveryPose()
{
	if (!bHasIndoraptorMesh || !IndoraptorPoseableMesh)
	{
		return;
	}

	EnsurePredatorEyeLensMaterial(28.0f);

	const float GroundZ = ComputeGroundZ();
	const float WallPullbackX = ComputeForwardWallPullback();
	const float RoarEnv = EvaluateRoarEnvelope(1.85f); // 0.0f: fully returned to neutral

	if (IndoraptorPivot)
	{
		const float CapsuleHalfHeight = GetCapsuleComponent() ? GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 134.f;
		IndoraptorPivot->SetRelativeLocation(FVector(WallPullbackX, 0.f, -CapsuleHalfHeight));
		IndoraptorPivot->SetRelativeRotation(FRotator(6.f * RoarEnv, 0.f, 0.f));
		IndoraptorPivot->UpdateComponentToWorld();
		IndoraptorPoseableMesh->UpdateComponentToWorld();
	}

	const FVector ActorLoc = GetActorLocation();
	const FVector Forward2D = GetActorForwardVector().GetSafeNormal2D();
	const FVector Right2D = GetActorRightVector().GetSafeNormal2D();
	const float FootLateralOffset = 30.5f * IndoraptorMeshScale3D.Y;
	const FVector FloorCenter(ActorLoc.X, ActorLoc.Y, GroundZ);

	FPSRaptorBonePoseParams Pose;
	Pose.GaitPhaseRad = 0.f;
	Pose.StrideWeight = 0.f;
	Pose.TurnBankDeg = 0.f;
	Pose.TailAmpDeg = 2.2f;
	Pose.TailWavePhaseRad = 0.f;
	Pose.TailPitchBiasDeg = FMath::Lerp(2.f, -8.f, RoarEnv);
	Pose.TailTipWiggleWeight = 0.f;
	Pose.SpinePitchDeg = 12.f * RoarEnv;
	Pose.SpineYawDeg = 0.f;
	Pose.NeckPitchDeg = 16.f * RoarEnv;
	Pose.HeadLevelCompPitchDeg = 0.f;
	Pose.NeckYawDeg = 0.f;
	Pose.HeadRollDeg = 0.f;
	Pose.JawOpenDeg = FMath::Lerp(4.f, 44.f, RoarEnv);
	Pose.ArmSprintPumpAlpha = 0.f;
	Pose.CrouchStalkAlpha = 0.f;
	Pose.bUseFootIK = true;
	Pose.GroundZ = GroundZ;
	Pose.RightFootTargetWorld = FloorCenter - Forward2D * (5.6f * IndoraptorMeshScale3D.X) + Right2D * FootLateralOffset;
	Pose.LeftFootTargetWorld = FloorCenter - Forward2D * (5.6f * IndoraptorMeshScale3D.X) - Right2D * FootLateralOffset;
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
	const float ScaleRatio = IndoraptorMeshScale / 0.79f;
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
		: ((ActiveShowcaseAction == 6) ? SneakAttackSpeed
			: ((ActiveShowcaseAction == 5) ? SearchSpeed : PatrolSpeed));

	const float EffectiveSpeed2D = bShowcaseMovingAction ? FMath::Max(RealSpeed2D, ShowcaseVirtualSpeed) : RealSpeed2D;
	const float EffectiveDeltaDist = bShowcaseMovingAction ? FMath::Max(DeltaDist, ShowcaseVirtualSpeed * DeltaTime) : DeltaDist;

	const bool bMoving = (EffectiveSpeed2D > 15.f && !IsFlinching() && !bCaptureTriggered);
	const bool bChasing = bShowcaseMode
		? (ActiveShowcaseAction == 3)
		: (State == EPSRaptorState::Chase);
	const float SprintAlpha = bChasing ? 1.f : FMath::Clamp((EffectiveSpeed2D - 280.f) / 360.f, 0.f, 1.f);

	if (bMoving && EffectiveDeltaDist > KINDA_SMALL_NUMBER && EffectiveDeltaDist <= 240.f)
	{
		const float StrideLength = 210.f * ScaleRatio;
		// Advance distance-driven gait phase; OnFootPlant() fires directly on exact IK foot-plant transition below!
		GaitCycleTime += (EffectiveDeltaDist / StrideLength) * (2.f * PI);
	}

	// Organic Patrol head/neck wandering & stationary-only brief 2-legged scan transitions
	if (!bShowcaseMode && State == EPSRaptorState::Patrol && !IsFlinching() && !bCaptureTriggered && !bIsBentDownCamping)
	{
		PatrolLookTimer -= DeltaTime;
		if (PatrolLookTimer <= 0.f)
		{
			PatrolLookTimer = FMath::FRandRange(1.4f, 3.2f);
			PatrolLookTargetYaw = FMath::FRandRange(-42.f, 42.f);
			PatrolLookTargetPitch = FMath::FRandRange(-10.f, 22.f);
			PatrolLookTargetRoll = FMath::FRandRange(-16.f, 16.f);
		}

		// Restrict brief 2-legged patrol transitions to when standing still to scan (HorizontalSpeed < 30 cm/s)
		if (bPreferQuadruped)
		{
			if (PatrolPostureMode == 2 && RealSpeed2D > 45.f)
			{
				// Drop back onto 4 legs smoothly as soon as the raptor resumes prowling
				PatrolPostureMode = 1;
				PatrolPostureTimer = FMath::FRandRange(5.0f, 8.5f);
			}
			else
			{
				PatrolPostureTimer -= DeltaTime;
				if (PatrolPostureTimer <= 0.f)
				{
					if (PatrolPostureMode == 1)
					{
						if (RealSpeed2D < 30.f && FMath::FRand() < 0.45f)
						{
							PatrolPostureMode = 2;
							PatrolPostureTimer = FMath::FRandRange(2.4f, 3.8f);
						}
						else
						{
							PatrolPostureTimer = FMath::FRandRange(1.5f, 3.2f);
						}
					}
					else
					{
						PatrolPostureMode = 1;
						PatrolPostureTimer = FMath::FRandRange(6.5f, 10.5f);
					}
				}
			}
		}
		else
		{
			PatrolPostureMode = 2;
			PatrolPostureTimer = FMath::FRandRange(6.0f, 10.0f);
		}
	}
	else if (!bShowcaseMode && State != EPSRaptorState::Patrol)
	{
		PatrolPostureMode = bPreferQuadruped ? 1 : 2;
	}

	// Occasional stationary 2-legged stand-up scan during Search mode
	if (!bShowcaseMode && State == EPSRaptorState::Search && !IsFlinching() && !bCaptureTriggered && !bIsBentDownCamping)
	{
		if (bSearchStandingScan && RealSpeed2D > 45.f)
		{
			bSearchStandingScan = false;
			SearchStandScanTimer = FMath::FRandRange(3.5f, 6.0f);
		}
		else
		{
			SearchStandScanTimer -= DeltaTime;
			if (SearchStandScanTimer <= 0.f)
			{
				if (!bSearchStandingScan)
				{
					if (RealSpeed2D < 30.f && FMath::FRand() < 0.55f)
					{
						bSearchStandingScan = true;
						SearchStandScanTimer = FMath::FRandRange(2.2f, 3.5f);
					}
					else
					{
						SearchStandScanTimer = FMath::FRandRange(1.6f, 3.0f);
					}
				}
				else
				{
					bSearchStandingScan = false;
					SearchStandScanTimer = FMath::FRandRange(4.5f, 7.5f);
				}
			}
		}
	}
	else
	{
		bSearchStandingScan = false;
	}

	// Natural brief 2-3s mouth-open snarl/breath (~18-26 deg) every 9-16s across Patrol/Search/Investigate/Chase
	const bool bAllowOrganicJawClick = (!bIsBentDownCamping && RoarPoseTimer <= 0.f && GlassSlamTimer <= 0.f && !IsFlinching() && !bCaptureTriggered)
		&& (bShowcaseMode
			? (ActiveShowcaseAction == 1 || ActiveShowcaseAction == 2 || ActiveShowcaseAction == 3 || ActiveShowcaseAction == 5)
			: (State == EPSRaptorState::Patrol || State == EPSRaptorState::Search || State == EPSRaptorState::Investigate || State == EPSRaptorState::Chase));
	float OrganicJawClickDeg = 0.f;
	if (bAllowOrganicJawClick)
	{
		if (OrganicJawClickDuration > 0.f)
		{
			OrganicJawClickElapsed += DeltaTime;
			if (OrganicJawClickElapsed >= OrganicJawClickDuration)
			{
				OrganicJawClickDuration = 0.f;
				OrganicJawClickElapsed = 0.f;
				OrganicJawClickTimer = FMath::FRandRange(9.0f, 16.0f);
			}
			else
			{
				const float ClickAlpha = FMath::Clamp(OrganicJawClickElapsed / OrganicJawClickDuration, 0.f, 1.f);
				// Smooth open -> brief snarl hold -> smooth close
				const float SnarlEnv = FMath::Pow(FMath::Sin(PI * ClickAlpha), 0.75f);
				OrganicJawClickDeg = SnarlEnv * OrganicJawClickPeakDeg;
			}
		}
		else
		{
			OrganicJawClickTimer -= DeltaTime;
			if (OrganicJawClickTimer <= 0.f)
			{
				OrganicJawClickDuration = FMath::FRandRange(2.0f, 3.0f);
				OrganicJawClickPeakDeg = FMath::FRandRange(18.f, 26.f);
				OrganicJawClickElapsed = 0.f;
			}
		}
	}
	else
	{
		OrganicJawClickDuration = 0.f;
		OrganicJawClickElapsed = 0.f;
	}

	if (bHasIndoraptorMesh && IndoraptorPivot)
	{
		const float CapsuleHalfHeight = GetCapsuleComponent() ? GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 122.f;

		// Determine quadruped target alpha:
		// - Bent-down camp: strictly quadruped
		// - Active roar / glass slam / chase / flinch / capture: bipedal
		// - Patrol: 4-legged prowl, brief 2-legged scan only when stationary
		// - Search: 4-legged stalk with occasional stationary 2-legged stand-up scan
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
		else if (bIsBentDownCamping && !IsFlinching() && !bCaptureTriggered)
		{
			bWantQuadruped = true;
		}
		else if (!bChasing && !IsFlinching() && !bCaptureTriggered && !bIsChaseTelegraphing && RoarPoseTimer <= 0.f && GlassSlamTimer <= 0.f)
		{
			if (State == EPSRaptorState::SneakAttack || State == EPSRaptorState::StalkAmbush)
			{
				bWantQuadruped = true;
			}
			else if (State == EPSRaptorState::Patrol)
			{
				bWantQuadruped = (PatrolPostureMode == 1);
			}
			else if (State == EPSRaptorState::Search)
			{
				bWantQuadruped = !bSearchStandingScan && (bPreferQuadruped || bIsCrouchStalking);
			}
			else
			{
				// Investigate, SuspiciousLockOn default to quadruped when bPreferQuadruped is true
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

		// Curious mode: smooth bi-directional head tilt (+/-28-32 deg), holding each tilt 2.5-3.5s
		// before smoothly passing through neutral (0 deg) to the opposite side — zero abrupt snapping!
		if (bCuriousTailMode)
		{
			CuriousTiltSwitchTimer -= DeltaTime;
			if (CuriousTiltSwitchTimer <= 0.f)
			{
				if (!FMath::IsNearlyZero(TargetHeadRoll, 5.f))
				{
					// Return smoothly to neutral briefly before tilting to the opposite side
					TargetHeadRoll = 0.f;
					CuriousTiltSwitchTimer = FMath::FRandRange(0.65f, 0.95f);
				}
				else
				{
					SuspiciousTiltSign = -SuspiciousTiltSign;
					TargetHeadRoll = SuspiciousTiltSign * FMath::FRandRange(28.f, 32.f);
					CuriousTiltSwitchTimer = FMath::FRandRange(2.5f, 3.5f);
				}
			}
		}

		const bool bBentDownCampActive = bShowcaseMode
			? (ActiveShowcaseAction == 9)
			: (bIsBentDownCamping && !IsFlinching() && !bCaptureTriggered);
		const float TailFreq = bBentDownCampActive ? 3.6f : (bCuriousTailMode ? 1.2f : (bChasing ? 4.4f : (bMoving ? 2.2f : 1.1f)));
		TailWaveTime += DeltaTime * TailFreq;

		// Very subtle turn banking during fast runs/chases (zero shakiness)
		const float BankScale = bChasing
			? 0.014f
			: (bMoving ? FMath::Lerp(0.010f, 0.014f, SprintAlpha) : 0.f);
		const float MaxBankDeg = 2.5f;
		const float TurnBankDeg = FMath::Clamp(SmoothedYawRate * BankScale, -MaxBankDeg, MaxBankDeg);
		const float TurnLeadYaw = bMoving ? FMath::Clamp(SmoothedYawRate * (bChasing ? 0.045f : 0.035f), -12.f, 12.f) : 0.f;

		// Periodic Chase snap-bite state machine (0.00-0.14s snap 44->4 deg, 0.14-0.20s clench 4 deg, 0.20-0.32s fling 4->44 deg)
		const bool bCanChaseSnapBite = !IsFlinching() && !bCaptureTriggered && !bIsBentDownCamping
			&& !bIsChaseTelegraphing && RoarPoseTimer <= 0.f && GlassSlamTimer <= 0.f
			&& (bShowcaseMode ? (ActiveShowcaseAction == 3) : (bChasing && EffectiveSpeed2D > 180.f));
		bool bChaseSnapBiteActive = false;
		float SnapBiteJawDeg = 44.f;
		float SnapBiteUpperLiftDeg = 15.f;
		if (bCanChaseSnapBite)
		{
			if (ChaseSnapBiteElapsed >= 0.f)
			{
				ChaseSnapBiteElapsed += DeltaTime;
				if (ChaseSnapBiteElapsed >= ChaseSnapBiteDuration)
				{
					ChaseSnapBiteElapsed = -1.f;
					bool bPlayerClose = bShowcaseMode;
					if (!bShowcaseMode)
					{
						if (const UWorld* World = GetWorld())
						{
							if (const APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(World, 0))
							{
								bPlayerClose = (FVector::Dist(CurrLoc, PlayerPawn->GetActorLocation()) <= 1200.f);
							}
						}
					}
					ChaseSnapBiteCooldown = bPlayerClose ? FMath::FRandRange(1.1f, 1.55f) : FMath::FRandRange(1.45f, 1.8f);
				}
			}
			else
			{
				ChaseSnapBiteCooldown -= DeltaTime;
				if (ChaseSnapBiteCooldown <= 0.f)
				{
					ChaseSnapBiteElapsed = 0.f;
				}
			}

			if (ChaseSnapBiteElapsed >= 0.f)
			{
				bChaseSnapBiteActive = true;
				if (ChaseSnapBiteElapsed < 0.14f)
				{
					const float CloseAlpha = FMath::Clamp(ChaseSnapBiteElapsed / 0.14f, 0.f, 1.f);
					SnapBiteJawDeg = FMath::InterpEaseIn(44.f, 4.f, CloseAlpha, 1.6f);
					SnapBiteUpperLiftDeg = FMath::InterpEaseIn(15.f, 2.f, CloseAlpha, 1.6f);
				}
				else if (ChaseSnapBiteElapsed < 0.20f)
				{
					SnapBiteJawDeg = 4.f;
					SnapBiteUpperLiftDeg = 2.f;
				}
				else
				{
					const float OpenAlpha = FMath::Clamp((ChaseSnapBiteElapsed - 0.20f) / 0.12f, 0.f, 1.f);
					SnapBiteJawDeg = FMath::InterpEaseOut(4.f, 44.f, OpenAlpha, 1.8f);
					SnapBiteUpperLiftDeg = FMath::InterpEaseOut(2.f, 15.f, OpenAlpha, 1.8f);
				}
			}
		}
		else
		{
			ChaseSnapBiteElapsed = -1.f;
		}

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
		float DesiredJawOpen = 1.5f + FMath::Max(0.f, FMath::Sin(IdleBreathTime)) * 1.5f;
		float DesiredArmSprintPumpAlpha = 0.f;
		float DesiredTailPitchBias = 2.f;
		float TailAmpDeg = bMoving ? 3.5f : 2.2f;
		float TailTipWiggleWeight = 0.f;
		bool bForceClosedJaw = false;
		bool bOverrideQuadHeadLook = false;
		bool bFastHeadResponse = false;

		// Helper: Top-down Attack Bite strike (0-0.18s rise + open jaw -> 0.18-0.36s snap downward into bite -> smooth recovery)
		auto ApplyTopDownBiteCurve = [&](const float Elapsed, const bool bRecoverToNeutral)
		{
			bFastHeadResponse = true;
			DesiredHeadRoll = 0.f;
			DesiredTailPitchBias = -10.f;
			TailAmpDeg = 3.2f;
			if (Elapsed < 0.18f)
			{
				const float RiseAlpha = FMath::SmoothStep(0.f, 0.18f, Elapsed);
				DesiredPitch = 7.f * RiseAlpha;
				DesiredSpinePitch = 8.f * RiseAlpha;
				DesiredNeckPitch = 22.f * RiseAlpha;
				DesiredHeadLevelCompPitch = 8.f * RiseAlpha;
				DesiredLungeX = -6.f * RiseAlpha;
				DesiredCrouch = -4.f * RiseAlpha;
				DesiredJawOpen = FMath::Lerp(12.f, 48.f, RiseAlpha);
				DesiredArmSprintPumpAlpha = 0.65f * RiseAlpha;
			}
			else if (Elapsed < 0.45f || !bRecoverToNeutral)
			{
				const float StrikeAlpha = FMath::SmoothStep(0.18f, 0.36f, Elapsed);
				const float ClampAlpha = FMath::SmoothStep(0.24f, 0.42f, Elapsed);
				DesiredPitch = FMath::Lerp(7.f, -18.f, StrikeAlpha);
				DesiredSpinePitch = FMath::Lerp(8.f, -26.f, StrikeAlpha);
				DesiredNeckPitch = FMath::Lerp(22.f, -26.f, StrikeAlpha);
				DesiredHeadLevelCompPitch = FMath::Lerp(8.f, -6.f, StrikeAlpha);
				DesiredLungeX = FMath::Lerp(-6.f, 32.f, StrikeAlpha);
				DesiredCrouch = FMath::Lerp(-4.f, -14.f, StrikeAlpha);
				DesiredJawOpen = FMath::Lerp(48.f, 16.f, ClampAlpha);
				DesiredArmSprintPumpAlpha = FMath::Lerp(0.65f, 0.95f, StrikeAlpha);
			}
			else
			{
				const float RecovAlpha = FMath::SmoothStep(0.45f, 1.35f, Elapsed);
				DesiredPitch = FMath::Lerp(-18.f, 0.f, RecovAlpha);
				DesiredSpinePitch = FMath::Lerp(-26.f, 0.f, RecovAlpha);
				DesiredNeckPitch = FMath::Lerp(-26.f, 0.f, RecovAlpha);
				DesiredHeadLevelCompPitch = FMath::Lerp(-6.f, 0.f, RecovAlpha);
				DesiredLungeX = FMath::Lerp(32.f, 0.f, RecovAlpha);
				DesiredCrouch = FMath::Lerp(-14.f, 0.f, RecovAlpha);
				DesiredJawOpen = FMath::Lerp(16.f, 6.f, RecovAlpha);
				DesiredArmSprintPumpAlpha = FMath::Lerp(0.95f, 0.f, RecovAlpha);
			}
		};

		// Helper: Lock head/eyes strictly onto a world-space target during deeper Bent-Down Camp/Ambush
		auto ApplyBentDownTargetLock = [&](const FVector& TargetWorld)
		{
			bForceClosedJaw = true;
			bOverrideQuadHeadLook = true;
			bFastHeadResponse = true;
			DesiredJawOpen = 0.f;
			DesiredHeadRoll = 0.f;
			// Continuous predatory cat-like tail wiggle/sway along def_c_tail1..9 while bent-down camping!
			TailAmpDeg = 10.5f;
			TailTipWiggleWeight = 1.15f;
			DesiredTailPitchBias = 16.f;

			FVector ResolvedTarget = TargetWorld;
			if (ResolvedTarget.IsNearlyZero())
			{
				if (const UWorld* World = GetWorld())
				{
					if (const APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(World, 0))
					{
						ResolvedTarget = PlayerPawn->GetActorLocation() + FVector(0.f, 0.f, 60.f);
					}
				}
			}

			if (!ResolvedTarget.IsNearlyZero())
			{
				FVector HeadOrigin = GetActorLocation() + GetActorForwardVector() * 115.f + FVector(0.f, 0.f, 35.f);
				if (IndoraptorPoseableMesh && IndoraptorPoseableMesh->GetBoneIndex(TEXT("def_c_head_joint_071")) != INDEX_NONE)
				{
					const FVector BoneHeadWorld = IndoraptorPoseableMesh->GetSocketLocation(TEXT("def_c_head_joint_071"));
					if (!BoneHeadWorld.IsNearlyZero())
					{
						HeadOrigin = BoneHeadWorld;
					}
				}
				const FVector ToTarget = ResolvedTarget - HeadOrigin;
				const FVector LocalDir = GetActorTransform().InverseTransformVectorNoScale(ToTarget).GetSafeNormal();
				if (!LocalDir.IsNearlyZero())
				{
					const float LookYawDeg = FMath::Clamp(FMath::RadiansToDegrees(FMath::Atan2(LocalDir.Y, LocalDir.X)), -75.f, 75.f);
					const float LookPitchDeg = FMath::Clamp(FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(LocalDir.Z, -1.f, 1.f))), -20.f, 50.f);
					DesiredNeckYaw = LookYawDeg;
					// Compensate deeper bent-down camp pitch (-27 body, -34 spine) so eyes lock directly onto player
					DesiredNeckPitch = 34.f + LookPitchDeg * 0.55f;
					DesiredHeadLevelCompPitch = 27.f + LookPitchDeg * 0.45f;
					return;
				}
			}

			DesiredNeckYaw = 0.f;
			DesiredNeckPitch = 36.f;
			DesiredHeadLevelCompPitch = 28.f;
		};

		if (bShowcaseMode)
		{
			switch (ActiveShowcaseAction)
			{
			case 1: // Quadruped Patrol
				DesiredNeckYaw = FMath::Sin(IdleBreathTime * 0.55f) * 24.f;
				DesiredHeadRoll = FMath::Sin(IdleBreathTime * 0.42f) * 8.f;
				TailAmpDeg = 3.0f;
				break;

			case 2: // Biped Patrol (lower hunched predatory posture)
				DesiredPitch = -7.f;
				DesiredSpinePitch = -14.f;
				DesiredNeckPitch = -6.f;
				DesiredHeadLevelCompPitch = 10.f;
				DesiredNeckYaw = FMath::Sin(IdleBreathTime * 0.55f) * 26.f;
				DesiredHeadRoll = FMath::Sin(IdleBreathTime * 0.45f) * 10.f;
				TailAmpDeg = 3.2f;
				break;

			case 3: // Biped Chase Run (stable physics-grounded sprint, head up, mostly closed mouth between vocalizations!)
			{
				const float SmoothRunWave = 0.5f - 0.5f * FMath::Cos(2.f * GaitCycleTime);
				DesiredPitch = -11.f - (bMoving ? SmoothRunWave * 1.2f : 0.f);
				DesiredCrouch = -10.f;
				DesiredSpinePitch = -22.f;
				DesiredNeckPitch = 14.f;
				DesiredHeadLevelCompPitch = 22.f;
				DesiredHeadRoll = 0.f;
				DesiredJawOpen = 2.5f + FMath::Max(0.f, FMath::Sin(IdleBreathTime * 1.8f)) * 2.0f;
				DesiredArmSprintPumpAlpha = 1.0f;
				DesiredTailPitchBias = -10.f;
				TailAmpDeg = 3.0f;
				break;
			}

			case 4: // Attack Top-Down Bite Lunge
				ApplyTopDownBiteCurve(ShowcaseActionElapsed, true);
				break;

			case 5: // Search Multi-Axis Scan + Growl
				DesiredNeckYaw = FMath::Sin(ShowcaseActionElapsed * 1.7f) * 48.f;
				DesiredNeckPitch = 28.f + FMath::Sin(ShowcaseActionElapsed * 1.2f + 0.7f) * 18.f;
				DesiredHeadRoll = FMath::Sin(ShowcaseActionElapsed * 1.0f) * 14.f;
				DesiredJawOpen = 8.f;
				TailAmpDeg = 3.0f;
				break;

			case 6: // SneakAttack Stalk + Jumpscare (head strictly level Roll = 0 so open mouth is fierce & aligned)
				DesiredHeadRoll = 0.f;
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

			case 7: // Roar Scream / Screech (1.85s envelope: rise 0-0.25s, hold 0.25-1.25s, smooth return 1.25-1.85s)
			{
				const float RoarEnv = EvaluateRoarEnvelope(ShowcaseActionElapsed);
				DesiredPitch = 6.f * RoarEnv;
				DesiredSpinePitch = 12.f * RoarEnv;
				DesiredNeckPitch = 16.f * RoarEnv;
				DesiredHeadRoll = FMath::Sin(ShowcaseActionElapsed * 8.f) * 6.f * RoarEnv;
				DesiredJawOpen = FMath::Lerp(4.f, 44.f, RoarEnv);
				DesiredTailPitchBias = FMath::Lerp(2.f, -8.f, RoarEnv);
				TailAmpDeg = FMath::Lerp(2.2f, 3.5f, RoarEnv);
				break;
			}

			case 8: // Curious Head-Tilt (~31 deg alternating) + Alert Upward Tail (no sideways wag!)
				DesiredHeadRoll = FMath::IsNearlyZero(TargetHeadRoll) ? (SuspiciousTiltSign * 31.f) : TargetHeadRoll;
				DesiredNeckYaw = FMath::Sin(ShowcaseActionElapsed * 1.0f) * 10.f;
				DesiredJawOpen = 9.f;
				DesiredTailPitchBias = -14.f;
				TailAmpDeg = 1.5f;
				TailTipWiggleWeight = 0.f;
				break;

			case 9: // Bend Down Ambush Lock-On (mouth completely closed, eyes locked on player!)
				ApplyBentDownTargetLock(FVector::ZeroVector);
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

			case 11: // Glass-Door Slam + Immediate Disappointed Head Shake (driven by GlassSlamTimer & DisappointedShakeTimer below)
				TailAmpDeg = 2.8f;
				break;

			default:
				break;
			}
		}
		else if (bCaptureTriggered)
		{
			// Bulletproof face-to-face jumpscare:
			// Keep yaw locked 100% straight at the Player and zero pullback so player NEVER sees tail or belly!
			if (const UWorld* World = GetWorld())
			{
				if (const APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(World, 0))
				{
					const FVector ToPlayerDir = (PlayerPawn->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
					if (!ToPlayerDir.IsNearlyZero())
					{
						SetActorRotation(FRotator(0.f, ToPlayerDir.Rotation().Yaw, 0.f));
					}
				}
			}

			// 0.00-0.45s: fling both upper/lower jaws wide open (52 deg + upward skull lift) & lunge head straight toward player camera
			// 0.45-0.65s: violent snap-bite shut
			bFastHeadResponse = true;
			DesiredHeadRoll = 0.f;
			DesiredNeckYaw = 0.f;
			DesiredYaw = 0.f;
			DesiredTailPitchBias = -12.f;
			TailAmpDeg = 3.5f;
			const float Scale238 = IndoraptorMeshScale / 0.86f;

			if (CaptureElapsed < 0.45f)
			{
				const float OpenAlpha = FMath::SmoothStep(0.f, 0.20f, CaptureElapsed);
				const float LungeAlpha = FMath::SmoothStep(0.f, 0.45f, CaptureElapsed);
				DesiredCrouch = FMath::Lerp(-8.f, -18.f, LungeAlpha) * Scale238;
				DesiredPitch = FMath::Lerp(-6.f, -14.f, LungeAlpha);
				DesiredSpinePitch = FMath::Lerp(-10.f, -22.f, LungeAlpha);
				DesiredNeckPitch = FMath::Lerp(6.f, -14.f, LungeAlpha);
				DesiredHeadLevelCompPitch = FMath::Lerp(8.f, 12.f, OpenAlpha); // Balanced 45/55 upper+lower jaw split handles skull lift automatically!
				DesiredLungeX = FMath::Lerp(4.f, 42.f, LungeAlpha);
				DesiredJawOpen = FMath::Lerp(28.f, 52.f, OpenAlpha);            // Wide 52 deg lower jaw drop
				DesiredArmSprintPumpAlpha = FMath::Lerp(0.75f, 1.0f, LungeAlpha);
			}
			else if (CaptureElapsed < 0.65f)
			{
				const float BiteAlpha = FMath::SmoothStep(0.45f, 0.65f, CaptureElapsed);
				DesiredCrouch = -18.f * Scale238;
				DesiredPitch = FMath::Lerp(-14.f, -18.f, BiteAlpha);
				DesiredSpinePitch = FMath::Lerp(-22.f, -26.f, BiteAlpha);
				DesiredNeckPitch = FMath::Lerp(-14.f, -22.f, BiteAlpha);
				DesiredHeadLevelCompPitch = FMath::Lerp(26.f, -4.f, BiteAlpha);
				DesiredLungeX = FMath::Lerp(42.f, 52.f, BiteAlpha);
				DesiredJawOpen = FMath::Lerp(52.f, 4.f, BiteAlpha);             // Violent snap-bite shut
				DesiredArmSprintPumpAlpha = 1.0f;
			}
			else
			{
				DesiredCrouch = -18.f * Scale238;
				DesiredPitch = -18.f;
				DesiredSpinePitch = -26.f;
				DesiredNeckPitch = -22.f;
				DesiredHeadLevelCompPitch = -4.f;
				DesiredLungeX = 52.f;
				DesiredJawOpen = 4.f + FMath::Sin(CaptureElapsed * 28.f) * 1.5f;
				DesiredArmSprintPumpAlpha = 1.0f;
			}
		}
		else if (bIsBentDownCamping)
		{
			ApplyBentDownTargetLock(BentDownLookTarget);
		}
		else if (bIsChaseTelegraphing)
		{
			DesiredCrouch = -22.f;
			DesiredPitch = -11.f;
			DesiredSpinePitch = -18.f;
			DesiredNeckPitch = -14.f;
			DesiredHeadLevelCompPitch = 14.f;
			DesiredHeadRoll = 0.f;
			DesiredJawOpen = 36.f;
			DesiredArmSprintPumpAlpha = 0.75f;
			DesiredTailPitchBias = -8.f;
			TailAmpDeg = 3.5f;
		}
		else if (bChasing)
		{
			// Physics-grounded stable bipedal sprint: smooth weighted body beneath a steady predator head locked onto player,
			// mostly closed/slightly parted mouth (2.5-4.5 deg) between sound-triggered vocalizations & organic 2-3s snarls!
			const float SmoothRunWave = 0.5f - 0.5f * FMath::Cos(2.f * GaitCycleTime);
			DesiredPitch = -11.f - (bMoving ? SmoothRunWave * 1.2f : 0.f);
			DesiredCrouch = -10.f;
			DesiredSpinePitch = -22.f;
			DesiredNeckPitch = 14.f;
			DesiredHeadLevelCompPitch = 22.f;
			DesiredHeadRoll = 0.f;

			// Lock gaze/eyes directly onto the player while chasing
			if (const UWorld* World = GetWorld())
			{
				if (const APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(World, 0))
				{
					FVector HeadOrigin = GetActorLocation() + GetActorForwardVector() * 115.f + FVector(0.f, 0.f, 130.f);
					if (IndoraptorPoseableMesh && IndoraptorPoseableMesh->GetBoneIndex(TEXT("def_c_head_joint_071")) != INDEX_NONE)
					{
						const FVector BoneHeadWorld = IndoraptorPoseableMesh->GetSocketLocation(TEXT("def_c_head_joint_071"));
						if (!BoneHeadWorld.IsNearlyZero())
						{
							HeadOrigin = BoneHeadWorld;
						}
					}
					const FVector TargetEyePos = PlayerPawn->GetActorLocation() + FVector(0.f, 0.f, 60.f);
					const FVector LocalDir = GetActorTransform().InverseTransformVectorNoScale(TargetEyePos - HeadOrigin).GetSafeNormal();
					if (!LocalDir.IsNearlyZero() && LocalDir.X > 0.1f)
					{
						const float LookYawDeg = FMath::Clamp(FMath::RadiansToDegrees(FMath::Atan2(LocalDir.Y, LocalDir.X)), -38.f, 38.f);
						const float LookPitchDeg = FMath::Clamp(FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(LocalDir.Z, -1.f, 1.f))), -8.f, 22.f);
						DesiredNeckYaw = LookYawDeg;
						DesiredNeckPitch = 14.f + LookPitchDeg * 0.55f;
						DesiredHeadLevelCompPitch = 22.f + LookPitchDeg * 0.45f;
					}
				}
			}

			DesiredJawOpen = 2.5f + FMath::Max(0.f, FMath::Sin(IdleBreathTime * 1.8f)) * 2.0f;
			DesiredArmSprintPumpAlpha = 1.0f;
			DesiredTailPitchBias = -10.f;
			TailAmpDeg = 3.0f;
		}
		else if (State == EPSRaptorState::SneakAttack || State == EPSRaptorState::StalkAmbush)
		{
			// Keep head level/un-tilted (Roll = 0) during SneakAttack lunge so open mouth is fierce & aligned
			DesiredHeadRoll = 0.f;
			DesiredJawOpen = 6.f;
			DesiredTailPitchBias = -3.f;
			TailAmpDeg = 2.0f;
		}
		else if (State == EPSRaptorState::SuspiciousLockOn)
		{
			DesiredHeadRoll = FMath::IsNearlyZero(TargetHeadRoll) ? (SuspiciousTiltSign * 31.f) : TargetHeadRoll;
			DesiredJawOpen = 10.f + FMath::Sin(IdleBreathTime * 2.5f) * 2.f;
			// Alert upward tail instead of sideways wag!
			DesiredTailPitchBias = -14.f;
			TailAmpDeg = 1.5f;
			TailTipWiggleWeight = 0.f;
		}
		else if (State == EPSRaptorState::Search)
		{
			// Intensive multi-axis head scanning (wide left/right + up/down sweeps) + occasional stationary 2-legged stand-up scan
			const bool bAIHasExplicitHeadYaw = !FMath::IsNearlyZero(TargetHeadYaw, 0.5f);
			DesiredNeckYaw = (bAIHasExplicitHeadYaw ? TargetHeadYaw : (FMath::Sin(IdleBreathTime * 0.85f) * 48.f)) + TurnLeadYaw * 0.4f;
			DesiredNeckPitch = FMath::Sin(IdleBreathTime * 0.62f + 0.7f) * 18.f;
			DesiredHeadRoll = FMath::IsNearlyZero(TargetHeadRoll)
				? (FMath::Sin(IdleBreathTime * 0.52f) * 14.f)
				: TargetHeadRoll;
			DesiredJawOpen = 6.5f + FMath::Max(0.f, FMath::Sin(IdleBreathTime * 2.f)) * 2.0f;
			DesiredTailPitchBias = 1.f;
			// Expressive organic tail sway & tip wiggle while actively Searching
			TailAmpDeg = 6.8f;
			TailTipWiggleWeight = 0.70f;

			if (bSearchStandingScan && !bWantQuadruped)
			{
				DesiredCrouch = 4.f;
				DesiredPitch = 5.f;
				DesiredSpinePitch = 10.f;
				DesiredNeckPitch += 10.f;
				DesiredTailPitchBias = -6.f;
			}
		}
		else if (State == EPSRaptorState::Investigate)
		{
			DesiredNeckYaw = TargetHeadYaw + TurnLeadYaw * 0.4f;
			DesiredHeadRoll = FMath::IsNearlyZero(TargetHeadRoll)
				? (FMath::Sin(IdleBreathTime * 0.65f) * 16.f)
				: TargetHeadRoll;
			DesiredJawOpen = 7.f + FMath::Max(0.f, FMath::Sin(IdleBreathTime * 2.f)) * 2.5f;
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
				// Hunched predatory bipedal posture (reverted straightened back)
				DesiredCrouch = -4.f;
				DesiredPitch = -6.f;
				DesiredSpinePitch = -12.f;
				DesiredNeckPitch = -4.f + FMath::Sin(IdleBreathTime * 3.2f) * 3.f;
				DesiredHeadLevelCompPitch = 10.f;
				DesiredJawOpen = 5.5f + FMath::Max(0.f, FMath::Sin(IdleBreathTime * 3.2f)) * 2.0f;
				DesiredTailPitchBias = -4.f;
			}
		}

		// In-game 1.85s Roar envelope (e.g. TriggerAmbientRoar) — rises 0-0.25s, holds 0.25-1.25s, returns smoothly 1.25-1.85s
		if (!bShowcaseMode && RoarPoseTimer > 0.f && !IsFlinching() && !bCaptureTriggered && !bIsBentDownCamping)
		{
			const float RoarElapsed = RoarPoseDuration - RoarPoseTimer;
			const float RoarEnv = EvaluateRoarEnvelope(RoarElapsed);
			if (RoarEnv > 0.001f)
			{
				DesiredPitch = FMath::Lerp(DesiredPitch, 6.f, RoarEnv);
				DesiredSpinePitch = FMath::Lerp(DesiredSpinePitch, 12.f, RoarEnv);
				DesiredNeckPitch = FMath::Lerp(DesiredNeckPitch, 16.f, RoarEnv);
				DesiredHeadRoll = FMath::Lerp(DesiredHeadRoll, FMath::Sin(RoarElapsed * 8.f) * 6.f, RoarEnv);
				DesiredJawOpen = FMath::Max(DesiredJawOpen, FMath::Lerp(4.f, 44.f, RoarEnv));
				DesiredTailPitchBias = FMath::Lerp(DesiredTailPitchBias, -8.f, RoarEnv);
			}
		}

		// 3-phase Charge-Slam animation (0.00-0.45s Wind-Up Coil -> 0.45-0.85s Charge & Impact -> 0.85-1.80s Recoil & Disappointed Shake)
		if (GlassSlamTimer > 0.f && GlassSlamDuration > KINDA_SMALL_NUMBER)
		{
			bFastHeadResponse = true;
			const float SlamElapsed = GlassSlamDuration - GlassSlamTimer;
			if (SlamElapsed < 0.45f)
			{
				// Phase 1: Wind-Up Step Back (0.00-0.45s) — coil low while backing away from the glass
				const float CoilAlpha = FMath::SmoothStep(0.f, 0.45f, SlamElapsed);
				DesiredCrouch = FMath::Lerp(DesiredCrouch, -24.f, CoilAlpha);
				DesiredLungeX = FMath::Lerp(0.f, -12.f, CoilAlpha);
				DesiredPitch = FMath::Lerp(0.f, -10.f, CoilAlpha);
				DesiredSpinePitch = FMath::Lerp(0.f, -16.f, CoilAlpha);
				DesiredNeckPitch = FMath::Lerp(0.f, 14.f, CoilAlpha);
				DesiredHeadLevelCompPitch = FMath::Lerp(0.f, 12.f, CoilAlpha);
				DesiredHeadRoll = 0.f;
				DesiredJawOpen = FMath::Lerp(6.f, 16.f, CoilAlpha);
				DesiredArmSprintPumpAlpha = 0.65f * CoilAlpha;
				DesiredTailPitchBias = -8.f;
			}
			else if (SlamElapsed < 0.85f)
			{
				// Phase 2: Charge & Impact (0.45-0.85s) — aggressive forward lunge strictly guarded by ComputeForwardWallPullback
				const float ChargeAlpha = FMath::SmoothStep(0.45f, 0.78f, SlamElapsed);
				const float ShockAlpha = (SlamElapsed >= 0.78f) ? FMath::SmoothStep(0.78f, 0.85f, SlamElapsed) : 0.f;
				DesiredCrouch = FMath::Lerp(-24.f, -14.f, ChargeAlpha);
				DesiredLungeX = FMath::Lerp(-12.f, 18.f, ChargeAlpha) - 6.f * ShockAlpha;
				DesiredPitch = FMath::Lerp(-10.f, -14.f, ChargeAlpha) + 6.f * ShockAlpha;
				DesiredSpinePitch = FMath::Lerp(-16.f, -22.f, ChargeAlpha) + 8.f * ShockAlpha;
				DesiredNeckPitch = FMath::Lerp(14.f, -12.f, ChargeAlpha) + 6.f * ShockAlpha;
				DesiredHeadLevelCompPitch = FMath::Lerp(12.f, 14.f, ChargeAlpha);
				DesiredHeadRoll = 0.f;
				DesiredJawOpen = FMath::Lerp(16.f, 22.f, ChargeAlpha);
				DesiredArmSprintPumpAlpha = FMath::Lerp(0.65f, 1.0f, ChargeAlpha);
				DesiredTailPitchBias = -10.f;
			}
			else
			{
				// Phase 3: Recoil & Disappointed Shake (0.85-1.80s) — step back ~90 cm, settle upright, 2-shake head shake
				const float RecoilAlpha = FMath::SmoothStep(0.85f, 1.15f, SlamElapsed);
				const float SettleAlpha = FMath::SmoothStep(1.15f, GlassSlamDuration, SlamElapsed);
				DesiredCrouch = FMath::Lerp(-14.f, 0.f, RecoilAlpha);
				DesiredLungeX = FMath::Lerp(12.f, -10.f, RecoilAlpha) * (1.f - SettleAlpha);
				DesiredPitch = FMath::Lerp(-8.f, 2.f, RecoilAlpha) * (1.f - SettleAlpha);
				DesiredSpinePitch = FMath::Lerp(-14.f, 2.f, RecoilAlpha) * (1.f - SettleAlpha);
				DesiredNeckPitch = FMath::Lerp(-6.f, 0.f, RecoilAlpha);
				DesiredHeadLevelCompPitch = FMath::Lerp(14.f, 0.f, RecoilAlpha);
				DesiredHeadRoll = 0.f;
				DesiredJawOpen = FMath::Lerp(22.f, 5.f, RecoilAlpha);
				DesiredArmSprintPumpAlpha = FMath::Lerp(1.0f, 0.f, RecoilAlpha);
				DesiredTailPitchBias = FMath::Lerp(-10.f, 1.f, RecoilAlpha);
			}
		}

		// Apply hunched predatory 4-legged posture (reverted straightened back) — and noticeably deeper crouch during Bent-Down Camping!
		if (CurrentCrouchStalkAlpha > 0.01f)
		{
			const float QuadDropCm = (bBentDownCampActive ? 66.f : 48.f) * (IndoraptorMeshScale / 0.95f);
			const float QuadBodyPitch = bBentDownCampActive ? -27.f : -21.f;
			const float QuadSpinePitch = bBentDownCampActive ? -34.f : -26.f;
			DesiredCrouch = FMath::Lerp(DesiredCrouch, -QuadDropCm, CurrentCrouchStalkAlpha);
			DesiredPitch = FMath::Lerp(DesiredPitch, QuadBodyPitch, CurrentCrouchStalkAlpha);
			DesiredSpinePitch = FMath::Lerp(DesiredSpinePitch, QuadSpinePitch, CurrentCrouchStalkAlpha);
			// Preserve alert upward tail during Curious/SuspiciousLockOn and deeper camp tail bias during Bent-Down Camp!
			if (!bCuriousTailMode && !bBentDownCampActive)
			{
				DesiredTailPitchBias = FMath::Lerp(DesiredTailPitchBias, 12.f, CurrentCrouchStalkAlpha);
			}
			if (!bOverrideQuadHeadLook)
			{
				const float QuadNeckPitch = (State == EPSRaptorState::Search || (bShowcaseMode && ActiveShowcaseAction == 5))
					? (24.f + FMath::Sin((bShowcaseMode ? ShowcaseActionElapsed : IdleBreathTime * 0.62f) + 0.7f) * 14.f)
					: 26.f;
				const float QuadHeadComp = 24.f;
				DesiredNeckPitch = FMath::Lerp(DesiredNeckPitch, QuadNeckPitch, CurrentCrouchStalkAlpha);
				DesiredHeadLevelCompPitch = FMath::Lerp(DesiredHeadLevelCompPitch, QuadHeadComp, CurrentCrouchStalkAlpha);
			}
		}

		// Fast, tight 2-shake horizontal disappointed head shake (left -> right -> left over ~0.8s)
		if (DisappointedShakeTimer > 0.f && DisappointedShakeDuration > KINDA_SMALL_NUMBER)
		{
			bFastHeadResponse = true;
			const float Progress = 1.f - FMath::Clamp(DisappointedShakeTimer / DisappointedShakeDuration, 0.f, 1.f);
			const float Envelope = FMath::Sin(PI * Progress);
			// -Sin(3*PI*Progress): left (-1) -> right (+1) -> left (-1) -> center (0)
			const float ShakeWave = -FMath::Sin(Progress * 3.0f * PI);
			DesiredNeckYaw = ShakeWave * 24.f * Envelope;
			DesiredHeadRoll = -4.f * ShakeWave * Envelope;
			DesiredNeckPitch -= 3.f * Envelope;
		}

		// Sound-synced wide-open mouth (Call/Hiss/Scream/Screech) + organic 2-3s snarl every 9-16s (suppressed when jaw is forced closed!)
		if (!bForceClosedJaw)
		{
			if (VocalMouthTimer > 0.f && VocalMouthDuration > KINDA_SMALL_NUMBER)
			{
				const float Progress = 1.f - FMath::Clamp(VocalMouthTimer / VocalMouthDuration, 0.f, 1.f);
				float VocalEnv = 1.f;
				if (Progress < 0.15f)
				{
					VocalEnv = FMath::SmoothStep(0.f, 0.15f, Progress);
				}
				else if (Progress > 0.70f)
				{
					VocalEnv = 1.f - FMath::SmoothStep(0.70f, 1.f, Progress);
				}
				DesiredJawOpen = FMath::Max(DesiredJawOpen, VocalMouthTargetDeg * VocalEnv);
			}

			if (JawRoarBurstTimer > 0.f && JawRoarBurstDuration > KINDA_SMALL_NUMBER)
			{
				const float BurstProgress = 1.f - FMath::Clamp(JawRoarBurstTimer / JawRoarBurstDuration, 0.f, 1.f);
				const float RoarEnvelope = FMath::Pow(FMath::Sin(PI * BurstProgress), 0.65f);
				DesiredJawOpen = FMath::Max(DesiredJawOpen, FMath::Lerp(10.f, 46.f, RoarEnvelope));
			}

			if (VocalJawPulseTimer > 0.f)
			{
				const float AmbientEnv = FMath::Sin(PI * FMath::Clamp(VocalJawPulseTimer / 0.85f, 0.f, 1.f));
				DesiredJawOpen = FMath::Max(DesiredJawOpen, 22.f * AmbientEnv);
			}

			if (OrganicJawClickDeg > 0.01f)
			{
				DesiredJawOpen = FMath::Max(DesiredJawOpen, 2.f + OrganicJawClickDeg);
			}
		}
		else
		{
			DesiredJawOpen = 0.f;
		}

		if (bMoving)
		{
			// Very subtle left/right stride lean during Chase/fast sprint (±1.4 deg, zero shakiness!)
			const float StrideRollAmp = bChasing ? 1.4f : FMath::Lerp(1.0f, 1.4f, SprintAlpha);
			const float StrideYawAmp = bChasing ? 0.9f : FMath::Lerp(1.0f, 0.9f, SprintAlpha);
			DesiredRoll += FMath::Sin(GaitCycleTime) * StrideRollAmp;
			DesiredYaw += FMath::Cos(GaitCycleTime) * StrideYawAmp;
		}

		// Clamp running DesiredRoll to [-2.8, +2.8] deg
		if (bChasing || SprintAlpha > 0.35f)
		{
			DesiredRoll = FMath::Clamp(DesiredRoll, -2.8f, 2.8f);
		}

		// Permanent Forward Wall-Clip Sweep (14-ray multi-height fan up to -135 cm) & Lateral Wall Head-Yaw Clamp
		// Disabled during face-to-face jumpscare capture so CurrentWallPullbackX stays strictly 0.f!
		if (bCaptureTriggered)
		{
			CurrentWallPullbackX = 0.f;
		}
		else
		{
			const float TargetWallPullbackX = ComputeForwardWallPullback();
			const float PullbackInterpSpeed = (TargetWallPullbackX < CurrentWallPullbackX) ? 28.f : 8.f;
			CurrentWallPullbackX = FMath::FInterpTo(CurrentWallPullbackX, TargetWallPullbackX, DeltaTime, PullbackInterpSpeed);
		}

		float MinSafeHeadYaw = -70.f;
		float MaxSafeHeadYaw = 70.f;
		ComputeLateralWallYawLimits(MinSafeHeadYaw, MaxSafeHeadYaw);
		PatrolLookTargetYaw = FMath::Clamp(PatrolLookTargetYaw, MinSafeHeadYaw, MaxSafeHeadYaw);
		DesiredNeckYaw = FMath::Clamp(DesiredNeckYaw, MinSafeHeadYaw, MaxSafeHeadYaw);

		const float HeadInterpSpeed = bFastHeadResponse ? 20.f : 5.5f;
		const float BodyPitchInterpSpeed = bFastHeadResponse ? 14.f : 6.0f;
		const float HeadRollInterpSpeed = bFastHeadResponse ? 14.f : (bCuriousTailMode ? 3.5f : 5.0f);

		CurrentCrouchOffset = FMath::FInterpTo(CurrentCrouchOffset, DesiredCrouch, DeltaTime, 5.5f);
		CurrentBodyPitch = FMath::FInterpTo(CurrentBodyPitch, DesiredPitch, DeltaTime, BodyPitchInterpSpeed);
		CurrentBodyRoll = FMath::FInterpTo(CurrentBodyRoll, DesiredRoll, DeltaTime, 8.0f);
		if (bChasing || SprintAlpha > 0.35f)
		{
			CurrentBodyRoll = FMath::Clamp(CurrentBodyRoll, -2.8f, 2.8f);
		}
		CurrentBodyYaw = FMath::FInterpTo(CurrentBodyYaw, DesiredYaw, DeltaTime, 6.0f);
		CurrentSpinePitch = FMath::FInterpTo(CurrentSpinePitch, DesiredSpinePitch, DeltaTime, BodyPitchInterpSpeed);
		CurrentSpineYaw = FMath::FInterpTo(CurrentSpineYaw, DesiredSpineYaw, DeltaTime, 6.0f);
		CurrentHeadLevelCompPitch = FMath::FInterpTo(CurrentHeadLevelCompPitch, DesiredHeadLevelCompPitch, DeltaTime, HeadInterpSpeed);
		CurrentLungeOffset = FMath::FInterpTo(CurrentLungeOffset, DesiredLungeX, DeltaTime, 12.f);
		CurrentHeadRoll = FMath::FInterpTo(CurrentHeadRoll, DesiredHeadRoll, DeltaTime, HeadRollInterpSpeed);
		CurrentHeadYaw = FMath::FInterpTo(CurrentHeadYaw, DesiredNeckYaw, DeltaTime, HeadInterpSpeed);
		CurrentHeadPitch = FMath::FInterpTo(CurrentHeadPitch, DesiredNeckPitch, DeltaTime, HeadInterpSpeed);
		CurrentJawOpen = (bChaseSnapBiteActive || bCaptureTriggered)
			? DesiredJawOpen
			: FMath::FInterpTo(CurrentJawOpen, DesiredJawOpen, DeltaTime, bForceClosedJaw ? 18.f : 14.f);
		CurrentArmSprintPumpAlpha = FMath::FInterpTo(CurrentArmSprintPumpAlpha, DesiredArmSprintPumpAlpha, DeltaTime, 7.f);
		CurrentTailPitchBias = FMath::FInterpTo(CurrentTailPitchBias, DesiredTailPitchBias, DeltaTime, 5.f);

		// Smooth weighted sinusoidal foot-plant compression (-6.5 cm max, zero snappy jitter!)
		const float SmoothImpactWave = 0.5f - 0.5f * FMath::Cos(2.f * GaitCycleTime);
		const float ImpactAmp = (bChasing ? 6.5f : 3.5f) * (1.f - 0.45f * CurrentCrouchStalkAlpha);
		const float PelvisBounceZ = bMoving
			? (-SmoothImpactWave * ImpactAmp)
			: (FMath::Sin(IdleBreathTime) * 0.7f);
		// Subtle lateral weight shift synced with stable running lean
		const float LateralShiftY = bMoving
			? (FMath::Sin(GaitCycleTime) * (bChasing ? 0.8f : FMath::Lerp(1.0f, 0.8f, SprintAlpha)))
			: 0.f;
		const float RamKickX = (DoorRamPulseTimer > 0.f) ? FMath::Sin(DoorRamPulseTimer * 25.f) * 14.f : 0.f;

		// Clamp forward offset against wall pullback so snout, neck & torso NEVER clip through walls or closed doors
		const float RawForwardX = RamKickX + CurrentLungeOffset;
		const float ClampedForwardX = (CurrentWallPullbackX < -0.5f)
			? FMath::Min(RawForwardX, 0.f) + CurrentWallPullbackX
			: RawForwardX;

		// Compensate any UE capsule floor perch so IndoraptorPivot sits strictly flush on GroundZ (zero floating!)
		const float GroundDeltaZ = FMath::Clamp(GroundZ - (CurrLoc.Z - CapsuleHalfHeight), -25.f, 10.f);

		IndoraptorPivot->SetRelativeLocation(FVector(
			ClampedForwardX,
			LateralShiftY,
			-CapsuleHalfHeight + GroundDeltaZ + PelvisBounceZ + CurrentCrouchOffset));
		IndoraptorPivot->SetRelativeRotation(FRotator(CurrentBodyPitch, CurrentBodyYaw, CurrentBodyRoll));
		IndoraptorPivot->UpdateComponentToWorld();
		IndoraptorPoseableMesh->UpdateComponentToWorld();

		// Compute World-Space Stance Foot-Pinning & Swing Arc targets (JWE2 native foot width 30.5 cm)
		const FVector Forward2D = GetActorForwardVector().GetSafeNormal2D();
		const FVector Right2D = GetActorRightVector().GetSafeNormal2D();
		const float FootLateralOffset = 30.5f * IndoraptorMeshScale3D.Y;
		const float NeutralForward = -5.6f * IndoraptorMeshScale3D.X;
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
				// Trigger exact footstep audio on the exact frame each foot transitions to planted in Showcase mode
				if (bRightPlanted && !bPrevRightInStance)
				{
					OnFootPlant(true);
				}
				if (bLeftPlanted && !bPrevLeftInStance)
				{
					OnFootPlant(false);
				}
				bPrevRightInStance = bRightPlanted;
				bPrevLeftInStance = bLeftPlanted;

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
						// Foot just planted: lock exact world-space contact point strictly at GroundZ & fire exact-frame footstep audio!
						PinnedWorld = PredictedPlant;
						PinnedWorld.Z = GroundZ;
						OnFootPlant(SideSign > 0.f);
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
		// During Chase sprint, 100% counter-stabilize head roll so the steady predator head stays dead-locked onto target!
		Pose.HeadRollDeg = (bChasing && DisappointedShakeTimer <= 0.f) ? -CurrentBodyRoll : CurrentHeadRoll;
		Pose.JawOpenDeg = CurrentJawOpen;
		Pose.ArmSprintPumpAlpha = CurrentArmSprintPumpAlpha;
		Pose.RunStabilityAlpha = SprintAlpha;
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

	if (bIsChaseTelegraphing)
	{
		// Menacing crouch-windup pose: snout dipped low before the lunge
		DesiredPitch = -26.f;
	}
	else if (State == EPSRaptorState::Chase)
	{
		DesiredPitch = -10.f;
		DesiredRoll = 0.f;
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

	// Never capture while distracted inspecting a flare!
	if (const APSRaptorAIController* AI = Cast<APSRaptorAIController>(GetController()))
	{
		if (AI->IsInspectingFlare())
		{
			return;
		}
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
	// capsule center (+20 cm Z) AND head (+90 cm Z) to the player's chest (+35 cm Z).
	// Rejects capture if ANY solid wall, glass door, shutter, or closed slam door sits between them!
	const FVector PlayerChest = PlayerPawn->GetActorLocation() + FVector(0.f, 0.f, 35.f);
	const FVector CapsuleCenterStart = GetActorLocation() + FVector(0.f, 0.f, 20.f);
	const FVector HeadStart = GetActorLocation() + FVector(0.f, 0.f, 90.f);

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
			CaptureElapsed = 0.f;

			// 1. Immediately disable capsule collision between Raptor & Player so they NEVER push/clip through each other
			if (UCapsuleComponent* Capsule = GetCapsuleComponent())
			{
				Capsule->IgnoreActorWhenMoving(PlayerPawn, true);
				Capsule->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
			}
			if (ACharacter* PlayerCharBase = Cast<ACharacter>(PlayerPawn))
			{
				if (UCapsuleComponent* PlayerCap = PlayerCharBase->GetCapsuleComponent())
				{
					PlayerCap->IgnoreActorWhenMoving(this, true);
				}
				if (UCharacterMovementComponent* PlayerMove = PlayerCharBase->GetCharacterMovement())
				{
					PlayerMove->StopMovementImmediately();
					PlayerMove->Velocity = FVector::ZeroVector;
					PlayerMove->MaxAcceleration = 0.f;
					PlayerMove->DisableMovement();
				}
			}

			// 2. Immediately halt AI locomotion & zero Velocity & Acceleration on Raptor
			if (AController* Ctrl = GetController())
			{
				Ctrl->StopMovement();
			}
			if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
			{
				MoveComp->StopMovementImmediately();
				MoveComp->Velocity = FVector::ZeroVector;
				MoveComp->MaxWalkSpeed = 0.f;
				MoveComp->MaxAcceleration = 0.f;
			}

			// 3. Snap-position Raptor strictly 180 cm horizontally in front of Player along a clear floor-grounded vector,
			//    yaw facing 100% straight at Player, CurrentWallPullbackX = 0.f so player NEVER sees tail or belly!
			const FVector PlayerLoc = PlayerPawn->GetActorLocation();
			const float CapsuleHalfHeight = GetCapsuleComponent() ? GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 122.f;
			constexpr float StandOffDistCm = 180.f;

			FVector PrimaryDir = (GetActorLocation() - PlayerLoc).GetSafeNormal2D();
			FVector PlayerViewFwd = PlayerPawn->GetControlRotation().Vector().GetSafeNormal2D();
			if (PlayerViewFwd.IsNearlyZero())
			{
				PlayerViewFwd = PlayerPawn->GetActorForwardVector().GetSafeNormal2D();
			}
			if (PrimaryDir.IsNearlyZero())
			{
				PrimaryDir = PlayerViewFwd.IsNearlyZero() ? FVector(1.f, 0.f, 0.f) : PlayerViewFwd;
			}

			// Pick the clearest unobstructed 180 cm stand-off direction (preferring PrimaryDir)
			const FVector CandidateDirs[5] = {
				PrimaryDir,
				PlayerViewFwd,
				PrimaryDir.RotateAngleAxis(45.f, FVector::UpVector),
				PrimaryDir.RotateAngleAxis(-45.f, FVector::UpVector),
				-PrimaryDir
			};

			FCollisionQueryParams WallParams(SCENE_QUERY_STAT(RaptorCaptureStandOffWall), false, this);
			WallParams.AddIgnoredActor(PlayerPawn);
			FCollisionObjectQueryParams StaticObjParams;
			StaticObjParams.AddObjectTypesToQuery(ECC_WorldStatic);

			FVector ChosenDir = PrimaryDir;
			float ChosenDist = StandOffDistCm;
			float BestClearDist = -1.f;
			for (int32 i = 0; i < 5; ++i)
			{
				const FVector Dir = CandidateDirs[i].GetSafeNormal2D();
				if (Dir.IsNearlyZero())
				{
					continue;
				}
				const FVector RayStart = PlayerLoc + FVector(0.f, 0.f, 45.f);
				const FVector RayEnd = RayStart + Dir * (StandOffDistCm + 30.f);
				FHitResult WallHit;
				if (!World->LineTraceSingleByObjectType(WallHit, RayStart, RayEnd, StaticObjParams, WallParams))
				{
					ChosenDir = Dir;
					ChosenDist = StandOffDistCm;
					break;
				}
				const float ClearDist = FMath::Max(110.f, WallHit.Distance - 35.f);
				if (ClearDist > BestClearDist)
				{
					BestClearDist = ClearDist;
					ChosenDir = Dir;
					ChosenDist = FMath::Min(StandOffDistCm, ClearDist);
				}
			}

			FVector StandOffLoc(
				PlayerLoc.X + ChosenDir.X * ChosenDist,
				PlayerLoc.Y + ChosenDir.Y * ChosenDist,
				GetActorLocation().Z);

			// Floor-trace stand-off XY to exact GroundZ + CapsuleHalfHeight
			float StandOffGroundZ = ComputeGroundZ();
			{
				TArray<FHitResult> FloorHits;
				if (World->LineTraceMultiByObjectType(
					FloorHits,
					FVector(StandOffLoc.X, StandOffLoc.Y, PlayerLoc.Z + 120.f),
					FVector(StandOffLoc.X, StandOffLoc.Y, PlayerLoc.Z - 300.f),
					StaticObjParams,
					WallParams))
				{
					bool bFoundFloor = false;
					float BestFloorZ = -TNumericLimits<float>::Max();
					for (const FHitResult& FHit : FloorHits)
					{
						if (FHit.GetActor() && FHit.GetActor()->IsA<APawn>())
						{
							continue;
						}
						if (FHit.ImpactNormal.Z >= 0.65f && FHit.ImpactPoint.Z <= PlayerLoc.Z + 20.f)
						{
							if (!bFoundFloor || FHit.ImpactPoint.Z > BestFloorZ)
							{
								BestFloorZ = FHit.ImpactPoint.Z;
								bFoundFloor = true;
							}
						}
					}
					if (bFoundFloor)
					{
						StandOffGroundZ = BestFloorZ;
					}
				}
			}

			StandOffLoc.Z = StandOffGroundZ + CapsuleHalfHeight;
			SetActorLocation(StandOffLoc, false, nullptr, ETeleportType::TeleportPhysics);

			const FVector ToPlayerDir = (PlayerLoc - StandOffLoc).GetSafeNormal2D();
			if (!ToPlayerDir.IsNearlyZero())
			{
				SetActorRotation(FRotator(0.f, ToPlayerDir.Rotation().Yaw, 0.f), ETeleportType::TeleportPhysics);
			}

			// Clear any wall pullback, body twist, or crouch-stalking so jaws face camera 100% cleanly on frame 0
			CurrentWallPullbackX = 0.f;
			CurrentBodyYaw = 0.f;
			CurrentBodyRoll = 0.f;
			CurrentHeadYaw = 0.f;
			CurrentHeadRoll = 0.f;
			CurrentCrouchStalkAlpha = 0.f;
			bIsCrouchStalking = false;
			bIsBentDownCamping = false;
			PrevActorLocation = GetActorLocation();
			ResetFootTargets(StandOffGroundZ);
			if (IndoraptorPivot)
			{
				IndoraptorPivot->SetRelativeLocation(FVector(0.f, 0.f, -CapsuleHalfHeight));
				IndoraptorPivot->SetRelativeRotation(FRotator(-6.f, 0.f, 0.f));
				IndoraptorPivot->UpdateComponentToWorld();
				if (IndoraptorPoseableMesh)
				{
					IndoraptorPoseableMesh->UpdateComponentToWorld();
				}
			}

			if (BreathAudioComp && BreathAudioComp->IsPlaying())
			{
				BreathAudioComp->Stop();
			}

			const FVector JawAudioLoc = GetHeadAudioLocation();
			UPSAudioHelper::PlayRaptorSpatialSound(this, PSAudioPaths::SFX_Raptor_CaptureJumpScare, JawAudioLoc, 2.2f, 1.0f);
			UPSAudioHelper::PlaySound2D(this, PSAudioPaths::SFX_Raptor_CaptureJumpScare, 1.35f, 1.0f);
			UPSAudioHelper::PlayRaptorAttackHiss(this, JawAudioLoc, 1.85f);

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
	// Delegate flare handling cleanly to the AI controller's one-time Roar + Disappointed Head Shake distraction
	// (no legacy rapid sky-headshake flinch loop).
	LastFlinchSourceLocation = FlareLocation;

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

	// Keep the trace origin safely inside the scaled capsule at +90cm so overhead pipes/lintels never block sight.
	const FVector EyePos = bHasIndoraptorMesh
		? (GetActorLocation() + FVector(0.f, 0.f, 90.f))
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
		MoveComp->MaxWalkSpeed = ActivePatrolSpeed;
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
		ChaseSnapBiteElapsed = -1.f;
	}
	else
	{
		bIsCrouchStalking = false;
		bIsBentDownCamping = false;
		if (OldState != EPSRaptorState::Chase)
		{
			ChaseSnapBiteElapsed = -1.f;
			ChaseSnapBiteCooldown = FMath::FRandRange(1.1f, 1.5f);
		}
	}
	if (NewState != EPSRaptorState::Search)
	{
		bSearchStandingScan = false;
	}
	if (NewState == EPSRaptorState::Patrol)
	{
		ActivePatrolSpeed = PatrolSpeed;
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
		TargetHeadRoll = SuspiciousTiltSign * FMath::FRandRange(28.f, 34.f);
		CuriousTiltSwitchTimer = FMath::FRandRange(2.2f, 3.2f);
		if (EyeMat)
		{
			EyeMat->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.0f, 0.55f, 0.02f, 1.f));
			EyeMat->SetVectorParameterValue(TEXT("BaseColor"), FLinearColor(1.0f, 0.55f, 0.02f, 1.f));
		}
		EnsurePredatorEyeLensMaterial(28.0f);
		if (HissSound)
		{
			UGameplayStatics::PlaySoundAtLocation(this, HissSound, GetHeadAudioLocation(), FRotator::ZeroRotator, 1.85f, 1.0f, 0.0f, UPSAudioHelper::GetRaptorSpatialAttenuation());
			TriggerVocalMouthOpen(44.f, 1.15f);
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
		// Keep mid-Chase continuous vocals & breath loops suppressed (footsteps only),
		// but fire a loud engagement Spot vocal once at Chase entry so the player hears the lock-on cue!
		VocalJawPulseTimer = 0.f;
		JawRoarBurstTimer = 0.f;
		if (BreathAudioComp && BreathAudioComp->IsPlaying())
		{
			BreathAudioComp->FadeOut(0.15f, 0.f);
			LastAppliedBreathVolume = 0.f;
		}

		if (OldState != EPSRaptorState::Chase)
		{
			// Spot & Start Chase: play ONLY Raptor_Screech (never mix other growls/roars into chase-start cue)
			PlayChaseStartScreech();
		}

		if (EyeMat)
		{
			EyeMat->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.0f, 0.08f, 0.02f, 1.f));
			EyeMat->SetVectorParameterValue(TEXT("BaseColor"), FLinearColor(1.0f, 0.08f, 0.02f, 1.f));
		}
		EnsurePredatorEyeLensMaterial(32.0f);
		UE_LOG(LogTemp, Log, TEXT("[Raptor] Entering Chase (Raptor_Screech on start, footsteps-only mid-chase)!"));
	}
	else if (NewState == EPSRaptorState::Search || NewState == EPSRaptorState::Investigate)
	{
		if (EyeMat)
		{
			EyeMat->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.0f, 0.78f, 0.05f, 1.f));
			EyeMat->SetVectorParameterValue(TEXT("BaseColor"), FLinearColor(1.0f, 0.78f, 0.05f, 1.f));
		}
		EnsurePredatorEyeLensMaterial(28.0f);
		if (OldState != NewState)
		{
			UPSAudioHelper::PlayRandomRaptorSearchVocal(this, GetHeadAudioLocation(), 1.55f);
			TriggerVocalMouthOpen(24.f, 0.90f);
		}
	}
	else
	{
		if (EyeMat)
		{
			EyeMat->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.0f, 0.78f, 0.05f, 1.f));
			EyeMat->SetVectorParameterValue(TEXT("BaseColor"), FLinearColor(1.0f, 0.78f, 0.05f, 1.f));
		}
		EnsurePredatorEyeLensMaterial(28.0f);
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
		UGameplayStatics::PlaySoundAtLocation(this, DoorRamSound, GetActorLocation(), FRotator::ZeroRotator, 1.75f, 1.0f, 0.0f, UPSAudioHelper::GetRaptorSpatialAttenuation());
	}
	else
	{
		UPSAudioHelper::PlayRaptorSpatialSound(this, PSAudioPaths::SFX_Raptor_DoorRam, GetActorLocation(), 1.75f, FMath::FRandRange(0.92f, 1.06f));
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
