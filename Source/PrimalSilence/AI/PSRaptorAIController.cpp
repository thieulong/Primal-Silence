#include "AI/PSRaptorAIController.h"

#include "AI/PSEQSHelper.h"
#include "AI/PSPatrolWaypoint.h"
#include "AI/PSRaptorCharacter.h"
#include "Components/CapsuleComponent.h"
#include "Core/PSGameMode.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerStart.h"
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
	SightConfig->PeripheralVisionAngleDegrees = SightHalfAngleDeg;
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
	ChaseRepathTimer = 0.f;
	bChaseMoveFailed = false;
	bHasAppliedRandomSafeSpawn = false;
	bIsPatrolPausing = false;
	PatrolPauseTimer = 0.f;
	PatrolIdleRetryTimer = 0.f;
	PatrolStuckTimer = 0.f;
	bPatrolCrouchStalking = false;
	CurrentWaypointIndex = INDEX_NONE;
	RecentWaypointIndices.Reset();

	CachePatrolWaypoints();
	RelocateToRandomSafeSpawn();
	TransitionToState(EPSRaptorState::Patrol);
}

bool APSRaptorAIController::IsZone1AntiCampActive() const
{
	return !bZone1GraceBroken && RunElapsedTime < Zone1GraceDuration;
}

bool APSRaptorAIController::IsWaypointInZone1OrAirlock(const APSPatrolWaypoint* Waypoint) const
{
	if (!Waypoint)
	{
		return true;
	}

	static const FName Zone1Name(TEXT("Zone1"));
	static const FName AirlockName(TEXT("Airlock"));
	return Waypoint->ZoneName == Zone1Name ||
	       Waypoint->ZoneName == AirlockName ||
	       Waypoint->GetActorLocation().X < Zone1MaxX;
}

bool APSRaptorAIController::IsWaypointRestrictedByAntiCamp(const APSPatrolWaypoint* Waypoint) const
{
	if (!Waypoint || !IsZone1AntiCampActive())
	{
		return false;
	}

	return IsWaypointInZone1OrAirlock(Waypoint);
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
}

void APSRaptorAIController::RelocateToRandomSafeSpawn()
{
	APawn* MyPawn = GetPawn();
	if (bHasAppliedRandomSafeSpawn || !MyPawn || PatrolWaypoints.Num() == 0)
	{
		return;
	}

	// Locate player spawn reference (APlayerStart preferred, fallback to PlayerPawn, then Zone 1 default).
	FVector PlayerSpawnLoc(420.f, 3700.f, 100.f);
	if (const AActor* PlayerStart = UGameplayStatics::GetActorOfClass(GetWorld(), APlayerStart::StaticClass()))
	{
		PlayerSpawnLoc = PlayerStart->GetActorLocation();
	}
	else if (const APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(GetWorld(), 0))
	{
		PlayerSpawnLoc = PlayerPawn->GetActorLocation();
	}

	TArray<int32> SafeCandidates;
	TArray<int32> FallbackNonZone1Candidates;

	for (int32 i = 0; i < PatrolWaypoints.Num(); ++i)
	{
		const APSPatrolWaypoint* WP = PatrolWaypoints[i];
		if (!WP || IsWaypointInZone1OrAirlock(WP))
		{
			continue;
		}

		FallbackNonZone1Candidates.Add(i);

		const float DistFromPlayerStart = FVector::Dist2D(WP->GetActorLocation(), PlayerSpawnLoc);
		if (DistFromPlayerStart >= SafeSpawnMinDistFromPlayer)
		{
			SafeCandidates.Add(i);
		}
	}

	const TArray<int32>& Pool = (SafeCandidates.Num() > 0) ? SafeCandidates : FallbackNonZone1Candidates;
	if (Pool.Num() == 0)
	{
		return;
	}

	const int32 ChosenIdx = Pool[FMath::RandRange(0, Pool.Num() - 1)];
	const APSPatrolWaypoint* ChosenWP = PatrolWaypoints[ChosenIdx];
	if (!ChosenWP)
	{
		return;
	}

	FVector TargetLoc = ChosenWP->GetActorLocation();

	// Resolve exact floor Z via downward line trace so the Indoraptor stands cleanly on ground + capsule half-height.
	float GroundZ = 0.f;
	if (UWorld* World = GetWorld())
	{
		FHitResult GroundHit;
		FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(RaptorSafeSpawnGroundTrace), false, MyPawn);
		const FVector TraceStart(TargetLoc.X, TargetLoc.Y, TargetLoc.Z + 200.f);
		const FVector TraceEnd(TargetLoc.X, TargetLoc.Y, TargetLoc.Z - 300.f);
		if (World->LineTraceSingleByChannel(GroundHit, TraceStart, TraceEnd, ECC_WorldStatic, QueryParams))
		{
			GroundZ = GroundHit.ImpactPoint.Z;
		}
	}

	float CapsuleHalfHeight = 88.f;
	if (const ACharacter* RaptorChar = Cast<ACharacter>(MyPawn))
	{
		if (const UCapsuleComponent* Capsule = RaptorChar->GetCapsuleComponent())
		{
			CapsuleHalfHeight = Capsule->GetScaledCapsuleHalfHeight();
		}
	}

	TargetLoc.Z = GroundZ + CapsuleHalfHeight + 2.f;

	MyPawn->SetActorLocation(TargetLoc, false, nullptr, ETeleportType::TeleportPhysics);
	MyPawn->SetActorRotation(FRotator(0.f, FMath::FRandRange(0.f, 360.f), 0.f));

	CurrentWaypointIndex = ChosenIdx;
	RecordVisitedWaypoint(ChosenIdx);
	bHasAppliedRandomSafeSpawn = true;

	const float Dist2D = FVector::Dist2D(TargetLoc, PlayerSpawnLoc);
	UE_LOG(LogTemp, Log, TEXT("[RaptorAI] Random safe spawn at Waypoint %d (%s) at (%.0f, %.0f, %.0f) — %.0f cm from PlayerStart."),
		ChosenWP->WaypointIndex, *ChosenWP->ZoneName.ToString(), TargetLoc.X, TargetLoc.Y, TargetLoc.Z, Dist2D);
}

void APSRaptorAIController::RecordVisitedWaypoint(int32 WaypointIdx)
{
	if (WaypointIdx == INDEX_NONE)
	{
		return;
	}

	if (RecentWaypointIndices.Num() > 0 && RecentWaypointIndices.Last() == WaypointIdx)
	{
		return;
	}

	RecentWaypointIndices.Add(WaypointIdx);
	constexpr int32 MaxRecentHistory = 3;
	while (RecentWaypointIndices.Num() > MaxRecentHistory)
	{
		RecentWaypointIndices.RemoveAt(0);
	}
}

APSPatrolWaypoint* APSRaptorAIController::PickNextPatrolWaypoint()
{
	const int32 NumWaypoints = PatrolWaypoints.Num();
	if (NumWaypoints == 0)
	{
		return nullptr;
	}

	const FVector RefLoc = GetPawn()
		? GetPawn()->GetActorLocation()
		: (PatrolWaypoints.IsValidIndex(CurrentWaypointIndex) && PatrolWaypoints[CurrentWaypointIndex]
			? PatrolWaypoints[CurrentWaypointIndex]->GetActorLocation()
			: FVector::ZeroVector);

	const FName CurrentZone = (PatrolWaypoints.IsValidIndex(CurrentWaypointIndex) && PatrolWaypoints[CurrentWaypointIndex])
		? PatrolWaypoints[CurrentWaypointIndex]->ZoneName
		: NAME_None;

	TArray<int32> PreferredIndices;
	TArray<float> PreferredWeights;
	TArray<int32> FallbackIndices;

	for (int32 i = 0; i < NumWaypoints; ++i)
	{
		const APSPatrolWaypoint* Candidate = PatrolWaypoints[i];
		if (!Candidate || IsWaypointInZone1OrAirlock(Candidate) || IsWaypointRestrictedByAntiCamp(Candidate))
		{
			continue;
		}

		if (i != CurrentWaypointIndex)
		{
			FallbackIndices.Add(i);
		}

		if (i == CurrentWaypointIndex || RecentWaypointIndices.Contains(i))
		{
			continue;
		}

		const float Dist2D = FVector::Dist2D(RefLoc, Candidate->GetActorLocation());
		// Prefer mid-range transitions (~1200–3600 cm, peaking near 2200 cm) so the Indoraptor prowls actively across rooms.
		constexpr float IdealTransitionDist = 2200.f;
		float Weight = (Dist2D < 400.f)
			? 0.15f
			: FMath::Clamp(1.5f - (FMath::Abs(Dist2D - IdealTransitionDist) / 2600.f), 0.25f, 1.5f);

		// Encourage crossing between zones/wings rather than lingering in one corridor.
		if (CurrentZone != NAME_None && Candidate->ZoneName != CurrentZone)
		{
			Weight *= 1.25f;
		}

		PreferredIndices.Add(i);
		PreferredWeights.Add(Weight);
	}

	int32 ChosenIdx = INDEX_NONE;
	if (PreferredIndices.Num() > 0)
	{
		float TotalWeight = 0.f;
		for (float W : PreferredWeights)
		{
			TotalWeight += W;
		}

		float Roll = FMath::FRandRange(0.f, TotalWeight);
		ChosenIdx = PreferredIndices.Last();
		for (int32 i = 0; i < PreferredIndices.Num(); ++i)
		{
			Roll -= PreferredWeights[i];
			if (Roll <= 0.f)
			{
				ChosenIdx = PreferredIndices[i];
				break;
			}
		}
	}
	else if (FallbackIndices.Num() > 0)
	{
		ChosenIdx = FallbackIndices[FMath::RandRange(0, FallbackIndices.Num() - 1)];
	}
	else
	{
		ChosenIdx = FMath::RandRange(0, NumWaypoints - 1);
	}

	CurrentWaypointIndex = ChosenIdx;
	RecordVisitedWaypoint(ChosenIdx);
	return PatrolWaypoints[CurrentWaypointIndex];
}

void APSRaptorAIController::ApplyOrganicPatrolSpeed(bool bForceTrotBurst)
{
	if (CurrentState != EPSRaptorState::Patrol)
	{
		return;
	}

	APSRaptorCharacter* Raptor = Cast<APSRaptorCharacter>(GetPawn());
	UCharacterMovementComponent* MoveComp = Raptor ? Raptor->GetCharacterMovement() : nullptr;
	if (!MoveComp)
	{
		return;
	}

	if (bPatrolCrouchStalking)
	{
		PatrolCurrentSpeed = FMath::FRandRange(PatrolMinSpeed, 305.f);
		PatrolTrotBurstRemaining = 0.f;
		MoveComp->MaxWalkSpeed = FMath::Clamp(PatrolCurrentSpeed, PatrolMinSpeed, PatrolMaxSpeed);
		return;
	}

	const bool bDoTrotBurst = bForceTrotBurst || (FMath::FRand() < 0.25f);
	if (bDoTrotBurst)
	{
		PatrolCurrentSpeed = FMath::FRandRange(370.f, PatrolMaxSpeed);
		PatrolTrotBurstRemaining = FMath::FRandRange(2.2f, 4.5f);
	}
	else
	{
		PatrolCurrentSpeed = FMath::FRandRange(PatrolMinSpeed, 355.f);
		PatrolTrotBurstRemaining = 0.f;
	}

	MoveComp->MaxWalkSpeed = FMath::Clamp(PatrolCurrentSpeed, PatrolMinSpeed, PatrolMaxSpeed);
}

void APSRaptorAIController::StartPatrolLookAroundPause()
{
	StopMovement();
	bIsPatrolPausing = true;
	bPatrolCrouchStalking = false;
	PatrolPauseTimer = 0.f;
	PatrolPauseDuration = FMath::FRandRange(1.5f, 3.5f);
	PatrolHeadScanFreq = FMath::FRandRange(1.6f, 2.7f);
	PatrolHeadScanAmp = FMath::FRandRange(28.f, 46.f);
	PatrolHeadScanDir = FMath::RandBool() ? 1.f : -1.f;
	PatrolHeadTiltDeg = (FMath::FRand() < 0.55f) ? FMath::FRandRange(-20.f, 20.f) : 0.f;
	PatrolIdleRetryTimer = 0.f;
	PatrolStuckTimer = 0.f;

	if (APSRaptorCharacter* Raptor = Cast<APSRaptorCharacter>(GetPawn()))
	{
		Raptor->SetCrouchStalking(false);
	}
}

void APSRaptorAIController::AdvancePatrolWaypoint()
{
	if (PatrolWaypoints.Num() == 0)
	{
		CachePatrolWaypoints();
	}

	if (!bHasAppliedRandomSafeSpawn && PatrolWaypoints.Num() > 0)
	{
		RelocateToRandomSafeSpawn();
	}

	bPatrolCrouchStalking = (FMath::FRand() < PatrolCrouchStalkChance);
	if (APSRaptorCharacter* Raptor = Cast<APSRaptorCharacter>(GetPawn()))
	{
		Raptor->SetCrouchStalking(bPatrolCrouchStalking);
	}

	ApplyOrganicPatrolSpeed(false);
	PatrolIdleRetryTimer = 0.f;
	PatrolStuckTimer = 0.f;

	if (APSPatrolWaypoint* NextWP = PickNextPatrolWaypoint())
	{
		const EPathFollowingRequestResult::Type MoveResult = MoveToLocationSafe(NextWP->GetActorLocation(), 65.f);
		if (MoveResult != EPathFollowingRequestResult::Failed)
		{
			return;
		}
	}

	// Fallback if no waypoints exist or chosen waypoint is temporarily unreachable: roam NavMesh so raptor never idles.
	if (UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld()))
	{
		if (GetPawn())
		{
			FNavLocation RandomLoc;
			if (NavSys->GetRandomReachablePointInRadius(GetPawn()->GetActorLocation(), 1600.f, RandomLoc))
			{
				MoveToLocationSafe(RandomLoc.Location, 65.f);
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
		Raptor->SetCrouchStalking(false);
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

	if (NewState != EPSRaptorState::Patrol)
	{
		bIsPatrolPausing = false;
		bPatrolCrouchStalking = false;
		PatrolPauseTimer = 0.f;
		PatrolIdleRetryTimer = 0.f;
		PatrolStuckTimer = 0.f;
	}

	APSRaptorCharacter* Raptor = Cast<APSRaptorCharacter>(GetPawn());
	if (Raptor)
	{
		if (OldState == EPSRaptorState::Patrol && NewState != EPSRaptorState::Patrol)
		{
			Raptor->SetTargetHeadScanYaw(0.f);
			Raptor->SetTargetHeadTilt(0.f);
		}
		if (NewState != EPSRaptorState::Patrol && NewState != EPSRaptorState::Investigate)
		{
			Raptor->SetCrouchStalking(false);
		}
		Raptor->OnAIStateChanged(OldState, NewState);
	}

	switch (NewState)
	{
	case EPSRaptorState::Patrol:
	{
		bSawPlayerEnterHide = false;
		KnownPlayerHidingSpot.Reset();
		ActiveBlockingDoor.Reset();
		bIsPatrolPausing = false;
		PatrolPauseTimer = 0.f;
		PatrolIdleRetryTimer = 0.f;
		PatrolTrotBurstRemaining = 0.f;
		PatrolNextBurstCheckTimer = FMath::FRandRange(4.0f, 7.5f);
		if (Raptor)
		{
			Raptor->SetTargetHeadScanYaw(0.f);
			Raptor->SetTargetHeadTilt(0.f);
		}
		if (PatrolWaypoints.Num() == 0)
		{
			CachePatrolWaypoints();
		}
		if (!bHasAppliedRandomSafeSpawn && PatrolWaypoints.Num() > 0)
		{
			RelocateToRandomSafeSpawn();
		}
		AdvancePatrolWaypoint();
		break;
	}

	case EPSRaptorState::Investigate:
	{
		bReachedInvestigatePoint = false;
		bDidDoubleBack = false;
		InvestigateScanTimer = 0.f;
		InvestigateScanDuration = FMath::FRandRange(2.0f, 3.0f);
		InvestigateOriginLocation = LastNoiseLocation;
		if (Raptor)
		{
			Raptor->SetCrouchStalking(true);
		}
		MoveToLocationSafe(LastNoiseLocation, 65.f);
		break;
	}

	case EPSRaptorState::SuspiciousLockOn:
	{
		StopMovement();
		LockOnTimer = 0.f;
		LockOnStepsTaken = 0;
		if (Raptor)
		{
			Raptor->SetCrouchStalking(false);
		}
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
			MoveToLocationSafe(AmbushLocation, 65.f);
		}
		else
		{
			// Fallback to Investigate if no ambush point found
			CurrentState = EPSRaptorState::Investigate;
			if (Raptor)
			{
				Raptor->SetMovementSpeedForState(EPSRaptorState::Investigate);
				Raptor->SetCrouchStalking(true);
			}
			MoveToLocationSafe(LastNoiseLocation, 65.f);
		}
		break;
	}

	case EPSRaptorState::Chase:
	{
		LostSightTimer = 0.f;
		DoorRamElapsed = 0.f;
		ChaseRepathTimer = 0.f;
		bChaseMoveFailed = false;
		ActiveBlockingDoor.Reset();
		if (Raptor)
		{
			Raptor->SetCrouchStalking(false);
		}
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
			if (Raptor)
			{
				Raptor->SetChaseTelegraphing(false);
				Raptor->SetMovementSpeedForState(EPSRaptorState::Chase);
			}
			const EPathFollowingRequestResult::Type MoveResult = MoveToActorSafe(TrackedPlayer.Get(), 65.f);
			bChaseMoveFailed = (MoveResult == EPathFollowingRequestResult::Failed);
			ChaseRepathTimer = ChaseRepathInterval;
		}
		else
		{
			if (Raptor)
			{
				Raptor->SetChaseTelegraphing(false);
				Raptor->SetMovementSpeedForState(EPSRaptorState::Chase);
			}
			const EPathFollowingRequestResult::Type MoveResult = MoveToLocationSafe(LastKnownPlayerLocation, 65.f);
			bChaseMoveFailed = (MoveResult == EPathFollowingRequestResult::Failed);
			ChaseRepathTimer = ChaseRepathInterval;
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
			MoveToLocationSafe(SearchSweepPoints[0], 65.f);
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

	if (ShouldEnterSuspiciousLockOn(Snapshot, Dist))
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
				if (ShouldEnterSuspiciousLockOn(Snapshot, Dist))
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
	APSRaptorCharacter* Raptor = Cast<APSRaptorCharacter>(GetPawn());
	if (!Raptor)
	{
		return;
	}

	if (PatrolWaypoints.Num() == 0)
	{
		CachePatrolWaypoints();
	}

	if (!bHasAppliedRandomSafeSpawn && PatrolWaypoints.Num() > 0)
	{
		RelocateToRandomSafeSpawn();
		AdvancePatrolWaypoint();
		return;
	}

	// Organic pause-and-look-around stop at ~40% of waypoints
	if (bIsPatrolPausing)
	{
		PatrolPauseTimer += DeltaTime;
		const float ScanYaw = FMath::Sin(PatrolPauseTimer * PatrolHeadScanFreq) * PatrolHeadScanAmp * PatrolHeadScanDir;
		const float TiltEnv = FMath::Sin(FMath::Clamp(PatrolPauseTimer / FMath::Max(PatrolPauseDuration, 0.1f), 0.f, 1.f) * PI);
		Raptor->SetTargetHeadScanYaw(ScanYaw);
		Raptor->SetTargetHeadTilt(PatrolHeadTiltDeg * TiltEnv);

		if (PatrolPauseTimer >= PatrolPauseDuration)
		{
			bIsPatrolPausing = false;
			PatrolPauseTimer = 0.f;
			Raptor->SetTargetHeadScanYaw(0.f);
			Raptor->SetTargetHeadTilt(0.f);
			AdvancePatrolWaypoint();
		}
		return;
	}

	// Check if we reached our current patrol waypoint
	if (PatrolWaypoints.IsValidIndex(CurrentWaypointIndex) && PatrolWaypoints[CurrentWaypointIndex])
	{
		const float Dist2D = FVector::Dist2D(Raptor->GetActorLocation(), PatrolWaypoints[CurrentWaypointIndex]->GetActorLocation());
		if (Dist2D < 130.f)
		{
			RecordVisitedWaypoint(CurrentWaypointIndex);
			if (FMath::FRand() < PatrolPauseChance)
			{
				StartPatrolLookAroundPause();
			}
			else
			{
				AdvancePatrolWaypoint();
			}
			return;
		}
	}

	// NavMesh-ready 0.25s retry check whenever Idle (never freeze at spawn if frame-0 MoveToLocation failed)
	if (GetMoveStatus() == EPathFollowingStatus::Idle)
	{
		PatrolStuckTimer = 0.f;
		PatrolIdleRetryTimer += DeltaTime;
		if (PatrolIdleRetryTimer >= PatrolMoveRetryInterval)
		{
			PatrolIdleRetryTimer = 0.f;

			bool bIssuedMove = false;
			if (PatrolWaypoints.IsValidIndex(CurrentWaypointIndex) &&
			    PatrolWaypoints[CurrentWaypointIndex] &&
			    !IsWaypointInZone1OrAirlock(PatrolWaypoints[CurrentWaypointIndex]) &&
			    !IsWaypointRestrictedByAntiCamp(PatrolWaypoints[CurrentWaypointIndex]))
			{
				const float DistToTarget = FVector::Dist2D(Raptor->GetActorLocation(), PatrolWaypoints[CurrentWaypointIndex]->GetActorLocation());
				if (DistToTarget >= 150.f)
				{
					const EPathFollowingRequestResult::Type MoveResult = MoveToLocationSafe(
						PatrolWaypoints[CurrentWaypointIndex]->GetActorLocation(), 65.f);
					bIssuedMove = (MoveResult != EPathFollowingRequestResult::Failed);
				}
			}

			if (!bIssuedMove)
			{
				AdvancePatrolWaypoint();
			}
		}
		return;
	}

	PatrolIdleRetryTimer = 0.f;

	// Stuck-movement watchdog: if intending to move but horizontal speed < 15 cm/s for 1.5s, pick a fresh waypoint immediately.
	if (Raptor->GetVelocity().Size2D() < PatrolStuckSpeedThreshold)
	{
		PatrolStuckTimer += DeltaTime;
		if (PatrolStuckTimer >= PatrolStuckTimeout)
		{
			PatrolStuckTimer = 0.f;
			AdvancePatrolWaypoint();
			return;
		}
	}
	else
	{
		PatrolStuckTimer = 0.f;
	}

	// Organic mid-patrol speed modulation: ease out of inquisitive trot bursts or occasionally start one between rooms
	if (!bPatrolCrouchStalking)
	{
		if (PatrolTrotBurstRemaining > 0.f)
		{
			PatrolTrotBurstRemaining -= DeltaTime;
			if (PatrolTrotBurstRemaining <= 0.f)
			{
				PatrolTrotBurstRemaining = 0.f;
				PatrolCurrentSpeed = FMath::FRandRange(PatrolMinSpeed, 340.f);
				if (UCharacterMovementComponent* MoveComp = Raptor->GetCharacterMovement())
				{
					MoveComp->MaxWalkSpeed = FMath::Clamp(PatrolCurrentSpeed, PatrolMinSpeed, PatrolMaxSpeed);
				}
			}
		}
		else
		{
			PatrolNextBurstCheckTimer -= DeltaTime;
			if (PatrolNextBurstCheckTimer <= 0.f)
			{
				PatrolNextBurstCheckTimer = FMath::FRandRange(4.5f, 8.5f);
				if (FMath::FRand() < 0.35f)
				{
					ApplyOrganicPatrolSpeed(true);
				}
			}
		}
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
			Raptor->SetCrouchStalking(false);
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
					Raptor->SetCrouchStalking(true);
					MoveToLocationSafe(LastNoiseLocation, 65.f);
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

	// Immediate escalation to Chase if player stands up, moves, turns too fast, leaves deep shadow, or is <= 800 cm
	const bool bPlayerMoved =
		Snapshot.MoveSpeed >= StillnessMaxMoveSpeed ||
		FVector::Dist(Player->GetActorLocation(), LockOnPlayerAnchorPos) > 25.f ||
		Snapshot.RecentMouseDelta > StillnessMaxMouseDelta;

	if (!Snapshot.bIsCrouched ||
	    Snapshot.IlluminationScore >= DeepShadowIlluminationThreshold ||
	    Dist <= LockOnMinDistance ||
	    bPlayerMoved)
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
		MoveToLocationSafe(StepTarget, 25.f);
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

	// 0.45s chase wind-up telegraph: hold ground, turn to face player, then immediately burst into sprint
	if (ChaseTelegraphTimer > 0.f)
	{
		ChaseTelegraphTimer = FMath::Max(0.f, ChaseTelegraphTimer - DeltaTime);
		FaceLocationSmooth(Player->GetActorLocation(), DeltaTime, 10.f);
		LastKnownPlayerLocation = Player->GetActorLocation();
		LastKnownPlayerVelocity = Player->GetVelocity();

		if (ChaseTelegraphTimer > 0.f)
		{
			StopMovement();
			return;
		}

		// Telegraph finished: immediately restore ChaseSpeed, clear telegraphing, and issue MoveToActor without waiting a tick!
		Raptor->SetChaseTelegraphing(false);
		Raptor->SetCrouchStalking(false);
		Raptor->SetMovementSpeedForState(EPSRaptorState::Chase);
		if (UCharacterMovementComponent* MoveComp = Raptor->GetCharacterMovement())
		{
			MoveComp->MaxWalkSpeed = Raptor->ChaseSpeed;
		}
		ChaseRepathTimer = 0.f;
		const EPathFollowingRequestResult::Type TelegraphMoveResult = MoveToActorSafe(Player, 65.f);
		bChaseMoveFailed = (TelegraphMoveResult == EPathFollowingRequestResult::Failed);
		ChaseRepathTimer = ChaseRepathInterval;
	}

	// Ensure ChaseSpeed is always active after telegraph (never left at 0)
	if (UCharacterMovementComponent* MoveComp = Raptor->GetCharacterMovement())
	{
		if (MoveComp->MaxWalkSpeed < Raptor->ChaseSpeed * 0.95f)
		{
			MoveComp->MaxWalkSpeed = Raptor->ChaseSpeed;
		}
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
		const FVector HideLoc = Player->GetActorLocation();
		ChaseRepathTimer -= DeltaTime;
		if (ChaseRepathTimer <= 0.f || GetMoveStatus() == EPathFollowingStatus::Idle)
		{
			const EPathFollowingRequestResult::Type MoveResult = MoveToLocationSafe(HideLoc, 40.f);
			bChaseMoveFailed = (MoveResult == EPathFollowingRequestResult::Failed);
			ChaseRepathTimer = ChaseRepathInterval;
		}
		if (bChaseMoveFailed || GetMoveStatus() == EPathFollowingStatus::Idle)
		{
			const FVector Dir2D = (HideLoc - Raptor->GetActorLocation()).GetSafeNormal2D();
			if (!Dir2D.IsNearlyZero())
			{
				Raptor->AddMovementInput(Dir2D, 1.0f);
				FaceLocationSmooth(HideLoc, DeltaTime, 10.f);
			}
		}
		return;
	}

	ChaseRepathTimer -= DeltaTime;

	if (bCurrentlySeesPlayer)
	{
		LostSightTimer = 0.f;
		LastKnownPlayerLocation = Player->GetActorLocation();
		LastKnownPlayerVelocity = Player->GetVelocity();

		if (ChaseRepathTimer <= 0.f || GetMoveStatus() == EPathFollowingStatus::Idle)
		{
			const EPathFollowingRequestResult::Type MoveResult = MoveToActorSafe(Player, 65.f);
			bChaseMoveFailed = (MoveResult == EPathFollowingRequestResult::Failed);
			ChaseRepathTimer = ChaseRepathInterval;
		}

		// Direct Steering Fallback: never roar and stand still if NavMesh path fails or drops to Idle
		if (bChaseMoveFailed || GetMoveStatus() == EPathFollowingStatus::Idle)
		{
			const FVector Dir2D = (LastKnownPlayerLocation - Raptor->GetActorLocation()).GetSafeNormal2D();
			if (!Dir2D.IsNearlyZero())
			{
				Raptor->AddMovementInput(Dir2D, 1.0f);
				FaceLocationSmooth(LastKnownPlayerLocation, DeltaTime, 10.f);
			}
		}
	}
	else
	{
		LostSightTimer += DeltaTime;

		if (ChaseRepathTimer <= 0.f || GetMoveStatus() == EPathFollowingStatus::Idle)
		{
			const EPathFollowingRequestResult::Type MoveResult = MoveToLocationSafe(LastKnownPlayerLocation, 65.f);
			bChaseMoveFailed = (MoveResult == EPathFollowingRequestResult::Failed);
			ChaseRepathTimer = ChaseRepathInterval;
		}

		const float DistToLastKnown = FVector::Dist2D(Raptor->GetActorLocation(), LastKnownPlayerLocation);
		if (LostSightTimer > 3.5f && (DistToLastKnown < 160.f || GetMoveStatus() == EPathFollowingStatus::Idle))
		{
			TransitionToState(EPSRaptorState::Search);
			return;
		}

		// Direct Steering Fallback toward LastKnownPlayerLocation while chasing out of LOS
		if ((bChaseMoveFailed || GetMoveStatus() == EPathFollowingStatus::Idle) && DistToLastKnown >= 100.f)
		{
			const FVector Dir2D = (LastKnownPlayerLocation - Raptor->GetActorLocation()).GetSafeNormal2D();
			if (!Dir2D.IsNearlyZero())
			{
				Raptor->AddMovementInput(Dir2D, 1.0f);
				FaceLocationSmooth(LastKnownPlayerLocation, DeltaTime, 10.f);
			}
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
			MoveToLocationSafe(SearchSweepPoints[CurrentSearchPointIdx], 65.f);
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
	if (Snapshot.IlluminationScore < DeepShadowIlluminationThreshold)
	{
		EffectiveRange = SightMaxRange * 0.55f; // ~1650 cm in deep shadow
	}
	else if (Snapshot.IlluminationScore < DarkIlluminationThreshold)
	{
		EffectiveRange = SightMaxRange * 0.78f; // ~2340 cm in dim corridors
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

EPathFollowingRequestResult::Type APSRaptorAIController::MoveToLocationSafe(const FVector& DestLocation, float AcceptanceRadius)
{
	FAIMoveRequest MoveReq(DestLocation);
	MoveReq.SetAllowPartialPath(true);
	MoveReq.SetUsePathfinding(true);
	MoveReq.SetProjectGoalLocation(true);
	MoveReq.SetCanStrafe(true);
	MoveReq.SetAcceptanceRadius(AcceptanceRadius);
	return MoveTo(MoveReq).Code;
}

EPathFollowingRequestResult::Type APSRaptorAIController::MoveToActorSafe(AActor* GoalActor, float AcceptanceRadius)
{
	if (!GoalActor)
	{
		return EPathFollowingRequestResult::Failed;
	}

	FAIMoveRequest MoveReq(GoalActor);
	MoveReq.SetAllowPartialPath(true);
	MoveReq.SetUsePathfinding(true);
	MoveReq.SetCanStrafe(true);
	MoveReq.SetAcceptanceRadius(AcceptanceRadius);
	return MoveTo(MoveReq).Code;
}

bool APSRaptorAIController::ShouldEnterSuspiciousLockOn(const FPSPlayerStealthSnapshot& Snapshot, float Distance) const
{
	return Snapshot.IlluminationScore < DeepShadowIlluminationThreshold &&
	       Snapshot.bIsCrouched &&
	       Snapshot.MoveSpeed < StillnessMaxMoveSpeed &&
	       Distance > LockOnMinDistance;
}
