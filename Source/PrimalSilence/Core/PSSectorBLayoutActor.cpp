#include "Core/PSSectorBLayoutActor.h"

#include "AI/PSPatrolWaypoint.h"
#include "AI/PSRaptorCharacter.h"
#include "Components/BoxComponent.h"
#include "Components/DecalComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/PSAudioDirector.h"
#include "Core/PSGameMode.h"
#include "Core/PSMaterialHelper.h"
#include "Engine/DecalActor.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/PointLight.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerStart.h"
#include "Interactables/PSBreakerTerminal.h"
#include "Interactables/PSBrokenGlassTrap.h"
#include "Interactables/PSExtractionBulkhead.h"
#include "Interactables/PSFlareBox.h"
#include "Interactables/PSHidingSpot.h"
#include "Interactables/PSLabDoor.h"
#include "Interactables/PSMouseDragDoor.h"
#include "Interactables/PSSlamDoor.h"
#include "Interactables/PSSlidingGlassDoor.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "NavAreas/NavArea_Null.h"
#include "NavMesh/NavMeshBoundsVolume.h"
#include "NavModifierComponent.h"
#include "NavigationSystem.h"
#include "UObject/ConstructorHelpers.h"

namespace SectorBConsts
{
	constexpr float MapSizeX = 9500.0f;
	constexpr float MapSizeY = 7500.0f;
	constexpr float CeilingZ = 480.0f;
	constexpr float FloorThickness = 50.0f;
	constexpr float CeilingThickness = 50.0f;
	constexpr float OuterWallThickness = 40.0f;
	constexpr float InnerWallThickness = 30.0f;
	constexpr float CrawlspaceCeilingZ = 125.0f;
	constexpr float ElevatedVentFloorZ = 155.0f;
	constexpr float ElevatedVentCeilingZ = 285.0f;
}

// ============================================================================
// APSCrawlspaceNavBlocker
// ============================================================================

APSCrawlspaceNavBlocker::APSCrawlspaceNavBlocker()
{
	PrimaryActorTick.bCanEverTick = false;

	NavExclusionBox = CreateDefaultSubobject<UBoxComponent>(TEXT("NavExclusionBox"));
	SetRootComponent(NavExclusionBox);
	NavExclusionBox->SetBoxExtent(FVector(930.0f, 125.0f, 70.0f));
	NavExclusionBox->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	NavExclusionBox->SetCanEverAffectNavigation(true);

	NavModifier = CreateDefaultSubobject<UNavModifierComponent>(TEXT("NavModifier"));
	NavModifier->FailsafeExtent = FVector(930.0f, 125.0f, 70.0f);
	NavModifier->SetAreaClass(UNavArea_Null::StaticClass());
}

void APSCrawlspaceNavBlocker::ConfigureExtent(const FVector& HalfExtent)
{
	if (NavExclusionBox)
	{
		NavExclusionBox->SetBoxExtent(HalfExtent);
	}
	if (NavModifier)
	{
		NavModifier->FailsafeExtent = HalfExtent;
		NavModifier->SetAreaClass(UNavArea_Null::StaticClass());
	}
}

// ============================================================================
// APSSectorBWorldBuilder
// ============================================================================

APSSectorBWorldBuilder::APSSectorBWorldBuilder()
{
	PrimaryActorTick.bCanEverTick = true;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SceneRoot->SetMobility(EComponentMobility::Static);
	SetRootComponent(SceneRoot);

	auto SetupISM = [this](const TCHAR* Name, bool bAffectsNav = true) -> UInstancedStaticMeshComponent*
	{
		UInstancedStaticMeshComponent* Comp = CreateDefaultSubobject<UInstancedStaticMeshComponent>(Name);
		Comp->SetupAttachment(SceneRoot);
		Comp->SetMobility(EComponentMobility::Static);
		Comp->SetCollisionProfileName(TEXT("BlockAll"));
		Comp->SetCanEverAffectNavigation(bAffectsNav);
		return Comp;
	};

	WallInstances = SetupISM(TEXT("WallInstances"));
	FloorInstances = SetupISM(TEXT("FloorInstances"));

	CeilingMesh = SetupISM(TEXT("CeilingMesh"), false);
	CeilingMesh->ComponentTags.Add(FName(TEXT("CeilingMesh")));

	RubbleInstances = SetupISM(TEXT("RubbleInstances"), false);
	TrimPillarInstances = SetupISM(TEXT("TrimPillarInstances"));
	GlassMullionInstances = SetupISM(TEXT("GlassMullionInstances"));
	ObservationGlassInstances = SetupISM(TEXT("ObservationGlassInstances"), false);
	HazardAccentInstances = SetupISM(TEXT("HazardAccentInstances"), false);
	HazardRedInstances = SetupISM(TEXT("HazardRedInstances"), false);
	PipeCylinderInstances = SetupISM(TEXT("PipeCylinderInstances"), false);
	SpecimenGlassInstances = SetupISM(TEXT("SpecimenGlassInstances"));
	GlassShardInstances = SetupISM(TEXT("GlassShardInstances"), false);
	CyanScreenInstances = SetupISM(TEXT("CyanScreenInstances"), false);
	AmberScreenInstances = SetupISM(TEXT("AmberScreenInstances"), false);
	RedBeaconInstances = SetupISM(TEXT("RedBeaconInstances"), false);
	FluorescentTubeInstances = SetupISM(TEXT("FluorescentTubeInstances"), false);

	// Decorative debris, glass shards, hazard stripes, and emissive accents never snag player or Indoraptor NavMesh.
	RubbleInstances->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ObservationGlassInstances->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ObservationGlassInstances->SetCastShadow(false);
	GlassShardInstances->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GlassShardInstances->SetCastShadow(false);
	HazardAccentInstances->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	HazardRedInstances->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	CyanScreenInstances->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	AmberScreenInstances->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	RedBeaconInstances->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FluorescentTubeInstances->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FluorescentTubeInstances->SetCastShadow(false);

	GlassCollisionInstances = SetupISM(TEXT("GlassCollisionInstances"));
	GlassCollisionInstances->SetVisibility(false);
	GlassCollisionInstances->SetHiddenInGame(true);
	GlassCollisionInstances->SetCastShadow(false);
	GlassCollisionInstances->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	GlassCollisionInstances->SetCollisionResponseToAllChannels(ECR_Block);
	// Let player & Indoraptor sight lines pass cleanly through specimen & vestibule observation windows.
	GlassCollisionInstances->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
	GlassCollisionInstances->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMeshAsset(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (CubeMeshAsset.Succeeded())
	{
		WallInstances->SetStaticMesh(CubeMeshAsset.Object);
		FloorInstances->SetStaticMesh(CubeMeshAsset.Object);
		CeilingMesh->SetStaticMesh(CubeMeshAsset.Object);
		RubbleInstances->SetStaticMesh(CubeMeshAsset.Object);
		TrimPillarInstances->SetStaticMesh(CubeMeshAsset.Object);
		GlassMullionInstances->SetStaticMesh(CubeMeshAsset.Object);
		ObservationGlassInstances->SetStaticMesh(CubeMeshAsset.Object);
		GlassCollisionInstances->SetStaticMesh(CubeMeshAsset.Object);
		HazardAccentInstances->SetStaticMesh(CubeMeshAsset.Object);
		HazardRedInstances->SetStaticMesh(CubeMeshAsset.Object);
		GlassShardInstances->SetStaticMesh(CubeMeshAsset.Object);
		CyanScreenInstances->SetStaticMesh(CubeMeshAsset.Object);
		AmberScreenInstances->SetStaticMesh(CubeMeshAsset.Object);
		RedBeaconInstances->SetStaticMesh(CubeMeshAsset.Object);
		FluorescentTubeInstances->SetStaticMesh(CubeMeshAsset.Object);
	}

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderMeshAsset(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (CylinderMeshAsset.Succeeded())
	{
		PipeCylinderInstances->SetStaticMesh(CylinderMeshAsset.Object);
		SpecimenGlassInstances->SetStaticMesh(CylinderMeshAsset.Object);
	}
}

void APSSectorBWorldBuilder::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	ApplyPBRMaterials();
}

void APSSectorBWorldBuilder::BeginPlay()
{
	Super::BeginPlay();

	ApplyPBRMaterials();

	if (bAutoBuildOnBeginPlayIfEmpty && !bHasBuiltGeometry && WallInstances->GetInstanceCount() == 0)
	{
		BuildSectorBLayout();

		if (UWorld* World = GetWorld())
		{
			if (APSGameMode* GM = Cast<APSGameMode>(World->GetAuthGameMode()))
			{
				if (!GM->IsRunRandomizerInitialized())
				{
					GM->InitializeRunRandomizer();
				}
			}
		}
	}

	EmergencyLightBaseIntensities.Reset();
	for (const TWeakObjectPtr<APointLight>& LightPtr : EmergencyRedLights)
	{
		float BaseIntensity = 800.0f;
		if (APointLight* Light = LightPtr.Get())
		{
			if (UPointLightComponent* PLC = Cast<UPointLightComponent>(Light->GetLightComponent()))
			{
				BaseIntensity = PLC->Intensity;
			}
		}
		EmergencyLightBaseIntensities.Add(BaseIntensity);
	}
}

void APSSectorBWorldBuilder::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (EmergencyRedLights.Num() == 0)
	{
		return;
	}

	FlickerElapsed += DeltaTime;

	for (int32 i = 0; i < EmergencyRedLights.Num(); ++i)
	{
		APointLight* Light = EmergencyRedLights[i].Get();
		UPointLightComponent* PLC = Light ? Cast<UPointLightComponent>(Light->GetLightComponent()) : nullptr;
		if (!PLC)
		{
			continue;
		}

		const float BaseIntensity = EmergencyLightBaseIntensities.IsValidIndex(i) ? EmergencyLightBaseIntensities[i] : 800.0f;
		const float Phase = FlickerElapsed * (3.1f + (i % 4) * 1.15f) + static_cast<float>(i) * 1.73f;
		const float Wave = 0.76f + 0.17f * FMath::Sin(Phase) + 0.07f * FMath::Sin(Phase * 5.7f);
		const float Dip = (FMath::Sin(Phase * 0.43f) > 0.92f) ? 0.28f : 1.0f;
		PLC->SetIntensity(BaseIntensity * Wave * Dip);
	}
}

void APSSectorBWorldBuilder::ApplyPBRMaterials()
{
	auto ApplyMat = [this](UInstancedStaticMeshComponent* Comp, const TCHAR* AssetPath, const FLinearColor& Tint, float Emissive = 0.0f)
	{
		if (!Comp)
		{
			return;
		}
		if (UMaterialInstanceDynamic* MID = UPSMaterialHelper::CreateDynamicMaterial(this, AssetPath, Tint, Emissive))
		{
			Comp->SetMaterial(0, MID);
		}
	};

	// Floor & Concrete Rubble -> WetConcrete (lifted base albedo so dark surfaces catch light cleanly)
	ApplyMat(FloorInstances, PSMaterialPaths::WetConcrete, FLinearColor(0.10f, 0.11f, 0.125f, 1.0f), 0.0f);
	ApplyMat(RubbleInstances, PSMaterialPaths::WetConcrete, FLinearColor(0.13f, 0.135f, 0.145f, 1.0f), 0.0f);

	// Walls & Ceiling -> DarkLabWall
	ApplyMat(WallInstances, PSMaterialPaths::DarkLabWall, FLinearColor(0.13f, 0.145f, 0.16f, 1.0f), 0.0f);
	ApplyMat(CeilingMesh, PSMaterialPaths::DarkLabWall, FLinearColor(0.08f, 0.09f, 0.105f, 1.0f), 0.0f);

	// Rusted metal frames, desks, server racks, overturned carts, pipes, cables, crates, ribs -> RustedMetal
	ApplyMat(TrimPillarInstances, PSMaterialPaths::RustedMetal, FLinearColor(0.14f, 0.12f, 0.11f, 1.0f), 0.0f);
	ApplyMat(PipeCylinderInstances, PSMaterialPaths::RustedMetal, FLinearColor(0.15f, 0.13f, 0.12f, 1.0f), 0.0f);
	ApplyMat(GlassMullionInstances, PSMaterialPaths::RustedMetal, FLinearColor(0.11f, 0.14f, 0.16f, 1.0f), 0.0f);

	// Observation windows, containment cylinders, scattered glass shards -> Neutral Smoked ContainmentGlass (0 emissive so red flares & silhouettes reflect eerily)
	ApplyMat(ObservationGlassInstances, PSMaterialPaths::ContainmentGlass, FLinearColor(0.08f, 0.09f, 0.10f, 1.0f), 0.0f);
	ApplyMat(SpecimenGlassInstances, PSMaterialPaths::ContainmentGlass, FLinearColor(0.08f, 0.09f, 0.10f, 1.0f), 0.0f);
	ApplyMat(GlassShardInstances, PSMaterialPaths::ContainmentGlass, FLinearColor(0.08f, 0.09f, 0.10f, 1.0f), 0.0f);

	// Hazard stripes & crawlspace framing -> HazardStripe
	ApplyMat(HazardAccentInstances, PSMaterialPaths::HazardStripe, FLinearColor(0.76f, 0.54f, 0.05f, 1.0f), 0.0f);
	ApplyMat(HazardRedInstances, PSMaterialPaths::HazardStripe, FLinearColor(0.55f, 0.08f, 0.05f, 1.0f), 0.0f);

	// Monitor screens, LED strips, beacon housings, fluorescent tubes -> EmissiveBeacon
	ApplyMat(CyanScreenInstances, PSMaterialPaths::EmissiveBeacon, FLinearColor(0.12f, 0.72f, 0.85f, 1.0f), 2.2f);
	ApplyMat(AmberScreenInstances, PSMaterialPaths::EmissiveBeacon, FLinearColor(0.95f, 0.48f, 0.06f, 1.0f), 2.5f);
	ApplyMat(RedBeaconInstances, PSMaterialPaths::EmissiveBeacon, FLinearColor(1.0f, 0.07f, 0.03f, 1.0f), 4.8f);
	ApplyMat(FluorescentTubeInstances, PSMaterialPaths::EmissiveBeacon, FLinearColor(0.80f, 0.90f, 0.98f, 1.0f), 3.6f);

#if WITH_EDITOR
	// Ensure UE 5.9 on-demand Deferred Decal shaders finish loading from Zen DDC before first draw / SceneCapture2D.
	static const TCHAR* DecalMasterPaths[] = {
		TEXT("/Game/Materials/Decals/M_Decal_Blood.M_Decal_Blood"),
		TEXT("/Game/Materials/Decals/M_Decal_ClawGouge.M_Decal_ClawGouge"),
	};
	for (const TCHAR* DecalMasterPath : DecalMasterPaths)
	{
		if (UMaterialInterface* DecalMaster = LoadObject<UMaterialInterface>(nullptr, DecalMasterPath))
		{
			DecalMaster->EnsureIsComplete();
		}
	}
#endif
}

void APSSectorBWorldBuilder::ClearSectorBLayout()
{
	for (const TWeakObjectPtr<AActor>& ActorPtr : SpawnedActors)
	{
		if (AActor* Actor = ActorPtr.Get())
		{
			Actor->Destroy();
		}
	}
	SpawnedActors.Empty();
	EmergencyRedLights.Empty();
	EmergencyLightBaseIntensities.Empty();

	auto ClearISM = [](UInstancedStaticMeshComponent* Comp)
	{
		if (Comp)
		{
			Comp->ClearInstances();
		}
	};

	ClearISM(WallInstances);
	ClearISM(FloorInstances);
	ClearISM(CeilingMesh);
	ClearISM(RubbleInstances);
	ClearISM(TrimPillarInstances);
	ClearISM(GlassMullionInstances);
	ClearISM(ObservationGlassInstances);
	ClearISM(GlassCollisionInstances);
	ClearISM(HazardAccentInstances);
	ClearISM(HazardRedInstances);
	ClearISM(PipeCylinderInstances);
	ClearISM(SpecimenGlassInstances);
	ClearISM(GlassShardInstances);
	ClearISM(CyanScreenInstances);
	ClearISM(AmberScreenInstances);
	ClearISM(RedBeaconInstances);
	ClearISM(FluorescentTubeInstances);

	bHasBuiltGeometry = false;
}

void APSSectorBWorldBuilder::UpdateNavMeshBounds()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
	const FVector TargetOrigin(4750.0f, 3750.0f, 240.0f);
	const FVector TargetExtent(4950.0f, 3950.0f, 480.0f);

	for (TActorIterator<ANavMeshBoundsVolume> It(World); It; ++It)
	{
		ANavMeshBoundsVolume* NavVol = *It;
		if (!NavVol)
		{
			continue;
		}

		NavVol->SetActorLocationAndRotation(TargetOrigin, FRotator::ZeroRotator);
		// Standard UE brush cube is 200x200x200 cm (half-extent 100cm per 1.0 scale).
		NavVol->SetActorScale3D(TargetExtent / 100.0f);

		if (NavSys)
		{
			NavSys->OnNavigationBoundsUpdated(NavVol);
		}
	}
}

void APSSectorBWorldBuilder::BuildSectorBLayout()
{
	ClearSectorBLayout();

	// Snap builder to world origin so all Sector B coordinates are absolute & deterministic.
	SetActorLocationAndRotation(FVector::ZeroVector, FRotator::ZeroRotator);

	BuildArchitecture();
	BuildPropsAndDetails();
	BuildGameplayActors();
	BuildAtmosphereAndLighting();
	ApplyPBRMaterials();
	UpdateNavMeshBounds();

	bHasBuiltGeometry = true;

	if (UWorld* World = GetWorld())
	{
		if (UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World))
		{
			NavSys->Build();
		}
	}

	UE_LOG(LogTemp, Log, TEXT("PSSectorBWorldBuilder: Built 95m x 75m wrecked Sector B (%d walls, %d trim/props, %d rubble, %d pipes, %d glass shards, %d spawned actors)."),
		WallInstances ? WallInstances->GetInstanceCount() : 0,
		TrimPillarInstances ? TrimPillarInstances->GetInstanceCount() : 0,
		RubbleInstances ? RubbleInstances->GetInstanceCount() : 0,
		PipeCylinderInstances ? PipeCylinderInstances->GetInstanceCount() : 0,
		GlassShardInstances ? GlassShardInstances->GetInstanceCount() : 0,
		SpawnedActors.Num());
}

void APSSectorBWorldBuilder::AddBoxInstance(UInstancedStaticMeshComponent* TargetISM, const FVector& MinCorner, const FVector& MaxCorner)
{
	if (!TargetISM)
	{
		return;
	}

	const FVector Size = MaxCorner - MinCorner;
	if (Size.X <= 0.5f || Size.Y <= 0.5f || Size.Z <= 0.5f)
	{
		return;
	}

	const FVector Center = (MinCorner + MaxCorner) * 0.5f;
	const FVector Scale = Size / 100.0f;
	TargetISM->AddInstance(FTransform(FRotator::ZeroRotator, Center, Scale));
}

void APSSectorBWorldBuilder::AddRotatedBoxInstance(UInstancedStaticMeshComponent* TargetISM, const FVector& Center, const FVector& Size, const FRotator& Rotation)
{
	if (!TargetISM || Size.X <= 0.5f || Size.Y <= 0.5f || Size.Z <= 0.5f)
	{
		return;
	}
	TargetISM->AddInstance(FTransform(Rotation, Center, Size / 100.0f));
}

void APSSectorBWorldBuilder::AddCylinderInstance(UInstancedStaticMeshComponent* TargetISM, const FVector& Center, float Radius, float Height, const FRotator& Rotation)
{
	if (!TargetISM || Radius <= 0.5f || Height <= 0.5f)
	{
		return;
	}
	const FVector Scale(Radius / 50.0f, Radius / 50.0f, Height / 100.0f);
	TargetISM->AddInstance(FTransform(Rotation, Center, Scale));
}

void APSSectorBWorldBuilder::AddWallSegment(const FVector& MinCorner, const FVector& MaxCorner)
{
	AddBoxInstance(WallInstances, MinCorner, MaxCorner);
}

void APSSectorBWorldBuilder::AddWallWithDoorwayX(float WallY, float StartX, float EndX, float DoorCenterX, float DoorWidth, float DoorHeight, float Thickness)
{
	const float HalfT = Thickness * 0.5f;
	const float DoorMinX = DoorCenterX - DoorWidth * 0.5f;
	const float DoorMaxX = DoorCenterX + DoorWidth * 0.5f;

	if (DoorMinX > StartX)
	{
		AddWallSegment(FVector(StartX, WallY - HalfT, 0.0f), FVector(DoorMinX, WallY + HalfT, SectorBConsts::CeilingZ));
	}
	if (EndX > DoorMaxX)
	{
		AddWallSegment(FVector(DoorMaxX, WallY - HalfT, 0.0f), FVector(EndX, WallY + HalfT, SectorBConsts::CeilingZ));
	}
	AddWallSegment(FVector(DoorMinX, WallY - HalfT, DoorHeight), FVector(DoorMaxX, WallY + HalfT, SectorBConsts::CeilingZ));
	AddBoxInstance(HazardRedInstances, FVector(DoorMinX, WallY - HalfT - 4.0f, DoorHeight + 8.0f), FVector(DoorMaxX, WallY + HalfT + 4.0f, DoorHeight + 24.0f));
}

void APSSectorBWorldBuilder::AddWallWithDoorwayY(float WallX, float StartY, float EndY, float DoorCenterY, float DoorWidth, float DoorHeight, float Thickness)
{
	const float HalfT = Thickness * 0.5f;
	const float DoorMinY = DoorCenterY - DoorWidth * 0.5f;
	const float DoorMaxY = DoorCenterY + DoorWidth * 0.5f;

	if (DoorMinY > StartY)
	{
		AddWallSegment(FVector(WallX - HalfT, StartY, 0.0f), FVector(WallX + HalfT, DoorMinY, SectorBConsts::CeilingZ));
	}
	if (EndY > DoorMaxY)
	{
		AddWallSegment(FVector(WallX - HalfT, DoorMaxY, 0.0f), FVector(WallX + HalfT, EndY, SectorBConsts::CeilingZ));
	}
	AddWallSegment(FVector(WallX - HalfT, DoorMinY, DoorHeight), FVector(WallX + HalfT, DoorMaxY, SectorBConsts::CeilingZ));
	AddBoxInstance(HazardRedInstances, FVector(WallX - HalfT - 4.0f, DoorMinY, DoorHeight + 8.0f), FVector(WallX + HalfT + 4.0f, DoorMaxY, DoorHeight + 24.0f));
}

void APSSectorBWorldBuilder::AddObservationGlassWallX(float WallY, float StartX, float EndX, float Thickness)
{
	const float Span = EndX - StartX;
	if (Span <= 20.0f)
	{
		return;
	}

	const float HalfT = Thickness * 0.5f;
	AddWallSegment(FVector(StartX, WallY - HalfT, 0.0f), FVector(EndX, WallY + HalfT, 100.0f));
	AddWallSegment(FVector(StartX, WallY - HalfT, 305.0f), FVector(EndX, WallY + HalfT, SectorBConsts::CeilingZ));

	// Invisible glass collision pane (blocks Pawns/Physics, ignores Visibility/Camera so LOS works!)
	AddBoxInstance(GlassCollisionInstances, FVector(StartX, WallY - 6.0f, 100.0f), FVector(EndX, WallY + 6.0f, 305.0f));
	// Translucent PBR neutral smoked glass visual pane (no collision)
	AddBoxInstance(ObservationGlassInstances, FVector(StartX, WallY - 3.0f, 104.0f), FVector(EndX, WallY + 3.0f, 301.0f));

	// Rusted steel observation sills & evenly spaced vertical mullions flush inside [StartX, EndX]
	AddBoxInstance(GlassMullionInstances, FVector(StartX, WallY - HalfT - 2.0f, 96.0f), FVector(EndX, WallY + HalfT + 2.0f, 108.0f));
	AddBoxInstance(GlassMullionInstances, FVector(StartX, WallY - HalfT - 2.0f, 297.0f), FVector(EndX, WallY + HalfT + 2.0f, 309.0f));

	const int32 NumPanels = FMath::Max(1, FMath::RoundToInt(Span / 260.0f));
	const float MullionHalfW = 8.0f;
	const float UsableStart = StartX + MullionHalfW;
	const float UsableEnd = EndX - MullionHalfW;
	for (int32 i = 0; i <= NumPanels; ++i)
	{
		const float Alpha = static_cast<float>(i) / static_cast<float>(NumPanels);
		const float X = FMath::Lerp(UsableStart, UsableEnd, Alpha);
		AddBoxInstance(GlassMullionInstances, FVector(X - MullionHalfW, WallY - 10.0f, 108.0f), FVector(X + MullionHalfW, WallY + 10.0f, 297.0f));
	}
}

void APSSectorBWorldBuilder::AddObservationGlassWallY(float WallX, float StartY, float EndY, float Thickness)
{
	const float Span = EndY - StartY;
	if (Span <= 20.0f)
	{
		return;
	}

	const float HalfT = Thickness * 0.5f;
	AddWallSegment(FVector(WallX - HalfT, StartY, 0.0f), FVector(WallX + HalfT, EndY, 100.0f));
	AddWallSegment(FVector(WallX - HalfT, StartY, 305.0f), FVector(WallX + HalfT, EndY, SectorBConsts::CeilingZ));

	// Invisible glass collision pane (blocks Pawns/Physics, ignores Visibility/Camera so LOS works!)
	AddBoxInstance(GlassCollisionInstances, FVector(WallX - 6.0f, StartY, 100.0f), FVector(WallX + 6.0f, EndY, 305.0f));
	// Translucent PBR neutral smoked glass visual pane (no collision)
	AddBoxInstance(ObservationGlassInstances, FVector(WallX - 3.0f, StartY, 104.0f), FVector(WallX + 3.0f, EndY, 301.0f));

	// Rusted steel observation sills & evenly spaced vertical mullions flush inside [StartY, EndY]
	AddBoxInstance(GlassMullionInstances, FVector(WallX - HalfT - 2.0f, StartY, 96.0f), FVector(WallX + HalfT + 2.0f, EndY, 108.0f));
	AddBoxInstance(GlassMullionInstances, FVector(WallX - HalfT - 2.0f, StartY, 297.0f), FVector(WallX + HalfT + 2.0f, EndY, 309.0f));

	const int32 NumPanels = FMath::Max(1, FMath::RoundToInt(Span / 260.0f));
	const float MullionHalfW = 8.0f;
	const float UsableStart = StartY + MullionHalfW;
	const float UsableEnd = EndY - MullionHalfW;
	for (int32 i = 0; i <= NumPanels; ++i)
	{
		const float Alpha = static_cast<float>(i) / static_cast<float>(NumPanels);
		const float Y = FMath::Lerp(UsableStart, UsableEnd, Alpha);
		AddBoxInstance(GlassMullionInstances, FVector(WallX - 10.0f, Y - MullionHalfW, 108.0f), FVector(WallX + 10.0f, Y + MullionHalfW, 297.0f));
	}
}

void APSSectorBWorldBuilder::AddLabDesk(const FVector& CenterBottom, float YawDegrees, bool bIncludeLegacyMonitor)
{
	const bool bRotated = FMath::Abs(FMath::Fmod(YawDegrees, 180.0f)) > 45.0f;
	const float HalfX = bRotated ? 55.0f : 115.0f;
	const float HalfY = bRotated ? 115.0f : 55.0f;
	const float TopMinZ = 112.0f;
	const float TopMaxZ = 124.0f;

	AddBoxInstance(TrimPillarInstances,
		FVector(CenterBottom.X - HalfX, CenterBottom.Y - HalfY, TopMinZ),
		FVector(CenterBottom.X + HalfX, CenterBottom.Y + HalfY, TopMaxZ));

	const float LegSize = 14.0f;
	const float OffX = HalfX - LegSize;
	const float OffY = HalfY - LegSize;
	AddBoxInstance(TrimPillarInstances, FVector(CenterBottom.X - OffX - LegSize, CenterBottom.Y - OffY - LegSize, 0.0f), FVector(CenterBottom.X - OffX, CenterBottom.Y - OffY, TopMinZ));
	AddBoxInstance(TrimPillarInstances, FVector(CenterBottom.X + OffX, CenterBottom.Y - OffY - LegSize, 0.0f), FVector(CenterBottom.X + OffX + LegSize, CenterBottom.Y - OffY, TopMinZ));
	AddBoxInstance(TrimPillarInstances, FVector(CenterBottom.X - OffX - LegSize, CenterBottom.Y + OffY, 0.0f), FVector(CenterBottom.X - OffX, CenterBottom.Y + OffY + LegSize, TopMinZ));
	AddBoxInstance(TrimPillarInstances, FVector(CenterBottom.X + OffX, CenterBottom.Y + OffY, 0.0f), FVector(CenterBottom.X + OffX + LegSize, CenterBottom.Y + OffY + LegSize, TopMinZ));

	if (bIncludeLegacyMonitor)
	{
		// Slightly askew broken lab monitor on top of the desk
		AddRotatedBoxInstance(TrimPillarInstances,
			FVector(CenterBottom.X + 12.0f, CenterBottom.Y, TopMaxZ + 19.0f),
			FVector(46.0f, 22.0f, 36.0f),
			FRotator(0.0f, YawDegrees + 14.0f, -6.0f));
		AddRotatedBoxInstance(CyanScreenInstances,
			FVector(CenterBottom.X + 12.0f, CenterBottom.Y, TopMaxZ + 20.0f),
			FVector(40.0f, 25.0f, 28.0f),
			FRotator(0.0f, YawDegrees + 14.0f, -6.0f));
	}
}

AStaticMeshActor* APSSectorBWorldBuilder::SpawnLabPropMesh(
	const TCHAR* MeshAssetPath,
	const FVector& TargetBottomCenter,
	const FRotator& Rotation,
	const FVector& Scale3D,
	const FString& Label,
	bool bEnableCollision,
	bool bAffectsNavigation)
{
	UWorld* World = GetWorld();
	if (!World || !MeshAssetPath)
	{
		return nullptr;
	}

	UStaticMesh* LoadedMesh = LoadObject<UStaticMesh>(nullptr, MeshAssetPath);
	if (!LoadedMesh)
	{
		UE_LOG(LogTemp, Warning, TEXT("PSSectorBWorldBuilder: Failed to load lab prop mesh %s for %s"), MeshAssetPath, *Label);
		return nullptr;
	}

	// Compute exact world-space bounds after scaling & rotating all 8 local bounding corners
	// so every upright or tilted prop sits 100% flush on TargetBottomCenter.Z with centered XY.
	const FBox LocalBounds = LoadedMesh->GetBoundingBox();
	FVector MinCorner(FLT_MAX, FLT_MAX, FLT_MAX);
	FVector MaxCorner(-FLT_MAX, -FLT_MAX, -FLT_MAX);
	const FQuat Quat = Rotation.Quaternion();

	for (int32 CornerIdx = 0; CornerIdx < 8; ++CornerIdx)
	{
		const FVector LocalCorner(
			(CornerIdx & 1) ? LocalBounds.Max.X : LocalBounds.Min.X,
			(CornerIdx & 2) ? LocalBounds.Max.Y : LocalBounds.Min.Y,
			(CornerIdx & 4) ? LocalBounds.Max.Z : LocalBounds.Min.Z);
		const FVector Transformed = Quat.RotateVector(LocalCorner * Scale3D);
		MinCorner.X = FMath::Min(MinCorner.X, Transformed.X);
		MinCorner.Y = FMath::Min(MinCorner.Y, Transformed.Y);
		MinCorner.Z = FMath::Min(MinCorner.Z, Transformed.Z);
		MaxCorner.X = FMath::Max(MaxCorner.X, Transformed.X);
		MaxCorner.Y = FMath::Max(MaxCorner.Y, Transformed.Y);
		MaxCorner.Z = FMath::Max(MaxCorner.Z, Transformed.Z);
	}

	const FVector PivotToBottomCenter(
		(MinCorner.X + MaxCorner.X) * 0.5f,
		(MinCorner.Y + MaxCorner.Y) * 0.5f,
		MinCorner.Z);
	const FVector SpawnLocation = TargetBottomCenter - PivotToBottomCenter;
	const FTransform SpawnTransform(Quat, SpawnLocation, Scale3D);

	AStaticMeshActor* PropActor = World->SpawnActorDeferred<AStaticMeshActor>(
		AStaticMeshActor::StaticClass(),
		SpawnTransform,
		nullptr,
		nullptr,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);

	if (!PropActor)
	{
		return nullptr;
	}

	if (UStaticMeshComponent* MeshComp = PropActor->GetStaticMeshComponent())
	{
		MeshComp->SetMobility(EComponentMobility::Static);
		MeshComp->SetStaticMesh(LoadedMesh);
		if (bEnableCollision)
		{
			MeshComp->SetCollisionProfileName(TEXT("BlockAll"));
			MeshComp->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		}
		else
		{
			MeshComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
		MeshComp->SetCanEverAffectNavigation(bAffectsNavigation);
	}

	PropActor->FinishSpawning(SpawnTransform);
#if WITH_EDITOR
	PropActor->SetActorLabel(Label);
#endif
	SpawnedActors.Add(PropActor);
	return PropActor;
}

void APSSectorBWorldBuilder::AddOverturnedLabTable(const FVector& CenterBottom, float YawDegrees)
{
	// Knocked-over steel lab table on its side for wrecked silhouette & crouch cover
	AddRotatedBoxInstance(TrimPillarInstances,
		CenterBottom + FVector(0.0f, 0.0f, 52.0f),
		FVector(190.0f, 95.0f, 14.0f),
		FRotator(10.0f, YawDegrees, 78.0f));
	AddRotatedBoxInstance(TrimPillarInstances,
		CenterBottom + FVector(-48.0f, 24.0f, 36.0f),
		FVector(14.0f, 14.0f, 96.0f),
		FRotator(10.0f, YawDegrees, -12.0f));
	AddRotatedBoxInstance(TrimPillarInstances,
		CenterBottom + FVector(48.0f, 24.0f, 36.0f),
		FVector(14.0f, 14.0f, 96.0f),
		FRotator(10.0f, YawDegrees, -12.0f));
	// Fallen cracked monitor beside overturned table
	AddRotatedBoxInstance(AmberScreenInstances,
		CenterBottom + FVector(65.0f, -45.0f, 12.0f),
		FVector(36.0f, 28.0f, 14.0f),
		FRotator(8.0f, YawDegrees + 38.0f, 12.0f));
}

void APSSectorBWorldBuilder::AddServerRack(const FVector& CenterBottom, float YawDegrees, bool bAmberLED)
{
	const bool bRotated = FMath::Abs(FMath::Fmod(YawDegrees, 180.0f)) > 45.0f;
	const float HalfX = bRotated ? 50.0f : 90.0f;
	const float HalfY = bRotated ? 90.0f : 50.0f;

	AddBoxInstance(TrimPillarInstances,
		FVector(CenterBottom.X - HalfX, CenterBottom.Y - HalfY, 0.0f),
		FVector(CenterBottom.X + HalfX, CenterBottom.Y + HalfY, 225.0f));

	UInstancedStaticMeshComponent* LEDTarget = bAmberLED ? AmberScreenInstances.Get() : CyanScreenInstances.Get();
	for (int32 Slot = 0; Slot < 3; ++Slot)
	{
		const float Z = 65.0f + Slot * 55.0f;
		if (!bRotated)
		{
			AddBoxInstance(LEDTarget,
				FVector(CenterBottom.X - HalfX + 16.0f, CenterBottom.Y - HalfY - 2.0f, Z),
				FVector(CenterBottom.X + HalfX - 16.0f, CenterBottom.Y + HalfY + 2.0f, Z + 6.0f));
		}
		else
		{
			AddBoxInstance(LEDTarget,
				FVector(CenterBottom.X - HalfX - 2.0f, CenterBottom.Y - HalfY + 16.0f, Z),
				FVector(CenterBottom.X + HalfX + 2.0f, CenterBottom.Y + HalfY - 16.0f, Z + 6.0f));
		}
	}
}

void APSSectorBWorldBuilder::AddCollapsedServerRack(const FVector& CenterBottom, float YawDegrees, float TiltPitch, float TiltRoll)
{
	// Heavy toppled/leaning server cabinet resting at a dramatic angle
	AddRotatedBoxInstance(TrimPillarInstances,
		CenterBottom + FVector(0.0f, 0.0f, 88.0f),
		FVector(175.0f, 96.0f, 215.0f),
		FRotator(TiltPitch, YawDegrees, TiltRoll));
	// Faulty amber LED strip still glowing on the tilted rack
	AddRotatedBoxInstance(AmberScreenInstances,
		CenterBottom + FVector(0.0f, 0.0f, 94.0f),
		FVector(135.0f, 102.0f, 8.0f),
		FRotator(TiltPitch, YawDegrees, TiltRoll));
	// Scattered concrete & metal debris around collapsed rack base
	AddRubblePile(CenterBottom + FVector(65.0f, 55.0f, 0.0f), 0.85f, YawDegrees + 22.0f);
}

void APSSectorBWorldBuilder::AddSpecimenCylinder(const FVector& CenterBottom, bool bBreached)
{
	if (!bBreached)
	{
		// Replace intact placeholder cylinder with imported SM_LabTube containment pod (Scale 46 -> ~175cm dia x 303cm tall)
		const float TubeYaw = (CenterBottom.Y > 3700.0f) ? 180.0f : 0.0f;
		const FString TubeLabel = (CenterBottom.Y > 3700.0f) ? TEXT("PS_LabProp_CryoTube_SE") : TEXT("PS_LabProp_CryoTube_NW");
		if (SpawnLabPropMesh(
			TEXT("/Game/Environment/LabAssets/LabTube/SM_LabTube.SM_LabTube"),
			CenterBottom,
			FRotator(0.0f, TubeYaw, 0.0f),
			FVector(46.0f),
			TubeLabel,
			true,
			true))
		{
			// Anchor top cryo conduit cleanly from pod cap (Z=300) up to CeilingZ (480)
			AddCylinderInstance(PipeCylinderInstances, CenterBottom + FVector(0.0f, 0.0f, 390.0f), 28.0f, 180.0f);
			return;
		}

		// Fallback primitive intact vat if SM_LabTube is unavailable
		AddCylinderInstance(PipeCylinderInstances, CenterBottom + FVector(0.0f, 0.0f, 27.5f), 85.0f, 55.0f);
		AddBoxInstance(HazardAccentInstances,
			CenterBottom + FVector(-88.0f, -88.0f, 44.0f),
			CenterBottom + FVector(88.0f, 88.0f, 54.0f));
		AddCylinderInstance(SpecimenGlassInstances, CenterBottom + FVector(0.0f, 0.0f, 195.0f), 68.0f, 280.0f);
		AddCylinderInstance(PipeCylinderInstances, CenterBottom + FVector(0.0f, 0.0f, 360.0f), 86.0f, 50.0f);
		AddCylinderInstance(PipeCylinderInstances, CenterBottom + FVector(0.0f, 0.0f, 430.0f), 32.0f, 100.0f);
	}
	else
	{
		// Heavy metallic base pedestal (Z = 0..55, radius 85cm)
		AddCylinderInstance(PipeCylinderInstances, CenterBottom + FVector(0.0f, 0.0f, 27.5f), 85.0f, 55.0f);
		AddBoxInstance(HazardAccentInstances,
			CenterBottom + FVector(-88.0f, -88.0f, 44.0f),
			CenterBottom + FVector(88.0f, 88.0f, 54.0f));

		// Breached & tilted specimen cylinder: cracked leaning glass stub, torn ceiling conduit, fallen cap & jagged floor shards!
		AddCylinderInstance(SpecimenGlassInstances, CenterBottom + FVector(6.0f, -4.0f, 92.0f), 68.0f, 82.0f, FRotator(11.0f, 24.0f, -9.0f));
		AddCylinderInstance(PipeCylinderInstances, CenterBottom + FVector(0.0f, 0.0f, 445.0f), 30.0f, 75.0f, FRotator(14.0f, -20.0f, 8.0f));
		// Knocked-off heavy top cap tilted on the floor beside the pedestal
		AddCylinderInstance(PipeCylinderInstances, CenterBottom + FVector(-128.0f, 96.0f, 34.0f), 80.0f, 42.0f, FRotator(24.0f, 38.0f, -20.0f));
		// Jagged glass shards scattered on the wet concrete floor (NoCollision)
		AddRotatedBoxInstance(GlassShardInstances, CenterBottom + FVector(-102.0f, -48.0f, 4.0f), FVector(52.0f, 28.0f, 5.0f), FRotator(3.0f, 26.0f, 5.0f));
		AddRotatedBoxInstance(GlassShardInstances, CenterBottom + FVector(92.0f, 74.0f, 4.0f), FVector(60.0f, 24.0f, 5.0f), FRotator(-4.0f, -42.0f, 3.0f));
		AddRotatedBoxInstance(GlassShardInstances, CenterBottom + FVector(-44.0f, 122.0f, 4.0f), FVector(46.0f, 22.0f, 5.0f), FRotator(2.0f, 68.0f, -4.0f));
		AddRotatedBoxInstance(GlassShardInstances, CenterBottom + FVector(110.0f, -62.0f, 4.0f), FVector(38.0f, 18.0f, 5.0f), FRotator(-3.0f, 15.0f, 4.0f));
		AddRotatedBoxInstance(GlassShardInstances, CenterBottom + FVector(-135.0f, 22.0f, 4.0f), FVector(34.0f, 20.0f, 5.0f), FRotator(4.0f, -72.0f, -2.0f));
	}
}

void APSSectorBWorldBuilder::AddCargoCrate(const FVector& CenterBottom, const FVector& Size, float YawDegrees)
{
	const FVector Center = CenterBottom + FVector(0.0f, 0.0f, Size.Z * 0.5f);
	AddRotatedBoxInstance(TrimPillarInstances, Center, Size, FRotator(0.0f, YawDegrees, 0.0f));
	AddRotatedBoxInstance(HazardAccentInstances,
		CenterBottom + FVector(0.0f, 0.0f, Size.Z - 18.0f),
		FVector(Size.X + 4.0f, Size.Y + 4.0f, 12.0f),
		FRotator(0.0f, YawDegrees, 0.0f));
}

void APSSectorBWorldBuilder::AddOverturnedCart(const FVector& CenterBottom, float YawDegrees)
{
	AddRotatedBoxInstance(TrimPillarInstances,
		CenterBottom + FVector(0.0f, 0.0f, 45.0f),
		FVector(140.0f, 80.0f, 76.0f),
		FRotator(18.0f, YawDegrees, 72.0f));
	AddRotatedBoxInstance(HazardRedInstances,
		CenterBottom + FVector(28.0f, -15.0f, 14.0f),
		FVector(42.0f, 32.0f, 24.0f),
		FRotator(0.0f, YawDegrees + 32.0f, 0.0f));
}

void APSSectorBWorldBuilder::AddRubblePile(const FVector& CenterBottom, float Scale, float YawDegrees)
{
	// Multi-chunk jagged concrete rubble cluster (NoCollision so NavMesh stays 100% clean)
	AddRotatedBoxInstance(RubbleInstances,
		CenterBottom + FVector(0.0f, 0.0f, 14.0f * Scale),
		FVector(68.0f, 52.0f, 28.0f) * Scale,
		FRotator(12.0f, YawDegrees, -9.0f));
	AddRotatedBoxInstance(RubbleInstances,
		CenterBottom + FVector(42.0f * Scale, -26.0f * Scale, 10.0f * Scale),
		FVector(46.0f, 38.0f, 20.0f) * Scale,
		FRotator(-14.0f, YawDegrees + 36.0f, 15.0f));
	AddRotatedBoxInstance(RubbleInstances,
		CenterBottom + FVector(-38.0f * Scale, 30.0f * Scale, 8.0f * Scale),
		FVector(38.0f, 32.0f, 16.0f) * Scale,
		FRotator(18.0f, YawDegrees - 48.0f, 11.0f));
}

void APSSectorBWorldBuilder::AddBrokenHangingPipe(const FVector& TopAnchor, float DropLength, float TiltPitch, float TiltYaw, float Radius)
{
	// Pipe torn loose from the ceiling dangling down into the corridor upper volume
	const FRotator Rot(TiltPitch, TiltYaw, 0.0f);
	const FVector DownDir = Rot.RotateVector(FVector(0.0f, 0.0f, -1.0f));
	const FVector Center = TopAnchor + DownDir * (DropLength * 0.5f);
	AddCylinderInstance(PipeCylinderInstances, Center, Radius, DropLength, Rot);
}

void APSSectorBWorldBuilder::AddFloorCableRun(const FVector& Start, const FVector& End, float Radius)
{
	const FVector Delta = End - Start;
	const float Len = Delta.Size();
	if (Len <= 5.0f)
	{
		return;
	}
	const FVector Center = (Start + End) * 0.5f + FVector(0.0f, 0.0f, Radius);
	const FQuat AlignZ = FQuat::FindBetweenVectors(FVector::UpVector, Delta.GetSafeNormal());
	AddCylinderInstance(PipeCylinderInstances, Center, Radius, Len, AlignZ.Rotator());
}

void APSSectorBWorldBuilder::AddEmergencyBeaconHousing(const FVector& Location)
{
	AddEmergencyStrobeFixture(Location - FVector(0.0f, 0.0f, 14.0f));
}

void APSSectorBWorldBuilder::AddCeilingFluorescentFixture(const FVector& LightLocation, bool bAlignY, bool bAmberTube, bool bCyanTube)
{
	const float CeilingTopZ = SectorBConsts::CeilingZ;
	const float RodBottomZ = LightLocation.Z + 18.0f;
	const float RodHeight = CeilingTopZ - RodBottomZ;
	const float RodCenterZ = (CeilingTopZ + RodBottomZ) * 0.5f;

	// Two vertical steel suspension rods anchored directly from CeilingZ down to Loc.Z + 18
	const FVector RodOffset = bAlignY ? FVector(0.0f, 52.0f, 0.0f) : FVector(52.0f, 0.0f, 0.0f);
	if (RodHeight > 2.0f)
	{
		AddCylinderInstance(PipeCylinderInstances, FVector(LightLocation.X + RodOffset.X, LightLocation.Y + RodOffset.Y, RodCenterZ), 3.0f, RodHeight);
		AddCylinderInstance(PipeCylinderInstances, FVector(LightLocation.X - RodOffset.X, LightLocation.Y - RodOffset.Y, RodCenterZ), 3.0f, RodHeight);
		// Ceiling anchor plates flush against CeilingZ
		AddBoxInstance(TrimPillarInstances,
			FVector(LightLocation.X + RodOffset.X - 8.0f, LightLocation.Y + RodOffset.Y - 8.0f, CeilingTopZ - 4.0f),
			FVector(LightLocation.X + RodOffset.X + 8.0f, LightLocation.Y + RodOffset.Y + 8.0f, CeilingTopZ));
		AddBoxInstance(TrimPillarInstances,
			FVector(LightLocation.X - RodOffset.X - 8.0f, LightLocation.Y - RodOffset.Y - 8.0f, CeilingTopZ - 4.0f),
			FVector(LightLocation.X - RodOffset.X + 8.0f, LightLocation.Y - RodOffset.Y + 8.0f, CeilingTopZ));
	}

	// Metallic industrial housing shroud centered at Loc.Z + 14 (Z = [Loc.Z + 9 .. Loc.Z + 19])
	const float ShroudHalfX = bAlignY ? 14.0f : 70.0f;
	const float ShroudHalfY = bAlignY ? 70.0f : 14.0f;
	AddBoxInstance(TrimPillarInstances,
		FVector(LightLocation.X - ShroudHalfX, LightLocation.Y - ShroudHalfY, LightLocation.Z + 9.0f),
		FVector(LightLocation.X + ShroudHalfX, LightLocation.Y + ShroudHalfY, LightLocation.Z + 19.0f));

	// Emissive light bar tube right at Loc.Z + 6 (Z = [Loc.Z + 3 .. Loc.Z + 9]) directly above APointLight
	const float TubeHalfX = bAlignY ? 7.0f : 62.0f;
	const float TubeHalfY = bAlignY ? 62.0f : 7.0f;
	UInstancedStaticMeshComponent* TubeTarget = FluorescentTubeInstances.Get();
	if (bAmberTube)
	{
		TubeTarget = AmberScreenInstances.Get();
	}
	else if (bCyanTube)
	{
		TubeTarget = CyanScreenInstances.Get();
	}
	AddBoxInstance(TubeTarget,
		FVector(LightLocation.X - TubeHalfX, LightLocation.Y - TubeHalfY, LightLocation.Z + 3.0f),
		FVector(LightLocation.X + TubeHalfX, LightLocation.Y + TubeHalfY, LightLocation.Z + 9.0f));
}

void APSSectorBWorldBuilder::AddEmergencyStrobeFixture(const FVector& LightLocation)
{
	const float CeilingTopZ = SectorBConsts::CeilingZ;
	const float BracketBottomZ = LightLocation.Z + 12.0f;
	const float BracketHeight = CeilingTopZ - BracketBottomZ;
	const float BracketCenterZ = (CeilingTopZ + BracketBottomZ) * 0.5f;

	// Steel mounting conduit & ceiling flange anchored flush to CeilingZ
	if (BracketHeight > 2.0f)
	{
		AddCylinderInstance(PipeCylinderInstances, FVector(LightLocation.X, LightLocation.Y, BracketCenterZ), 4.5f, BracketHeight);
		AddBoxInstance(TrimPillarInstances,
			FVector(LightLocation.X - 14.0f, LightLocation.Y - 14.0f, CeilingTopZ - 4.0f),
			FVector(LightLocation.X + 14.0f, LightLocation.Y + 14.0f, CeilingTopZ));
	}

	// Industrial dark steel strobe housing cap (Z = [Loc.Z + 10 .. Loc.Z + 18]) & bottom guard ring
	AddBoxInstance(TrimPillarInstances,
		FVector(LightLocation.X - 14.0f, LightLocation.Y - 14.0f, LightLocation.Z + 10.0f),
		FVector(LightLocation.X + 14.0f, LightLocation.Y + 14.0f, LightLocation.Z + 18.0f));
	// 4 vertical steel cage bars flanking the red strobe lens
	const float CageOffsets[4][2] = { { -11.0f, -11.0f }, { 11.0f, -11.0f }, { -11.0f, 11.0f }, { 11.0f, 11.0f } };
	for (int32 i = 0; i < 4; ++i)
	{
		AddBoxInstance(TrimPillarInstances,
			FVector(LightLocation.X + CageOffsets[i][0] - 1.5f, LightLocation.Y + CageOffsets[i][1] - 1.5f, LightLocation.Z - 2.0f),
			FVector(LightLocation.X + CageOffsets[i][0] + 1.5f, LightLocation.Y + CageOffsets[i][1] + 1.5f, LightLocation.Z + 10.0f));
	}

	// Glowing red strobe lens centered right at Loc.Z + 4 (Z = [Loc.Z - 1 .. Loc.Z + 9])
	AddBoxInstance(RedBeaconInstances,
		FVector(LightLocation.X - 8.5f, LightLocation.Y - 8.5f, LightLocation.Z - 1.0f),
		FVector(LightLocation.X + 8.5f, LightLocation.Y + 8.5f, LightLocation.Z + 9.0f));
}

void APSSectorBWorldBuilder::AddSpecimenCapFixture(const FVector& LightLocation, bool bBreached)
{
	if (!bBreached)
	{
		// Emissive cyan ring disc recessed flush under the intact specimen cylinder's metallic top cap (Z = 330..336)
		AddBoxInstance(CyanScreenInstances,
			FVector(LightLocation.X - 28.0f, LightLocation.Y - 28.0f, 330.0f),
			FVector(LightLocation.X + 28.0f, LightLocation.Y + 28.0f, 336.0f));
	}
	else
	{
		// Faulty amber emitter core nested inside the breached specimen pedestal (Z = 55..63)
		AddBoxInstance(AmberScreenInstances,
			FVector(LightLocation.X - 22.0f, LightLocation.Y - 22.0f, 55.0f),
			FVector(LightLocation.X + 22.0f, LightLocation.Y + 22.0f, 63.0f));
	}
}

void APSSectorBWorldBuilder::AddWallMonitorSconceFixture(const FVector& LightLocation, const FVector& WallAttachNormal)
{
	// Anchor sconce housing flush to the adjacent wall (default North wall facing +Y) right above LightLocation
	const FVector WallDir = WallAttachNormal.GetSafeNormal();
	const bool bAlongXWall = FMath::Abs(WallDir.Y) >= FMath::Abs(WallDir.X);
	const FVector WallPoint = LightLocation - WallDir * 36.0f;

	if (bAlongXWall)
	{
		const float MinY = FMath::Min(WallPoint.Y, LightLocation.Y);
		const float MaxY = FMath::Max(WallPoint.Y, LightLocation.Y);
		// Mounting bracket & metallic sconce hood flush against wall above light
		AddBoxInstance(TrimPillarInstances,
			FVector(LightLocation.X - 75.0f, MinY, LightLocation.Z + 8.0f),
			FVector(LightLocation.X + 75.0f, MaxY + 4.0f, LightLocation.Z + 18.0f));
		// Emissive cyan sconce light strip on underside of hood
		AddBoxInstance(CyanScreenInstances,
			FVector(LightLocation.X - 66.0f, MinY + 6.0f, LightLocation.Z + 4.0f),
			FVector(LightLocation.X + 66.0f, MaxY, LightLocation.Z + 8.0f));
	}
	else
	{
		const float MinX = FMath::Min(WallPoint.X, LightLocation.X);
		const float MaxX = FMath::Max(WallPoint.X, LightLocation.X);
		AddBoxInstance(TrimPillarInstances,
			FVector(MinX, LightLocation.Y - 75.0f, LightLocation.Z + 8.0f),
			FVector(MaxX + 4.0f, LightLocation.Y + 75.0f, LightLocation.Z + 18.0f));
		AddBoxInstance(CyanScreenInstances,
			FVector(MinX + 6.0f, LightLocation.Y - 66.0f, LightLocation.Z + 4.0f),
			FVector(MaxX, LightLocation.Y + 66.0f, LightLocation.Z + 8.0f));
	}
}

void APSSectorBWorldBuilder::AddFloorHazardStripeX(float CenterY, float StartX, float EndX, float Width)
{
	const float HalfW = Width * 0.5f;
	AddBoxInstance(HazardAccentInstances, FVector(StartX, CenterY - HalfW, 0.5f), FVector(EndX, CenterY + HalfW, 2.0f));
}

void APSSectorBWorldBuilder::AddFloorHazardStripeY(float CenterX, float StartY, float EndY, float Width)
{
	const float HalfW = Width * 0.5f;
	AddBoxInstance(HazardAccentInstances, FVector(CenterX - HalfW, StartY, 0.5f), FVector(CenterX + HalfW, EndY, 2.0f));
}

void APSSectorBWorldBuilder::AddOverheadPipeX(float Y, float Z, float StartX, float EndX, float Radius)
{
	const float Len = EndX - StartX;
	if (Len <= 1.0f)
	{
		return;
	}
	AddCylinderInstance(PipeCylinderInstances, FVector((StartX + EndX) * 0.5f, Y, Z), Radius, Len, FRotator(90.0f, 0.0f, 0.0f));
}

void APSSectorBWorldBuilder::AddOverheadPipeY(float X, float Z, float StartY, float EndY, float Radius)
{
	const float Len = EndY - StartY;
	if (Len <= 1.0f)
	{
		return;
	}
	AddCylinderInstance(PipeCylinderInstances, FVector(X, (StartY + EndY) * 0.5f, Z), Radius, Len, FRotator(0.0f, 0.0f, 90.0f));
}

void APSSectorBWorldBuilder::SpawnFloorDecal(
	const FVector& FloorCenter,
	float YawDegrees,
	const FVector& DecalHalfSize,
	const TCHAR* MaterialAssetPath,
	const FString& Label,
	int32 SortOrder)
{
	UMaterialInterface* DecalMat = LoadObject<UMaterialInterface>(nullptr, MaterialAssetPath);
	if (!DecalMat)
	{
		UE_LOG(LogTemp, Warning, TEXT("PSSectorBWorldBuilder: Failed to load floor decal material %s"), MaterialAssetPath);
		return;
	}
#if WITH_EDITOR
	DecalMat->EnsureIsComplete();
	if (UMaterial* BaseMat = DecalMat->GetMaterial())
	{
		BaseMat->EnsureIsComplete();
	}
#endif

	// Spawn with Identity rotation and set exact world rotation on the actor/root DecalComponent
	// so ADecalActor's CDO RelativeRotation(-90, 0, 0) never double-rotates the projection axis.
	// Pitch = -90 projects local +X straight down (-Z) onto the concrete floor.
	if (ADecalActor* DecalActor = SpawnSectorActor<ADecalActor>(FloorCenter, FRotator::ZeroRotator, Label))
	{
		const FRotator FloorRot(-90.0f, YawDegrees, 0.0f);
		DecalActor->SetActorLocationAndRotation(FloorCenter, FloorRot);
		if (UDecalComponent* DecalComp = DecalActor->GetDecal())
		{
			DecalComp->SetWorldRotation(FloorRot);
			DecalComp->SetDecalMaterial(DecalMat);
			DecalComp->DecalSize = DecalHalfSize;
			DecalComp->SortOrder = SortOrder;
			DecalComp->FadeScreenSize = 0.0005f;
			DecalComp->MarkRenderStateDirty();
		}
	}
}

void APSSectorBWorldBuilder::SpawnWallDecal(
	const FVector& WallSurfacePoint,
	const FVector& WallNormal,
	float RollOffsetDeg,
	const FVector& DecalHalfSize,
	const TCHAR* MaterialAssetPath,
	const FString& Label,
	int32 SortOrder)
{
	UMaterialInterface* DecalMat = LoadObject<UMaterialInterface>(nullptr, MaterialAssetPath);
	if (!DecalMat)
	{
		UE_LOG(LogTemp, Warning, TEXT("PSSectorBWorldBuilder: Failed to load wall decal material %s"), MaterialAssetPath);
		return;
	}
#if WITH_EDITOR
	DecalMat->EnsureIsComplete();
	if (UMaterial* BaseMat = DecalMat->GetMaterial())
	{
		BaseMat->EnsureIsComplete();
	}
#endif

	// Local +X projects INTO the wall (-WallNormal).
	// In UE DeferredDecal.usf, DecalUV = (DecalVector.z, DecalVector.y), so a +90 deg Roll aligns
	// texture V=0..1 top-to-bottom along world +Z..-Z (gravity drips & vertical claw slashes upright).
	// Spawn with Identity rotation and explicitly SetWorldRotation to override ADecalActor's CDO (-90, 0, 0).
	const FVector IntoWall = (-WallNormal).GetSafeNormal();
	const FRotator BaseRot = IntoWall.Rotation();
	const FRotator DecalRot(0.0f, BaseRot.Yaw, 90.0f + RollOffsetDeg);

	if (ADecalActor* DecalActor = SpawnSectorActor<ADecalActor>(WallSurfacePoint, FRotator::ZeroRotator, Label))
	{
		DecalActor->SetActorLocationAndRotation(WallSurfacePoint, DecalRot);
		if (UDecalComponent* DecalComp = DecalActor->GetDecal())
		{
			DecalComp->SetWorldRotation(DecalRot);
			DecalComp->SetDecalMaterial(DecalMat);
			DecalComp->DecalSize = DecalHalfSize;
			DecalComp->SortOrder = SortOrder;
			DecalComp->FadeScreenSize = 0.0005f;
			DecalComp->MarkRenderStateDirty();
		}
	}
}

void APSSectorBWorldBuilder::AddTunnelVentGrillePortal(const FVector& PortalCenter, const FVector& OutwardNormal, float TunnelWidth, float TunnelHeight, float HatchSide)
{
	const FVector Normal = OutwardNormal.GetSafeNormal();
	const FVector Right = FVector::CrossProduct(FVector::UpVector, Normal).GetSafeNormal();
	const FRotator FacingRot = Normal.Rotation();
	const float HalfW = TunnelWidth * 0.5f;

	// Heavy metallic duct frame posts flanking the crawl opening (flush with inner edges so clear lane stays wide)
	AddRotatedBoxInstance(TrimPillarInstances,
		PortalCenter - Right * (HalfW + 6.0f) + FVector(0.0f, 0.0f, TunnelHeight * 0.5f),
		FVector(24.0f, 12.0f, TunnelHeight + 12.0f),
		FacingRot);
	AddRotatedBoxInstance(TrimPillarInstances,
		PortalCenter + Right * (HalfW + 6.0f) + FVector(0.0f, 0.0f, TunnelHeight * 0.5f),
		FVector(24.0f, 12.0f, TunnelHeight + 12.0f),
		FacingRot);
	// Top metallic duct sill bar at TunnelHeight
	AddRotatedBoxInstance(TrimPillarInstances,
		PortalCenter + FVector(0.0f, 0.0f, TunnelHeight + 6.0f),
		FVector(26.0f, TunnelWidth + 24.0f, 12.0f),
		FacingRot);

	// Overhead industrial HVAC louver vent grille mounted above the crawl opening (Z = TunnelHeight + 38..100)
	for (int32 Slat = 0; Slat < 5; ++Slat)
	{
		const float SlatZ = TunnelHeight + 44.0f + (Slat * 13.0f);
		AddRotatedBoxInstance(TrimPillarInstances,
			PortalCenter + Normal * 8.0f + FVector(0.0f, 0.0f, SlatZ),
			FVector(10.0f, TunnelWidth - 16.0f, 5.0f),
			FRotator(FacingRot.Pitch, FacingRot.Yaw, FacingRot.Roll));
	}

	// Propped-open metallic vent grille hatch resting safely beside the portal (NoCollision framing outside crawl lane)
	const FVector HatchCenter = PortalCenter + Right * (HatchSide * (HalfW + 32.0f)) + Normal * 22.0f + FVector(0.0f, 0.0f, 52.0f);
	AddRotatedBoxInstance(RubbleInstances, HatchCenter, FVector(6.0f, 54.0f, 102.0f), FRotator(0.0f, FacingRot.Yaw + (68.0f * HatchSide), -8.0f));
}

void APSSectorBWorldBuilder::AddIndustrialSteelStairs(float MinX, float MaxX, float LandingMinY, float LandingMaxY, float TopZ, bool bOuterRailOnMinX)
{
	// Walkable industrial steel staircase: upper landing + 7 smooth walkable steps (22.14 cm riser <= 28 cm, 35 cm tread)
	// descending toward +Y so the player walks smoothly up to Z = 155 cm without jumping!
	constexpr int32 NumSteps = 7;
	constexpr float TreadDepth = 35.0f;
	const float StepRise = TopZ / static_cast<float>(NumSteps); // 22.14 cm <= 28 cm
	const float RailXMin = bOuterRailOnMinX ? MinX : (MaxX - 10.0f);
	const float RailXMax = bOuterRailOnMinX ? (MinX + 10.0f) : MaxX;

	// 1. Upper steel landing deck (Z = [TopZ - 12 .. TopZ]) + 4 sturdy corner legs down to floor
	AddBoxInstance(TrimPillarInstances, FVector(MinX, LandingMinY, TopZ - 12.0f), FVector(MaxX, LandingMaxY, TopZ));
	AddBoxInstance(TrimPillarInstances, FVector(MinX, LandingMinY, 0.0f), FVector(MinX + 14.0f, LandingMinY + 14.0f, TopZ - 12.0f));
	AddBoxInstance(TrimPillarInstances, FVector(MaxX - 14.0f, LandingMinY, 0.0f), FVector(MaxX, LandingMinY + 14.0f, TopZ - 12.0f));
	AddBoxInstance(TrimPillarInstances, FVector(MinX, LandingMaxY - 14.0f, 0.0f), FVector(MinX + 14.0f, LandingMaxY, TopZ - 12.0f));
	AddBoxInstance(TrimPillarInstances, FVector(MaxX - 14.0f, LandingMaxY - 14.0f, 0.0f), FVector(MaxX, LandingMaxY, TopZ - 12.0f));
	// Yellow hazard edge stripe along landing lip
	AddBoxInstance(HazardAccentInstances, FVector(MinX + 6.0f, LandingMaxY - 12.0f, TopZ + 0.5f), FVector(MaxX - 6.0f, LandingMaxY, TopZ + 2.0f));

	// Upper landing safety rail on North side (LandingMinY) & outer side (OuterX)
	AddBoxInstance(TrimPillarInstances, FVector(MinX, LandingMinY, TopZ), FVector(MinX + 8.0f, LandingMinY + 8.0f, TopZ + 96.0f));
	AddBoxInstance(TrimPillarInstances, FVector(MaxX - 8.0f, LandingMinY, TopZ), FVector(MaxX, LandingMinY + 8.0f, TopZ + 96.0f));
	AddBoxInstance(TrimPillarInstances, FVector(MinX, LandingMinY, TopZ + 88.0f), FVector(MaxX, LandingMinY + 8.0f, TopZ + 96.0f));
	AddBoxInstance(TrimPillarInstances, FVector(RailXMin, LandingMinY, TopZ + 88.0f), FVector(RailXMax, LandingMaxY, TopZ + 96.0f));
	AddBoxInstance(TrimPillarInstances, FVector(RailXMin, LandingMaxY - 8.0f, TopZ), FVector(RailXMax, LandingMaxY, TopZ + 96.0f));

	// 2. Seven solid walkable steel steps descending South (+Y)
	for (int32 i = 0; i < NumSteps; ++i)
	{
		// Step 0 is highest (just below landing), Step NumSteps-1 is lowest (right off floor)
		const float StepTopZ = TopZ - static_cast<float>(i + 1) * StepRise;
		const float StepMinY = LandingMaxY + static_cast<float>(i) * TreadDepth;
		const float StepMaxY = StepMinY + TreadDepth;

		// Solid grounded step block (clean simple box collision, zero toe snagging!)
		AddBoxInstance(TrimPillarInstances, FVector(MinX + 6.0f, StepMinY, 0.0f), FVector(MaxX - 6.0f, StepMaxY, StepTopZ));
		// Subtle yellow hazard nosing on top step & bottom step
		if (i == 0 || i == NumSteps - 1)
		{
			AddBoxInstance(HazardAccentInstances, FVector(MinX + 10.0f, StepMaxY - 8.0f, StepTopZ + 0.5f), FVector(MaxX - 10.0f, StepMaxY, StepTopZ + 2.0f));
		}
	}

	// 3. Angled steel side stringers & tubular outer handrail
	const float RunLenY = static_cast<float>(NumSteps) * TreadDepth; // 245 cm
	const float StairAngleDeg = FMath::RadiansToDegrees(FMath::Atan2(TopZ, RunLenY)); // ~32.3 deg
	const float DiagLen = FMath::Sqrt(TopZ * TopZ + RunLenY * RunLenY);
	const float MidY = LandingMaxY + RunLenY * 0.5f;

	// Left & Right side stringer beams
	AddRotatedBoxInstance(TrimPillarInstances,
		FVector(MinX + 4.0f, MidY, TopZ * 0.5f - 4.0f),
		FVector(8.0f, DiagLen + 14.0f, 18.0f),
		FRotator(0.0f, 0.0f, StairAngleDeg));
	AddRotatedBoxInstance(TrimPillarInstances,
		FVector(MaxX - 4.0f, MidY, TopZ * 0.5f - 4.0f),
		FVector(8.0f, DiagLen + 14.0f, 18.0f),
		FRotator(0.0f, 0.0f, StairAngleDeg));

	// Outer angled handrail + bottom stanchion post
	const float RailCenterX = bOuterRailOnMinX ? (MinX + 5.0f) : (MaxX - 5.0f);
	AddRotatedBoxInstance(TrimPillarInstances,
		FVector(RailCenterX, MidY, TopZ * 0.5f + 86.0f),
		FVector(8.0f, DiagLen + 10.0f, 7.0f),
		FRotator(0.0f, 0.0f, StairAngleDeg));
	AddBoxInstance(TrimPillarInstances,
		FVector(RailXMin, LandingMaxY + RunLenY - 8.0f, 0.0f),
		FVector(RailXMax, LandingMaxY + RunLenY, 92.0f));
	// Mid-flight stanchion post
	AddBoxInstance(TrimPillarInstances,
		FVector(RailXMin, MidY - 4.0f, TopZ * 0.5f),
		FVector(RailXMax, MidY + 4.0f, TopZ * 0.5f + 90.0f));
}

void APSSectorBWorldBuilder::BuildArchitecture()
{
	using namespace SectorBConsts;

	// =========================================================================
	// 1. MASTER FLOOR & SEPARATE ENCLOSED CEILING (95m x 75m = 9500 x 7500 cm)
	//    CeilingMesh is separate & tagged "CeilingMesh" for top-down map captures.
	// =========================================================================
	AddBoxInstance(FloorInstances, FVector(-50.0f, -50.0f, -FloorThickness), FVector(MapSizeX + 50.0f, MapSizeY + 50.0f, 0.0f));
	AddBoxInstance(CeilingMesh, FVector(-50.0f, -50.0f, CeilingZ), FVector(MapSizeX + 50.0f, MapSizeY + 50.0f, CeilingZ + CeilingThickness));

	// =========================================================================
	// 2. ZONE 1: INTAKE AIRLOCK & SECURITY VESTIBULE (West, X=[0..1600], Y=[2200..5200])
	//    Endpoints snapped cleanly to X=1585 (West face of X=1600 boundary wall) so zero corner z-fighting!
	// =========================================================================
	AddWallSegment(FVector(0.0f, 2200.0f, 0.0f), FVector(OuterWallThickness, 5200.0f, CeilingZ));
	AddWallSegment(FVector(0.0f, 2200.0f - OuterWallThickness, 0.0f), FVector(1600.0f - 15.0f, 2200.0f, CeilingZ));
	AddWallSegment(FVector(0.0f, 5200.0f, 0.0f), FVector(1600.0f - 15.0f, 5200.0f + OuterWallThickness, CeilingZ));

	// Zone 1 -> Zone 2 East boundary wall at X=1600 (also Zone 2's West perimeter Y=[300..7200]):
	// - Y=[300..2300]: Solid West wall of Zone 2 North Side Lab
	// - Y=[2300..3520]: Observation Glass Viewport looking into Zone 2 Specimen Hub
	// - Y=[3520..3880]: Intake Shutter Doorway centered at Y=3700 (width 200cm, height 318cm)
	// - Y=[3880..5100]: Secondary Observation Glass Viewport
	// - Y=[5100..7200]: Solid West wall of Zone 2 South Side Lab
	AddWallSegment(FVector(1600.0f - 15.0f, 300.0f, 0.0f), FVector(1600.0f + 15.0f, 2300.0f, CeilingZ));
	AddObservationGlassWallY(1600.0f, 2300.0f, 3520.0f, InnerWallThickness);
	AddWallWithDoorwayY(1600.0f, 3520.0f, 3880.0f, 3700.0f, 200.0f, 385.0f, InnerWallThickness);
	AddObservationGlassWallY(1600.0f, 3880.0f, 5100.0f, InnerWallThickness);
	AddWallSegment(FVector(1600.0f - 15.0f, 5100.0f, 0.0f), FVector(1600.0f + 15.0f, 7200.0f, CeilingZ));

	// =========================================================================
	// 3. ZONE 2: CRYO-SPECIMEN OBSERVATION HUB + NORTH/SOUTH SIDE LABS
	//    X=[1600..5200], Y=[300..7200]
	// =========================================================================
	// Outer North & South perimeter walls spanning Zones 2, 3, and 4 (flush with X=1585 West face and X=9240 East face)
	AddWallSegment(FVector(1600.0f - 15.0f, 300.0f - OuterWallThickness, 0.0f), FVector(9200.0f + OuterWallThickness, 300.0f, CeilingZ));
	AddWallSegment(FVector(1600.0f - 15.0f, 7200.0f, 0.0f), FVector(9200.0f + OuterWallThickness, 7200.0f + OuterWallThickness, CeilingZ));

	// Central Cryo-Specimen Observation Room (X=[2500..4300], Y=[2500..4900])
	// 4 structural corner posts at exact snapped corners eliminate any glass wall corner overlap/z-fighting
	const FVector ObsCorners[4] = {
		FVector(2500.0f, 2500.0f, 0.0f),
		FVector(4300.0f, 2500.0f, 0.0f),
		FVector(2500.0f, 4900.0f, 0.0f),
		FVector(4300.0f, 4900.0f, 0.0f)
	};
	for (const FVector& Corner : ObsCorners)
	{
		AddBoxInstance(TrimPillarInstances,
			FVector(Corner.X - 18.0f, Corner.Y - 18.0f, 0.0f),
			FVector(Corner.X + 18.0f, Corner.Y + 18.0f, CeilingZ));
	}
	AddObservationGlassWallX(2500.0f, 2518.0f, 4282.0f, InnerWallThickness);
	AddObservationGlassWallX(4900.0f, 2518.0f, 4282.0f, InnerWallThickness);
	// West wall (X=2500): Glass flanking an open 300cm central archway at Y=3700 (385cm +30% Indoraptor clearance)
	AddObservationGlassWallY(2500.0f, 2518.0f, 3510.0f, InnerWallThickness);
	AddWallWithDoorwayY(2500.0f, 3510.0f, 3890.0f, 3700.0f, 300.0f, 385.0f, InnerWallThickness);
	AddObservationGlassWallY(2500.0f, 3890.0f, 4882.0f, InnerWallThickness);
	// East wall (X=4300): Glass flanking an open 300cm central archway at Y=3700 (385cm +30% Indoraptor clearance)
	AddObservationGlassWallY(4300.0f, 2518.0f, 3510.0f, InnerWallThickness);
	AddWallWithDoorwayY(4300.0f, 3510.0f, 3890.0f, 3700.0f, 300.0f, 385.0f, InnerWallThickness);
	AddObservationGlassWallY(4300.0f, 3890.0f, 4882.0f, InnerWallThickness);

	// Central Specimen Pillar at (3400, 3700) holding Emergency Flare Box #1 on West face
	AddBoxInstance(TrimPillarInstances, FVector(3310.0f, 3610.0f, 0.0f), FVector(3490.0f, 3790.0f, CeilingZ));
	AddBoxInstance(HazardAccentInstances, FVector(3306.0f, 3606.0f, 185.0f), FVector(3494.0f, 3794.0f, 205.0f));

	// North Side Lab Flanking Partition (Y=1300, X=[1615..5185]) with TWO 280cm Sliding Glass Doorways at X=2250 & X=4550
	AddWallWithDoorwayX(1300.0f, 1615.0f, 2850.0f, 2250.0f, 280.0f, 385.0f, InnerWallThickness);
	AddObservationGlassWallX(1300.0f, 2850.0f, 3950.0f, InnerWallThickness);
	AddWallWithDoorwayX(1300.0f, 3950.0f, 5185.0f, 4550.0f, 280.0f, 385.0f, InnerWallThickness);

	// South Side Lab Flanking Partition (Y=6100, X=[1615..5185]) with TWO 280cm Sliding Glass Doorways at X=2250 & X=4550
	AddWallWithDoorwayX(6100.0f, 1615.0f, 2850.0f, 2250.0f, 280.0f, 385.0f, InnerWallThickness);
	AddObservationGlassWallX(6100.0f, 2850.0f, 3950.0f, InnerWallThickness);
	AddWallWithDoorwayX(6100.0f, 3950.0f, 5185.0f, 4550.0f, 280.0f, 385.0f, InnerWallThickness);

	// Two Main Loop Choke-Point Bulkhead Partitions for APSSlamDoor #1 (North) and #2 (South), 385cm clearance
	AddWallWithDoorwayY(3400.0f, 1315.0f, 2485.0f, 1900.0f, 210.0f, 385.0f, InnerWallThickness);
	AddWallWithDoorwayY(3400.0f, 4915.0f, 6085.0f, 5500.0f, 210.0f, 385.0f, InnerWallThickness);

	// =========================================================================
	// 4. ZONE 2 <-> ZONE 3 DIVIDING WALL (X = 5200, Y = [300..7200])
	//    - North Side Lab crossing (Y=800): Hinged Lab Door #1 (210cm x 385cm)
	//    - North Main crossing (Y=1900): Secondary MouseDragDoor #1 (200cm x 385cm)
	//    - Center crossing (Y=3700): Always-open 300cm x 385cm bulkhead archway
	//    - Relocated Elevated Maintenance Vent pass-through (Y=[4280..4520], Z=[155..285]) >= 430cm clear of ALL doors!
	//    - South Main crossing (Y=5500): Secondary MouseDragDoor #2 (200cm x 385cm)
	//    - South Side Lab crossing (Y=6650): Always-open 280cm x 385cm archway
	// =========================================================================
	AddWallWithDoorwayY(5200.0f, 300.0f, 1300.0f, 800.0f, 210.0f, 385.0f, InnerWallThickness);
	AddWallWithDoorwayY(5200.0f, 1300.0f, 2500.0f, 1900.0f, 200.0f, 385.0f, InnerWallThickness);
	AddWallWithDoorwayY(5200.0f, 2500.0f, 4280.0f, 3700.0f, 300.0f, 385.0f, InnerWallThickness);
	// Split wall around Relocated Elevated Maintenance Vent opening (Y=[4280..4520], Z=[155..285])
	AddWallSegment(FVector(5200.0f - 15.0f, 4280.0f, 0.0f), FVector(5200.0f + 15.0f, 4520.0f, ElevatedVentFloorZ));
	AddWallSegment(FVector(5200.0f - 15.0f, 4280.0f, ElevatedVentCeilingZ), FVector(5200.0f + 15.0f, 4520.0f, CeilingZ));
	AddWallSegment(FVector(5200.0f - 15.0f, 4520.0f, 0.0f), FVector(5200.0f + 15.0f, 4900.0f, CeilingZ));
	AddWallWithDoorwayY(5200.0f, 4900.0f, 6100.0f, 5500.0f, 200.0f, 385.0f, InnerWallThickness);
	AddWallWithDoorwayY(5200.0f, 6100.0f, 7200.0f, 6650.0f, 280.0f, 385.0f, InnerWallThickness);

	// =========================================================================
	// 5. ZONE 3: GENETICS, SERVER WING & DUAL MAINTENANCE CRAWLSPACES
	//    X=[5200..9200], Y=[300..5000]
	// =========================================================================
	// Outer East perimeter wall (X=9200) with recessed Extraction Bulkhead Alcove at Y=[5930..6270]
	AddWallSegment(FVector(9200.0f, 300.0f, 0.0f), FVector(9200.0f + OuterWallThickness, 5930.0f, CeilingZ));
	AddWallSegment(FVector(9200.0f, 6270.0f, 0.0f), FVector(9200.0f + OuterWallThickness, 7200.0f, CeilingZ));

	// Recessed Extraction Exit Alcove behind APSExtractionBulkhead (X=[9240..9480], Y=[5900..6300]) — zero wall overlaps
	AddWallSegment(FVector(9440.0f, 5900.0f, 0.0f), FVector(9480.0f, 6300.0f, CeilingZ));
	AddWallSegment(FVector(9240.0f, 5900.0f, 0.0f), FVector(9440.0f, 5930.0f, CeilingZ));
	AddWallSegment(FVector(9240.0f, 6270.0f, 0.0f), FVector(9440.0f, 6300.0f, CeilingZ));

	// Genetics Lab Core (X=[5900..7900], Y=[2300..3750]) — clean non-overlapping corner junctions, 385cm clearance
	// - North wall (Y=2300): Secondary MouseDragDoor #3 at X=6900
	AddWallWithDoorwayX(2300.0f, 5885.0f, 7915.0f, 6900.0f, 200.0f, 385.0f, InnerWallThickness);
	// - West wall (X=5900): Hinged Lab Door #2 at Y=3025 (210cm x 385cm)
	AddWallWithDoorwayY(5900.0f, 2315.0f, 3735.0f, 3025.0f, 210.0f, 385.0f, InnerWallThickness);
	// - East wall (X=7900): Secondary MouseDragDoor #4 at Y=3025
	AddWallWithDoorwayY(7900.0f, 2315.0f, 3735.0f, 3025.0f, 200.0f, 385.0f, InnerWallThickness);
	// - South wall (Y=3750): Solid wall separating Genetics Core from Crawlspace #1
	AddWallSegment(FVector(5885.0f, 3750.0f - 15.0f, 0.0f), FVector(7915.0f, 3750.0f + 15.0f, CeilingZ));

	// Central Genetics Console Pillar inside Core (for Breaker #3)
	AddBoxInstance(TrimPillarInstances, FVector(6820.0f, 2945.0f, 0.0f), FVector(6980.0f, 3105.0f, 235.0f));
	AddBoxInstance(HazardAccentInstances, FVector(6816.0f, 2941.0f, 212.0f), FVector(6984.0f, 3109.0f, 226.0f));

	// CRAWLSPACE #1: South Maintenance Duct (East-West, X=[6000..7800], Y=[3765..4000], clear height Z=[0..125])
	// Cleanly connects Zone 3 West Maintenance Corridor (X<6000) to Zone 3 East Catwalk / SE Maintenance Hub (X>7800)
	AddBoxInstance(TrimPillarInstances, FVector(6000.0f, 3765.0f, CrawlspaceCeilingZ), FVector(7800.0f, 4000.0f, CeilingZ));
	AddWallSegment(FVector(6000.0f, 4000.0f, 0.0f), FVector(7800.0f, 4030.0f, CeilingZ));
	// Framed metallic vent grilles & HVAC louvers at both ends (West X=6000, East X=7800)
	AddTunnelVentGrillePortal(FVector(6000.0f, 3882.5f, 0.0f), FVector(-1.0f, 0.0f, 0.0f), 235.0f, CrawlspaceCeilingZ, -1.0f);
	AddTunnelVentGrillePortal(FVector(7800.0f, 3882.5f, 0.0f), FVector(1.0f, 0.0f, 0.0f), 235.0f, CrawlspaceCeilingZ, 1.0f);
	// Hazard lintel accent strips above both entrances
	AddBoxInstance(HazardAccentInstances, FVector(5992.0f, 3765.0f, CrawlspaceCeilingZ + 12.0f), FVector(6008.0f, 4000.0f, CrawlspaceCeilingZ + 28.0f));
	AddBoxInstance(HazardAccentInstances, FVector(7792.0f, 3765.0f, CrawlspaceCeilingZ + 12.0f), FVector(7808.0f, 4000.0f, CrawlspaceCeilingZ + 28.0f));
	// Interior conduit pipes along upper duct corners + subtle ceiling ribs + warm amber conduit light strips
	AddOverheadPipeX(3776.0f, 114.0f, 6020.0f, 7780.0f, 6.0f);
	AddOverheadPipeX(3989.0f, 114.0f, 6020.0f, 7780.0f, 6.0f);
	for (float RibX = 6360.0f; RibX <= 7440.0f; RibX += 360.0f)
	{
		AddBoxInstance(TrimPillarInstances, FVector(RibX - 8.0f, 3765.0f, CrawlspaceCeilingZ - 6.0f), FVector(RibX + 8.0f, 4000.0f, CrawlspaceCeilingZ));
	}
	AddBoxInstance(AmberScreenInstances, FVector(6390.0f, 3876.0f, CrawlspaceCeilingZ - 4.0f), FVector(6510.0f, 3889.0f, CrawlspaceCeilingZ));
	AddBoxInstance(AmberScreenInstances, FVector(7290.0f, 3876.0f, CrawlspaceCeilingZ - 4.0f), FVector(7410.0f, 3889.0f, CrawlspaceCeilingZ));

	// CRAWLSPACE #2: East Cooling Vent Bypass (North-South, X=[8650..8885], Y=[1750..3250], clear height Z=[0..125])
	// Cleanly connects Zone 3 NE Maintenance / Breaker #2 (Y<1750) to Zone 3 SE Maintenance / Zone 4 Approach (Y>3250)
	AddBoxInstance(TrimPillarInstances, FVector(8650.0f, 1750.0f, CrawlspaceCeilingZ), FVector(8885.0f, 3250.0f, CeilingZ));
	AddWallSegment(FVector(8620.0f, 1750.0f, 0.0f), FVector(8650.0f, 3250.0f, CeilingZ));
	AddWallSegment(FVector(8885.0f, 1750.0f, 0.0f), FVector(8915.0f, 3250.0f, CeilingZ));
	// Framed metallic vent grilles & HVAC louvers at both ends (North Y=1750, South Y=3250)
	AddTunnelVentGrillePortal(FVector(8767.5f, 1750.0f, 0.0f), FVector(0.0f, -1.0f, 0.0f), 235.0f, CrawlspaceCeilingZ);
	AddTunnelVentGrillePortal(FVector(8767.5f, 3250.0f, 0.0f), FVector(0.0f, 1.0f, 0.0f), 235.0f, CrawlspaceCeilingZ);
	// Hazard lintel accent strips above both entrances
	AddBoxInstance(HazardAccentInstances, FVector(8650.0f, 1742.0f, CrawlspaceCeilingZ + 12.0f), FVector(8885.0f, 1758.0f, CrawlspaceCeilingZ + 28.0f));
	AddBoxInstance(HazardAccentInstances, FVector(8650.0f, 3242.0f, CrawlspaceCeilingZ + 12.0f), FVector(8885.0f, 3258.0f, CrawlspaceCeilingZ + 28.0f));
	// Interior conduit pipes along upper duct corners + subtle ceiling ribs + warm amber conduit light strips
	AddOverheadPipeY(8661.0f, 114.0f, 1770.0f, 3230.0f, 6.0f);
	AddOverheadPipeY(8874.0f, 114.0f, 1770.0f, 3230.0f, 6.0f);
	for (float RibY = 2050.0f; RibY <= 2950.0f; RibY += 300.0f)
	{
		AddBoxInstance(TrimPillarInstances, FVector(8650.0f, RibY - 8.0f, CrawlspaceCeilingZ - 6.0f), FVector(8885.0f, RibY + 8.0f, CrawlspaceCeilingZ));
	}
	AddBoxInstance(AmberScreenInstances, FVector(8761.0f, 2065.0f, CrawlspaceCeilingZ - 4.0f), FVector(8774.0f, 2185.0f, CrawlspaceCeilingZ));
	AddBoxInstance(AmberScreenInstances, FVector(8761.0f, 2815.0f, CrawlspaceCeilingZ - 4.0f), FVector(8774.0f, 2935.0f, CrawlspaceCeilingZ));

	// CRAWLSPACE #3: Relocated Elevated Maintenance Vent + Walkable Industrial Steel Stairs
	// East-West duct at X=[5020..5380], Y=[4280..4520], Z=[155..285] (clear height 130 cm, >= 430 cm clear of EVERY door!)
	// Interior floor slab (Z=[143..155]), interior ceiling slab (Z=[285..299]), and duct sidewalls (Y=[4268..4280] & Y=[4520..4532])
	AddBoxInstance(TrimPillarInstances, FVector(5020.0f, 4268.0f, ElevatedVentFloorZ - 12.0f), FVector(5380.0f, 4532.0f, ElevatedVentFloorZ));
	AddBoxInstance(TrimPillarInstances, FVector(5020.0f, 4268.0f, ElevatedVentCeilingZ), FVector(5380.0f, 4532.0f, ElevatedVentCeilingZ + 14.0f));
	AddBoxInstance(TrimPillarInstances, FVector(5020.0f, 4268.0f, ElevatedVentFloorZ), FVector(5380.0f, 4280.0f, ElevatedVentCeilingZ));
	AddBoxInstance(TrimPillarInstances, FVector(5020.0f, 4520.0f, ElevatedVentFloorZ), FVector(5380.0f, 4532.0f, ElevatedVentCeilingZ));
	// Sturdy steel support legs anchoring the elevated duct to the floor at both ends
	AddBoxInstance(TrimPillarInstances, FVector(5024.0f, 4268.0f, 0.0f), FVector(5046.0f, 4290.0f, ElevatedVentFloorZ - 12.0f));
	AddBoxInstance(TrimPillarInstances, FVector(5024.0f, 4510.0f, 0.0f), FVector(5046.0f, 4532.0f, ElevatedVentFloorZ - 12.0f));
	AddBoxInstance(TrimPillarInstances, FVector(5354.0f, 4268.0f, 0.0f), FVector(5376.0f, 4290.0f, ElevatedVentFloorZ - 12.0f));
	AddBoxInstance(TrimPillarInstances, FVector(5354.0f, 4510.0f, 0.0f), FVector(5376.0f, 4532.0f, ElevatedVentFloorZ - 12.0f));
	// Framed hazard vent portals at both entrances (West X=5020, East X=5380)
	AddTunnelVentGrillePortal(FVector(5020.0f, 4400.0f, ElevatedVentFloorZ), FVector(-1.0f, 0.0f, 0.0f), 240.0f, ElevatedVentCeilingZ - ElevatedVentFloorZ, -1.0f);
	AddTunnelVentGrillePortal(FVector(5380.0f, 4400.0f, ElevatedVentFloorZ), FVector(1.0f, 0.0f, 0.0f), 240.0f, ElevatedVentCeilingZ - ElevatedVentFloorZ, 1.0f);
	AddBoxInstance(HazardAccentInstances, FVector(5012.0f, 4280.0f, ElevatedVentCeilingZ + 14.0f), FVector(5028.0f, 4520.0f, ElevatedVentCeilingZ + 32.0f));
	AddBoxInstance(HazardAccentInstances, FVector(5372.0f, 4280.0f, ElevatedVentCeilingZ + 14.0f), FVector(5388.0f, 4520.0f, ElevatedVentCeilingZ + 32.0f));
	AddBoxInstance(HazardAccentInstances, FVector(5012.0f, 4280.0f, ElevatedVentFloorZ - 16.0f), FVector(5028.0f, 4520.0f, ElevatedVentFloorZ - 2.0f));
	AddBoxInstance(HazardAccentInstances, FVector(5372.0f, 4280.0f, ElevatedVentFloorZ - 16.0f), FVector(5388.0f, 4520.0f, ElevatedVentFloorZ - 2.0f));
	// Interior conduit pipes + warm amber light strip along elevated vent ceiling
	AddOverheadPipeX(4292.0f, ElevatedVentCeilingZ - 10.0f, 5035.0f, 5365.0f, 5.0f);
	AddOverheadPipeX(4508.0f, ElevatedVentCeilingZ - 10.0f, 5035.0f, 5365.0f, 5.0f);
	AddBoxInstance(AmberScreenInstances, FVector(5120.0f, 4393.0f, ElevatedVentCeilingZ - 4.0f), FVector(5280.0f, 4407.0f, ElevatedVentCeilingZ));

	// Walkable Industrial Steel Stairs on BOTH sides (7 smooth 22.14cm risers x 35cm treads -> walk right up to Z=155cm without jumping!)
	// West Side (Zone 2 East Promenade, hugging X=5200 wall; leaves 540cm clear lane to Observation East wall at X=4300!)
	AddIndustrialSteelStairs(4840.0f, 5020.0f, 4280.0f, 4520.0f, ElevatedVentFloorZ, true);
	// East Side (Zone 3 South Maintenance / SE Transition Hall, hugging X=5200 wall; >= 735cm clear of South Secondary Door!)
	AddIndustrialSteelStairs(5380.0f, 5560.0f, 4280.0f, 4520.0f, ElevatedVentFloorZ, false);

	// =========================================================================
	// 6. ZONE 4: EXTRACTION BULKHEAD BAY (South-East, X=[6000..9200], Y=[5000..7200])
	//    Connected via BOTH Zone 3 South Maintenance archway (Y=5000) and SE Transition Hall (X=6000)
	// =========================================================================
	AddWallWithDoorwayX(5000.0f, 5985.0f, 9200.0f, 7600.0f, 340.0f, 385.0f, InnerWallThickness);
	AddWallWithDoorwayY(6000.0f, 5015.0f, 7200.0f, 6100.0f, 340.0f, 385.0f, InnerWallThickness);
}

void APSSectorBWorldBuilder::BuildPropsAndDetails()
{
	using namespace SectorBConsts;

	// Verified Track 1 UE StaticMesh paths (all grounded via 8-corner rotated bounds in SpawnLabPropMesh)
	static const TCHAR* MeshDNALabMachine    = TEXT("/Game/Environment/LabAssets/DNALabMachine/SM_DNALabMachine.SM_DNALabMachine");
	static const TCHAR* MeshFT93Terminal     = TEXT("/Game/Environment/LabAssets/FT93Terminal/SM_FT93Terminal.SM_FT93Terminal");
	static const TCHAR* MeshGenerator        = TEXT("/Game/Environment/LabAssets/Generator/SM_Generator.SM_Generator");
	static const TCHAR* MeshPortableGen      = TEXT("/Game/Environment/LabAssets/PortableGenerator/SM_PortableGenerator.SM_PortableGenerator");
	static const TCHAR* MeshLabShelf         = TEXT("/Game/Environment/LabAssets/LabShelf/SM_LabShelf.SM_LabShelf");
	static const TCHAR* MeshUtilityCart      = TEXT("/Game/Environment/LabAssets/UtilityCart/SM_UtilityCart.SM_UtilityCart");
	static const TCHAR* MeshLabStool         = TEXT("/Game/Environment/LabAssets/LabStool/SM_LabStool.SM_LabStool");
	static const TCHAR* MeshBeaker           = TEXT("/Game/Environment/LabAssets/LabApparatus/Untitled/StaticMeshes/Beaker.Beaker");
	static const TCHAR* MeshFlask            = TEXT("/Game/Environment/LabAssets/LabApparatus/Untitled/StaticMeshes/Flasj.Flasj");
	static const TCHAR* MeshGradCylinder     = TEXT("/Game/Environment/LabAssets/LabApparatus/Untitled/StaticMeshes/Grad.Grad");
	constexpr float DeskTopZ = 124.0f;
	constexpr float CartTopZ = 99.0f;

	// =========================================================================
	// ZONE 1 PROPS: Security Desk + FT-93 Terminal, Emergency Portable Generator
	//               with Grounded Cable to Intake Shutter, Shelf, Tipped Cart
	// =========================================================================
	AddLabDesk(FVector(880.0f, 2600.0f, 0.0f), 0.0f, false);
	SpawnLabPropMesh(MeshFT93Terminal, FVector(855.0f, 2600.0f, DeskTopZ), FRotator(0.0f, 15.0f, 0.0f), FVector(1.9f), TEXT("PS_LabProp_Z1_SecurityFT93"), false, false);
	SpawnLabPropMesh(MeshBeaker, FVector(945.0f, 2580.0f, DeskTopZ), FRotator(0.0f, 20.0f, 0.0f), FVector(0.09f), TEXT("PS_LabProp_Z1_DeskBeaker"), false, false);

	// Portable emergency generator tucked in NW power corner + grounded cable run straight to Intake Shutter power box
	SpawnLabPropMesh(MeshPortableGen, FVector(320.0f, 2450.0f, 0.0f), FRotator(0.0f, 25.0f, 0.0f), FVector(1.05f), TEXT("PS_LabProp_Z1_PortableGenerator"), true, true);
	AddFloorCableRun(FVector(365.0f, 2450.0f, 0.0f), FVector(1480.0f, 2450.0f, 0.0f), 5.0f);
	AddFloorCableRun(FVector(1480.0f, 2450.0f, 0.0f), FVector(1555.0f, 3560.0f, 0.0f), 5.0f);

	// Wall-mounted security monitor bank on North wall of Zone 1 (Y=2218) — one dark/broken, one amber fault
	for (int32 i = 0; i < 4; ++i)
	{
		const float MonX = 480.0f + i * 210.0f;
		const float TiltRoll = (i == 1) ? 14.0f : 0.0f;
		AddRotatedBoxInstance(TrimPillarInstances, FVector(MonX, 2216.0f, 200.0f), FVector(130.0f, 18.0f, 90.0f), FRotator(0.0f, 0.0f, TiltRoll));
		if (i != 1) // Screen #1 is shattered/dead
		{
			UInstancedStaticMeshComponent* ScreenComp = (i == 2) ? AmberScreenInstances.Get() : CyanScreenInstances.Get();
			AddRotatedBoxInstance(ScreenComp, FVector(MonX, 2224.0f, 200.0f), FVector(112.0f, 8.0f, 72.0f), FRotator(0.0f, 0.0f, TiltRoll));
		}
	}
	// South wall equipment locker + lab shelf + tipped utility cart + lab stools + rubble off main lane
	AddBoxInstance(TrimPillarInstances, FVector(460.0f, 5070.0f, 0.0f), FVector(920.0f, 5190.0f, 230.0f));
	SpawnLabPropMesh(MeshLabShelf, FVector(1120.0f, 5155.0f, 0.0f), FRotator(0.0f, -90.0f, 0.0f), FVector(1.0f), TEXT("PS_LabProp_Z1_SouthShelf"), true, true);
	SpawnLabPropMesh(MeshUtilityCart, FVector(1180.0f, 4760.0f, 0.0f), FRotator(0.0f, -24.0f, 82.0f), FVector(1.0f), TEXT("PS_LabProp_Z1_TippedCart"), true, true);
	SpawnLabPropMesh(MeshLabStool, FVector(880.0f, 2735.0f, 0.0f), FRotator(0.0f, 12.0f, 0.0f), FVector(0.95f), TEXT("PS_LabProp_Z1_SecurityStools"), true, false);
	SpawnLabPropMesh(MeshLabStool, FVector(680.0f, 4920.0f, 0.0f), FRotator(0.0f, -38.0f, 78.0f), FVector(0.95f), TEXT("PS_LabProp_Z1_TippedStools"), false, false);
	AddRubblePile(FVector(1420.0f, 2360.0f, 0.0f), 0.9f, 18.0f);
	AddBrokenHangingPipe(FVector(1220.0f, 2950.0f, CeilingZ), 100.0f, 18.0f, 35.0f, 13.0f);
	AddFloorHazardStripeX(3700.0f, 300.0f, 1560.0f, 28.0f);
	AddOverheadPipeX(2750.0f, 435.0f, 40.0f, 1580.0f, 16.0f);
	AddOverheadPipeX(4650.0f, 435.0f, 40.0f, 1580.0f, 16.0f);

	// =========================================================================
	// ZONE 2 PROPS: 2 Intact SM_LabTube Cryo Pods + 2 Breached Vats,
	//               Side Lab Shelves, Utility Carts, FT-93 & Glassware on Desks
	// =========================================================================
	// 4 Illuminated Specimen Containment Cylinders inside Observation Room (NW & SE intact SM_LabTube; NE & SW breached!)
	AddSpecimenCylinder(FVector(2900.0f, 2950.0f, 0.0f), false); // NW intact SM_LabTube
	AddSpecimenCylinder(FVector(3900.0f, 2950.0f, 0.0f), true);  // NE BREACHED & TILTED
	AddSpecimenCylinder(FVector(2900.0f, 4450.0f, 0.0f), true);  // SW BREACHED & TILTED
	AddSpecimenCylinder(FVector(3900.0f, 4450.0f, 0.0f), false); // SE intact SM_LabTube

	// 4 Under-Desk Hiding Desks in Zone 2 (matched 1:1 with APSHidingSpot actors; tabletop clutter is NoCollision + NoNav)
	AddLabDesk(FVector(2750.0f, 520.0f, 0.0f), 0.0f, false);   // North Side Lab West
	SpawnLabPropMesh(MeshBeaker, FVector(2695.0f, 515.0f, DeskTopZ), FRotator(0.0f, 12.0f, 0.0f), FVector(0.10f), TEXT("PS_LabProp_Z2_NorthLabW_Beaker"), false, false);
	SpawnLabPropMesh(MeshFlask, FVector(2760.0f, 530.0f, DeskTopZ), FRotator(0.0f, -25.0f, 0.0f), FVector(0.10f), TEXT("PS_LabProp_Z2_NorthLabW_Flask"), false, false);
	SpawnLabPropMesh(MeshGradCylinder, FVector(2815.0f, 510.0f, DeskTopZ), FRotator(0.0f, 40.0f, 0.0f), FVector(0.09f), TEXT("PS_LabProp_Z2_NorthLabW_Grad"), false, false);

	AddLabDesk(FVector(4050.0f, 520.0f, 0.0f), 0.0f, false);   // North Side Lab East
	SpawnLabPropMesh(MeshFlask, FVector(4000.0f, 515.0f, DeskTopZ), FRotator(0.0f, 30.0f, 0.0f), FVector(0.10f), TEXT("PS_LabProp_Z2_NorthLabE_Flask"), false, false);
	SpawnLabPropMesh(MeshGradCylinder, FVector(4055.0f, 530.0f, DeskTopZ), FRotator(0.0f, -15.0f, 0.0f), FVector(0.09f), TEXT("PS_LabProp_Z2_NorthLabE_Grad"), false, false);
	SpawnLabPropMesh(MeshLabStool, FVector(2980.0f, 460.0f, 0.0f), FRotator(0.0f, 18.0f, 0.0f), FVector(0.95f), TEXT("PS_LabProp_Z2_NorthLabW_Stools"), true, false);
	SpawnLabPropMesh(MeshLabStool, FVector(4295.0f, 460.0f, 0.0f), FRotator(0.0f, -25.0f, 82.0f), FVector(0.95f), TEXT("PS_LabProp_Z2_NorthLabE_TippedStools"), false, false);

	AddLabDesk(FVector(2750.0f, 6980.0f, 0.0f), 0.0f, false);  // South Side Lab West
	SpawnLabPropMesh(MeshBeaker, FVector(2700.0f, 6975.0f, DeskTopZ), FRotator(0.0f, -18.0f, 0.0f), FVector(0.10f), TEXT("PS_LabProp_Z2_SouthLabW_Beaker"), false, false);
	SpawnLabPropMesh(MeshFlask, FVector(2775.0f, 6990.0f, DeskTopZ), FRotator(0.0f, 22.0f, 0.0f), FVector(0.095f), TEXT("PS_LabProp_Z2_SouthLabW_Flask"), false, false);
	SpawnLabPropMesh(MeshGradCylinder, FVector(2825.0f, 6970.0f, DeskTopZ), FRotator(0.0f, 55.0f, 0.0f), FVector(0.09f), TEXT("PS_LabProp_Z2_SouthLabW_Grad"), false, false);
	SpawnLabPropMesh(MeshLabStool, FVector(2990.0f, 7030.0f, 0.0f), FRotator(0.0f, -14.0f, 0.0f), FVector(0.95f), TEXT("PS_LabProp_Z2_SouthLabW_Stools"), true, false);

	AddLabDesk(FVector(3400.0f, 2680.0f, 0.0f), 0.0f, false);  // Inside Specimen Observation Hub
	SpawnLabPropMesh(MeshFT93Terminal, FVector(3365.0f, 2680.0f, DeskTopZ), FRotator(0.0f, 8.0f, 0.0f), FVector(1.9f), TEXT("PS_LabProp_Z2_ObsHub_FT93"), false, false);
	SpawnLabPropMesh(MeshBeaker, FVector(3455.0f, 2665.0f, DeskTopZ), FRotator(0.0f, -12.0f, 0.0f), FVector(0.10f), TEXT("PS_LabProp_Z2_ObsHub_Beaker"), false, false);
	SpawnLabPropMesh(MeshGradCylinder, FVector(3488.0f, 2695.0f, DeskTopZ), FRotator(0.0f, 34.0f, 0.0f), FVector(0.09f), TEXT("PS_LabProp_Z2_ObsHub_Grad"), false, false);
	SpawnLabPropMesh(MeshLabStool, FVector(3630.0f, 2640.0f, 0.0f), FRotator(0.0f, 22.0f, 0.0f), FVector(0.95f), TEXT("PS_LabProp_Z2_ObsHub_Stools"), true, false);

	// Observation Hub upright utility cart with glassware tucked cleanly against South glass wall (Y=4900)
	SpawnLabPropMesh(MeshUtilityCart, FVector(3400.0f, 4760.0f, 0.0f), FRotator(0.0f, 90.0f, 0.0f), FVector(1.0f), TEXT("PS_LabProp_Z2_ObsHub_Cart"), true, true);
	SpawnLabPropMesh(MeshBeaker, FVector(3380.0f, 4755.0f, CartTopZ), FRotator(0.0f, 15.0f, 0.0f), FVector(0.09f), TEXT("PS_LabProp_Z2_ObsHub_CartBeaker"), false, false);
	SpawnLabPropMesh(MeshFlask, FVector(3422.0f, 4765.0f, CartTopZ), FRotator(0.0f, -20.0f, 0.0f), FVector(0.09f), TEXT("PS_LabProp_Z2_ObsHub_CartFlask"), false, false);

	// North & South Side Lab wall-lined Lab Shelves + shelf glassware (centerlines Y=800 & Y=6650 stay >= 400cm clear!)
	SpawnLabPropMesh(MeshLabShelf, FVector(2280.0f, 338.0f, 0.0f), FRotator(0.0f, 90.0f, 0.0f), FVector(1.0f), TEXT("PS_LabProp_Z2_NorthLab_Shelf1"), true, true);
	SpawnLabPropMesh(MeshLabShelf, FVector(2410.0f, 338.0f, 0.0f), FRotator(0.0f, 90.0f, 0.0f), FVector(1.0f), TEXT("PS_LabProp_Z2_NorthLab_Shelf2"), true, true);
	SpawnLabPropMesh(MeshLabShelf, FVector(4520.0f, 338.0f, 0.0f), FRotator(0.0f, 90.0f, 0.0f), FVector(1.0f), TEXT("PS_LabProp_Z2_NorthLab_Shelf3"), true, true);
	SpawnLabPropMesh(MeshLabShelf, FVector(4650.0f, 338.0f, 0.0f), FRotator(0.0f, 90.0f, 0.0f), FVector(1.0f), TEXT("PS_LabProp_Z2_NorthLab_Shelf4"), true, true);
	SpawnLabPropMesh(MeshBeaker, FVector(2265.0f, 338.0f, 102.0f), FRotator(0.0f, 10.0f, 0.0f), FVector(0.09f), TEXT("PS_LabProp_Z2_NorthShelf_Beaker"), false, false);
	SpawnLabPropMesh(MeshFlask, FVector(2415.0f, 338.0f, 152.0f), FRotator(0.0f, -20.0f, 0.0f), FVector(0.09f), TEXT("PS_LabProp_Z2_NorthShelf_Flask"), false, false);
	SpawnLabPropMesh(MeshGradCylinder, FVector(4525.0f, 338.0f, 102.0f), FRotator(0.0f, 25.0f, 0.0f), FVector(0.085f), TEXT("PS_LabProp_Z2_NorthShelf_Grad"), false, false);

	SpawnLabPropMesh(MeshLabShelf, FVector(2280.0f, 7162.0f, 0.0f), FRotator(0.0f, -90.0f, 0.0f), FVector(1.0f), TEXT("PS_LabProp_Z2_SouthLab_Shelf1"), true, true);
	SpawnLabPropMesh(MeshLabShelf, FVector(2410.0f, 7162.0f, 0.0f), FRotator(0.0f, -90.0f, 0.0f), FVector(1.0f), TEXT("PS_LabProp_Z2_SouthLab_Shelf2"), true, true);
	SpawnLabPropMesh(MeshLabShelf, FVector(4420.0f, 7162.0f, 0.0f), FRotator(0.0f, -90.0f, 0.0f), FVector(1.0f), TEXT("PS_LabProp_Z2_SouthLab_Shelf3"), true, true);
	SpawnLabPropMesh(MeshUtilityCart, FVector(3380.0f, 7090.0f, 0.0f), FRotator(0.0f, 90.0f, 0.0f), FVector(1.0f), TEXT("PS_LabProp_Z2_SouthLab_Cart"), true, true);

	// Wrecked props in North & South Side Labs (kept clear of centerlines Y=800 & Y=6650)
	AddOverturnedLabTable(FVector(3400.0f, 480.0f, 0.0f), 16.0f);
	AddOverturnedLabTable(FVector(3950.0f, 6960.0f, 0.0f), -22.0f);
	AddServerRack(FVector(1840.0f, 440.0f, 0.0f), 0.0f, true);
	AddServerRack(FVector(4960.0f, 440.0f, 0.0f), 0.0f, false);
	AddCollapsedServerRack(FVector(4940.0f, 7020.0f, 0.0f), -18.0f, 22.0f, 46.0f);

	// Utility Carts (1 upright, 1 tipped) & Rubble hugging corridor glass walls (centerlines 100% open!)
	SpawnLabPropMesh(MeshUtilityCart, FVector(2680.0f, 2380.0f, 0.0f), FRotator(0.0f, 82.0f, 0.0f), FVector(1.0f), TEXT("PS_LabProp_Z2_NorthCorr_Cart"), true, true);
	SpawnLabPropMesh(MeshUtilityCart, FVector(4120.0f, 5040.0f, 0.0f), FRotator(0.0f, -35.0f, 82.0f), FVector(1.0f), TEXT("PS_LabProp_Z2_SouthCorr_TippedCart"), true, true);
	AddRubblePile(FVector(1720.0f, 1520.0f, 0.0f), 1.1f, 12.0f);
	AddRubblePile(FVector(4380.0f, 4740.0f, 0.0f), 1.0f, -44.0f);
	AddBrokenHangingPipe(FVector(2050.0f, 2550.0f, CeilingZ), 105.0f, -15.0f, 60.0f, 14.0f);
	AddBrokenHangingPipe(FVector(4750.0f, 4400.0f, CeilingZ), 100.0f, 16.0f, -45.0f, 14.0f);
	AddFloorCableRun(FVector(1680.0f, 1380.0f, 0.0f), FVector(3280.0f, 1380.0f, 0.0f));
	AddFloorCableRun(FVector(3520.0f, 6020.0f, 0.0f), FVector(5120.0f, 6020.0f, 0.0f));

	// Structural Ceiling Ribs across Zone 2
	for (float RibX = 1950.0f; RibX <= 4950.0f; RibX += 750.0f)
	{
		AddBoxInstance(TrimPillarInstances, FVector(RibX - 20.0f, 300.0f, CeilingZ - 32.0f), FVector(RibX + 20.0f, 7200.0f, CeilingZ));
	}
	AddOverheadPipeX(1900.0f, 432.0f, 1620.0f, 5180.0f, 16.0f);
	AddOverheadPipeX(5500.0f, 432.0f, 1620.0f, 5180.0f, 16.0f);
	AddFloorHazardStripeY(2050.0f, 1900.0f, 5500.0f, 22.0f);
	AddFloorHazardStripeY(4750.0f, 1900.0f, 5500.0f, 22.0f);

	// =========================================================================
	// ZONE 3 PROPS: Maintenance Power Generators Wired to Breakers #1 & #2,
	//               Hero DNA Lab Machine in Genetics Core, Server Wing FT-93,
	//               Shelves, Utility Carts & Glassware
	// =========================================================================
	// Heavy Stationary Generator #1 in Maintenance Alcove beside Breaker #1 (5750, 370) + grounded power cable
	SpawnLabPropMesh(MeshGenerator, FVector(5460.0f, 405.0f, 0.0f), FRotator(0.0f, 0.0f, 0.0f), FVector(140.0f), TEXT("PS_LabProp_Z3_Generator_Breaker1"), true, true);
	AddFloorCableRun(FVector(5502.0f, 405.0f, 0.0f), FVector(5725.0f, 385.0f, 0.0f), 5.5f);

	// Heavy Stationary Generator #2 in NE Maintenance Alcove beside Breaker #2 (9120, 1200) + grounded power cable
	SpawnLabPropMesh(MeshGenerator, FVector(9115.0f, 860.0f, 0.0f), FRotator(0.0f, -90.0f, 0.0f), FVector(140.0f), TEXT("PS_LabProp_Z3_Generator_Breaker2"), true, true);
	AddFloorCableRun(FVector(9115.0f, 905.0f, 0.0f), FVector(9120.0f, 1175.0f, 0.0f), 5.5f);

	// Server Rack Row A (Y=920) & Row B (Y=1600) — wide navigation lanes along Y=1260 and Y=1950!
	AddServerRack(FVector(5650.0f, 920.0f, 0.0f), 0.0f, false);
	AddServerRack(FVector(5870.0f, 920.0f, 0.0f), 0.0f, true);
	AddCollapsedServerRack(FVector(6460.0f, 890.0f, 0.0f), 14.0f, 26.0f, -48.0f);
	AddServerRack(FVector(6960.0f, 920.0f, 0.0f), 0.0f, false);
	AddServerRack(FVector(7180.0f, 920.0f, 0.0f), 0.0f, true);

	AddServerRack(FVector(5650.0f, 1600.0f, 0.0f), 0.0f, true);
	AddServerRack(FVector(5870.0f, 1600.0f, 0.0f), 0.0f, false);
	AddServerRack(FVector(6460.0f, 1600.0f, 0.0f), 0.0f, true);
	AddCollapsedServerRack(FVector(7040.0f, 1580.0f, 0.0f), -20.0f, -24.0f, 52.0f);
	AddServerRack(FVector(7760.0f, 1600.0f, 0.0f), 0.0f, false);

	// 2 More Under-Desk Hiding Spots in Zone 3 (total 6 under-desk hides + 3 crawlspace hides!)
	AddLabDesk(FVector(7450.0f, 520.0f, 0.0f), 0.0f, false);   // Server Wing North Alcove
	SpawnLabPropMesh(MeshFT93Terminal, FVector(7435.0f, 520.0f, DeskTopZ), FRotator(0.0f, -12.0f, 0.0f), FVector(1.9f), TEXT("PS_LabProp_Z3_ServerWing_FT93"), false, false);
	SpawnLabPropMesh(MeshBeaker, FVector(7515.0f, 515.0f, DeskTopZ), FRotator(0.0f, 28.0f, 0.0f), FVector(0.09f), TEXT("PS_LabProp_Z3_ServerWing_Beaker"), false, false);
	SpawnLabPropMesh(MeshLabStool, FVector(7685.0f, 465.0f, 0.0f), FRotator(0.0f, -18.0f, 0.0f), FVector(0.95f), TEXT("PS_LabProp_Z3_ServerWing_Stools"), true, false);

	AddLabDesk(FVector(6350.0f, 2520.0f, 0.0f), 0.0f, false);  // Inside Genetics Lab Core
	SpawnLabPropMesh(MeshBeaker, FVector(6295.0f, 2515.0f, DeskTopZ), FRotator(0.0f, 16.0f, 0.0f), FVector(0.10f), TEXT("PS_LabProp_Z3_Genetics_Beaker"), false, false);
	SpawnLabPropMesh(MeshFlask, FVector(6355.0f, 2530.0f, DeskTopZ), FRotator(0.0f, -22.0f, 0.0f), FVector(0.10f), TEXT("PS_LabProp_Z3_Genetics_Flask"), false, false);
	SpawnLabPropMesh(MeshGradCylinder, FVector(6405.0f, 2510.0f, DeskTopZ), FRotator(0.0f, 45.0f, 0.0f), FVector(0.09f), TEXT("PS_LabProp_Z3_Genetics_Grad"), false, false);
	SpawnLabPropMesh(MeshLabStool, FVector(6585.0f, 2480.0f, 0.0f), FRotator(0.0f, 32.0f, 80.0f), FVector(0.95f), TEXT("PS_LabProp_Z3_Genetics_TippedStools"), false, false);

	// Hero DNA Lab Machine inside Genetics Lab Core + grounded floor cable to Central Console Pillar (6900, 3025)
	SpawnLabPropMesh(MeshDNALabMachine, FVector(7560.0f, 2560.0f, 0.0f), FRotator(0.0f, 180.0f, 0.0f), FVector(1.15f), TEXT("PS_LabProp_Z3_Genetics_DNALabMachine"), true, true);
	AddFloorCableRun(FVector(7480.0f, 2600.0f, 0.0f), FVector(6980.0f, 2980.0f, 0.0f), 5.0f);

	// Genetics Core wall shelves, glassware & utility cart (all doorways & patrol lanes >= 280cm clear!)
	SpawnLabPropMesh(MeshLabShelf, FVector(6300.0f, 3698.0f, 0.0f), FRotator(0.0f, -90.0f, 0.0f), FVector(1.0f), TEXT("PS_LabProp_Z3_Genetics_Shelf1"), true, true);
	SpawnLabPropMesh(MeshLabShelf, FVector(6430.0f, 3698.0f, 0.0f), FRotator(0.0f, -90.0f, 0.0f), FVector(1.0f), TEXT("PS_LabProp_Z3_Genetics_Shelf2"), true, true);
	SpawnLabPropMesh(MeshFlask, FVector(6295.0f, 3698.0f, 102.0f), FRotator(0.0f, 18.0f, 0.0f), FVector(0.09f), TEXT("PS_LabProp_Z3_GeneticsShelf_Flask"), false, false);
	SpawnLabPropMesh(MeshGradCylinder, FVector(6435.0f, 3698.0f, 152.0f), FRotator(0.0f, -30.0f, 0.0f), FVector(0.085f), TEXT("PS_LabProp_Z3_GeneticsShelf_Grad"), false, false);
	SpawnLabPropMesh(MeshUtilityCart, FVector(6010.0f, 3550.0f, 0.0f), FRotator(0.0f, 0.0f, 0.0f), FVector(1.0f), TEXT("PS_LabProp_Z3_Genetics_Cart"), true, true);
	SpawnLabPropMesh(MeshBeaker, FVector(6010.0f, 3530.0f, CartTopZ), FRotator(0.0f, 24.0f, 0.0f), FVector(0.09f), TEXT("PS_LabProp_Z3_GeneticsCart_Beaker"), false, false);
	SpawnLabPropMesh(MeshGradCylinder, FVector(6010.0f, 3570.0f, CartTopZ), FRotator(0.0f, -15.0f, 0.0f), FVector(0.085f), TEXT("PS_LabProp_Z3_GeneticsCart_Grad"), false, false);

	// Genetics Core wrecked bench & Zone 3 South Maintenance utility cart (kept clear of relocated Crawlspace #3 East stairs)
	AddOverturnedLabTable(FVector(7460.0f, 3520.0f, 0.0f), 32.0f);
	SpawnLabPropMesh(MeshUtilityCart, FVector(5760.0f, 4820.0f, 0.0f), FRotator(0.0f, 18.0f, 0.0f), FVector(1.0f), TEXT("PS_LabProp_Z3_SouthMaint_Cart"), true, true);
	AddRubblePile(FVector(5340.0f, 1180.0f, 0.0f), 1.0f, 25.0f);
	AddRubblePile(FVector(7980.0f, 3660.0f, 0.0f), 1.1f, -18.0f);
	AddRubblePile(FVector(8980.0f, 4680.0f, 0.0f), 1.2f, 40.0f);
	AddBrokenHangingPipe(FVector(6280.0f, 1260.0f, CeilingZ), 100.0f, 20.0f, -30.0f, 15.0f);
	AddBrokenHangingPipe(FVector(8260.0f, 3600.0f, CeilingZ), 105.0f, -16.0f, 15.0f, 14.0f);
	AddFloorCableRun(FVector(5960.0f, 4120.0f, 0.0f), FVector(7880.0f, 4120.0f, 0.0f));

	// Overhead Pipework in Zone 3
	AddOverheadPipeX(650.0f, 434.0f, 5220.0f, 9180.0f, 16.0f);
	AddOverheadPipeX(4480.0f, 434.0f, 5220.0f, 9180.0f, 18.0f);
	AddOverheadPipeY(8260.0f, 448.0f, 340.0f, 4980.0f, 16.0f);

	// =========================================================================
	// ZONE 4 PROPS: Reinforced Bulkhead Ribs, Extraction Power Generator + Cable,
	//               Cargo Crates & Utility Carts (wide >= 340cm kiting lanes!)
	// =========================================================================
	for (float RibX = 6400.0f; RibX <= 8800.0f; RibX += 600.0f)
	{
		AddBoxInstance(TrimPillarInstances, FVector(RibX - 24.0f, 5015.0f, CeilingZ - 42.0f), FVector(RibX + 24.0f, 7200.0f, CeilingZ));
		// Never place a vertical rib column across the Zone 4 North 340cm archway at X=7600!
		if (FMath::Abs(RibX - 7600.0f) > 220.0f)
		{
			AddBoxInstance(TrimPillarInstances, FVector(RibX - 24.0f, 5015.0f, 0.0f), FVector(RibX + 24.0f, 5075.0f, CeilingZ - 42.0f));
		}
		AddBoxInstance(TrimPillarInstances, FVector(RibX - 24.0f, 7140.0f, 0.0f), FVector(RibX + 24.0f, 7200.0f, CeilingZ - 42.0f));
	}

	// Heavy Stationary Generator flanking Extraction Bulkhead (North flank) + grounded floor cable to hydraulic console!
	SpawnLabPropMesh(MeshGenerator, FVector(9060.0f, 5660.0f, 0.0f), FRotator(0.0f, -90.0f, 0.0f), FVector(140.0f), TEXT("PS_LabProp_Z4_ExtractionGenerator"), true, true);
	AddFloorCableRun(FVector(9060.0f, 5705.0f, 0.0f), FVector(9130.0f, 5945.0f, 0.0f), 5.5f);

	AddCargoCrate(FVector(6720.0f, 5620.0f, 0.0f), FVector(165.0f, 130.0f, 135.0f), 8.0f);
	AddCargoCrate(FVector(6890.0f, 5710.0f, 0.0f), FVector(120.0f, 110.0f, 95.0f), -14.0f);
	AddCargoCrate(FVector(6740.0f, 6680.0f, 0.0f), FVector(175.0f, 130.0f, 145.0f), -10.0f);
	AddCargoCrate(FVector(8120.0f, 6100.0f, 0.0f), FVector(150.0f, 180.0f, 130.0f), 4.0f);
	AddCargoCrate(FVector(8120.0f, 6100.0f, 130.0f), FVector(95.0f, 105.0f, 85.0f), 18.0f);
	SpawnLabPropMesh(MeshUtilityCart, FVector(8420.0f, 5240.0f, 0.0f), FRotator(0.0f, 90.0f, 0.0f), FVector(1.0f), TEXT("PS_LabProp_Z4_NorthCart"), true, true);
	SpawnLabPropMesh(MeshUtilityCart, FVector(8420.0f, 6960.0f, 0.0f), FRotator(0.0f, 34.0f, 82.0f), FVector(1.0f), TEXT("PS_LabProp_Z4_SouthTippedCart"), true, true);
	AddRubblePile(FVector(6160.0f, 5200.0f, 0.0f), 1.0f, 14.0f);
	AddRubblePile(FVector(8980.0f, 6960.0f, 0.0f), 1.1f, -32.0f);

	// Extraction Bay Floor Hazard Guides leading to Bulkhead
	AddFloorHazardStripeX(6100.0f, 6040.0f, 9040.0f, 32.0f);
	AddFloorHazardStripeY(7600.0f, 5040.0f, 6100.0f, 26.0f);

	// =========================================================================
	// ORGANIC PBR DEFERRED DECALS: 1024x1024 Alpha-Masked Blood & Claw Gouges
	// =========================================================================
	static const TCHAR* MatBloodA    = TEXT("/Game/Materials/Decals/M_Decal_BloodSplatter_A.M_Decal_BloodSplatter_A");
	static const TCHAR* MatBloodB    = TEXT("/Game/Materials/Decals/M_Decal_BloodSplatter_B.M_Decal_BloodSplatter_B");
	static const TCHAR* MatBloodDrag = TEXT("/Game/Materials/Decals/M_Decal_BloodDrag.M_Decal_BloodDrag");
	static const TCHAR* MatClawA     = TEXT("/Game/Materials/Decals/M_Decal_ClawGouge_A.M_Decal_ClawGouge_A");
	static const TCHAR* MatClawB     = TEXT("/Game/Materials/Decals/M_Decal_ClawGouge_B.M_Decal_ClawGouge_B");

	// 1. Near NE Breached Specimen Vat (3900, 2950): blood splatter + drag trail leading away + wall drips & claw gouge
	SpawnFloorDecal(FVector(4040.0f, 3050.0f, 0.0f), 28.0f, FVector(18.0f, 105.0f, 105.0f), MatBloodA, TEXT("PS_Decal_BloodSplatter_VatNE"), 1);
	SpawnFloorDecal(FVector(4155.0f, 3260.0f, 0.0f), 55.0f, FVector(18.0f, 72.0f, 145.0f), MatBloodDrag, TEXT("PS_Decal_BloodDrag_VatNE"), 2);
	SpawnWallDecal(FVector(3960.0f, 2515.0f, 152.0f), FVector(0.0f, 1.0f, 0.0f), 0.0f, FVector(12.0f, 68.0f, 68.0f), MatBloodB, TEXT("PS_Decal_WallBlood_VatNE"), 2);
	SpawnWallDecal(FVector(4285.0f, 3210.0f, 165.0f), FVector(-1.0f, 0.0f, 0.0f), -34.0f, FVector(12.0f, 68.0f, 68.0f), MatClawA, TEXT("PS_Decal_ClawGouge_VatNE"), 3);

	// 2. Near SW Breached Specimen Vat (2900, 4450): blood splatter + drag trail leading away + wall drips & 4-claw gouge
	SpawnFloorDecal(FVector(2760.0f, 4340.0f, 0.0f), -42.0f, FVector(18.0f, 115.0f, 115.0f), MatBloodA, TEXT("PS_Decal_BloodSplatter_VatSW"), 1);
	SpawnFloorDecal(FVector(2640.0f, 4120.0f, 0.0f), -125.0f, FVector(18.0f, 75.0f, 150.0f), MatBloodDrag, TEXT("PS_Decal_BloodDrag_VatSW"), 2);
	SpawnWallDecal(FVector(2910.0f, 4885.0f, 146.0f), FVector(0.0f, -1.0f, 0.0f), 0.0f, FVector(12.0f, 72.0f, 72.0f), MatBloodB, TEXT("PS_Decal_WallBlood_VatSW"), 2);
	SpawnWallDecal(FVector(2515.0f, 4560.0f, 158.0f), FVector(1.0f, 0.0f, 0.0f), 30.0f, FVector(12.0f, 70.0f, 70.0f), MatClawB, TEXT("PS_Decal_ClawGouge_VatSW"), 3);

	// 3. Zone 2 -> Zone 3 Transition Archway (5200, 3700)
	SpawnFloorDecal(FVector(5120.0f, 3680.0f, 0.0f), 12.0f, FVector(18.0f, 105.0f, 105.0f), MatBloodB, TEXT("PS_Decal_BloodSplatter_Z2Z3Arch"), 1);
	SpawnFloorDecal(FVector(5260.0f, 3720.0f, 0.0f), 8.0f, FVector(18.0f, 68.0f, 140.0f), MatBloodDrag, TEXT("PS_Decal_BloodDrag_Z2Z3Arch"), 2);
	SpawnWallDecal(FVector(5185.0f, 3490.0f, 170.0f), FVector(-1.0f, 0.0f, 0.0f), -28.0f, FVector(12.0f, 72.0f, 72.0f), MatClawB, TEXT("PS_Decal_ClawGouge_Z2Z3Arch"), 3);

	// 4. Intake Shutter East Face (Zone 2 side of X=1600, Y=3700)
	SpawnWallDecal(FVector(1615.0f, 3555.0f, 168.0f), FVector(1.0f, 0.0f, 0.0f), -36.0f, FVector(12.0f, 66.0f, 66.0f), MatClawA, TEXT("PS_Decal_ClawGouge_ShutterN"), 3);
	SpawnWallDecal(FVector(1615.0f, 3845.0f, 148.0f), FVector(1.0f, 0.0f, 0.0f), 28.0f, FVector(12.0f, 62.0f, 62.0f), MatClawB, TEXT("PS_Decal_ClawGouge_ShutterS"), 3);

	// 5. Zone 2 North & South Slam Doorframes (X=3400, Y=1900 & Y=5500)
	SpawnWallDecal(FVector(3385.0f, 1740.0f, 172.0f), FVector(-1.0f, 0.0f, 0.0f), -32.0f, FVector(12.0f, 70.0f, 70.0f), MatClawA, TEXT("PS_Decal_ClawGouge_SlamNorth"), 3);
	SpawnWallDecal(FVector(3385.0f, 5660.0f, 172.0f), FVector(-1.0f, 0.0f, 0.0f), 32.0f, FVector(12.0f, 70.0f, 70.0f), MatClawB, TEXT("PS_Decal_ClawGouge_SlamSouth"), 3);

	// 6. Zone 2 North Side Lab Sliding Glass Door #1 (2250, 1300) — paired with broken glass trap for 09_Lab_Doors_Glass_Decals.png
	SpawnFloorDecal(FVector(2325.0f, 1520.0f, 0.0f), -24.0f, FVector(18.0f, 105.0f, 105.0f), MatBloodA, TEXT("PS_Decal_BloodSplatter_NorthLab"), 1);
	SpawnFloorDecal(FVector(2185.0f, 1545.0f, 0.0f), 68.0f, FVector(18.0f, 62.0f, 125.0f), MatBloodDrag, TEXT("PS_Decal_BloodDrag_NorthLab"), 2);
	SpawnWallDecal(FVector(2045.0f, 1315.0f, 148.0f), FVector(0.0f, 1.0f, 0.0f), 0.0f, FVector(12.0f, 68.0f, 68.0f), MatBloodB, TEXT("PS_Decal_WallBlood_NorthLab"), 2);
	SpawnWallDecal(FVector(2455.0f, 1315.0f, 162.0f), FVector(0.0f, 1.0f, 0.0f), -30.0f, FVector(12.0f, 72.0f, 72.0f), MatClawA, TEXT("PS_Decal_ClawGouge_NorthLab"), 3);
}

template <typename T>
T* APSSectorBWorldBuilder::SpawnSectorActor(const FVector& Location, const FRotator& Rotation, const FString& Label)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	T* Spawned = World->SpawnActor<T>(T::StaticClass(), Location, Rotation, Params);
	if (Spawned)
	{
#if WITH_EDITOR
		Spawned->SetActorLabel(Label);
#endif
		SpawnedActors.Add(Spawned);
	}
	return Spawned;
}

void APSSectorBWorldBuilder::BuildGameplayActors()
{
	// 1. Player Start (Zone 1: Intake Airlock, facing East Yaw=0 toward shutter & Zone 2 viewport)
	SpawnSectorActor<APlayerStart>(FVector(420.0f, 3700.0f, 100.0f), FRotator(0.0f, 0.0f, 0.0f), TEXT("PS_PlayerStart_Zone1"));

	// 2. Primary Intake Airlock Rusty Shutter (Zone 1 -> Zone 2, NOT secondary so never jammed)
	if (APSMouseDragDoor* IntakeShutter = SpawnSectorActor<APSMouseDragDoor>(FVector(1600.0f, 3700.0f, 0.0f), FRotator(0.0f, 0.0f, 0.0f), TEXT("PS_AirlockShutter_Zone1")))
	{
		IntakeShutter->bIsSecondaryDoor = false;
	}

	// 3. Four Secondary Mouse-Drag Doors (GameMode randomly jams 2 of these 4 each run!)
	struct FSecondaryDoorSpec { FVector Loc; float Yaw; const TCHAR* Name; };
	const FSecondaryDoorSpec SecondaryDoors[] = {
		{ FVector(5200.0f, 1900.0f, 0.0f),  0.0f, TEXT("PS_SecondaryDoor_1_Z2Z3_North") },
		{ FVector(5200.0f, 5500.0f, 0.0f),  0.0f, TEXT("PS_SecondaryDoor_2_Z2Z3_South") },
		{ FVector(6900.0f, 2300.0f, 0.0f), 90.0f, TEXT("PS_SecondaryDoor_3_GeneticsNorth") },
		{ FVector(7900.0f, 3025.0f, 0.0f),  0.0f, TEXT("PS_SecondaryDoor_4_GeneticsEast") }
	};
	for (const FSecondaryDoorSpec& Spec : SecondaryDoors)
	{
		if (APSMouseDragDoor* Door = SpawnSectorActor<APSMouseDragDoor>(Spec.Loc, FRotator(0.0f, Spec.Yaw, 0.0f), Spec.Name))
		{
			Door->bIsSecondaryDoor = true;
		}
	}

	// 4. Two Heavy Slam Bulkhead Doors (Zone 2 North & South main loop choke points)
	SpawnSectorActor<APSSlamDoor>(FVector(3400.0f, 1900.0f, 0.0f), FRotator(0.0f, 0.0f, 0.0f), TEXT("PS_SlamDoor_1_HubNorth"));
	SpawnSectorActor<APSSlamDoor>(FVector(3400.0f, 5500.0f, 0.0f), FRotator(0.0f, 0.0f, 0.0f), TEXT("PS_SlamDoor_2_HubSouth"));

	// 4b. Four Nearly-Silent Sliding Glass Lab Doors (Zone 2 North & South Side Lab doorways)
	SpawnSectorActor<APSSlidingGlassDoor>(FVector(2250.0f, 1300.0f, 0.0f), FRotator(0.0f, 90.0f, 0.0f), TEXT("PS_SlidingGlassDoor_1_NorthLabW"));
	SpawnSectorActor<APSSlidingGlassDoor>(FVector(4550.0f, 1300.0f, 0.0f), FRotator(0.0f, 90.0f, 0.0f), TEXT("PS_SlidingGlassDoor_2_NorthLabE"));
	SpawnSectorActor<APSSlidingGlassDoor>(FVector(2250.0f, 6100.0f, 0.0f), FRotator(0.0f, 90.0f, 0.0f), TEXT("PS_SlidingGlassDoor_3_SouthLabW"));
	SpawnSectorActor<APSSlidingGlassDoor>(FVector(4550.0f, 6100.0f, 0.0f), FRotator(0.0f, 90.0f, 0.0f), TEXT("PS_SlidingGlassDoor_4_SouthLabE"));

	// 4c. Two Standard Hinged Lab Doors (Zone 2->3 North Side Lab crossing & Zone 3 Genetics West entry)
	SpawnSectorActor<APSLabDoor>(FVector(5200.0f, 800.0f, 0.0f), FRotator(0.0f, 0.0f, 0.0f), TEXT("PS_LabDoor_1_Z2Z3_NorthLab"));
	SpawnSectorActor<APSLabDoor>(FVector(5900.0f, 3025.0f, 0.0f), FRotator(0.0f, 0.0f, 0.0f), TEXT("PS_LabDoor_2_GeneticsWest"));

	// 4d. Four Crunchy Broken Glass Sound Traps (2 breached specimen vats in Zone 2 + Zone 3 Genetics spill + Zone 2 North Lab spill)
	if (APSBrokenGlassTrap* VatTrapNE = SpawnSectorActor<APSBrokenGlassTrap>(FVector(3900.0f, 2950.0f, 0.0f), FRotator::ZeroRotator, TEXT("PS_BrokenGlassTrap_1_BreachedVatNE")))
	{
		VatTrapNE->ConfigureTrapExtent(FVector(190.0f, 190.0f, 90.0f), 18);
	}
	if (APSBrokenGlassTrap* VatTrapSW = SpawnSectorActor<APSBrokenGlassTrap>(FVector(2900.0f, 4450.0f, 0.0f), FRotator::ZeroRotator, TEXT("PS_BrokenGlassTrap_2_BreachedVatSW")))
	{
		VatTrapSW->ConfigureTrapExtent(FVector(190.0f, 190.0f, 90.0f), 18);
	}
	if (APSBrokenGlassTrap* GeneticsTrap = SpawnSectorActor<APSBrokenGlassTrap>(FVector(6380.0f, 3025.0f, 0.0f), FRotator::ZeroRotator, TEXT("PS_BrokenGlassTrap_3_Zone3GeneticsSpill")))
	{
		GeneticsTrap->ConfigureTrapExtent(FVector(165.0f, 155.0f, 90.0f), 16);
	}
	if (APSBrokenGlassTrap* NorthLabTrap = SpawnSectorActor<APSBrokenGlassTrap>(FVector(2250.0f, 1560.0f, 0.0f), FRotator::ZeroRotator, TEXT("PS_BrokenGlassTrap_4_NorthLabGlassSpill")))
	{
		NorthLabTrap->ConfigureTrapExtent(FVector(145.0f, 130.0f, 90.0f), 16);
	}

	// 5. Two Emergency Flare Boxes (Zone 2 central pillar visible from Zone 1 glass + Zone 3 East catwalk)
	SpawnSectorActor<APSFlareBox>(FVector(3302.0f, 3700.0f, 130.0f), FRotator(0.0f, 180.0f, 0.0f), TEXT("PS_FlareBox_1_CentralPillar"));
	SpawnSectorActor<APSFlareBox>(FVector(8608.0f, 2500.0f, 130.0f), FRotator(0.0f, 180.0f, 0.0f), TEXT("PS_FlareBox_2_EastCatwalk"));

	// 6. Hiding Spots (6 under-desk/alcove hides across Zone 2 & Zone 3 + 3 inside the 2 crawlspaces!)
	SpawnSectorActor<APSHidingSpot>(FVector(2750.0f, 520.0f, 55.0f), FRotator::ZeroRotator, TEXT("PS_HidingSpot_Desk_NorthLabW"));
	SpawnSectorActor<APSHidingSpot>(FVector(4050.0f, 520.0f, 55.0f), FRotator::ZeroRotator, TEXT("PS_HidingSpot_Desk_NorthLabE"));
	SpawnSectorActor<APSHidingSpot>(FVector(2750.0f, 6980.0f, 55.0f), FRotator::ZeroRotator, TEXT("PS_HidingSpot_Desk_SouthLabW"));
	SpawnSectorActor<APSHidingSpot>(FVector(3400.0f, 2680.0f, 55.0f), FRotator::ZeroRotator, TEXT("PS_HidingSpot_Desk_Observation"));
	SpawnSectorActor<APSHidingSpot>(FVector(7450.0f, 520.0f, 55.0f), FRotator::ZeroRotator, TEXT("PS_HidingSpot_Desk_ServerAlcove"));
	SpawnSectorActor<APSHidingSpot>(FVector(6350.0f, 2520.0f, 55.0f), FRotator::ZeroRotator, TEXT("PS_HidingSpot_Desk_GeneticsCore"));

	// Crawlspace #1 Hiding Spots + NavMesh Exclusion (South Maintenance Duct)
	SpawnSectorActor<APSHidingSpot>(FVector(6450.0f, 3882.0f, 55.0f), FRotator::ZeroRotator, TEXT("PS_HidingSpot_Crawlspace1_West"));
	SpawnSectorActor<APSHidingSpot>(FVector(7350.0f, 3882.0f, 55.0f), FRotator::ZeroRotator, TEXT("PS_HidingSpot_Crawlspace1_East"));
	if (APSCrawlspaceNavBlocker* NavBlocker1 = SpawnSectorActor<APSCrawlspaceNavBlocker>(FVector(6900.0f, 3882.0f, 65.0f), FRotator::ZeroRotator, TEXT("PS_CrawlspaceNavExclusion_South")))
	{
		NavBlocker1->ConfigureExtent(FVector(930.0f, 125.0f, 70.0f));
	}

	// Crawlspace #2 Hiding Spot + NavMesh Exclusion (East Cooling Vent Bypass)
	SpawnSectorActor<APSHidingSpot>(FVector(8768.0f, 2500.0f, 55.0f), FRotator::ZeroRotator, TEXT("PS_HidingSpot_Crawlspace2_EastVent"));
	if (APSCrawlspaceNavBlocker* NavBlocker2 = SpawnSectorActor<APSCrawlspaceNavBlocker>(FVector(8768.0f, 2500.0f, 65.0f), FRotator::ZeroRotator, TEXT("PS_CrawlspaceNavExclusion_East")))
	{
		NavBlocker2->ConfigureExtent(FVector(125.0f, 780.0f, 70.0f));
	}

	// Crawlspace #3 Hiding Spot + NavMesh Exclusion (Relocated Elevated Maintenance Vent, Z=[155..285])
	SpawnSectorActor<APSHidingSpot>(FVector(5200.0f, 4400.0f, 210.0f), FRotator::ZeroRotator, TEXT("PS_HidingSpot_Crawlspace3_ElevatedVent"));
	if (APSCrawlspaceNavBlocker* NavBlocker3 = SpawnSectorActor<APSCrawlspaceNavBlocker>(FVector(5200.0f, 4400.0f, 220.0f), FRotator::ZeroRotator, TEXT("PS_CrawlspaceNavExclusion_Elevated")))
	{
		NavBlocker3->ConfigureExtent(FVector(210.0f, 130.0f, 80.0f));
	}

	// 7. Three Candidate Breaker Terminals in Zone 3 (GameMode activates 2 of 3 per run!)
	SpawnSectorActor<APSBreakerTerminal>(FVector(5750.0f, 370.0f, 0.0f), FRotator(0.0f, 90.0f, 0.0f), TEXT("PS_Breaker_1_ServerWingNW"));
	SpawnSectorActor<APSBreakerTerminal>(FVector(9120.0f, 1200.0f, 0.0f), FRotator(0.0f, 180.0f, 0.0f), TEXT("PS_Breaker_2_MaintenanceNE"));
	SpawnSectorActor<APSBreakerTerminal>(FVector(6790.0f, 3025.0f, 0.0f), FRotator(0.0f, 180.0f, 0.0f), TEXT("PS_Breaker_3_GeneticsCore"));

	// 8. Zone 4 Extraction Bulkhead (East exit wall, Yaw=0 -> console faces West into bay, trigger inside East alcove)
	SpawnSectorActor<APSExtractionBulkhead>(FVector(9160.0f, 6100.0f, 0.0f), FRotator(0.0f, 0.0f, 0.0f), TEXT("PS_ExtractionBulkhead_Zone4"));

	// 9. Eighteen Continuous Multi-Loop Patrol Waypoints across Zones 2, 3, and 4 (NONE in Zone 1!)
	struct FWaypointSpec { int32 Index; FVector Loc; const TCHAR* Zone; const TCHAR* Suffix; };
	const FWaypointSpec Waypoints[] = {
		{  0, FVector(6100.0f, 1250.0f, 50.0f), TEXT("Zone3"), TEXT("ServerAisleWest") },
		{  1, FVector(7400.0f, 1250.0f, 50.0f), TEXT("Zone3"), TEXT("ServerAisleEast") },
		{  2, FVector(8450.0f, 1250.0f, 50.0f), TEXT("Zone3"), TEXT("MaintenanceNE") },
		{  3, FVector(8260.0f, 2500.0f, 50.0f), TEXT("Zone3"), TEXT("EastCatwalk") },
		{  4, FVector(8260.0f, 4450.0f, 50.0f), TEXT("Zone3"), TEXT("MaintenanceSE") },
		{  5, FVector(6900.0f, 4500.0f, 50.0f), TEXT("Zone3"), TEXT("MaintenanceSouth") },
		{  6, FVector(5550.0f, 3025.0f, 50.0f), TEXT("Zone3"), TEXT("GeneticsWestArch") },
		{  7, FVector(6900.0f, 3400.0f, 50.0f), TEXT("Zone3"), TEXT("GeneticsCore") },
		{  8, FVector(7600.0f, 5500.0f, 50.0f), TEXT("Zone4"), TEXT("ExtractionNorth") },
		{  9, FVector(7600.0f, 6650.0f, 50.0f), TEXT("Zone4"), TEXT("ExtractionSouth") },
		{ 10, FVector(5600.0f, 6100.0f, 50.0f), TEXT("Zone4"), TEXT("TransitionHall") },
		{ 11, FVector(4750.0f, 5500.0f, 50.0f), TEXT("Zone2"), TEXT("HubSE") },
		{ 12, FVector(3400.0f, 6650.0f, 50.0f), TEXT("Zone2"), TEXT("SouthSideLab") },
		{ 13, FVector(2050.0f, 5500.0f, 50.0f), TEXT("Zone2"), TEXT("HubSW") },
		{ 14, FVector(2050.0f, 3700.0f, 50.0f), TEXT("Zone2"), TEXT("HubWestPromenade") },
		{ 15, FVector(2050.0f, 1900.0f, 50.0f), TEXT("Zone2"), TEXT("HubNW") },
		{ 16, FVector(3400.0f,  800.0f, 50.0f), TEXT("Zone2"), TEXT("NorthSideLab") },
		{ 17, FVector(4750.0f, 1900.0f, 50.0f), TEXT("Zone2"), TEXT("HubNE") }
	};
	for (const FWaypointSpec& WP : Waypoints)
	{
		const FString Label = FString::Printf(TEXT("PS_Waypoint_%02d_%s_%s"), WP.Index, WP.Zone, WP.Suffix);
		if (APSPatrolWaypoint* WaypointActor = SpawnSectorActor<APSPatrolWaypoint>(WP.Loc, FRotator::ZeroRotator, Label))
		{
			WaypointActor->WaypointIndex = WP.Index;
			WaypointActor->ZoneName = FName(WP.Zone);
		}
	}

	// 10. Indoraptor Predator (spawned in Zone 3 open Server Wing corridor at Z=152 matching +30% CapsuleHalfHeight=148cm)
	SpawnSectorActor<APSRaptorCharacter>(FVector(7050.0f, 1950.0f, 152.0f), FRotator(0.0f, 180.0f, 0.0f), TEXT("PS_Indoraptor_Zone3"));

	// 11. Sector B Horror Audio Director (2D hum bed, Uneasy Silence ducking, pipe drip emitters)
	SpawnSectorActor<APSAudioDirector>(FVector(4750.0f, 3750.0f, 360.0f), FRotator::ZeroRotator, TEXT("PS_AudioDirector"));
}

void APSSectorBWorldBuilder::BuildAtmosphereAndLighting()
{
	// 1. Permanent Fixed Exposure Lock (Unbound PostProcessVolume: Min == Max == 0.35f mathematically locks EV100 with zero drift!)
	if (APostProcessVolume* PPV = SpawnSectorActor<APostProcessVolume>(FVector(4750.0f, 3750.0f, 210.0f), FRotator::ZeroRotator, TEXT("PS_SectorB_HorrorPostProcess")))
	{
		PPV->bUnbound = true;
		PPV->Priority = 10.0f;
		PPV->BlendWeight = 1.0f;

		FPostProcessSettings& PP = PPV->Settings;
		PP.bOverride_AutoExposureMethod = true;
		PP.AutoExposureMethod = EAutoExposureMethod::AEM_Histogram;
		PP.bOverride_AutoExposureMinBrightness = true;
		PP.AutoExposureMinBrightness = 0.35f;
		PP.bOverride_AutoExposureMaxBrightness = true;
		PP.AutoExposureMaxBrightness = 0.35f;
		PP.bOverride_AutoExposureBias = true;
		PP.AutoExposureBias = 2.6f;
		PP.bOverride_AutoExposureSpeedUp = true;
		PP.AutoExposureSpeedUp = 20.0f;
		PP.bOverride_AutoExposureSpeedDown = true;
		PP.AutoExposureSpeedDown = 20.0f;
		PP.bOverride_VignetteIntensity = true;
		PP.VignetteIntensity = 0.35f;
		PP.bOverride_ColorSaturation = true;
		PP.ColorSaturation = FVector4(0.86f, 0.88f, 0.92f, 1.0f);
	}

	// 2. Softened Dark Slate-Blue Atmospheric Exponential Height Fog (clear mid-range readability)
	if (AExponentialHeightFog* Fog = SpawnSectorActor<AExponentialHeightFog>(FVector(4750.0f, 3750.0f, 150.0f), FRotator::ZeroRotator, TEXT("PS_SectorB_DarkFog")))
	{
		if (UExponentialHeightFogComponent* FogComp = Fog->GetComponent())
		{
			FogComp->SetFogDensity(0.016f);
			FogComp->SetFogHeightFalloff(0.14f);
			FogComp->SetFogInscatteringColor(FLinearColor(0.015f, 0.022f, 0.032f, 1.0f));
			FogComp->SetFogMaxOpacity(0.55f);
			FogComp->SetStartDistance(450.0f);
		}
	}

	auto SpawnLabLight = [this](
		const FVector& Loc,
		const FLinearColor& Color,
		float Intensity,
		float Radius,
		EPSLightFixtureType FixtureType,
		bool bEmergencyFlicker,
		const FString& Name,
		bool bCastShadows = true,
		bool bAlignY = false,
		const FVector& WallAttachNormal = FVector(0.0f, 1.0f, 0.0f))
	{
		// Build physical anchored fixture geometry so ZERO APointLights ever float in empty air.
		FVector EffectiveLightLoc = Loc;
		switch (FixtureType)
		{
		case EPSLightFixtureType::CeilingFluorescent:
		{
			const bool bAmberTube = (Color.R > 0.8f && Color.G > 0.4f && Color.B < 0.3f);
			const bool bCyanTube = (Color.R < 0.3f && Color.G > 0.7f && Color.B > 0.7f);
			AddCeilingFluorescentFixture(Loc, bAlignY, bAmberTube, bCyanTube);
			break;
		}
		case EPSLightFixtureType::EmergencyStrobe:
			AddEmergencyStrobeFixture(Loc);
			// Position bulb directly beneath the caged red strobe lens so the steel cap never occludes light
			EffectiveLightLoc = Loc - FVector(0.0f, 0.0f, 8.0f);
			break;
		case EPSLightFixtureType::SpecimenCap:
			AddSpecimenCapFixture(Loc, Loc.Z < 150.0f);
			break;
		case EPSLightFixtureType::WallMonitorSconce:
			AddWallMonitorSconceFixture(Loc, WallAttachNormal);
			break;
		}

		if (APointLight* Light = SpawnSectorActor<APointLight>(EffectiveLightLoc, FRotator::ZeroRotator, Name))
		{
			if (UPointLightComponent* PLC = Cast<UPointLightComponent>(Light->GetLightComponent()))
			{
				PLC->SetMobility(EComponentMobility::Movable);
				PLC->SetLightColor(Color);
				// Milestone 6.1 readability boost (~2.5x intensity, ~1.25x attenuation radius; preserves flicker & fixture ratios)
				PLC->SetIntensity(Intensity * 2.5f);
				PLC->SetAttenuationRadius(Radius * 1.25f);
				PLC->SetSourceRadius(12.0f);
				PLC->SetCastShadows(bCastShadows);
			}
			if (bEmergencyFlicker)
			{
				EmergencyRedLights.Add(Light);
			}
		}
	};

	// Moody abandoned-lab palette: readable dim cold-white/amber corridor fills + prominent wet reflections, cyan tubes & red beacons.
	const FLinearColor DimEmergencyWhite(0.66f, 0.78f, 0.90f, 1.0f);
	const FLinearColor EmergencyRed(1.0f, 0.06f, 0.03f, 1.0f);
	const FLinearColor DimAmber(1.0f, 0.56f, 0.16f, 1.0f);
	const FLinearColor CryoCyan(0.14f, 0.88f, 0.82f, 1.0f);

	// Zone 1: Suspended fluorescent worklight + wall-mounted security monitor sconce + ceiling-caged red shutter beacon
	SpawnLabLight(FVector(580.0f, 3700.0f, 405.0f), DimEmergencyWhite, 1100.0f, 1150.0f, EPSLightFixtureType::CeilingFluorescent, false, TEXT("PS_Light_Z1_AirlockDim"), true, false);
	SpawnLabLight(FVector(880.0f, 2236.0f, 252.0f), CryoCyan, 480.0f, 620.0f, EPSLightFixtureType::WallMonitorSconce, false, TEXT("PS_Light_Z1_SecurityMonitors"), false, false, FVector(0.0f, 1.0f, 0.0f));
	SpawnLabLight(FVector(1510.0f, 3700.0f, 412.0f), EmergencyRed, 1100.0f, 780.0f, EPSLightFixtureType::EmergencyStrobe, true, TEXT("PS_Light_Z1_ShutterWarningBeacon"), true);

	// Zone 2: Specimen cap/pedestal lights, ceiling-caged slam beacons (above 385cm lintel) + suspended corridor fluorescents
	SpawnLabLight(FVector(2900.0f, 2950.0f, 322.0f), CryoCyan, 1150.0f, 740.0f, EPSLightFixtureType::SpecimenCap, false, TEXT("PS_Light_Z2_CryoVat_NW"), false);
	SpawnLabLight(FVector(3900.0f, 2950.0f, 72.0f), DimAmber, 680.0f, 580.0f, EPSLightFixtureType::SpecimenCap, true, TEXT("PS_Light_Z2_CryoVat_NE_Breached"), false);
	SpawnLabLight(FVector(2900.0f, 4450.0f, 72.0f), DimAmber, 680.0f, 580.0f, EPSLightFixtureType::SpecimenCap, true, TEXT("PS_Light_Z2_CryoVat_SW_Breached"), false);
	SpawnLabLight(FVector(3900.0f, 4450.0f, 322.0f), CryoCyan, 1150.0f, 740.0f, EPSLightFixtureType::SpecimenCap, false, TEXT("PS_Light_Z2_CryoVat_SE"), false);
	SpawnLabLight(FVector(3345.0f, 1900.0f, 416.0f), EmergencyRed, 1050.0f, 820.0f, EPSLightFixtureType::EmergencyStrobe, true, TEXT("PS_Light_Z2_RedSlamNorth"), true);
	SpawnLabLight(FVector(3345.0f, 5500.0f, 416.0f), EmergencyRed, 1050.0f, 820.0f, EPSLightFixtureType::EmergencyStrobe, true, TEXT("PS_Light_Z2_RedSlamSouth"), true);
	SpawnLabLight(FVector(2050.0f, 3700.0f, 405.0f), DimEmergencyWhite, 950.0f, 1250.0f, EPSLightFixtureType::CeilingFluorescent, false, TEXT("PS_Light_Z2_WestPromenadeFill"), false, true);
	SpawnLabLight(FVector(4750.0f, 3700.0f, 405.0f), DimEmergencyWhite, 950.0f, 1250.0f, EPSLightFixtureType::CeilingFluorescent, false, TEXT("PS_Light_Z2_EastPromenadeFill"), false, true);
	SpawnLabLight(FVector(3320.0f, 800.0f, 398.0f), DimAmber, 820.0f, 1150.0f, EPSLightFixtureType::CeilingFluorescent, false, TEXT("PS_Light_Z2_NorthSideLabFill"), false, false);
	SpawnLabLight(FVector(3320.0f, 6650.0f, 398.0f), DimAmber, 820.0f, 1150.0f, EPSLightFixtureType::CeilingFluorescent, false, TEXT("PS_Light_Z2_SouthSideLabFill"), false, false);

	// Zone 3: Suspended server aisle & genetics core fluorescents + ceiling-caged red maintenance strobes
	SpawnLabLight(FVector(6300.0f, 1260.0f, 398.0f), DimAmber, 920.0f, 1250.0f, EPSLightFixtureType::CeilingFluorescent, false, TEXT("PS_Light_Z3_ServerFaultGlow"), false, false);
	SpawnLabLight(FVector(7450.0f, 1950.0f, 402.0f), DimEmergencyWhite, 960.0f, 1250.0f, EPSLightFixtureType::CeilingFluorescent, false, TEXT("PS_Light_Z3_ServerSouthAisleFill"), false, false);
	SpawnLabLight(FVector(8450.0f, 1200.0f, 402.0f), EmergencyRed, 1050.0f, 860.0f, EPSLightFixtureType::EmergencyStrobe, true, TEXT("PS_Light_Z3_RedMaintenanceNE"), true);
	SpawnLabLight(FVector(6900.0f, 3025.0f, 398.0f), CryoCyan, 900.0f, 1050.0f, EPSLightFixtureType::CeilingFluorescent, false, TEXT("PS_Light_Z3_GeneticsConsoleGlow"), false, false);
	SpawnLabLight(FVector(6900.0f, 4500.0f, 398.0f), EmergencyRed, 980.0f, 860.0f, EPSLightFixtureType::EmergencyStrobe, true, TEXT("PS_Light_Z3_RedMaintenanceSouth"), true);
	SpawnLabLight(FVector(8320.0f, 3025.0f, 402.0f), DimEmergencyWhite, 860.0f, 1150.0f, EPSLightFixtureType::CeilingFluorescent, false, TEXT("PS_Light_Z3_EastCatwalkFill"), false, true);

	// Zone 4: Suspended bay fluorescents (clear of ceiling ribs) + ceiling-caged pulsing red extraction strobes
	SpawnLabLight(FVector(7400.0f, 6100.0f, 405.0f), DimEmergencyWhite, 960.0f, 1300.0f, EPSLightFixtureType::CeilingFluorescent, false, TEXT("PS_Light_Z4_BayCenterFill"), false, false);
	SpawnLabLight(FVector(8920.0f, 6100.0f, 405.0f), DimEmergencyWhite, 760.0f, 880.0f, EPSLightFixtureType::CeilingFluorescent, false, TEXT("PS_Light_Z4_BulkheadConsoleDim"), false, true);
	SpawnLabLight(FVector(8650.0f, 5450.0f, 395.0f), EmergencyRed, 1250.0f, 940.0f, EPSLightFixtureType::EmergencyStrobe, true, TEXT("PS_Light_Z4_RedBeaconNorth"), true);
	SpawnLabLight(FVector(8650.0f, 6750.0f, 395.0f), EmergencyRed, 1250.0f, 940.0f, EPSLightFixtureType::EmergencyStrobe, true, TEXT("PS_Light_Z4_RedBeaconSouth"), true);

	// Connecting Tunnel Interior Conduit Lights (strictly <= 500 cd so shadow stealth inside crawlspaces is preserved!)
	auto SpawnTunnelConduitLight = [this, &DimAmber](const FVector& Loc, const FString& Name)
	{
		if (APointLight* Light = SpawnSectorActor<APointLight>(Loc, FRotator::ZeroRotator, Name))
		{
			if (UPointLightComponent* PLC = Cast<UPointLightComponent>(Light->GetLightComponent()))
			{
				PLC->SetMobility(EComponentMobility::Movable);
				PLC->SetLightColor(DimAmber);
				PLC->SetIntensity(380.0f);
				PLC->SetAttenuationRadius(420.0f);
				PLC->SetSourceRadius(8.0f);
				PLC->SetCastShadows(false);
			}
		}
	};

	SpawnTunnelConduitLight(FVector(6450.0f, 3882.5f, 114.0f), TEXT("PS_Light_Tunnel1_ConduitWest"));
	SpawnTunnelConduitLight(FVector(7350.0f, 3882.5f, 114.0f), TEXT("PS_Light_Tunnel1_ConduitEast"));
	SpawnTunnelConduitLight(FVector(8767.5f, 2125.0f, 114.0f), TEXT("PS_Light_Tunnel2_ConduitNorth"));
	SpawnTunnelConduitLight(FVector(8767.5f, 2875.0f, 114.0f), TEXT("PS_Light_Tunnel2_ConduitSouth"));
	SpawnTunnelConduitLight(FVector(5200.0f, 4400.0f, 274.0f), TEXT("PS_Light_Tunnel3_ElevatedVentConduit"));
	// Subtle warm amber worklight above West walkable steel stairs so the relocated elevated vent is immediately readable
	SpawnLabLight(FVector(4930.0f, 4560.0f, 385.0f), DimAmber, 680.0f, 760.0f, EPSLightFixtureType::CeilingFluorescent, false, TEXT("PS_Light_Z2_ElevatedVentApproach"), false, false);
}
