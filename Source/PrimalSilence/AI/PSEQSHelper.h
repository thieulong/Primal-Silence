#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "PSEQSHelper.generated.h"

/**
 * Native C++ spatial query helper leveraging UNavigationSystemV1, UEnvQueryManager hooks,
 * and visibility traces to score ambush corners and search sweep points without .uasset EQS files.
 */
UCLASS(BlueprintType)
class PRIMALSILENCE_API UPSEQSHelper : public UObject
{
	GENERATED_BODY()

public:
	/**
	 * Scores candidate NavMesh ambush positions 600-1600 cm from TargetNoiseLocation that are
	 * out of TargetActor's line of sight and near corridor corners/walls.
	 */
	static bool FindAmbushPoint(
		UWorld* World,
		const FVector& RaptorLocation,
		const FVector& TargetNoiseLocation,
		AActor* TargetActor,
		AActor* RaptorActor,
		FVector& OutAmbushLocation,
		float MinDist = 600.f,
		float MaxDist = 1600.f);

	/**
	 * Generates navigable search sweep points around LastKnownLocation, biased along
	 * LastKnownDirection when non-zero.
	 */
	static bool FindSearchPoints(
		UWorld* World,
		const FVector& LastKnownLocation,
		const FVector& LastKnownDirection,
		TArray<FVector>& OutSearchPoints,
		int32 MaxPoints = 4,
		float SearchRadius = 900.f);

	/**
	 * Checks whether TargetLocation has unobstructed visibility to ObserverLocation.
	 */
	static bool HasLineOfSight(
		UWorld* World,
		const FVector& ObserverLocation,
		const FVector& TargetLocation,
		const AActor* IgnoreActorA = nullptr,
		const AActor* IgnoreActorB = nullptr);
};
