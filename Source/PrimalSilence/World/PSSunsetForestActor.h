#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PSSunsetForestActor.generated.h"

class UHierarchicalInstancedStaticMeshComponent;
class USceneComponent;
class UStaticMesh;

UCLASS()
class PRIMALSILENCE_API APSSunsetForestActor : public AActor
{
	GENERATED_BODY()

public:
	APSSunsetForestActor();

	UFUNCTION(BlueprintCallable, Category = "PrimalSilence|Environment")
	UHierarchicalInstancedStaticMeshComponent* AddHISMComponent(UStaticMesh* Mesh, FName ComponentName);

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USceneComponent> ForestRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TArray<TObjectPtr<UHierarchicalInstancedStaticMeshComponent>> ForestComponents;
};
