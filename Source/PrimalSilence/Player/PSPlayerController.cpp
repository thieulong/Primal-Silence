#include "Player/PSPlayerController.h"
#include "Player/PSDebugHUD.h"
#include "Core/PSGameMode.h"
#include "Core/PSTypes.h"

#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputAction.h"
#include "InputCoreTypes.h"
#include "InputMappingContext.h"

APSPlayerController::APSPlayerController()
{
}

void APSPlayerController::BeginPlay()
{
	Super::BeginPlay();

	FInputModeGameOnly InputMode;
	SetInputMode(InputMode);
	bShowMouseCursor = false;

	BuildControllerInputMappings();

	if (const ULocalPlayer* LocalPlayer = GetLocalPlayer())
	{
		if (UEnhancedInputLocalPlayerSubsystem* Subsystem = LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>())
		{
			if (ControllerMappingContext)
			{
				Subsystem->AddMappingContext(ControllerMappingContext, 1);
			}
		}
	}
}

void APSPlayerController::BuildControllerInputMappings()
{
	if (ControllerMappingContext)
	{
		return;
	}

	ControllerMappingContext = NewObject<UInputMappingContext>(this, TEXT("IMC_PSController"));

	ToggleDebugHUDAction = NewObject<UInputAction>(this, TEXT("IA_PSToggleDebugHUD"));
	ToggleDebugHUDAction->ValueType = EInputActionValueType::Boolean;

	RestartRunAction = NewObject<UInputAction>(this, TEXT("IA_PSRestartRun"));
	RestartRunAction->ValueType = EInputActionValueType::Boolean;

	ControllerMappingContext->MapKey(ToggleDebugHUDAction, EKeys::F3);
	ControllerMappingContext->MapKey(RestartRunAction, EKeys::R);
}

void APSPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();

	BuildControllerInputMappings();

	if (UEnhancedInputComponent* EnhancedInput = Cast<UEnhancedInputComponent>(InputComponent))
	{
		EnhancedInput->BindAction(ToggleDebugHUDAction, ETriggerEvent::Started, this, &APSPlayerController::HandleToggleDebugHUD);
		EnhancedInput->BindAction(RestartRunAction, ETriggerEvent::Started, this, &APSPlayerController::HandleRestartRun);
	}
}

void APSPlayerController::HandleToggleDebugHUD()
{
	if (APSDebugHUD* DebugHUD = Cast<APSDebugHUD>(GetHUD()))
	{
		DebugHUD->ToggleDebugOverlay();
	}
}

void APSPlayerController::HandleRestartRun()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	if (APSGameMode* GameMode = Cast<APSGameMode>(World->GetAuthGameMode()))
	{
		const EPSMatchState State = GameMode->GetMatchState();
		if (State == EPSMatchState::Captured || State == EPSMatchState::Extracted)
		{
			GameMode->RestartRun();
		}
	}
}
