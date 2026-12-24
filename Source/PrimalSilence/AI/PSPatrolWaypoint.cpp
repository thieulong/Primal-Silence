#include "AI/PSPatrolWaypoint.h"

APSPatrolWaypoint::APSPatrolWaypoint()
{
	PrimaryActorTick.bCanEverTick = false;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);
}
