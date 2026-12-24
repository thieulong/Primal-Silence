#include "AI/PSEQSHelper.h"

#include "CollisionQueryParams.h"
#include "Engine/World.h"
#include "EnvironmentQuery/EnvQueryManager.h"
#include "NavigationSystem.h"

bool UPSEQSHelper::HasLineOfSight(
	UWorld* World,
	const FVector& ObserverLocation,
	const FVector& TargetLocation,
	const AActor* IgnoreActorA,
	const AActor* IgnoreActorB)
{
	if (!World)
	{
		return false;
	}

	FCollisionQueryParams Params(SCENE_QUERY_STAT(PSEQSHelper_LOS), false);
	if (IgnoreActorA)
	{
		Params.AddIgnoredActor(IgnoreActorA);
	}
	if (IgnoreActorB)
	{
		Params.AddIgnoredActor(IgnoreActorB);
	}

	FHitResult Hit;
	const bool bBlocked = World->LineTraceSingleByChannel(Hit, ObserverLocation, TargetLocation, ECC_Visibility, Params);
	return !bBlocked;
}

bool UPSEQSHelper::FindAmbushPoint(
	UWorld* World,
	const FVector& RaptorLocation,
	const FVector& TargetNoiseLocation,
	AActor* TargetActor,
	AActor* RaptorActor,
	FVector& OutAmbushLocation,
	float MinDist,
	float MaxDist)
{
	if (!World)
	{
		return false;
	}

	UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
	if (!NavSys)
	{
		return false;
	}

	// Touch UEnvQueryManager so native EQS subsystem is initialized/available when queried.
	UEnvQueryManager* EQSManager = UEnvQueryManager::GetCurrent(World);
	(void)EQSManager;

	const FVector EyeOffset(0.f, 0.f, 150.f);
	const FVector RaptorEyeOffset(0.f, 0.f, 120.f);
	const FVector TargetEyePos = TargetActor
		? (TargetActor->GetActorLocation() + EyeOffset)
		: (TargetNoiseLocation + EyeOffset);

	const FVector ProjectionExtent(250.f, 250.f, 300.f);
	constexpr int32 NumAngles = 16;
	const float Radii[] = { MinDist, (MinDist + MaxDist) * 0.5f, MaxDist };

	float BestScore = -FLT_MAX;
	bool bFound = false;

	for (float Radius : Radii)
	{
		for (int32 i = 0; i < NumAngles; ++i)
		{
			const float AngleRad = (2.f * PI * static_cast<float>(i)) / static_cast<float>(NumAngles);
			const FVector Offset(FMath::Cos(AngleRad) * Radius, FMath::Sin(AngleRad) * Radius, 0.f);
			const FVector RawCandidate = TargetNoiseLocation + Offset;

			FNavLocation NavLoc;
			if (!NavSys->ProjectPointToNavigation(RawCandidate, NavLoc, ProjectionExtent))
			{
				continue;
			}

			const FVector Candidate = NavLoc.Location;
			const float DistToTarget = FVector::Dist2D(Candidate, TargetNoiseLocation);
			if (DistToTarget < MinDist * 0.75f || DistToTarget > MaxDist * 1.15f)
			{
				continue;
			}

			float Score = 0.f;

			// 1. Line of sight check: strongly prefer points hidden from the player/noise origin.
			const bool bVisibleToTarget = HasLineOfSight(World, TargetEyePos, Candidate + RaptorEyeOffset, TargetActor, RaptorActor);
			Score += bVisibleToTarget ? -120.f : 120.f;

			// 2. Corner/wall cover heuristic: count nearby walls in 4 cardinal directions.
			int32 NearbyWalls = 0;
			static const FVector CardinalDirs[4] = {
				FVector(1.f, 0.f, 0.f),
				FVector(-1.f, 0.f, 0.f),
				FVector(0.f, 1.f, 0.f),
				FVector(0.f, -1.f, 0.f)
			};

			FCollisionQueryParams WallParams(SCENE_QUERY_STAT(PSEQSHelper_Corner), false);
			if (TargetActor)
			{
				WallParams.AddIgnoredActor(TargetActor);
			}
			if (RaptorActor)
			{
				WallParams.AddIgnoredActor(RaptorActor);
			}

			for (const FVector& Dir : CardinalDirs)
			{
				FHitResult WallHit;
				const FVector Start = Candidate + FVector(0.f, 0.f, 80.f);
				const FVector End = Start + Dir * 220.f;
				if (World->LineTraceSingleByChannel(WallHit, Start, End, ECC_Visibility, WallParams))
				{
					++NearbyWalls;
				}
			}

			if (NearbyWalls == 1 || NearbyWalls == 2)
			{
				Score += 35.f;
			}
			else if (NearbyWalls >= 4)
			{
				Score -= 40.f;
			}

			// 3. Distance sweet-spot (prefer ~900-1100 cm from noise, and closer to the raptor).
			const float IdealDist = FMath::Lerp(MinDist, MaxDist, 0.45f);
			Score -= FMath::Abs(DistToTarget - IdealDist) * 0.04f;

			const float DistFromRaptor = FVector::Dist2D(Candidate, RaptorLocation);
			Score -= DistFromRaptor * 0.025f;

			// Small random jitter so ambush spots vary across runs.
			Score += FMath::FRandRange(-8.f, 8.f);

			if (Score > BestScore)
			{
				BestScore = Score;
				OutAmbushLocation = Candidate;
				bFound = true;
			}
		}
	}

	if (!bFound)
	{
		FNavLocation FallbackLoc;
		if (NavSys->GetRandomReachablePointInRadius(TargetNoiseLocation, MaxDist, FallbackLoc))
		{
			OutAmbushLocation = FallbackLoc.Location;
			bFound = true;
		}
	}

	return bFound;
}

bool UPSEQSHelper::FindSearchPoints(
	UWorld* World,
	const FVector& LastKnownLocation,
	const FVector& LastKnownDirection,
	TArray<FVector>& OutSearchPoints,
	int32 MaxPoints,
	float SearchRadius)
{
	OutSearchPoints.Reset();

	if (!World || MaxPoints <= 0)
	{
		return false;
	}

	UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
	if (!NavSys)
	{
		return false;
	}

	const FVector ProjectionExtent(250.f, 250.f, 300.f);

	auto TryAddPoint = [&](const FVector& RawPoint)
	{
		if (OutSearchPoints.Num() >= MaxPoints)
		{
			return;
		}
		FNavLocation NavLoc;
		if (!NavSys->ProjectPointToNavigation(RawPoint, NavLoc, ProjectionExtent))
		{
			return;
		}
		for (const FVector& Existing : OutSearchPoints)
		{
			if (FVector::DistSquared2D(Existing, NavLoc.Location) < FMath::Square(260.f))
			{
				return;
			}
		}
		OutSearchPoints.Add(NavLoc.Location);
	};

	// Start with a point projected forward along last known movement direction if available.
	FVector ForwardDir = LastKnownDirection.GetSafeNormal2D();
	if (ForwardDir.IsNearlyZero())
	{
		ForwardDir = FVector::ForwardVector;
	}
	TryAddPoint(LastKnownLocation + ForwardDir * (SearchRadius * 0.65f));

	// Add flanking and sweeping points around LastKnownLocation.
	const FVector RightDir(-ForwardDir.Y, ForwardDir.X, 0.f);
	TryAddPoint(LastKnownLocation + RightDir * (SearchRadius * 0.65f));
	TryAddPoint(LastKnownLocation - RightDir * (SearchRadius * 0.65f));
	TryAddPoint(LastKnownLocation - ForwardDir * (SearchRadius * 0.5f));

	// Fill any remaining slots with random reachable points.
	for (int32 Attempt = 0; Attempt < 8 && OutSearchPoints.Num() < MaxPoints; ++Attempt)
	{
		FNavLocation RandomLoc;
		if (NavSys->GetRandomReachablePointInRadius(LastKnownLocation, SearchRadius, RandomLoc))
		{
			TryAddPoint(RandomLoc.Location);
		}
	}

	return OutSearchPoints.Num() > 0;
}
