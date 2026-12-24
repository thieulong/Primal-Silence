#include "Core/PSGameMode.h"

#include "Core/PSAudioDirector.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Interactables/PSBreakerTerminal.h"
#include "Interactables/PSExtractionBulkhead.h"
#include "Interactables/PSMouseDragDoor.h"
#include "Kismet/GameplayStatics.h"
#include "Player/PSDebugHUD.h"
#include "Player/PSPlayerCharacter.h"
#include "Player/PSPlayerController.h"

namespace
{
	template <typename T>
	void ShuffleArray(TArray<T>& Array)
	{
		for (int32 i = Array.Num() - 1; i > 0; --i)
		{
			const int32 j = FMath::RandRange(0, i);
			if (i != j)
			{
				Array.Swap(i, j);
			}
		}
	}
}

APSGameMode::APSGameMode()
{
	DefaultPawnClass = APSPlayerCharacter::StaticClass();
	PlayerControllerClass = APSPlayerController::StaticClass();
	HUDClass = APSDebugHUD::StaticClass();
}

void APSGameMode::BeginPlay()
{
	Super::BeginPlay();

	if (UWorld* World = GetWorld())
	{
		if (!UGameplayStatics::GetActorOfClass(World, APSAudioDirector::StaticClass()))
		{
			FActorSpawnParameters SpawnParams;
			SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			World->SpawnActor<APSAudioDirector>(APSAudioDirector::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, SpawnParams);
		}
	}

	InitializeRunRandomizer();
}

void APSGameMode::InitializeRunRandomizer()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	MatchState = EPSMatchState::Playing;
	PoweredBreakers.Empty();
	ActiveBreakersPowered = 0;

	// 1. Find all secondary mouse-drag doors and randomly jam NumSecondaryDoorsToJam (default 2 of 4).
	TArray<APSMouseDragDoor*> SecondaryDoors;
	for (TActorIterator<APSMouseDragDoor> It(World); It; ++It)
	{
		APSMouseDragDoor* Door = *It;
		if (Door && Door->bIsSecondaryDoor)
		{
			Door->SetJammed(false);
			SecondaryDoors.Add(Door);
		}
	}

	ShuffleArray(SecondaryDoors);
	const int32 DoorsToJam = FMath::Min(NumSecondaryDoorsToJam, SecondaryDoors.Num());
	for (int32 i = 0; i < DoorsToJam; ++i)
	{
		SecondaryDoors[i]->SetJammed(true);
	}

	// 2. Find all breaker terminals and randomly activate NumBreakersToActivate (default 2 of 3).
	TArray<APSBreakerTerminal*> Breakers;
	for (TActorIterator<APSBreakerTerminal> It(World); It; ++It)
	{
		APSBreakerTerminal* Breaker = *It;
		if (Breaker)
		{
			Breaker->OnBreakerPowered.RemoveDynamic(this, &APSGameMode::HandleBreakerPowered);
			Breaker->SetActiveThisRun(false);
			Breakers.Add(Breaker);
		}
	}

	ShuffleArray(Breakers);
	const int32 BreakersToActivate = FMath::Min(NumBreakersToActivate, Breakers.Num());
	for (int32 i = 0; i < BreakersToActivate; ++i)
	{
		Breakers[i]->SetActiveThisRun(true);
		Breakers[i]->OnBreakerPowered.AddDynamic(this, &APSGameMode::HandleBreakerPowered);
	}

	ActiveBreakersTotal = (BreakersToActivate > 0) ? BreakersToActivate : NumBreakersToActivate;

	// 3. Ensure all extraction bulkheads start locked until active breakers are powered.
	for (TActorIterator<APSExtractionBulkhead> It(World); It; ++It)
	{
		if (APSExtractionBulkhead* Bulkhead = *It)
		{
			Bulkhead->SetBreakersUnlocked(false);
		}
	}

	bRunRandomizerInitialized = (SecondaryDoors.Num() > 0 || Breakers.Num() > 0);

	UE_LOG(LogTemp, Log, TEXT("PSGameMode: Sector B Run Randomizer initialized — Jammed %d/%d secondary doors, Activated %d/%d breakers."),
		DoorsToJam, SecondaryDoors.Num(), BreakersToActivate, Breakers.Num());
}

void APSGameMode::HandleBreakerPowered(APSBreakerTerminal* Terminal)
{
	if (!Terminal || MatchState != EPSMatchState::Playing)
	{
		return;
	}

	if (PoweredBreakers.Contains(Terminal))
	{
		return;
	}

	PoweredBreakers.Add(Terminal);
	ActiveBreakersPowered = PoweredBreakers.Num();

	UE_LOG(LogTemp, Log, TEXT("PSGameMode: Breaker powered (%d/%d)."), ActiveBreakersPowered, ActiveBreakersTotal);

	if (ActiveBreakersTotal > 0 && ActiveBreakersPowered >= ActiveBreakersTotal)
	{
		UWorld* World = GetWorld();
		if (World)
		{
			for (TActorIterator<APSExtractionBulkhead> It(World); It; ++It)
			{
				if (APSExtractionBulkhead* Bulkhead = *It)
				{
					Bulkhead->SetBreakersUnlocked(true);
				}
			}
		}

		UE_LOG(LogTemp, Log, TEXT("PSGameMode: All active breakers restored — Extraction Bulkhead UNLOCKED!"));
	}
}

void APSGameMode::NotifyPlayerCaptured()
{
	if (MatchState != EPSMatchState::Playing)
	{
		return;
	}

	MatchState = EPSMatchState::Captured;

	if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
	{
		if (ACharacter* PlayerChar = Cast<ACharacter>(PC->GetPawn()))
		{
			if (UCharacterMovementComponent* MoveComp = PlayerChar->GetCharacterMovement())
			{
				MoveComp->StopMovementImmediately();
				MoveComp->DisableMovement();
			}
		}
	}

	UE_LOG(LogTemp, Warning, TEXT("PSGameMode: Player CAPTURED by Velociraptor. Press [R] to restart."));
}

void APSGameMode::NotifyPlayerExtracted()
{
	if (MatchState != EPSMatchState::Playing)
	{
		return;
	}

	MatchState = EPSMatchState::Extracted;

	if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
	{
		if (ACharacter* PlayerChar = Cast<ACharacter>(PC->GetPawn()))
		{
			if (UCharacterMovementComponent* MoveComp = PlayerChar->GetCharacterMovement())
			{
				MoveComp->StopMovementImmediately();
				MoveComp->DisableMovement();
			}
		}
	}

	UE_LOG(LogTemp, Log, TEXT("PSGameMode: Player EXTRACTED from Sector B! Press [R] to play again."));
}

void APSGameMode::RestartRun()
{
	const FString CurrentLevel = UGameplayStatics::GetCurrentLevelName(this, true);
	if (!CurrentLevel.IsEmpty())
	{
		UGameplayStatics::OpenLevel(this, FName(*CurrentLevel));
	}
}

void APSGameMode::GetActiveBreakersStatus(int32& OutPowered, int32& OutTotal) const
{
	OutPowered = ActiveBreakersPowered;
	OutTotal = ActiveBreakersTotal;
}
