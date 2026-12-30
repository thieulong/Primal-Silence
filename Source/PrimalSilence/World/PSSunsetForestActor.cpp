#include "World/PSSunsetForestActor.h"

#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/StaticMesh.h"

APSSunsetForestActor::APSSunsetForestActor()
{
	PrimaryActorTick.bCanEverTick = false;

	ForestRoot = CreateDefaultSubobject<USceneComponent>(TEXT("ForestRoot"));
	SetRootComponent(ForestRoot);
}

UHierarchicalInstancedStaticMeshComponent* APSSunsetForestActor::AddHISMComponent(UStaticMesh* Mesh, FName ComponentName)
{
	if (!Mesh)
	{
		return nullptr;
	}

	const FName SafeName = ComponentName.IsNone()
		? MakeUniqueObjectName(this, UHierarchicalInstancedStaticMeshComponent::StaticClass(), TEXT("HISM"))
		: ComponentName;

	UHierarchicalInstancedStaticMeshComponent* HISM = NewObject<UHierarchicalInstancedStaticMeshComponent>(this, SafeName);
	if (!HISM)
	{
		return nullptr;
	}

	HISM->SetStaticMesh(Mesh);
	HISM->SetMobility(EComponentMobility::Static);
	HISM->SetCollisionProfileName(TEXT("NoCollision"));
	HISM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	HISM->SetCanEverAffectNavigation(false);
	HISM->SetFlags(RF_Transactional);
	HISM->SetupAttachment(ForestRoot);
	AddInstanceComponent(HISM);
	ForestComponents.Add(HISM);
	HISM->RegisterComponent();

	return HISM;
}
