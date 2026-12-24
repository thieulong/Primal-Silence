#include "Player/PSPlayerCharacter.h"
#include "Player/PSVisibilityComponent.h"
#include "Player/PSSignalTrackerComponent.h"
#include "Player/PSFlareActor.h"
#include "Interactables/PSInteractableInterface.h"

#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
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
	}

	bUseControllerRotationYaw = true;
	bUseControllerRotationPitch = false;
	bUseControllerRotationRoll = false;
}

void APSPlayerCharacter::BeginPlay()
{
	Super::BeginPlay();

	CurrentStamina = MaxStamina;

	if (HeldFlareMesh && HeldFlareMesh->GetStaticMesh())
	{
		if (UMaterialInstanceDynamic* DynMat = HeldFlareMesh->CreateAndSetMaterialInstanceDynamic(0))
		{
			DynMat->SetVectorParameterValue(TEXT("BaseColor"), FLinearColor(0.85f, 0.12f, 0.08f, 1.0f));
			DynMat->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.85f, 0.12f, 0.08f, 1.0f));
		}
	}

	BuildInputMappings();
	RegisterInputMappingContext();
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

	// Interact
	PlayerMappingContext->MapKey(InteractAction, EKeys::E);

	// Flare controls
	PlayerMappingContext->MapKey(StrikeFlareAction, EKeys::F);
	PlayerMappingContext->MapKey(ThrowFlareAction, EKeys::LeftMouseButton);
	PlayerMappingContext->MapKey(ThrowFlareAction, EKeys::G);

	// Handheld Signal Tracker
	PlayerMappingContext->MapKey(ToggleTrackerAction, EKeys::Tab);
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

		EnhancedInput->BindAction(InteractAction, ETriggerEvent::Started, this, &APSPlayerCharacter::HandleInteractStart);
		EnhancedInput->BindAction(InteractAction, ETriggerEvent::Completed, this, &APSPlayerCharacter::HandleInteractRelease);
		EnhancedInput->BindAction(InteractAction, ETriggerEvent::Canceled, this, &APSPlayerCharacter::HandleInteractRelease);

		EnhancedInput->BindAction(StrikeFlareAction, ETriggerEvent::Started, this, &APSPlayerCharacter::HandleStrikeFlare);
		EnhancedInput->BindAction(ThrowFlareAction, ETriggerEvent::Started, this, &APSPlayerCharacter::HandleThrowFlare);
		EnhancedInput->BindAction(ToggleTrackerAction, ETriggerEvent::Started, this, &APSPlayerCharacter::HandleToggleTracker);
	}
}

void APSPlayerCharacter::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	UpdateMovementAndStamina(DeltaTime);
	UpdateFootstepNoise(DeltaTime);
	UpdateFlareState(DeltaTime);
	UpdateInteractFocus();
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

	AddControllerYawInput(LookAxis.X);
	AddControllerPitchInput(-LookAxis.Y);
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
		Interactable->OnInteract(this);
		if (Interactable->SupportsMouseDrag())
		{
			ActiveDragInteractableActor = TargetActor;
			bIsDraggingInteractable = true;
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

	// Loud strike sound immediately alerts nearby predators
	ReportNoiseEvent(PSNoiseTags::FlareStrike, 0.9f, 3000.0f);
}

void APSPlayerCharacter::HandleThrowFlare()
{
	if (!bIsHoldingLitFlare || !FirstPersonCamera || !GetWorld())
	{
		return;
	}

	bIsHoldingLitFlare = false;
	HeldFlareRemainingTime = 0.0f;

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
		ThrownFlare->LaunchFlare(ThrowImpulse, this);
	}
}

void APSPlayerCharacter::HandleToggleTracker()
{
	if (SignalTrackerComponent)
	{
		SignalTrackerComponent->ToggleTracker();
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

	// Smooth camera eye height interpolation for crouch
	if (FirstPersonCamera)
	{
		const float TargetEyeZ = bIsCrouched ? CrouchedCameraHeight : StandingCameraHeight;
		FVector CamRelLoc = FirstPersonCamera->GetRelativeLocation();
		CamRelLoc.Z = FMath::FInterpTo(CamRelLoc.Z, TargetEyeZ, DeltaTime, 12.0f);
		FirstPersonCamera->SetRelativeLocation(CamRelLoc);
	}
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
		if (bIsSprinting)
		{
			ReportNoiseEvent(PSNoiseTags::Footstep, 1.0f, 3200.0f);
			FootstepTimer = 0.30f;
		}
		else if (bIsCrouched)
		{
			ReportNoiseEvent(PSNoiseTags::Footstep, 0.15f, 600.0f);
			FootstepTimer = 0.65f;
		}
		else
		{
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
			bIsHoldingLitFlare = false;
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

void APSPlayerCharacter::ReportNoiseEvent(FName NoiseTag, float Loudness, float MaxRange)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const FVector Loc = GetActorLocation();
	UAISense_Hearing::ReportNoiseEvent(World, Loc, Loudness, this, MaxRange, NoiseTag);

	FPSNoiseDebugPing Ping;
	Ping.Location = Loc;
	Ping.Tag = NoiseTag;
	Ping.Loudness = Loudness;
	Ping.Timestamp = World->GetTimeSeconds();
	RecentNoisePings.Add(Ping);

	if (RecentNoisePings.Num() > 20)
	{
		RecentNoisePings.RemoveAt(0, RecentNoisePings.Num() - 20);
	}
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
