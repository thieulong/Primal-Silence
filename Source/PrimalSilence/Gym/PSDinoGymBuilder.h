#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PSDinoGymBuilder.generated.h"

class UInstancedStaticMeshComponent;

/**
 * Procedural builder for DinoGym — a bright, clean, well-lit 50m x 50m x 16m
 * Interactive Dinosaur Showcase Gym (expanded for Map 2's larger dinosaur) with:
 * - 1m / 5m metric floor grid (M_PS_WetConcrete + M_PS_DarkLabWall, zero checkerboard)
 * - 1m..10m Scale Reference Wall behind the showcase zone
 * - Glass-Door Barrier Test Corner (framed APSSlidingGlassDoor + observation glass + flanking corridor)
 * - Bright neutral 360-degree studio lighting (locked AutoExposureBias = +3.6f, Min == Max == 0.35f)
 * - ANavMeshBoundsVolume sizing, APlayerStart, and 1 real APSRaptorCharacter
 */
UCLASS()
class PRIMALSILENCE_API APSDinoGymBuilder : public AActor
{
	GENERATED_BODY()

public:
	APSDinoGymBuilder();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;

	/** Constructs the complete 50m x 50m x 16m Dinosaur Showcase Gym in Editor or at runtime. */
	UFUNCTION(CallInEditor, BlueprintCallable, Category = "PrimalSilence|DinoGym")
	void BuildDinoGym();

	/** Clears all spawned Gym actors and instanced structural geometry. */
	UFUNCTION(CallInEditor, BlueprintCallable, Category = "PrimalSilence|DinoGym")
	void ClearDinoGym();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PrimalSilence|DinoGym")
	bool bAutoBuildOnBeginPlayIfEmpty = true;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "PrimalSilence|DinoGym")
	bool bHasBuiltGeometry = false;

protected:
	void ApplyStudioMaterials();
	void BuildArenaGeometry();
	void BuildScaleReferenceWall();
	void BuildGlassBarrierTestCorner();
	void BuildStudioLighting();
	void BuildShowcaseActors();
	void UpdateNavMeshBounds();

	void AddBoxInstance(UInstancedStaticMeshComponent* TargetISM, const FVector& MinCorner, const FVector& MaxCorner);
	void AddObservationGlassPartitionX(float WallY, float StartX, float EndX, float WallHeight = 385.0f, float Thickness = 26.0f);

	template <typename T>
	T* SpawnGymActor(const FVector& Location, const FRotator& Rotation, const FString& Label);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USceneComponent> SceneRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UInstancedStaticMeshComponent> FloorInstances;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UInstancedStaticMeshComponent> GridMinorInstances;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UInstancedStaticMeshComponent> GridMajorInstances;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UInstancedStaticMeshComponent> WallInstances;

	/** Dedicated ceiling ISM component tagged "CeilingMesh" so top-down captures can hide only the ceiling. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UInstancedStaticMeshComponent> CeilingMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UInstancedStaticMeshComponent> TrimFrameInstances;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UInstancedStaticMeshComponent> HazardBarInstances;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UInstancedStaticMeshComponent> BeaconCyanInstances;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UInstancedStaticMeshComponent> BeaconAmberInstances;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UInstancedStaticMeshComponent> StudioLightPanelInstances;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UInstancedStaticMeshComponent> ObservationGlassInstances;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UInstancedStaticMeshComponent> GlassCollisionInstances;

	UPROPERTY(VisibleAnywhere, Category = "PrimalSilence|DinoGym")
	TArray<TWeakObjectPtr<AActor>> SpawnedActors;
};
