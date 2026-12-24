#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PSSectorBLayoutActor.generated.h"

class APointLight;
class UBoxComponent;
class UInstancedStaticMeshComponent;
class UNavModifierComponent;
class UStaticMesh;

/**
 * Lightweight NavMesh exclusion actor placed over the Zone 3 maintenance crawlspace
 * so the Velociraptor AI never pathfinds into the low-ceiling player-only duct.
 */
UCLASS()
class PRIMALSILENCE_API APSCrawlspaceNavBlocker : public AActor
{
	GENERATED_BODY()

public:
	APSCrawlspaceNavBlocker();

	void ConfigureExtent(const FVector& HalfExtent);

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Navigation")
	TObjectPtr<UBoxComponent> NavExclusionBox;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Navigation")
	TObjectPtr<UNavModifierComponent> NavModifier;
};

/**
 * Procedural greybox builder & ambient light controller for Sector B: Specimen & Genetics Wing
 * (~60m x 50m, 6000x5000 cm, 4 zones, continuous multi-loop layout with zero long dead ends).
 *
 * Call BuildSectorBLayout() in Editor (via Details button or MCP/Python) to populate and save
 * L_SectorB_Greybox.umap, with a BeginPlay safety fallback if played unbuilt.
 */
UCLASS()
class PRIMALSILENCE_API APSSectorBWorldBuilder : public AActor
{
	GENERATED_BODY()

public:
	APSSectorBWorldBuilder();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;

	/** Builds all Sector B architecture, lighting, fog, doors, interactables, waypoints, and Velociraptor. */
	UFUNCTION(CallInEditor, BlueprintCallable, Category = "PrimalSilence|SectorB")
	void BuildSectorBLayout();

	/** Clears all previously spawned Sector B actors and instanced structural geometry. */
	UFUNCTION(CallInEditor, BlueprintCallable, Category = "PrimalSilence|SectorB")
	void ClearSectorBLayout();

	/** If true, builds Sector B automatically on BeginPlay when no geometry has been baked yet. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PrimalSilence|SectorB")
	bool bAutoBuildOnBeginPlayIfEmpty = true;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "PrimalSilence|SectorB")
	bool bHasBuiltGeometry = false;

protected:
	void ApplyGreyboxMaterials();
	void BuildArchitecture();
	void BuildGameplayActors();
	void BuildAtmosphereAndLighting();

	// Helper methods to place axis-aligned boxes in world coordinates [Min..Max].
	void AddBoxInstance(UInstancedStaticMeshComponent* TargetISM, const FVector& MinCorner, const FVector& MaxCorner);
	void AddWallSegment(const FVector& MinCorner, const FVector& MaxCorner);
	void AddWallWithDoorwayX(float WallY, float StartX, float EndX, float DoorCenterX, float DoorWidth = 200.0f, float DoorHeight = 260.0f, float Thickness = 30.0f);
	void AddWallWithDoorwayY(float WallX, float StartY, float EndY, float DoorCenterY, float DoorWidth = 200.0f, float DoorHeight = 260.0f, float Thickness = 30.0f);
	void AddObservationGlassWallX(float WallY, float StartX, float EndX, float Thickness = 24.0f);
	void AddLabDesk(const FVector& CenterBottom, float YawDegrees);

	template <typename T>
	T* SpawnSectorActor(const FVector& Location, const FRotator& Rotation, const FString& Label);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USceneComponent> SceneRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UInstancedStaticMeshComponent> WallInstances;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UInstancedStaticMeshComponent> FloorCeilingInstances;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UInstancedStaticMeshComponent> TrimPillarInstances;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UInstancedStaticMeshComponent> GlassMullionInstances;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UInstancedStaticMeshComponent> GlassCollisionInstances;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UInstancedStaticMeshComponent> HazardAccentInstances;

	UPROPERTY(VisibleAnywhere, Category = "PrimalSilence|SectorB")
	TArray<TWeakObjectPtr<AActor>> SpawnedActors;

	UPROPERTY(VisibleAnywhere, Category = "PrimalSilence|SectorB")
	TArray<TWeakObjectPtr<APointLight>> EmergencyRedLights;

	UPROPERTY(Transient)
	TArray<float> EmergencyLightBaseIntensities;

private:
	float FlickerElapsed = 0.0f;
};
