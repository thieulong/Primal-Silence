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

	struct FAccessCardCandidate
	{
		FVector Location;
		FName ZoneName;
		float Dist2D = 0.0f;
	};

	const float MinDist = FMath::Max(MinAccessCardDistanceFromDoor, 5500.0f);

	// Milestone 18B: Primary randomized spawn table strictly inside the Season 1 Upper Observatory (Z ~ 1065 cm)
	// Verified floor meshes from Map1.umap so players visit the Upper Observatory every run!
	const FString CurrentMapName = World->GetMapName();
	const bool bIsResearchFacility =
		CurrentMapName.Contains(TEXT("ResearchFacility"), ESearchCase::IgnoreCase) ||
		CurrentMapName.Contains(TEXT("SciFiFacility"), ESearchCase::IgnoreCase);

	if (bIsResearchFacility)
	{
		TArray<FVector> UpperObservatorySpots = {
			FVector(2145.0f, -4980.0f, 1068.0f), // Central Observatory Ring Center
			FVector(2145.0f, -5475.0f, 1064.0f), // Observatory South Deck
			FVector(2983.0f, -4633.0f, 1068.0f), // Observatory East Window Overlook
			FVector(1307.0f, -4633.0f, 1068.0f), // Observatory West Window Overlook
			FVector(2783.0f, -4616.0f, 1068.0f), // Observatory North-East Console Deck
			FVector(1507.0f, -4616.0f, 1068.0f), // Observatory North-West Console Deck
			FVector(2647.0f, -5434.0f, 1068.0f), // Observatory South-East Platform
			FVector(1643.0f, -5434.0f, 1068.0f), // Observatory South-West Platform
		};
		ShuffleArray(UpperObservatorySpots);

		for (const FVector& ObsPt : UpperObservatorySpots)
		{
			FHitResult FloorHit;
			FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(PSAccessCardObsFloorTrace), true);
			const FVector TraceStart(ObsPt.X, ObsPt.Y, ObsPt.Z + 120.0f);
			const FVector TraceEnd(ObsPt.X, ObsPt.Y, ObsPt.Z - 160.0f);
			if (World->LineTraceSingleByChannel(FloorHit, TraceStart, TraceEnd, ECC_WorldStatic, QueryParams))
			{
				const FVector SpawnLoc = FloorHit.ImpactPoint + FVector(0.0f, 0.0f, 1.8f);
				FActorSpawnParameters SpawnParams;
				SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
				const FRotator RandomYaw(0.0f, FMath::FRandRange(0.0f, 360.0f), 0.0f);
				if (APSAccessCardPickup* Pickup = World->SpawnActor<APSAccessCardPickup>(
					APSAccessCardPickup::StaticClass(), SpawnLoc, RandomYaw, SpawnParams))
				{
					UE_LOG(LogTemp, Log,
						TEXT("PSGameMode: Access Card spawned in Upper Observatory at (%s), Dist2D=%.1f cm from EscapeDoor."),
						*SpawnLoc.ToCompactString(), FVector::Dist2D(SpawnLoc, DoorLocation));
					return Pickup;
				}
			}
		}
	}

	TArray<FAccessCardCandidate> StrictSeason1Candidates;
	TArray<FAccessCardCandidate> SouthYSeason1Candidates;
	TArray<FAccessCardCandidate> DistantFallbackCandidates;
	TArray<FAccessCardCandidate> AnyFallbackCandidates;

	for (TActorIterator<APSPatrolWaypoint> It(World); It; ++It)
	{
		if (const APSPatrolWaypoint* Wp = *It)
		{
			const FVector WpLoc = Wp->GetActorLocation();
			const float Dist2D = FVector::Dist2D(WpLoc, DoorLocation);
			const FString ZoneStr = Wp->ZoneName.ToString();
			const bool bIsSeason1Zone = ZoneStr.StartsWith(TEXT("S1_"));
			const bool bIsSeason2Zone = ZoneStr.StartsWith(TEXT("S2_"));

			FAccessCardCandidate Cand{ WpLoc, Wp->ZoneName, Dist2D };

			if (Dist2D >= MinDist && bIsSeason1Zone)
			{
				StrictSeason1Candidates.Add(Cand);
			}
			else if (Dist2D >= MinDist && !bIsSeason2Zone && WpLoc.Y < -2000.0f)
			{
				SouthYSeason1Candidates.Add(Cand);
			}
			else if (Dist2D >= MinDist && !bIsSeason2Zone)
			{
				DistantFallbackCandidates.Add(Cand);
			}
			else
			{
				AnyFallbackCandidates.Add(Cand);
			}
		}
	}

	ShuffleArray(StrictSeason1Candidates);
	ShuffleArray(SouthYSeason1Candidates);
	ShuffleArray(DistantFallbackCandidates);

	TArray<FAccessCardCandidate> OrderedCandidates;
	OrderedCandidates.Append(StrictSeason1Candidates);
	OrderedCandidates.Append(SouthYSeason1Candidates);
	if (OrderedCandidates.Num() == 0)
	{
		OrderedCandidates.Append(DistantFallbackCandidates);
	}
	if (OrderedCandidates.Num() == 0 && AnyFallbackCandidates.Num() > 0)
	{
		AnyFallbackCandidates.Sort([](const FAccessCardCandidate& A, const FAccessCardCandidate& B)
		{
			return A.Dist2D > B.Dist2D;
		});
		OrderedCandidates.Add(AnyFallbackCandidates[0]);
	}

	const bool bEnforceMinDistOnNav = (StrictSeason1Candidates.Num() > 0 || SouthYSeason1Candidates.Num() > 0 || DistantFallbackCandidates.Num() > 0);
	UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
	FVector ChosenLoc = DoorLocation + FVector(-200.0f, 0.0f, 0.0f);
	FName ChosenZone = NAME_None;
	bool bFoundNavPoint = false;

	for (const FAccessCardCandidate& Candidate : OrderedCandidates)
	{
		FVector TestPt = Candidate.Location;
		if (NavSys)
		{
			FNavLocation NavLoc;
			if (!NavSys->ProjectPointToNavigation(Candidate.Location, NavLoc, FVector(250.0f, 250.0f, 220.0f)))
			{
				continue;
			}
			TestPt = NavLoc.Location;
			if (bEnforceMinDistOnNav && FVector::Dist2D(TestPt, DoorLocation) < MinDist)
			{
				continue;
			}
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
		ChosenZone = Candidate.ZoneName;
		bFoundNavPoint = true;
		break;
	}

	if (!bFoundNavPoint && OrderedCandidates.Num() > 0)
	{
		const FAccessCardCandidate& Fallback = OrderedCandidates[0];
		FHitResult FloorHit;
		FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(PSAccessCardFloorTraceFallback), true);
		if (World->LineTraceSingleByChannel(FloorHit, Fallback.Location + FVector(0, 0, 120.0f), Fallback.Location - FVector(0, 0, 260.0f), ECC_WorldStatic, QueryParams))
		{
			ChosenLoc = FloorHit.ImpactPoint + FVector(0.0f, 0.0f, 1.5f);
		}
		else
		{
			ChosenLoc = Fallback.Location;
		}
		ChosenZone = Fallback.ZoneName;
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
			TEXT("PSGameMode: Delayed Access Card spawned in Zone=%s at (%s), Dist2D=%.1f cm from EscapeDoor (MinDist=%.0f cm, NavVerified=%s, S1Pool=%d)."),
			*ChosenZone.ToString(), *ChosenLoc.ToCompactString(), Dist2D, MinDist,
			bFoundNavPoint ? TEXT("true") : TEXT("false"), StrictSeason1Candidates.Num());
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
