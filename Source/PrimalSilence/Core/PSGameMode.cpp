#include "Core/PSGameMode.h"

#include "AI/PSPatrolWaypoint.h"
#include "Core/PSAudioDirector.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Interactables/PSAccessCardPickup.h"
#include "Interactables/PSBreakerTerminal.h"
#include "Interactables/PSEscapeDoor.h"
#include "Interactables/PSExtractionBulkhead.h"
#include "Interactables/PSMouseDragDoor.h"
#include "Kismet/GameplayStatics.h"
#include "NavigationSystem.h"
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

	MissionStage = EPSMissionStage::ReachEscapeDoor;
	CachedEscapeDoor.Reset();
	SpawnedAccessCard.Reset();

	if (UWorld* World = GetWorld())
	{
		if (!UGameplayStatics::GetActorOfClass(World, APSAudioDirector::StaticClass()))
		{
			FActorSpawnParameters SpawnParams;
			SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			World->SpawnActor<APSAudioDirector>(APSAudioDirector::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, SpawnParams);
		}

		// Cache the level's EscapeDoor (if present) and verify 0 pre-spawned AccessCardPickups
		CachedEscapeDoor = Cast<APSEscapeDoor>(UGameplayStatics::GetActorOfClass(World, APSEscapeDoor::StaticClass()));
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

	UE_LOG(LogTemp, Log, TEXT("PSGameMode: Player EXTRACTED from facility! Press [R] to play again."));
}

void APSGameMode::TriggerExtracted()
{
	NotifyPlayerExtracted();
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

// -----------------------------------------------------------------------------
// Milestone 16: Escape Door -> Delayed Distant Access Card Mission
// -----------------------------------------------------------------------------
AActor* APSGameMode::GetActiveMissionTargetActor() const
{
	if (MissionStage == EPSMissionStage::Escaped)
	{
		return nullptr;
	}

	if (MissionStage == EPSMissionStage::FindAccessCard)
	{
		if (SpawnedAccessCard.IsValid() && !SpawnedAccessCard->IsPickedUp())
		{
			return SpawnedAccessCard.Get();
		}
	}

	if (!CachedEscapeDoor.IsValid())
	{
		if (UWorld* World = GetWorld())
		{
			CachedEscapeDoor = Cast<APSEscapeDoor>(UGameplayStatics::GetActorOfClass(World, APSEscapeDoor::StaticClass()));
		}
	}

	return CachedEscapeDoor.Get();
}

void APSGameMode::OnEscapeDoorInteractedLocked(APSEscapeDoor* Door, AActor* Interactor)
{
	if (MatchState != EPSMatchState::Playing)
	{
		return;
	}

	if (Door)
	{
		CachedEscapeDoor = Door;
	}

	if (APSPlayerCharacter* PlayerChar = Cast<APSPlayerCharacter>(Interactor))
	{
		PlayerChar->ShowHudNotice(TEXT("LOCKED — SECURITY ACCESS CARD REQUIRED"), 3.5f);
	}
	else if (APSPlayerCharacter* FallbackPlayer = Cast<APSPlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0)))
	{
		FallbackPlayer->ShowHudNotice(TEXT("LOCKED — SECURITY ACCESS CARD REQUIRED"), 3.5f);
	}

	// Delayed spawn: only spawn ONE distant Access Card the first time the locked door is tried
	if (MissionStage == EPSMissionStage::ReachEscapeDoor && !SpawnedAccessCard.IsValid())
	{
		MissionStage = EPSMissionStage::FindAccessCard;
		const FVector DoorLoc = Door ? Door->GetActorLocation() : FVector::ZeroVector;
		SpawnedAccessCard = SpawnDistantAccessCard(DoorLoc);
	}
}

APSAccessCardPickup* APSGameMode::SpawnDistantAccessCard(const FVector& DoorLocation)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}

	TArray<FVector> DistantCandidates;
	TArray<FVector> FallbackCandidates;

	for (TActorIterator<APSPatrolWaypoint> It(World); It; ++It)
	{
		if (const APSPatrolWaypoint* Wp = *It)
		{
			const FVector WpLoc = Wp->GetActorLocation();
			const float Dist2D = FVector::Dist2D(WpLoc, DoorLocation);
			if (Dist2D >= MinAccessCardDistanceFromDoor)
			{
				DistantCandidates.Add(WpLoc);
			}
			else
			{
				FallbackCandidates.Add(WpLoc);
			}
		}
	}

	ShuffleArray(DistantCandidates);
	if (DistantCandidates.Num() == 0 && FallbackCandidates.Num() > 0)
	{
		FallbackCandidates.Sort([&DoorLocation](const FVector& A, const FVector& B)
		{
			return FVector::Dist2D(A, DoorLocation) > FVector::Dist2D(B, DoorLocation);
		});
		DistantCandidates.Add(FallbackCandidates[0]);
	}

	UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
	FVector ChosenLoc = DoorLocation + FVector(-200.0f, 0.0f, 0.0f);
	bool bFoundNavPoint = false;

	for (const FVector& Candidate : DistantCandidates)
	{
		FVector TestPt = Candidate;
		if (NavSys)
		{
			FNavLocation NavLoc;
			if (!NavSys->ProjectPointToNavigation(Candidate, NavLoc, FVector(250.0f, 250.0f, 220.0f)))
			{
				continue;
			}
			TestPt = NavLoc.Location;
		}

		// Clean downward floor line-trace so the card rests flush on the floor
		FHitResult FloorHit;
		FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(PSAccessCardFloorTrace), true);
		const FVector TraceStart(TestPt.X, TestPt.Y, TestPt.Z + 120.0f);
		const FVector TraceEnd(TestPt.X, TestPt.Y, TestPt.Z - 260.0f);
		if (World->LineTraceSingleByChannel(FloorHit, TraceStart, TraceEnd, ECC_WorldStatic, QueryParams))
		{
			ChosenLoc = FloorHit.ImpactPoint + FVector(0.0f, 0.0f, 1.5f);
		}
		else
		{
			ChosenLoc = TestPt + FVector(0.0f, 0.0f, 1.5f);
		}
		bFoundNavPoint = true;
		break;
	}

	if (!bFoundNavPoint && DistantCandidates.Num() > 0)
	{
		const FVector Fallback = DistantCandidates[0];
		FHitResult FloorHit;
		FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(PSAccessCardFloorTraceFallback), true);
		if (World->LineTraceSingleByChannel(FloorHit, Fallback + FVector(0, 0, 120.0f), Fallback - FVector(0, 0, 260.0f), ECC_WorldStatic, QueryParams))
		{
			ChosenLoc = FloorHit.ImpactPoint + FVector(0.0f, 0.0f, 1.5f);
		}
		else
		{
			ChosenLoc = Fallback;
		}
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	const FRotator RandomYaw(0.0f, FMath::FRandRange(0.0f, 360.0f), 0.0f);
	APSAccessCardPickup* Pickup = World->SpawnActor<APSAccessCardPickup>(
		APSAccessCardPickup::StaticClass(), ChosenLoc, RandomYaw, SpawnParams);

	if (Pickup)
	{
		const float Dist2D = FVector::Dist2D(ChosenLoc, DoorLocation);
		UE_LOG(LogTemp, Log,
			TEXT("PSGameMode: Delayed Access Card spawned at (%s), Dist2D=%.1f cm from EscapeDoor (NavVerified=%s)."),
			*ChosenLoc.ToCompactString(), Dist2D, bFoundNavPoint ? TEXT("true") : TEXT("false"));
	}

	return Pickup;
}

void APSGameMode::OnAccessCardPickedUp(AActor* Picker)
{
	if (MatchState != EPSMatchState::Playing)
	{
		return;
	}

	MissionStage = EPSMissionStage::ReturnWithAccessCard;

	if (APSPlayerCharacter* PlayerChar = Cast<APSPlayerCharacter>(Picker))
	{
		PlayerChar->ShowHudNotice(TEXT("ACCESS CARD ACQUIRED — RETURN TO ESCAPE DOOR"), 3.5f);
	}

	UE_LOG(LogTemp, Log, TEXT("PSGameMode: Access Card acquired — MissionStage -> ReturnWithAccessCard."));
}

void APSGameMode::OnEscapeDoorUnlocked(AActor* Escaper)
{
	if (MatchState != EPSMatchState::Playing)
	{
		return;
	}

	MissionStage = EPSMissionStage::Escaped;

	if (APSPlayerCharacter* PlayerChar = Cast<APSPlayerCharacter>(Escaper))
	{
		PlayerChar->ShowHudNotice(TEXT("ESCAPE DOOR UNLOCKED — FACILITY EXTRACTED"), 4.0f);
	}

	UE_LOG(LogTemp, Log, TEXT("PSGameMode: Escape Door UNLOCKED — MissionStage -> Escaped, calling TriggerExtracted()."));
	TriggerExtracted();
}
