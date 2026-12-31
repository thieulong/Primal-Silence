#include "Gym/PSDinoGymPlayerController.h"

#include "AI/PSRaptorAIController.h"
#include "AI/PSRaptorCharacter.h"
#include "AI/PSTRexCharacter.h"
#include "Core/PSAudioHelper.h"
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
#include "Interactables/PSSlidingGlassDoor.h"
#include "Player/PSPlayerCharacter.h"

APSDinoGymPlayerController::APSDinoGymPlayerController()
{
}

void APSDinoGymPlayerController::BeginPlay()
{
	Super::BeginPlay();

	FInputModeGameOnly InputMode;
	SetInputMode(InputMode);
	bShowMouseCursor = false;

	BuildGymInputMappings();

	if (const ULocalPlayer* LocalPlayer = GetLocalPlayer())
	{
		if (UEnhancedInputLocalPlayerSubsystem* Subsystem = LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>())
		{
			if (GymMappingContext)
			{
				Subsystem->AddMappingContext(GymMappingContext, 2);
			}
		}
	}

	if (APSPlayerCharacter* PlayerChar = Cast<APSPlayerCharacter>(GetPawn()))
	{
		PlayerChar->bGhostModeInvisible = true;
	}

	if (APSRaptorCharacter* Raptor = GetShowcaseRaptor())
	{
		Raptor->SetShowcaseMode(true, bWalkInPlace);
		if (APSRaptorAIController* RaptorAI = Cast<APSRaptorAIController>(Raptor->GetController()))
		{
			RaptorAI->SetShowcasePaused(true);
		}
	}

	if (APSTRexCharacter* TRex = GetShowcaseTRex())
	{
		TRex->SetShowcaseMode(true, bWalkInPlace);
		bControlTRex = true;
	}
	else
	{
		bControlTRex = false;
	}
}

void APSDinoGymPlayerController::BuildGymInputMappings()
{
	if (GymMappingContext)
	{
		return;
	}

	GymMappingContext = NewObject<UInputMappingContext>(this, TEXT("IMC_PSDinoGym"));

	auto MakeBoolAction = [this](const TCHAR* Name, const FKey& Key) -> UInputAction*
	{
		UInputAction* NewAction = NewObject<UInputAction>(this, Name);
		NewAction->ValueType = EInputActionValueType::Boolean;
		GymMappingContext->MapKey(NewAction, Key);
		return NewAction;
	};

	Action1 = MakeBoolAction(TEXT("IA_Gym_1_PatrolQuad"), EKeys::One);
	Action2 = MakeBoolAction(TEXT("IA_Gym_2_PatrolBiped"), EKeys::Two);
	Action3 = MakeBoolAction(TEXT("IA_Gym_3_ChaseRun"), EKeys::Three);
	Action4 = MakeBoolAction(TEXT("IA_Gym_4_AttackHiss"), EKeys::Four);
	Action5 = MakeBoolAction(TEXT("IA_Gym_5_Search"), EKeys::Five);
	Action6 = MakeBoolAction(TEXT("IA_Gym_6_SneakAttack"), EKeys::Six);
	Action7 = MakeBoolAction(TEXT("IA_Gym_7_Roar"), EKeys::Seven);
	Action8 = MakeBoolAction(TEXT("IA_Gym_8_Curious"), EKeys::Eight);
	Action9 = MakeBoolAction(TEXT("IA_Gym_9_BendDown"), EKeys::Nine);
	Action0 = MakeBoolAction(TEXT("IA_Gym_0_StandUp"), EKeys::Zero);
	ActionMinus = MakeBoolAction(TEXT("IA_Gym_Minus_HeadShake"), EKeys::Hyphen);
	ActionEquals = MakeBoolAction(TEXT("IA_Gym_Equals_GlassReroute"), EKeys::Equals);
	ActionU = MakeBoolAction(TEXT("IA_Gym_U_SniffTrail"), EKeys::U);
	ActionI = MakeBoolAction(TEXT("IA_Gym_I_CuriousCarPeek"), EKeys::I);
	ActionO = MakeBoolAction(TEXT("IA_Gym_O_TerritorialStomp"), EKeys::O);
	ActionP = MakeBoolAction(TEXT("IA_Gym_P_WakeUpRoar"), EKeys::P);
	ActionToggleWalkInPlace = MakeBoolAction(TEXT("IA_Gym_M_ToggleWalkInPlace"), EKeys::M);
	ActionCycleAudioCue = MakeBoolAction(TEXT("IA_Gym_N_CycleAudioCue"), EKeys::N);
	ActionToggleGhostMode = MakeBoolAction(TEXT("IA_Gym_G_ToggleGhostMode"), EKeys::G);
	ActionCycleBrightness = MakeBoolAction(TEXT("IA_Gym_B_CycleBrightness"), EKeys::B);
	ActionSwitchDino = MakeBoolAction(TEXT("IA_Gym_T_SwitchDino"), EKeys::T);
}

void APSDinoGymPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();

	BuildGymInputMappings();

	if (UEnhancedInputComponent* EnhancedInput = Cast<UEnhancedInputComponent>(InputComponent))
	{
		EnhancedInput->BindAction(Action1, ETriggerEvent::Started, this, &APSDinoGymPlayerController::HandleAction1);
		EnhancedInput->BindAction(Action2, ETriggerEvent::Started, this, &APSDinoGymPlayerController::HandleAction2);
		EnhancedInput->BindAction(Action3, ETriggerEvent::Started, this, &APSDinoGymPlayerController::HandleAction3);
		EnhancedInput->BindAction(Action4, ETriggerEvent::Started, this, &APSDinoGymPlayerController::HandleAction4);
		EnhancedInput->BindAction(Action5, ETriggerEvent::Started, this, &APSDinoGymPlayerController::HandleAction5);
		EnhancedInput->BindAction(Action6, ETriggerEvent::Started, this, &APSDinoGymPlayerController::HandleAction6);
		EnhancedInput->BindAction(Action7, ETriggerEvent::Started, this, &APSDinoGymPlayerController::HandleAction7);
		EnhancedInput->BindAction(Action8, ETriggerEvent::Started, this, &APSDinoGymPlayerController::HandleAction8);
		EnhancedInput->BindAction(Action9, ETriggerEvent::Started, this, &APSDinoGymPlayerController::HandleAction9);
		EnhancedInput->BindAction(Action0, ETriggerEvent::Started, this, &APSDinoGymPlayerController::HandleAction0);
		EnhancedInput->BindAction(ActionMinus, ETriggerEvent::Started, this, &APSDinoGymPlayerController::HandleActionMinus);
		EnhancedInput->BindAction(ActionEquals, ETriggerEvent::Started, this, &APSDinoGymPlayerController::HandleActionEquals);
		EnhancedInput->BindAction(ActionU, ETriggerEvent::Started, this, &APSDinoGymPlayerController::HandleActionU);
		EnhancedInput->BindAction(ActionI, ETriggerEvent::Started, this, &APSDinoGymPlayerController::HandleActionI);
		EnhancedInput->BindAction(ActionO, ETriggerEvent::Started, this, &APSDinoGymPlayerController::HandleActionO);
		EnhancedInput->BindAction(ActionP, ETriggerEvent::Started, this, &APSDinoGymPlayerController::HandleActionP);
		EnhancedInput->BindAction(ActionToggleWalkInPlace, ETriggerEvent::Started, this, &APSDinoGymPlayerController::HandleToggleWalkInPlace);
		EnhancedInput->BindAction(ActionCycleAudioCue, ETriggerEvent::Started, this, &APSDinoGymPlayerController::HandleCycleAudioCue);
		EnhancedInput->BindAction(ActionToggleGhostMode, ETriggerEvent::Started, this, &APSDinoGymPlayerController::HandleToggleGhostMode);
		EnhancedInput->BindAction(ActionCycleBrightness, ETriggerEvent::Started, this, &APSDinoGymPlayerController::HandleCycleBrightnessPreset);
		EnhancedInput->BindAction(ActionSwitchDino, ETriggerEvent::Started, this, &APSDinoGymPlayerController::HandleToggleActiveDino);
	}
}

APSRaptorCharacter* APSDinoGymPlayerController::GetShowcaseRaptor() const
{
	if (CachedRaptor.IsValid())
	{
		return CachedRaptor.Get();
	}

	if (UWorld* World = GetWorld())
	{
		for (TActorIterator<APSRaptorCharacter> It(World); It; ++It)
		{
			if (APSRaptorCharacter* Raptor = *It)
			{
				CachedRaptor = Raptor;
				return Raptor;
			}
		}
	}

	return nullptr;
}

APSTRexCharacter* APSDinoGymPlayerController::GetShowcaseTRex() const
{
	if (CachedTRex.IsValid())
	{
		return CachedTRex.Get();
	}

	if (UWorld* World = GetWorld())
	{
		for (TActorIterator<APSTRexCharacter> It(World); It; ++It)
		{
			if (APSTRexCharacter* TRex = *It)
			{
				CachedTRex = TRex;
				return TRex;
			}
		}
	}

	return nullptr;
}

FString APSDinoGymPlayerController::GetActionNameForIndex(int32 ActionIndex)
{
	switch (ActionIndex)
	{
	case 1:  return TEXT("Patrol (4-Legged)");
	case 2:  return TEXT("Patrol (2-Legged Brief)");
	case 3:  return TEXT("Run / Chase (2-Legged)");
	case 4:  return TEXT("Attack (Top-Down Bite Lunge)");
	case 5:  return TEXT("Search (Scan & Growl)");
	case 6:  return TEXT("Sneak Attack (Silent Stalk + Jumpscare)");
	case 7:  return TEXT("Roar (1.85s Scream & Return)");
	case 8:  return TEXT("Curious (Head Tilt + Alert Tail)");
	case 9:  return TEXT("Bend Down (Ambush Lock-On)");
	case 0:  return TEXT("Stand Up (Tall Bipedal Scan)");
	case 10: return TEXT("Disappointed Head Shake (2-Shake)");
	case 11: return TEXT("Glass-Door Slam + Head Shake");
	default: return TEXT("Idle");
	}
}

FString APSDinoGymPlayerController::GetActiveActionName() const
{
	return bControlTRex ? APSTRexCharacter::GetShowcaseActionName(ActiveActionIndex) : GetActionNameForIndex(ActiveActionIndex);
}

void APSDinoGymPlayerController::HandleToggleActiveDino()
{
	bControlTRex = !bControlTRex;
	if (bControlTRex && !GetShowcaseTRex())
	{
		bControlTRex = false;
	}
	else if (!bControlTRex && !GetShowcaseRaptor())
	{
		bControlTRex = true;
	}

	UE_LOG(LogTemp, Log, TEXT("[DinoGym] [T] Switched Active Showcase Dino -> %s"), *GetActiveDinoName());
}

void APSDinoGymPlayerController::TriggerGymAction(int32 ActionIndex)
{
	ActiveActionIndex = ActionIndex;

	if (bControlTRex)
	{
		if (APSTRexCharacter* TRex = GetShowcaseTRex())
		{
			TRex->SetShowcaseMode(true, bWalkInPlace);
			TRex->TriggerShowcaseAction(ActionIndex);
			UE_LOG(LogTemp, Log, TEXT("[DinoGym] T-Rex Triggered Action %d: %s (WalkInPlace=%s)"),
				ActionIndex,
				*APSTRexCharacter::GetShowcaseActionName(ActionIndex),
				bWalkInPlace ? TEXT("TRUE") : TEXT("FALSE"));
			return;
		}
	}

	APSRaptorCharacter* Raptor = GetShowcaseRaptor();
	if (!Raptor)
	{
		return;
	}

	// Ensure glass door is closed when triggering the [=] Glass-Door Reroute Test
	if (ActionIndex == 11 && GetWorld())
	{
		for (TActorIterator<APSSlidingGlassDoor> It(GetWorld()); It; ++It)
		{
			if (APSSlidingGlassDoor* GlassDoor = *It)
			{
				GlassDoor->SetDoorOpen(false, true);
			}
		}
	}

	Raptor->SetShowcaseMode(true, bWalkInPlace);
	if (APSRaptorAIController* RaptorAI = Cast<APSRaptorAIController>(Raptor->GetController()))
	{
		RaptorAI->SetShowcasePaused(true);
	}

	Raptor->TriggerShowcaseAction(ActionIndex);

	UE_LOG(LogTemp, Log, TEXT("[DinoGym] Triggered Action %d: %s (WalkInPlace=%s)"),
		ActionIndex,
		*GetActionNameForIndex(ActionIndex),
		bWalkInPlace ? TEXT("TRUE") : TEXT("FALSE"));
}

void APSDinoGymPlayerController::HandleToggleWalkInPlace()
{
	bWalkInPlace = !bWalkInPlace;

	if (APSRaptorCharacter* Raptor = GetShowcaseRaptor())
	{
		Raptor->SetShowcaseMode(true, bWalkInPlace);
	}
	if (APSTRexCharacter* TRex = GetShowcaseTRex())
	{
		TRex->SetShowcaseMode(true, bWalkInPlace);
	}

	UE_LOG(LogTemp, Log, TEXT("[DinoGym] [M] Movement Mode: %s"),
		bWalkInPlace ? TEXT("WALK-IN-PLACE") : TEXT("ROAMING"));
}

void APSDinoGymPlayerController::HandleCycleAudioCue()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	FVector CueLocation = FVector(0.0f, 0.0f, 180.0f);
	if (APSRaptorCharacter* Raptor = GetShowcaseRaptor())
	{
		CueLocation = Raptor->GetActorLocation() + FVector(0.0f, 0.0f, 120.0f);
	}

	FString CueName;
	UPSAudioHelper::PlayRaptorAudioCueByIndex(World, CueLocation, NextAudioCueIndex, CueName);

	const int32 TotalCues = FMath::Max(1, UPSAudioHelper::GetRaptorAudioCueCount());
	LastAudioCueIndex = NextAudioCueIndex % TotalCues;
	LastAudioCueName = CueName;
	NextAudioCueIndex = (NextAudioCueIndex + 1) % TotalCues;

	UE_LOG(LogTemp, Log, TEXT("[DinoGym] [N] Played Audio Cue [%d/%d]: %s"), LastAudioCueIndex + 1, TotalCues, *LastAudioCueName);
}

void APSDinoGymPlayerController::HandleToggleGhostMode()
{
	if (APSPlayerCharacter* PlayerChar = Cast<APSPlayerCharacter>(GetPawn()))
	{
		PlayerChar->ToggleGhostMode();
		UE_LOG(LogTemp, Log, TEXT("[DinoGym] [I] Ghost Mode: %s"),
			PlayerChar->IsGhostModeInvisible() ? TEXT("INVISIBLE (SAFE)") : TEXT("VISIBLE"));
	}
}

FString APSDinoGymPlayerController::GetBrightnessPresetName() const
{
	switch (BrightnessPresetIndex)
	{
	case 1:  return TEXT("Ultra-Bright");
	case 2:  return TEXT("Sector B Lab Lighting");
	default: return TEXT("Bright Studio");
	}
}

float APSDinoGymPlayerController::GetBrightnessPresetBias() const
{
	switch (BrightnessPresetIndex)
	{
	case 1:  return 4.5f;
	case 2:  return 2.6f;
	default: return 3.6f;
	}
}

void APSDinoGymPlayerController::HandleCycleBrightnessPreset()
{
	BrightnessPresetIndex = (BrightnessPresetIndex + 1) % 3;
	ApplyBrightnessPreset(true);
}

void APSDinoGymPlayerController::ApplyBrightnessPreset(bool bShowOnScreenMessage)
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

	const FString Msg = FString::Printf(TEXT("[B] Lighting: %s (%+.1f EV)"), *PresetName, TargetBias);
	UE_LOG(LogTemp, Log, TEXT("[DinoGym] %s"), *Msg);
	if (bShowOnScreenMessage && GEngine)
	{
		GEngine->AddOnScreenDebugMessage(410, 3.0f, FColor(120, 235, 225), Msg);
	}
}
