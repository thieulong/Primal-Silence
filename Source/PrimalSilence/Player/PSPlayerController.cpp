#include "Player/PSPlayerController.h"
#include "Player/PSDebugHUD.h"
#include "Player/PSPlayerCharacter.h"
#include "AI/PSRaptorAIController.h"
#include "Core/PSGameMode.h"
#include "Core/PSTypes.h"

#include "Components/InputComponent.h"
#include "Engine/Engine.h"
#include "Engine/LocalPlayer.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/World.h"
#include "EngineUtils.h"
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
			if (ControllerMappingContext && !Subsystem->HasMappingContext(ControllerMappingContext))
			{
				Subsystem->AddMappingContext(ControllerMappingContext, 1);
			}
		}
	}

	// Smooth Apple Silicon frame pacing (60 FPS cap + VSync) to prevent frame-time spikes
	ConsoleCommand(TEXT("r.VSync 1"), /*bWriteToLog=*/false);
	ConsoleCommand(TEXT("t.MaxFPS 60"), /*bWriteToLog=*/false);

	// Apply default Lighting Preset 2 (Deep Horror) on match start
	ApplyBrightnessPreset(false);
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

	ToggleDinoStatusHUDAction = NewObject<UInputAction>(this, TEXT("IA_PSToggleDinoStatusHUD"));
	ToggleDinoStatusHUDAction->ValueType = EInputActionValueType::Boolean;

	ToggleGhostModeAction = NewObject<UInputAction>(this, TEXT("IA_PSToggleGhostMode"));
	ToggleGhostModeAction->ValueType = EInputActionValueType::Boolean;

	CycleBrightnessAction = NewObject<UInputAction>(this, TEXT("IA_PSCycleBrightness"));
	CycleBrightnessAction->ValueType = EInputActionValueType::Boolean;

	RestartRunAction = NewObject<UInputAction>(this, TEXT("IA_PSRestartRun"));
	RestartRunAction->ValueType = EInputActionValueType::Boolean;

	ControllerMappingContext->MapKey(ToggleDebugHUDAction, EKeys::Tab);
	ControllerMappingContext->MapKey(ToggleGhostModeAction, EKeys::X);
	ControllerMappingContext->MapKey(CycleBrightnessAction, EKeys::B);
}

void APSPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();

	BuildControllerInputMappings();

	if (const ULocalPlayer* LocalPlayer = GetLocalPlayer())
	{
		if (UEnhancedInputLocalPlayerSubsystem* Subsystem = LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>())
		{
			if (ControllerMappingContext && !Subsystem->HasMappingContext(ControllerMappingContext))
			{
				Subsystem->AddMappingContext(ControllerMappingContext, 1);
			}
		}
	}

	// Bind [H] Dino Status HUD and [R] Restart Run directly with bConsumeInput=false so:
	// - [H] never depends on IMC registration timing/priority
	// - [R] passes straight through to PlayerCharacter Interact during Playing, and restarts run only when Captured/Extracted
	if (InputComponent)
	{
		FInputKeyBinding& DinoHudKeyBinding = InputComponent->BindKey(
			EKeys::H, IE_Pressed, this, &APSPlayerController::HandleToggleDinoStatusHUD);
		DinoHudKeyBinding.bConsumeInput = false;
		DinoHudKeyBinding.bExecuteWhenPaused = true;

		FInputKeyBinding& RestartKeyBinding = InputComponent->BindKey(
			EKeys::R, IE_Pressed, this, &APSPlayerController::HandleRestartRun);
		RestartKeyBinding.bConsumeInput = false;
		RestartKeyBinding.bExecuteWhenPaused = true;
	}

	if (UEnhancedInputComponent* EnhancedInput = Cast<UEnhancedInputComponent>(InputComponent))
	{
		EnhancedInput->BindAction(ToggleDebugHUDAction, ETriggerEvent::Started, this, &APSPlayerController::HandleToggleDebugHUD);
		EnhancedInput->BindAction(ToggleGhostModeAction, ETriggerEvent::Started, this, &APSPlayerController::HandleToggleGhostMode);
		EnhancedInput->BindAction(CycleBrightnessAction, ETriggerEvent::Started, this, &APSPlayerController::HandleCycleBrightnessPreset);
	}
}

void APSPlayerController::HandleToggleDebugHUD()
{
	if (APSDebugHUD* DebugHUD = Cast<APSDebugHUD>(GetHUD()))
	{
		DebugHUD->ToggleDebugOverlay();
	}
}

void APSPlayerController::HandleToggleDinoStatusHUD()
{
	APSDebugHUD* DebugHUD = Cast<APSDebugHUD>(GetHUD());
	if (!DebugHUD)
	{
		ClientSetHUD(APSDebugHUD::StaticClass());
		DebugHUD = Cast<APSDebugHUD>(GetHUD());
	}

	if (DebugHUD)
	{
		DebugHUD->ToggleDinoStatusHUD();
		UE_LOG(LogTemp, Log, TEXT("[HUD] [H] Dino Status HUD: %s"),
			DebugHUD->IsDinoStatusHUDVisible() ? TEXT("VISIBLE") : TEXT("HIDDEN"));
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("[HUD] [H] ToggleDinoStatusHUD failed: HUD is not APSDebugHUD."));
	}
}

void APSPlayerController::HandleToggleGhostMode()
{
	APSPlayerCharacter* PlayerChar = Cast<APSPlayerCharacter>(GetPawn());
	if (!PlayerChar)
	{
		return;
	}

	PlayerChar->ToggleGhostMode();
	const bool bNowGhost = PlayerChar->IsGhostModeInvisible();
	UE_LOG(LogTemp, Log, TEXT("[Player] [X] Ghost Mode: %s"), bNowGhost ? TEXT("ENABLED (Invisible to Dinosaur)") : TEXT("DISABLED"));

	if (bNowGhost && GetWorld())
	{
		for (TActorIterator<APSRaptorAIController> It(GetWorld()); It; ++It)
		{
			if (APSRaptorAIController* RaptorAI = *It)
			{
				const EPSRaptorState State = RaptorAI->GetCurrentState();
				if (State == EPSRaptorState::Chase ||
					State == EPSRaptorState::SuspiciousLockOn ||
					State == EPSRaptorState::StalkAmbush ||
					State == EPSRaptorState::SneakAttack)
				{
					RaptorAI->TransitionToState(EPSRaptorState::Patrol);
				}
			}
		}
	}
}

FString APSPlayerController::GetBrightnessPresetName() const
{
	switch (BrightnessPresetIndex)
	{
	case 1:  return TEXT("Bright Inspection");
	case 2:  return TEXT("Deep Horror");
	default: return TEXT("Readable Horror");
	}
}

float APSPlayerController::GetBrightnessPresetBias() const
{
	switch (BrightnessPresetIndex)
	{
	case 1:  return 3.6f;
	case 2:  return 1.5f;
	default: return 2.6f;
	}
}

void APSPlayerController::HandleCycleBrightnessPreset()
{
	BrightnessPresetIndex = (BrightnessPresetIndex + 1) % 3;
	ApplyBrightnessPreset(true);
}

void APSPlayerController::ApplyBrightnessPreset(bool bShowOnScreenMessage)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const float TargetBias = GetBrightnessPresetBias();
	const FString PresetName = GetBrightnessPresetName();

	for (TActorIterator<APostProcessVolume> It(World); It; ++It)
	{
		if (APostProcessVolume* PPV = *It)
		{
			if (PPV->bUnbound)
			{
				PPV->Settings.bOverride_AutoExposureBias = true;
				PPV->Settings.AutoExposureBias = TargetBias;
			}
		}
	}

	const FString Msg = FString::Printf(TEXT("[B] Lighting Preset %d: %s (%+.1f EV)"), BrightnessPresetIndex, *PresetName, TargetBias);
	UE_LOG(LogTemp, Log, TEXT("[Lighting] %s"), *Msg);
	if (bShowOnScreenMessage && GEngine)
	{
		GEngine->AddOnScreenDebugMessage(405, 3.0f, FColor(120, 235, 225), Msg);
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
