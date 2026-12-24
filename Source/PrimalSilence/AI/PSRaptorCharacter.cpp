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

	GetCapsuleComponent()->InitCapsuleSize(48.f, 118.f);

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
	// Pivot grounded at the bottom of the capsule (-118cm) in standard Actor space (+X Forward, +Y Right, +Z Up).
	const float CapsuleHalfHeight = GetCapsuleComponent() ? GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight() : 118.f;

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

	const EPSRaptorState CurrentState = GetCurrentState();
	UpdateProceduralAnimation(DeltaTime);
	UpdateAmbientVocalizations(DeltaTime, CurrentState);
	UpdateBreathAudio(CurrentState);
	CheckCaptureOverlap();
}

void APSRaptorCharacter::SetCrouchStalking(bool bInCrouchStalking)
{
	bIsCrouchStalking = bInCrouchStalking;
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
	const float CapsuleHalfHeight = GetCapsuleComponent() ? GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight() : 118.f;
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
	const float CapsuleHalfHeight = GetCapsuleComponent() ? GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight() : 118.f;
	const FVector FootOffset = GetActorRightVector() * (bIsRightFoot ? 26.f : -26.f) - FVector(0.f, 0.f, CapsuleHalfHeight);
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
	const float ChaseArmA = FMath::Clamp(Pose.ArmChaseAlpha, 0.f, 1.f);
	const float SplayA = FMath::Clamp(Pose.FingerSplayAlpha, 0.f, 1.f);
	const float SinGait = FMath::Sin(GaitRad);
	const float CosGait = FMath::Cos(GaitRad);
	const float BreathWave = FMath::Sin(IdleBreathTime);

	// 1. Pelvis weight shift & roll over the planted leg + turn banking
	const float PelvisPitch = -Pose.SpinePitchDeg * 0.16f - FMath::Sin(2.f * GaitRad + 0.5f) * 2.0f * StrideW;
	const float PelvisYaw = -CosGait * 6.0f * StrideW + Pose.SpineYawDeg * 0.2f;
	const float PelvisRoll = (-SinGait * 4.5f * StrideW) - Pose.TurnBankDeg * 0.45f;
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

	// 3. Dynamic 9-bone tail counterbalance wave
	static const FName TailBones[9] = {
		TEXT("tail-1_081"), TEXT("tail-2_082"), TEXT("tail-3_083"),
		TEXT("tail-4_084"), TEXT("tail-5_085"), TEXT("tail-6_086"),
		TEXT("tail-7_087"), TEXT("tail-8_088"), TEXT("tail-9_089")
	};
	for (int32 k = 0; k < 9; ++k)
	{
		const float SegPhase = Pose.TailWavePhaseRad - static_cast<float>(k) * 0.52f;
		const float SegWeight = 0.50f + 0.12f * static_cast<float>(k);
		const float SegYaw = FMath::Sin(SegPhase) * Pose.TailAmpDeg * SegWeight - Pose.TurnBankDeg * (0.14f + 0.03f * static_cast<float>(k));
		const float SegPitch = FMath::Cos(SegPhase * 0.5f) * (Pose.TailAmpDeg * 0.16f)
			- Pose.SpinePitchDeg * 0.07f
			+ Pose.TailPitchBiasDeg * (0.20f - 0.015f * static_cast<float>(k));
		SetBoneDelta(TailBones[k], SegPitch, SegYaw, 0.f);
	}

	// 4. Expressive Spine, Neck, Head & Jaw
	const float SpineCounterYaw = CosGait * 4.0f * StrideW + Pose.SpineYawDeg;
	const float SpineBankRoll = -Pose.TurnBankDeg * 0.12f;
	SetBoneDelta(TEXT("spine-lower_04"), Pose.SpinePitchDeg * 0.25f + BreathWave * 0.7f, SpineCounterYaw * 0.35f, SpineBankRoll);
	SetBoneDelta(TEXT("spine-middle-1_05"), Pose.SpinePitchDeg * 0.25f + BreathWave * 0.8f, SpineCounterYaw * 0.30f, SpineBankRoll);
	SetBoneDelta(TEXT("spine-middle-2_06"), Pose.SpinePitchDeg * 0.25f + BreathWave * 0.6f, SpineCounterYaw * 0.20f, SpineBankRoll);
	SetBoneDelta(TEXT("spine-upper_07"), Pose.SpinePitchDeg * 0.25f, SpineCounterYaw * 0.15f, SpineBankRoll * 0.5f);

	SetBoneDelta(TEXT("head-neck-lower_011"), Pose.NeckPitchDeg * 0.28f, Pose.NeckYawDeg * 0.18f, Pose.HeadRollDeg * 0.10f);
	SetBoneDelta(TEXT("head-neck-middle-1_012"), Pose.NeckPitchDeg * 0.24f, Pose.NeckYawDeg * 0.18f, Pose.HeadRollDeg * 0.15f);
	SetBoneDelta(TEXT("head-neck-middle-2_013"), Pose.NeckPitchDeg * 0.20f, Pose.NeckYawDeg * 0.16f, Pose.HeadRollDeg * 0.20f);
	SetBoneDelta(TEXT("head-neck-middle-3_014"), Pose.NeckPitchDeg * 0.14f, Pose.NeckYawDeg * 0.16f, Pose.HeadRollDeg * 0.20f);
	SetBoneDelta(TEXT("head-neck-upper_015"), Pose.NeckPitchDeg * 0.14f, Pose.NeckYawDeg * 0.32f, Pose.HeadRollDeg * 0.35f);

	// Jaw opens downward (-Pitch around +X axis)
	SetBoneDelta(TEXT("head-jaw_016"), -FMath::Clamp(Pose.JawOpenDeg, 0.f, 52.f), 0.f, 0.f);

	// 5. Intentional, Expressive Forearms & Splayed Claws (ZERO random fidget/flailing)
	//    - Patrol/Idle (ChaseArmA == 0): Predatory held-in posture (elbows flexed forward/up, never hanging limp)
	//    - Chase/Attack (ChaseArmA == 1): Reaching actively forward toward prey with wrists angled forward & wide-open splayed claws
	auto ApplyArmAndClawFK = [&](const FPSRaptorArmChainIndices& Arm, const bool bIsRight)
	{
		if (!Arm.bValid)
		{
			return;
		}
		const float SideSign = bIsRight ? 1.f : -1.f;
		const float ArmStrideOsc = (bIsRight ? -CosGait : CosGait) * FMath::Min(1.f, StrideW);

		// Held-in predatory patrol posture vs active forward-reaching chase posture
		const float ShPitch = FMath::Lerp(14.f + ArmStrideOsc * 7.f, 46.f + ArmStrideOsc * 14.f, ChaseArmA);
		const float ShYaw = SideSign * FMath::Lerp(-6.f, -12.f, ChaseArmA);
		const float ShRoll = SideSign * FMath::Lerp(6.f, 12.f, ChaseArmA);

		const float ElbPitch = FMath::Lerp(54.f + BreathWave * 1.5f, 36.f + FMath::Max(0.f, ArmStrideOsc) * 10.f, ChaseArmA);
		const float WrPitch = FMath::Lerp(-16.f, 16.f, ChaseArmA);
		const float WrRoll = SideSign * FMath::Lerp(-10.f, 14.f, ChaseArmA);

		SetBoneDeltaByIdx(Arm.Shoulder2, ShPitch, ShYaw, ShRoll);
		SetBoneDeltaByIdx(Arm.Elbow, ElbPitch, 0.f, 0.f);
		SetBoneDeltaByIdx(Arm.Wrist, WrPitch, 0.f, WrRoll);

		// Splay all 4 fingers/claws wide open when chasing/attacking; lightly poised when patrolling
		// Digits: 0 = thumb (inner/medial), 1 = index, 2 = middle, 3 = outer/pinky (lateral)
		static const float FingerSpreadYaw[4] = { 26.f, 10.f, -10.f, -26.f };
		static const float FingerSpreadRoll[4] = { 16.f, 6.f, -6.f, -16.f };
		for (int32 f = 0; f < 4; ++f)
		{
			const float SpreadYaw = SideSign * FingerSpreadYaw[f] * SplayA;
			const float SpreadRoll = SideSign * FingerSpreadRoll[f] * SplayA;
			// Extend proximal phalanx upward (+Pitch) to open the hand wide, while hooking the claw tips (-Pitch)
			const float ProxPitch = FMath::Lerp(-8.f, 24.f, SplayA);
			const float MidPitch = FMath::Lerp(-14.f, 8.f, SplayA);
			const float TipPitch = FMath::Lerp(-18.f, -14.f, SplayA);

			SetBoneDeltaByIdx(Arm.Palms[f], ProxPitch * 0.35f, SpreadYaw * 0.55f, SpreadRoll * 0.4f);
			SetBoneDeltaByIdx(Arm.Finger1[f], ProxPitch, SpreadYaw * 0.75f, SpreadRoll * 0.6f);
			SetBoneDeltaByIdx(Arm.Finger2[f], MidPitch, 0.f, 0.f);
			if (Arm.Finger3[f] >= 0)
			{
				SetBoneDeltaByIdx(Arm.Finger3[f], TipPitch, 0.f, 0.f);
			}
		}
	};

	ApplyArmAndClawFK(RightArmChain, true);
	ApplyArmAndClawFK(LeftArmChain, false);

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

			const float MinAllowedToeZ = Pose.GroundZ + 4.0f;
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

			// Diagonal quadrupedal gait: right hand moves with left leg, left hand moves with right leg
			const float HandPhase = bIsRight ? (GaitRad + PI) : GaitRad;
			const float HandSin = FMath::Sin(HandPhase);
			const float HandCos = FMath::Cos(HandPhase);
			const float HandLift = FMath::Max(0.f, -HandSin) * 16.f * FMath::Min(1.f, StrideW);
			const float HandForward = 96.f + HandCos * 26.f * FMath::Min(1.f, StrideW);
			const float HandLateral = (bIsRight ? 1.f : -1.f) * (13.5f * IndoraptorMeshScale);
			const float WristHeightAboveFloor = 18.f * IndoraptorMeshScale;

			const FVector BaseWristTargetWorld = FVector(ActorLoc.X, ActorLoc.Y, Pose.GroundZ + WristHeightAboveFloor + HandLift)
				+ Forward2D * HandForward + Right2D * HandLateral;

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

				// Forearm elbow bends backward (-Z in Object_178 CS)
				static const FVector ElbowPoleCS(0.f, 0.f, -1.f);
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

				// Plant palm/wrist flat forward onto the floor
				const FQuat PlantedWristRotCS = (FQuat(AxisPitch, FMath::DegreesToRadians(28.f)) * MeshToWorld.GetRotation().Inverse() * UprightMeshWorldRot * CachedRefPoseCS[Arm.Wrist].GetRotation()).GetNormalized();
				const int32 WristParentIdx = RefSkeleton.GetParentIndex(Arm.Wrist);
				if (WristParentIdx >= 0)
				{
					const FQuat ParentRotCS = CurrentCS[WristParentIdx].GetRotation();
					IndoraptorPoseableMesh->BoneSpaceTransforms[Arm.Wrist].SetRotation((ParentRotCS.Inverse() * PlantedWristRotCS).GetNormalized());
					RecomputeSubtree(Arm.Wrist);
				}
			};

			SolveArmOnce(BaseWristTargetWorld);

			// Clamp finger tips strictly above GroundZ + 3.0 cm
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

			const float MinAllowedFingerZ = Pose.GroundZ + 3.0f;
			if (MinFingerWorldZ < MinAllowedFingerZ)
			{
				IndoraptorPoseableMesh->BoneSpaceTransforms[Arm.Shoulder2] = RefPose[Arm.Shoulder2];
				IndoraptorPoseableMesh->BoneSpaceTransforms[Arm.Elbow] = RefPose[Arm.Elbow];
				IndoraptorPoseableMesh->BoneSpaceTransforms[Arm.Wrist] = RefPose[Arm.Wrist];
				RecomputeSubtree(Arm.Shoulder2);
				SolveArmOnce(BaseWristTargetWorld + FVector(0.f, 0.f, MinAllowedFingerZ - MinFingerWorldZ));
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

	const float PhaseRad = GaitPhase * 2.f * PI;
	const float PelvisBounceZ = -FMath::Sin(2.f * PhaseRad + 0.5f) * 3.0f;
	const float LateralShiftY = FMath::Sin(PhaseRad) * 3.5f;
	const float GroundZ = ComputeGroundZ();

	if (IndoraptorPivot)
	{
		const float CapsuleHalfHeight = GetCapsuleComponent() ? GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight() : 118.f;
		IndoraptorPivot->SetRelativeLocation(FVector(8.f, LateralShiftY, -CapsuleHalfHeight + PelvisBounceZ));
		IndoraptorPivot->SetRelativeRotation(FRotator(-7.f, 0.f, 4.f));
		IndoraptorPivot->UpdateComponentToWorld();
		IndoraptorPoseableMesh->UpdateComponentToWorld();
	}

	const FVector ActorLoc = GetActorLocation();
	const FVector Forward2D = GetActorForwardVector().GetSafeNormal2D();
	const FVector Right2D = GetActorRightVector().GetSafeNormal2D();
	const float FootLateralOffset = 11.2f * IndoraptorMeshScale;
	const FVector FloorCenter(ActorLoc.X, ActorLoc.Y, GroundZ);

	// Right leg planted solidly on GroundZ (stance); Left leg lifted cleanly in mid-swing via 2-bone IK
	const FVector PreviewRightFoot = FloorCenter + Forward2D * 14.f + Right2D * FootLateralOffset;
	const FVector PreviewLeftFoot = FloorCenter + Forward2D * 34.f - Right2D * FootLateralOffset + FVector(0.f, 0.f, 46.f);

	FPSRaptorBonePoseParams Pose;
	Pose.GaitPhaseRad = PhaseRad;
	Pose.StrideWeight = 1.15f;
	Pose.TurnBankDeg = 5.f;
	Pose.TailAmpDeg = 10.5f;
	Pose.TailWavePhaseRad = PhaseRad + 0.55f;
	Pose.TailPitchBiasDeg = 2.f;
	Pose.SpinePitchDeg = -11.f;
	Pose.SpineYawDeg = 4.f;
	Pose.NeckPitchDeg = -5.f;
	Pose.NeckYawDeg = 7.f;
	Pose.HeadRollDeg = -5.f;
	Pose.JawOpenDeg = bOpenJaw ? 42.f : 4.f;
	Pose.ArmChaseAlpha = 1.0f;                // Active forward-reaching predatory forearms
	Pose.FingerSplayAlpha = 1.0f;             // Wide-open splayed claws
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

void APSRaptorCharacter::UpdateProceduralAnimation(float DeltaTime)
{
	const float Speed2D = GetVelocity().Size2D();
	const EPSRaptorState State = GetCurrentState();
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

	if (!bFootTargetsInitialized || DeltaDist > 200.f)
	{
		ResetFootTargets(GroundZ);
	}

	const bool bMoving = (Speed2D > 15.f && !IsFlinching() && !bCaptureTriggered);
	const bool bChasing = (State == EPSRaptorState::Chase);
	const float SprintAlpha = bChasing ? 1.f : FMath::Clamp((Speed2D - 280.f) / 360.f, 0.f, 1.f);

	if (bMoving && DeltaDist > KINDA_SMALL_NUMBER && DeltaDist <= 200.f)
	{
		constexpr float StrideLength = 210.f; // 210 cm per full 2-step stride cycle
		const float PrevGait = GaitCycleTime;
		GaitCycleTime += (DeltaDist / StrideLength) * (2.f * PI);

		const int32 PrevHalf = FMath::FloorToInt(PrevGait / PI);
		const int32 NewHalf = FMath::FloorToInt(GaitCycleTime / PI);
		if (NewHalf > PrevHalf)
		{
			const bool bIsRightFoot = ((NewHalf & 1) == 0);
			OnFootPlant(bIsRightFoot);
		}
	}

	// Organic Patrol head/neck wandering & occasional upright scan posture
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
				PatrolPostureMode = (Roll < 0.25f) ? 1 : ((Roll < 0.50f) ? 2 : 0);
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
		const float CapsuleHalfHeight = GetCapsuleComponent() ? GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight() : 118.f;
		const bool bWantCrouchStalk = !bChasing && !IsFlinching() && !bCaptureTriggered && !bIsChaseTelegraphing
			&& (bIsCrouchStalking || PatrolPostureMode == 1 || State == EPSRaptorState::StalkAmbush);
		CurrentCrouchStalkAlpha = FMath::FInterpTo(CurrentCrouchStalkAlpha, bWantCrouchStalk ? 1.f : 0.f, DeltaTime, 4.5f);

		const float TargetStrideWeight = bMoving
			? FMath::Clamp(Speed2D / (bChasing ? 500.f : 310.f), 0.45f, bChasing ? 1.22f : 0.90f)
			: 0.f;
		CurrentStrideWeight = FMath::FInterpTo(CurrentStrideWeight, TargetStrideWeight, DeltaTime, 8.f);

		const float TailFreq = bChasing ? 6.8f : (bMoving ? 3.8f : 1.9f);
		TailWaveTime += DeltaTime * TailFreq;

		// Dynamic body banking into left/right turns during Chase/Sprint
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
		float DesiredArmChaseAlpha = 0.f;
		float DesiredFingerSplay = 0.25f;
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
			DesiredArmChaseAlpha = 1.0f;
			DesiredFingerSplay = 1.0f;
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
			DesiredArmChaseAlpha = 0.f;
			DesiredFingerSplay = 0.65f;
			TailAmpDeg = 15.f;
		}
		else if (bIsChaseTelegraphing)
		{
			DesiredCrouch = -16.f;
			DesiredPitch = -10.f;
			DesiredSpinePitch = -15.f;
			DesiredNeckPitch = -12.f;
			DesiredJawOpen = 38.f;
			DesiredArmChaseAlpha = 0.85f;
			DesiredFingerSplay = 1.0f;
			DesiredTailPitchBias = -2.f;
			TailAmpDeg = 12.f;
		}
		else if (bChasing)
		{
			DesiredPitch = -8.f + (bMoving ? -FMath::Sin(2.f * GaitCycleTime + 0.5f) * 2.4f : 0.f);
			DesiredCrouch = -5.f;
			DesiredSpinePitch = -13.f;
			DesiredNeckPitch = -6.f;
			DesiredJawOpen = 28.f + FMath::Sin(IdleBreathTime * 3.8f) * 7.f;
			DesiredArmChaseAlpha = 1.0f;
			DesiredFingerSplay = 1.0f;
			DesiredTailPitchBias = -2.f;
			TailAmpDeg = 5.5f;
		}
		else if (State == EPSRaptorState::StalkAmbush)
		{
			DesiredPitch = -6.f;
			DesiredCrouch = -14.f;
			DesiredSpinePitch = -12.f;
			DesiredNeckPitch = 4.f;
			DesiredJawOpen = 9.f;
			DesiredArmChaseAlpha = 0.35f;
			DesiredFingerSplay = 0.55f;
			DesiredTailPitchBias = 2.f;
			TailAmpDeg = 9.0f;
		}
		else if (State == EPSRaptorState::SuspiciousLockOn)
		{
			DesiredPitch = -3.f + FMath::Sin(IdleBreathTime * 1.3f) * 1.0f;
			DesiredSpinePitch = -6.f;
			DesiredNeckPitch = -7.f;
			DesiredHeadRoll = FMath::IsNearlyZero(TargetHeadRoll) ? (SuspiciousTiltSign * 26.f) : TargetHeadRoll;
			DesiredJawOpen = 11.f + FMath::Sin(IdleBreathTime * 2.5f) * 2.f;
			DesiredArmChaseAlpha = 0.15f;
			DesiredFingerSplay = 0.40f;
			DesiredTailPitchBias = 5.f;
			TailAmpDeg = 7.5f;
		}
		else if (State == EPSRaptorState::Investigate || State == EPSRaptorState::Search)
		{
			DesiredPitch = -3.f;
			DesiredSpinePitch = -6.f;
			DesiredNeckPitch = -6.f;
			DesiredNeckYaw = TargetHeadYaw + TurnLeadYaw * 0.4f;
			DesiredHeadRoll = FMath::IsNearlyZero(TargetHeadRoll)
				? (FMath::Sin(IdleBreathTime * 0.65f) * 22.f)
				: TargetHeadRoll;
			DesiredJawOpen = 10.f + FMath::Max(0.f, FMath::Sin(IdleBreathTime * 2.f)) * 2.5f;
			DesiredArmChaseAlpha = 0.15f;
			DesiredFingerSplay = 0.35f;
			DesiredTailPitchBias = 5.f;
			TailAmpDeg = 11.5f;
		}
		else // Patrol
		{
			const bool bAIHasExplicitHeadYaw = !FMath::IsNearlyZero(TargetHeadYaw, 0.5f);
			const bool bAIHasExplicitHeadRoll = !FMath::IsNearlyZero(TargetHeadRoll, 0.5f);
			DesiredNeckYaw = (bAIHasExplicitHeadYaw ? TargetHeadYaw : PatrolLookTargetYaw) + TurnLeadYaw * 0.4f;
			DesiredHeadRoll = bAIHasExplicitHeadRoll ? TargetHeadRoll : PatrolLookTargetRoll;
			DesiredNeckPitch = PatrolLookTargetPitch;
			DesiredTailPitchBias = 8.f;
			TailAmpDeg = bMoving ? 13.5f : 8.5f;

			if (PatrolPostureMode == 2 && !bIsCrouchStalking)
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

		// Apply smooth quadrupedal crouch-stalking body lowering (so hands plant cleanly onto GroundZ!)
		if (CurrentCrouchStalkAlpha > 0.01f)
		{
			DesiredCrouch = FMath::Lerp(DesiredCrouch, -36.f, CurrentCrouchStalkAlpha);
			DesiredPitch = FMath::Lerp(DesiredPitch, -12.f, CurrentCrouchStalkAlpha);
			DesiredSpinePitch = FMath::Lerp(DesiredSpinePitch, -18.f, CurrentCrouchStalkAlpha);
			DesiredNeckPitch = FMath::Lerp(DesiredNeckPitch, 14.f, CurrentCrouchStalkAlpha);
			DesiredFingerSplay = FMath::Lerp(DesiredFingerSplay, 0.45f, CurrentCrouchStalkAlpha);
		}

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

		CurrentCrouchOffset = FMath::FInterpTo(CurrentCrouchOffset, DesiredCrouch, DeltaTime, 7.f);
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
		CurrentArmChaseAlpha = FMath::FInterpTo(CurrentArmChaseAlpha, DesiredArmChaseAlpha, DeltaTime, 8.f);
		CurrentFingerSplay = FMath::FInterpTo(CurrentFingerSplay, DesiredFingerSplay, DeltaTime, 9.f);
		CurrentTailPitchBias = FMath::FInterpTo(CurrentTailPitchBias, DesiredTailPitchBias, DeltaTime, 5.f);

		// Vertical pelvis bounce synced to foot strikes
		const float BounceAmp = (bChasing ? 6.0f : 3.2f) * (1.f - 0.5f * CurrentCrouchStalkAlpha);
		const float PelvisBounceZ = bMoving
			? (-FMath::Sin(2.f * GaitCycleTime + 0.5f) * BounceAmp)
			: (FMath::Sin(IdleBreathTime) * 0.9f);
		const float LateralShiftY = bMoving
			? (FMath::Sin(GaitCycleTime) * (bChasing ? 4.5f : 2.6f))
			: 0.f;
		const float RamKickX = (DoorRamPulseTimer > 0.f) ? FMath::Sin(DoorRamPulseTimer * 25.f) * 14.f : 0.f;

		IndoraptorPivot->SetRelativeLocation(FVector(
			RamKickX + CurrentLungeOffset,
			LateralShiftY,
			-CapsuleHalfHeight + PelvisBounceZ + CurrentCrouchOffset));
		IndoraptorPivot->SetRelativeRotation(FRotator(CurrentBodyPitch, CurrentBodyYaw, CurrentBodyRoll));
		IndoraptorPivot->UpdateComponentToWorld();
		IndoraptorPoseableMesh->UpdateComponentToWorld();

		// Compute World-Space Stance Foot-Pinning & Swing Arc targets
		const FVector Forward2D = GetActorForwardVector().GetSafeNormal2D();
		const FVector Right2D = GetActorRightVector().GetSafeNormal2D();
		const float FootLateralOffset = 11.2f * IndoraptorMeshScale;
		const float NeutralForward = -1.5f * IndoraptorMeshScale;
		const float StepLead = FMath::Lerp(48.f, 72.f, SprintAlpha) * (1.f - 0.25f * CurrentCrouchStalkAlpha);
		const float LiftHeight = FMath::Lerp(30.f, 48.f, SprintAlpha) * (1.f - 0.35f * CurrentCrouchStalkAlpha);
		const float MaxFootReach2D = 125.f;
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
		Pose.SpinePitchDeg = CurrentSpinePitch;
		Pose.SpineYawDeg = CurrentSpineYaw;
		Pose.NeckPitchDeg = CurrentHeadPitch;
		Pose.NeckYawDeg = CurrentHeadYaw;
		Pose.HeadRollDeg = CurrentHeadRoll;
		Pose.JawOpenDeg = CurrentJawOpen;
		Pose.ArmChaseAlpha = CurrentArmChaseAlpha;
		Pose.FingerSplayAlpha = CurrentFingerSplay;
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
	const FVector CaptureTraceStart = GetActorLocation() + FVector(0.f, 0.f, 155.f);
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
		? (GetActorLocation() + FVector(0.f, 0.f, 155.f))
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
	else
	{
		bIsCrouchStalking = false;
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
