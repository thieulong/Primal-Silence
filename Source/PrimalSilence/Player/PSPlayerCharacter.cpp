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

#include "Camera/CameraComponent.h"
#include "Components/AudioComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/LocalPlayer.h"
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

APSPlayerCharacter::APSPlayerCharacter()
{
	PrimaryActorTick.bCanEverTick = true;

	GetCapsuleComponent()->InitCapsuleSize(34.0f, 88.0f);

	FirstPersonCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FirstPersonCamera"));
	FirstPersonCamera->SetupAttachment(GetCapsuleComponent());
	FirstPersonCamera->SetRelativeLocation(FVector(0.0f, 0.0f, StandingCameraHeight));
	FirstPersonCamera->bUsePawnControlRotation = true;

	VisibilityComponent = CreateDefaultSubobject<UPSVisibilityComponent>(TEXT("VisibilityComponent"));

	SignalTrackerComponent = CreateDefaultSubobject<UPSSignalTrackerComponent>(TEXT("SignalTrackerComponent"));
	SignalTrackerComponent->SetupAttachment(FirstPersonCamera);

	// Held flare visual in left hand
	HeldFlareMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("HeldFlareMesh"));
	HeldFlareMesh->SetupAttachment(FirstPersonCamera);
	HeldFlareMesh->SetRelativeLocation(FVector(36.0f, -18.0f, -16.0f));
	HeldFlareMesh->SetRelativeRotation(FRotator(15.0f, 0.0f, -10.0f));
	HeldFlareMesh->SetRelativeScale3D(FVector(0.035f, 0.035f, 0.22f));
	HeldFlareMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	HeldFlareMesh->SetCastShadow(false);
	HeldFlareMesh->SetVisibility(false);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderMeshFinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (CylinderMeshFinder.Succeeded())
	{
		HeldFlareMesh->SetStaticMesh(CylinderMeshFinder.Object);
	}

	HeldFlareLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("HeldFlareLight"));
	HeldFlareLight->SetupAttachment(HeldFlareMesh);
	HeldFlareLight->SetRelativeLocation(FVector(0.0f, 0.0f, 55.0f));
	HeldFlareLight->SetLightColor(FLinearColor(1.0f, 0.14f, 0.06f));
	HeldFlareLight->SetIntensity(3600.0f);
	HeldFlareLight->SetAttenuationRadius(1000.0f);
	HeldFlareLight->SetVisibility(false);

	// Procedural metallic Crowbar tap tool (hidden/lowered when idle, swings forward on [T])
	CrowbarPivot = CreateDefaultSubobject<USceneComponent>(TEXT("CrowbarPivot"));
	CrowbarPivot->SetupAttachment(FirstPersonCamera);
	CrowbarPivot->SetRelativeLocation(FVector(28.0f, 22.0f, -34.0f));
	CrowbarPivot->SetRelativeRotation(FRotator(-35.0f, -15.0f, 12.0f));
	CrowbarPivot->SetVisibility(false, true);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMeshFinder(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> RustedMetalMatFinder(TEXT("/Game/Materials/M_PS_RustedMetal.M_PS_RustedMetal"));

	CrowbarShaftMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CrowbarShaftMesh"));
	CrowbarShaftMesh->SetupAttachment(CrowbarPivot);
	CrowbarShaftMesh->SetRelativeLocation(FVector(0.0f, 0.0f, 0.0f));
	CrowbarShaftMesh->SetRelativeRotation(FRotator(18.0f, 0.0f, 0.0f));
	CrowbarShaftMesh->SetRelativeScale3D(FVector(0.022f, 0.022f, 0.36f));
	CrowbarShaftMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	CrowbarShaftMesh->SetCastShadow(false);
	CrowbarShaftMesh->SetVisibility(false);
	if (CylinderMeshFinder.Succeeded())
	{
		CrowbarShaftMesh->SetStaticMesh(CylinderMeshFinder.Object);
	}

	CrowbarHookMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CrowbarHookMesh"));
	CrowbarHookMesh->SetupAttachment(CrowbarPivot);
	CrowbarHookMesh->SetRelativeLocation(FVector(9.0f, 0.0f, 16.5f));
	CrowbarHookMesh->SetRelativeRotation(FRotator(-34.0f, 0.0f, 0.0f));
	CrowbarHookMesh->SetRelativeScale3D(FVector(0.095f, 0.026f, 0.018f));
	CrowbarHookMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	CrowbarHookMesh->SetCastShadow(false);
	CrowbarHookMesh->SetVisibility(false);
	if (CubeMeshFinder.Succeeded())
	{
		CrowbarHookMesh->SetStaticMesh(CubeMeshFinder.Object);
	}

	CrowbarClawMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CrowbarClawMesh"));
	CrowbarClawMesh->SetupAttachment(CrowbarPivot);
	CrowbarClawMesh->SetRelativeLocation(FVector(13.5f, 0.0f, 13.0f));
	CrowbarClawMesh->SetRelativeRotation(FRotator(-74.0f, 0.0f, 0.0f));
	CrowbarClawMesh->SetRelativeScale3D(FVector(0.055f, 0.028f, 0.014f));
	CrowbarClawMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	CrowbarClawMesh->SetCastShadow(false);
	CrowbarClawMesh->SetVisibility(false);
	if (CubeMeshFinder.Succeeded())
	{
		CrowbarClawMesh->SetStaticMesh(CubeMeshFinder.Object);
	}

	if (RustedMetalMatFinder.Succeeded())
	{
		CrowbarShaftMesh->SetMaterial(0, RustedMetalMatFinder.Object);
		CrowbarHookMesh->SetMaterial(0, RustedMetalMatFinder.Object);
		CrowbarClawMesh->SetMaterial(0, RustedMetalMatFinder.Object);
	}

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

	if (HeldFlareMesh && HeldFlareMesh->GetStaticMesh())
	{
		if (UMaterialInstanceDynamic* DynMat = HeldFlareMesh->CreateAndSetMaterialInstanceDynamic(0))
		{
			DynMat->SetVectorParameterValue(TEXT("BaseColor"), FLinearColor(0.85f, 0.12f, 0.08f, 1.0f));
			DynMat->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.85f, 0.12f, 0.08f, 1.0f));
		}
	}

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

	StrikeFlareAction = NewObject<UInputAction>(this, TEXT("IA_PSStrikeFlare"));
	StrikeFlareAction->ValueType = EInputActionValueType::Boolean;

	ThrowFlareAction = NewObject<UInputAction>(this, TEXT("IA_PSThrowFlare"));
	ThrowFlareAction->ValueType = EInputActionValueType::Boolean;

	ToggleTrackerAction = NewObject<UInputAction>(this, TEXT("IA_PSToggleTracker"));
	ToggleTrackerAction->ValueType = EInputActionValueType::Boolean;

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

	// Sprint
	PlayerMappingContext->MapKey(SprintAction, EKeys::LeftShift);

	// Crouch
	PlayerMappingContext->MapKey(CrouchAction, EKeys::LeftControl);
	PlayerMappingContext->MapKey(CrouchAction, EKeys::C);

	// Jump
	PlayerMappingContext->MapKey(JumpAction, EKeys::SpaceBar);

	// Interact (binary tap interactables)
	PlayerMappingContext->MapKey(InteractAction, EKeys::E);

	// Flare & LMB drag controls
	PlayerMappingContext->MapKey(StrikeFlareAction, EKeys::F);
	PlayerMappingContext->MapKey(ThrowFlareAction, EKeys::LeftMouseButton);

	// Handheld Signal Tracker
	PlayerMappingContext->MapKey(ToggleTrackerAction, EKeys::Q);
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

		EnhancedInput->BindAction(StrikeFlareAction, ETriggerEvent::Started, this, &APSPlayerCharacter::HandleStrikeFlare);
		EnhancedInput->BindAction(ThrowFlareAction, ETriggerEvent::Started, this, &APSPlayerCharacter::HandlePrimaryActionStart);
		EnhancedInput->BindAction(ThrowFlareAction, ETriggerEvent::Completed, this, &APSPlayerCharacter::HandleInteractRelease);
		EnhancedInput->BindAction(ThrowFlareAction, ETriggerEvent::Canceled, this, &APSPlayerCharacter::HandleInteractRelease);
		EnhancedInput->BindAction(ToggleTrackerAction, ETriggerEvent::Started, this, &APSPlayerCharacter::HandleToggleTracker);
	}
}

void APSPlayerCharacter::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	UpdateMovementAndStamina(DeltaTime);
	UpdateFootstepNoise(DeltaTime);
	UpdateFlareState(DeltaTime);
	UpdateCrowbarTapState(DeltaTime);
	UpdateInteractFocus();
	UpdateCameraFeedback(DeltaTime);
	UpdateHeartbeatAudio(DeltaTime);
	PruneOldNoisePings();
}

void APSPlayerCharacter::HandleMove(const FInputActionValue& Value)
{
	const FVector2D MoveAxis = Value.Get<FVector2D>();
	if (!Controller || MoveAxis.IsNearlyZero())
	{
		return;
	}

	const FRotator YawRot(0.0f, Controller->GetControlRotation().Yaw, 0.0f);
	const FVector ForwardDir = FRotationMatrix(YawRot).GetUnitAxis(EAxis::X);
	const FVector RightDir = FRotationMatrix(YawRot).GetUnitAxis(EAxis::Y);

	AddMovementInput(ForwardDir, MoveAxis.Y);
	AddMovementInput(RightDir, MoveAxis.X);
}

void APSPlayerCharacter::HandleLook(const FInputActionValue& Value)
{
	if (bCaptureJumpScareActive)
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

void APSPlayerCharacter::HandleSprintStart()
{
	bWantsSprint = true;
}

void APSPlayerCharacter::HandleSprintStop()
{
	bWantsSprint = false;
}

void APSPlayerCharacter::HandleCrouchToggle()
{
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
	if (bCaptureJumpScareActive || bIsCrouched)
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
	PlaySurfaceAwareFootstep(FeetLoc, true, bIsCrouched, 0.85f, Pitch);
	ReportNoiseEvent(PSNoiseTags::Footstep, 0.72f, 1800.0f);
}

void APSPlayerCharacter::HandleInteractStart()
{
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

void APSPlayerCharacter::HandleStrikeFlare()
{
	if (FlareCount <= 0 || bIsIgnitingFlare || bIsHoldingLitFlare)
	{
		return;
	}

	FlareCount = FMath::Max(0, FlareCount - 1);
	bIsIgnitingFlare = true;
	FlareIgniteTimer = FlareIgniteDuration;

	if (HeldFlareMesh)
	{
		HeldFlareMesh->SetVisibility(true);
	}

	const FVector StrikeLoc = HeldFlareMesh ? HeldFlareMesh->GetComponentLocation() : GetActorLocation();
	UPSAudioHelper::PlaySpatialSound(this, PSAudioPaths::SFX_Flare_Strike, StrikeLoc, 0.85f, 1.0f);

	// Loud strike sound immediately alerts nearby predators
	ReportNoiseEvent(PSNoiseTags::FlareStrike, 0.9f, 3000.0f);
}

void APSPlayerCharacter::HandlePrimaryActionStart()
{
	UpdateInteractFocus();

	// Priority rule: if focused on a mouse-drag interactable, Hold LMB drags it and does NOT throw a held flare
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

	ThrowHeldFlare();
}

void APSPlayerCharacter::ThrowHeldFlare()
{
	if (!bIsHoldingLitFlare || !FirstPersonCamera || !GetWorld())
	{
		return;
	}

	const float RemainingTimeToCarryOver = FMath::Max(0.1f, HeldFlareRemainingTime);

	bIsHoldingLitFlare = false;
	HeldFlareRemainingTime = 0.0f;
	StopHeldFlareAudio();

	if (HeldFlareMesh)
	{
		HeldFlareMesh->SetVisibility(false);
	}
	if (HeldFlareLight)
	{
		HeldFlareLight->SetVisibility(false);
	}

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
		const FVector ThrowImpulse = CamFwd * FlareThrowImpulse + FVector(0.0f, 0.0f, 200.0f);
		ThrownFlare->LaunchFlare(ThrowImpulse, this, RemainingTimeToCarryOver);
	}
}

void APSPlayerCharacter::HandleToggleTracker()
{
	if (SignalTrackerComponent)
	{
		SignalTrackerComponent->ToggleTracker();
	}
}

void APSPlayerCharacter::HandleTapSurface()
{
	if (bCaptureJumpScareActive || !FirstPersonCamera)
	{
		return;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const FVector TraceStart = FirstPersonCamera->GetComponentLocation();
	const FVector TraceEnd = TraceStart + FirstPersonCamera->GetForwardVector() * CrowbarTapTraceRange;

	FCollisionQueryParams Params(SCENE_QUERY_STAT(PSSurfaceTapTrace), false, this);
	FHitResult Hit;
	if (!World->LineTraceSingleByChannel(Hit, TraceStart, TraceEnd, ECC_Visibility, Params))
	{
		return;
	}

	// Escalate tap-chain count (resets to 0 after 4.5s without tapping)
	++TapChainCount;
	TapChainResetTimer = TapChainResetDuration;

	// Dynamic noise radius: 10m, 12m, 14m, ... capped at 26m (2600 cm)
	const float NoiseRadius = FMath::Min(2600.0f, 1000.0f + static_cast<float>(TapChainCount - 1) * 200.0f);
	// Dynamic loudness: 0.45, 0.60, 0.75, 0.90, 1.00
	const float Loudness = FMath::Clamp(0.45f + static_cast<float>(TapChainCount - 1) * 0.15f, 0.45f, 1.0f);

	// Crisp metallic clang sound (pitched 1.22-1.34x, volume scaled 0.65-1.0)
	const float TapVolume = FMath::Clamp(0.65f + static_cast<float>(TapChainCount - 1) * 0.08f, 0.65f, 1.0f);
	const float TapPitch = FMath::FRandRange(1.22f, 1.34f);
	UPSAudioHelper::PlaySurfaceTapClang(World, Hit.ImpactPoint, TapVolume, TapPitch);

	// Trigger crowbar strike swing (~0.32s) + subtle micro camera bump
	CrowbarSwingTimeRemaining = CrowbarSwingDuration;
	if (CrowbarPivot)
	{
		CrowbarPivot->SetVisibility(true, true);
	}
	TriggerCameraShake(0.28f, 0.14f);

	// Alert Raptor AI hearing at impact point & record debug ping
	UAISense_Hearing::ReportNoiseEvent(World, Hit.ImpactPoint, Loudness, this, NoiseRadius, PSNoiseTags::SurfaceTap);
	RecordNoiseDebugPing(Hit.ImpactPoint, PSNoiseTags::SurfaceTap, Loudness);

	// Crisp temporary HUD cue (visible for 2.0s even when [Tab] debug overlay is off)
	const int32 RadiusMeters = FMath::RoundToInt(NoiseRadius / 100.0f);
	TapCueText = FString::Printf(TEXT("TAP x%d - %dm"), TapChainCount, RadiusMeters);
	TapCueTimeRemaining = TapCueDisplayDuration;
}

void APSPlayerCharacter::UpdateCrowbarTapState(float DeltaTime)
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

	if (!CrowbarPivot)
	{
		return;
	}

	static const FVector IdleLoc(28.0f, 22.0f, -34.0f);
	static const FRotator IdleRot(-35.0f, -15.0f, 12.0f);
	static const FVector StrikeLoc(46.0f, 13.0f, -8.0f);
	static const FRotator StrikeRot(-62.0f, -24.0f, 22.0f);
	static const FVector RecoilLoc(40.0f, 16.0f, -13.0f);
	static const FRotator RecoilRot(-46.0f, -19.0f, 15.0f);

	if (CrowbarSwingTimeRemaining > 0.0f && CrowbarSwingDuration > KINDA_SMALL_NUMBER)
	{
		CrowbarSwingTimeRemaining = FMath::Max(0.0f, CrowbarSwingTimeRemaining - DeltaTime);
		const float Progress = FMath::Clamp(1.0f - (CrowbarSwingTimeRemaining / CrowbarSwingDuration), 0.0f, 1.0f);

		FVector TargetLoc = IdleLoc;
		FRotator TargetRot = IdleRot;

		if (Progress < 0.35f)
		{
			const float T = FMath::InterpEaseOut(0.0f, 1.0f, Progress / 0.35f, 2.2f);
			TargetLoc = FMath::Lerp(IdleLoc, StrikeLoc, T);
			TargetRot = FMath::Lerp(IdleRot, StrikeRot, T);
		}
		else if (Progress < 0.55f)
		{
			const float T = (Progress - 0.35f) / 0.20f;
			TargetLoc = FMath::Lerp(StrikeLoc, RecoilLoc, T);
			TargetRot = FMath::Lerp(StrikeRot, RecoilRot, T);
		}
		else
		{
			const float T = FMath::SmoothStep(0.0f, 1.0f, (Progress - 0.55f) / 0.45f);
			TargetLoc = FMath::Lerp(RecoilLoc, IdleLoc, T);
			TargetRot = FMath::Lerp(RecoilRot, IdleRot, T);
		}

		CrowbarPivot->SetRelativeLocation(TargetLoc);
		CrowbarPivot->SetRelativeRotation(TargetRot);

		if (CrowbarSwingTimeRemaining <= 0.0f)
		{
			CrowbarPivot->SetVisibility(false, true);
		}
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
		if (World->GetMapName().Contains(TEXT("SciFiFacility"), ESearchCase::IgnoreCase))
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

	const UWorld* World = GetWorld();
	const bool bIsSciFiFacilityMap = World && World->GetMapName().Contains(TEXT("SciFiFacility"), ESearchCase::IgnoreCase);

	// Metal crawlspace ducts (#1, #2, #3) always play metallic vent crawling/movement audio (Sector B)
	if (!bIsSciFiFacilityMap && IsInMetalCrawlspaceZone())
	{
		UPSAudioHelper::PlayRandomPlayerMetalVent(this, FeetLoc, ScaledVolume, Pitch);
		return;
	}

	if (bSprintStep)
	{
		if (bIsSciFiFacilityMap)
		{
			// Sci-Fi Facility corridors & halls: punchier, slightly faster-pitched hallway footsteps when sprinting
			UPSAudioHelper::PlayRandomPlayerWalkHall(this, FeetLoc, ScaledVolume * 1.15f, Pitch * 1.10f);
			return;
		}

		if (IsInWetFloorZone())
		{
			UPSAudioHelper::PlayRandomPlayerRunWater(this, FeetLoc, ScaledVolume, Pitch);
		}
		else if (IsInWideHallZone())
		{
			UPSAudioHelper::PlayRandomPlayerRunAsphalt(this, FeetLoc, ScaledVolume, Pitch);
		}
		else
		{
			UPSAudioHelper::PlayRandomPlayerRunConcrete(this, FeetLoc, ScaledVolume, Pitch);
		}
		return;
	}

	// Walking / Crouching exact surface priority mapping
	if (IsInBrokenGlassZone())
	{
		UPSAudioHelper::PlayRandomPlayerWalkGlass(this, FeetLoc, ScaledVolume, Pitch);
		return;
	}

	if (!bIsSciFiFacilityMap && IsInWetFloorZone())
	{
		UPSAudioHelper::PlayRandomPlayerWalkWater(this, FeetLoc, ScaledVolume, Pitch);
		return;
	}

	if (IsInWideHallZone())
	{
		UPSAudioHelper::PlayRandomPlayerWalkHall(this, FeetLoc, ScaledVolume, Pitch);
		return;
	}

	UPSAudioHelper::PlayRandomPlayerWalkConcrete(this, FeetLoc, ScaledVolume, Pitch);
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

			if (HeldFlareLight)
			{
				HeldFlareLight->SetVisibility(true);
			}

			StopHeldFlareAudio();
			USceneComponent* AttachTarget = HeldFlareMesh ? static_cast<USceneComponent*>(HeldFlareMesh) : static_cast<USceneComponent*>(FirstPersonCamera);
			HeldFlareAudioComp = UPSAudioHelper::SpawnAttachedLoop(AttachTarget, PSAudioPaths::SFX_Flare_BurnLoop, true, 0.65f);
		}
	}

	if (bIsHoldingLitFlare)
	{
		HeldFlareRemainingTime -= DeltaTime;
		HeldFlareFlickerPhase += DeltaTime * 22.0f;

		if (HeldFlareLight)
		{
			const float Flicker = 1.0f + 0.18f * FMath::Sin(HeldFlareFlickerPhase) + 0.10f * FMath::Sin(HeldFlareFlickerPhase * 2.7f);
			const float Fade = FMath::Clamp(HeldFlareRemainingTime / 5.0f, 0.0f, 1.0f);
			HeldFlareLight->SetIntensity(3600.0f * Flicker * Fade);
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
			StopHeldFlareAudio();
			if (HeldFlareLight)
			{
				HeldFlareLight->SetVisibility(false);
			}
			if (HeldFlareMesh)
			{
				HeldFlareMesh->SetVisibility(false);
			}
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

void APSPlayerCharacter::UpdateCameraFeedback(float DeltaTime)
{
	// Smooth eye height interpolation for crouch
	const float TargetEyeZ = bIsCrouched ? CrouchedCameraHeight : StandingCameraHeight;
	CurrentCameraEyeZ = FMath::FInterpTo(CurrentCameraEyeZ, TargetEyeZ, DeltaTime, 12.0f);

	// Gentle walk/sprint head-bob (zero when crouched or still)
	const UCharacterMovementComponent* MoveComp = GetCharacterMovement();
	const float Speed2D = GetVelocity().Size2D();
	const bool bShouldBob = MoveComp && MoveComp->IsMovingOnGround() && !bIsCrouched && Speed2D > 35.0f && !bCaptureJumpScareActive;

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

	// Procedural decaying camera shake (offset + roll)
	FVector ShakeOffset = FVector::ZeroVector;
	float TargetShakeRoll = 0.0f;
	if (CameraShakeTimeRemaining > 0.0f && CameraShakeDuration > KINDA_SMALL_NUMBER)
	{
		CameraShakeTimeRemaining = FMath::Max(0.0f, CameraShakeTimeRemaining - DeltaTime);
		const float Alpha = CameraShakeTimeRemaining / CameraShakeDuration;
		const float Decay = Alpha * Alpha;
		const float TimeVal = (CameraShakeDuration - CameraShakeTimeRemaining) * 38.0f + CameraShakeSeed;

		ShakeOffset.Y = FMath::Sin(TimeVal * 1.13f) * CameraShakeIntensity * 4.5f * Decay;
		ShakeOffset.Z = FMath::Cos(TimeVal * 1.47f) * CameraShakeIntensity * 4.5f * Decay;
		TargetShakeRoll = FMath::Sin(TimeVal * 0.89f) * CameraShakeIntensity * 3.2f * Decay;
	}

	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (bCaptureJumpScareActive)
		{
			CaptureJumpScareTimer -= DeltaTime;
			if (CaptureTargetActor.IsValid() && FirstPersonCamera)
			{
				const FVector TargetLoc = CaptureTargetActor->GetActorLocation() + FVector(0.0f, 0.0f, 55.0f);
				const FRotator DesiredRot = (TargetLoc - FirstPersonCamera->GetComponentLocation()).Rotation();
				FRotator CtrlRot = PC->GetControlRotation();
				CtrlRot.Roll -= LastAppliedShakeRoll;
				CtrlRot = FMath::RInterpTo(CtrlRot, FRotator(DesiredRot.Pitch, DesiredRot.Yaw, 0.0f), DeltaTime, 24.0f);
				CtrlRot.Roll += TargetShakeRoll;
				PC->SetControlRotation(CtrlRot);
				LastAppliedShakeRoll = TargetShakeRoll;
			}
			if (CaptureJumpScareTimer <= 0.0f)
			{
				bCaptureJumpScareActive = false;
			}
		}
		else if (!FMath::IsNearlyEqual(TargetShakeRoll, LastAppliedShakeRoll, KINDA_SMALL_NUMBER))
		{
			FRotator CtrlRot = PC->GetControlRotation();
			CtrlRot.Roll += (TargetShakeRoll - LastAppliedShakeRoll);
			PC->SetControlRotation(CtrlRot);
			LastAppliedShakeRoll = TargetShakeRoll;
		}
	}

	if (FirstPersonCamera)
	{
		FirstPersonCamera->SetRelativeLocation(FVector(
			0.0f,
			CurrentHeadBobOffset.Y + ShakeOffset.Y,
			CurrentCameraEyeZ + CurrentHeadBobOffset.Z + ShakeOffset.Z));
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
		HeartbeatAudioComp->SetVolumeMultiplier(FMath::Lerp(0.05f, 0.85f, CurrentHeartbeatIntensity));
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
	bCaptureJumpScareActive = true;
	CaptureJumpScareTimer = 0.50f;
	CaptureTargetActor = CaptorActor;

	if (CaptorActor && FirstPersonCamera)
	{
		if (APlayerController* PC = Cast<APlayerController>(GetController()))
		{
			const FVector TargetLoc = CaptorActor->GetActorLocation() + FVector(0.0f, 0.0f, 55.0f);
			const FRotator DesiredRot = (TargetLoc - FirstPersonCamera->GetComponentLocation()).Rotation();

			FRotator CtrlRot = PC->GetControlRotation();
			CtrlRot.Roll -= LastAppliedShakeRoll;
			LastAppliedShakeRoll = 0.0f;

			const FQuat StartQuat = FRotator(CtrlRot.Pitch, CtrlRot.Yaw, 0.0f).Quaternion();
			const FQuat EndQuat = FRotator(DesiredRot.Pitch, DesiredRot.Yaw, 0.0f).Quaternion();
			const FRotator SnappedRot = FQuat::Slerp(StartQuat, EndQuat, 0.65f).Rotator();
			PC->SetControlRotation(FRotator(SnappedRot.Pitch, SnappedRot.Yaw, 0.0f));
		}
	}

	TriggerCameraShake(2.2f, 0.55f);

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
