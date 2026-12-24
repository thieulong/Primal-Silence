#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PSPatrolWaypoint.generated.h"

UCLASS()
class PRIMALSILENCE_API APSPatrolWaypoint : public AActor
{
	GENERATED_BODY()

public:
	APSPatrolWaypoint();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Patrol")
	int32 WaypointIndex = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Patrol")
	FName ZoneName = NAME_None;

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USceneComponent> SceneRoot;
};
