#include "AI/PSRaptorAIController.h"

#include "AI/PSEQSHelper.h"
#include "AI/PSPatrolWaypoint.h"
#include "AI/PSRaptorCharacter.h"
#include "Core/PSGameMode.h"
#include "Interactables/PSHidingSpot.h"
#include "Interactables/PSSlamDoor.h"
#include "Kismet/GameplayStatics.h"
#include "Navigation/PathFollowingComponent.h"
#include "NavigationSystem.h"
#include "Perception/AIPerceptionComponent.h"
#include "Perception/AISenseConfig_Hearing.h"
#include "Perception/AISenseConfig_Sight.h"
#include "Perception/AISense_Hearing.h"
#include "Perception/AISense_Sight.h"
#include "Player/PSFlareActor.h"
#include "Player/PSPlayerCharacter.h"
#include "Player/PSVisibilityComponent.h"

APSRaptorAIController::APSRaptorAIController()
{
	PrimaryActorTick.bCanEverTick = true;

	RaptorPerception = CreateDefaultSubobject<UAIPerceptionComponent>(TEXT("RaptorPerception"));
	SetPerceptionComponent(*RaptorPerception);

	SightConfig = CreateDefaultSubobject<UAISenseConfig_Sight>(TEXT("SightConfig"));
	SightConfig->SightRadius = SightMaxRange;
	SightConfig->LoseSightRadius = SightMaxRange + 400.f;
	SightConfig->PeripheralVisionAngleDegrees = 55.f;
	SightConfig->SetMaxAge(5.f);
	SightConfig->DetectionByAffiliation.bDetectEnemies = true;
	SightConfig->DetectionByAffiliation.bDetectNeutrals = true;
	SightConfig->DetectionByAffiliation.bDetectFriendlies = true;

	HearingConfig = CreateDefaultSubobject<UAISenseConfig_Hearing>(TEXT("HearingConfig"));
	HearingConfig->HearingRange = HearingMaxRange;
	HearingConfig->SetMaxAge(8.f);
	HearingConfig->DetectionByAffiliation.bDetectEnemies = true;
	HearingConfig->DetectionByAffiliation.bDetectNeutrals = true;
	HearingConfig->DetectionByAffiliation.bDetectFriendlies = true;

	RaptorPerception->ConfigureSense(*SightConfig);
	RaptorPerception->ConfigureSense(*HearingConfig);
	RaptorPerception->SetDominantSense(UAISense_Sight::StaticClass());
	RaptorPerception->OnTargetPerceptionUpdated.AddDynamic(this, &APSRaptorAIController::HandleTargetPerceptionUpdated);
}

void APSRaptorAIController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);

	RunElapsedTime = 0.f;
	bZone1GraceBroken = false;
	ChaseTelegraphTimer = 0.f;

	CachePatrolWaypoints();
	TransitionToState(EPSRaptorState::Patrol);
}

bool APSRaptorAIController::IsZone1AntiCampActive() const
{
	return !bZone1GraceBroken && RunElapsedTime < Zone1GraceDuration;
}

bool APSRaptorAIController::IsWaypointRestrictedByAntiCamp(const APSPatrolWaypoint* Waypoint) const
{
	if (!Waypoint || !IsZone1AntiCampActive())
	{
		return false;
	}

	static const FName Zone1Name(TEXT("Zone1"));
	static const FName AirlockName(TEXT("Airlock"));
	return Waypoint->ZoneName == Zone1Name ||
	       Waypoint->ZoneName == AirlockName ||
	       Waypoint->GetActorLocation().X < Zone1MaxX;
}

void APSRaptorAIController::CachePatrolWaypoints()
{
	PatrolWaypoints.Reset();

	TArray<AActor*> FoundActors;
	UGameplayStatics::GetAllActorsOfClass(GetWorld(), APSPatrolWaypoint::StaticClass(), FoundActors);

	for (AActor* Actor : FoundActors)
	{
		if (APSPatrolWaypoint* WP = Cast<APSPatrolWaypoint>(Actor))
		{
			PatrolWaypoints.Add(WP);
		}
	}

	PatrolWaypoints.Sort([](const APSPatrolWaypoint& A, const APSPatrolWaypoint& B)
	{
		return A.WaypointIndex < B.WaypointIndex;
	});

	// Start from the closest allowed waypoint to our spawn position.
	if (PatrolWaypoints.Num() > 0 && GetPawn())
	{
		const FVector MyLoc = GetPawn()->GetActorLocation();
		float BestAllowedDistSq = FLT_MAX;
		int32 BestAllowedIdx = INDEX_NONE;
		float BestAnyDistSq = FLT_MAX;
		int32 BestAnyIdx = 0;

		for (int32 i = 0; i < PatrolWaypoints.Num(); ++i)
		{
			const float DistSq = FVector::DistSquared(MyLoc, PatrolWaypoints[i]->GetActorLocation());
			if (DistSq < BestAnyDistSq)
			{
				BestAnyDistSq = DistSq;
				BestAnyIdx = i;
			}
			if (!IsWaypointRestrictedByAntiCamp(PatrolWaypoints[i]) && DistSq < BestAllowedDistSq)
			{
				BestAllowedDistSq = DistSq;
				BestAllowedIdx = i;
			}
		}

		CurrentWaypointIndex = (BestAllowedIdx != INDEX_NONE) ? BestAllowedIdx : BestAnyIdx;
	}
}

APSPatrolWaypoint* APSRaptorAIController::PickNextPatrolWaypoint()
{
	const int32 NumWaypoints = PatrolWaypoints.Num();
	if (NumWaypoints == 0)
	{
		return nullptr;
	}

	for (int32 Offset = 1; Offset <= NumWaypoints; ++Offset)
	{
		const int32 CandidateIdx = (CurrentWaypointIndex + Offset) % NumWaypoints;
		APSPatrolWaypoint* Candidate = PatrolWaypoints[CandidateIdx];
		if (Candidate && !IsWaypointRestrictedByAntiCamp(Candidate))
		{
			CurrentWaypointIndex = CandidateIdx;
			return Candidate;
		}
	}

	// Fallback if all waypoints are restricted: advance normally so raptor never stalls.
	CurrentWaypointIndex = (CurrentWaypointIndex + 1) % NumWaypoints;
	return PatrolWaypoints[CurrentWaypointIndex];
}

void APSRaptorAIController::AdvancePatrolWaypoint()
{
	if (PatrolWaypoints.Num() == 0)
	{
		CachePatrolWaypoints();
	}

	if (APSPatrolWaypoint* NextWP = PickNextPatrolWaypoint())
	{
		MoveToLocation(NextWP->GetActorLocation(), 70.f, true, true, false, true);
		return;
	}

	// Fallback if no waypoints exist in level: roam NavMesh so raptor is never idle in a corner.
	if (UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld()))
	{
		if (GetPawn())
		{
			FNavLocation RandomLoc;
			if (NavSys->GetRandomReachablePointInRadius(GetPawn()->GetActorLocation(), 1600.f, RandomLoc))
			{
				MoveToLocation(RandomLoc.Location, 70.f, true, true, false, true);
			}
		}
	}
}

void APSRaptorAIController::NotifyFlareFlinch(const FVector& FlareLocation)
{
	StopMovement();
	ChaseTelegraphTimer = 0.f;
	if (APSRaptorCharacter* Raptor = Cast<APSRaptorCharacter>(GetPawn()))
	{
		Raptor->SetChaseTelegraphing(false);
	}
	LastNoiseLocation = FlareLocation;
}

void APSRaptorAIController::TransitionToState(EPSRaptorState NewState)
{
	const EPSRaptorState OldState = CurrentState;
	CurrentState = NewState;
	StateElapsedTime = 0.f;

	if (NewState != EPSRaptorState::Chase)
	{
		ChaseTelegraphTimer = 0.f;
	}

	APSRaptorCharacter* Raptor = Cast<APSRaptorCharacter>(GetPawn());
	if (Raptor)
	{
		Raptor->OnAIStateChanged(OldState, NewState);
	}

	switch (NewState)
	{
	case EPSRaptorState::Patrol:
	{
		bSawPlayerEnterHide = false;
		KnownPlayerHidingSpot.Reset();
		ActiveBlockingDoor.Reset();
		if (PatrolWaypoints.Num() == 0)
		{
			CachePatrolWaypoints();
		}
		if (PatrolWaypoints.IsValidIndex(CurrentWaypointIndex) &&
		    PatrolWaypoints[CurrentWaypointIndex] &&
		    !IsWaypointRestrictedByAntiCamp(PatrolWaypoints[CurrentWaypointIndex]))
		{
			MoveToLocation(PatrolWaypoints[CurrentWaypointIndex]->GetActorLocation(), 70.f, true, true, false, true);
		}
		else
		{
			AdvancePatrolWaypoint();
		}
		break;
	}

	case EPSRaptorState::Investigate:
	{
		bReachedInvestigatePoint = false;
		bDidDoubleBack = false;
		InvestigateScanTimer = 0.f;
		InvestigateScanDuration = FMath::FRandRange(2.0f, 3.0f);
		InvestigateOriginLocation = LastNoiseLocation;
		MoveToLocation(LastNoiseLocation, 90.f, true, true, false, true);
		break;
	}

	case EPSRaptorState::SuspiciousLockOn:
	{
		StopMovement();
		LockOnTimer = 0.f;
		LockOnStepsTaken = 0;
		if (TrackedPlayer.IsValid())
		{
			LockOnPlayerAnchorPos = TrackedPlayer->GetActorLocation();
			LastKnownPlayerLocation = LockOnPlayerAnchorPos;
		}
		break;
	}

	case EPSRaptorState::StalkAmbush:
	{
		bReachedAmbushSpot = false;
		AmbushCampElapsed = 0.f;
		AmbushCampDuration = FMath::FRandRange(12.0f, 15.0f);

		const FVector MyLoc = GetPawn() ? GetPawn()->GetActorLocation() : FVector::ZeroVector;
		if (UPSEQSHelper::FindAmbushPoint(GetWorld(), MyLoc, LastNoiseLocation, TrackedPlayer.Get(), GetPawn(), AmbushLocation, 600.f, 1600.f))
		{
			MoveToLocation(AmbushLocation, 85.f, true, true, false, true);
		}
		else
		{
			// Fallback to Investigate if no ambush point found
			CurrentState = EPSRaptorState::Investigate;
			if (Raptor)
			{
				Raptor->SetMovementSpeedForState(EPSRaptorState::Investigate);
			}
			MoveToLocation(LastNoiseLocation, 90.f, true, true, false, true);
		}
		break;
	}

	case EPSRaptorState::Chase:
	{
		LostSightTimer = 0.f;
		DoorRamElapsed = 0.f;
		ActiveBlockingDoor.Reset();
		if (TrackedPlayer.IsValid())
		{
			LastKnownPlayerLocation = TrackedPlayer->GetActorLocation();
		}

		if (OldState != EPSRaptorState::Chase)
		{
			ChaseTelegraphTimer = ChaseTelegraphDuration;
			StopMovement();
			if (Raptor)
			{
				Raptor->SetChaseTelegraphing(true);
			}
		}
		else if (TrackedPlayer.IsValid())
		{
			MoveToActor(TrackedPlayer.Get(), 60.f, true, true, false);
		}
		else
		{
			MoveToLocation(LastKnownPlayerLocation, 80.f, true, true, false, true);
		}
		break;
	}

	case EPSRaptorState::Search:
	{
		SearchSweepPoints.Reset();
		CurrentSearchPointIdx = 0;
		SearchPointPauseTimer = 0.f;
		bCheckingHidingSpot = false;
		bSawPlayerEnterHide = false;

		// Include any nearby hiding spot in the search sweep
		if (APSHidingSpot* NearbyHide = FindNearbyHidingSpot(LastKnownPlayerLocation, SearchHidingSpotRadius))
		{
			SearchSweepPoints.Add(NearbyHide->GetSearchCheckLocation());
		}

		TArray<FVector> GeneratedPoints;
		UPSEQSHelper::FindSearchPoints(GetWorld(), LastKnownPlayerLocation, LastKnownPlayerVelocity, GeneratedPoints, 4, SearchHidingSpotRadius);
		for (const FVector& Pt : GeneratedPoints)
		{
			SearchSweepPoints.Add(Pt);
		}

		if (SearchSweepPoints.Num() > 0)
		{
			MoveToLocation(SearchSweepPoints[0], 95.f, true, true, false, true);
		}
		else
		{
			TransitionToState(EPSRaptorState::Patrol);
		}
		break;
	}
	}
}

void APSRaptorAIController::HandleTargetPerceptionUpdated(AActor* Actor, FAIStimulus Stimulus)
{
	if (!Actor || Actor == GetPawn())
	{
		return;
	}

	if (Stimulus.Type == UAISense::GetSenseID<UAISense_Sight>())
	{
		HandleSightStimulus(Actor, Stimulus);
	}
	else if (Stimulus.Type == UAISense::GetSenseID<UAISense_Hearing>())
	{
		HandleHearingStimulus(Actor, Stimulus);
	}
}

void APSRaptorAIController::HandleSightStimulus(AActor* Actor, const FAIStimulus& Stimulus)
{
	APSPlayerCharacter* Player = Cast<APSPlayerCharacter>(Actor);
	if (!Player)
	{
		return;
	}

	if (Player->IsGhostModeInvisible())
	{
		bCurrentlySeesPlayer = false;
		if (CurrentState == EPSRaptorState::Chase || CurrentState == EPSRaptorState::SuspiciousLockOn)
		{
			TransitionToState(EPSRaptorState::Patrol);
		}
		return;
	}

	TrackedPlayer = Player;

	if (!Stimulus.WasSuccessfullySensed())
	{
		bCurrentlySeesPlayer = false;
		return;
	}

	FPSPlayerStealthSnapshot Snapshot;
	QueryPlayerStealth(Player, Snapshot);

	float Dist = 0.f;
	if (!EvaluateSightDetection(Player, Snapshot, Dist))
	{
		return;
	}

	bCurrentlySeesPlayer = true;
	LastKnownPlayerLocation = Player->GetActorLocation();
	LastKnownPlayerVelocity = Player->GetVelocity();

	if (Snapshot.bIsHidden && !Snapshot.bEnteredHideUnseen)
	{
		bSawPlayerEnterHide = true;
		KnownPlayerHidingSpot = FindPlayerCurrentHidingSpot(Player);
	}

	if (CurrentState == EPSRaptorState::Chase)
	{
		return;
	}

	if (Snapshot.IlluminationScore < DarkIlluminationThreshold && Dist > LockOnMinDistance)
	{
		if (CurrentState != EPSRaptorState::SuspiciousLockOn)
		{
			TransitionToState(EPSRaptorState::SuspiciousLockOn);
		}
	}
	else
	{
		TransitionToState(EPSRaptorState::Chase);
	}
}

void APSRaptorAIController::HandleHearingStimulus(AActor* Actor, const FAIStimulus& Stimulus)
{
	if (!Stimulus.WasSuccessfullySensed())
	{
		return;
	}

	// Playtest Ghost Mode (F4): ignore all player-instigated noises while invisible.
	if (const APSPlayerCharacter* ActivePlayer = Cast<APSPlayerCharacter>(UGameplayStatics::GetPlayerPawn(GetWorld(), 0)))
	{
		if (ActivePlayer->IsGhostModeInvisible())
		{
			if (CurrentState == EPSRaptorState::Chase || CurrentState == EPSRaptorState::SuspiciousLockOn)
			{
				TransitionToState(EPSRaptorState::Patrol);
			}
			return;
		}
	}

	const FName Tag = Stimulus.Tag;
	const bool bIsKnownTag =
		Tag == PSNoiseTags::Footstep ||
		Tag == PSNoiseTags::FlareStrike ||
		Tag == PSNoiseTags::FlareActive ||
		Tag == PSNoiseTags::FlareBoxBreak ||
		Tag == PSNoiseTags::DoorDrag ||
		Tag == PSNoiseTags::DoorSlam ||
		Tag == PSNoiseTags::BreakerReset ||
		Tag == PSNoiseTags::ExtractionGrind ||
		Tag == NAME_None;

	if (!bIsKnownTag)
	{
		return;
	}

	LastNoiseLocation = Stimulus.StimulusLocation;
	LastNoiseTag = Tag;

	const float DistToNoise = GetPawn() ? FVector::Dist(GetPawn()->GetActorLocation(), LastNoiseLocation) : 0.f;
	const bool bNearbyDoorDrag = (Tag == PSNoiseTags::DoorDrag) && (DistToNoise <= NearbyDoorHearingRange);

	if (Tag == PSNoiseTags::FlareBoxBreak ||
	    Tag == PSNoiseTags::DoorSlam ||
	    Tag == PSNoiseTags::ExtractionGrind ||
	    Tag == PSNoiseTags::BreakerReset ||
	    bNearbyDoorDrag ||
	    Stimulus.Strength >= 0.85f)
	{
		bZone1GraceBroken = true;
	}

	if (APSPlayerCharacter* Player = Cast<APSPlayerCharacter>(Actor))
	{
		TrackedPlayer = Player;
	}

	// During Chase, don't break pursuit for noise unless we've lost sight of the player
	if (CurrentState == EPSRaptorState::Chase)
	{
		if (!bCurrentlySeesPlayer)
		{
			LastKnownPlayerLocation = Stimulus.StimulusLocation;
		}
		return;
	}

	// During SuspiciousLockOn, a loud sound or nearby door drag from the player breaks stealth immediately
	if (CurrentState == EPSRaptorState::SuspiciousLockOn)
	{
		const bool bCloseDoorDrag = (Tag == PSNoiseTags::DoorDrag) && (DistToNoise <= LockOnDoorEscalateRange);
		if (Tag == PSNoiseTags::FlareStrike ||
		    Tag == PSNoiseTags::DoorSlam ||
		    Tag == PSNoiseTags::FlareBoxBreak ||
		    bCloseDoorDrag ||
		    Stimulus.Strength >= 0.75f)
		{
			TransitionToState(EPSRaptorState::Chase);
		}
		return;
	}

	// Nearby door drag within 1200 cm ALWAYS interrupts Patrol/Search/StalkAmbush -> Investigate at door location
	if (bNearbyDoorDrag)
	{
		TransitionToState(EPSRaptorState::Investigate);
		return;
	}

	// High-priority wing-wide alerts go directly to Investigate
	const bool bHighPriority =
		Tag == PSNoiseTags::ExtractionGrind ||
		Tag == PSNoiseTags::BreakerReset ||
		Tag == PSNoiseTags::FlareBoxBreak ||
		Tag == PSNoiseTags::DoorSlam ||
		Tag == PSNoiseTags::FlareStrike ||
		Tag == PSNoiseTags::FlareActive;

	if (bHighPriority)
	{
		TransitionToState(EPSRaptorState::Investigate);
		return;
	}

	// Footsteps or distant DoorDrag: occasionally choose StalkAmbush when at mid/far range to cut off the player
	if ((Tag == PSNoiseTags::Footstep || Tag == PSNoiseTags::DoorDrag) && DistToNoise > 900.f && FMath::FRand() < 0.4f)
	{
		TransitionToState(EPSRaptorState::StalkAmbush);
	}
	else
	{
		TransitionToState(EPSRaptorState::Investigate);
	}
}

void APSRaptorAIController::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	APSRaptorCharacter* Raptor = Cast<APSRaptorCharacter>(GetPawn());
	if (!Raptor)
	{
		return;
	}

	// Halt AI when match ends (Captured or Extracted)
	if (const APSGameMode* GM = GetWorld()->GetAuthGameMode<APSGameMode>())
	{
		if (GM->GetMatchState() != EPSMatchState::Playing)
		{
			StopMovement();
			return;
		}
	}

	if (Raptor->IsFlinching())
	{
		StopMovement();
		return;
	}

	RunElapsedTime += DeltaTime;
	StateElapsedTime += DeltaTime;

	// Check close-range lit flares for flinch escape valve
	CheckNearbyFlares();
	if (Raptor->IsFlinching())
	{
		return;
	}

	// Continuous sight/stealth evaluation on the player
	if (!TrackedPlayer.IsValid())
	{
		TrackedPlayer = UGameplayStatics::GetPlayerPawn(GetWorld(), 0);
	}

	if (AActor* Player = TrackedPlayer.Get())
	{
		if (const APSPlayerCharacter* PlayerChar = Cast<APSPlayerCharacter>(Player))
		{
			if (PlayerChar->IsGhostModeInvisible())
			{
				bCurrentlySeesPlayer = false;
				if (CurrentState == EPSRaptorState::Chase || CurrentState == EPSRaptorState::SuspiciousLockOn)
				{
					TransitionToState(EPSRaptorState::Patrol);
				}
			}
		}

		FPSPlayerStealthSnapshot Snapshot;
		QueryPlayerStealth(Player, Snapshot);

		float Dist = 0.f;
		const bool bCanSeeNow = EvaluateSightDetection(Player, Snapshot, Dist);
		bCurrentlySeesPlayer = bCanSeeNow;

		if (bCanSeeNow)
		{
			LastKnownPlayerLocation = Player->GetActorLocation();
			LastKnownPlayerVelocity = Player->GetVelocity();

			if (Snapshot.bIsHidden && !Snapshot.bEnteredHideUnseen)
			{
				bSawPlayerEnterHide = true;
				KnownPlayerHidingSpot = FindPlayerCurrentHidingSpot(Player);
			}

			if (CurrentState != EPSRaptorState::Chase && CurrentState != EPSRaptorState::SuspiciousLockOn)
			{
				if (Snapshot.IlluminationScore < DarkIlluminationThreshold && Dist > LockOnMinDistance)
				{
					TransitionToState(EPSRaptorState::SuspiciousLockOn);
				}
				else
				{
					TransitionToState(EPSRaptorState::Chase);
				}
			}
		}
	}

	switch (CurrentState)
	{
	case EPSRaptorState::Patrol:
		TickPatrol(DeltaTime);
		break;
	case EPSRaptorState::Investigate:
		TickInvestigate(DeltaTime);
		break;
	case EPSRaptorState::SuspiciousLockOn:
		TickSuspiciousLockOn(DeltaTime);
		break;
	case EPSRaptorState::StalkAmbush:
		TickStalkAmbush(DeltaTime);
		break;
	case EPSRaptorState::Chase:
		TickChase(DeltaTime);
		break;
	case EPSRaptorState::Search:
		TickSearch(DeltaTime);
		break;
	}
}

void APSRaptorAIController::TickPatrol(float DeltaTime)
{
	APawn* MyPawn = GetPawn();
	if (!MyPawn)
	{
		return;
	}

	if (PatrolWaypoints.Num() == 0)
	{
		CachePatrolWaypoints();
	}

	const bool bIdle = GetMoveStatus() == EPathFollowingStatus::Idle;
	bool bNearCurrent = false;
	if (PatrolWaypoints.IsValidIndex(CurrentWaypointIndex) && PatrolWaypoints[CurrentWaypointIndex])
	{
		const float Dist2D = FVector::Dist2D(MyPawn->GetActorLocation(), PatrolWaypoints[CurrentWaypointIndex]->GetActorLocation());
		bNearCurrent = Dist2D < 130.f;
	}

	if (bIdle || bNearCurrent)
	{
		AdvancePatrolWaypoint();
	}
}

void APSRaptorAIController::TickInvestigate(float DeltaTime)
{
	APSRaptorCharacter* Raptor = Cast<APSRaptorCharacter>(GetPawn());
	if (!Raptor)
	{
		return;
	}

	if (!bReachedInvestigatePoint)
	{
		const float Dist2D = FVector::Dist2D(Raptor->GetActorLocation(), LastNoiseLocation);
		if (Dist2D < 160.f || GetMoveStatus() == EPathFollowingStatus::Idle || StateElapsedTime > 12.f)
		{
			bReachedInvestigatePoint = true;
			InvestigateScanTimer = 0.f;
			StopMovement();
		}
		return;
	}

	// Pause 2-3s and scan head left/right
	InvestigateScanTimer += DeltaTime;
	const float ScanYaw = FMath::Sin(InvestigateScanTimer * 2.8f) * 44.f;
	Raptor->SetTargetHeadScanYaw(ScanYaw);

	if (InvestigateScanTimer >= InvestigateScanDuration)
	{
		Raptor->SetTargetHeadScanYaw(0.f);

		// Briefly double-back to a flanking angle before returning to Patrol
		if (!bDidDoubleBack)
		{
			bDidDoubleBack = true;
			if (UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld()))
			{
				FNavLocation DoubleBackLoc;
				if (NavSys->GetRandomReachablePointInRadius(InvestigateOriginLocation, 450.f, DoubleBackLoc))
				{
					LastNoiseLocation = DoubleBackLoc.Location;
					bReachedInvestigatePoint = false;
					InvestigateScanTimer = 0.f;
					InvestigateScanDuration = 1.6f;
					MoveToLocation(LastNoiseLocation, 90.f, true, true, false, true);
					return;
				}
			}
		}

		TransitionToState(EPSRaptorState::Patrol);
	}
}

void APSRaptorAIController::TickSuspiciousLockOn(float DeltaTime)
{
	APSRaptorCharacter* Raptor = Cast<APSRaptorCharacter>(GetPawn());
	AActor* Player = TrackedPlayer.Get();
	if (!Raptor || !Player)
	{
		TransitionToState(EPSRaptorState::Search);
		return;
	}

	LockOnTimer += DeltaTime;
	FaceLocationSmooth(Player->GetActorLocation(), DeltaTime, 7.f);
	Raptor->SetTargetHeadTilt(28.f * FMath::Sin(FMath::Min(LockOnTimer * 1.6f, PI * 0.5f)));

	FPSPlayerStealthSnapshot Snapshot;
	QueryPlayerStealth(Player, Snapshot);

	const float Dist = FVector::Dist(Raptor->GetActorLocation(), Player->GetActorLocation());

	// Immediate escalation to Chase if player moves, turns too fast, enters bright light, or is <= 500 cm
	const bool bPlayerMoved =
		Snapshot.MoveSpeed >= StillnessMaxMoveSpeed ||
		FVector::Dist(Player->GetActorLocation(), LockOnPlayerAnchorPos) > 25.f ||
		Snapshot.RecentMouseDelta > StillnessMaxMouseDelta;

	if (Snapshot.IlluminationScore >= DarkIlluminationThreshold || Dist <= LockOnMinDistance || bPlayerMoved)
	{
		TransitionToState(EPSRaptorState::Chase);
		return;
	}

	// Take 2 slow stalking steps closer over the 4.5s lock-on window
	if ((LockOnStepsTaken == 0 && LockOnTimer >= 1.2f) || (LockOnStepsTaken == 1 && LockOnTimer >= 2.7f))
	{
		++LockOnStepsTaken;
		const FVector DirToPlayer = (Player->GetActorLocation() - Raptor->GetActorLocation()).GetSafeNormal2D();
		const FVector StepTarget = Raptor->GetActorLocation() + DirToPlayer * 115.f;
		MoveToLocation(StepTarget, 25.f, true, true, false, true);
	}

	// If player held still in darkness for the full 4.5s, raptor loses certainty
	if (LockOnTimer >= LockOnDuration)
	{
		Raptor->SetTargetHeadTilt(0.f);
		TransitionToState(EPSRaptorState::Search);
	}
}

void APSRaptorAIController::TickStalkAmbush(float DeltaTime)
{
	APSRaptorCharacter* Raptor = Cast<APSRaptorCharacter>(GetPawn());
	if (!Raptor)
	{
		return;
	}

	// Hard overall safety cap so StalkAmbush can never stall the game
	if (StateElapsedTime >= 22.f)
	{
		TransitionToState(EPSRaptorState::Search);
		return;
	}

	if (!bReachedAmbushSpot)
	{
		const float Dist2D = FVector::Dist2D(Raptor->GetActorLocation(), AmbushLocation);
		if (Dist2D < 140.f || GetMoveStatus() == EPathFollowingStatus::Idle || StateElapsedTime > 9.f)
		{
			bReachedAmbushSpot = true;
			AmbushCampElapsed = 0.f;
			StopMovement();
		}
		return;
	}

	AmbushCampElapsed += DeltaTime;
	FaceLocationSmooth(LastNoiseLocation, DeltaTime, 5.f);

	// Hard-capped camp duration (12-15s) before sweeping into Search
	if (AmbushCampElapsed >= AmbushCampDuration)
	{
		LastKnownPlayerLocation = LastNoiseLocation;
		TransitionToState(EPSRaptorState::Search);
	}
}

void APSRaptorAIController::TickChase(float DeltaTime)
{
	APSRaptorCharacter* Raptor = Cast<APSRaptorCharacter>(GetPawn());
	AActor* Player = TrackedPlayer.Get();
	if (!Raptor || !Player)
	{
		TransitionToState(EPSRaptorState::Search);
		return;
	}

	// 0.75s chase wind-up telegraph: hold ground, turn to face player, then burst into sprint
	if (ChaseTelegraphTimer > 0.f)
	{
		ChaseTelegraphTimer = FMath::Max(0.f, ChaseTelegraphTimer - DeltaTime);
		StopMovement();
		FaceLocationSmooth(Player->GetActorLocation(), DeltaTime, 10.f);
		LastKnownPlayerLocation = Player->GetActorLocation();
		LastKnownPlayerVelocity = Player->GetVelocity();

		if (ChaseTelegraphTimer <= 0.f)
		{
			Raptor->SetChaseTelegraphing(false);
			MoveToActor(Player, 50.f, true, true, false);
		}
		return;
	}

	// Escape Valve 1: Check for closed/slammed APSSlamDoor blocking pursuit
	if (CheckBlockingSlamDoor(DeltaTime))
	{
		return;
	}

	FPSPlayerStealthSnapshot Snapshot;
	QueryPlayerStealth(Player, Snapshot);

	// Escape Valve 3: Check hiding spot entry
	if (Snapshot.bIsHidden)
	{
		if (Snapshot.bEnteredHideUnseen && !bSawPlayerEnterHide && !bCurrentlySeesPlayer)
		{
			// Player broke LOS and hid unseen -> transition to Search
			TransitionToState(EPSRaptorState::Search);
			return;
		}
		// Seen entering -> rush straight to player's hiding spot and capture!
		MoveToLocation(Player->GetActorLocation(), 40.f, true, true, false, true);
		return;
	}

	if (bCurrentlySeesPlayer)
	{
		LostSightTimer = 0.f;
		LastKnownPlayerLocation = Player->GetActorLocation();
		LastKnownPlayerVelocity = Player->GetVelocity();
		MoveToActor(Player, 50.f, true, true, false);
	}
	else
	{
		LostSightTimer += DeltaTime;
		MoveToLocation(LastKnownPlayerLocation, 85.f, true, true, false, true);

		const float DistToLastKnown = FVector::Dist2D(Raptor->GetActorLocation(), LastKnownPlayerLocation);
		if (LostSightTimer > 3.5f && (DistToLastKnown < 160.f || GetMoveStatus() == EPathFollowingStatus::Idle))
		{
			TransitionToState(EPSRaptorState::Search);
		}
	}
}

void APSRaptorAIController::TickSearch(float DeltaTime)
{
	APSRaptorCharacter* Raptor = Cast<APSRaptorCharacter>(GetPawn());
	if (!Raptor)
	{
		return;
	}

	if (SearchSweepPoints.Num() == 0 || StateElapsedTime > 16.f)
	{
		Raptor->SetTargetHeadScanYaw(0.f);
		TransitionToState(EPSRaptorState::Patrol);
		return;
	}

	const FVector CurrentTarget = SearchSweepPoints[CurrentSearchPointIdx];
	const float Dist2D = FVector::Dist2D(Raptor->GetActorLocation(), CurrentTarget);

	if (Dist2D < 150.f || GetMoveStatus() == EPathFollowingStatus::Idle)
	{
		SearchPointPauseTimer += DeltaTime;
		Raptor->SetTargetHeadScanYaw(FMath::Sin(SearchPointPauseTimer * 3.2f) * 48.f);

		if (SearchPointPauseTimer >= 1.5f)
		{
			SearchPointPauseTimer = 0.f;
			Raptor->SetTargetHeadScanYaw(0.f);
			++CurrentSearchPointIdx;

			if (CurrentSearchPointIdx >= SearchSweepPoints.Num())
			{
				TransitionToState(EPSRaptorState::Patrol);
				return;
			}
			MoveToLocation(SearchSweepPoints[CurrentSearchPointIdx], 95.f, true, true, false, true);
		}
	}
}

bool APSRaptorAIController::QueryPlayerStealth(AActor* PlayerActor, FPSPlayerStealthSnapshot& OutSnapshot) const
{
	if (!PlayerActor)
	{
		return false;
	}

	if (const UPSVisibilityComponent* VisComp = PlayerActor->FindComponentByClass<UPSVisibilityComponent>())
	{
		OutSnapshot = VisComp->GetStealthSnapshot();
		return true;
	}

	OutSnapshot.IlluminationScore = 0.6f;
	OutSnapshot.MoveSpeed = PlayerActor->GetVelocity().Size2D();
	return false;
}

bool APSRaptorAIController::EvaluateSightDetection(AActor* PlayerActor, const FPSPlayerStealthSnapshot& Snapshot, float& OutDistance) const
{
	APSRaptorCharacter* Raptor = Cast<APSRaptorCharacter>(GetPawn());
	if (!Raptor || !PlayerActor)
	{
		return false;
	}

	if (const APSPlayerCharacter* PlayerChar = Cast<APSPlayerCharacter>(PlayerActor))
	{
		if (PlayerChar->IsGhostModeInvisible())
		{
			return false;
		}
	}

	// Hidden unseen players cannot be spotted from afar
	if (Snapshot.bIsHidden && Snapshot.bEnteredHideUnseen && !bSawPlayerEnterHide)
	{
		return false;
	}

	OutDistance = FVector::Dist(Raptor->GetActorLocation(), PlayerActor->GetActorLocation());

	// Modulate effective sight range by player's illumination score
	float EffectiveRange = SightMaxRange;
	if (Snapshot.IlluminationScore < 0.25f)
	{
		EffectiveRange = SightMaxRange * 0.45f; // ~1080 cm in deep shadow
	}
	else if (Snapshot.IlluminationScore < DarkIlluminationThreshold)
	{
		EffectiveRange = SightMaxRange * 0.70f; // ~1680 cm in dim shadow
	}

	if (OutDistance > EffectiveRange)
	{
		return false;
	}

	return Raptor->HasLineOfSightToActor(PlayerActor);
}

void APSRaptorAIController::CheckNearbyFlares()
{
	APSRaptorCharacter* Raptor = Cast<APSRaptorCharacter>(GetPawn());
	if (!Raptor || Raptor->IsFlinching())
	{
		return;
	}

	TArray<AActor*> Flares;
	UGameplayStatics::GetAllActorsOfClass(GetWorld(), APSFlareActor::StaticClass(), Flares);

	const FVector MyLoc = Raptor->GetActorLocation();
	for (AActor* Actor : Flares)
	{
		if (const APSFlareActor* Flare = Cast<APSFlareActor>(Actor))
		{
			if (Flare->IsLit() && FVector::Dist(MyLoc, Flare->GetActorLocation()) <= FlareFlinchRange)
			{
				Raptor->TriggerFlareFlinch(Flare->GetActorLocation());
				return;
			}
		}
	}
}

bool APSRaptorAIController::CheckBlockingSlamDoor(float DeltaTime)
{
	APSRaptorCharacter* Raptor = Cast<APSRaptorCharacter>(GetPawn());
	if (!Raptor)
	{
		return false;
	}

	TArray<AActor*> Doors;
	UGameplayStatics::GetAllActorsOfClass(GetWorld(), APSSlamDoor::StaticClass(), Doors);

	const FVector MyLoc = Raptor->GetActorLocation();
	const FVector MyForward = Raptor->GetActorForwardVector().GetSafeNormal2D();

	for (AActor* Actor : Doors)
	{
		APSSlamDoor* Door = Cast<APSSlamDoor>(Actor);
		if (!Door || !Door->IsBlockingRaptor())
		{
			continue;
		}

		const FVector ToDoor = Door->GetActorLocation() - MyLoc;
		const float Dist = ToDoor.Size2D();
		if (Dist <= 220.f && FVector::DotProduct(MyForward, ToDoor.GetSafeNormal2D()) > 0.2f)
		{
			const bool bNewDoorContact = (ActiveBlockingDoor.Get() != Door);
			ActiveBlockingDoor = Door;
			if (bNewDoorContact)
			{
				DoorRamElapsed = 0.85f;
			}
			StopMovement();
			FaceLocationSmooth(Door->GetActorLocation(), DeltaTime, 8.f);

			Door->NotifyRaptorRam(DeltaTime);
			DoorRamElapsed += DeltaTime;
			if (DoorRamElapsed >= 1.1f)
			{
				DoorRamElapsed = 0.f;
				Raptor->PlayDoorRamFeedback();
			}
			return true;
		}
	}

	ActiveBlockingDoor.Reset();
	DoorRamElapsed = 0.f;
	return false;
}

APSHidingSpot* APSRaptorAIController::FindNearbyHidingSpot(const FVector& Center, float Radius) const
{
	TArray<AActor*> Spots;
	UGameplayStatics::GetAllActorsOfClass(GetWorld(), APSHidingSpot::StaticClass(), Spots);

	APSHidingSpot* Closest = nullptr;
	float BestDistSq = FMath::Square(Radius);
	for (AActor* Actor : Spots)
	{
		if (APSHidingSpot* Spot = Cast<APSHidingSpot>(Actor))
		{
			const float DistSq = FVector::DistSquared(Center, Spot->GetActorLocation());
			if (DistSq < BestDistSq)
			{
				BestDistSq = DistSq;
				Closest = Spot;
			}
		}
	}
	return Closest;
}

APSHidingSpot* APSRaptorAIController::FindPlayerCurrentHidingSpot(const AActor* PlayerActor) const
{
	if (!PlayerActor)
	{
		return nullptr;
	}

	TArray<AActor*> Spots;
	UGameplayStatics::GetAllActorsOfClass(GetWorld(), APSHidingSpot::StaticClass(), Spots);

	for (AActor* Actor : Spots)
	{
		if (APSHidingSpot* Spot = Cast<APSHidingSpot>(Actor))
		{
			if (Spot->IsPlayerConcealed())
			{
				return Spot;
			}
		}
	}
	return nullptr;
}

void APSRaptorAIController::FaceLocationSmooth(const FVector& TargetLocation, float DeltaTime, float InterpSpeed)
{
	APawn* MyPawn = GetPawn();
	if (!MyPawn)
	{
		return;
	}

	const FVector Dir = (TargetLocation - MyPawn->GetActorLocation()).GetSafeNormal2D();
	if (Dir.IsNearlyZero())
	{
		return;
	}

	const FRotator CurrentRot = MyPawn->GetActorRotation();
	const FRotator TargetRot = Dir.Rotation();
	const FRotator NewRot = FMath::RInterpTo(CurrentRot, FRotator(0.f, TargetRot.Yaw, 0.f), DeltaTime, InterpSpeed);
	MyPawn->SetActorRotation(NewRot);
}
