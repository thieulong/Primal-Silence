#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PSSectorBLayoutActor.generated.h"

class APointLight;
class AStaticMeshActor;
class UBoxComponent;
class UInstancedStaticMeshComponent;
class UNavModifierComponent;
class UStaticMesh;

enum class EPSLightFixtureType : uint8
{
	CeilingFluorescent,
	EmergencyStrobe,
	SpecimenCap,
	WallMonitorSconce
};

/**
 * Lightweight NavMesh exclusion actor placed over Zone 3 maintenance crawlspaces
 * so the Indoraptor AI never pathfinds into low-ceiling player-only ducts.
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
 * Procedural PBR & wrecked-lab world builder for Sector B: Specimen & Genetics Wing
 * (~95m x 75m, 9500x7500 cm, ceiling 480 cm, 4 zones, interconnected multi-loop layout with zero dead ends).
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

	/** Builds all Sector B architecture, wrecked props, PBR materials, locked horror exposure, lighting, fog, audio director, doors, interactables, waypoints, and Indoraptor. */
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
	void ApplyPBRMaterials();
	void BuildArchitecture();
	void BuildPropsAndDetails();
	void BuildGameplayActors();
	void BuildAtmosphereAndLighting();
	void UpdateNavMeshBounds();

	// Helper methods to place axis-aligned or oriented primitives in world coordinates.
	void AddBoxInstance(UInstancedStaticMeshComponent* TargetISM, const FVector& MinCorner, const FVector& MaxCorner);
	void AddRotatedBoxInstance(UInstancedStaticMeshComponent* TargetISM, const FVector& Center, const FVector& Size, const FRotator& Rotation);
	void AddCylinderInstance(UInstancedStaticMeshComponent* TargetISM, const FVector& Center, float Radius, float Height, const FRotator& Rotation = FRotator::ZeroRotator);
	void AddWallSegment(const FVector& MinCorner, const FVector& MaxCorner);
	void AddWallWithDoorwayX(float WallY, float StartX, float EndX, float DoorCenterX, float DoorWidth = 200.0f, float DoorHeight = 385.0f, float Thickness = 30.0f);
	void AddWallWithDoorwayY(float WallX, float StartY, float EndY, float DoorCenterY, float DoorWidth = 200.0f, float DoorHeight = 385.0f, float Thickness = 30.0f);
	void AddObservationGlassWallX(float WallY, float StartX, float EndX, float Thickness = 30.0f);
	void AddObservationGlassWallY(float WallX, float StartY, float EndY, float Thickness = 30.0f);

	// Prop & wrecked-lab builders
	void AddLabDesk(const FVector& CenterBottom, float YawDegrees, bool bIncludeLegacyMonitor = true);
	AStaticMeshActor* SpawnLabPropMesh(
		const TCHAR* MeshAssetPath,
		const FVector& TargetBottomCenter,
		const FRotator& Rotation,
		const FVector& Scale3D,
		const FString& Label,
		bool bEnableCollision = true,
		bool bAffectsNavigation = true);
	void AddOverturnedLabTable(const FVector& CenterBottom, float YawDegrees);
	void AddServerRack(const FVector& CenterBottom, float YawDegrees, bool bAmberLED = false);
	void AddCollapsedServerRack(const FVector& CenterBottom, float YawDegrees, float TiltPitch = 28.0f, float TiltRoll = -52.0f);
	void AddSpecimenCylinder(const FVector& CenterBottom, bool bBreached);
	void AddCargoCrate(const FVector& CenterBottom, const FVector& Size, float YawDegrees = 0.0f);
	void AddOverturnedCart(const FVector& CenterBottom, float YawDegrees);
	void AddRubblePile(const FVector& CenterBottom, float Scale = 1.0f, float YawDegrees = 0.0f);
	void AddBrokenHangingPipe(const FVector& TopAnchor, float DropLength, float TiltPitch = 14.0f, float TiltYaw = 25.0f, float Radius = 13.0f);
	void AddFloorCableRun(const FVector& Start, const FVector& End, float Radius = 4.5f);
	void AddEmergencyBeaconHousing(const FVector& Location);
	void AddCeilingFluorescentFixture(const FVector& LightLocation, bool bAlignY, bool bAmberTube, bool bCyanTube = false);
	void AddEmergencyStrobeFixture(const FVector& LightLocation);
	void AddSpecimenCapFixture(const FVector& LightLocation, bool bBreached);
	void AddWallMonitorSconceFixture(const FVector& LightLocation, const FVector& WallAttachNormal);
	void AddFloorHazardStripeX(float CenterY, float StartX, float EndX, float Width = 22.0f);
	void AddFloorHazardStripeY(float CenterX, float StartY, float EndY, float Width = 22.0f);
	void AddOverheadPipeX(float Y, float Z, float StartX, float EndX, float Radius = 14.0f);
	void AddOverheadPipeY(float X, float Z, float StartY, float EndY, float Radius = 14.0f);

	// Organic PBR Deferred Decals (real ADecalActor projections — zero blocky boxes or sticks)
	void SpawnFloorDecal(const FVector& FloorCenter, float YawDegrees, const FVector& DecalHalfSize, const TCHAR* MaterialAssetPath, const FString& Label, int32 SortOrder = 1);
	void SpawnWallDecal(const FVector& WallSurfacePoint, const FVector& WallNormal, float RollOffsetDeg, const FVector& DecalHalfSize, const TCHAR* MaterialAssetPath, const FString& Label, int32 SortOrder = 2);
	void AddTunnelVentGrillePortal(const FVector& PortalCenter, const FVector& OutwardNormal, float TunnelWidth, float TunnelHeight, float HatchSide = 1.0f);
	void AddIndustrialSteelStairs(float MinX, float MaxX, float LandingMinY, float LandingMaxY, float TopZ, bool bOuterRailOnMinX);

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
	TObjectPtr<UInstancedStaticMeshComponent> RubbleInstances;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UInstancedStaticMeshComponent> TrimPillarInstances;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UInstancedStaticMeshComponent> GlassMullionInstances;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UInstancedStaticMeshComponent> ObservationGlassInstances;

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
	TObjectPtr<UInstancedStaticMeshComponent> GlassShardInstances;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UInstancedStaticMeshComponent> CyanScreenInstances;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UInstancedStaticMeshComponent> AmberScreenInstances;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UInstancedStaticMeshComponent> RedBeaconInstances;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UInstancedStaticMeshComponent> FluorescentTubeInstances;

	UPROPERTY(VisibleAnywhere, Category = "PrimalSilence|SectorB")
	TArray<TWeakObjectPtr<AActor>> SpawnedActors;

	UPROPERTY(VisibleAnywhere, Category = "PrimalSilence|SectorB")
	TArray<TWeakObjectPtr<APointLight>> EmergencyRedLights;

	UPROPERTY(Transient)
	TArray<float> EmergencyLightBaseIntensities;

private:
	float FlickerElapsed = 0.0f;
};
