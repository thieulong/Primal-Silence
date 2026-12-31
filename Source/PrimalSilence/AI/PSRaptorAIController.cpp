#include "AI/PSRaptorAIController.h"

#include "AI/PSEQSHelper.h"
#include "AI/PSPatrolWaypoint.h"
#include "AI/PSRaptorCharacter.h"
#include "Components/CapsuleComponent.h"
#include "Core/PSAudioHelper.h"
#include "Core/PSGameMode.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerStart.h"
#include "Interactables/PSHidingSpot.h"
#include "Interactables/PSLabDoor.h"
#include "Interactables/PSMouseDragDoor.h"
#include "Interactables/PSSlamDoor.h"
#include "Interactables/PSSlidingGlassDoor.h"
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
	SightConfig->SightRadius = 6500.f;
	SightConfig->LoseSightRadius = 7200.f;
	SightConfig->PeripheralVisionAngleDegrees = 110.f;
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

void APSRaptorAIController::SetShowcasePaused(bool bPaused)
{
	bShowcasePaused = bPaused;
	if (bShowcasePaused)
	{
		StopMovement();
		bCurrentlySeesPlayer = false;
		ChaseTelegraphTimer = 0.f;
		bSkipNextChaseTelegraph = false;
		bIsBentDownCamping = false;
		bPendingBentDownCamp = false;
		bPostSearchBendDownCamp = false;
		bPendingPostSearchCamp = false;
		bUnseenPatrolAmbushCamp = false;
		bPendingUnseenAmbushCamp = false;
		bNearbyHidingAmbushCamp = false;
		bPendingNearbyHidingCamp = false;
		bPatrolCornerCamp = false;
		PatrolCornerCampTimer = 0.f;
		bIsStaringDownPlayer = false;
		StareDownTimer = 0.f;
		StareDownDuration = 0.f;
		StareDownGrowlCooldown = 0.f;
		bIsInspectingFlare = false;
		ActiveDistractionFlare.Reset();
		FlareDistractionTimer = 0.f;
		bFlareDisappointedShakeTriggered = false;
		bUseFlareSearchCenter = false;
		bCuriousApproachPhase = false;
		if (APSRaptorCharacter* Raptor = Cast<APSRaptorCharacter>(GetPawn()))
		{
			Raptor->SetBentDownCamp(false, FVector::ZeroVector);
		}
		ResetGlassBarrierState();
	}
}

void APSRaptorAIController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);

	RunElapsedTime = 0.f;
	bZone1GraceBroken = false;
	ChaseTelegraphTimer = 0.f;
	bSkipNextChaseTelegraph = false;
	ChaseRepathTimer = 0.f;
	ChaseLostSightCount = 0;
	ChaseContinuousSightTime = 0.f;
	bPrevChaseSawPlayer = false;
	bChaseMoveFailed = false;
	bHasAppliedRandomSafeSpawn = false;
	bIsPatrolPausing = false;
	PatrolPauseTimer = 0.f;
	PatrolIdleRetryTimer = 0.f;
	PatrolStuckTimer = 0.f;
	bPatrolCrouchStalking = false;
	PatrolStandUpScanTimer = FMath::FRandRange(14.f, 24.f);
	bPatrolStandingUpScan = false;
	ForcedPatrolWaypointIndex = INDEX_NONE;
	ForcedPatrolOverrideSpeed = -1.f;
	bLeavingToDistantZone = false;
	PatrolAmbientRoarTimer = FMath::FRandRange(20.f, 35.f);
	DoorTraversalCheckTimer = 0.f;
	bIsBentDownCamping = false;
	bPendingBentDownCamp = false;
	bPostSearchBendDownCamp = false;
	bPendingPostSearchCamp = false;
	bUnseenPatrolAmbushCamp = false;
	bPendingUnseenAmbushCamp = false;
	bNearbyHidingAmbushCamp = false;
	bPendingNearbyHidingCamp = false;
	NearbyHidingAmbushCooldown = 0.f;
	AmbushLostSightTimer = 0.f;
	bPatrolCornerCamp = false;
	PatrolCornerCampTimer = 0.f;
	PatrolCornerCampCooldown = 6.f;
	PatrolCornerCampLookTarget = FVector::ZeroVector;
	bIsStaringDownPlayer = false;
	StareDownTimer = 0.f;
	StareDownDuration = 0.f;
	StareDownGrowlCooldown = 0.f;
	LastPlayerHeardTime = -100.f;
	LastPlayerHeardTag.Empty();
	bSearchStandingUpScan = false;
	SearchDuration = 25.f;
	bInvestigateFastSprint = false;
	bCuriousApproachPhase = false;
	CuriousApproachLostSightTimer = 0.f;
	CuriousApproachRepathTimer = 0.f;
	CurrentWaypointIndex = INDEX_NONE;
	RecentWaypointIndices.Reset();
	SneakRepathTimer = 0.f;
	SneakLostSightTimer = 0.f;
	BehindMovementCheckTimer = 0.f;
	GlassBarrierCooldownTimer = 0.f;
	SuspiciousDismissCooldown = 0.f;
	IgnoredFlares.Reset();
	ActiveDistractionFlare.Reset();
	bIsInspectingFlare = false;
	bReachedDistractionFlare = false;
	FlareDistractionTimer = 0.f;
	FlareDistractionDuration = 7.5f;
	FlareMoveTimeout = 0.f;
	FlareCircleStepTimer = 0.f;
	bFlareDisappointedShakeTriggered = false;
	ActiveFlareLocation = FVector::ZeroVector;
	bUseFlareSearchCenter = false;
	ResetGlassBarrierState();

	CachePatrolWaypoints();
	if (!bShowcasePaused)
	{
		RelocateToRandomSafeSpawn();
		TransitionToState(EPSRaptorState::Patrol);
	}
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
	if (Waypoint->ZoneName == Zone1Name || Waypoint->ZoneName == AirlockName)
	{
		return true;
	}

	// Only apply the hardcoded Sector B / TestBed Zone1MaxX ban on TestBed/SectorB maps — never ban X < 1800 in ResearchFacility!
	const UWorld* World = GetWorld();
	const FString MapName = World ? World->GetMapName() : FString();
	const bool bIsTestBedMap =
		MapName.Contains(TEXT("TestBed"), ESearchCase::IgnoreCase) ||
		MapName.Contains(TEXT("SectorB"), ESearchCase::IgnoreCase);
	return bIsTestBedMap && (Waypoint->GetActorLocation().X < Zone1MaxX);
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

	TArray<int32> Pool = (SafeCandidates.Num() > 0) ? SafeCandidates : FallbackNonZone1Candidates;
	if (Pool.Num() == 0)
	{
		return;
	}

	// Sort valid candidates by 2D distance from PlayerStart descending and pick randomly from the furthest 50%
	Pool.Sort([&](int32 A, int32 B)
	{
		const float DistSqA = FVector::DistSquared2D(PatrolWaypoints[A]->GetActorLocation(), PlayerSpawnLoc);
		const float DistSqB = FVector::DistSquared2D(PatrolWaypoints[B]->GetActorLocation(), PlayerSpawnLoc);
		return DistSqA > DistSqB;
	});

	const int32 FurthestHalfCount = FMath::Max(1, FMath::CeilToInt(Pool.Num() * 0.5f));
	const int32 ChosenIdx = Pool[FMath::RandRange(0, FurthestHalfCount - 1)];
	const APSPatrolWaypoint* ChosenWP = PatrolWaypoints[ChosenIdx];
	if (!ChosenWP)
	{
		return;
	}

	FVector TargetLoc = ChosenWP->GetActorLocation();

	// Resolve exact walkable floor Z via downward ECC_WorldStatic object-type trace so the Indoraptor stands flush on ground.
	float GroundZ = 0.f;
	if (UWorld* World = GetWorld())
	{
		TArray<FHitResult> GroundHits;
		FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(RaptorSafeSpawnGroundTrace), false, MyPawn);
		FCollisionObjectQueryParams StaticObjParams;
		StaticObjParams.AddObjectTypesToQuery(ECC_WorldStatic);
		const FVector TraceStart(TargetLoc.X, TargetLoc.Y, TargetLoc.Z + 200.f);
		const FVector TraceEnd(TargetLoc.X, TargetLoc.Y, TargetLoc.Z - 350.f);
		if (World->LineTraceMultiByObjectType(GroundHits, TraceStart, TraceEnd, StaticObjParams, QueryParams))
		{
			bool bFoundFloor = false;
			float BestFloorZ = -TNumericLimits<float>::Max();
			for (const FHitResult& GroundHit : GroundHits)
			{
				if (GroundHit.GetActor() && GroundHit.GetActor()->IsA<APawn>())
				{
					continue;
				}
				if (GroundHit.ImpactNormal.Z >= 0.65f && GroundHit.ImpactPoint.Z <= TargetLoc.Z + 60.f)
				{
					if (!bFoundFloor || GroundHit.ImpactPoint.Z > BestFloorZ)
					{
						BestFloorZ = GroundHit.ImpactPoint.Z;
						bFoundFloor = true;
					}
				}
			}
			if (bFoundFloor)
			{
				GroundZ = BestFloorZ;
			}
		}
	}

	float CapsuleHalfHeight = 122.f;
	if (const ACharacter* RaptorChar = Cast<ACharacter>(MyPawn))
	{
		if (const UCapsuleComponent* Capsule = RaptorChar->GetCapsuleComponent())
		{
			CapsuleHalfHeight = Capsule->GetScaledCapsuleHalfHeight();
		}
	}

	TargetLoc.Z = GroundZ + CapsuleHalfHeight;

	MyPawn->SetActorLocation(TargetLoc, false, nullptr, ETeleportType::TeleportPhysics);
	MyPawn->SetActorRotation(FRotator(0.f, FMath::FRandRange(0.f, 360.f), 0.f));
	if (ACharacter* RaptorChar = Cast<ACharacter>(MyPawn))
	{
		if (UCharacterMovementComponent* MoveComp = RaptorChar->GetCharacterMovement())
		{
			MoveComp->SetMovementMode(MOVE_Walking);
		}
	}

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
		// Prefer distant cross-map transitions (~1400–4200 cm, peaking near 2600 cm) so the Indoraptor roams actively across the whole map.
		constexpr float IdealTransitionDist = 2600.f;
		float Weight = (Dist2D < 500.f)
			? 0.10f
			: FMath::Clamp(1.5f - (FMath::Abs(Dist2D - IdealTransitionDist) / 2800.f), 0.30f, 1.5f);

		// Encourage crossing between zones/wings rather than lingering in one corridor.
		if (CurrentZone != NAME_None && Candidate->ZoneName != CurrentZone)
		{
			Weight *= 1.35f;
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

APSPatrolWaypoint* APSRaptorAIController::PickDistantZonePatrolWaypoint(
	const FVector& AvoidLocation,
	float MinDist2D,
	bool bPreferOppositeFromPlayer)
{
	if (PatrolWaypoints.Num() == 0)
	{
		CachePatrolWaypoints();
	}

	const int32 NumWaypoints = PatrolWaypoints.Num();
	if (NumWaypoints == 0)
	{
		return nullptr;
	}

	const FVector MyLoc = GetPawn() ? GetPawn()->GetActorLocation() : AvoidLocation;

	// Determine current zone from nearest waypoint to AvoidLocation
	FName AvoidZone = NAME_None;
	float NearestDistSq = TNumericLimits<float>::Max();
	for (const APSPatrolWaypoint* WP : PatrolWaypoints)
	{
		if (!WP)
		{
			continue;
		}
		const float DistSq = FVector::DistSquared2D(AvoidLocation, WP->GetActorLocation());
		if (DistSq < NearestDistSq)
		{
			NearestDistSq = DistSq;
			AvoidZone = WP->ZoneName;
		}
	}

	FVector AwayDir2D = FVector::ZeroVector;
	if (bPreferOppositeFromPlayer)
	{
		AwayDir2D = (MyLoc - AvoidLocation).GetSafeNormal2D();
		if (AwayDir2D.IsNearlyZero() && GetPawn())
		{
			AwayDir2D = -GetPawn()->GetActorForwardVector().GetSafeNormal2D();
		}
	}

	TArray<int32> IdealOppositeOrDiffZone;
	TArray<int32> DistantAnyZone;
	int32 FarthestIdx = INDEX_NONE;
	float FarthestDist2D = -1.f;

	for (int32 i = 0; i < NumWaypoints; ++i)
	{
		const APSPatrolWaypoint* Candidate = PatrolWaypoints[i];
		if (!Candidate || IsWaypointInZone1OrAirlock(Candidate) || IsWaypointRestrictedByAntiCamp(Candidate))
		{
			continue;
		}

		const FVector CandLoc = Candidate->GetActorLocation();
		const float DistFromAvoid = FVector::Dist2D(AvoidLocation, CandLoc);
		if (DistFromAvoid > FarthestDist2D)
		{
			FarthestDist2D = DistFromAvoid;
			FarthestIdx = i;
		}

		if (DistFromAvoid >= MinDist2D)
		{
			DistantAnyZone.Add(i);

			const bool bDifferentZone = (AvoidZone == NAME_None || Candidate->ZoneName != AvoidZone);
			const bool bOppositeDir = !bPreferOppositeFromPlayer || AwayDir2D.IsNearlyZero()
				|| (FVector::DotProduct(AwayDir2D, (CandLoc - MyLoc).GetSafeNormal2D()) > 0.15f);

			if ((bPreferOppositeFromPlayer && bOppositeDir) || (!bPreferOppositeFromPlayer && bDifferentZone))
			{
				IdealOppositeOrDiffZone.Add(i);
			}
		}
	}

	int32 ChosenIdx = INDEX_NONE;
	if (IdealOppositeOrDiffZone.Num() > 0)
	{
		ChosenIdx = IdealOppositeOrDiffZone[FMath::RandRange(0, IdealOppositeOrDiffZone.Num() - 1)];
	}
	else if (DistantAnyZone.Num() > 0)
	{
		ChosenIdx = DistantAnyZone[FMath::RandRange(0, DistantAnyZone.Num() - 1)];
	}
	else if (FarthestIdx != INDEX_NONE)
	{
		ChosenIdx = FarthestIdx;
	}
	else
	{
		return PickNextPatrolWaypoint();
	}

	CurrentWaypointIndex = ChosenIdx;
	RecordVisitedWaypoint(ChosenIdx);
	return PatrolWaypoints[CurrentWaypointIndex];
}

void APSRaptorAIController::LeaveToDistantZonePatrol(
	const FVector& AvoidLocation,
	float MinDist2D,
	float OverrideSpeed,
	bool bPreferOppositeFromPlayer)
{
	APSPatrolWaypoint* DistantWP = PickDistantZonePatrolWaypoint(AvoidLocation, MinDist2D, bPreferOppositeFromPlayer);
	if (DistantWP)
	{
		ForcedPatrolWaypointIndex = CurrentWaypointIndex;
		ForcedPatrolOverrideSpeed = OverrideSpeed;
		bLeavingToDistantZone = true;
		const float Dist2D = FVector::Dist2D(AvoidLocation, DistantWP->GetActorLocation());
		UE_LOG(LogTemp, Log, TEXT("[RaptorAI] Leaving to distant waypoint %d (%s) — Dist2D: %.0f cm"),
			DistantWP->WaypointIndex, *DistantWP->ZoneName.ToString(), Dist2D);
	}
	else
	{
		ForcedPatrolWaypointIndex = INDEX_NONE;
		ForcedPatrolOverrideSpeed = -1.f;
		bLeavingToDistantZone = false;
	}
	TransitionToState(EPSRaptorState::Patrol);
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
		PatrolCurrentSpeed = 182.f;
		PatrolTrotBurstRemaining = 0.f;
		const float ClampedSpeed = FMath::Clamp(PatrolCurrentSpeed, PatrolMinSpeed, PatrolMaxSpeed);
		Raptor->SetCurrentPatrolSpeed(ClampedSpeed);
		MoveComp->MaxWalkSpeed = ClampedSpeed;
		return;
	}

	// Dynamic Patrol pacing: 70% slow prowl (~182 cm/s), 30% random quick burst (429-506 cm/s)
	const bool bDoFastBurst = bForceTrotBurst || (FMath::FRand() < 0.30f);
	if (bDoFastBurst)
	{
		PatrolCurrentSpeed = FMath::FRandRange(429.f, 506.f);
		PatrolTrotBurstRemaining = FMath::FRandRange(2.5f, 4.5f);
	}
	else
	{
		PatrolCurrentSpeed = 182.f;
		PatrolTrotBurstRemaining = 0.f;
	}

	const float ClampedSpeed = FMath::Clamp(PatrolCurrentSpeed, PatrolMinSpeed, PatrolMaxSpeed);
	Raptor->SetCurrentPatrolSpeed(ClampedSpeed);
	MoveComp->MaxWalkSpeed = ClampedSpeed;
}

void APSRaptorAIController::StartPatrolLookAroundPause()
{
	StopMovement();
	bIsPatrolPausing = true;
	bPatrolCrouchStalking = false;
	bPatrolStandingUpScan = true;
	PatrolPauseTimer = 0.f;
	PatrolPauseDuration = FMath::FRandRange(2.5f, 3.5f);
	PatrolHeadScanFreq = FMath::FRandRange(1.6f, 2.5f);
	PatrolHeadScanAmp = FMath::FRandRange(32.f, 48.f);
	PatrolHeadScanDir = FMath::RandBool() ? 1.f : -1.f;
	PatrolHeadTiltDeg = (FMath::FRand() < 0.55f) ? FMath::FRandRange(-18.f, 18.f) : 0.f;
	PatrolIdleRetryTimer = 0.f;
	PatrolStuckTimer = 0.f;
	PatrolTrotBurstRemaining = 0.f;

	// Tall bipedal stand-up scan during Patrol pause, then drop back onto 4 legs when resuming patrol
	if (APSRaptorCharacter* Raptor = Cast<APSRaptorCharacter>(GetPawn()))
	{
		Raptor->SetQuadrupedStance(false);
		// Trigger 2-legged Patrol Raptor_Call / roar via TriggerAmbientRoar() so mouth opens for exact clip duration
		if (PatrolAmbientRoarTimer <= 10.f && FMath::FRand() < 0.45f)
		{
			PatrolAmbientRoarTimer = FMath::FRandRange(20.f, 35.f);
			Raptor->TriggerAmbientRoar();
		}
	}
}

void APSRaptorAIController::StartPatrolCornerCamp(APSRaptorCharacter* Raptor)
{
	if (!Raptor)
	{
		return;
	}

	StopMovement();
	bIsPatrolPausing = false;
	bPatrolStandingUpScan = false;
	bPatrolCornerCamp = true;
	bIsBentDownCamping = true;
	PatrolCornerCampTimer = PatrolCornerCampDuration;
	PatrolIdleRetryTimer = 0.f;
	PatrolStuckTimer = 0.f;
	PatrolTrotBurstRemaining = 0.f;

	// Choose the next patrol waypoint so we face down the upcoming corridor/doorway while camping
	APSPatrolWaypoint* NextLookWP = PickNextPatrolWaypoint();
	if (NextLookWP)
	{
		ForcedPatrolWaypointIndex = CurrentWaypointIndex;
		PatrolCornerCampLookTarget = NextLookWP->GetActorLocation();
	}
	else
	{
		PatrolCornerCampLookTarget = Raptor->GetActorLocation() + Raptor->GetActorForwardVector().GetSafeNormal2D() * 500.f;
	}

	Raptor->SetQuadrupedStance(true);
	Raptor->SetCrouchStalking(true);
	Raptor->SetBentDownCamp(true, PatrolCornerCampLookTarget, /*bSilent=*/true);

	UE_LOG(LogTemp, Log, TEXT("[RaptorAI] Patrol corner/entrance BENT-DOWN CAMP for %.1fs facing (%.0f, %.0f)"),
		PatrolCornerCampDuration, PatrolCornerCampLookTarget.X, PatrolCornerCampLookTarget.Y);
}

void APSRaptorAIController::TickStareDown(float DeltaTime, APSRaptorCharacter* Raptor)
{
	if (!Raptor)
	{
		bIsStaringDownPlayer = false;
		return;
	}

	AActor* Player = TrackedPlayer.Get();
	if (const APSPlayerCharacter* PlayerChar = Cast<APSPlayerCharacter>(Player))
	{
		if (PlayerChar->IsGhostModeInvisible())
		{
			bIsStaringDownPlayer = false;
			bIsBentDownCamping = false;
			bPatrolCornerCamp = false;
			StareDownTimer = 0.f;
			Raptor->SetBentDownCamp(false, FVector::ZeroVector);
			TransitionToState(EPSRaptorState::Patrol);
			return;
		}
	}

	StopMovement();

	if (Player && bCurrentlySeesPlayer)
	{
		LastKnownPlayerLocation = Player->GetActorLocation();
		LastKnownPlayerVelocity = Player->GetVelocity();

		// Point-blank rush (<= 280 cm) breaks stare-down immediately into Chase!
		const float Dist = FVector::Dist(Raptor->GetActorLocation(), LastKnownPlayerLocation);
		if (Dist <= StareDownPointBlankRange)
		{
			StareDownTimer = 0.f;
		}
	}

	const FVector StareTarget = (Player && bCurrentlySeesPlayer)
		? Player->GetActorLocation()
		: (LastKnownPlayerLocation.IsNearlyZero() ? PatrolCornerCampLookTarget : LastKnownPlayerLocation);

	Raptor->SetQuadrupedStance(true);
	Raptor->SetCrouchStalking(true);
	Raptor->SetBentDownCamp(true, StareTarget, /*bSilent=*/true);
	FaceLocationSmooth(StareTarget, DeltaTime, 10.f);

	// Low tense growl while holding the terrifying stare-down
	StareDownGrowlCooldown -= DeltaTime;
	if (StareDownGrowlCooldown <= 0.f && StareDownTimer > 0.35f)
	{
		StareDownGrowlCooldown = FMath::FRandRange(2.0f, 2.6f);
		UPSAudioHelper::PlayRaptorSpatialSound(
			this, PSAudioPaths::Raptor_Soft_Growl, Raptor->GetHeadAudioLocation(), 1.55f, FMath::FRandRange(0.90f, 0.98f));
	}

	StareDownTimer -= DeltaTime;
	if (StareDownTimer <= 0.f)
	{
		UE_LOG(LogTemp, Log, TEXT("[RaptorAI] STARE-DOWN complete -> Raptor_Screech -> FULL CHASE!"));
		bIsStaringDownPlayer = false;
		bIsBentDownCamping = false;
		bPatrolCornerCamp = false;
		StareDownTimer = 0.f;
		PatrolCornerCampCooldown = FMath::FRandRange(60.0f, 75.0f);
		NearbyHidingAmbushCooldown = FMath::Max(NearbyHidingAmbushCooldown, 65.0f);

		Raptor->SetBentDownCamp(false, FVector::ZeroVector);
		Raptor->SetQuadrupedStance(false);
		Raptor->SetCrouchStalking(false);
		Raptor->PlayChaseStartScreech();

		bSkipNextChaseTelegraph = true;
		TransitionToState(EPSRaptorState::Chase);
	}
}

void APSRaptorAIController::AdvancePatrolWaypoint(bool bKeepCurrentBurstSpeed)
{
	if (PatrolWaypoints.Num() == 0)
	{
		CachePatrolWaypoints();
	}

	if (!bHasAppliedRandomSafeSpawn && PatrolWaypoints.Num() > 0)
	{
		RelocateToRandomSafeSpawn();
	}

	// Patrol walking stays in 4-legged quadruped mode (1:1 with Gym)
	bPatrolCrouchStalking = false;
	bPatrolStandingUpScan = false;
	APSRaptorCharacter* Raptor = Cast<APSRaptorCharacter>(GetPawn());
	if (Raptor)
	{
		Raptor->SetQuadrupedStance(true);
	}

	if (ForcedPatrolOverrideSpeed > 0.f && Raptor)
	{
		PatrolCurrentSpeed = FMath::Clamp(ForcedPatrolOverrideSpeed, PatrolMinSpeed, PatrolMaxSpeed);
		PatrolTrotBurstRemaining = (PatrolCurrentSpeed > 300.f) ? 4.5f : 0.f;
		Raptor->SetCurrentPatrolSpeed(PatrolCurrentSpeed);
		if (UCharacterMovementComponent* MoveComp = Raptor->GetCharacterMovement())
		{
			MoveComp->MaxWalkSpeed = PatrolCurrentSpeed;
		}
		ForcedPatrolOverrideSpeed = -1.f;
	}
	else if (!bKeepCurrentBurstSpeed)
	{
		ApplyOrganicPatrolSpeed(false);
	}

	PatrolIdleRetryTimer = 0.f;
	PatrolStuckTimer = 0.f;

	APSPatrolWaypoint* NextWP = nullptr;
	if (ForcedPatrolWaypointIndex != INDEX_NONE && PatrolWaypoints.IsValidIndex(ForcedPatrolWaypointIndex))
	{
		CurrentWaypointIndex = ForcedPatrolWaypointIndex;
		NextWP = PatrolWaypoints[CurrentWaypointIndex];
		ForcedPatrolWaypointIndex = INDEX_NONE;
	}
	else
	{
		NextWP = PickNextPatrolWaypoint();
	}

	if (NextWP)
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
	if (bIsInspectingFlare || bShowcasePaused)
	{
		return;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	TArray<AActor*> Flares;
	UGameplayStatics::GetAllActorsOfClass(World, APSFlareActor::StaticClass(), Flares);

	APSFlareActor* ClosestNewFlare = nullptr;
	float BestDistSq = FMath::Square(450.f);
	for (AActor* Actor : Flares)
	{
		APSFlareActor* Flare = Cast<APSFlareActor>(Actor);
		if (!Flare || IgnoredFlares.Contains(TWeakObjectPtr<APSFlareActor>(Flare)))
		{
			continue;
		}

		const float DistSq = FVector::DistSquared(Flare->GetActorLocation(), FlareLocation);
		if (DistSq <= BestDistSq)
		{
			BestDistSq = DistSq;
			ClosestNewFlare = Flare;
		}
	}

	if (ClosestNewFlare)
	{
		TryDistractByFlare(ClosestNewFlare, ClosestNewFlare->GetActorLocation());
	}
}

void APSRaptorAIController::TransitionToState(EPSRaptorState NewState)
{
	const EPSRaptorState OldState = CurrentState;
	CurrentState = NewState;
	StateElapsedTime = 0.f;

	if (NewState != EPSRaptorState::Chase)
	{
		bIsGazeBoostedChase = false;
		if (APSRaptorCharacter* RaptorPawn = Cast<APSRaptorCharacter>(GetPawn()))
		{
			RaptorPawn->SetGazeBoostedChase(false);
		}
		ChaseTelegraphTimer = 0.f;
		ResetGlassBarrierState();
	}

	if (NewState != EPSRaptorState::Patrol)
	{
		bIsPatrolPausing = false;
		bPatrolCrouchStalking = false;
		bPatrolStandingUpScan = false;
		bPatrolCornerCamp = false;
		PatrolCornerCampTimer = 0.f;
		bLeavingToDistantZone = false;
		PatrolPauseTimer = 0.f;
		PatrolIdleRetryTimer = 0.f;
		PatrolStuckTimer = 0.f;
	}

	bIsStaringDownPlayer = false;
	StareDownTimer = 0.f;
	StareDownDuration = 0.f;
	StareDownGrowlCooldown = 0.f;

	if (NewState != EPSRaptorState::Investigate)
	{
		bInvestigateFastSprint = false;
	}

	if (NewState != EPSRaptorState::SuspiciousLockOn)
	{
		bCuriousApproachPhase = false;
		CuriousApproachLostSightTimer = 0.f;
		CuriousApproachRepathTimer = 0.f;
	}

	APSRaptorCharacter* Raptor = Cast<APSRaptorCharacter>(GetPawn());

	if (NewState != EPSRaptorState::StalkAmbush)
	{
		if (bIsBentDownCamping && Raptor)
		{
			Raptor->SetBentDownCamp(false, FVector::ZeroVector);
		}
		bIsBentDownCamping = false;
		bPendingBentDownCamp = false;
		bPostSearchBendDownCamp = false;
		bPendingPostSearchCamp = false;
		bUnseenPatrolAmbushCamp = false;
		bPendingUnseenAmbushCamp = false;
		bNearbyHidingAmbushCamp = false;
		bPendingNearbyHidingCamp = false;
		bPatrolCornerCamp = false;
		PatrolCornerCampTimer = 0.f;
		bIsStaringDownPlayer = false;
		StareDownTimer = 0.f;
		StareDownDuration = 0.f;
		StareDownGrowlCooldown = 0.f;
	}

	if (Raptor)
	{
		if (OldState == EPSRaptorState::Patrol && NewState != EPSRaptorState::Patrol)
		{
			Raptor->SetTargetHeadScanYaw(0.f);
			Raptor->SetTargetHeadTilt(0.f);
		}
		if (NewState != EPSRaptorState::Patrol && NewState != EPSRaptorState::Investigate && NewState != EPSRaptorState::SneakAttack)
		{
			Raptor->SetCrouchStalking(false);
		}
		if (NewState == EPSRaptorState::Chase)
		{
			Raptor->SetQuadrupedStance(false);
		}
		else if (NewState == EPSRaptorState::SneakAttack)
		{
			Raptor->SetQuadrupedStance(true);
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
		bPatrolStandingUpScan = false;
		PatrolPauseTimer = 0.f;
		PatrolIdleRetryTimer = 0.f;
		PatrolTrotBurstRemaining = 0.f;
		PatrolNextBurstCheckTimer = FMath::FRandRange(4.0f, 7.5f);
		PatrolStandUpScanTimer = FMath::FRandRange(14.f, 24.f);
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
		AdvancePatrolWaypoint(false);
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
			if (bInvestigateFastSprint)
			{
				Raptor->SetQuadrupedStance(false);
				Raptor->SetCrouchStalking(false);
				if (UCharacterMovementComponent* MoveComp = Raptor->GetCharacterMovement())
				{
					MoveComp->MaxWalkSpeed = SurfaceTapSprintSpeed;
				}
			}
			else
			{
				Raptor->SetCrouchStalking(true);
			}
		}
		MoveToLocationSafe(LastNoiseLocation, 65.f);
		break;
	}

	case EPSRaptorState::SuspiciousLockOn:
	{
		StopMovement();
		LockOnTimer = 0.f;
		LockOnStepsTaken = 0;
		bCuriousApproachPhase = false;
		CuriousApproachLostSightTimer = 0.f;
		CuriousApproachRepathTimer = 0.f;
		if (Raptor)
		{
			Raptor->SetQuadrupedStance(true);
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
		AmbushLostSightTimer = 0.f;
		AmbushCampDuration = FMath::FRandRange(20.0f, 30.0f);

		if (bPendingPostSearchCamp)
		{
			bPendingPostSearchCamp = false;
			bPostSearchBendDownCamp = true;
			bUnseenPatrolAmbushCamp = false;
			bNearbyHidingAmbushCamp = false;
			bIsBentDownCamping = false;
			AmbushCampDuration = FMath::FRandRange(20.0f, 30.0f);

			const FVector MyLoc = GetPawn() ? GetPawn()->GetActorLocation() : FVector::ZeroVector;
			bool bFoundVantage = UPSEQSHelper::FindAmbushPoint(
				GetWorld(), MyLoc, LastKnownPlayerLocation, TrackedPlayer.Get(), GetPawn(), AmbushLocation, 550.f, 1100.f);
			if (!bFoundVantage)
			{
				if (UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld()))
				{
					FNavLocation RandPt;
					if (NavSys->GetRandomReachablePointInRadius(LastKnownPlayerLocation, 950.f, RandPt))
					{
						AmbushLocation = RandPt.Location;
						bFoundVantage = true;
					}
				}
			}
			if (bFoundVantage)
			{
				if (Raptor)
				{
					Raptor->SetQuadrupedStance(true);
					if (UCharacterMovementComponent* MoveComp = Raptor->GetCharacterMovement())
					{
						MoveComp->MaxWalkSpeed = 264.f;
					}
				}
				MoveToLocationSafe(AmbushLocation, 75.f);
			}
			else
			{
				AmbushLocation = MyLoc;
				bReachedAmbushSpot = true;
				bIsBentDownCamping = true;
				StopMovement();
				if (Raptor)
				{
					Raptor->SetQuadrupedStance(true);
					Raptor->SetCrouchStalking(true);
					Raptor->SetBentDownCamp(true, LastKnownPlayerLocation, /*bSilent=*/true);
				}
			}
			break;
		}

		if (bPendingUnseenAmbushCamp)
		{
			bPendingUnseenAmbushCamp = false;
			bUnseenPatrolAmbushCamp = true;
			bPostSearchBendDownCamp = false;
			bNearbyHidingAmbushCamp = false;
			bIsBentDownCamping = false;
			AmbushCampDuration = FMath::FRandRange(20.0f, 30.0f);

			const FVector MyLoc = GetPawn() ? GetPawn()->GetActorLocation() : FVector::ZeroVector;
			const float CurrentDist2D = FVector::Dist2D(MyLoc, LastKnownPlayerLocation);
			bool bFoundVantage = false;
			if (CurrentDist2D >= 450.f && CurrentDist2D <= 900.f)
			{
				AmbushLocation = MyLoc;
				bReachedAmbushSpot = true;
				bIsBentDownCamping = true;
				StopMovement();
				if (Raptor)
				{
					Raptor->SetQuadrupedStance(true);
					Raptor->SetCrouchStalking(true);
					Raptor->SetBentDownCamp(true, LastKnownPlayerLocation, /*bSilent=*/true);
				}
				break;
			}
			else
			{
				bFoundVantage = UPSEQSHelper::FindAmbushPoint(
					GetWorld(), MyLoc, LastKnownPlayerLocation, TrackedPlayer.Get(), GetPawn(), AmbushLocation, 450.f, 900.f);
			}

			if (bFoundVantage)
			{
				if (Raptor)
				{
					Raptor->SetQuadrupedStance(true);
					Raptor->SetCrouchStalking(true);
					if (UCharacterMovementComponent* MoveComp = Raptor->GetCharacterMovement())
					{
						MoveComp->MaxWalkSpeed = 264.f;
					}
				}
				MoveToLocationSafe(AmbushLocation, 75.f);
			}
			else
			{
				AmbushLocation = MyLoc;
				bReachedAmbushSpot = true;
				bIsBentDownCamping = true;
				StopMovement();
				if (Raptor)
				{
					Raptor->SetQuadrupedStance(true);
					Raptor->SetCrouchStalking(true);
					Raptor->SetBentDownCamp(true, LastKnownPlayerLocation, /*bSilent=*/true);
				}
			}
			break;
		}

		if (bPendingNearbyHidingCamp)
		{
			bPendingNearbyHidingCamp = false;
			bNearbyHidingAmbushCamp = true;
			bPostSearchBendDownCamp = false;
			bUnseenPatrolAmbushCamp = false;
			bReachedAmbushSpot = true;
			bIsBentDownCamping = true;
			AmbushCampDuration = FMath::FRandRange(20.0f, 30.0f);
			AmbushLocation = GetPawn() ? GetPawn()->GetActorLocation() : FVector::ZeroVector;
			StopMovement();
			if (Raptor)
			{
				Raptor->SetQuadrupedStance(true);
				Raptor->SetCrouchStalking(true);
				Raptor->SetBentDownCamp(true, LastKnownPlayerLocation, /*bSilent=*/true);
			}
			break;
		}

		if (bPendingBentDownCamp)
		{
			bPendingBentDownCamp = false;
			bIsBentDownCamping = true;
			bReachedAmbushSpot = true;
			AmbushCampDuration = AmbushLockOnDuration;
			StopMovement();
			if (Raptor)
			{
				const FVector LookTarget = TrackedPlayer.IsValid()
					? TrackedPlayer->GetActorLocation()
					: LastKnownPlayerLocation;
				Raptor->SetQuadrupedStance(true);
				Raptor->SetCrouchStalking(true);
				Raptor->SetBentDownCamp(true, LookTarget);
			}
			break;
		}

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
		if (OldState != EPSRaptorState::Chase)
		{
			ChaseLostSightCount = 0;
			ChaseContinuousSightTime = 0.f;
			bPrevChaseSawPlayer = bCurrentlySeesPlayer;
		}
		DoorRamElapsed = 0.f;
		ChaseRepathTimer = 0.f;
		bChaseMoveFailed = false;
		ActiveBlockingDoor.Reset();
		if (Raptor)
		{
			Raptor->SetQuadrupedStance(false);
			Raptor->SetCrouchStalking(false);
		}
		if (TrackedPlayer.IsValid())
		{
			LastKnownPlayerLocation = TrackedPlayer->GetActorLocation();
		}

		const bool bInstantSnap = bSkipNextChaseTelegraph;
		bSkipNextChaseTelegraph = false;

		if (OldState != EPSRaptorState::Chase && !bInstantSnap)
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
			ChaseTelegraphTimer = 0.f;
			if (Raptor)
			{
				Raptor->SetChaseTelegraphing(false);
				Raptor->SetMovementSpeedForState(EPSRaptorState::Chase);
				if (UCharacterMovementComponent* MoveComp = Raptor->GetCharacterMovement())
				{
					MoveComp->MaxWalkSpeed = Raptor->ChaseSpeed;
				}
			}
			const EPathFollowingRequestResult::Type MoveResult = MoveToActorSafe(TrackedPlayer.Get(), 65.f);
			bChaseMoveFailed = (MoveResult == EPathFollowingRequestResult::Failed);
			ChaseRepathTimer = ChaseRepathInterval;
		}
		else
		{
			ChaseTelegraphTimer = 0.f;
			if (Raptor)
			{
				Raptor->SetChaseTelegraphing(false);
				Raptor->SetMovementSpeedForState(EPSRaptorState::Chase);
				if (UCharacterMovementComponent* MoveComp = Raptor->GetCharacterMovement())
				{
					MoveComp->MaxWalkSpeed = Raptor->ChaseSpeed;
				}
			}
			const EPathFollowingRequestResult::Type MoveResult = MoveToLocationSafe(LastKnownPlayerLocation, 65.f);
			bChaseMoveFailed = (MoveResult == EPathFollowingRequestResult::Failed);
			ChaseRepathTimer = ChaseRepathInterval;
		}
		break;
	}

	case EPSRaptorState::SneakAttack:
	{
		SneakRepathTimer = 0.f;
		SneakLostSightTimer = 0.f;
		if (Raptor)
		{
			Raptor->SetChaseTelegraphing(false);
			Raptor->SetQuadrupedStance(true);
			Raptor->SetCrouchStalking(true);
			if (UCharacterMovementComponent* MoveComp = Raptor->GetCharacterMovement())
			{
				MoveComp->MaxWalkSpeed = SneakAttackSpeed;
			}
		}
		if (TrackedPlayer.IsValid())
		{
			LastKnownPlayerLocation = TrackedPlayer->GetActorLocation();
			MoveToActorSafe(TrackedPlayer.Get(), 80.f);
		}
		else
		{
			TransitionToState(EPSRaptorState::Search);
		}
		break;
	}

	case EPSRaptorState::Search:
	{
		SearchSweepPoints.Reset();
		CurrentSearchPointIdx = 0;
		SearchPointPauseTimer = 0.f;
		SearchDuration = FMath::FRandRange(20.0f, 30.0f);
		bCheckingHidingSpot = false;
		bSearchStandingUpScan = false;
		bSawPlayerEnterHide = false;

		if (Raptor)
		{
			Raptor->SetQuadrupedStance(true);
			if (UCharacterMovementComponent* MoveComp = Raptor->GetCharacterMovement())
			{
				MoveComp->MaxWalkSpeed = 198.f; // Slow local patrol investigation (+10%)
			}
		}

		const float ActiveSearchRadius = bUseFlareSearchCenter ? FlarePostSearchRadius : SearchHidingSpotRadius;
		bUseFlareSearchCenter = false;

		// Include any nearby hiding spot in the search sweep
		if (APSHidingSpot* NearbyHide = FindNearbyHidingSpot(LastKnownPlayerLocation, ActiveSearchRadius))
		{
			SearchSweepPoints.Add(NearbyHide->GetSearchCheckLocation());
		}

		TArray<FVector> GeneratedPoints;
		UPSEQSHelper::FindSearchPoints(GetWorld(), LastKnownPlayerLocation, LastKnownPlayerVelocity, GeneratedPoints, 5, ActiveSearchRadius);
		for (const FVector& Pt : GeneratedPoints)
		{
			SearchSweepPoints.Add(Pt);
		}

		if (SearchSweepPoints.Num() == 0)
		{
			// Guarantee at least one local search anchor so the 20-30s Search never aborts prematurely
			SearchSweepPoints.Add(LastKnownPlayerLocation);
		}

		UE_LOG(LogTemp, Log, TEXT("[RaptorAI] Entered Search around LastKnown (%.0f, %.0f, %.0f) for %.1fs (%d sweep points)"),
			LastKnownPlayerLocation.X, LastKnownPlayerLocation.Y, LastKnownPlayerLocation.Z,
			SearchDuration, SearchSweepPoints.Num());
		MoveToLocationSafe(SearchSweepPoints[0], 65.f);
		break;
	}
	}
}

void APSRaptorAIController::HandleTargetPerceptionUpdated(AActor* Actor, FAIStimulus Stimulus)
{
	if (bShowcasePaused || !Actor || Actor == GetPawn())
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
	if (bShowcasePaused || bIsInspectingFlare)
	{
		return;
	}

	APSPlayerCharacter* Player = Cast<APSPlayerCharacter>(Actor);
	if (!Player)
	{
		return;
	}

	if (Player->IsGhostModeInvisible())
	{
		bCurrentlySeesPlayer = false;
		if (CurrentState == EPSRaptorState::Chase ||
		    CurrentState == EPSRaptorState::SuspiciousLockOn ||
		    CurrentState == EPSRaptorState::SneakAttack)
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
	AActor* BlockingGlassActor = nullptr;
	FVector GlassHitLocation = FVector::ZeroVector;
	if (!EvaluateSightDetection(Player, Snapshot, Dist, BlockingGlassActor, GlassHitLocation))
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

	OnPlayerSpotted(Player, Snapshot, Dist, BlockingGlassActor, GlassHitLocation);
}

void APSRaptorAIController::HandleHearingStimulus(AActor* Actor, const FAIStimulus& Stimulus)
{
	if (bShowcasePaused || !Stimulus.WasSuccessfullySensed())
	{
		return;
	}

	// Playtest Ghost Mode ([I]): ignore all player-instigated noises while invisible.
	const APSPlayerCharacter* ActivePlayer = Cast<APSPlayerCharacter>(UGameplayStatics::GetPlayerPawn(GetWorld(), 0));
	if (ActivePlayer && ActivePlayer->IsGhostModeInvisible())
	{
		if (CurrentState == EPSRaptorState::Chase ||
		    CurrentState == EPSRaptorState::SuspiciousLockOn ||
		    CurrentState == EPSRaptorState::SneakAttack)
		{
			TransitionToState(EPSRaptorState::Patrol);
		}
		return;
	}

	const FName Tag = Stimulus.Tag;

	// Permanently ignore FlareActive/FlareDrop noise from any flare already in IgnoredFlares, and COMPLETELY ignore all stimuli during flare inspection.
	if (bIsInspectingFlare)
	{
		return;
	}
	if ((Tag == PSNoiseTags::FlareActive || Tag == PSNoiseTags::FlareDrop) && IsLocationFromIgnoredFlare(Stimulus.StimulusLocation))
	{
		return;
	}

	const bool bIsSurfaceTap = (Tag == PSNoiseTags::SurfaceTap);
	const bool bIsFlareDrop = (Tag == PSNoiseTags::FlareDrop);

	const bool bIsGlassNoise =
		(Tag == PSNoiseTags::FlareBoxBreak) ||
		Tag.ToString().Contains(TEXT("Glass"), ESearchCase::IgnoreCase);

	const bool bIsKnownTag =
		Tag == PSNoiseTags::Footstep ||
		Tag == PSNoiseTags::FlareStrike ||
		Tag == PSNoiseTags::FlareActive ||
		Tag == PSNoiseTags::FlareDrop ||
		Tag == PSNoiseTags::FlareBoxBreak ||
		Tag == PSNoiseTags::DoorDrag ||
		Tag == PSNoiseTags::DoorSlam ||
		Tag == PSNoiseTags::BreakerReset ||
		Tag == PSNoiseTags::ExtractionGrind ||
		bIsSurfaceTap ||
		bIsGlassNoise ||
		Tag == NAME_None;

	if (!bIsKnownTag)
	{
		return;
	}

	const float DistToNoise = GetPawn() ? FVector::Dist(GetPawn()->GetActorLocation(), Stimulus.StimulusLocation) : 0.f;

	// 3-Tier Hearing:
	// Tier 3 (0 m — Silent): Crouched movement emits no footstep alert (ignore Footstep if loudness < 0.22f or player crouched)
	const APSPlayerCharacter* StimulusPlayer = Cast<APSPlayerCharacter>(Actor);
	const APSPlayerCharacter* RefPlayer = StimulusPlayer ? StimulusPlayer : ActivePlayer;
	const bool bPlayerCrouched = RefPlayer && RefPlayer->bIsCrouched;

	if (Tag == PSNoiseTags::Footstep)
	{
		// Loud jump-landings (0.72f) and sprints (1.0f) belong to Tier 1 (20 m); crouched footsteps (< 0.22f or crouched non-landing) are 0 m silent.
		if (Stimulus.Strength < CrouchSilentLoudnessThreshold || (bPlayerCrouched && Stimulus.Strength < 0.65f))
		{
			return;
		}
	}

	// Tier 1 (20 m = 2000 cm): Loud noises (jump/landing, sprinting, broken glass traps, shutters, breakers, extraction, door slams, flares)
	const bool bIsLoudFootstep = (Tag == PSNoiseTags::Footstep) && (Stimulus.Strength >= 0.70f);
	const bool bIsNormalFootstep = (Tag == PSNoiseTags::Footstep) && !bIsLoudFootstep;
	const bool bIsLoudEvent =
		bIsLoudFootstep ||
		bIsGlassNoise ||
		bIsFlareDrop ||
		Tag == PSNoiseTags::FlareBoxBreak ||
		Tag == PSNoiseTags::DoorDrag ||
		Tag == PSNoiseTags::DoorSlam ||
		Tag == PSNoiseTags::BreakerReset ||
		Tag == PSNoiseTags::ExtractionGrind ||
		Tag == PSNoiseTags::FlareStrike ||
		Tag == PSNoiseTags::FlareActive;

	if (bIsSurfaceTap)
	{
		// SurfaceTap uses dynamic range up to 2600 cm (bypassing 2000 cm LoudNoiseHearingRange cap; UAISense_Hearing enforces ReportNoiseEvent MaxRange)
		if (DistToNoise > SurfaceTapHearingRange)
		{
			return;
		}
	}
	else if (bIsNormalFootstep)
	{
		// Tier 2 (10 m = 1000 cm): Normal standing footsteps (alerts raptor even from behind!)
		if (DistToNoise > SensitiveBehindHearingRange)
		{
			return;
		}
	}
	else if (bIsLoudEvent)
	{
		// Tier 1 (20 m = 2000 cm): Loud noises capped at 20 m
		if (DistToNoise > LoudNoiseHearingRange)
		{
			return;
		}
	}
	else if (DistToNoise > LoudNoiseHearingRange)
	{
		return;
	}

	LastNoiseLocation = Stimulus.StimulusLocation;
	LastNoiseTag = Tag;
	if (const UWorld* World = GetWorld())
	{
		LastPlayerHeardTime = World->GetTimeSeconds();
		LastPlayerHeardTag = (Tag != NAME_None) ? Tag.ToString() : TEXT("Noise");
	}

	const bool bCloseMovementAlert = bIsNormalFootstep || (bIsLoudFootstep && DistToNoise <= SensitiveBehindHearingRange);
	const bool bBrokenGlassAlert = bIsGlassNoise && (DistToNoise <= LoudNoiseHearingRange);
	const bool bNearbyDoorDrag = (Tag == PSNoiseTags::DoorDrag) && (DistToNoise <= LoudNoiseHearingRange);

	if (bCloseMovementAlert ||
	    bBrokenGlassAlert ||
	    bIsLoudEvent ||
	    bIsSurfaceTap ||
	    Stimulus.Strength >= 0.85f)
	{
		bZone1GraceBroken = true;
	}

	if (APSPlayerCharacter* Player = Cast<APSPlayerCharacter>(Actor))
	{
		TrackedPlayer = Player;
	}

	// Do not let unrelated noises interrupt an active terrifying Stare-Down
	if (bIsStaringDownPlayer)
	{
		return;
	}

	// SurfaceTap lure handling (up to 4000 cm / 40 m): during Patrol, Search, Investigate, or StalkAmbush,
	// immediately break off and sprint (460 cm/s) to investigate the tapped spot!
	if (bIsSurfaceTap)
	{
		if (CurrentState == EPSRaptorState::Chase)
		{
			if (!bCurrentlySeesPlayer)
			{
				LastKnownPlayerLocation = Stimulus.StimulusLocation;
			}
			return;
		}

		if (CurrentState == EPSRaptorState::Patrol ||
		    CurrentState == EPSRaptorState::Search ||
		    CurrentState == EPSRaptorState::Investigate ||
		    CurrentState == EPSRaptorState::StalkAmbush)
		{
			bInvestigateFastSprint = true;
			if (CurrentState == EPSRaptorState::Investigate)
			{
				bReachedInvestigatePoint = false;
				bDidDoubleBack = false;
				InvestigateScanTimer = 0.f;
				StateElapsedTime = 0.f;
				InvestigateOriginLocation = LastNoiseLocation;
				MoveToLocationSafe(LastNoiseLocation, 65.f);
			}
			else
			{
				TransitionToState(EPSRaptorState::Investigate);
			}

			if (APSRaptorCharacter* Raptor = Cast<APSRaptorCharacter>(GetPawn()))
			{
				Raptor->SetQuadrupedStance(false);
				Raptor->SetCrouchStalking(false);
				if (UCharacterMovementComponent* MoveComp = Raptor->GetCharacterMovement())
				{
					MoveComp->MaxWalkSpeed = SurfaceTapSprintSpeed;
				}
			}
		}
		return;
	}

	// Thrown flare landing/burning noise: ONLY investigate actively LIT flares (ignore unlit or burned-out flares!).
	if (bIsFlareDrop || Tag == PSNoiseTags::FlareActive)
	{
		APSFlareActor* NearbyLitFlare = nullptr;
		if (UWorld* World = GetWorld())
		{
			TArray<AActor*> Flares;
			UGameplayStatics::GetAllActorsOfClass(World, APSFlareActor::StaticClass(), Flares);
			float BestDistSq = FMath::Square(380.f);
			for (AActor* FlareAct : Flares)
			{
				if (APSFlareActor* Flare = Cast<APSFlareActor>(FlareAct))
				{
					if (Flare->IsLit() && !IgnoredFlares.Contains(TWeakObjectPtr<APSFlareActor>(Flare)))
					{
						const float DSq = FVector::DistSquared(Flare->GetActorLocation(), Stimulus.StimulusLocation);
						if (DSq <= BestDistSq)
						{
							BestDistSq = DSq;
							NearbyLitFlare = Flare;
						}
					}
				}
			}
		}

		if (NearbyLitFlare)
		{
			TryDistractByFlare(NearbyLitFlare, NearbyLitFlare->GetActorLocation());
		}
		return;
	}

	// Nearby Hiding Ambush: only when player is actually heard/seen AND NOT separated by a solid wall!
	// NEVER transition directly to Chase without live bCurrentlySeesPlayer Line-of-Sight.
	if (CurrentState != EPSRaptorState::Chase && RefPlayer && GetPawn() && NearbyHidingAmbushCooldown <= 0.f)
	{
		FPSPlayerStealthSnapshot NoisePlayerSnap;
		QueryPlayerStealth(const_cast<APSPlayerCharacter*>(RefPlayer), NoisePlayerSnap);
		const FVector RaptorLoc = GetPawn()->GetActorLocation();
		const FVector PlayerLoc = RefPlayer->GetActorLocation();
		const float DistToPlayer = FVector::Dist(RaptorLoc, PlayerLoc);
		FString RecentTag;
		float RecentAge = 999.f;
		const bool bHeardRecently = HeardPlayerRecently(RecentTag, RecentAge) && (RecentAge <= 5.0f);

		bool bNotBlockedByWall = bCurrentlySeesPlayer;
		if (!bNotBlockedByWall && DistToPlayer <= NearbyHidingAmbushRange)
		{
			if (UWorld* World = GetWorld())
			{
				double PathLen = 0.0;
				if (UNavigationSystemV1::GetPathLength(World, RaptorLoc, PlayerLoc, PathLen) == ENavigationQueryResult::Success &&
				    PathLen <= 1100.0)
				{
					bNotBlockedByWall = true;
				}
			}
		}

		if (DistToPlayer <= NearbyHidingAmbushRange &&
		    (bCurrentlySeesPlayer || bHeardRecently) &&
		    bNotBlockedByWall &&
		    (NoisePlayerSnap.bIsCrouched || NoisePlayerSnap.bIsHidden) &&
		    !IsPlayerLookingAtRaptor(RefPlayer, 65.f))
		{
			LastKnownPlayerLocation = bCurrentlySeesPlayer ? PlayerLoc : Stimulus.StimulusLocation;
			LastKnownPlayerVelocity = bCurrentlySeesPlayer ? RefPlayer->GetVelocity() : FVector::ZeroVector;
			if (bCurrentlySeesPlayer && FMath::FRand() < 0.20f)
			{
				if (APSRaptorCharacter* Raptor = Cast<APSRaptorCharacter>(GetPawn()))
				{
					Raptor->TriggerSneakAmbushHiss();
				}
				NearbyHidingAmbushCooldown = 65.f;
				PatrolCornerCampCooldown = FMath::Max(PatrolCornerCampCooldown, 60.f);
				bSkipNextChaseTelegraph = true;
				TransitionToState(EPSRaptorState::Chase);
			}
			else if (!(CurrentState == EPSRaptorState::StalkAmbush && bNearbyHidingAmbushCamp))
			{
				NearbyHidingAmbushCooldown = 65.f;
				PatrolCornerCampCooldown = FMath::Max(PatrolCornerCampCooldown, 60.f);
				bPendingNearbyHidingCamp = true;
				TransitionToState(EPSRaptorState::StalkAmbush);
			}
			return;
		}
	}

	// During Chase, SneakAttack, or StalkAmbush, NEVER let unrelated noises pull the raptor into Investigate!
	// During out-of-LOS Chase, NEVER silently track crouched/silent player positions; only loud non-footstep events
	// or loud standing sprint/landing footsteps (>= 0.70) may update LastKnownPlayerLocation.
	if (CurrentState == EPSRaptorState::Chase)
	{
		if (!bCurrentlySeesPlayer)
		{
			const bool bCrouchedFootstep = (Tag == PSNoiseTags::Footstep) && bPlayerCrouched;
			const bool bAllowedOutOfLosUpdate = bIsLoudEvent && !bCrouchedFootstep && (Tag != NAME_None);
			if (bAllowedOutOfLosUpdate)
			{
				LastKnownPlayerLocation = Stimulus.StimulusLocation;
			}
		}
		return;
	}

	if (CurrentState == EPSRaptorState::SneakAttack)
	{
		if (!bCurrentlySeesPlayer)
		{
			LastKnownPlayerLocation = Stimulus.StimulusLocation;
		}
		return;
	}

	if (CurrentState == EPSRaptorState::StalkAmbush)
	{
		if (bIsBentDownCamping && bCurrentlySeesPlayer &&
		    (Tag == PSNoiseTags::DoorSlam || Tag == PSNoiseTags::FlareStrike || Tag == PSNoiseTags::FlareBoxBreak))
		{
			bSkipNextChaseTelegraph = true;
			TransitionToState(EPSRaptorState::Chase);
		}
		return;
	}

	// During SuspiciousLockOn, any close movement, glass crunch, loud sound, or nearby door drag breaks stealth immediately
	if (CurrentState == EPSRaptorState::SuspiciousLockOn)
	{
		const bool bCloseDoorDrag = (Tag == PSNoiseTags::DoorDrag) && (DistToNoise <= LockOnDoorEscalateRange);
		if (bCloseMovementAlert ||
		    bBrokenGlassAlert ||
		    bIsLoudFootstep ||
		    Tag == PSNoiseTags::FlareStrike ||
		    Tag == PSNoiseTags::DoorSlam ||
		    Tag == PSNoiseTags::FlareBoxBreak ||
		    bCloseDoorDrag ||
		    Stimulus.Strength >= 0.75f)
		{
			bSkipNextChaseTelegraph = true;
			TransitionToState(EPSRaptorState::Chase);
		}
		return;
	}

	// Tier 2 (10 m standing footsteps) & Tier 1 (20 m loud noises) immediately alert the Indoraptor to investigate.
	if (bCloseMovementAlert || bBrokenGlassAlert || bNearbyDoorDrag || bIsLoudEvent)
	{
		if (CurrentState == EPSRaptorState::Investigate)
		{
			bReachedInvestigatePoint = false;
			InvestigateOriginLocation = LastNoiseLocation;
			MoveToLocationSafe(LastNoiseLocation, 65.f);
		}
		else
		{
			TransitionToState(EPSRaptorState::Investigate);
		}
		return;
	}

	TransitionToState(EPSRaptorState::Investigate);
}

void APSRaptorAIController::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (bShowcasePaused)
	{
		return;
	}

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
	GlassBarrierCooldownTimer = FMath::Max(0.f, GlassBarrierCooldownTimer - DeltaTime);
	SuspiciousDismissCooldown = FMath::Max(0.f, SuspiciousDismissCooldown - DeltaTime);
	NearbyHidingAmbushCooldown = FMath::Max(0.f, NearbyHidingAmbushCooldown - DeltaTime);
	if (!bPatrolCornerCamp && !bIsStaringDownPlayer)
	{
		PatrolCornerCampCooldown = FMath::Max(0.f, PatrolCornerCampCooldown - DeltaTime);
	}

	// Check for ANY thrown flare (lit or unlit) within 1400 cm: 70% Curious inspection for 5-10s completely ignoring player!
	CheckNearbyFlares();
	if (bIsInspectingFlare)
	{
		TickFlareDistraction(DeltaTime, Raptor);
		return;
	}

	// Continuous sight/stealth evaluation on the player
	if (!TrackedPlayer.IsValid())
	{
		TrackedPlayer = UGameplayStatics::GetPlayerPawn(GetWorld(), 0);
	}

	if (AActor* Player = TrackedPlayer.Get())
	{
		bool bPlayerGhostInvisible = false;
		if (const APSPlayerCharacter* PlayerChar = Cast<APSPlayerCharacter>(Player))
		{
			if (PlayerChar->IsGhostModeInvisible())
			{
				bPlayerGhostInvisible = true;
				bCurrentlySeesPlayer = false;
				if (CurrentState == EPSRaptorState::Chase ||
				    CurrentState == EPSRaptorState::SuspiciousLockOn ||
				    CurrentState == EPSRaptorState::SneakAttack)
				{
					TransitionToState(EPSRaptorState::Patrol);
				}
			}
		}

		if (!bPlayerGhostInvisible)
		{
			FPSPlayerStealthSnapshot Snapshot;
			QueryPlayerStealth(Player, Snapshot);

			float Dist = 0.f;
			AActor* BlockingGlassActor = nullptr;
			FVector GlassHitLocation = FVector::ZeroVector;
			const bool bCanSeeNow = EvaluateSightDetection(Player, Snapshot, Dist, BlockingGlassActor, GlassHitLocation);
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

				OnPlayerSpotted(Player, Snapshot, Dist, BlockingGlassActor, GlassHitLocation);
			}
			else if (CurrentState != EPSRaptorState::Chase && CurrentState != EPSRaptorState::SneakAttack)
			{
				// Helper: verify unobstructed ECC_Visibility LOS OR short walkable NavMesh path (<= 1100 cm)
				// so the raptor NEVER detects or rushes a player through a solid tunnel wall!
				auto HasUnobstructedOrShortNavPath = [this, Raptor, Player]() -> bool
				{
					if (bCurrentlySeesPlayer)
					{
						return true;
					}
					if (!Raptor || !Player)
					{
						return false;
					}
					UWorld* World = GetWorld();
					if (!World)
					{
						return false;
					}
					const FVector StartEye = Raptor->GetActorLocation() + FVector(0.f, 0.f, 90.f);
					const FVector EndEye = Player->GetActorLocation() + FVector(0.f, 0.f, 60.f);
					FHitResult LosHit;
					FCollisionQueryParams LosParams(SCENE_QUERY_STAT(RaptorBehindHearLOS), false, Raptor);
					LosParams.AddIgnoredActor(Player);
					if (!World->LineTraceSingleByChannel(LosHit, StartEye, EndEye, ECC_Visibility, LosParams))
					{
						return true;
					}
					double PathLen = 0.0;
					if (UNavigationSystemV1::GetPathLength(World, Raptor->GetActorLocation(), Player->GetActorLocation(), PathLen) == ENavigationQueryResult::Success &&
					    PathLen <= 1100.0)
					{
						return true;
					}
					return false;
				};

				// Nearby Hiding Ambush: REQUIRE actual Line-of-Sight OR recent heard noise (<= 5.0s) AND no solid wall between them!
				FString RecentHeardTag;
				float RecentHeardAge = 999.f;
				const bool bHeardRecentlyForAmbush = HeardPlayerRecently(RecentHeardTag, RecentHeardAge) && (RecentHeardAge <= 5.0f);
				if (NearbyHidingAmbushCooldown <= 0.f &&
				    (bCurrentlySeesPlayer || bHeardRecentlyForAmbush) &&
				    Dist <= NearbyHidingAmbushRange &&
				    (Snapshot.bIsCrouched || Snapshot.bIsHidden) &&
				    !IsPlayerLookingAtRaptor(Player, 65.f) &&
				    (CurrentState == EPSRaptorState::Patrol || CurrentState == EPSRaptorState::Investigate) &&
				    HasUnobstructedOrShortNavPath())
				{
					NearbyHidingAmbushCooldown = 65.f;
					PatrolCornerCampCooldown = FMath::Max(PatrolCornerCampCooldown, 60.f);
					LastKnownPlayerLocation = bCurrentlySeesPlayer ? Player->GetActorLocation() : LastNoiseLocation;
					LastKnownPlayerVelocity = bCurrentlySeesPlayer ? Player->GetVelocity() : FVector::ZeroVector;
					bPendingNearbyHidingCamp = true;
					TransitionToState(EPSRaptorState::StalkAmbush);
				}

				// Sensitive directional hearing fallback (Tier 2 = 10 m): standing movement within 1000 cm
				// ONLY when unobstructed LOS OR walkable NavMesh path <= 1100 cm (NEVER through solid walls!);
				// crouched movement (Tier 3 = 0 m) is completely silent!
				BehindMovementCheckTimer -= DeltaTime;
				if (BehindMovementCheckTimer <= 0.f)
				{
					BehindMovementCheckTimer = 0.25f;
					if (!Snapshot.bIsHidden && !Snapshot.bIsCrouched && Snapshot.MoveSpeed > StillnessMaxMoveSpeed &&
					    Dist <= SensitiveBehindHearingRange && HasUnobstructedOrShortNavPath())
					{
						bZone1GraceBroken = true;
						LastNoiseLocation = Player->GetActorLocation();
						LastNoiseTag = PSNoiseTags::Footstep;
						if (const UWorld* World = GetWorld())
						{
							LastPlayerHeardTime = World->GetTimeSeconds();
							LastPlayerHeardTag = TEXT("Footstep");
						}
						if (CurrentState == EPSRaptorState::SuspiciousLockOn && bCurrentlySeesPlayer)
						{
							bSkipNextChaseTelegraph = true;
							TransitionToState(EPSRaptorState::Chase);
						}
						else if (CurrentState == EPSRaptorState::Investigate)
						{
							bReachedInvestigatePoint = false;
							InvestigateOriginLocation = LastNoiseLocation;
							MoveToLocationSafe(LastNoiseLocation, 65.f);
						}
						else if (CurrentState != EPSRaptorState::StalkAmbush || !bIsBentDownCamping)
						{
							TransitionToState(EPSRaptorState::Investigate);
						}
					}
				}
			}
		}
	}

	// Active 3-5s terrifying Stare-Down sub-state (holds bent-down glare on player, then erupts with Raptor_Screech -> Chase)
	if (bIsStaringDownPlayer)
	{
		TickStareDown(DeltaTime, Raptor);
		return;
	}

	// Smart Door Traversal: push open hinged lab doors, unbarricaded slam doors, and blocking sliding glass doors during Patrol
	CheckAndPushNearbyDoors(DeltaTime);

	// Ambient horror audio cues during Patrol/Search (rare roars + occasional distant glass-knock/shatter)
	UpdateAmbientHorrorCues(DeltaTime, Raptor);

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
	case EPSRaptorState::SneakAttack:
		TickSneakAttack(DeltaTime);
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

	// Patrol 60% corner/entrance bent-down camping (holds 10.0s facing down corridor/doorway)
	if (bPatrolCornerCamp)
	{
		StopMovement();
		FaceLocationSmooth(PatrolCornerCampLookTarget, DeltaTime, 6.f);
		Raptor->SetQuadrupedStance(true);
		Raptor->SetCrouchStalking(true);
		Raptor->SetBentDownCamp(true, PatrolCornerCampLookTarget, /*bSilent=*/true);

		PatrolCornerCampTimer -= DeltaTime;
		if (PatrolCornerCampTimer <= 0.f)
		{
			bPatrolCornerCamp = false;
			bIsBentDownCamping = false;
			PatrolCornerCampTimer = 0.f;
			PatrolCornerCampCooldown = FMath::FRandRange(60.0f, 75.0f);
			NearbyHidingAmbushCooldown = FMath::Max(NearbyHidingAmbushCooldown, 60.0f);
			Raptor->SetBentDownCamp(false, FVector::ZeroVector);
			// Force move to a distant patrol waypoint (>= 2000 cm away) so it can never loop-camp the same area
			LeaveToDistantZonePatrol(Raptor->GetActorLocation(), 2000.f);
		}
		return;
	}

	// Organic pause-and-look-around tall bipedal stand-up scan (2.5-3.5s)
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
			bPatrolStandingUpScan = false;
			PatrolPauseTimer = 0.f;
			PatrolStandUpScanTimer = FMath::FRandRange(14.f, 24.f);
			Raptor->SetTargetHeadScanYaw(0.f);
			Raptor->SetTargetHeadTilt(0.f);
			Raptor->SetQuadrupedStance(true);
			AdvancePatrolWaypoint(false);
		}
		return;
	}

	// Periodic mid-patrol tall bipedal stand-up scan every 14-24s
	PatrolStandUpScanTimer -= DeltaTime;
	if (PatrolStandUpScanTimer <= 0.f)
	{
		PatrolStandUpScanTimer = FMath::FRandRange(14.f, 24.f);
		StartPatrolLookAroundPause();
		return;
	}

	// Check if we reached our current patrol waypoint
	if (PatrolWaypoints.IsValidIndex(CurrentWaypointIndex) && PatrolWaypoints[CurrentWaypointIndex])
	{
		const float Dist2D = FVector::Dist2D(Raptor->GetActorLocation(), PatrolWaypoints[CurrentWaypointIndex]->GetActorLocation());
		if (Dist2D < 130.f)
		{
			bLeavingToDistantZone = false;
			RecordVisitedWaypoint(CurrentWaypointIndex);
			if (PatrolCornerCampCooldown <= 0.f && FMath::FRand() < PatrolCornerCampChance)
			{
				StartPatrolCornerCamp(Raptor);
			}
			else if (FMath::FRand() < PatrolPauseChance)
			{
				StartPatrolLookAroundPause();
			}
			else
			{
				AdvancePatrolWaypoint(false);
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
				PatrolCurrentSpeed = 182.f;
				const float ClampedSpeed = FMath::Clamp(PatrolCurrentSpeed, PatrolMinSpeed, PatrolMaxSpeed);
				Raptor->SetCurrentPatrolSpeed(ClampedSpeed);
				if (UCharacterMovementComponent* MoveComp = Raptor->GetCharacterMovement())
				{
					MoveComp->MaxWalkSpeed = ClampedSpeed;
				}
			}
		}
		else
		{
			PatrolNextBurstCheckTimer -= DeltaTime;
			if (PatrolNextBurstCheckTimer <= 0.f)
			{
				PatrolNextBurstCheckTimer = FMath::FRandRange(4.5f, 8.5f);
				if (FMath::FRand() < 0.30f)
				{
					ApplyOrganicPatrolSpeed(true);
					// 45% chance to abruptly turn around / dash toward another corridor/waypoint during a sudden burst
					if (FMath::FRand() < 0.45f)
					{
						AdvancePatrolWaypoint(/*bKeepCurrentBurstSpeed=*/true);
					}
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

	FPSPlayerStealthSnapshot Snapshot;
	QueryPlayerStealth(Player, Snapshot);

	const float Dist = FVector::Dist(Raptor->GetActorLocation(), Player->GetActorLocation());

	// Any player movement, mouse look, or leaving darkness immediately erupts into Chase
	const bool bPlayerMoved =
		Snapshot.MoveSpeed >= StillnessMaxMoveSpeed ||
		FVector::Dist(Player->GetActorLocation(), LockOnPlayerAnchorPos) > 20.f ||
		Snapshot.RecentMouseDelta > StillnessMaxMouseDelta;

	if (Snapshot.IlluminationScore >= DeepShadowIlluminationThreshold || bPlayerMoved || Dist <= LockOnMinDistance)
	{
		Raptor->SetTargetHeadTilt(0.f);
		bCuriousApproachPhase = false;
		bSkipNextChaseTelegraph = true;
		TransitionToState(EPSRaptorState::Chase);
		return;
	}

	// Phase B (50% outcome after 10s stillness): 4-legged slow patrol approaching directly toward player -> Chase at <= 500 cm (5 m)
	if (bCuriousApproachPhase)
	{
		Raptor->SetQuadrupedStance(true);
		Raptor->SetTargetHeadTilt(0.f);
		if (UCharacterMovementComponent* MoveComp = Raptor->GetCharacterMovement())
		{
			MoveComp->MaxWalkSpeed = 182.f;
		}

		if (bCurrentlySeesPlayer)
		{
			CuriousApproachLostSightTimer = 0.f;
			LastKnownPlayerLocation = Player->GetActorLocation();
		}
		else
		{
			CuriousApproachLostSightTimer += DeltaTime;
			if (CuriousApproachLostSightTimer >= 5.0f)
			{
				bCuriousApproachPhase = false;
				TransitionToState(EPSRaptorState::Search);
				return;
			}
		}

		CuriousApproachRepathTimer -= DeltaTime;
		if (CuriousApproachRepathTimer <= 0.f || GetMoveStatus() == EPathFollowingStatus::Idle)
		{
			CuriousApproachRepathTimer = 0.45f;
			MoveToLocationSafe(Player->GetActorLocation(), 60.f);
		}
		return;
	}

	// Phase A (0-10.0s): Darkness Curious stillness test (head tilt, staring at player)
	LockOnTimer += DeltaTime;
	StopMovement();
	FaceLocationSmooth(Player->GetActorLocation(), DeltaTime, 7.f);
	// Let PSRaptorCharacter's smooth bi-directional Curious head-tilt state machine (+/-28-32 deg, 2.5-3.5s hold) drive roll smoothly!

	if (LockOnTimer >= LockOnDuration)
	{
		Raptor->SetTargetHeadTilt(0.f);
		if (FMath::FRand() < 0.50f)
		{
			// 50%: Disappointed Head Shake + 8s dismiss cooldown + run away in opposite direction at fast speed
			SuspiciousDismissCooldown = CuriousDismissCooldownDuration;
			Raptor->TriggerDisappointedHeadShake();
			LeaveToDistantZonePatrol(Player->GetActorLocation(), 2000.f, 506.f, /*bPreferOppositeFromPlayer=*/true);
		}
		else
		{
			// 50%: Drop to 4-legged slow patrol approaching directly toward player until <= 5m (or movement) -> Chase
			bCuriousApproachPhase = true;
			CuriousApproachLostSightTimer = 0.f;
			CuriousApproachRepathTimer = 0.f;
			Raptor->SetQuadrupedStance(true);
			if (UCharacterMovementComponent* MoveComp = Raptor->GetCharacterMovement())
			{
				MoveComp->MaxWalkSpeed = 182.f;
			}
			MoveToLocationSafe(Player->GetActorLocation(), 60.f);
		}
	}
}

void APSRaptorAIController::TickStalkAmbush(float DeltaTime)
{
	APSRaptorCharacter* Raptor = Cast<APSRaptorCharacter>(GetPawn());
	if (!Raptor)
	{
		return;
	}

	// 1. Post-Search 50% Bend-Down Camp: move to vantage (550-1100 cm), hold Bend-Down Camp for 20-30s,
	//    then Disappointed Head Shake and leave to distant zone (>= 2500 cm)
	if (bPostSearchBendDownCamp)
	{
		if (!bReachedAmbushSpot)
		{
			const float Dist2D = FVector::Dist2D(Raptor->GetActorLocation(), AmbushLocation);
			if (Dist2D < 140.f || GetMoveStatus() == EPathFollowingStatus::Idle || StateElapsedTime > 10.f)
			{
				bReachedAmbushSpot = true;
				bIsBentDownCamping = true;
				AmbushCampElapsed = 0.f;
				StopMovement();
				Raptor->SetQuadrupedStance(true);
				Raptor->SetCrouchStalking(true);
				Raptor->SetBentDownCamp(true, LastKnownPlayerLocation, /*bSilent=*/true);
			}
			return;
		}

		AmbushCampElapsed += DeltaTime;
		StopMovement();
		Raptor->SetBentDownCamp(true, LastKnownPlayerLocation, /*bSilent=*/true);
		FaceLocationSmooth(LastKnownPlayerLocation, DeltaTime, 6.f);

		if (AmbushCampElapsed >= AmbushCampDuration)
		{
			UE_LOG(LogTemp, Log, TEXT("[RaptorAI] Post-Search Bend-Down Camp (%.1fs) finished without visual -> Disappointed Head Shake -> Leave to distant zone (>= 2500 cm)"),
				AmbushCampDuration);
			Raptor->SetBentDownCamp(false, FVector::ZeroVector);
			bIsBentDownCamping = false;
			bPostSearchBendDownCamp = false;
			Raptor->SetQuadrupedStance(false);
			Raptor->TriggerDisappointedHeadShake();
			LeaveToDistantZonePatrol(LastKnownPlayerLocation, 2500.f);
		}
		return;
	}

	// 2. Unseen Patrol Spot Silent Bend-Down Ambush: move to vantage (450-900 cm), watch player silently until
	//    player steps out or turns around (IsPlayerLookingAtRaptor(Player, 65.f)) -> pounce!
	if (bUnseenPatrolAmbushCamp)
	{
		AActor* Player = TrackedPlayer.Get();
		if (Player && bCurrentlySeesPlayer)
		{
			LastKnownPlayerLocation = Player->GetActorLocation();
			LastKnownPlayerVelocity = Player->GetVelocity();
		}

		// Check pounce trigger even while moving to vantage if player spots the dino or gets point-blank
		if (Player && bCurrentlySeesPlayer)
		{
			FPSPlayerStealthSnapshot Snap;
			QueryPlayerStealth(Player, Snap);
			const float DistToPlayer = FVector::Dist(Raptor->GetActorLocation(), Player->GetActorLocation());
			const bool bPlayerLooksAtDino = IsPlayerLookingAtRaptor(Player, 65.f);
			const bool bPlayerSteppedOutFast = (Snap.MoveSpeed > 240.f && !Snap.bIsCrouched);
			if (bPlayerLooksAtDino || DistToPlayer <= PointBlankChaseRange || bPlayerSteppedOutFast)
			{
				Raptor->SetBentDownCamp(false, FVector::ZeroVector);
				bIsBentDownCamping = false;
				bUnseenPatrolAmbushCamp = false;
				Raptor->TriggerSneakAmbushHiss();
				Raptor->SetQuadrupedStance(false);
				Raptor->SetCrouchStalking(false);
				bSkipNextChaseTelegraph = true;
				TransitionToState(EPSRaptorState::Chase);
				return;
			}
		}

		if (!bReachedAmbushSpot)
		{
			const float Dist2D = FVector::Dist2D(Raptor->GetActorLocation(), AmbushLocation);
			if (Dist2D < 140.f || GetMoveStatus() == EPathFollowingStatus::Idle || StateElapsedTime > 8.f)
			{
				bReachedAmbushSpot = true;
				bIsBentDownCamping = true;
				AmbushCampElapsed = 0.f;
				StopMovement();
				Raptor->SetQuadrupedStance(true);
				Raptor->SetCrouchStalking(true);
				Raptor->SetBentDownCamp(true, LastKnownPlayerLocation, /*bSilent=*/true);
			}
			return;
		}

		AmbushCampElapsed += DeltaTime;
		StopMovement();
		Raptor->SetBentDownCamp(true, LastKnownPlayerLocation, /*bSilent=*/true);
		FaceLocationSmooth(LastKnownPlayerLocation, DeltaTime, 7.f);

		if (AmbushCampElapsed >= AmbushCampDuration)
		{
			Raptor->SetBentDownCamp(false, FVector::ZeroVector);
			bIsBentDownCamping = false;
			bUnseenPatrolAmbushCamp = false;
			Raptor->SetQuadrupedStance(false);
			Raptor->TriggerDisappointedHeadShake();
			LeaveToDistantZonePatrol(LastKnownPlayerLocation, 2500.f);
		}
		return;
	}

	// 3. Nearby Hiding Ambush (<= 500 cm): silently bend-down camp watching hiding spot for 20-30s,
	//    ready to jumpscare-attack if player steps out, then leave to distant zone!
	if (bNearbyHidingAmbushCamp)
	{
		AActor* Player = TrackedPlayer.Get();
		if (Player && bCurrentlySeesPlayer)
		{
			FPSPlayerStealthSnapshot Snap;
			QueryPlayerStealth(Player, Snap);
			if (!Snap.bIsHidden)
			{
				LastKnownPlayerLocation = Player->GetActorLocation();
				LastKnownPlayerVelocity = Player->GetVelocity();
				Raptor->SetBentDownCamp(false, FVector::ZeroVector);
				bIsBentDownCamping = false;
				bNearbyHidingAmbushCamp = false;
				NearbyHidingAmbushCooldown = FMath::Max(NearbyHidingAmbushCooldown, 65.0f);
				PatrolCornerCampCooldown = FMath::Max(PatrolCornerCampCooldown, 60.0f);
				Raptor->TriggerSneakAmbushHiss();
				Raptor->SetQuadrupedStance(false);
				Raptor->SetCrouchStalking(false);
				bSkipNextChaseTelegraph = true;
				TransitionToState(EPSRaptorState::Chase);
				return;
			}
		}

		AmbushCampElapsed += DeltaTime;
		StopMovement();
		Raptor->SetBentDownCamp(true, LastKnownPlayerLocation, /*bSilent=*/true);
		FaceLocationSmooth(LastKnownPlayerLocation, DeltaTime, 7.f);

		if (AmbushCampElapsed >= AmbushCampDuration)
		{
			Raptor->SetBentDownCamp(false, FVector::ZeroVector);
			bIsBentDownCamping = false;
			bNearbyHidingAmbushCamp = false;
			NearbyHidingAmbushCooldown = FMath::FRandRange(65.0f, 80.0f);
			PatrolCornerCampCooldown = FMath::Max(PatrolCornerCampCooldown, 60.0f);
			Raptor->SetQuadrupedStance(false);
			Raptor->TriggerDisappointedHeadShake();
			LeaveToDistantZonePatrol(LastKnownPlayerLocation, 2500.f);
		}
		return;
	}

	// Hard overall safety cap so standard StalkAmbush can never stall the game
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
			bIsBentDownCamping = true;
			AmbushCampElapsed = 0.f;
			AmbushCampDuration = AmbushLockOnDuration;
			StopMovement();
			Raptor->SetQuadrupedStance(true);
			Raptor->SetCrouchStalking(true);
			Raptor->SetBentDownCamp(true, LastNoiseLocation);
		}
		return;
	}

	AmbushCampElapsed += DeltaTime;
	StopMovement();

	AActor* Player = TrackedPlayer.Get();
	const FVector LookTarget = (Player && bCurrentlySeesPlayer)
		? Player->GetActorLocation()
		: (LastKnownPlayerLocation.IsNearlyZero() ? LastNoiseLocation : LastKnownPlayerLocation);

	Raptor->SetBentDownCamp(true, LookTarget);
	FaceLocationSmooth(LookTarget, DeltaTime, 8.f);

	if (bIsBentDownCamping && Player)
	{
		const FVector RaptorLoc = Raptor->GetActorLocation();
		const FVector PlayerLoc = Player->GetActorLocation();
		const float Dist = FVector::Dist(RaptorLoc, PlayerLoc);

		if (bCurrentlySeesPlayer)
		{
			AmbushLostSightTimer = 0.f;
			LastKnownPlayerLocation = PlayerLoc;
			LastKnownPlayerVelocity = Player->GetVelocity();
		}
		else
		{
			AmbushLostSightTimer += DeltaTime;
		}

		// Hold Bend-Down Ambush Lock-On (closed mouth, eyes locked on player) for 2.0s (or snap early if player closes to <= 450 cm),
		// then explode into full-speed 2-legged Chase (435 cm/s, bSkipNextChaseTelegraph = true)!
		if (AmbushCampElapsed >= AmbushCampDuration || (bCurrentlySeesPlayer && Dist <= PointBlankChaseRange))
		{
			Raptor->SetBentDownCamp(false, FVector::ZeroVector);
			bIsBentDownCamping = false;
			Raptor->SetQuadrupedStance(false);
			Raptor->SetCrouchStalking(false);
			bSkipNextChaseTelegraph = true;
			TransitionToState(EPSRaptorState::Chase);
			return;
		}
	}
	else if (AmbushCampElapsed >= AmbushCampDuration)
	{
		Raptor->SetBentDownCamp(false, FVector::ZeroVector);
		bIsBentDownCamping = false;
		if (LastKnownPlayerLocation.IsNearlyZero())
		{
			LastKnownPlayerLocation = LastNoiseLocation;
		}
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

	// 0.35s chase wind-up telegraph: hold ground, turn to face player (or LastKnown if LOS lost), then burst into sprint
	if (ChaseTelegraphTimer > 0.f)
	{
		ChaseTelegraphTimer = FMath::Max(0.f, ChaseTelegraphTimer - DeltaTime);
		if (bCurrentlySeesPlayer)
		{
			FaceLocationSmooth(Player->GetActorLocation(), DeltaTime, 10.f);
			LastKnownPlayerLocation = Player->GetActorLocation();
			LastKnownPlayerVelocity = Player->GetVelocity();
		}
		else
		{
			FaceLocationSmooth(LastKnownPlayerLocation, DeltaTime, 10.f);
		}

		if (ChaseTelegraphTimer > 0.f)
		{
			StopMovement();
			return;
		}

		// Telegraph finished: immediately restore full-speed 2-legged ChaseSpeed without waiting a tick!
		Raptor->SetChaseTelegraphing(false);
		Raptor->SetQuadrupedStance(false);
		Raptor->SetCrouchStalking(false);
		Raptor->SetMovementSpeedForState(EPSRaptorState::Chase);
		if (UCharacterMovementComponent* MoveComp = Raptor->GetCharacterMovement())
		{
			MoveComp->MaxWalkSpeed = Raptor->ChaseSpeed;
		}
		ChaseRepathTimer = 0.f;
		const EPathFollowingRequestResult::Type TelegraphMoveResult = bCurrentlySeesPlayer
			? MoveToActorSafe(Player, 65.f)
			: MoveToLocationSafe(LastKnownPlayerLocation, 65.f);
		bChaseMoveFailed = (TelegraphMoveResult == EPathFollowingRequestResult::Failed);
		ChaseRepathTimer = ChaseRepathInterval;
	}

	// Gaze-Triggered Chase Speed (+50% when player looks directly at the charging raptor with clear LOS: 528 -> 792 cm/s)
	Raptor->SetQuadrupedStance(false);
	Raptor->SetCrouchStalking(false);
	const bool bLookingAtRaptor = IsPlayerLookingDirectlyAtRaptor(Raptor, Player);
	bIsGazeBoostedChase = bLookingAtRaptor;
	Raptor->SetGazeBoostedChase(bLookingAtRaptor);
	if (GlassBarrierPhase != EGlassBarrierPhase::TestingGlass)
	{
		if (UCharacterMovementComponent* MoveComp = Raptor->GetCharacterMovement())
		{
			const float TargetChaseSpeed = bLookingAtRaptor ? (Raptor->ChaseSpeed * 1.5f) : Raptor->ChaseSpeed;
			if (!FMath::IsNearlyEqual(MoveComp->MaxWalkSpeed, TargetChaseSpeed, 1.f))
			{
				MoveComp->MaxWalkSpeed = TargetChaseSpeed;
			}
		}
	}

	// Escape Valve 1: Check for closed/slammed APSSlamDoor blocking pursuit
	if (CheckBlockingSlamDoor(DeltaTime))
	{
		return;
	}

	// Glass-Door / Observation-Glass Barrier Test & Smart Flank Reroute
	if (TickGlassBarrierReroute(Raptor, Player, DeltaTime))
	{
		return;
	}

	// Track LOS breaks during Chase: the instant bCurrentlySeesPlayer flips true -> false,
	// immediately sever MoveToActor live tracking and commit strictly to LastKnownPlayerLocation!
	bool bJustLostSight = false;
	if (bCurrentlySeesPlayer)
	{
		ChaseContinuousSightTime += DeltaTime;
		bPrevChaseSawPlayer = true;
	}
	else if (bPrevChaseSawPlayer)
	{
		if (ChaseContinuousSightTime >= 0.4f)
		{
			++ChaseLostSightCount;
		}
		bPrevChaseSawPlayer = false;
		ChaseContinuousSightTime = 0.f;
		bJustLostSight = true;

		const float DistToLastKnown = FVector::Dist2D(Raptor->GetActorLocation(), LastKnownPlayerLocation);
		UE_LOG(LogTemp, Log, TEXT("[RaptorAI] Chase LOS Lost -> Sprinting strictly to LastKnown (%.0f, %.0f, %.0f) [Dist2D: %.0f cm]"),
			LastKnownPlayerLocation.X, LastKnownPlayerLocation.Y, LastKnownPlayerLocation.Z, DistToLastKnown);
		const EPathFollowingRequestResult::Type MoveResult = MoveToLocationSafe(LastKnownPlayerLocation, 65.f);
		bChaseMoveFailed = (MoveResult == EPathFollowingRequestResult::Failed);
		ChaseRepathTimer = ChaseRepathInterval;
	}

	FPSPlayerStealthSnapshot Snapshot;
	QueryPlayerStealth(Player, Snapshot);

	// Escape Valve 3: Check hiding spot entry
	if (Snapshot.bIsHidden)
	{
		if (!bCurrentlySeesPlayer && !bSawPlayerEnterHide)
		{
			// Player broke LOS and hid unseen -> sprint strictly to LastKnownPlayerLocation (Dist2D < 160 cm), then enter Search!
			LostSightTimer += DeltaTime;
			ChaseRepathTimer -= DeltaTime;
			const float DistToLastKnown = FVector::Dist2D(Raptor->GetActorLocation(), LastKnownPlayerLocation);
			if (DistToLastKnown < 160.f || LostSightTimer >= ChaseUnreachableTimeout)
			{
				UE_LOG(LogTemp, Log, TEXT("[RaptorAI] Chase LOS Lost -> Reached LastKnown (Dist2D: %.0f cm, %.1fs) -> Search"),
					DistToLastKnown, LostSightTimer);
				TransitionToState(EPSRaptorState::Search);
				return;
			}
			if (!bJustLostSight && (ChaseRepathTimer <= 0.f || GetMoveStatus() == EPathFollowingStatus::Idle))
			{
				const EPathFollowingRequestResult::Type MoveResult = MoveToLocationSafe(LastKnownPlayerLocation, 65.f);
				bChaseMoveFailed = (MoveResult == EPathFollowingRequestResult::Failed);
				ChaseRepathTimer = ChaseRepathInterval;
			}
			if ((bChaseMoveFailed || GetMoveStatus() == EPathFollowingStatus::Idle) && DistToLastKnown >= 100.f)
			{
				const FVector Dir2D = (LastKnownPlayerLocation - Raptor->GetActorLocation()).GetSafeNormal2D();
				if (!Dir2D.IsNearlyZero())
				{
					Raptor->AddMovementInput(Dir2D, 1.0f);
					FaceLocationSmooth(LastKnownPlayerLocation, DeltaTime, 10.f);
				}
			}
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

		const float DistToLastKnown = FVector::Dist2D(Raptor->GetActorLocation(), LastKnownPlayerLocation);
		if (DistToLastKnown < 160.f || LostSightTimer >= ChaseUnreachableTimeout)
		{
			UE_LOG(LogTemp, Log, TEXT("[RaptorAI] Chase LOS Lost -> Reached LastKnown (Dist2D: %.0f cm, %.1fs) -> Search"),
				DistToLastKnown, LostSightTimer);
			TransitionToState(EPSRaptorState::Search);
			return;
		}

		if (!bJustLostSight && (ChaseRepathTimer <= 0.f || GetMoveStatus() == EPathFollowingStatus::Idle))
		{
			const EPathFollowingRequestResult::Type MoveResult = MoveToLocationSafe(LastKnownPlayerLocation, 65.f);
			bChaseMoveFailed = (MoveResult == EPathFollowingRequestResult::Failed);
			ChaseRepathTimer = ChaseRepathInterval;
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

	// Slow local patrol investigation for 20.0-30.0 seconds -> 50% Bend-Down Camp / 50% Leave Zone
	if (SearchSweepPoints.Num() == 0 || StateElapsedTime >= SearchDuration)
	{
		Raptor->SetTargetHeadScanYaw(0.f);
		Raptor->SetTargetHeadTilt(0.f);
		Raptor->SetQuadrupedStance(true);

		if (FMath::FRand() < 0.70f)
		{
			// 70%: Move back into nearby dim/vantage spot (550-1100 cm) & hold Bend-Down Camp for 20-30s, then Disappointed Head Shake & leave
			UE_LOG(LogTemp, Log, TEXT("[RaptorAI] Search (%.1fs) -> Roll: Camp 70%% (vantage 550-1100 cm, hold 20-30s)"), SearchDuration);
			bPendingPostSearchCamp = true;
			TransitionToState(EPSRaptorState::StalkAmbush);
		}
		else
		{
			// 30%: Disappointed Head Shake & leave immediately to a distant patrol waypoint in a different zone/wing (Dist2D >= 2500 cm)
			UE_LOG(LogTemp, Log, TEXT("[RaptorAI] Search (%.1fs) -> Roll: Leave 30%% (Disappointed Head Shake -> distant zone >= 2500 cm)"), SearchDuration);
			Raptor->TriggerDisappointedHeadShake();
			LeaveToDistantZonePatrol(LastKnownPlayerLocation, 2500.f);
		}
		return;
	}

	const FVector CurrentTarget = SearchSweepPoints[CurrentSearchPointIdx];
	const float Dist2D = FVector::Dist2D(Raptor->GetActorLocation(), CurrentTarget);

	if (Dist2D < 150.f || GetMoveStatus() == EPathFollowingStatus::Idle)
	{
		if (SearchPointPauseTimer <= KINDA_SMALL_NUMBER)
		{
			StopMovement();
			// Occasional stationary 2-legged stand-up scan while searching!
			bSearchStandingUpScan = (FMath::FRand() < 0.45f);
			Raptor->SetQuadrupedStance(!bSearchStandingUpScan);
		}

		SearchPointPauseTimer += DeltaTime;
		Raptor->SetTargetHeadScanYaw(FMath::Sin(SearchPointPauseTimer * 2.8f) * 58.f);
		Raptor->SetTargetHeadTilt(FMath::Sin(SearchPointPauseTimer * 1.9f) * 16.f);

		if (SearchPointPauseTimer >= 2.2f)
		{
			SearchPointPauseTimer = 0.f;
			bSearchStandingUpScan = false;
			Raptor->SetQuadrupedStance(true);
			Raptor->SetTargetHeadScanYaw(0.f);
			Raptor->SetTargetHeadTilt(0.f);
			++CurrentSearchPointIdx;

			if (CurrentSearchPointIdx >= SearchSweepPoints.Num())
			{
				// Regenerate fresh local patrol points around LastKnownPlayerLocation until 20-40s elapses
				TArray<FVector> MorePoints;
				UPSEQSHelper::FindSearchPoints(GetWorld(), LastKnownPlayerLocation, FVector::ZeroVector, MorePoints, 4, SearchHidingSpotRadius);
				if (MorePoints.Num() > 0)
				{
					SearchSweepPoints = MorePoints;
				}
				CurrentSearchPointIdx = 0;
			}
			MoveToLocationSafe(SearchSweepPoints[CurrentSearchPointIdx], 65.f);
		}
	}
}

void APSRaptorAIController::TickSneakAttack(float DeltaTime)
{
	APSRaptorCharacter* Raptor = Cast<APSRaptorCharacter>(GetPawn());
	AActor* Player = TrackedPlayer.Get();
	if (!Raptor || !Player)
	{
		TransitionToState(EPSRaptorState::Search);
		return;
	}

	// Maintain silent low 4-legged stalking speed (260 cm/s)
	Raptor->SetQuadrupedStance(true);
	Raptor->SetCrouchStalking(true);
	if (UCharacterMovementComponent* MoveComp = Raptor->GetCharacterMovement())
	{
		MoveComp->MaxWalkSpeed = SneakAttackSpeed;
	}

	const FVector RaptorLoc = Raptor->GetActorLocation();
	const FVector PlayerLoc = Player->GetActorLocation();
	const float Dist = FVector::Dist(RaptorLoc, PlayerLoc);
	const bool bPlayerLooking = IsPlayerLookingAtRaptor(Player, PlayerViewHalfConeDeg);

	// Ambush jumpscare trigger at point-blank (<= 280 cm) or player turns around at point-blank (<= 450 cm)
	if (Dist <= SneakAmbushTriggerRange || (bPlayerLooking && Dist <= PointBlankChaseRange))
	{
		Raptor->TriggerSneakAmbushHiss();
		Raptor->SetQuadrupedStance(false);
		Raptor->SetCrouchStalking(false);
		bSkipNextChaseTelegraph = true; // 0.0s telegraph snap straight into full-speed Chase!
		TransitionToState(EPSRaptorState::Chase);
		return;
	}

	// Player turns around and spots the stalking raptor from > 450 cm:
	// Enter 2.0-second Bend-Down Ambush Lock-On (closed mouth, eyes locked on player), then explode into full-speed Chase!
	if (bPlayerLooking)
	{
		LastKnownPlayerLocation = PlayerLoc;
		LastKnownPlayerVelocity = Player->GetVelocity();
		bPendingBentDownCamp = true;
		TransitionToState(EPSRaptorState::StalkAmbush);
		return;
	}

	if (bCurrentlySeesPlayer)
	{
		SneakLostSightTimer = 0.f;
		LastKnownPlayerLocation = PlayerLoc;
		LastKnownPlayerVelocity = Player->GetVelocity();
	}
	else
	{
		SneakLostSightTimer += DeltaTime;
		if (SneakLostSightTimer >= 4.5f || Dist > SneakAttackMaxRange + 500.f)
		{
			TransitionToState(EPSRaptorState::Search);
			return;
		}
	}

	// Silently stalk directly behind the player
	SneakRepathTimer -= DeltaTime;
	if (SneakRepathTimer <= 0.f || GetMoveStatus() == EPathFollowingStatus::Idle)
	{
		SneakRepathTimer = 0.35f;

		FVector PlayerFwd2D = Player->GetActorForwardVector().GetSafeNormal2D();
		if (const APawn* PlayerPawn = Cast<APawn>(Player))
		{
			const FVector CtrlFwd = PlayerPawn->GetControlRotation().Vector().GetSafeNormal2D();
			if (!CtrlFwd.IsNearlyZero())
			{
				PlayerFwd2D = CtrlFwd;
			}
		}

		// Aim slightly behind the player when mid-range, then close directly into ambush distance
		const FVector StalkGoal = (Dist > 420.f)
			? (PlayerLoc - PlayerFwd2D * 120.f)
			: PlayerLoc;
		MoveToLocationSafe(StalkGoal, 60.f);
	}
}

void APSRaptorAIController::OnPlayerSpotted(
	AActor* Player,
	const FPSPlayerStealthSnapshot& Snapshot,
	float Dist,
	AActor* BlockingGlassActor,
	const FVector& GlassHitLocation)
{
	APSRaptorCharacter* Raptor = Cast<APSRaptorCharacter>(GetPawn());
	if (!Raptor || !Player || bIsInspectingFlare)
	{
		return;
	}

	if (const APSPlayerCharacter* PlayerChar = Cast<APSPlayerCharacter>(Player))
	{
		if (PlayerChar->IsGhostModeInvisible())
		{
			return;
		}
	}

	if (Snapshot.bIsHidden && Snapshot.bEnteredHideUnseen && !bSawPlayerEnterHide)
	{
		return;
	}

	if (Dist > SightMaxRange)
	{
		return;
	}

	if (CurrentState == EPSRaptorState::Chase)
	{
		if (BlockingGlassActor && GlassBarrierPhase == EGlassBarrierPhase::None && GlassBarrierCooldownTimer <= 0.f)
		{
			BeginGlassBarrierTest(Raptor, Player, BlockingGlassActor, GlassHitLocation);
		}
		return;
	}

	if (CurrentState == EPSRaptorState::SuspiciousLockOn)
	{
		// TickSuspiciousLockOn handles the 10s darkness stillness test & 4-leg approach phase
		return;
	}

	// 3-5s Terrifying Stare-Down: while in bent-down camping mode and acquiring LOS on the player,
	// hold bent-down glare for 3.0-5.0s (unless player rushes within 280 cm point-blank), then erupt with Raptor_Screech -> Chase!
	if (bIsBentDownCamping)
	{
		bZone1GraceBroken = true;
		LastKnownPlayerLocation = Player->GetActorLocation();
		LastKnownPlayerVelocity = Player->GetVelocity();

		if (Dist <= StareDownPointBlankRange)
		{
			bIsStaringDownPlayer = false;
			bIsBentDownCamping = false;
			bPatrolCornerCamp = false;
			StareDownTimer = 0.f;
			PatrolCornerCampCooldown = FMath::FRandRange(18.0f, 25.0f);
			Raptor->SetBentDownCamp(false, FVector::ZeroVector);
			Raptor->SetQuadrupedStance(false);
			Raptor->SetCrouchStalking(false);
			Raptor->PlayChaseStartScreech();
			bSkipNextChaseTelegraph = true;
			TransitionToState(EPSRaptorState::Chase);
			if (BlockingGlassActor && GlassBarrierCooldownTimer <= 0.f)
			{
				BeginGlassBarrierTest(Raptor, Player, BlockingGlassActor, GlassHitLocation);
			}
			return;
		}

		if (!bIsStaringDownPlayer)
		{
			bIsStaringDownPlayer = true;
			StareDownDuration = FMath::FRandRange(3.0f, 5.0f);
			StareDownTimer = StareDownDuration;
			StareDownGrowlCooldown = 2.2f;
			StopMovement();
			Raptor->SetBentDownCamp(true, Player->GetActorLocation(), /*bSilent=*/true);
			UPSAudioHelper::PlayRaptorSpatialSound(
				this, PSAudioPaths::Raptor_Soft_Growl, Raptor->GetHeadAudioLocation(), 1.65f, FMath::FRandRange(0.92f, 1.0f));
			UE_LOG(LogTemp, Log, TEXT("[RaptorAI] Bent-Down Camp acquired LOS (Dist: %.0f cm) -> STARE-DOWN for %.2fs!"),
				Dist, StareDownDuration);
		}
		return;
	}

	// If already in silent Unseen Patrol Ambush, let TickStalkAmbush handle the pounce trigger cleanly
	if (CurrentState == EPSRaptorState::StalkAmbush && bUnseenPatrolAmbushCamp)
	{
		return;
	}

	// If in Post-Search Bend-Down Camp and player enters sight -> immediately chase!
	if (CurrentState == EPSRaptorState::StalkAmbush && bPostSearchBendDownCamp)
	{
		UE_LOG(LogTemp, Log, TEXT("[RaptorAI] Post-Search Bend-Down Camp spotted player (Dist: %.0f cm) -> Chase"), Dist);
		bZone1GraceBroken = true;
		bSkipNextChaseTelegraph = true;
		LastKnownPlayerLocation = Player->GetActorLocation();
		LastKnownPlayerVelocity = Player->GetVelocity();
		TransitionToState(EPSRaptorState::Chase);
		if (BlockingGlassActor && GlassBarrierCooldownTimer <= 0.f)
		{
			BeginGlassBarrierTest(Raptor, Player, BlockingGlassActor, GlassHitLocation);
		}
		return;
	}

	// If in Nearby Hiding Ambush and player steps out into sight, jumpscare-attack immediately!
	if (CurrentState == EPSRaptorState::StalkAmbush && bNearbyHidingAmbushCamp)
	{
		bZone1GraceBroken = true;
		Raptor->TriggerSneakAmbushHiss();
		bSkipNextChaseTelegraph = true;
		LastKnownPlayerLocation = Player->GetActorLocation();
		LastKnownPlayerVelocity = Player->GetVelocity();
		TransitionToState(EPSRaptorState::Chase);
		return;
	}

	// Unseen Patrol Spot: while patrolling, if the Indoraptor spots the player while the player has NOT seen it
	// (!IsPlayerLookingAtRaptor(Player, 65.f)), move to a nearby vantage/cover (450-900 cm) and enter silent bend-down camp!
	if (CurrentState == EPSRaptorState::Patrol &&
	    Dist > PointBlankChaseRange &&
	    !BlockingGlassActor &&
	    !IsPlayerLookingAtRaptor(Player, 65.f))
	{
		bZone1GraceBroken = true;
		LastKnownPlayerLocation = Player->GetActorLocation();
		LastKnownPlayerVelocity = Player->GetVelocity();
		bPendingUnseenAmbushCamp = true;
		TransitionToState(EPSRaptorState::StalkAmbush);
		return;
	}

	// Darkness Curious Behavior: spotting player from > 5m (500 cm) while in the dark (< DeepShadowIlluminationThreshold)
	// enters 10.0s SuspiciousLockOn (Curious) stillness test instead of instant Chase.
	if (Dist > LockOnMinDistance && Snapshot.IlluminationScore < DeepShadowIlluminationThreshold)
	{
		if (SuspiciousDismissCooldown > 0.f)
		{
			return;
		}
		bZone1GraceBroken = true;
		LastKnownPlayerLocation = Player->GetActorLocation();
		LastKnownPlayerVelocity = Player->GetVelocity();
		TransitionToState(EPSRaptorState::SuspiciousLockOn);
		return;
	}

	// Normal light OR Dist <= 500 cm: instant zero-freeze full-speed Chase!
	bZone1GraceBroken = true;
	bPendingBentDownCamp = false;
	bSkipNextChaseTelegraph = true;
	LastKnownPlayerLocation = Player->GetActorLocation();
	LastKnownPlayerVelocity = Player->GetVelocity();
	TransitionToState(EPSRaptorState::Chase);

	if (BlockingGlassActor && GlassBarrierCooldownTimer <= 0.f)
	{
		BeginGlassBarrierTest(Raptor, Player, BlockingGlassActor, GlassHitLocation);
	}
}

bool APSRaptorAIController::IsPlayerLookingAtRaptor(const AActor* PlayerActor, float HalfConeDeg) const
{
	const APawn* MyPawn = GetPawn();
	if (!MyPawn || !PlayerActor)
	{
		return true;
	}

	FVector PlayerControlForward2D = PlayerActor->GetActorForwardVector().GetSafeNormal2D();
	if (const APawn* PlayerPawn = Cast<APawn>(PlayerActor))
	{
		const FVector CtrlFwd = PlayerPawn->GetControlRotation().Vector().GetSafeNormal2D();
		if (!CtrlFwd.IsNearlyZero())
		{
			PlayerControlForward2D = CtrlFwd;
		}
	}

	const FVector DirFromPlayerToRaptor2D = (MyPawn->GetActorLocation() - PlayerActor->GetActorLocation()).GetSafeNormal2D();
	if (DirFromPlayerToRaptor2D.IsNearlyZero())
	{
		return true;
	}

	const float CosThreshold = FMath::Cos(FMath::DegreesToRadians(HalfConeDeg));
	return FVector::DotProduct(PlayerControlForward2D, DirFromPlayerToRaptor2D) >= CosThreshold;
}

bool APSRaptorAIController::IsGlassBarrierHit(const FHitResult& Hit) const
{
	const AActor* HitActor = Hit.GetActor();
	const UPrimitiveComponent* HitComp = Hit.GetComponent();
	if (!HitActor || !HitComp)
	{
		return false;
	}

	// Ignore horizontal walkable surfaces (e.g. Season 2 glass floors) so glass floors NEVER trigger glass-slam mid-chase
	if (Hit.ImpactNormal.Z > 0.65f)
	{
		return false;
	}

	const FString CompName = HitComp->GetName();
	const FString ActorName = HitActor->GetName();
	if (CompName.Contains(TEXT("Floor"), ESearchCase::IgnoreCase) ||
	    CompName.Contains(TEXT("SM_GlassFloor"), ESearchCase::IgnoreCase) ||
	    ActorName.Contains(TEXT("Floor"), ESearchCase::IgnoreCase) ||
	    ActorName.Contains(TEXT("SM_GlassFloor"), ESearchCase::IgnoreCase))
	{
		return false;
	}

	if (const APSSlidingGlassDoor* GlassDoor = Cast<APSSlidingGlassDoor>(HitActor))
	{
		// Only closed or partially closed sliding glass doors act as glass barriers
		return !GlassDoor->IsDoorOpen() || GlassDoor->GetOpenProgress() < 0.7f;
	}

	if (HitComp->GetCollisionResponseToChannel(ECC_Visibility) == ECR_Ignore)
	{
		if (CompName.Contains(TEXT("Glass"), ESearchCase::IgnoreCase) ||
		    CompName.Contains(TEXT("Window"), ESearchCase::IgnoreCase) ||
		    ActorName.Contains(TEXT("Glass"), ESearchCase::IgnoreCase))
		{
			return true;
		}
	}

	return false;
}

bool APSRaptorAIController::HasSightThroughMaxOneGlassLayer(
	const FVector& Start,
	const FVector& End,
	const AActor* IgnoreA,
	const AActor* IgnoreB) const
{
	AActor* UnusedGlassActor = nullptr;
	FVector UnusedGlassHitLoc = FVector::ZeroVector;
	return HasSightThroughMaxOneGlassLayerInternal(Start, End, IgnoreA, IgnoreB, UnusedGlassActor, UnusedGlassHitLoc);
}

bool APSRaptorAIController::HasSightThroughMaxOneGlassLayerInternal(
	const FVector& Start,
	const FVector& End,
	const AActor* IgnoreA,
	const AActor* IgnoreB,
	AActor*& OutFirstGlassActor,
	FVector& OutFirstGlassHitLoc) const
{
	OutFirstGlassActor = nullptr;
	OutFirstGlassHitLoc = FVector::ZeroVector;

	UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}

	FCollisionQueryParams Params(SCENE_QUERY_STAT(RaptorGlassSightTrace), false);
	if (IgnoreA)
	{
		Params.AddIgnoredActor(IgnoreA);
	}
	if (IgnoreB)
	{
		Params.AddIgnoredActor(IgnoreB);
	}

	// Step 1: Solid wall / opaque occlusion check (glass collision ignores ECC_Visibility, walls block it).
	FHitResult VisHit;
	if (World->LineTraceSingleByChannel(VisHit, Start, End, ECC_Visibility, Params))
	{
		// Solid wall, closed steel door, or opaque cover blocks sight completely.
		return false;
	}

	// Step 2: Count ONLY distinct glass-barrier actors along the sight ray via MultiTrace on ECC_Pawn.
	// Step 1 (ECC_Visibility) already verified zero solid walls/doors block sight, so non-glass ECC_Pawn colliders must NEVER blind the raptor!
	TArray<FHitResult> PawnHits;
	World->LineTraceMultiByChannel(PawnHits, Start, End, ECC_Pawn, Params);

	TSet<const AActor*> DistinctGlassActors;
	for (const FHitResult& Hit : PawnHits)
	{
		if (IsGlassBarrierHit(Hit))
		{
			const AActor* GlassActor = Hit.GetActor();
			if (GlassActor && !DistinctGlassActors.Contains(GlassActor))
			{
				DistinctGlassActors.Add(GlassActor);
				if (DistinctGlassActors.Num() == 1)
				{
					OutFirstGlassActor = Hit.GetActor();
					OutFirstGlassHitLoc = Hit.ImpactPoint;
				}
				else
				{
					// 2+ distinct glass layers block Indoraptor sight!
					return false;
				}
			}
		}
	}

	return DistinctGlassActors.Num() <= 1;
}

void APSRaptorAIController::ResetGlassBarrierState()
{
	GlassBarrierPhase = EGlassBarrierPhase::None;
	GlassBarrierActor.Reset();
	GlassApproachPoint = FVector::ZeroVector;
	GlassImpactPoint = FVector::ZeroVector;
	GlassWindUpPoint = FVector::ZeroVector;
	GlassImpactStopPoint = FVector::ZeroVector;
	GlassRecoilPoint = FVector::ZeroVector;
	RememberedFlankLocation = FVector::ZeroVector;
	GlassTestTimer = 0.f;
	bGlassChargeImpactPlayed = false;
	bGlassDisappointedShakeTriggered = false;
	GlassRerouteElapsed = 0.f;
	GlassRerouteRepathTimer = 0.f;

	if (APSRaptorCharacter* Raptor = Cast<APSRaptorCharacter>(GetPawn()))
	{
		if (UCharacterMovementComponent* MoveComp = Raptor->GetCharacterMovement())
		{
			MoveComp->bOrientRotationToMovement = true;
		}
	}
}

void APSRaptorAIController::BeginGlassBarrierTest(
	APSRaptorCharacter* Raptor,
	AActor* Player,
	AActor* InGlassActor,
	const FVector& InGlassHitLoc)
{
	if (!Raptor || !Player || !InGlassActor)
	{
		return;
	}

	const FVector RaptorLoc = Raptor->GetActorLocation();
	const FVector ToGlass2D = (InGlassHitLoc - RaptorLoc).GetSafeNormal2D();

	GlassBarrierPhase = EGlassBarrierPhase::ApproachingGlass;
	GlassBarrierActor = InGlassActor;
	GlassImpactPoint = InGlassHitLoc;
	// Stand-off >= 180 cm from GlassImpactPoint so snout, head, and arms NEVER penetrate glass/walls
	GlassApproachPoint = InGlassHitLoc - ToGlass2D * 185.f;
	GlassApproachPoint.Z = RaptorLoc.Z;
	RememberedFlankLocation = Player->GetActorLocation();
	GlassTestTimer = 0.f;
	GlassTestDuration = 1.80f;
	bGlassChargeImpactPlayed = false;
	bGlassDisappointedShakeTriggered = false;
	GlassRerouteElapsed = 0.f;
	GlassRerouteRepathTimer = 0.f;

	MoveToLocationSafe(GlassApproachPoint, 55.f);
}

bool APSRaptorAIController::TickGlassBarrierReroute(APSRaptorCharacter* Raptor, AActor* Player, float DeltaTime)
{
	if (!Raptor || !Player)
	{
		ResetGlassBarrierState();
		return false;
	}

	const FVector RaptorLoc = Raptor->GetActorLocation();
	const FVector PlayerLoc = Player->GetActorLocation();

	// If not currently in a glass barrier maneuver, check whether a glass door/wall is directly blocking approach
	if (GlassBarrierPhase == EGlassBarrierPhase::None)
	{
		if (GlassBarrierCooldownTimer <= 0.f && bCurrentlySeesPlayer)
		{
			AActor* BlockingGlass = nullptr;
			FVector GlassHitLoc = FVector::ZeroVector;
			const FVector Start = RaptorLoc + FVector(0.f, 0.f, 80.f);
			const FVector End = PlayerLoc + FVector(0.f, 0.f, 50.f);
			if (HasSightThroughMaxOneGlassLayerInternal(Start, End, Raptor, Player, BlockingGlass, GlassHitLoc) && BlockingGlass)
			{
				BeginGlassBarrierTest(Raptor, Player, BlockingGlass, GlassHitLoc);
				return true;
			}
		}
		return false;
	}

	// If the glass barrier was a sliding glass door that is now open, cancel reroute and rush right through!
	if (const APSSlidingGlassDoor* GlassDoor = Cast<APSSlidingGlassDoor>(GlassBarrierActor.Get()))
	{
		if (GlassDoor->IsDoorOpen() && GlassDoor->GetOpenProgress() >= 0.7f)
		{
			ResetGlassBarrierState();
			return false;
		}
	}

	if (GlassBarrierPhase == EGlassBarrierPhase::ApproachingGlass)
	{
		if (bCurrentlySeesPlayer)
		{
			RememberedFlankLocation = PlayerLoc;
		}

		const float DistToGlass2D = FVector::Dist2D(RaptorLoc, GlassImpactPoint);
		if (DistToGlass2D <= 230.f || GetMoveStatus() == EPathFollowingStatus::Idle)
		{
			FVector AwayFromGlass2D = (RaptorLoc - GlassImpactPoint).GetSafeNormal2D();
			if (AwayFromGlass2D.IsNearlyZero())
			{
				AwayFromGlass2D = -Raptor->GetActorForwardVector().GetSafeNormal2D();
			}

			// 3-phase Charge-Slam anchor points (impact stop strictly >= 180 cm outside glass surface!)
			GlassImpactStopPoint = GlassImpactPoint + AwayFromGlass2D * 185.f;
			GlassImpactStopPoint.Z = RaptorLoc.Z;
			GlassWindUpPoint = GlassImpactStopPoint + AwayFromGlass2D * 175.f;
			GlassWindUpPoint.Z = RaptorLoc.Z;
			GlassRecoilPoint = GlassImpactStopPoint + AwayFromGlass2D * 90.f;
			GlassRecoilPoint.Z = RaptorLoc.Z;

			GlassBarrierPhase = EGlassBarrierPhase::TestingGlass;
			GlassTestTimer = 0.f;
			GlassTestDuration = 1.80f;
			bGlassChargeImpactPlayed = false;
			bGlassDisappointedShakeTriggered = false;
			StopMovement();
			if (UCharacterMovementComponent* MoveComp = Raptor->GetCharacterMovement())
			{
				MoveComp->bOrientRotationToMovement = false;
			}
			Raptor->TriggerGlassDoorSlam();
		}
		return true;
	}

	if (GlassBarrierPhase == EGlassBarrierPhase::TestingGlass)
	{
		FaceLocationSmooth(GlassImpactPoint, DeltaTime, 12.f);
		if (bCurrentlySeesPlayer)
		{
			RememberedFlankLocation = PlayerLoc;
		}

		GlassTestTimer += DeltaTime;
		UCharacterMovementComponent* MoveComp = Raptor->GetCharacterMovement();

		// Phase A (0.00s - 0.45s): Wind-Up Step Back (~175 cm away from impact stop point while coiling low)
		if (GlassTestTimer < 0.45f)
		{
			if (MoveComp)
			{
				MoveComp->MaxWalkSpeed = 429.f;
			}
			const FVector ToWindUp2D = (GlassWindUpPoint - RaptorLoc).GetSafeNormal2D();
			if (FVector::Dist2D(RaptorLoc, GlassWindUpPoint) > 20.f && !ToWindUp2D.IsNearlyZero())
			{
				Raptor->AddMovementInput(ToWindUp2D, 1.0f);
			}
		}
		// Phase B (0.45s - 0.85s): Charge & Impact (sprint forward, stop strictly >= 185 cm outside glass, play thud + camera shake)
		else if (GlassTestTimer < 0.85f)
		{
			if (MoveComp)
			{
				MoveComp->MaxWalkSpeed = 572.f;
			}
			const float DistToGlass2D = FVector::Dist2D(RaptorLoc, GlassImpactPoint);
			if (!bGlassChargeImpactPlayed && DistToGlass2D > 188.f)
			{
				const FVector ToStop2D = (GlassImpactStopPoint - RaptorLoc).GetSafeNormal2D();
				if (!ToStop2D.IsNearlyZero())
				{
					Raptor->AddMovementInput(ToStop2D, 1.0f);
				}
			}
			else if (!bGlassChargeImpactPlayed)
			{
				bGlassChargeImpactPlayed = true;
				StopMovement();
				Raptor->TriggerGlassSlamImpact();
			}

			if (!bGlassChargeImpactPlayed && GlassTestTimer >= 0.80f)
			{
				bGlassChargeImpactPlayed = true;
				StopMovement();
				Raptor->TriggerGlassSlamImpact();
			}
		}
		// Phase C (0.85s - 1.80s): Recoil ~90 cm & Disappointed Head Shake -> ReroutingAround
		else
		{
			if (!bGlassChargeImpactPlayed)
			{
				bGlassChargeImpactPlayed = true;
				Raptor->TriggerGlassSlamImpact();
			}

			if (GlassTestTimer < 1.15f)
			{
				if (MoveComp)
				{
					MoveComp->MaxWalkSpeed = 341.f;
				}
				const FVector ToRecoil2D = (GlassRecoilPoint - RaptorLoc).GetSafeNormal2D();
				if (FVector::Dist2D(RaptorLoc, GlassRecoilPoint) > 18.f && !ToRecoil2D.IsNearlyZero())
				{
					Raptor->AddMovementInput(ToRecoil2D, 1.0f);
				}
			}
			else
			{
				StopMovement();
			}

			if (!bGlassDisappointedShakeTriggered && GlassTestTimer >= 0.95f)
			{
				bGlassDisappointedShakeTriggered = true;
				Raptor->TriggerDisappointedHeadShake();
			}
		}

		if (GlassTestTimer >= GlassTestDuration)
		{
			if (RememberedFlankLocation.IsNearlyZero())
			{
				RememberedFlankLocation = LastKnownPlayerLocation;
			}
			GlassBarrierPhase = EGlassBarrierPhase::ReroutingAround;
			GlassRerouteElapsed = 0.f;
			GlassRerouteRepathTimer = 0.6f;
			GlassBarrierCooldownTimer = 6.0f;
			if (MoveComp)
			{
				MoveComp->bOrientRotationToMovement = true;
				MoveComp->MaxWalkSpeed = Raptor->ChaseSpeed;
			}
			MoveToLocationSafe(RememberedFlankLocation, 75.f);
		}
		return true;
	}

	if (GlassBarrierPhase == EGlassBarrierPhase::ReroutingAround)
	{
		GlassRerouteElapsed += DeltaTime;
		GlassRerouteRepathTimer -= DeltaTime;

		// Check if we have flanked around so there is now a clear, zero-glass line of sight to the player
		AActor* StillGlass = nullptr;
		FVector UnusedHit = FVector::ZeroVector;
		const bool bClearNoGlassSight =
			HasSightThroughMaxOneGlassLayerInternal(RaptorLoc + FVector(0.f, 0.f, 80.f), PlayerLoc + FVector(0.f, 0.f, 50.f), Raptor, Player, StillGlass, UnusedHit) &&
			(StillGlass == nullptr);

		const float DistToFlank2D = FVector::Dist2D(RaptorLoc, RememberedFlankLocation);
		if (bClearNoGlassSight || DistToFlank2D <= 165.f || GlassRerouteElapsed >= 8.0f)
		{
			LastKnownPlayerLocation = RememberedFlankLocation;
			ResetGlassBarrierState();
			return false;
		}

		if (GlassRerouteRepathTimer <= 0.f || GetMoveStatus() == EPathFollowingStatus::Idle)
		{
			GlassRerouteRepathTimer = 0.6f;
			MoveToLocationSafe(RememberedFlankLocation, 75.f);
		}
		return true;
	}

	return false;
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

bool APSRaptorAIController::EvaluateSightDetection(
	AActor* PlayerActor,
	const FPSPlayerStealthSnapshot& Snapshot,
	float& OutDistance,
	AActor*& OutBlockingGlassActor,
	FVector& OutGlassHitLocation) const
{
	OutBlockingGlassActor = nullptr;
	OutGlassHitLocation = FVector::ZeroVector;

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

	const FVector RaptorLoc = Raptor->GetActorLocation();
	const FVector PlayerLoc = PlayerActor->GetActorLocation();
	OutDistance = FVector::Dist(RaptorLoc, PlayerLoc);

	// Full 65 m (6500 cm) vision in normal & dim Sci-Fi corridors; at most a mild 15% reduction in pitch-black shadow.
	float EffectiveRange = SightMaxRange;
	if (OutDistance > 1600.f && Snapshot.IlluminationScore < DeepShadowIlluminationThreshold)
	{
		EffectiveRange = SightMaxRange * 0.85f; // 5525 cm in pitch-black shadow
	}

	// Corner peeking detection rule: a peeking player beyond 10 m (1000 cm) is NOT detected.
	if (Snapshot.bIsPeeking)
	{
		EffectiveRange = FMath::Min(EffectiveRange, PeekingMaxDetectRange);
	}

	if (OutDistance > EffectiveRange)
	{
		return false;
	}

	// 220 deg total FOV (110 deg half-angle):
	// - During Chase & SneakAttack: align strictly to actor body forward (zero head-scan blind spots).
	// - During Patrol/Search/Investigate: pass if EITHER actor body forward OR animated head forward is within 110 deg,
	//   so glancing sideways never blinds the raptor straight ahead!
	if (OutDistance > 120.f)
	{
		const FVector BodyForward2D = Raptor->GetActorForwardVector().GetSafeNormal2D();
		const FVector DirToPlayer2D = (PlayerLoc - RaptorLoc).GetSafeNormal2D();
		const float CosHalfFov = FMath::Cos(FMath::DegreesToRadians(SightHalfAngleDeg));

		bool bWithinCone = (FVector::DotProduct(BodyForward2D, DirToPlayer2D) >= CosHalfFov);
		if (!bWithinCone && CurrentState != EPSRaptorState::Chase && CurrentState != EPSRaptorState::SneakAttack)
		{
			const FVector HeadFwd = Raptor->GetAnimatedHeadForwardVector().GetSafeNormal2D();
			if (!HeadFwd.IsNearlyZero())
			{
				bWithinCone = (FVector::DotProduct(HeadFwd, DirToPlayer2D) >= CosHalfFov);
			}
		}

		if (!bWithinCone)
		{
			return false;
		}
	}

	// Multi-point visibility check (1-layer glass sight): eye-to-eye, eye-to-chest, torso-to-chest,
	// plus ±28 cm lateral offsets at eye-to-chest so railings, pillars, or doorframes never falsely block sightlines.
	const FVector EyeStart = RaptorLoc + FVector(0.f, 0.f, 90.f);
	const FVector PlayerEye = PlayerLoc + FVector(0.f, 0.f, 65.f);
	const FVector PlayerChest = PlayerLoc + FVector(0.f, 0.f, 35.f);

	if (HasSightThroughMaxOneGlassLayerInternal(EyeStart, PlayerEye, Raptor, PlayerActor, OutBlockingGlassActor, OutGlassHitLocation))
	{
		return true;
	}

	if (HasSightThroughMaxOneGlassLayerInternal(EyeStart, PlayerChest, Raptor, PlayerActor, OutBlockingGlassActor, OutGlassHitLocation))
	{
		return true;
	}

	const FVector TorsoStart = RaptorLoc + FVector(0.f, 0.f, 55.f);
	if (HasSightThroughMaxOneGlassLayerInternal(TorsoStart, PlayerChest, Raptor, PlayerActor, OutBlockingGlassActor, OutGlassHitLocation))
	{
		return true;
	}

	const FVector SideOffset = Raptor->GetActorRightVector().GetSafeNormal2D() * 28.f;
	if (HasSightThroughMaxOneGlassLayerInternal(EyeStart + SideOffset, PlayerChest + SideOffset, Raptor, PlayerActor, OutBlockingGlassActor, OutGlassHitLocation))
	{
		return true;
	}

	return HasSightThroughMaxOneGlassLayerInternal(EyeStart - SideOffset, PlayerChest - SideOffset, Raptor, PlayerActor, OutBlockingGlassActor, OutGlassHitLocation);
}

void APSRaptorAIController::CheckNearbyFlares()
{
	APSRaptorCharacter* Raptor = Cast<APSRaptorCharacter>(GetPawn());
	if (!Raptor || bIsInspectingFlare)
	{
		return;
	}

	TArray<AActor*> Flares;
	UGameplayStatics::GetAllActorsOfClass(GetWorld(), APSFlareActor::StaticClass(), Flares);

	const FVector MyLoc = Raptor->GetActorLocation();
	APSFlareActor* ClosestFlare = nullptr;
	float BestDistSq = FMath::Square(FlareDistractDetectRange);

	for (AActor* Actor : Flares)
	{
		if (APSFlareActor* Flare = Cast<APSFlareActor>(Actor))
		{
			// ONLY investigate actively LIT flares (ignore unlit or burned-out flares!)
			if (Flare->IsLit() && !IgnoredFlares.Contains(TWeakObjectPtr<APSFlareActor>(Flare)))
			{
				const float DistSq = FVector::DistSquared(MyLoc, Flare->GetActorLocation());
				if (DistSq <= BestDistSq)
				{
					BestDistSq = DistSq;
					ClosestFlare = Flare;
				}
			}
		}
	}

	if (ClosestFlare)
	{
		TryDistractByFlare(ClosestFlare, ClosestFlare->GetActorLocation());
	}
}

bool APSRaptorAIController::TryDistractByFlare(APSFlareActor* Flare, const FVector& FallbackLocation)
{
	if (bIsInspectingFlare || bShowcasePaused)
	{
		return false;
	}

	// Strictly gate on actively LIT flares only!
	if (!Flare || !Flare->IsLit())
	{
		return false;
	}

	if (IgnoredFlares.Contains(TWeakObjectPtr<APSFlareActor>(Flare)))
	{
		return false;
	}

	// 70% chance to distract: stop pursuing/patrolling immediately, Curious head-tilt inspection for 5.0-10.0s completely ignoring player!
	if (FMath::FRand() < FlareDistractChance)
	{
		BeginFlareDistraction(Flare, FallbackLocation);
		return true;
	}

	// 30% fail roll: immediately add flare to IgnoredFlares and continue normally
	if (Flare)
	{
		IgnoredFlares.Add(TWeakObjectPtr<APSFlareActor>(Flare));
	}
	return false;
}

void APSRaptorAIController::BeginFlareDistraction(APSFlareActor* Flare, const FVector& FallbackLocation)
{
	APSRaptorCharacter* Raptor = Cast<APSRaptorCharacter>(GetPawn());
	if (!Raptor)
	{
		return;
	}

	const EPSRaptorState OldState = CurrentState;
	ActiveDistractionFlare = Flare;
	ActiveFlareLocation = Flare ? Flare->GetActorLocation() : FallbackLocation;

	bIsInspectingFlare = true;
	bReachedDistractionFlare = false;
	FlareDistractionTimer = 0.f;
	FlareDistractionDuration = FMath::FRandRange(FlareInspectMinDuration, FlareInspectMaxDuration); // 5.0-10.0s
	FlareMoveTimeout = 0.f;
	FlareCircleStepTimer = 3.0f;
	bFlareDisappointedShakeTriggered = false;

	ChaseTelegraphTimer = 0.f;
	bIsBentDownCamping = false;
	bPendingBentDownCamp = false;
	bPostSearchBendDownCamp = false;
	bPendingPostSearchCamp = false;
	bUnseenPatrolAmbushCamp = false;
	bPendingUnseenAmbushCamp = false;
	bNearbyHidingAmbushCamp = false;
	bPendingNearbyHidingCamp = false;
	bCurrentlySeesPlayer = false;
	ResetGlassBarrierState();

	// Enter SuspiciousLockOn so the Indoraptor displays its signature Curious head-tilt + alert upward tail pose!
	CurrentState = EPSRaptorState::SuspiciousLockOn;
	Raptor->OnAIStateChanged(OldState, EPSRaptorState::SuspiciousLockOn);
	Raptor->SetChaseTelegraphing(false);
	Raptor->SetBentDownCamp(false, FVector::ZeroVector);
	Raptor->SetQuadrupedStance(true);
	if (UCharacterMovementComponent* MoveComp = Raptor->GetCharacterMovement())
	{
		MoveComp->MaxWalkSpeed = 396.f;
	}

	MoveToLocationSafe(ActiveFlareLocation, 140.f);
	UE_LOG(LogTemp, Log, TEXT("[RaptorAI] Distracted by thrown flare! Moving to Curious inspection for %.1fs (completely ignoring player)."), FlareDistractionDuration);
}

void APSRaptorAIController::TickFlareDistraction(float DeltaTime, APSRaptorCharacter* Raptor)
{
	if (!Raptor)
	{
		bIsInspectingFlare = false;
		ActiveDistractionFlare.Reset();
		return;
	}

	// COMPLETELY IGNORE THE PLAYER during the entire 5-10s flare inspection so the player can slip past or escape!
	bCurrentlySeesPlayer = false;

	if (ActiveDistractionFlare.IsValid())
	{
		// Immediately abandon inspection if the flare burns out or is extinguished
		if (!ActiveDistractionFlare->IsLit())
		{
			IgnoredFlares.Add(ActiveDistractionFlare);
			bIsInspectingFlare = false;
			ActiveDistractionFlare.Reset();
			FlareDistractionTimer = 0.f;
			bFlareDisappointedShakeTriggered = false;
			Raptor->SetTargetHeadScanYaw(0.f);
			Raptor->SetTargetHeadTilt(0.f);
			TransitionToState(EPSRaptorState::Patrol);
			return;
		}
		ActiveFlareLocation = ActiveDistractionFlare->GetActorLocation();
	}

	// Phase 1: Move to the flare
	if (!bReachedDistractionFlare)
	{
		FlareMoveTimeout += DeltaTime;
		const float Dist2D = FVector::Dist2D(Raptor->GetActorLocation(), ActiveFlareLocation);
		if (Dist2D <= 185.f || GetMoveStatus() == EPathFollowingStatus::Idle || FlareMoveTimeout >= 5.0f)
		{
			bReachedDistractionFlare = true;
			FlareDistractionTimer = 0.f;
			StopMovement();
			Raptor->SetQuadrupedStance(true);
		}
		return;
	}

	// Phase 2: Curious bi-directional head-tilt inspection around the flare for 5.0-10.0s
	FlareDistractionTimer += DeltaTime;
	FaceLocationSmooth(ActiveFlareLocation, DeltaTime, 6.f);
	Raptor->SetTargetHeadScanYaw(FMath::Sin(FlareDistractionTimer * 1.4f) * 24.f);

	// Gently prowl to another angle around the flare midway through inspection
	FlareCircleStepTimer -= DeltaTime;
	if (FlareCircleStepTimer <= 0.f && (FlareDistractionDuration - FlareDistractionTimer) > 2.0f)
	{
		FlareCircleStepTimer = 3.2f;
		if (UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld()))
		{
			FNavLocation AroundLoc;
			if (NavSys->GetRandomReachablePointInRadius(ActiveFlareLocation, 210.f, AroundLoc))
			{
				if (UCharacterMovementComponent* MoveComp = Raptor->GetCharacterMovement())
				{
					MoveComp->MaxWalkSpeed = 182.f;
				}
				MoveToLocationSafe(AroundLoc.Location, 55.f);
			}
		}
	}

	if (!bFlareDisappointedShakeTriggered && FlareDistractionTimer >= FMath::Max(0.5f, FlareDistractionDuration - 0.85f))
	{
		bFlareDisappointedShakeTriggered = true;
		StopMovement();
		Raptor->TriggerDisappointedHeadShake();
	}

	if (FlareDistractionTimer >= FlareDistractionDuration)
	{
		// Add flare to IgnoredFlares once finished so we never re-investigate the same flare
		if (ActiveDistractionFlare.IsValid())
		{
			IgnoredFlares.Add(ActiveDistractionFlare);
		}
		bIsInspectingFlare = false;
		ActiveDistractionFlare.Reset();
		FlareDistractionTimer = 0.f;
		bFlareDisappointedShakeTriggered = false;
		Raptor->SetTargetHeadScanYaw(0.f);
		Raptor->SetTargetHeadTilt(0.f);
		TransitionToState(EPSRaptorState::Patrol);
	}
}

bool APSRaptorAIController::IsLocationFromIgnoredFlare(const FVector& Location, float Tolerance) const
{
	const float ToleranceSq = FMath::Square(Tolerance);
	for (const TWeakObjectPtr<APSFlareActor>& WeakFlare : IgnoredFlares)
	{
		if (const APSFlareActor* Flare = WeakFlare.Get())
		{
			if (FVector::DistSquared(Flare->GetActorLocation(), Location) <= ToleranceSq)
			{
				return true;
			}
		}
	}
	return false;
}

void APSRaptorAIController::CheckAndPushNearbyDoors(float DeltaTime)
{
	DoorTraversalCheckTimer -= DeltaTime;
	if (DoorTraversalCheckTimer > 0.f)
	{
		return;
	}
	DoorTraversalCheckTimer = DoorPushCheckInterval;

	// Only push doors during active navigation states (never while locked-on, camping motionless, or telegraphing)
	const bool bCanPushDoors =
		CurrentState == EPSRaptorState::Patrol ||
		CurrentState == EPSRaptorState::Search ||
		CurrentState == EPSRaptorState::Investigate ||
		CurrentState == EPSRaptorState::Chase ||
		CurrentState == EPSRaptorState::SneakAttack ||
		(CurrentState == EPSRaptorState::StalkAmbush && !bReachedAmbushSpot);

	if (!bCanPushDoors || (CurrentState == EPSRaptorState::Chase && ChaseTelegraphTimer > 0.f))
	{
		return;
	}

	APSRaptorCharacter* Raptor = Cast<APSRaptorCharacter>(GetPawn());
	UWorld* World = GetWorld();
	if (!Raptor || !World)
	{
		return;
	}

	const FVector MyLoc = Raptor->GetActorLocation();
	FVector MoveDir2D = Raptor->GetVelocity().GetSafeNormal2D();
	if (MoveDir2D.IsNearlyZero())
	{
		MoveDir2D = Raptor->GetActorForwardVector().GetSafeNormal2D();
	}

	auto IsDoorAheadWithinRange = [&MyLoc, &MoveDir2D, this](const AActor* DoorActor) -> bool
	{
		if (!DoorActor)
		{
			return false;
		}
		const FVector ToDoor = DoorActor->GetActorLocation() - MyLoc;
		const float Dist2D = ToDoor.Size2D();
		if (Dist2D > DoorPushCheckRadius)
		{
			return false;
		}
		if (Dist2D <= 130.f)
		{
			return true;
		}
		return FVector::DotProduct(MoveDir2D, ToDoor.GetSafeNormal2D()) > 0.15f;
	};

	// Note: APSMouseDragDoor (Metal Rolling Shutters) is a HARD BARRIER — raptor CANNOT push through.

	// 1. Hinged Lab Doors (APSLabDoor): push/shove straight through when closed during Patrol/Search/Investigate/Chase
	{
		TArray<AActor*> LabDoors;
		UGameplayStatics::GetAllActorsOfClass(World, APSLabDoor::StaticClass(), LabDoors);
		for (AActor* Actor : LabDoors)
		{
			APSLabDoor* LabDoor = Cast<APSLabDoor>(Actor);
			if (LabDoor && !LabDoor->IsDoorOpen() && IsDoorAheadWithinRange(LabDoor))
			{
				LabDoor->PushOpenByRaptor(Raptor);
			}
		}
	}

	// 2. Unbarricaded Slam Doors (APSSlamDoor when !IsBlockingRaptor()): push straight through so raptor never gets trapped
	{
		TArray<AActor*> SlamDoors;
		UGameplayStatics::GetAllActorsOfClass(World, APSSlamDoor::StaticClass(), SlamDoors);
		for (AActor* Actor : SlamDoors)
		{
			APSSlamDoor* SlamDoor = Cast<APSSlamDoor>(Actor);
			if (SlamDoor && !SlamDoor->IsBlockingRaptor() && IsDoorAheadWithinRange(SlamDoor))
			{
				SlamDoor->PushOpenByRaptor(Raptor);
			}
		}
	}

	// 3. Closed Sliding Glass Doors (APSSlidingGlassDoor):
	// During Patrol, push open if directly blocking its patrol path / room exit so it never stalls!
	// (During Chase, TickGlassBarrierReroute handles the dramatic Glass-Door Slam + Disappointed Head Shake + Flank!)
	if (CurrentState == EPSRaptorState::Patrol && !bIsPatrolPausing)
	{
		TArray<AActor*> GlassDoors;
		UGameplayStatics::GetAllActorsOfClass(World, APSSlidingGlassDoor::StaticClass(), GlassDoors);
		for (AActor* Actor : GlassDoors)
		{
			APSSlidingGlassDoor* GlassDoor = Cast<APSSlidingGlassDoor>(Actor);
			if (GlassDoor && (!GlassDoor->IsDoorOpen() || GlassDoor->GetOpenProgress() < 0.7f) && IsDoorAheadWithinRange(GlassDoor))
			{
				GlassDoor->PushOpenByRaptor(Raptor);
			}
		}
	}
}

void APSRaptorAIController::UpdateAmbientHorrorCues(float DeltaTime, APSRaptorCharacter* Raptor)
{
	if (!Raptor)
	{
		return;
	}

	// Ambient roars (~every 20–35s) during Patrol — strictly in 2-legged bipedal stance only (never on 4 legs)
	if (CurrentState == EPSRaptorState::Patrol)
	{
		PatrolAmbientRoarTimer -= DeltaTime;
		if (PatrolAmbientRoarTimer <= 0.f && !Raptor->IsQuadrupedStance())
		{
			PatrolAmbientRoarTimer = FMath::FRandRange(20.f, 35.f);
			Raptor->TriggerAmbientRoar();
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
	FVector EffectiveDest = DestLocation;
	if (UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld()))
	{
		FNavLocation ProjectedLoc;
		if (NavSys->ProjectPointToNavigation(DestLocation, ProjectedLoc, FVector(300.f, 300.f, 250.f)))
		{
			EffectiveDest = ProjectedLoc.Location;
		}
	}

	FAIMoveRequest MoveReq(EffectiveDest);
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
	MoveReq.SetProjectGoalLocation(true);
	MoveReq.SetCanStrafe(true);
	MoveReq.SetAcceptanceRadius(AcceptanceRadius);
	const EPathFollowingRequestResult::Type DirectResult = MoveTo(MoveReq).Code;
	if (DirectResult == EPathFollowingRequestResult::Failed)
	{
		return MoveToLocationSafe(GoalActor->GetActorLocation(), AcceptanceRadius);
	}
	return DirectResult;
}

bool APSRaptorAIController::ShouldEnterSuspiciousLockOn(const FPSPlayerStealthSnapshot& Snapshot, float Distance) const
{
	(void)Distance;
	return Snapshot.IlluminationScore < DeepShadowIlluminationThreshold &&
	       Snapshot.MoveSpeed < StillnessMaxMoveSpeed &&
	       Snapshot.RecentMouseDelta <= StillnessMaxMouseDelta;
}

FString APSRaptorAIController::GetAIDebugSubStatus() const
{
	if (bIsStaringDownPlayer)
	{
		return FString::Printf(TEXT("STARE-DOWN %.1fs"), FMath::Max(0.f, StareDownTimer));
	}
	if (bPatrolCornerCamp)
	{
		return FString::Printf(TEXT("CornerCamp %.1fs"), FMath::Max(0.f, PatrolCornerCampTimer));
	}
	if (bIsInspectingFlare)
	{
		return FString::Printf(TEXT("FlareInspect %.1f/%.1fs"), FlareDistractionTimer, FlareDistractionDuration);
	}

	const APSRaptorCharacter* Raptor = Cast<APSRaptorCharacter>(GetPawn());
	switch (CurrentState)
	{
	case EPSRaptorState::Chase:
		if (ChaseTelegraphTimer > 0.f)
		{
			return FString::Printf(TEXT("Telegraph %.2fs"), ChaseTelegraphTimer);
		}
		if (bCurrentlySeesPlayer)
		{
			return FString::Printf(TEXT("LOS %.0fcm/s"), Raptor ? Raptor->ChaseSpeed : 528.f);
		}
		else
		{
			const float DistToLastKnown = Raptor
				? FVector::Dist2D(Raptor->GetActorLocation(), LastKnownPlayerLocation)
				: 0.f;
			return FString::Printf(TEXT("LOS Lost -> LastKnown %.1fm (%.1fs)"), DistToLastKnown / 100.f, LostSightTimer);
		}

	case EPSRaptorState::Search:
		return FString::Printf(TEXT("%.1f/%.1fs%s"),
			StateElapsedTime,
			SearchDuration,
			bSearchStandingUpScan ? TEXT(" [StandScan]") : TEXT(""));

	case EPSRaptorState::StalkAmbush:
		if (bPostSearchBendDownCamp)
		{
			return bReachedAmbushSpot
				? FString::Printf(TEXT("Roll:Camp %.1f/%.1fs"), AmbushCampElapsed, AmbushCampDuration)
				: TEXT("Roll:Camp -> Vantage");
		}
		if (bUnseenPatrolAmbushCamp)
		{
			return FString::Printf(TEXT("UnseenCamp %.1f/%.1fs"), AmbushCampElapsed, AmbushCampDuration);
		}
		if (bNearbyHidingAmbushCamp)
		{
			return FString::Printf(TEXT("HideCamp %.1f/%.1fs"), AmbushCampElapsed, AmbushCampDuration);
		}
		return FString::Printf(TEXT("Ambush %.1f/%.1fs"), AmbushCampElapsed, AmbushCampDuration);

	case EPSRaptorState::SuspiciousLockOn:
		return bCuriousApproachPhase
			? TEXT("CuriousApproach")
			: FString::Printf(TEXT("Curious %.1f/%.1fs"), LockOnTimer, LockOnDuration);

	case EPSRaptorState::Investigate:
		return bReachedInvestigatePoint
			? FString::Printf(TEXT("Scan %.1f/%.1fs"), InvestigateScanTimer, InvestigateScanDuration)
			: TEXT("ToNoise");

	case EPSRaptorState::Patrol:
		if (bLeavingToDistantZone)
		{
			return TEXT("Roll:Leave -> DistantZone");
		}
		return bIsPatrolPausing
			? FString::Printf(TEXT("StandScan %.1f/%.1fs"), PatrolPauseTimer, PatrolPauseDuration)
			: FString::Printf(TEXT("Roam %.0fcm/s"), PatrolCurrentSpeed);

	default:
		return FString();
	}
}

bool APSRaptorAIController::IsPlayerLookingDirectlyAtRaptor(const APSRaptorCharacter* Raptor, const AActor* PlayerActor) const
{
	const APawn* Player = Cast<APawn>(PlayerActor);
	if (!Raptor || !Player)
	{
		return false;
	}
	UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}

	FVector CamLoc = Player->GetActorLocation() + FVector(0.f, 0.f, 69.f);
	FRotator CamRot = Player->GetControlRotation();
	if (const APlayerController* PlayerPC = Cast<APlayerController>(Player->GetController()))
	{
		PlayerPC->GetPlayerViewPoint(CamLoc, CamRot);
	}

	const FVector RaptorTarget = Raptor->GetActorLocation() + FVector(0.f, 0.f, 80.f);
	const FVector DirToRaptor = (RaptorTarget - CamLoc).GetSafeNormal();
	const FVector CamFwd = CamRot.Vector().GetSafeNormal();
	if (DirToRaptor.IsNearlyZero() || CamFwd.IsNearlyZero())
	{
		return false;
	}

	// Inside player camera view cone (~50 deg half-angle -> dot >= 0.64)
	if (FVector::DotProduct(CamFwd, DirToRaptor) < 0.64f)
	{
		return false;
	}

	// Unobstructed ECC_Visibility LOS so looking at a wall never triggers the gaze surge
	FCollisionQueryParams TraceParams(SCENE_QUERY_STAT(RaptorGazeChaseLOS), false, this);
	TraceParams.AddIgnoredActor(Raptor);
	TraceParams.AddIgnoredActor(Player);
	FHitResult Hit;
	return !World->LineTraceSingleByChannel(Hit, CamLoc, RaptorTarget, ECC_Visibility, TraceParams);
}

FString APSRaptorAIController::GetDinoStatusSubState() const
{
	if (bIsStaringDownPlayer)
	{
		return FString::Printf(TEXT("STARE-DOWN (%.1fs)"), FMath::Max(0.f, StareDownTimer));
	}
	if (bIsBentDownCamping)
	{
		return FString::Printf(TEXT("BENT-DOWN CAMP (%.1fs)"), GetCampOrStareRemainingTime());
	}
	if (bIsInspectingFlare)
	{
		return FString::Printf(TEXT("FLARE INSPECT (%.1fs)"), FMath::Max(0.f, FlareDistractionDuration - FlareDistractionTimer));
	}

	switch (CurrentState)
	{
	case EPSRaptorState::Patrol:           return TEXT("PATROL");
	case EPSRaptorState::Investigate:      return TEXT("INVESTIGATE");
	case EPSRaptorState::SuspiciousLockOn: return TEXT("LOCK-ON");
	case EPSRaptorState::StalkAmbush:      return TEXT("STALK AMBUSH");
	case EPSRaptorState::Chase:            return bIsGazeBoostedChase ? TEXT("CHASE (GAZE SURGE!)") : TEXT("CHASE");
	case EPSRaptorState::Search:           return TEXT("SEARCH");
	case EPSRaptorState::SneakAttack:      return TEXT("SNEAK ATTACK");
	default:                               return TEXT("UNKNOWN");
	}
}

float APSRaptorAIController::GetCampOrStareRemainingTime() const
{
	if (bIsStaringDownPlayer)
	{
		return FMath::Max(0.f, StareDownTimer);
	}
	if (bPatrolCornerCamp)
	{
		return FMath::Max(0.f, PatrolCornerCampTimer);
	}
	if (bIsBentDownCamping)
	{
		return FMath::Max(0.f, AmbushCampDuration - AmbushCampElapsed);
	}
	return 0.f;
}

bool APSRaptorAIController::HeardPlayerRecently(FString& OutTag, float& OutAgeSeconds) const
{
	const UWorld* World = GetWorld();
	if (!World || LastPlayerHeardTime < 0.f)
	{
		OutTag.Empty();
		OutAgeSeconds = 0.f;
		return false;
	}

	const float Age = World->GetTimeSeconds() - LastPlayerHeardTime;
	if (Age >= 0.f && Age <= 8.0f)
	{
		OutTag = LastPlayerHeardTag.IsEmpty() ? TEXT("Noise") : LastPlayerHeardTag;
		OutAgeSeconds = Age;
		return true;
	}

	OutTag.Empty();
	OutAgeSeconds = Age;
	return false;
}

FVector APSRaptorAIController::GetCurrentTargetOrLastKnownLocation() const
{
	if (bCurrentlySeesPlayer && TrackedPlayer.IsValid())
	{
		return TrackedPlayer->GetActorLocation();
	}
	if (!LastKnownPlayerLocation.IsNearlyZero())
	{
		return LastKnownPlayerLocation;
	}
	return LastNoiseLocation;
}
