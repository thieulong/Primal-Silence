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
 * Procedural greybox & prop-rich world builder for Sector B: Specimen & Genetics Wing
 * (~80m x 65m, 8000x6500 cm, ceiling 420 cm, 4 zones, continuous multi-loop layout with zero long dead ends).
 *
 * Call BuildSectorBLayout() in Editor (via Details button or Python) to populate and save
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

	/** Builds all Sector B architecture, props, lighting, fog, audio director, doors, interactables, waypoints, and Velociraptor. */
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
	void BuildPropsAndDetails();
	void BuildGameplayActors();
	void BuildAtmosphereAndLighting();

	// Helper methods to place axis-aligned or oriented primitives in world coordinates.
	void AddBoxInstance(UInstancedStaticMeshComponent* TargetISM, const FVector& MinCorner, const FVector& MaxCorner);
	void AddRotatedBoxInstance(UInstancedStaticMeshComponent* TargetISM, const FVector& Center, const FVector& Size, const FRotator& Rotation);
	void AddCylinderInstance(UInstancedStaticMeshComponent* TargetISM, const FVector& Center, float Radius, float Height, const FRotator& Rotation = FRotator::ZeroRotator);
	void AddWallSegment(const FVector& MinCorner, const FVector& MaxCorner);
	void AddWallWithDoorwayX(float WallY, float StartX, float EndX, float DoorCenterX, float DoorWidth = 200.0f, float DoorHeight = 260.0f, float Thickness = 30.0f);
	void AddWallWithDoorwayY(float WallX, float StartY, float EndY, float DoorCenterY, float DoorWidth = 200.0f, float DoorHeight = 260.0f, float Thickness = 30.0f);
	void AddObservationGlassWallX(float WallY, float StartX, float EndX, float Thickness = 24.0f);
	void AddObservationGlassWallY(float WallX, float StartY, float EndY, float Thickness = 24.0f);

	// Prop builders
	void AddLabDesk(const FVector& CenterBottom, float YawDegrees);
	void AddServerRack(const FVector& CenterBottom, float YawDegrees, bool bAmberLED = false);
	void AddSpecimenCylinder(const FVector& CenterBottom, bool bBreached);
	void AddCargoCrate(const FVector& CenterBottom, const FVector& Size, float YawDegrees = 0.0f);
	void AddOverturnedCart(const FVector& CenterBottom, float YawDegrees);
	void AddFloorHazardStripeX(float CenterY, float StartX, float EndX, float Width = 22.0f);
	void AddFloorHazardStripeY(float CenterX, float StartY, float EndY, float Width = 22.0f);
	void AddOverheadPipeX(float Y, float Z, float StartX, float EndX, float Radius = 14.0f);
	void AddOverheadPipeY(float X, float Z, float StartY, float EndY, float Radius = 14.0f);

	template <typename T>
	T* SpawnSectorActor(const FVector& Location, const FRotator& Rotation, const FString& Label);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USceneComponent> SceneRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UInstancedStaticMeshComponent> WallInstances;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UInstancedStaticMeshComponent> FloorInstances;

	/** Dedicated ceiling ISM component tagged "CeilingMesh" so top-down map screenshots can hide only the ceiling. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UInstancedStaticMeshComponent> CeilingMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UInstancedStaticMeshComponent> TrimPillarInstances;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UInstancedStaticMeshComponent> GlassMullionInstances;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UInstancedStaticMeshComponent> GlassCollisionInstances;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UInstancedStaticMeshComponent> HazardAccentInstances;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UInstancedStaticMeshComponent> HazardRedInstances;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UInstancedStaticMeshComponent> PipeCylinderInstances;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UInstancedStaticMeshComponent> SpecimenGlassInstances;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UInstancedStaticMeshComponent> CyanScreenInstances;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UInstancedStaticMeshComponent> AmberScreenInstances;

	UPROPERTY(VisibleAnywhere, Category = "PrimalSilence|SectorB")
	TArray<TWeakObjectPtr<AActor>> SpawnedActors;

	UPROPERTY(VisibleAnywhere, Category = "PrimalSilence|SectorB")
	TArray<TWeakObjectPtr<APointLight>> EmergencyRedLights;

	UPROPERTY(Transient)
	TArray<float> EmergencyLightBaseIntensities;

private:
	float FlickerElapsed = 0.0f;
};
