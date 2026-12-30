#include "Player/PSPlayerCharacter.h"
#include "Player/PSDebugHUD.h"
#include "Player/PSVisibilityComponent.h"
#include "Player/PSSignalTrackerComponent.h"
#include "Player/PSFlareActor.h"
#include "AI/PSRaptorCharacter.h"
#include "Core/PSAudioHelper.h"
#include "Interactables/PSBrokenGlassTrap.h"
#include "Interactables/PSHidingSpot.h"
#include "Interactables/PSInteractableInterface.h"
#include "Interactables/PSAccessCardPickup.h"

#include "Camera/CameraComponent.h"
#include "Components/AudioComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/LocalPlayer.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "InputActionValue.h"
#include "InputCoreTypes.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Perception/AIPerceptionStimuliSourceComponent.h"
#include "Perception/AISense_Hearing.h"
#include "Perception/AISense_Sight.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	const FVector HeldFlareIdleLoc(34.0f, 15.0f, -15.0f);
	const FRotator HeldFlareIdleRot(8.0f, -8.0f, 6.0f);
	const FVector HeldFlareTapLoc(50.0f, 8.0f, -5.0f);
	const FRotator HeldFlareTapRot(-32.0f, -14.0f, 16.0f);
	const FVector HeldFlareRecoilLoc(43.0f, 11.0f, -9.0f);
	const FRotator HeldFlareRecoilRot(-14.0f, -10.0f, 10.0f);
	const FVector HeldFlareWindupLoc(19.0f, 20.0f, -6.5f);
	const FRotator HeldFlareWindupRot(38.0f, -16.0f, 18.0f);
	const FVector HeldFlareThrowReleaseLoc(56.0f, 9.0f, -8.0f);
	const FRotator HeldFlareThrowReleaseRot(-38.0f, -12.0f, 14.0f);

	constexpr float FlareThrowTapThreshold = 0.18f;
	constexpr float FlareThrowMaxChargeTime = 1.1f;
	constexpr float FlareThrowTapSpeed = 625.0f;
	constexpr float FlareThrowMinChargeSpeed = 650.0f;
	constexpr float FlareThrowMaxChargeSpeed = 1450.0f;

	const FVector HeldAccessCardIdleLoc(30.0f, 13.0f, -12.0f);
	const FRotator HeldAccessCardIdleRot(14.0f, -18.0f, 8.0f);

	constexpr float ItemEquipAnimDuration = 0.22f;
	constexpr float ItemEquipLowerOffsetZ = -28.0f;
}

APSPlayerCharacter::APSPlayerCharacter()
{
	PrimaryActorTick.bCanEverTick = true;

	// Reduced standing physical height by 10 cm (88 -> 83 half-height = 166 cm total) for clean tunnel clearance;
	// FirstPersonCamera relative Z (+5 cm -> 69.0f) and BaseEyeHeight keep world eye height (152 cm) & FOV identical.
	GetCapsuleComponent()->InitCapsuleSize(34.0f, 83.0f);
	BaseEyeHeight = StandingCameraHeight;

	FirstPersonCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FirstPersonCamera"));
	FirstPersonCamera->SetupAttachment(GetCapsuleComponent());
	FirstPersonCamera->SetRelativeLocation(FVector(0.0f, 0.0f, StandingCameraHeight));
	FirstPersonCamera->SetFieldOfView(DefaultCameraFOV);
	FirstPersonCamera->bUsePawnControlRotation = true;

	VisibilityComponent = CreateDefaultSubobject<UPSVisibilityComponent>(TEXT("VisibilityComponent"));

	SignalTrackerComponent = CreateDefaultSubobject<UPSSignalTrackerComponent>(TEXT("SignalTrackerComponent"));
	SignalTrackerComponent->SetupAttachment(FirstPersonCamera);

	// Held flare viewmodel pivot (right-hand tactical hold; starts lowered below screen)
	HeldFlarePivot = CreateDefaultSubobject<USceneComponent>(TEXT("HeldFlarePivot"));
	HeldFlarePivot->SetupAttachment(FirstPersonCamera);
	HeldFlarePivot->SetRelativeLocation(HeldFlareIdleLoc + FVector(0.0f, 0.0f, ItemEquipLowerOffsetZ));
	HeldFlarePivot->SetRelativeRotation(HeldFlareIdleRot);

	// SM_PS_Flare measured local bounds: Size=(1.96, 17.51, 1.96), Tip at local Y=-8.84
	// Roll=+90 stands tip (-Y) upright along +Z; Scale=1.26 -> ~22.1 cm realistic road flare
	HeldFlareMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("HeldFlareMesh"));
	HeldFlareMesh->SetupAttachment(HeldFlarePivot);
	HeldFlareMesh->SetRelativeLocation(FVector::ZeroVector);
	HeldFlareMesh->SetRelativeRotation(FRotator(12.0f, 0.0f, 90.0f));
	HeldFlareMesh->SetRelativeScale3D(FVector(1.26f, 1.26f, 1.26f));
	HeldFlareMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	HeldFlareMesh->SetCastShadow(false);
	HeldFlareMesh->SetVisibility(false);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> FlareMeshFinder(TEXT("/Game/Assets/Tools/Flare/SM_PS_Flare.SM_PS_Flare"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderMeshFinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (FlareMeshFinder.Succeeded())
	{
		HeldFlareMesh->SetStaticMesh(FlareMeshFinder.Object);
	}
	else if (CylinderMeshFinder.Succeeded())
	{
		HeldFlareMesh->SetStaticMesh(CylinderMeshFinder.Object);
		HeldFlareMesh->SetRelativeRotation(FRotator(15.0f, 0.0f, -10.0f));
		HeldFlareMesh->SetRelativeScale3D(FVector(0.03f, 0.03f, 0.22f));
	}

	// Exact tip anchor at local Y = -9.1 on SM_PS_Flare
	HeldFlareTipAnchor = CreateDefaultSubobject<USceneComponent>(TEXT("HeldFlareTipAnchor"));
	HeldFlareTipAnchor->SetupAttachment(HeldFlareMesh);
	HeldFlareTipAnchor->SetRelativeLocation(FVector(0.0f, -9.1f, 0.0f));

	static ConstructorHelpers::FObjectFinder<UStaticMesh> PlaneMeshFinder(TEXT("/Engine/BasicShapes/Plane.Plane"));

	// Axis-aligned local-space crossed flame jet planes attached strictly along HeldFlareTipAnchor's outward -Y axis
	HeldFlamePlumePrimary = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("HeldFlamePlumePrimary"));
	HeldFlamePlumePrimary->SetupAttachment(HeldFlareTipAnchor);
	HeldFlamePlumePrimary->SetRelativeLocation(FVector(0.0f, -2.3f, 0.0f));
	HeldFlamePlumePrimary->SetRelativeRotation(FRotator(0.0f, 0.0f, 0.0f));
	HeldFlamePlumePrimary->SetRelativeScale3D(FVector(0.038f, 0.058f, 0.038f));
	HeldFlamePlumePrimary->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	HeldFlamePlumePrimary->SetCastShadow(false);
	HeldFlamePlumePrimary->SetVisibility(false);
	if (PlaneMeshFinder.Succeeded())
	{
		HeldFlamePlumePrimary->SetStaticMesh(PlaneMeshFinder.Object);
	}

	HeldFlamePlumeSecondary = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("HeldFlamePlumeSecondary"));
	HeldFlamePlumeSecondary->SetupAttachment(HeldFlareTipAnchor);
	HeldFlamePlumeSecondary->SetRelativeLocation(FVector(0.0f, -2.0f, 0.0f));
	HeldFlamePlumeSecondary->SetRelativeRotation(FRotator(90.0f, 0.0f, 0.0f));
	HeldFlamePlumeSecondary->SetRelativeScale3D(FVector(0.032f, 0.048f, 0.032f));
	HeldFlamePlumeSecondary->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	HeldFlamePlumeSecondary->SetCastShadow(false);
	HeldFlamePlumeSecondary->SetVisibility(false);
	if (PlaneMeshFinder.Succeeded())
	{
		HeldFlamePlumeSecondary->SetStaticMesh(PlaneMeshFinder.Object);
	}

	HeldFlareLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("HeldFlareLight"));
	HeldFlareLight->SetupAttachment(HeldFlareTipAnchor);
	HeldFlareLight->SetRelativeLocation(FVector(0.0f, -2.0f, 0.0f));
	HeldFlareLight->SetLightColor(FLinearColor(1.0f, 0.10f, 0.04f));
	HeldFlareLight->SetIntensity(3800.0f);
	HeldFlareLight->SetAttenuationRadius(1100.0f);
	HeldFlareLight->SetCastShadows(false);
	HeldFlareLight->SetVisibility(false);

	// Slot 3 Access Card viewmodel pivot (right-hand presentation; starts lowered below screen)
	HeldAccessCardPivot = CreateDefaultSubobject<USceneComponent>(TEXT("HeldAccessCardPivot"));
	HeldAccessCardPivot->SetupAttachment(FirstPersonCamera);
	HeldAccessCardPivot->SetRelativeLocation(HeldAccessCardIdleLoc + FVector(0.0f, 0.0f, ItemEquipLowerOffsetZ));
	HeldAccessCardPivot->SetRelativeRotation(HeldAccessCardIdleRot);

	HeldAccessCardMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("HeldAccessCardMesh"));
	HeldAccessCardMesh->SetupAttachment(HeldAccessCardPivot);
	HeldAccessCardMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	HeldAccessCardMesh->SetCastShadow(false);
	HeldAccessCardMesh->SetVisibility(false);

	StimuliSource = CreateDefaultSubobject<UAIPerceptionStimuliSourceComponent>(TEXT("StimuliSource"));
	StimuliSource->bAutoRegister = true;
	StimuliSource->RegisterForSense(UAISense_Sight::StaticClass());
	StimuliSource->RegisterForSense(UAISense_Hearing::StaticClass());

	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
	{
		MoveComp->MaxWalkSpeed = WalkSpeed;
		MoveComp->MaxWalkSpeedCrouched = CrouchSpeed;
		MoveComp->NavAgentProps.bCanCrouch = true;
		MoveComp->SetCrouchedHalfHeight(44.0f);
		MoveComp->bCanWalkOffLedgesWhenCrouching = true;
		MoveComp->JumpZVelocity = 420.0f;
		MoveComp->AirControl = 0.25f;
	}

	bUseControllerRotationYaw = true;
	bUseControllerRotationPitch = false;
	bUseControllerRotationRoll = false;
}

void APSPlayerCharacter::BeginPlay()
{
	Super::BeginPlay();

	CurrentStamina = MaxStamina;
	CurrentCameraEyeZ = StandingCameraHeight;

	SetupHeldFlareVFX();
	SetupAccessCardVisual();
	UpdateHeldFlareVisibility();

	if (FirstPersonCamera)
	{
		HeartbeatAudioComp = UPSAudioHelper::SpawnAttachedLoop(FirstPersonCamera, PSAudioPaths::SFX_Heartbeat_Loop, false, 0.0f);
		if (HeartbeatAudioComp)
		{
			HeartbeatAudioComp->bAutoDestroy = false;
			HeartbeatAudioComp->Stop();
		}
	}

	BuildInputMappings();
	RegisterInputMappingContext();
}

void APSPlayerCharacter::SetupHeldFlareVFX()
{
	UMaterialInterface* FlameMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Assets/Tools/Flare/M_PS_FlareFlame.M_PS_FlareFlame"));
	UMaterialInterface* SparkMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Assets/Tools/Flare/M_PS_FlareSpark.M_PS_FlareSpark"));
	UMaterialInterface* SmokeMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Assets/Tools/Flare/M_PS_FlareSmoke.M_PS_FlareSmoke"));
	UStaticMesh* PlaneMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));

	if (HeldFlareMesh && HeldFlareMesh->GetNumMaterials() > 1)
	{
		HeldFlareTipMaterial = HeldFlareMesh->CreateAndSetMaterialInstanceDynamic(1);
		if (HeldFlareTipMaterial)
		{
			HeldFlareTipMaterial->SetScalarParameterValue(TEXT("TipGlowIntensity"), 0.0f);
		}
	}

	if (FlameMat)
	{
		if (HeldFlamePlumePrimary)
		{
			HeldFlamePlumePrimary->SetMaterial(0, FlameMat);
			if (UMaterialInstanceDynamic* PrimaryMat = HeldFlamePlumePrimary->CreateAndSetMaterialInstanceDynamic(0))
			{
				PrimaryMat->SetVectorParameterValue(TEXT("FlameColor"), FLinearColor(1.0f, 0.16f, 0.02f, 1.0f));
				PrimaryMat->SetVectorParameterValue(TEXT("CoreColor"), FLinearColor(1.0f, 0.54f, 0.10f, 1.0f));
				PrimaryMat->SetScalarParameterValue(TEXT("Intensity"), 5.4f);
				PrimaryMat->SetScalarParameterValue(TEXT("FlickerSpeed"), 3.8f);
			}
		}
		if (HeldFlamePlumeSecondary)
		{
			HeldFlamePlumeSecondary->SetMaterial(0, FlameMat);
			if (UMaterialInstanceDynamic* SecondaryMat = HeldFlamePlumeSecondary->CreateAndSetMaterialInstanceDynamic(0))
			{
				SecondaryMat->SetVectorParameterValue(TEXT("FlameColor"), FLinearColor(1.0f, 0.13f, 0.015f, 1.0f));
				SecondaryMat->SetVectorParameterValue(TEXT("CoreColor"), FLinearColor(1.0f, 0.44f, 0.08f, 1.0f));
				SecondaryMat->SetScalarParameterValue(TEXT("Intensity"), 4.0f);
				SecondaryMat->SetScalarParameterValue(TEXT("FlickerSpeed"), 5.0f);
			}
		}
	}

	// 5 tiny, delicate red-orange pinprick sparks shooting briefly straight out along held flare stick axis
	const FVector InitTip = HeldFlareTipAnchor ? HeldFlareTipAnchor->GetComponentLocation() : GetActorLocation();
	const FVector InitAxis = HeldFlareTipAnchor ? -HeldFlareTipAnchor->GetComponentTransform().GetUnitAxis(EAxis::Y) : FVector::UpVector;
	HeldSparkMeshes.Reserve(NumHeldSparks);
	HeldSparkMaterials.Reserve(NumHeldSparks);
	HeldSparkPositions.Reserve(NumHeldSparks);
	HeldSparkVelocities.Reserve(NumHeldSparks);
	HeldSparkAges.Reserve(NumHeldSparks);
	HeldSparkLifetimes.Reserve(NumHeldSparks);
	HeldSparkSizes.Reserve(NumHeldSparks);

	for (int32 i = 0; i < NumHeldSparks; ++i)
	{
		const FName SparkName = *FString::Printf(TEXT("HeldFlareSpark_%d"), i);
		UStaticMeshComponent* SparkComp = NewObject<UStaticMeshComponent>(this, SparkName);
		SparkComp->SetupAttachment(RootComponent);
		SparkComp->SetUsingAbsoluteLocation(true);
		SparkComp->SetUsingAbsoluteRotation(true);
		SparkComp->SetUsingAbsoluteScale(true);
		SparkComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		SparkComp->SetCastShadow(false);
		SparkComp->SetVisibility(false);
		if (PlaneMesh)
		{
			SparkComp->SetStaticMesh(PlaneMesh);
		}
		SparkComp->RegisterComponent();

		UMaterialInstanceDynamic* SMat = nullptr;
		if (SparkMat)
		{
			SparkComp->SetMaterial(0, SparkMat);
			SMat = SparkComp->CreateAndSetMaterialInstanceDynamic(0);
			if (SMat)
			{
				const float ColorMix = FMath::FRand();
				const FLinearColor SparkCol = FMath::Lerp(
					FLinearColor(1.0f, 0.18f, 0.02f, 1.0f),
					FLinearColor(1.0f, 0.48f, 0.08f, 1.0f),
					ColorMix);
				SMat->SetVectorParameterValue(TEXT("SparkColor"), SparkCol);
				SMat->SetScalarParameterValue(TEXT("Intensity"), 7.0f);
			}
		}

		const float Life = FMath::FRandRange(0.12f, 0.26f);
		HeldSparkMeshes.Add(SparkComp);
		HeldSparkMaterials.Add(SMat);
		HeldSparkPositions.Add(InitTip);
		HeldSparkVelocities.Add(InitAxis * FMath::FRandRange(55.0f, 110.0f));
		HeldSparkAges.Add(FMath::FRandRange(0.0f, Life));
		HeldSparkLifetimes.Add(Life);
		HeldSparkSizes.Add(FMath::FRandRange(0.004f, 0.008f));
	}

	// Rising camera-facing wispy billboard smoke quads for held lit flare
	HeldSmokePuffMeshes.Reserve(NumHeldSmokePuffs);
	HeldSmokePuffMaterials.Reserve(NumHeldSmokePuffs);
	HeldSmokePuffPhases.Reserve(NumHeldSmokePuffs);
	HeldSmokePuffDriftDirs.Reserve(NumHeldSmokePuffs);
	HeldSmokePuffAngles.Reserve(NumHeldSmokePuffs);
	HeldSmokePuffSpinRates.Reserve(NumHeldSmokePuffs);
	HeldSmokePuffSizeScales.Reserve(NumHeldSmokePuffs);

	for (int32 i = 0; i < NumHeldSmokePuffs; ++i)
	{
		const FName PuffName = *FString::Printf(TEXT("HeldFlareSmokePuff_%d"), i);
		UStaticMeshComponent* PuffComp = NewObject<UStaticMeshComponent>(this, PuffName);
		PuffComp->SetupAttachment(RootComponent);
		PuffComp->SetUsingAbsoluteLocation(true);
		PuffComp->SetUsingAbsoluteRotation(true);
		PuffComp->SetUsingAbsoluteScale(true);
		PuffComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		PuffComp->SetCastShadow(false);
		PuffComp->SetVisibility(false);
		if (PlaneMesh)
		{
			PuffComp->SetStaticMesh(PlaneMesh);
		}
		PuffComp->RegisterComponent();

		UMaterialInstanceDynamic* PuffMat = nullptr;
		if (SmokeMat)
		{
			PuffComp->SetMaterial(0, SmokeMat);
			PuffMat = PuffComp->CreateAndSetMaterialInstanceDynamic(0);
		}

		HeldSmokePuffMeshes.Add(PuffComp);
		HeldSmokePuffMaterials.Add(PuffMat);
		HeldSmokePuffPhases.Add(static_cast<float>(i) / static_cast<float>(NumHeldSmokePuffs));
		const float Angle = static_cast<float>(i) * 2.399963f + FMath::FRandRange(-0.25f, 0.25f);
		HeldSmokePuffDriftDirs.Add(FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)));
		HeldSmokePuffAngles.Add(FMath::FRandRange(0.0f, UE_TWO_PI));
		const float SpinDir = (i % 2 == 0) ? 1.0f : -1.0f;
		HeldSmokePuffSpinRates.Add(SpinDir * FMath::FRandRange(0.35f, 0.85f));
		HeldSmokePuffSizeScales.Add(FMath::FRandRange(0.82f, 1.24f));
	}
}

void APSPlayerCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopHeldFlareAudio();
	if (HeartbeatAudioComp)
	{
		HeartbeatAudioComp->Stop();
		HeartbeatAudioComp->DestroyComponent();
		HeartbeatAudioComp = nullptr;
	}

	Super::EndPlay(EndPlayReason);
}

void APSPlayerCharacter::BuildInputMappings()
{
	if (PlayerMappingContext)
	{
		return;
	}

	PlayerMappingContext = NewObject<UInputMappingContext>(this, TEXT("IMC_PSPlayer"));

	MoveAction = NewObject<UInputAction>(this, TEXT("IA_PSMove"));
	MoveAction->ValueType = EInputActionValueType::Axis2D;

	LookAction = NewObject<UInputAction>(this, TEXT("IA_PSLook"));
	LookAction->ValueType = EInputActionValueType::Axis2D;

	SprintAction = NewObject<UInputAction>(this, TEXT("IA_PSSprint"));
	SprintAction->ValueType = EInputActionValueType::Boolean;

	CrouchAction = NewObject<UInputAction>(this, TEXT("IA_PSCrouch"));
	CrouchAction->ValueType = EInputActionValueType::Boolean;

	JumpAction = NewObject<UInputAction>(this, TEXT("IA_PSJump"));
	JumpAction->ValueType = EInputActionValueType::Boolean;

	InteractAction = NewObject<UInputAction>(this, TEXT("IA_PSInteract"));
	InteractAction->ValueType = EInputActionValueType::Boolean;

	EquipFlareAction = NewObject<UInputAction>(this, TEXT("IA_PSEquipFlare"));
	EquipFlareAction->ValueType = EInputActionValueType::Boolean;

	EquipTabletAction = NewObject<UInputAction>(this, TEXT("IA_PSEquipTablet"));
	EquipTabletAction->ValueType = EInputActionValueType::Boolean;

	EquipAccessCardAction = NewObject<UInputAction>(this, TEXT("IA_PSEquipAccessCard"));
	EquipAccessCardAction->ValueType = EInputActionValueType::Boolean;

	PeekLeftAction = NewObject<UInputAction>(this, TEXT("IA_PSPeekLeft"));
	PeekLeftAction->ValueType = EInputActionValueType::Boolean;

	PeekRightAction = NewObject<UInputAction>(this, TEXT("IA_PSPeekRight"));
	PeekRightAction->ValueType = EInputActionValueType::Boolean;

	IgniteFlareAction = NewObject<UInputAction>(this, TEXT("IA_PSIgniteFlare"));
	IgniteFlareAction->ValueType = EInputActionValueType::Boolean;

	PrimaryAction = NewObject<UInputAction>(this, TEXT("IA_PSPrimaryAction"));
	PrimaryAction->ValueType = EInputActionValueType::Boolean;

	ThrowFlareAction = NewObject<UInputAction>(this, TEXT("IA_PSThrowFlare"));
	ThrowFlareAction->ValueType = EInputActionValueType::Boolean;

	PickupFlareAction = NewObject<UInputAction>(this, TEXT("IA_PSPickupFlare"));
	PickupFlareAction->ValueType = EInputActionValueType::Boolean;

	// WASD Move mappings (X = Right/Left, Y = Forward/Backward)
	{
		FEnhancedActionKeyMapping& MapW = PlayerMappingContext->MapKey(MoveAction, EKeys::W);
		UInputModifierSwizzleAxis* SwizzleW = NewObject<UInputModifierSwizzleAxis>(this);
		SwizzleW->Order = EInputAxisSwizzle::YXZ;
		MapW.Modifiers.Add(SwizzleW);

		FEnhancedActionKeyMapping& MapS = PlayerMappingContext->MapKey(MoveAction, EKeys::S);
		UInputModifierSwizzleAxis* SwizzleS = NewObject<UInputModifierSwizzleAxis>(this);
		SwizzleS->Order = EInputAxisSwizzle::YXZ;
		UInputModifierNegate* NegateS = NewObject<UInputModifierNegate>(this);
		MapS.Modifiers.Add(SwizzleS);
		MapS.Modifiers.Add(NegateS);

		PlayerMappingContext->MapKey(MoveAction, EKeys::D);

		FEnhancedActionKeyMapping& MapA = PlayerMappingContext->MapKey(MoveAction, EKeys::A);
		UInputModifierNegate* NegateA = NewObject<UInputModifierNegate>(this);
		MapA.Modifiers.Add(NegateA);
	}

	// Mouse Look
	PlayerMappingContext->MapKey(LookAction, EKeys::Mouse2D);

	// Movement
	PlayerMappingContext->MapKey(SprintAction, EKeys::LeftShift);
	PlayerMappingContext->MapKey(CrouchAction, EKeys::LeftControl);
	PlayerMappingContext->MapKey(CrouchAction, EKeys::C);
	PlayerMappingContext->MapKey(JumpAction, EKeys::SpaceBar);

	// Corner Peeking (Hold Q = Left, Hold E = Right)
	PlayerMappingContext->MapKey(PeekLeftAction, EKeys::Q);
	PlayerMappingContext->MapKey(PeekRightAction, EKeys::E);

	// Interact (remapped to R; RestartRun on PSPlayerController only fires when MatchState != Playing and does not consume input)
	PlayerMappingContext->MapKey(InteractAction, EKeys::R);

	// Clean 3-Slot Loadout & Flare Controls:
	// [1] Equip/holster Flare | [2] Equip/toggle Sci-Fi Signal Tablet | [3] Equip/holster Access Card
	// [F] Light Flare | [LMB] Drag shutter OR Tap Flare on any surface
	// [G] Unified Pick Up (Access Card / Flare) & Hold-to-Throw held Flare | [R] Interact
	PlayerMappingContext->MapKey(EquipFlareAction, EKeys::One);
	PlayerMappingContext->MapKey(EquipTabletAction, EKeys::Two);
	PlayerMappingContext->MapKey(EquipAccessCardAction, EKeys::Three);
	PlayerMappingContext->MapKey(IgniteFlareAction, EKeys::F);
	PlayerMappingContext->MapKey(PrimaryAction, EKeys::LeftMouseButton);
	PlayerMappingContext->MapKey(PickupFlareAction, EKeys::G);
}

void APSPlayerCharacter::RegisterInputMappingContext()
{
	if (const APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (const ULocalPlayer* LocalPlayer = PC->GetLocalPlayer())
		{
			if (UEnhancedInputLocalPlayerSubsystem* Subsystem = LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>())
			{
				if (PlayerMappingContext)
				{
					Subsystem->AddMappingContext(PlayerMappingContext, 0);
				}
			}
		}
	}
}

void APSPlayerCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	BuildInputMappings();
	RegisterInputMappingContext();

	if (UEnhancedInputComponent* EnhancedInput = Cast<UEnhancedInputComponent>(PlayerInputComponent))
	{
		EnhancedInput->BindAction(MoveAction, ETriggerEvent::Triggered, this, &APSPlayerCharacter::HandleMove);
		EnhancedInput->BindAction(LookAction, ETriggerEvent::Triggered, this, &APSPlayerCharacter::HandleLook);

		EnhancedInput->BindAction(SprintAction, ETriggerEvent::Started, this, &APSPlayerCharacter::HandleSprintStart);
		EnhancedInput->BindAction(SprintAction, ETriggerEvent::Completed, this, &APSPlayerCharacter::HandleSprintStop);
		EnhancedInput->BindAction(SprintAction, ETriggerEvent::Canceled, this, &APSPlayerCharacter::HandleSprintStop);

		EnhancedInput->BindAction(CrouchAction, ETriggerEvent::Started, this, &APSPlayerCharacter::HandleCrouchToggle);

		EnhancedInput->BindAction(JumpAction, ETriggerEvent::Started, this, &APSPlayerCharacter::HandleJumpStart);
		EnhancedInput->BindAction(JumpAction, ETriggerEvent::Completed, this, &APSPlayerCharacter::HandleJumpStop);
		EnhancedInput->BindAction(JumpAction, ETriggerEvent::Canceled, this, &APSPlayerCharacter::HandleJumpStop);

		EnhancedInput->BindAction(InteractAction, ETriggerEvent::Started, this, &APSPlayerCharacter::HandleInteractStart);

		EnhancedInput->BindAction(EquipFlareAction, ETriggerEvent::Started, this, &APSPlayerCharacter::HandleEquipFlare);
		EnhancedInput->BindAction(EquipTabletAction, ETriggerEvent::Started, this, &APSPlayerCharacter::HandleEquipTablet);
		EnhancedInput->BindAction(EquipAccessCardAction, ETriggerEvent::Started, this, &APSPlayerCharacter::HandleEquipAccessCard);
		EnhancedInput->BindAction(IgniteFlareAction, ETriggerEvent::Started, this, &APSPlayerCharacter::HandleIgniteFlare);

		EnhancedInput->BindAction(PeekLeftAction, ETriggerEvent::Started, this, &APSPlayerCharacter::HandlePeekLeftStart);
		EnhancedInput->BindAction(PeekLeftAction, ETriggerEvent::Completed, this, &APSPlayerCharacter::HandlePeekLeftStop);
		EnhancedInput->BindAction(PeekLeftAction, ETriggerEvent::Canceled, this, &APSPlayerCharacter::HandlePeekLeftStop);

		EnhancedInput->BindAction(PeekRightAction, ETriggerEvent::Started, this, &APSPlayerCharacter::HandlePeekRightStart);
		EnhancedInput->BindAction(PeekRightAction, ETriggerEvent::Completed, this, &APSPlayerCharacter::HandlePeekRightStop);
		EnhancedInput->BindAction(PeekRightAction, ETriggerEvent::Canceled, this, &APSPlayerCharacter::HandlePeekRightStop);

		EnhancedInput->BindAction(PrimaryAction, ETriggerEvent::Started, this, &APSPlayerCharacter::HandlePrimaryActionStart);
		EnhancedInput->BindAction(PrimaryAction, ETriggerEvent::Completed, this, &APSPlayerCharacter::HandleInteractRelease);
		EnhancedInput->BindAction(PrimaryAction, ETriggerEvent::Canceled, this, &APSPlayerCharacter::HandleInteractRelease);

		// Unified [G]: Started picks up nearby item/flare OR begins flare throw wind-up; Completed/Canceled releases throw
		EnhancedInput->BindAction(PickupFlareAction, ETriggerEvent::Started, this, &APSPlayerCharacter::HandlePickupFlare);
		EnhancedInput->BindAction(PickupFlareAction, ETriggerEvent::Completed, this, &APSPlayerCharacter::HandleThrowFlareRelease);
		EnhancedInput->BindAction(PickupFlareAction, ETriggerEvent::Canceled, this, &APSPlayerCharacter::HandleThrowFlareRelease);
	}
}

void APSPlayerCharacter::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	UpdateMovementAndStamina(DeltaTime);
	UpdateFootstepNoise(DeltaTime);
	UpdateItemEquipAnimations(DeltaTime);
	UpdateFlareState(DeltaTime);
	UpdateFlareTapState(DeltaTime);
	UpdateHudNotice(DeltaTime);
	UpdateInteractFocus();
	UpdateDroppedFlareFocus();
	UpdateCameraFeedback(DeltaTime);
	UpdateHeartbeatAudio(DeltaTime);
	PruneOldNoisePings();
}

void APSPlayerCharacter::SetupAccessCardVisual()
{
	if (!HeldAccessCardMesh || bAccessCardMeshLoaded)
	{
		return;
	}

	UStaticMesh* CardMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Assets/Tools/AccessCard/SM_PS_AccessCard.SM_PS_AccessCard"));
	if (CardMesh)
	{
		// Upright portrait orientation: local -Y (metal badge clip) at TOP (+Z), local +Z (front R face) toward camera (-X), local +X right (+Y)
		HeldAccessCardMesh->SetStaticMesh(CardMesh);
		HeldAccessCardMesh->SetRelativeLocation(FVector::ZeroVector);
		HeldAccessCardMesh->SetRelativeRotation(FRotator(0.0f, 108.0f, 76.0f));
		HeldAccessCardMesh->SetRelativeScale3D(FVector(0.55f, 0.55f, 0.55f));
		bAccessCardMeshLoaded = true;
	}
	else if (UStaticMesh* FallbackCube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")))
	{
		HeldAccessCardMesh->SetStaticMesh(FallbackCube);
		HeldAccessCardMesh->SetRelativeLocation(FVector::ZeroVector);
		HeldAccessCardMesh->SetRelativeRotation(FRotator(0.0f, 0.0f, 0.0f));
		HeldAccessCardMesh->SetRelativeScale3D(FVector(0.004f, 0.085f, 0.054f));
	}
}

void APSPlayerCharacter::GrantAccessCard()
{
	bHasAccessCard = true;
	SetupAccessCardVisual();
	RequestEquipTool(EPSEquippedTool::AccessCard);
}

void APSPlayerCharacter::RequestEquipTool(EPSEquippedTool TargetTool)
{
	if (TargetTool == EPSEquippedTool::Flare && FlareCount <= 0 && !bIsHoldingLitFlare)
	{
		return;
	}
	if (TargetTool == EPSEquippedTool::AccessCard && !bHasAccessCard)
	{
		return;
	}
	if (TargetTool == EPSEquippedTool::Tablet && !SignalTrackerComponent)
	{
		return;
	}

	const bool bFlareOut = bIsFlareEquipped || FlareEquipAlpha > KINDA_SMALL_NUMBER;
	const bool bCardOut = bIsAccessCardEquipped || AccessCardEquipAlpha > KINDA_SMALL_NUMBER;
	const bool bTabletOut = SignalTrackerComponent && !SignalTrackerComponent->IsTrackerFullyLowered();

	const bool bAnyOtherOut =
		(TargetTool != EPSEquippedTool::Flare && bFlareOut) ||
		(TargetTool != EPSEquippedTool::AccessCard && bCardOut) ||
		(TargetTool != EPSEquippedTool::Tablet && bTabletOut);

	// Stow any other raised tool first so it cleanly lowers before TargetTool rises
	if (TargetTool != EPSEquippedTool::Flare && bIsFlareEquipped)
	{
		SetFlareEquipped(false);
	}
	if (TargetTool != EPSEquippedTool::AccessCard && bIsAccessCardEquipped)
	{
		SetAccessCardEquipped(false);
	}
	if (TargetTool != EPSEquippedTool::Tablet && SignalTrackerComponent && SignalTrackerComponent->IsTrackerRaised())
	{
		SignalTrackerComponent->SetTrackerRaised(false);
	}

	if (TargetTool == EPSEquippedTool::None)
	{
		PendingEquipTool = EPSEquippedTool::None;
		return;
	}

	if (bAnyOtherOut)
	{
		PendingEquipTool = TargetTool;
		return;
	}

	PendingEquipTool = EPSEquippedTool::None;
	switch (TargetTool)
	{
	case EPSEquippedTool::Flare:
		SetFlareEquipped(true);
		break;
	case EPSEquippedTool::Tablet:
		if (SignalTrackerComponent)
		{
			SignalTrackerComponent->SetTrackerRaised(true);
		}
		break;
	case EPSEquippedTool::AccessCard:
		SetAccessCardEquipped(true);
		break;
	default:
		break;
	}
}

void APSPlayerCharacter::UpdateItemEquipAnimations(float DeltaTime)
{
	const float AnimStep = DeltaTime / ItemEquipAnimDuration;

	// 1. Flare pull-out raise / put-away reverse lower (0.22s, -28 cm vertical slide, zero opacity fade)
	FlareEquipAlpha = bIsFlareEquipped
		? FMath::Min(1.0f, FlareEquipAlpha + AnimStep)
		: FMath::Max(0.0f, FlareEquipAlpha - AnimStep);
	UpdateHeldFlareVisibility();

	// 2. Access Card pull-out raise / put-away reverse lower (0.22s, -28 cm vertical slide, zero opacity fade)
	AccessCardEquipAlpha = bIsAccessCardEquipped
		? FMath::Min(1.0f, AccessCardEquipAlpha + AnimStep)
		: FMath::Max(0.0f, AccessCardEquipAlpha - AnimStep);

	if (HeldAccessCardPivot)
	{
		const float EasedCard = FMath::SmoothStep(0.0f, 1.0f, AccessCardEquipAlpha);
		HeldAccessCardPivot->SetRelativeLocation(
			HeldAccessCardIdleLoc + FVector(0.0f, 0.0f, ItemEquipLowerOffsetZ * (1.0f - EasedCard)));
	}
	if (HeldAccessCardMesh)
	{
		HeldAccessCardMesh->SetVisibility(bHasAccessCard && (bIsAccessCardEquipped || AccessCardEquipAlpha > KINDA_SMALL_NUMBER));
	}

	// 3. When switching A -> B, raise pending tool B as soon as tool A is fully lowered
	if (PendingEquipTool != EPSEquippedTool::None)
	{
		const bool bFlareClear = (PendingEquipTool == EPSEquippedTool::Flare) || (!bIsFlareEquipped && FlareEquipAlpha <= KINDA_SMALL_NUMBER);
		const bool bCardClear = (PendingEquipTool == EPSEquippedTool::AccessCard) || (!bIsAccessCardEquipped && AccessCardEquipAlpha <= KINDA_SMALL_NUMBER);
		const bool bTabletClear = (PendingEquipTool == EPSEquippedTool::Tablet) || !SignalTrackerComponent || SignalTrackerComponent->IsTrackerFullyLowered();

		if (bFlareClear && bCardClear && bTabletClear)
		{
			const EPSEquippedTool ToEquip = PendingEquipTool;
			PendingEquipTool = EPSEquippedTool::None;
			switch (ToEquip)
			{
			case EPSEquippedTool::Flare:
				SetFlareEquipped(true);
				break;
			case EPSEquippedTool::Tablet:
				if (SignalTrackerComponent)
				{
					SignalTrackerComponent->SetTrackerRaised(true);
				}
				break;
			case EPSEquippedTool::AccessCard:
				SetAccessCardEquipped(true);
				break;
			default:
				break;
			}
		}
	}
}

void APSPlayerCharacter::SetAccessCardEquipped(bool bEquip)
{
	if (bEquip)
	{
		if (!bHasAccessCard)
		{
			return;
		}
		SetupAccessCardVisual();
		bIsAccessCardEquipped = true;
	}
	else
	{
		bIsAccessCardEquipped = false;
	}

	if (HeldAccessCardMesh)
	{
		HeldAccessCardMesh->SetVisibility(bHasAccessCard && (bIsAccessCardEquipped || AccessCardEquipAlpha > KINDA_SMALL_NUMBER));
	}
}

void APSPlayerCharacter::ShowHudNotice(const FString& Message, float Duration)
{
	HudNoticeText = Message;
	HudNoticeTimeRemaining = FMath::Max(0.25f, Duration);
}

void APSPlayerCharacter::UpdateHudNotice(float DeltaTime)
{
	if (HudNoticeTimeRemaining > 0.0f)
	{
		HudNoticeTimeRemaining = FMath::Max(0.0f, HudNoticeTimeRemaining - DeltaTime);
		if (HudNoticeTimeRemaining <= 0.0f)
		{
			HudNoticeText.Empty();
		}
	}
}

void APSPlayerCharacter::SetFlareEquipped(bool bEquip)
{
	if (bEquip)
	{
		if (FlareCount <= 0 && !bIsHoldingLitFlare)
		{
			return;
		}
		bIsFlareEquipped = true;
	}
	else
	{
		bIsFlareEquipped = false;
		bIsIgnitingFlare = false;
		FlareIgniteTimer = 0.0f;
		ResetFlareThrowState();
	}

	UpdateHeldFlareVisibility();
}

void APSPlayerCharacter::UpdateHeldFlareVisibility()
{
	const bool bShowMesh = (bIsFlareEquipped || FlareEquipAlpha > KINDA_SMALL_NUMBER) && (FlareCount > 0 || bIsHoldingLitFlare);
	const bool bShowLitVFX = bShowMesh && bIsHoldingLitFlare;

	if (HeldFlareMesh)
	{
		HeldFlareMesh->SetVisibility(bShowMesh);
	}
	if (HeldFlamePlumePrimary)
	{
		HeldFlamePlumePrimary->SetVisibility(bShowLitVFX);
	}
	if (HeldFlamePlumeSecondary)
	{
		HeldFlamePlumeSecondary->SetVisibility(bShowLitVFX);
	}
	if (HeldFlareLight)
	{
		HeldFlareLight->SetVisibility(bShowLitVFX);
	}
	if (HeldFlareTipMaterial)
	{
		HeldFlareTipMaterial->SetScalarParameterValue(TEXT("TipGlowIntensity"), bShowLitVFX ? 6.0f : 0.0f);
	}
	for (UStaticMeshComponent* Spark : HeldSparkMeshes)
	{
		if (Spark)
		{
			Spark->SetVisibility(bShowLitVFX);
		}
	}
	for (UStaticMeshComponent* Puff : HeldSmokePuffMeshes)
	{
		if (Puff)
		{
			Puff->SetVisibility(bShowLitVFX);
		}
	}
}

void APSPlayerCharacter::HandleMove(const FInputActionValue& Value)
{
	if (bIsCapturedJumpScare)
	{
		return;
	}

	const FVector2D MoveAxis = Value.Get<FVector2D>();
	if (!Controller || MoveAxis.IsNearlyZero())
	{
		return;
	}

	const FRotator ControlRot = Controller->GetControlRotation();
	const FRotator YawRot(0.0f, ControlRot.Yaw, 0.0f);
	const FVector ForwardDir = FRotationMatrix(YawRot).GetUnitAxis(EAxis::X);
	const FVector RightDir = FRotationMatrix(YawRot).GetUnitAxis(EAxis::Y);

	AddMovementInput(ForwardDir, MoveAxis.Y);
	AddMovementInput(RightDir, MoveAxis.X);
}

void APSPlayerCharacter::HandleLook(const FInputActionValue& Value)
{
	if (bIsCapturedJumpScare)
	{
		return;
	}

	const FVector2D LookAxis = Value.Get<FVector2D>();
	if (LookAxis.IsNearlyZero())
	{
		return;
	}

	if (VisibilityComponent)
	{
		VisibilityComponent->NotifyMouseLookInput(LookAxis.X, LookAxis.Y);
	}

	if (bIsDraggingInteractable && ActiveDragInteractableActor.IsValid())
	{
		if (IPSInteractableInterface* Interactable = Cast<IPSInteractableInterface>(ActiveDragInteractableActor.Get()))
		{
			Interactable->OnMouseDragDelta(this, LookAxis.X, LookAxis.Y);
			return;
		}
	}

	AddControllerYawInput(LookAxis.X * MouseLookSensitivity);
	AddControllerPitchInput(-LookAxis.Y * MouseLookSensitivity);
}

void APSPlayerCharacter::HandlePeekLeftStart()
{
	if (bIsCapturedJumpScare)
	{
		return;
	}
	bHoldingPeekLeft = true;
}

void APSPlayerCharacter::HandlePeekLeftStop()
{
	bHoldingPeekLeft = false;
}

void APSPlayerCharacter::HandlePeekRightStart()
{
	if (bIsCapturedJumpScare)
	{
		return;
	}
	bHoldingPeekRight = true;
}

void APSPlayerCharacter::HandlePeekRightStop()
{
	bHoldingPeekRight = false;
}

void APSPlayerCharacter::HandleSprintStart()
{
	if (bIsCapturedJumpScare)
	{
		return;
	}
	bWantsSprint = true;
}

void APSPlayerCharacter::HandleSprintStop()
{
	bWantsSprint = false;
}

void APSPlayerCharacter::HandleCrouchToggle()
{
	if (bIsCapturedJumpScare)
	{
		return;
	}

	if (bIsCrouched)
	{
		UnCrouch();
	}
	else
	{
		bWantsSprint = false;
		Crouch();
	}
}

void APSPlayerCharacter::HandleJumpStart()
{
	if (bIsCapturedJumpScare)
	{
		return;
	}

	// Block jumping under low crawlspace ceilings (+185 cm upward clearance check)
	if (UWorld* World = GetWorld())
	{
		const FVector Start = GetActorLocation();
		const FVector End = Start + FVector(0.0f, 0.0f, 185.0f);
		FCollisionQueryParams Params(SCENE_QUERY_STAT(PSJumpCeilingCheck), false, this);
		FHitResult Hit;
		if (World->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params))
		{
			return;
		}
	}

	// Allow jumping directly from crouch: auto-stand so the player jumps and lands standing
	if (bIsCrouched)
	{
		UnCrouch();
	}

	Jump();
}

void APSPlayerCharacter::HandleJumpStop()
{
	StopJumping();
}

void APSPlayerCharacter::Landed(const FHitResult& Hit)
{
	Super::Landed(Hit);

	const float HalfHeight = GetCapsuleComponent() ? GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 80.0f;
	const FVector FeetLoc = GetActorLocation() - FVector(0.0f, 0.0f, HalfHeight);
	const float Pitch = FMath::FRandRange(0.90f, 1.02f);
	// Jump landing plays the current surface footstep at 1.5x louder volume (0.85 * 1.5 = 1.275)
	PlaySurfaceAwareFootstep(FeetLoc, true, bIsCrouched, 0.85f * 1.5f, Pitch);
	ReportNoiseEvent(PSNoiseTags::Footstep, 0.72f, 1800.0f);
}

void APSPlayerCharacter::HandleInteractStart()
{
	if (bIsCapturedJumpScare)
	{
		return;
	}

	UpdateInteractFocus();

	if (!FocusedInteractableActor.IsValid())
	{
		return;
	}

	AActor* TargetActor = FocusedInteractableActor.Get();
	if (IPSInteractableInterface* Interactable = Cast<IPSInteractableInterface>(TargetActor))
	{
		// E only triggers binary tap (non-drag) interactables; drag interactables use Hold LMB
		if (!Interactable->SupportsMouseDrag())
		{
			Interactable->OnInteract(this);
		}
	}
}

void APSPlayerCharacter::HandleInteractRelease()
{
	if (ActiveDragInteractableActor.IsValid())
	{
		if (IPSInteractableInterface* Interactable = Cast<IPSInteractableInterface>(ActiveDragInteractableActor.Get()))
		{
			Interactable->OnInteractRelease(this);
		}
	}

	ActiveDragInteractableActor.Reset();
	bIsDraggingInteractable = false;
}

void APSPlayerCharacter::HandleEquipFlare()
{
	if (bIsCapturedJumpScare)
	{
		return;
	}

	if (bIsFlareEquipped || PendingEquipTool == EPSEquippedTool::Flare)
	{
		PendingEquipTool = EPSEquippedTool::None;
		SetFlareEquipped(false);
	}
	else if (FlareCount > 0 || bIsHoldingLitFlare)
	{
		RequestEquipTool(EPSEquippedTool::Flare);
	}
}

void APSPlayerCharacter::HandleEquipTablet()
{
	if (bIsCapturedJumpScare || !SignalTrackerComponent)
	{
		return;
	}

	if (SignalTrackerComponent->IsTrackerRaised() || PendingEquipTool == EPSEquippedTool::Tablet)
	{
		PendingEquipTool = EPSEquippedTool::None;
		SignalTrackerComponent->SetTrackerRaised(false);
	}
	else
	{
		RequestEquipTool(EPSEquippedTool::Tablet);
	}
}

void APSPlayerCharacter::HandleEquipAccessCard()
{
	if (bIsCapturedJumpScare || !bHasAccessCard)
	{
		return;
	}

	if (bIsAccessCardEquipped || PendingEquipTool == EPSEquippedTool::AccessCard)
	{
		PendingEquipTool = EPSEquippedTool::None;
		SetAccessCardEquipped(false);
	}
	else
	{
		RequestEquipTool(EPSEquippedTool::AccessCard);
	}
}

void APSPlayerCharacter::HandleIgniteFlare()
{
	if (bIsCapturedJumpScare)
	{
		return;
	}

	// [F] ignites currently held unlit Flare
	if (!bIsFlareEquipped || FlareCount <= 0 || bIsIgnitingFlare || bIsHoldingLitFlare || bIsChargingFlareThrow || bPendingFlareThrowRelease)
	{
		return;
	}

	bIsIgnitingFlare = true;
	FlareIgniteTimer = FlareIgniteDuration;
	UpdateHeldFlareVisibility();

	const FVector StrikeLoc = HeldFlareMesh ? HeldFlareMesh->GetComponentLocation() : GetActorLocation();
	UPSAudioHelper::PlaySpatialSound(this, PSAudioPaths::SFX_Flare_Strike, StrikeLoc, 0.85f, 1.0f);

	// Loud strike sound immediately alerts nearby predators
	ReportNoiseEvent(PSNoiseTags::FlareStrike, 0.9f, 3000.0f);
}

void APSPlayerCharacter::HandlePrimaryActionStart()
{
	if (bIsCapturedJumpScare)
	{
		return;
	}

	UpdateInteractFocus();

	// Priority 1: Hold LMB + Drag Metal Shutter (never interrupted by flare tap)
	if (FocusedInteractableActor.IsValid())
	{
		AActor* TargetActor = FocusedInteractableActor.Get();
		if (IPSInteractableInterface* Interactable = Cast<IPSInteractableInterface>(TargetActor))
		{
			if (Interactable->SupportsMouseDrag())
			{
				Interactable->OnInteract(this);
				ActiveDragInteractableActor = TargetActor;
				bIsDraggingInteractable = true;
				return;
			}
		}
	}

	// Priority 2: When Flare is equipped (lit or unlit), LMB taps the Flare against a nearby wall/surface
	if (bIsFlareEquipped && !bIsChargingFlareThrow && !bPendingFlareThrowRelease)
	{
		HandleTapSurface();
	}
}

void APSPlayerCharacter::ResetFlareThrowState()
{
	bIsChargingFlareThrow = false;
	FlareThrowHoldTime = 0.0f;
	bPendingFlareThrowRelease = false;
	FlareThrowSwingTimer = 0.0f;
}

void APSPlayerCharacter::HandleThrowFlareStart()
{
	if (bIsCapturedJumpScare || !bIsFlareEquipped || bIsIgnitingFlare || bPendingFlareThrowRelease)
	{
		return;
	}

	if (FlareCount <= 0 && !bIsHoldingLitFlare)
	{
		return;
	}

	bIsChargingFlareThrow = true;
	FlareThrowHoldTime = 0.0f;
	FlareTapSwingTimeRemaining = 0.0f;
}

void APSPlayerCharacter::HandleThrowFlareRelease()
{
	if (!bIsChargingFlareThrow)
	{
		return;
	}

	const float HoldTime = FlareThrowHoldTime;
	bIsChargingFlareThrow = false;
	FlareThrowHoldTime = 0.0f;

	if (bIsCapturedJumpScare || !bIsFlareEquipped || bIsIgnitingFlare || (FlareCount <= 0 && !bIsHoldingLitFlare))
	{
		return;
	}

	float LaunchSpeed = FlareThrowTapSpeed;
	float ChargeT = 0.0f;
	if (HoldTime >= FlareThrowTapThreshold)
	{
		ChargeT = FMath::Clamp(
			(HoldTime - FlareThrowTapThreshold) / (FlareThrowMaxChargeTime - FlareThrowTapThreshold),
			0.0f,
			1.0f);
		LaunchSpeed = FMath::Lerp(
			FlareThrowMinChargeSpeed,
			FlareThrowMaxChargeSpeed,
			FMath::SmoothStep(0.0f, 1.0f, ChargeT));
	}

	PendingFlareThrowSpeed = LaunchSpeed;
	PendingFlareThrowUpBoost = FMath::Lerp(155.0f, 250.0f, ChargeT);
	bPendingFlareThrowRelease = true;
	FlareThrowSwingTimer = FlareThrowSwingDuration;

	const float WindupAlpha = FMath::SmoothStep(0.0f, 1.0f, FMath::Clamp(HoldTime / 0.35f, 0.0f, 1.0f));
	FlareThrowStartLoc = FMath::Lerp(HeldFlareIdleLoc, HeldFlareWindupLoc, WindupAlpha);
	FlareThrowStartRot = FMath::Lerp(HeldFlareIdleRot, HeldFlareWindupRot, WindupAlpha);
}

void APSPlayerCharacter::ExecuteFlareThrow(float LaunchSpeed, float UpwardBoost)
{
	if (bIsCapturedJumpScare || !bIsFlareEquipped || bIsIgnitingFlare || !FirstPersonCamera || !GetWorld())
	{
		return;
	}

	if (FlareCount <= 0 && !bIsHoldingLitFlare)
	{
		return;
	}

	const bool bWasLit = bIsHoldingLitFlare;
	const float RemainingTimeToCarryOver = bWasLit
		? FMath::Max(0.1f, HeldFlareRemainingTime)
		: HeldFlareBurnDuration;

	// Decrement inventory count and clear held state on release
	FlareCount = FMath::Max(0, FlareCount - 1);
	bIsFlareEquipped = false;
	FlareEquipAlpha = 0.0f;
	bIsHoldingLitFlare = false;
	HeldFlareRemainingTime = 0.0f;
	StopHeldFlareAudio();
	UpdateHeldFlareVisibility();

	const FVector CamLoc = FirstPersonCamera->GetComponentLocation();
	const FVector CamFwd = FirstPersonCamera->GetForwardVector();
	const FVector SpawnLoc = CamLoc + CamFwd * 65.0f;
	const FRotator SpawnRot = FirstPersonCamera->GetComponentRotation();

	FActorSpawnParameters SpawnParams;
	SpawnParams.Owner = this;
	SpawnParams.Instigator = this;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;

	if (APSFlareActor* ThrownFlare = GetWorld()->SpawnActor<APSFlareActor>(APSFlareActor::StaticClass(), SpawnLoc, SpawnRot, SpawnParams))
	{
		const FVector ThrowImpulse = CamFwd * LaunchSpeed + FVector(0.0f, 0.0f, UpwardBoost);
		ThrownFlare->LaunchFlare(ThrowImpulse, this, RemainingTimeToCarryOver, bWasLit);
	}

	const float ChargeFrac = FMath::Clamp(
		(LaunchSpeed - FlareThrowTapSpeed) / FMath::Max(1.0f, FlareThrowMaxChargeSpeed - FlareThrowTapSpeed),
		0.0f,
		1.0f);
	TriggerCameraShake(FMath::Lerp(0.16f, 0.34f, ChargeFrac), 0.12f);
}

void APSPlayerCharacter::HandlePickupFlare()
{
	if (bIsCapturedJumpScare)
	{
		return;
	}

	UpdateDroppedFlareFocus();

	// Priority 1: Pick up nearby Access Card
	if (APSAccessCardPickup* TargetCard = FocusedAccessCard.Get())
	{
		if (!TargetCard->IsPickedUp())
		{
			TargetCard->OnPickedUp(this);
			FocusedAccessCard.Reset();
			return;
		}
	}

	// Priority 2: Pick up nearby dropped Flare (lit or unlit)
	APSFlareActor* TargetFlare = FocusedDroppedFlare.Get();
	if (!TargetFlare || !TargetFlare->CanBePickedUp())
	{
		// Priority 3 (Unified [G]): No pickup target focused -> begin flare throw wind-up/charge if holding a flare
		if (bIsFlareEquipped)
		{
			HandleThrowFlareStart();
		}
		return;
	}

	const bool bPickedLit = TargetFlare->IsLit();
	const float PickedRemaining = TargetFlare->GetRemainingBurnTime();

	// If already holding a lit flare: only pocket unlit flares if inventory has room
	if (bIsHoldingLitFlare)
	{
		if (!bPickedLit && FlareCount < MaxFlares)
		{
			FlareCount = FMath::Min(MaxFlares, FlareCount + 1);
			TargetFlare->Destroy();
			FocusedDroppedFlare.Reset();
		}
		return;
	}

	// Restore picked-up flare directly into the player's hand with exact lit state & remaining burn time
	FlareCount = FMath::Min(MaxFlares, FlareCount + 1);
	if (SignalTrackerComponent && SignalTrackerComponent->IsTrackerRaised())
	{
		SignalTrackerComponent->SetTrackerRaised(false);
	}
	if (bIsAccessCardEquipped)
	{
		SetAccessCardEquipped(false);
	}

	bIsFlareEquipped = true;
	bIsIgnitingFlare = false;
	FlareIgniteTimer = 0.0f;
	bIsHoldingLitFlare = bPickedLit;
	HeldFlareRemainingTime = bPickedLit ? FMath::Clamp(PickedRemaining, 0.1f, HeldFlareBurnDuration) : 0.0f;
	HeldFlareNoiseTimer = 0.5f;

	StopHeldFlareAudio();
	if (bIsHoldingLitFlare)
	{
		USceneComponent* AttachTarget = HeldFlareMesh ? static_cast<USceneComponent*>(HeldFlareMesh) : static_cast<USceneComponent*>(FirstPersonCamera);
		HeldFlareAudioComp = UPSAudioHelper::SpawnAttachedLoop(AttachTarget, PSAudioPaths::SFX_Flare_BurnLoop, true, 0.65f);
	}

	TargetFlare->Destroy();
	FocusedDroppedFlare.Reset();
	UpdateHeldFlareVisibility();
}

void APSPlayerCharacter::HandleTapSurface()
{
	if (bIsCapturedJumpScare || !FirstPersonCamera || !bIsFlareEquipped)
	{
		return;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const FVector TraceStart = FirstPersonCamera->GetComponentLocation();
	const FVector TraceEnd = TraceStart + FirstPersonCamera->GetForwardVector() * FlareTapTraceRange;

	FCollisionQueryParams Params(SCENE_QUERY_STAT(PSSurfaceTapTrace), false, this);
	FHitResult Hit;
	if (!World->LineTraceSingleByChannel(Hit, TraceStart, TraceEnd, ECC_Visibility, Params))
	{
		return;
	}

	// Exact Milestone 18A Surface Mapping:
	// Floor tap -> SurfaceType 0 -> Player_Flare_Tap_Metal (Sounds/Player/flare-metal.mp3)
	// Wall tap  -> SurfaceType 2 -> Player_Flare_Tap_Object (Sounds/Player/flare-object.mp3)
	// Prop/Obj  -> SurfaceType 1 -> Player_Flare_Tap_Ground (Sounds/Player/flare-ground.mp3)
	uint8 SurfaceType = 1; // Default: Object/Prop -> flare-ground.mp3
	if (Hit.ImpactNormal.Z > 0.65f)
	{
		SurfaceType = 0; // Floor -> flare-metal.mp3
	}
	else
	{
		FString CombinedNames;
		if (const AActor* HitActor = Hit.GetActor())
		{
			CombinedNames += HitActor->GetName();
			CombinedNames += TEXT(" ");
		}
		if (const UPrimitiveComponent* HitComp = Hit.GetComponent())
		{
			CombinedNames += HitComp->GetName();
			CombinedNames += TEXT(" ");
			if (const UStaticMeshComponent* SMC = Cast<UStaticMeshComponent>(HitComp))
			{
				if (const UStaticMesh* SM = SMC->GetStaticMesh())
				{
					CombinedNames += SM->GetName();
				}
			}
		}

		static const TCHAR* WallKeywords[] = {
			TEXT("Wall"), TEXT("Door"), TEXT("Bulkhead"), TEXT("Hall"),
			TEXT("Bridge"), TEXT("Ceiling"), TEXT("Pillar"), TEXT("Frame"),
			TEXT("Corridor"), TEXT("Arch"), TEXT("Panel")
		};
		for (const TCHAR* Keyword : WallKeywords)
		{
			if (CombinedNames.Contains(Keyword, ESearchCase::IgnoreCase))
			{
				SurfaceType = 2; // Wall -> flare-object.mp3
				break;
			}
		}
	}

	// Escalate across 5 distinct levels (stays at Level 5 if tapping continues; resets to 0 after 4.5s without tapping)
	TapChainCount = FMath::Clamp(TapChainCount + 1, 1, 5);
	TapChainResetTimer = TapChainResetDuration;

	// 5 distinct hearing radii: 10m -> 15m -> 20m -> 25m -> 30m
	static const float LevelRadii[5] = { 1000.0f, 1500.0f, 2000.0f, 2500.0f, 3000.0f };
	static const float LevelLoudness[5] = { 0.64f, 0.73f, 0.82f, 0.91f, 1.00f };
	static const float LevelVolumes[5] = { 1.20f, 1.38f, 1.56f, 1.74f, 1.92f };
	const int32 LevelIdx = FMath::Clamp(TapChainCount - 1, 0, 4);

	const float NoiseRadius = LevelRadii[LevelIdx];
	const float Loudness = LevelLoudness[LevelIdx];
	const float TapVolume = LevelVolumes[LevelIdx];
	const float TapPitch = FMath::FRandRange(0.95f, 1.06f);
	UPSAudioHelper::PlayFlareTapSurfaceSound(World, Hit.ImpactPoint, SurfaceType, TapVolume, TapPitch);

	// Trigger crisp flare tap-swing animation + subtle micro camera bump
	FlareTapSwingTimeRemaining = FlareTapSwingDuration;
	TriggerCameraShake(0.24f, 0.12f);

	// Alert Raptor AI hearing at impact point & record debug ping
	UAISense_Hearing::ReportNoiseEvent(World, Hit.ImpactPoint, Loudness, this, NoiseRadius, PSNoiseTags::SurfaceTap);
	RecordNoiseDebugPing(Hit.ImpactPoint, PSNoiseTags::SurfaceTap, Loudness);

	// Crisp temporary HUD cue (visible for 2.0s even when [Tab] debug overlay is off)
	const int32 RadiusMeters = FMath::RoundToInt(NoiseRadius / 100.0f);
	TapCueText = FString::Printf(TEXT("TAP x%d - %dm"), TapChainCount, RadiusMeters);
	TapCueTimeRemaining = TapCueDisplayDuration;
}

void APSPlayerCharacter::UpdateFlareTapState(float DeltaTime)
{
	if (TapChainResetTimer > 0.0f)
	{
		TapChainResetTimer = FMath::Max(0.0f, TapChainResetTimer - DeltaTime);
		if (TapChainResetTimer <= 0.0f)
		{
			TapChainCount = 0;
		}
	}

	if (TapCueTimeRemaining > 0.0f)
	{
		TapCueTimeRemaining = FMath::Max(0.0f, TapCueTimeRemaining - DeltaTime);
		if (TapCueTimeRemaining <= 0.0f)
		{
			TapCueText.Empty();
		}
	}

	if (!HeldFlarePivot)
	{
		return;
	}

	const float EasedFlareEquip = FMath::SmoothStep(0.0f, 1.0f, FlareEquipAlpha);
	const FVector EquipOffset(0.0f, 0.0f, ItemEquipLowerOffsetZ * (1.0f - EasedFlareEquip));

	if (bIsChargingFlareThrow)
	{
		if (!bIsFlareEquipped || bIsCapturedJumpScare || bIsIgnitingFlare || (FlareCount <= 0 && !bIsHoldingLitFlare))
		{
			ResetFlareThrowState();
			HeldFlarePivot->SetRelativeLocation(HeldFlareIdleLoc + EquipOffset);
			HeldFlarePivot->SetRelativeRotation(HeldFlareIdleRot);
		}
		else
		{
			FlareThrowHoldTime = FMath::Clamp(FlareThrowHoldTime + DeltaTime, 0.0f, FlareThrowMaxChargeTime);
			const float PoseAlpha = FMath::SmoothStep(0.0f, 1.0f, FMath::Clamp(FlareThrowHoldTime / 0.35f, 0.0f, 1.0f));
			const float ChargeAlpha = FMath::Clamp(FlareThrowHoldTime / FlareThrowMaxChargeTime, 0.0f, 1.0f);
			const float Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0f;
			const float TremorAmp = FMath::Lerp(0.06f, 0.50f, ChargeAlpha);
			const FVector TremorLoc(
				0.0f,
				FMath::Sin(Now * 34.0f) * TremorAmp,
				FMath::Cos(Now * 29.0f) * TremorAmp * 0.8f);
			const FRotator TremorRot(
				FMath::Sin(Now * 31.0f) * TremorAmp * 2.2f,
				0.0f,
				FMath::Cos(Now * 37.0f) * TremorAmp * 2.6f);

			const FVector TargetLoc = FMath::Lerp(HeldFlareIdleLoc, HeldFlareWindupLoc, PoseAlpha) + TremorLoc;
			const FRotator TargetRot = FMath::Lerp(HeldFlareIdleRot, HeldFlareWindupRot, PoseAlpha) + TremorRot;
			HeldFlarePivot->SetRelativeLocation(TargetLoc + EquipOffset);
			HeldFlarePivot->SetRelativeRotation(TargetRot);
		}
	}
	else if (FlareThrowSwingTimer > 0.0f && FlareThrowSwingDuration > KINDA_SMALL_NUMBER)
	{
		FlareThrowSwingTimer = FMath::Max(0.0f, FlareThrowSwingTimer - DeltaTime);
		const float Progress = FMath::Clamp(1.0f - (FlareThrowSwingTimer / FlareThrowSwingDuration), 0.0f, 1.0f);
		const float ForwardT = FMath::InterpEaseOut(0.0f, 1.0f, FMath::Clamp(Progress / 0.40f, 0.0f, 1.0f), 2.4f);

		const FVector TargetLoc = FMath::Lerp(FlareThrowStartLoc, HeldFlareThrowReleaseLoc, ForwardT);
		const FRotator TargetRot = FMath::Lerp(FlareThrowStartRot, HeldFlareThrowReleaseRot, ForwardT);
		HeldFlarePivot->SetRelativeLocation(TargetLoc + EquipOffset);
		HeldFlarePivot->SetRelativeRotation(TargetRot);

		if (bPendingFlareThrowRelease && Progress >= 0.32f)
		{
			bPendingFlareThrowRelease = false;
			ExecuteFlareThrow(PendingFlareThrowSpeed, PendingFlareThrowUpBoost);
		}
	}
	else if (FlareTapSwingTimeRemaining > 0.0f && FlareTapSwingDuration > KINDA_SMALL_NUMBER)
	{
		FlareTapSwingTimeRemaining = FMath::Max(0.0f, FlareTapSwingTimeRemaining - DeltaTime);
		const float Progress = FMath::Clamp(1.0f - (FlareTapSwingTimeRemaining / FlareTapSwingDuration), 0.0f, 1.0f);

		FVector TargetLoc = HeldFlareIdleLoc;
		FRotator TargetRot = HeldFlareIdleRot;

		if (Progress < 0.35f)
		{
			const float T = FMath::InterpEaseOut(0.0f, 1.0f, Progress / 0.35f, 2.2f);
			TargetLoc = FMath::Lerp(HeldFlareIdleLoc, HeldFlareTapLoc, T);
			TargetRot = FMath::Lerp(HeldFlareIdleRot, HeldFlareTapRot, T);
		}
		else if (Progress < 0.55f)
		{
			const float T = (Progress - 0.35f) / 0.20f;
			TargetLoc = FMath::Lerp(HeldFlareTapLoc, HeldFlareRecoilLoc, T);
			TargetRot = FMath::Lerp(HeldFlareTapRot, HeldFlareRecoilRot, T);
		}
		else
		{
			const float T = FMath::SmoothStep(0.0f, 1.0f, (Progress - 0.55f) / 0.45f);
			TargetLoc = FMath::Lerp(HeldFlareRecoilLoc, HeldFlareIdleLoc, T);
			TargetRot = FMath::Lerp(HeldFlareRecoilRot, HeldFlareIdleRot, T);
		}

		HeldFlarePivot->SetRelativeLocation(TargetLoc + EquipOffset);
		HeldFlarePivot->SetRelativeRotation(TargetRot);
	}
	else
	{
		HeldFlarePivot->SetRelativeLocation(HeldFlareIdleLoc + EquipOffset);
		HeldFlarePivot->SetRelativeRotation(HeldFlareIdleRot);
	}
}

void APSPlayerCharacter::UpdateMovementAndStamina(float DeltaTime)
{
	UCharacterMovementComponent* MoveComp = GetCharacterMovement();
	if (!MoveComp)
	{
		return;
	}

	const float HorizontalSpeed = GetVelocity().Size2D();
	const bool bIsMoving = HorizontalSpeed > 25.0f;

	if (bStaminaExhausted && CurrentStamina >= 15.0f)
	{
		bStaminaExhausted = false;
	}

	const bool bCanSprint = bWantsSprint && !bIsCrouched && bIsMoving && !bStaminaExhausted && CurrentStamina > 0.0f;
	bIsSprinting = bCanSprint;

	if (bIsSprinting)
	{
		MoveComp->MaxWalkSpeed = SprintSpeed;
		CurrentStamina = FMath::Max(0.0f, CurrentStamina - StaminaDrainRate * DeltaTime);
		StaminaRegenDelayTimer = StaminaRegenDelay;

		if (CurrentStamina <= 0.0f)
		{
			bStaminaExhausted = true;
			bIsSprinting = false;
			MoveComp->MaxWalkSpeed = WalkSpeed;
		}
	}
	else
	{
		MoveComp->MaxWalkSpeed = WalkSpeed;
		if (StaminaRegenDelayTimer > 0.0f)
		{
			StaminaRegenDelayTimer = FMath::Max(0.0f, StaminaRegenDelayTimer - DeltaTime);
		}
		else if (CurrentStamina < MaxStamina)
		{
			CurrentStamina = FMath::Min(MaxStamina, CurrentStamina + StaminaRegenRate * DeltaTime);
		}
	}
}

bool APSPlayerCharacter::IsInMetalCrawlspaceZone() const
{
	const FVector PlayerLoc = GetActorLocation();

	// Explicit bounds for all 3 Sector B metallic HVAC crawlspace ducts (including elevated Crawlspace #3 at Z >= 140 cm)
	const bool bInCrawlspace1 =
		(PlayerLoc.X >= 5960.0f && PlayerLoc.X <= 7840.0f &&
		 PlayerLoc.Y >= 3740.0f && PlayerLoc.Y <= 4020.0f &&
		 PlayerLoc.Z <= 145.0f);
	const bool bInCrawlspace2 =
		(PlayerLoc.X >= 8620.0f && PlayerLoc.X <= 8915.0f &&
		 PlayerLoc.Y >= 1720.0f && PlayerLoc.Y <= 3280.0f &&
		 PlayerLoc.Z <= 145.0f);
	const bool bInCrawlspace3 =
		(PlayerLoc.X >= 5000.0f && PlayerLoc.X <= 5400.0f &&
		 PlayerLoc.Y >= 4260.0f && PlayerLoc.Y <= 4540.0f &&
		 PlayerLoc.Z >= 140.0f && PlayerLoc.Z <= 305.0f);

	if (bInCrawlspace1 || bInCrawlspace2 || bInCrawlspace3)
	{
		return true;
	}

	if (!bIsCrouched)
	{
		return false;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}

	// Check if concealed inside a Crawlspace / HVAC / Vent hiding spot
	for (TActorIterator<APSHidingSpot> It(World); It; ++It)
	{
		const APSHidingSpot* Spot = *It;
		if (Spot && Spot->IsPlayerConcealed())
		{
			const FString LabelStr = Spot->SpotLabel.ToString();
			if (LabelStr.Contains(TEXT("Crawl"), ESearchCase::IgnoreCase) ||
				LabelStr.Contains(TEXT("HVAC"), ESearchCase::IgnoreCase) ||
				LabelStr.Contains(TEXT("Vent"), ESearchCase::IgnoreCase) ||
				LabelStr.Contains(TEXT("Duct"), ESearchCase::IgnoreCase))
			{
				return true;
			}
		}
	}

	// Overhead ceiling trace from floor level: < 160 cm clearance while crouched indicates HVAC crawlspace
	const float HalfHeight = GetCapsuleComponent() ? GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 44.0f;
	const FVector FloorLoc = PlayerLoc - FVector(0.0f, 0.0f, HalfHeight);
	const FVector TraceStart = FloorLoc + FVector(0.0f, 0.0f, 12.0f);
	const FVector TraceEnd = FloorLoc + FVector(0.0f, 0.0f, 160.0f);

	FCollisionQueryParams Params(SCENE_QUERY_STAT(PSCrawlspaceCeilingTrace), false, this);
	FHitResult Hit;
	return World->LineTraceSingleByChannel(Hit, TraceStart, TraceEnd, ECC_Visibility, Params);
}

bool APSPlayerCharacter::IsInBrokenGlassZone() const
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}

	const FVector PlayerLoc = GetActorLocation();
	const FVector2D PlayerXY(PlayerLoc.X, PlayerLoc.Y);

	for (TActorIterator<APSBrokenGlassTrap> It(World); It; ++It)
	{
		const APSBrokenGlassTrap* GlassTrap = *It;
		if (!GlassTrap)
		{
			continue;
		}

		const FVector TrapLoc = GlassTrap->GetActorLocation();
		const float HalfX = FMath::Max(160.0f, GlassTrap->TrapHalfExtent.X + 45.0f);
		const float HalfY = FMath::Max(160.0f, GlassTrap->TrapHalfExtent.Y + 45.0f);
		if (FMath::Abs(PlayerXY.X - TrapLoc.X) <= HalfX &&
			FMath::Abs(PlayerXY.Y - TrapLoc.Y) <= HalfY &&
			FMath::Abs(PlayerLoc.Z - TrapLoc.Z) <= 180.0f)
		{
			return true;
		}
	}

	return false;
}

bool APSPlayerCharacter::IsInWetFloorZone() const
{
	const FVector PlayerLoc = GetActorLocation();

	// Zone 2 breached specimen vat puddle zones (~420 cm radius)
	static const FVector2D BreachedVatCenters[] = {
		FVector2D(3900.0f, 2950.0f),
		FVector2D(2900.0f, 4450.0f),
	};
	constexpr float VatPuddleRadiusSq = 420.0f * 420.0f;
	const FVector2D PlayerXY(PlayerLoc.X, PlayerLoc.Y);

	for (const FVector2D& VatXY : BreachedVatCenters)
	{
		if (FVector2D::DistSquared(PlayerXY, VatXY) <= VatPuddleRadiusSq)
		{
			return true;
		}
	}

	return false;
}

bool APSPlayerCharacter::IsInWideHallZone() const
{
	if (const UWorld* World = GetWorld())
	{
		const FString MapName = World->GetMapName();
		if (MapName.Contains(TEXT("ResearchFacility"), ESearchCase::IgnoreCase) ||
			MapName.Contains(TEXT("SciFiFacility"), ESearchCase::IgnoreCase))
		{
			return true;
		}
	}

	const FVector PlayerLoc = GetActorLocation();

	// Zone 2 Central Cryo-Specimen Observation Hub (X=[2500..4300], Y=[2500..4900])
	const bool bInObservationHub =
		(PlayerLoc.X >= 2500.0f && PlayerLoc.X <= 4300.0f &&
		 PlayerLoc.Y >= 2500.0f && PlayerLoc.Y <= 4900.0f);

	// Zone 4 Extraction Bulkhead Bay (X=[6000..9200], Y=[5000..7200])
	const bool bInExtractionBay =
		(PlayerLoc.X >= 6000.0f && PlayerLoc.X <= 9200.0f &&
		 PlayerLoc.Y >= 5000.0f && PlayerLoc.Y <= 7200.0f);

	return bInObservationHub || bInExtractionBay;
}

void APSPlayerCharacter::PlaySurfaceAwareFootstep(
	const FVector& FeetLoc,
	bool bSprintStep,
	bool bCrouchStep,
	float Volume,
	float Pitch)
{
	// Lower overall player movement volume by 20% (0.80x) for balanced stealth mix
	constexpr float PlayerMovementVolumeScale = 0.80f;
	const float ScaledVolume = Volume * PlayerMovementVolumeScale;

	// Play metal vent audio ONLY when actually inside a real metal crawlspace/vent
	if (IsInMetalCrawlspaceZone())
	{
		const float VentVol = bSprintStep ? (ScaledVolume * 1.12f) : ScaledVolume;
		const float VentPitch = bSprintStep ? (Pitch * 1.06f) : Pitch;
		UPSAudioHelper::PlayRandomPlayerMetalVent(this, FeetLoc, VentVol, VentPitch);
		return;
	}

	if (IsInBrokenGlassZone())
	{
		UPSAudioHelper::PlayRandomPlayerWalkGlass(this, FeetLoc, ScaledVolume, Pitch);
		return;
	}

	if (IsInWetFloorZone())
	{
		if (bSprintStep)
		{
			UPSAudioHelper::PlayRandomPlayerRunWater(this, FeetLoc, ScaledVolume, Pitch);
		}
		else
		{
			UPSAudioHelper::PlayRandomPlayerWalkWater(this, FeetLoc, ScaledVolume, Pitch);
		}
		return;
	}

	// Default facility corridors, rooms, walk/crouch/sprint & jump landings -> footstep-concrete.mp3
	const float ConcreteVol = bSprintStep ? (ScaledVolume * 1.12f) : ScaledVolume;
	const float ConcretePitch = bSprintStep ? (Pitch * 1.05f) : (bCrouchStep ? (Pitch * 0.96f) : Pitch);
	UPSAudioHelper::PlayRandomPlayerWalkConcrete(this, FeetLoc, ConcreteVol, ConcretePitch);
}

void APSPlayerCharacter::UpdateFootstepNoise(float DeltaTime)
{
	const UCharacterMovementComponent* MoveComp = GetCharacterMovement();
	if (!MoveComp || !MoveComp->IsMovingOnGround())
	{
		return;
	}

	const float Speed2D = GetVelocity().Size2D();
	if (Speed2D < 35.0f)
	{
		FootstepTimer = FMath::Min(FootstepTimer, 0.15f);
		return;
	}

	FootstepTimer -= DeltaTime;
	if (FootstepTimer <= 0.0f)
	{
		const float HalfHeight = GetCapsuleComponent() ? GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 80.0f;
		const FVector FeetLoc = GetActorLocation() - FVector(0.0f, 0.0f, HalfHeight);
		const float Pitch = FMath::FRandRange(0.94f, 1.06f);

		if (bIsSprinting)
		{
			PlaySurfaceAwareFootstep(FeetLoc, true, false, 0.85f, Pitch);
			ReportNoiseEvent(PSNoiseTags::Footstep, 1.0f, 3200.0f);
			FootstepTimer = 0.30f;
		}
		else if (bIsCrouched)
		{
			PlaySurfaceAwareFootstep(FeetLoc, false, true, 0.42f, Pitch);
			// Crouched movement is completely silent to AI (0 m alert radius — no ReportNoiseEvent)
			FootstepTimer = 0.65f;
		}
		else
		{
			PlaySurfaceAwareFootstep(FeetLoc, false, false, 0.65f, Pitch);
			ReportNoiseEvent(PSNoiseTags::Footstep, 0.45f, 1600.0f);
			FootstepTimer = 0.48f;
		}
	}
}

void APSPlayerCharacter::UpdateFlareState(float DeltaTime)
{
	if (bIsIgnitingFlare)
	{
		FlareIgniteTimer -= DeltaTime;
		if (FlareIgniteTimer <= 0.0f)
		{
			bIsIgnitingFlare = false;
			bIsHoldingLitFlare = true;
			HeldFlareRemainingTime = HeldFlareBurnDuration;
			HeldFlareNoiseTimer = 0.5f;

			UpdateHeldFlareVisibility();

			StopHeldFlareAudio();
			USceneComponent* AttachTarget = HeldFlareMesh ? static_cast<USceneComponent*>(HeldFlareMesh) : static_cast<USceneComponent*>(FirstPersonCamera);
			HeldFlareAudioComp = UPSAudioHelper::SpawnAttachedLoop(AttachTarget, PSAudioPaths::SFX_Flare_BurnLoop, true, 0.65f);
		}
	}

	if (bIsHoldingLitFlare)
	{
		HeldFlareRemainingTime -= DeltaTime;
		HeldFlareFlickerPhase += DeltaTime * 24.0f;

		if (bIsFlareEquipped || FlareEquipAlpha > KINDA_SMALL_NUMBER)
		{
			UpdateHeldFlareVFX(DeltaTime);
		}

		HeldFlareNoiseTimer -= DeltaTime;
		if (HeldFlareNoiseTimer <= 0.0f)
		{
			HeldFlareNoiseTimer = 2.0f;
			ReportNoiseEvent(PSNoiseTags::FlareActive, 0.6f, 2200.0f);
		}

		if (HeldFlareRemainingTime <= 0.0f)
		{
			HeldFlareRemainingTime = 0.0f;
			bIsHoldingLitFlare = false;
			FlareCount = FMath::Max(0, FlareCount - 1);
			bIsFlareEquipped = false;
			FlareEquipAlpha = 0.0f;
			ResetFlareThrowState();
			StopHeldFlareAudio();
			UpdateHeldFlareVisibility();
		}
	}
}

void APSPlayerCharacter::UpdateHeldFlareVFX(float DeltaTime)
{
	const float Fade = FMath::Clamp(HeldFlareRemainingTime / 5.0f, 0.0f, 1.0f);
	const float Sputter = 1.0f
		+ 0.20f * FMath::Sin(HeldFlareFlickerPhase)
		+ 0.12f * FMath::Sin(HeldFlareFlickerPhase * 2.7f)
		+ 0.07f * FMath::Sin(HeldFlareFlickerPhase * 6.1f);

	const FVector CamLoc = FirstPersonCamera
		? FirstPersonCamera->GetComponentLocation()
		: (GetActorLocation() + FVector(0.0f, 0.0f, CurrentCameraEyeZ));
	const FVector TipWorldLoc = HeldFlareTipAnchor ? HeldFlareTipAnchor->GetComponentLocation() : GetActorLocation();
	// Outward tip axis of held SM_PS_Flare in world space (strictly along flare stick's local -Y axis)
	const FVector TipAxis = HeldFlareTipAnchor
		? -HeldFlareTipAnchor->GetComponentTransform().GetUnitAxis(EAxis::Y)
		: FVector::UpVector;
	FVector TipRight, TipUp;
	TipAxis.FindBestAxisVectors(TipRight, TipUp);

	auto MakeBillboardQuat = [&CamLoc](const FVector& QuadLoc, float SpinRad) -> FQuat
	{
		const FVector ToCam = (CamLoc - QuadLoc).GetSafeNormal();
		const FQuat FaceQuat = FRotationMatrix::MakeFromZ(ToCam.IsNearlyZero() ? FVector::ForwardVector : ToCam).ToQuat();
		return FaceQuat * FQuat(FVector::UpVector, SpinRad);
	};

	if (HeldFlareLight)
	{
		HeldFlareLight->SetIntensity(3800.0f * Sputter * Fade);
	}

	// Short, thick, sparky chemical road-flare nozzle flame strictly in HeldFlareTipAnchor LOCAL space along -Y axis
	if (HeldFlamePlumePrimary)
	{
		const float WScale = FMath::Clamp(0.056f + 0.011f * Sputter, 0.046f, 0.072f) * Fade;
		const float HScale = FMath::Clamp(0.036f + 0.009f * Sputter, 0.028f, 0.050f) * Fade;
		const float AxialTwistDeg = FMath::Sin(HeldFlareFlickerPhase * 0.72f) * 8.0f;
		HeldFlamePlumePrimary->SetRelativeLocation(FVector(0.0f, -28.0f * HScale, 0.0f));
		HeldFlamePlumePrimary->SetRelativeScale3D(FVector(WScale, HScale, WScale));
		HeldFlamePlumePrimary->SetRelativeRotation(FRotator(AxialTwistDeg, 0.0f, 0.0f));
	}
	if (HeldFlamePlumeSecondary)
	{
		const float WScale = FMath::Clamp(0.048f + 0.009f * Sputter, 0.038f, 0.062f) * Fade;
		const float HScale = FMath::Clamp(0.031f + 0.008f * Sputter, 0.024f, 0.044f) * Fade;
		const float AxialTwistDeg = 90.0f + FMath::Cos(HeldFlareFlickerPhase * 0.95f) * 10.0f;
		HeldFlamePlumeSecondary->SetRelativeLocation(FVector(0.0f, -26.0f * HScale, 0.0f));
		HeldFlamePlumeSecondary->SetRelativeScale3D(FVector(WScale, HScale, WScale));
		HeldFlamePlumeSecondary->SetRelativeRotation(FRotator(AxialTwistDeg, 0.0f, 0.0f));
	}
	if (HeldFlareTipMaterial)
	{
		HeldFlareTipMaterial->SetScalarParameterValue(TEXT("TipGlowIntensity"), 6.0f * Sputter * Fade);
	}

	// Update 5 tiny, delicate red-orange pinprick sparks shooting briefly straight out along held flare stick axis
	constexpr float SparkGravity = 160.0f;
	for (int32 i = 0; i < HeldSparkMeshes.Num(); ++i)
	{
		UStaticMeshComponent* Spark = HeldSparkMeshes[i];
		if (!Spark)
		{
			continue;
		}

		HeldSparkAges[i] += DeltaTime;
		if (HeldSparkAges[i] >= HeldSparkLifetimes[i])
		{
			HeldSparkAges[i] = 0.0f;
			HeldSparkLifetimes[i] = FMath::FRandRange(0.12f, 0.26f);
			const float Az = FMath::FRandRange(0.0f, UE_TWO_PI);
			const FVector RadialDir = TipRight * FMath::Cos(Az) + TipUp * FMath::Sin(Az);
			HeldSparkPositions[i] = TipWorldLoc + TipAxis * FMath::FRandRange(0.4f, 1.6f) + RadialDir * FMath::FRandRange(0.0f, 0.6f);
			const float ForwardSpeed = FMath::FRandRange(55.0f, 110.0f);
			const float ConeSpread = FMath::FRandRange(5.0f, 18.0f);
			HeldSparkVelocities[i] = TipAxis * ForwardSpeed + RadialDir * ConeSpread;
		}
		else
		{
			HeldSparkVelocities[i].Z -= SparkGravity * DeltaTime;
			HeldSparkPositions[i] += HeldSparkVelocities[i] * DeltaTime;
		}

		const float LifeFrac = FMath::Clamp(HeldSparkAges[i] / FMath::Max(0.05f, HeldSparkLifetimes[i]), 0.0f, 1.0f);
		const float SparkAlpha = (1.0f - LifeFrac) * (1.0f - LifeFrac) * Fade;
		const float SSize = HeldSparkSizes[i] * FMath::Lerp(1.05f, 0.45f, LifeFrac);

		Spark->SetWorldLocation(HeldSparkPositions[i]);
		Spark->SetWorldRotation(MakeBillboardQuat(HeldSparkPositions[i], LifeFrac * 1.8f + static_cast<float>(i)));
		Spark->SetWorldScale3D(FVector(SSize, SSize * 1.25f, SSize));

		if (UMaterialInstanceDynamic* SMat = HeldSparkMaterials[i])
		{
			SMat->SetScalarParameterValue(TEXT("Intensity"), 7.0f * SparkAlpha);
		}
	}

	// Rich red-orange billowing camera-facing wispy billboard smoke puffs from held flare tip
	const float Elapsed = FMath::Clamp(HeldFlareBurnDuration - HeldFlareRemainingTime, 0.0f, HeldFlareBurnDuration);
	const float ThinAlpha = FMath::Clamp((Elapsed - 10.0f) / 50.0f, 0.0f, 1.0f);
	const float BaseOpacity = FMath::Lerp(0.50f, 0.06f, FMath::Pow(ThinAlpha, 0.85f));

	for (int32 i = 0; i < HeldSmokePuffMeshes.Num(); ++i)
	{
		UStaticMeshComponent* Puff = HeldSmokePuffMeshes[i];
		if (!Puff)
		{
			continue;
		}

		HeldSmokePuffPhases[i] = FMath::Fmod(HeldSmokePuffPhases[i] + DeltaTime * 0.56f, 1.0f);
		const float T = HeldSmokePuffPhases[i];
		const FVector2D Drift = HeldSmokePuffDriftDirs[i];
		const float RiseZ = T * FMath::Lerp(68.0f, 108.0f, ThinAlpha);
		const float Swirl = FMath::Sin(T * 4.8f + static_cast<float>(i) * 1.9f) * (6.5f + 7.0f * ThinAlpha) * T;
		const float JetPush = 6.0f + 12.0f * FMath::Min(T * 2.8f, 1.0f);
		const FVector PuffLoc = TipWorldLoc
			+ TipAxis * JetPush
			+ FVector(
				Drift.X * (18.0f * T) + Swirl,
				Drift.Y * (18.0f * T) - Swirl * 0.55f,
				2.0f + RiseZ);
		Puff->SetWorldLocation(PuffLoc);

		if (HeldSmokePuffAngles.IsValidIndex(i) && HeldSmokePuffSpinRates.IsValidIndex(i))
		{
			HeldSmokePuffAngles[i] = FMath::Fmod(HeldSmokePuffAngles[i] + HeldSmokePuffSpinRates[i] * DeltaTime, UE_TWO_PI);
			Puff->SetWorldRotation(MakeBillboardQuat(PuffLoc, HeldSmokePuffAngles[i]));
		}

		const float SizeJitter = HeldSmokePuffSizeScales.IsValidIndex(i) ? HeldSmokePuffSizeScales[i] : 1.0f;
		const float ScaleVal = FMath::Lerp(0.20f, 0.86f, FMath::Pow(T, 0.70f)) * SizeJitter;
		Puff->SetWorldScale3D(FVector(ScaleVal));

		if (UMaterialInstanceDynamic* PuffMat = HeldSmokePuffMaterials[i])
		{
			const float EnvAlpha = (T < 0.20f) ? (T / 0.20f) : FMath::Pow(1.0f - (T - 0.20f) / 0.80f, 1.30f);
			PuffMat->SetScalarParameterValue(TEXT("SmokeOpacity"), BaseOpacity * EnvAlpha * Fade);

			// Rich red-orange / crimson-smoke right out of flame tip -> smoky reddish-grey haze
			const FLinearColor SmokeTint = FLinearColor::LerpUsingHSV(
				FLinearColor(0.95f, 0.24f, 0.06f, 1.0f),
				FLinearColor(0.24f, 0.12f, 0.11f, 1.0f),
				FMath::Clamp(T * 1.15f, 0.0f, 1.0f));
			PuffMat->SetVectorParameterValue(TEXT("SmokeColor"), SmokeTint);
		}
	}
}

void APSPlayerCharacter::StopHeldFlareAudio()
{
	if (HeldFlareAudioComp)
	{
		HeldFlareAudioComp->Stop();
		HeldFlareAudioComp->DestroyComponent();
		HeldFlareAudioComp = nullptr;
	}
}

void APSPlayerCharacter::UpdateInteractFocus()
{
	// Auto-release drag if player walks too far from the dragged object
	if (bIsDraggingInteractable)
	{
		if (!ActiveDragInteractableActor.IsValid() ||
			FVector::Dist(GetActorLocation(), ActiveDragInteractableActor->GetActorLocation()) > InteractRange + 80.0f)
		{
			HandleInteractRelease();
		}
		else if (const IPSInteractableInterface* DragInteractable = Cast<IPSInteractableInterface>(ActiveDragInteractableActor.Get()))
		{
			CurrentInteractPrompt = DragInteractable->GetInteractPrompt();
			return;
		}
	}

	FocusedInteractableActor.Reset();
	CurrentInteractPrompt = FText::GetEmpty();

	if (!FirstPersonCamera || !GetWorld())
	{
		return;
	}

	const FVector Start = FirstPersonCamera->GetComponentLocation();
	const FVector End = Start + FirstPersonCamera->GetForwardVector() * InteractRange;

	FCollisionQueryParams Params(SCENE_QUERY_STAT(PSInteractTrace), false, this);
	FHitResult Hit;
	if (GetWorld()->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params))
	{
		AActor* HitActor = Hit.GetActor();
		if (HitActor && HitActor->Implements<UPSInteractableInterface>())
		{
			FocusedInteractableActor = HitActor;
			if (const IPSInteractableInterface* Interactable = Cast<IPSInteractableInterface>(HitActor))
			{
				CurrentInteractPrompt = Interactable->GetInteractPrompt();
			}
		}
	}
}

void APSPlayerCharacter::UpdateDroppedFlareFocus()
{
	FocusedDroppedFlare.Reset();
	FocusedAccessCard.Reset();

	UWorld* World = GetWorld();
	if (!World || !FirstPersonCamera)
	{
		return;
	}

	const FVector CamLoc = FirstPersonCamera->GetComponentLocation();
	const FVector CamFwd = FirstPersonCamera->GetForwardVector();
	const float MaxRangeSq = FlarePickupRange * FlarePickupRange;

	// 1. Scan for nearby Access Card pickup within 220 cm & loose view cone
	APSAccessCardPickup* BestCard = nullptr;
	float BestCardScore = -1.0f;
	for (TActorIterator<APSAccessCardPickup> It(World); It; ++It)
	{
		APSAccessCardPickup* Card = *It;
		if (!Card || Card->IsPickedUp())
		{
			continue;
		}

		const FVector ToCard = Card->GetActorLocation() - CamLoc;
		const float DistSq = ToCard.SizeSquared();
		if (DistSq > MaxRangeSq || DistSq < 1.0f)
		{
			continue;
		}

		const float Dist = FMath::Sqrt(DistSq);
		const float Dot = FVector::DotProduct(CamFwd, ToCard / Dist);
		if (Dot < 0.55f)
		{
			continue;
		}

		const float Score = Dot - (Dist / FlarePickupRange) * 0.35f;
		if (Score > BestCardScore)
		{
			BestCardScore = Score;
			BestCard = Card;
		}
	}
	FocusedAccessCard = BestCard;

	// 2. Scan for nearby dropped Flare (lit or unlit) within 220 cm & loose view cone
	APSFlareActor* BestFlare = nullptr;
	float BestScore = -1.0f;

	for (TActorIterator<APSFlareActor> It(World); It; ++It)
	{
		APSFlareActor* Flare = *It;
		if (!Flare || !Flare->CanBePickedUp())
		{
			continue;
		}

		// If player is already holding a lit flare, only highlight unlit flares when inventory has room
		if (bIsHoldingLitFlare && (Flare->IsLit() || FlareCount >= MaxFlares))
		{
			continue;
		}

		const FVector ToFlare = Flare->GetActorLocation() - CamLoc;
		const float DistSq = ToFlare.SizeSquared();
		if (DistSq > MaxRangeSq || DistSq < 1.0f)
		{
			continue;
		}

		const float Dist = FMath::Sqrt(DistSq);
		const float Dot = FVector::DotProduct(CamFwd, ToFlare / Dist);
		// Loose view cone (~56 deg half-angle) so picking up flares on the floor feels effortless
		if (Dot < 0.55f)
		{
			continue;
		}

		const float Score = Dot - (Dist / FlarePickupRange) * 0.35f;
		if (Score > BestScore)
		{
			BestScore = Score;
			BestFlare = Flare;
		}
	}

	FocusedDroppedFlare = BestFlare;
}

FText APSPlayerCharacter::GetPickupPrompt() const
{
	if (const APSAccessCardPickup* Card = FocusedAccessCard.Get())
	{
		if (!Card->IsPickedUp())
		{
			return FText::FromString(TEXT("[G] Pick Up Access Card"));
		}
	}
	if (const APSFlareActor* Flare = FocusedDroppedFlare.Get())
	{
		return Flare->IsLit()
			? FText::FromString(TEXT("[G] Pick Up Lit Flare"))
			: FText::FromString(TEXT("[G] Pick Up Flare"));
	}
	return FText::GetEmpty();
}

FText APSPlayerCharacter::GetDroppedFlarePrompt() const
{
	return GetPickupPrompt();
}

void APSPlayerCharacter::UpdateCameraFeedback(float DeltaTime)
{
	// Smooth eye height interpolation for crouch
	const float TargetEyeZ = bIsCrouched ? CrouchedCameraHeight : StandingCameraHeight;
	CurrentCameraEyeZ = FMath::FInterpTo(CurrentCameraEyeZ, TargetEyeZ, DeltaTime, 12.0f);

	// Corner Peeking (Hold Q = Left -1, Hold E = Right +1) with sphere-sweep anti-clip
	const float TargetPeek = bIsCapturedJumpScare
		? 0.0f
		: ((bHoldingPeekRight ? 1.0f : 0.0f) - (bHoldingPeekLeft ? 1.0f : 0.0f));
	CurrentPeekAlpha = FMath::FInterpTo(CurrentPeekAlpha, TargetPeek, DeltaTime, 10.0f);

	const float DesiredLateralOffset = CurrentPeekAlpha * 58.0f;
	float EffectiveLateralOffset = DesiredLateralOffset;
	float EffectivePeekAlpha = CurrentPeekAlpha;

	if (FMath::Abs(DesiredLateralOffset) > 0.25f)
	{
		if (UWorld* World = GetWorld())
		{
			const FVector EyeCenterWorld = GetActorLocation() + FVector(0.0f, 0.0f, CurrentCameraEyeZ);
			const FVector BodyRight = GetActorRightVector();
			const FVector TraceEnd = EyeCenterWorld + BodyRight * DesiredLateralOffset;

			FCollisionQueryParams SweepParams(SCENE_QUERY_STAT(PSPeekAntiClip), false, this);
			FHitResult SweepHit;
			if (World->SweepSingleByChannel(
				SweepHit,
				EyeCenterWorld,
				TraceEnd,
				FQuat::Identity,
				ECC_Visibility,
				FCollisionShape::MakeSphere(18.0f),
				SweepParams))
			{
				const float SafeFrac = FMath::Clamp(SweepHit.Time - 0.04f, 0.0f, 1.0f);
				EffectiveLateralOffset = DesiredLateralOffset * SafeFrac;
				EffectivePeekAlpha = CurrentPeekAlpha * SafeFrac;
			}
		}
	}

	CurrentPeekRoll = EffectivePeekAlpha * 15.0f;

	// Gentle walk/sprint head-bob (zero when crouched or still)
	const UCharacterMovementComponent* MoveComp = GetCharacterMovement();
	const float Speed2D = GetVelocity().Size2D();
	const bool bShouldBob = MoveComp && MoveComp->IsMovingOnGround() && !bIsCrouched && Speed2D > 35.0f && !bIsCapturedJumpScare;

	FVector TargetBobOffset = FVector::ZeroVector;
	if (bShouldBob)
	{
		const float BobFreq = bIsSprinting ? 12.5f : 8.2f;
		const float BobAmpZ = bIsSprinting ? 3.6f : 1.7f;
		const float BobAmpY = bIsSprinting ? 1.9f : 0.9f;
		HeadBobPhase += DeltaTime * BobFreq;
		TargetBobOffset.Z = FMath::Sin(HeadBobPhase) * BobAmpZ;
		TargetBobOffset.Y = FMath::Cos(HeadBobPhase * 0.5f) * BobAmpY;
	}
	else
	{
		HeadBobPhase = 0.0f;
	}
	CurrentHeadBobOffset = FMath::VInterpTo(CurrentHeadBobOffset, TargetBobOffset, DeltaTime, 10.0f);

	// Procedural decaying camera shake (offset + roll; high-frequency during capture jumpscare)
	FVector ShakeOffset = FVector::ZeroVector;
	CurrentShakeRoll = 0.0f;
	if (CameraShakeTimeRemaining > 0.0f && CameraShakeDuration > KINDA_SMALL_NUMBER)
	{
		CameraShakeTimeRemaining = FMath::Max(0.0f, CameraShakeTimeRemaining - DeltaTime);
		const float Alpha = CameraShakeTimeRemaining / CameraShakeDuration;
		const float Decay = Alpha * Alpha;
		const float FreqMult = bIsCapturedJumpScare ? 78.0f : 38.0f;
		const float TimeVal = (CameraShakeDuration - CameraShakeTimeRemaining) * FreqMult + CameraShakeSeed;

		ShakeOffset.Y = FMath::Sin(TimeVal * 1.13f) * CameraShakeIntensity * 4.5f * Decay;
		ShakeOffset.Z = FMath::Cos(TimeVal * 1.47f) * CameraShakeIntensity * 4.5f * Decay;
		CurrentShakeRoll = FMath::Sin(TimeVal * 0.89f) * CameraShakeIntensity * 3.2f * Decay;
	}

	const float TargetCameraRoll = CurrentPeekRoll + CurrentShakeRoll;

	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (bIsCapturedJumpScare)
		{
			if (CaptureTargetActor.IsValid() && FirstPersonCamera)
			{
				FVector TargetLoc = FVector::ZeroVector;
				if (const APSRaptorCharacter* Raptor = Cast<APSRaptorCharacter>(CaptureTargetActor.Get()))
				{
					TargetLoc = Raptor->GetHeadAudioLocation();
				}
				else
				{
					TargetLoc = CaptureTargetActor->GetActorLocation() + FVector(0.0f, 0.0f, 165.0f);
				}

				const FRotator DesiredRot = (TargetLoc - FirstPersonCamera->GetComponentLocation()).Rotation();
				FRotator CtrlRot = PC->GetControlRotation();
				CtrlRot.Roll -= LastAppliedCameraRoll;
				CtrlRot = FMath::RInterpTo(CtrlRot, FRotator(DesiredRot.Pitch, DesiredRot.Yaw, 0.0f), DeltaTime, 24.0f);
				CtrlRot.Roll += TargetCameraRoll;
				PC->SetControlRotation(CtrlRot);
				LastAppliedCameraRoll = TargetCameraRoll;
			}
		}
		else if (!FMath::IsNearlyEqual(TargetCameraRoll, LastAppliedCameraRoll, KINDA_SMALL_NUMBER))
		{
			FRotator CtrlRot = PC->GetControlRotation();
			CtrlRot.Roll += (TargetCameraRoll - LastAppliedCameraRoll);
			PC->SetControlRotation(CtrlRot);
			LastAppliedCameraRoll = TargetCameraRoll;
		}
	}

	if (FirstPersonCamera)
	{
		FirstPersonCamera->SetRelativeLocation(FVector(
			0.0f,
			EffectiveLateralOffset + CurrentHeadBobOffset.Y + ShakeOffset.Y,
			CurrentCameraEyeZ + CurrentHeadBobOffset.Z + ShakeOffset.Z));

		const float TargetFOV = bIsCapturedJumpScare ? JumpScareCameraFOV : DefaultCameraFOV;
		const float FOVInterpSpeed = bIsCapturedJumpScare ? 14.0f : 8.0f;
		const float NewFOV = FMath::FInterpTo(FirstPersonCamera->FieldOfView, TargetFOV, DeltaTime, FOVInterpSpeed);
		FirstPersonCamera->SetFieldOfView(NewFOV);
	}
}

void APSPlayerCharacter::UpdateHeartbeatAudio(float DeltaTime)
{
	if (!HeartbeatAudioComp)
	{
		return;
	}

	if (!CachedRaptor.IsValid())
	{
		RaptorSearchTimer -= DeltaTime;
		if (RaptorSearchTimer <= 0.0f)
		{
			RaptorSearchTimer = 1.0f;
			if (UWorld* World = GetWorld())
			{
				if (TActorIterator<APSRaptorCharacter> It(World); It)
				{
					CachedRaptor = *It;
				}
			}
		}
	}

	const bool bRaptorChasing = CachedRaptor.IsValid() && (CachedRaptor->GetCurrentState() == EPSRaptorState::Chase);
	const float StaminaRatio = (MaxStamina > KINDA_SMALL_NUMBER) ? (CurrentStamina / MaxStamina) : 1.0f;

	float TargetIntensity = 0.0f;
	if (bRaptorChasing)
	{
		TargetIntensity = 1.0f;
	}
	else if (StaminaRatio < 0.30f)
	{
		TargetIntensity = FMath::Clamp((0.30f - StaminaRatio) / 0.30f, 0.0f, 1.0f) * 0.75f;
	}

	const float InterpSpeed = (TargetIntensity > CurrentHeartbeatIntensity) ? 3.5f : 1.2f;
	CurrentHeartbeatIntensity = FMath::FInterpTo(CurrentHeartbeatIntensity, TargetIntensity, DeltaTime, InterpSpeed);

	if (CurrentHeartbeatIntensity > 0.01f)
	{
		if (!HeartbeatAudioComp->IsPlaying())
		{
			HeartbeatAudioComp->Play();
		}
		// Boosted +40% louder for both raptor-proximity and sprint-exhaustion heartbeat
		HeartbeatAudioComp->SetVolumeMultiplier(FMath::Lerp(0.07f, 1.19f, CurrentHeartbeatIntensity));
		HeartbeatAudioComp->SetPitchMultiplier(FMath::Lerp(0.92f, 1.38f, CurrentHeartbeatIntensity));
	}
	else if (HeartbeatAudioComp->IsPlaying())
	{
		HeartbeatAudioComp->Stop();
	}
}

void APSPlayerCharacter::TriggerCameraShake(float Intensity, float Duration)
{
	if (Intensity <= 0.0f || Duration <= 0.0f)
	{
		return;
	}

	if (CameraShakeTimeRemaining <= 0.0f)
	{
		CameraShakeIntensity = Intensity;
		CameraShakeDuration = Duration;
		CameraShakeTimeRemaining = Duration;
	}
	else
	{
		CameraShakeIntensity = FMath::Max(CameraShakeIntensity, Intensity);
		CameraShakeDuration = FMath::Max(CameraShakeDuration, Duration);
		CameraShakeTimeRemaining = FMath::Max(CameraShakeTimeRemaining, Duration);
	}
	CameraShakeSeed = FMath::FRandRange(0.0f, 100.0f);
}

void APSPlayerCharacter::TriggerCaptureJumpScare(AActor* CaptorActor)
{
	bIsCapturedJumpScare = true;
	CaptureTargetActor = CaptorActor;

	// Immediately lock player movement, stop sprint/peek, and release any active drag
	bWantsSprint = false;
	bIsSprinting = false;
	bHoldingPeekLeft = false;
	bHoldingPeekRight = false;
	if (bIsDraggingInteractable)
	{
		HandleInteractRelease();
	}
	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
	{
		MoveComp->StopMovementImmediately();
		MoveComp->DisableMovement();
	}

	if (CaptorActor && FirstPersonCamera)
	{
		if (APlayerController* PC = Cast<APlayerController>(GetController()))
		{
			FVector TargetLoc = FVector::ZeroVector;
			if (const APSRaptorCharacter* Raptor = Cast<APSRaptorCharacter>(CaptorActor))
			{
				TargetLoc = Raptor->GetHeadAudioLocation();
			}
			else
			{
				TargetLoc = CaptorActor->GetActorLocation() + FVector(0.0f, 0.0f, 165.0f);
			}

			const FRotator DesiredRot = (TargetLoc - FirstPersonCamera->GetComponentLocation()).Rotation();

			FRotator CtrlRot = PC->GetControlRotation();
			CtrlRot.Roll -= LastAppliedCameraRoll;
			LastAppliedCameraRoll = 0.0f;

			const FQuat StartQuat = FRotator(CtrlRot.Pitch, CtrlRot.Yaw, 0.0f).Quaternion();
			const FQuat EndQuat = FRotator(DesiredRot.Pitch, DesiredRot.Yaw, 0.0f).Quaternion();
			const FRotator SnappedRot = FQuat::Slerp(StartQuat, EndQuat, 0.65f).Rotator();
			PC->SetControlRotation(FRotator(SnappedRot.Pitch, SnappedRot.Yaw, 0.0f));
		}
	}

	TriggerCameraShake(3.2f, 0.85f);

	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (APSDebugHUD* DebugHUD = Cast<APSDebugHUD>(PC->GetHUD()))
		{
			DebugHUD->TriggerCaptureFlash();
		}
	}
}

void APSPlayerCharacter::PruneOldNoisePings()
{
	const UWorld* World = GetWorld();
	if (!World || RecentNoisePings.IsEmpty())
	{
		return;
	}

	const float Now = World->GetTimeSeconds();
	RecentNoisePings.RemoveAll([Now](const FPSNoiseDebugPing& Ping)
	{
		return (Now - Ping.Timestamp) > 8.0f;
	});
}

void APSPlayerCharacter::RecordNoiseDebugPing(const FVector& Location, FName Tag, float Loudness)
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	FPSNoiseDebugPing Ping;
	Ping.Location = Location;
	Ping.Tag = Tag;
	Ping.Loudness = Loudness;
	Ping.Timestamp = World->GetTimeSeconds();
	RecentNoisePings.Add(Ping);

	if (RecentNoisePings.Num() > 20)
	{
		RecentNoisePings.RemoveAt(0, RecentNoisePings.Num() - 20);
	}
}

void APSPlayerCharacter::ReportNoiseEvent(FName NoiseTag, float Loudness, float MaxRange)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const FVector Loc = GetActorLocation();
	UAISense_Hearing::ReportNoiseEvent(World, Loc, Loudness, this, MaxRange, NoiseTag);
	RecordNoiseDebugPing(Loc, NoiseTag, Loudness);
}

int32 APSPlayerCharacter::RefillFlaresToMax()
{
	FlareCount = MaxFlares;
	return FlareCount;
}

float APSPlayerCharacter::GetFlareIgniteProgress() const
{
	if (!bIsIgnitingFlare || FlareIgniteDuration <= KINDA_SMALL_NUMBER)
	{
		return 0.0f;
	}
	return FMath::Clamp(1.0f - (FlareIgniteTimer / FlareIgniteDuration), 0.0f, 1.0f);
}
