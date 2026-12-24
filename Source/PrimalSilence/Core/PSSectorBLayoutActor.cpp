#include "Core/PSSectorBLayoutActor.h"

#include "AI/PSPatrolWaypoint.h"
#include "AI/PSRaptorCharacter.h"
#include "Components/BoxComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Core/PSGameMode.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/PointLight.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/PlayerStart.h"
#include "Interactables/PSBreakerTerminal.h"
#include "Interactables/PSExtractionBulkhead.h"
#include "Interactables/PSFlareBox.h"
#include "Interactables/PSHidingSpot.h"
#include "Interactables/PSMouseDragDoor.h"
#include "Interactables/PSSlamDoor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "NavAreas/NavArea_Null.h"
#include "NavModifierComponent.h"
#include "NavigationSystem.h"
#include "UObject/ConstructorHelpers.h"

namespace SectorBConsts
{
	constexpr float CeilingZ = 400.0f;
	constexpr float FloorThickness = 50.0f;
	constexpr float CeilingThickness = 50.0f;
	constexpr float OuterWallThickness = 40.0f;
	constexpr float InnerWallThickness = 30.0f;
}

// ============================================================================
// APSCrawlspaceNavBlocker
// ============================================================================

APSCrawlspaceNavBlocker::APSCrawlspaceNavBlocker()
{
	PrimaryActorTick.bCanEverTick = false;

	NavExclusionBox = CreateDefaultSubobject<UBoxComponent>(TEXT("NavExclusionBox"));
	SetRootComponent(NavExclusionBox);
	NavExclusionBox->SetBoxExtent(FVector(520.0f, 115.0f, 70.0f));
	NavExclusionBox->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	NavExclusionBox->SetCanEverAffectNavigation(true);

	NavModifier = CreateDefaultSubobject<UNavModifierComponent>(TEXT("NavModifier"));
	NavModifier->FailsafeExtent = FVector(520.0f, 115.0f, 70.0f);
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

	auto SetupISM = [this](const TCHAR* Name) -> UInstancedStaticMeshComponent*
	{
		UInstancedStaticMeshComponent* Comp = CreateDefaultSubobject<UInstancedStaticMeshComponent>(Name);
		Comp->SetupAttachment(SceneRoot);
		Comp->SetMobility(EComponentMobility::Static);
		Comp->SetCollisionProfileName(TEXT("BlockAll"));
		Comp->SetCanEverAffectNavigation(true);
		return Comp;
	};

	WallInstances = SetupISM(TEXT("WallInstances"));
	FloorCeilingInstances = SetupISM(TEXT("FloorCeilingInstances"));
	TrimPillarInstances = SetupISM(TEXT("TrimPillarInstances"));
	GlassMullionInstances = SetupISM(TEXT("GlassMullionInstances"));
	HazardAccentInstances = SetupISM(TEXT("HazardAccentInstances"));

	GlassCollisionInstances = SetupISM(TEXT("GlassCollisionInstances"));
	GlassCollisionInstances->SetVisibility(false);
	GlassCollisionInstances->SetCastShadow(false);
	GlassCollisionInstances->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	GlassCollisionInstances->SetCollisionResponseToAllChannels(ECR_Block);
	// Let player & Velociraptor sight lines pass cleanly through specimen observation windows.
	GlassCollisionInstances->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
	GlassCollisionInstances->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMeshAsset(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (CubeMeshAsset.Succeeded())
	{
		WallInstances->SetStaticMesh(CubeMeshAsset.Object);
		FloorCeilingInstances->SetStaticMesh(CubeMeshAsset.Object);
		TrimPillarInstances->SetStaticMesh(CubeMeshAsset.Object);
		GlassMullionInstances->SetStaticMesh(CubeMeshAsset.Object);
		GlassCollisionInstances->SetStaticMesh(CubeMeshAsset.Object);
		HazardAccentInstances->SetStaticMesh(CubeMeshAsset.Object);
	}
}

void APSSectorBWorldBuilder::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	ApplyGreyboxMaterials();
}

void APSSectorBWorldBuilder::BeginPlay()
{
	Super::BeginPlay();

	ApplyGreyboxMaterials();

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
		float BaseIntensity = 900.0f;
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

		const float BaseIntensity = EmergencyLightBaseIntensities.IsValidIndex(i) ? EmergencyLightBaseIntensities[i] : 900.0f;
		const float Phase = FlickerElapsed * (3.2f + (i % 4) * 1.15f) + static_cast<float>(i) * 1.73f;
		const float Wave = 0.78f + 0.16f * FMath::Sin(Phase) + 0.06f * FMath::Sin(Phase * 5.7f);
		// Occasional brief dip for tension.
		const float Dip = (FMath::Sin(Phase * 0.43f) > 0.94f) ? 0.35f : 1.0f;
		PLC->SetIntensity(BaseIntensity * Wave * Dip);
	}
}

void APSSectorBWorldBuilder::ApplyGreyboxMaterials()
{
	auto ApplyColor = [](UInstancedStaticMeshComponent* Comp, const FLinearColor& Color)
	{
		if (!Comp)
		{
			return;
		}
		UMaterialInstanceDynamic* MID = Cast<UMaterialInstanceDynamic>(Comp->GetMaterial(0));
		if (!MID)
		{
			MID = Comp->CreateAndSetMaterialInstanceDynamic(0);
		}
		if (MID)
		{
			MID->SetVectorParameterValue(TEXT("Color"), Color);
		}
	};

	ApplyColor(WallInstances, FLinearColor(0.09f, 0.10f, 0.11f, 1.0f));          // Dark lab concrete
	ApplyColor(FloorCeilingInstances, FLinearColor(0.055f, 0.06f, 0.065f, 1.0f)); // Industrial slate floor/ceiling
	ApplyColor(TrimPillarInstances, FLinearColor(0.14f, 0.16f, 0.18f, 1.0f));  // Gunmetal steel & desks
	ApplyColor(GlassMullionInstances, FLinearColor(0.16f, 0.36f, 0.42f, 1.0f)); // Specimen observation cyan mullions
	ApplyColor(HazardAccentInstances, FLinearColor(0.45f, 0.10f, 0.07f, 1.0f)); // Containment warning trim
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

	if (WallInstances) { WallInstances->ClearInstances(); }
	if (FloorCeilingInstances) { FloorCeilingInstances->ClearInstances(); }
	if (TrimPillarInstances) { TrimPillarInstances->ClearInstances(); }
	if (GlassMullionInstances) { GlassMullionInstances->ClearInstances(); }
	if (GlassCollisionInstances) { GlassCollisionInstances->ClearInstances(); }
	if (HazardAccentInstances) { HazardAccentInstances->ClearInstances(); }

	bHasBuiltGeometry = false;
}

void APSSectorBWorldBuilder::BuildSectorBLayout()
{
	ClearSectorBLayout();

	// Snap builder to world origin so all Sector B coordinates are absolute & deterministic.
	SetActorLocationAndRotation(FVector::ZeroVector, FRotator::ZeroRotator);

	BuildArchitecture();
	BuildGameplayActors();
	BuildAtmosphereAndLighting();
	ApplyGreyboxMaterials();

	bHasBuiltGeometry = true;

	if (UWorld* World = GetWorld())
	{
		if (UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World))
		{
			NavSys->Build();
		}
	}

	UE_LOG(LogTemp, Log, TEXT("PSSectorBWorldBuilder: Built Sector B greybox (%d wall blocks, %d spawned gameplay/lighting actors)."),
		WallInstances ? WallInstances->GetInstanceCount() : 0, SpawnedActors.Num());
}

void APSSectorBWorldBuilder::AddBoxInstance(UInstancedStaticMeshComponent* TargetISM, const FVector& MinCorner, const FVector& MaxCorner)
{
	if (!TargetISM)
	{
		return;
	}

	const FVector Size = MaxCorner - MinCorner;
	if (Size.X <= 1.0f || Size.Y <= 1.0f || Size.Z <= 1.0f)
	{
		return;
	}

	const FVector Center = (MinCorner + MaxCorner) * 0.5f;
	// /Engine/BasicShapes/Cube is 100x100x100 cm.
	const FVector Scale = Size / 100.0f;
	TargetISM->AddInstance(FTransform(FRotator::ZeroRotator, Center, Scale));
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
	// Door lintel above opening
	AddWallSegment(FVector(DoorMinX, WallY - HalfT, DoorHeight), FVector(DoorMaxX, WallY + HalfT, SectorBConsts::CeilingZ));
	// Hazard stripe above lintel
	AddBoxInstance(HazardAccentInstances, FVector(DoorMinX, WallY - HalfT - 4.0f, DoorHeight + 8.0f), FVector(DoorMaxX, WallY + HalfT + 4.0f, DoorHeight + 24.0f));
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
	// Door lintel above opening
	AddWallSegment(FVector(WallX - HalfT, DoorMinY, DoorHeight), FVector(WallX + HalfT, DoorMaxY, SectorBConsts::CeilingZ));
	// Hazard stripe above lintel
	AddBoxInstance(HazardAccentInstances, FVector(WallX - HalfT - 4.0f, DoorMinY, DoorHeight + 8.0f), FVector(WallX + HalfT + 4.0f, DoorMaxY, DoorHeight + 24.0f));
}

void APSSectorBWorldBuilder::AddObservationGlassWallX(float WallY, float StartX, float EndX, float Thickness)
{
	const float HalfT = Thickness * 0.5f;
	// Solid waist-high base (0..105cm) and upper soffit (295..400cm)
	AddWallSegment(FVector(StartX, WallY - HalfT, 0.0f), FVector(EndX, WallY + HalfT, 105.0f));
	AddWallSegment(FVector(StartX, WallY - HalfT, 295.0f), FVector(EndX, WallY + HalfT, SectorBConsts::CeilingZ));

	// Invisible glass collision pane (blocks Pawns/Physics, ignores Visibility/Camera so LOS works!)
	AddBoxInstance(GlassCollisionInstances, FVector(StartX, WallY - 6.0f, 105.0f), FVector(EndX, WallY + 6.0f, 295.0f));

	// Cyan-tinted steel observation mullions every 240cm + top/bottom sills
	AddBoxInstance(GlassMullionInstances, FVector(StartX, WallY - HalfT - 2.0f, 102.0f), FVector(EndX, WallY + HalfT + 2.0f, 114.0f));
	AddBoxInstance(GlassMullionInstances, FVector(StartX, WallY - HalfT - 2.0f, 286.0f), FVector(EndX, WallY + HalfT + 2.0f, 298.0f));

	for (float X = StartX; X <= EndX + 1.0f; X += 240.0f)
	{
		const float ClampedX = FMath::Min(X, EndX);
		AddBoxInstance(GlassMullionInstances, FVector(ClampedX - 8.0f, WallY - 10.0f, 105.0f), FVector(ClampedX + 8.0f, WallY + 10.0f, 295.0f));
	}
}

void APSSectorBWorldBuilder::AddLabDesk(const FVector& CenterBottom, float YawDegrees)
{
	// 220cm wide x 100cm deep x 115cm clear underside height (so crouched player fits easily underneath)
	const bool bRotated = FMath::Abs(FMath::Fmod(YawDegrees, 180.0f)) > 45.0f;
	const float HalfX = bRotated ? 55.0f : 115.0f;
	const float HalfY = bRotated ? 115.0f : 55.0f;
	const float TopMinZ = 112.0f;
	const float TopMaxZ = 124.0f;

	// Tabletop
	AddBoxInstance(TrimPillarInstances,
		FVector(CenterBottom.X - HalfX, CenterBottom.Y - HalfY, TopMinZ),
		FVector(CenterBottom.X + HalfX, CenterBottom.Y + HalfY, TopMaxZ));

	// Corner legs
	const float LegSize = 14.0f;
	const float OffX = HalfX - LegSize;
	const float OffY = HalfY - LegSize;
	AddBoxInstance(TrimPillarInstances, FVector(CenterBottom.X - OffX - LegSize, CenterBottom.Y - OffY - LegSize, 0.0f), FVector(CenterBottom.X - OffX, CenterBottom.Y - OffY, TopMinZ));
	AddBoxInstance(TrimPillarInstances, FVector(CenterBottom.X + OffX, CenterBottom.Y - OffY - LegSize, 0.0f), FVector(CenterBottom.X + OffX + LegSize, CenterBottom.Y - OffY, TopMinZ));
	AddBoxInstance(TrimPillarInstances, FVector(CenterBottom.X - OffX - LegSize, CenterBottom.Y + OffY, 0.0f), FVector(CenterBottom.X - OffX, CenterBottom.Y + OffY + LegSize, TopMinZ));
	AddBoxInstance(TrimPillarInstances, FVector(CenterBottom.X + OffX, CenterBottom.Y + OffY, 0.0f), FVector(CenterBottom.X + OffX + LegSize, CenterBottom.Y + OffY + LegSize, TopMinZ));
}

void APSSectorBWorldBuilder::BuildArchitecture()
{
	using namespace SectorBConsts;

	// =========================================================================
	// 1. MASTER FLOOR & ENCLOSED CEILING (60m x 50m = 6000 x 5000 cm)
	// =========================================================================
	AddBoxInstance(FloorCeilingInstances, FVector(-50.0f, -50.0f, -FloorThickness), FVector(6050.0f, 5050.0f, 0.0f));
	AddBoxInstance(FloorCeilingInstances, FVector(-50.0f, -50.0f, CeilingZ), FVector(6050.0f, 5050.0f, CeilingZ + CeilingThickness));

	// =========================================================================
	// 2. ZONE 1: INTAKE AIRLOCK (West, X=[0..1000], Y=[1900..3100])
	// =========================================================================
	AddWallSegment(FVector(0.0f, 1900.0f, 0.0f), FVector(OuterWallThickness, 3100.0f, CeilingZ)); // West back wall
	AddWallSegment(FVector(0.0f, 1900.0f - OuterWallThickness, 0.0f), FVector(1000.0f, 1900.0f, CeilingZ)); // North airlock wall
	AddWallSegment(FVector(0.0f, 3100.0f, 0.0f), FVector(1000.0f, 3100.0f + OuterWallThickness, CeilingZ)); // South airlock wall

	// Zone 1 -> Zone 2 wall at X=1000 (also forms Zone 2's West boundary Y=[1000..4000])
	AddWallWithDoorwayY(1000.0f, 1000.0f, 4000.0f, 2500.0f, 200.0f, 260.0f, InnerWallThickness);

	// =========================================================================
	// 3. ZONE 2: SPECIMEN OBSERVATION HUB (Center, X=[1000..3400], Y=[1000..4000])
	// =========================================================================
	// Outer North & South walls of Zone 2
	AddWallSegment(FVector(1000.0f, 1000.0f - OuterWallThickness, 0.0f), FVector(3400.0f, 1000.0f, CeilingZ));
	AddWallSegment(FVector(1000.0f, 4000.0f, 0.0f), FVector(4400.0f, 4000.0f + OuterWallThickness, CeilingZ)); // Extends to Zone 4 connector

	// Central Specimen Observation Room (X=[1600..2800], Y=[1800..3200])
	// North & South walls are glass observation windows for cross-corridor sightlines!
	AddObservationGlassWallX(1800.0f, 1600.0f, 2800.0f);
	AddObservationGlassWallX(3200.0f, 1600.0f, 2800.0f);
	// West & East walls of Observation Room have open 240cm doorways at Y=2500 (true figure-8 loop)
	AddWallWithDoorwayY(1600.0f, 1800.0f, 3200.0f, 2500.0f, 240.0f, 270.0f, InnerWallThickness);
	AddWallWithDoorwayY(2800.0f, 1800.0f, 3200.0f, 2500.0f, 240.0f, 270.0f, InnerWallThickness);

	// Exposed Central Specimen Pillar at (2200, 2500) holding Emergency Flare Box #1
	AddBoxInstance(TrimPillarInstances, FVector(2120.0f, 2420.0f, 0.0f), FVector(2280.0f, 2580.0f, CeilingZ));
	AddBoxInstance(HazardAccentInstances, FVector(2116.0f, 2416.0f, 180.0f), FVector(2284.0f, 2584.0f, 200.0f));

	// Two Main Loop Choke-Point Bulkhead Partitions for APSSlamDoor #1 (North) and #2 (South)
	AddWallWithDoorwayY(2200.0f, 1000.0f, 1800.0f, 1400.0f, 210.0f, 265.0f, InnerWallThickness);
	AddWallWithDoorwayY(2200.0f, 3200.0f, 4000.0f, 3600.0f, 210.0f, 265.0f, InnerWallThickness);

	// Lab Desks in Zone 2 (with APSHidingSpots underneath)
	AddLabDesk(FVector(1750.0f, 1140.0f, 0.0f), 0.0f);  // North Corridor Desk
	AddLabDesk(FVector(2650.0f, 3860.0f, 0.0f), 0.0f);  // South Corridor Desk
	AddLabDesk(FVector(1850.0f, 2020.0f, 0.0f), 0.0f);  // Inside Specimen Hub Desk

	// =========================================================================
	// 4. ZONE 2 <-> ZONE 3 DIVIDING WALL (X = 3400, Y = [400..4000])
	//    - North crossing (Y=1400): Secondary MouseDragDoor #1
	//    - Center crossing (Y=2500): Always-open main bulkhead archway (guarantees reachability!)
	//    - South crossing (Y=3600): Secondary MouseDragDoor #2
	// =========================================================================
	AddWallSegment(FVector(3400.0f - 15.0f, 400.0f, 0.0f), FVector(3400.0f + 15.0f, 1000.0f, CeilingZ));
	AddWallWithDoorwayY(3400.0f, 1000.0f, 1950.0f, 1400.0f, 200.0f, 260.0f, InnerWallThickness);
	AddWallWithDoorwayY(3400.0f, 1950.0f, 3050.0f, 2500.0f, 260.0f, 280.0f, InnerWallThickness);
	AddWallWithDoorwayY(3400.0f, 3050.0f, 4000.0f, 3600.0f, 200.0f, 260.0f, InnerWallThickness);

	// =========================================================================
	// 5. ZONE 3: GENETICS & MAINTENANCE LOOP (East/NE, X=[3400..5800], Y=[400..3400])
	// =========================================================================
	// Outer North wall of Zone 3 (Y=400) and East perimeter wall (X=5800, Y=[400..4800])
	AddWallSegment(FVector(3400.0f, 400.0f - OuterWallThickness, 0.0f), FVector(5800.0f + OuterWallThickness, 400.0f, CeilingZ));
	AddWallSegment(FVector(5800.0f, 400.0f, 0.0f), FVector(5800.0f + OuterWallThickness, 4800.0f + OuterWallThickness, CeilingZ));

	// Genetics Lab Core (X=[4000..5200], Y=[1200..2400])
	// - North wall (Y=1200): Secondary MouseDragDoor #4 at X=4600
	AddWallWithDoorwayX(1200.0f, 4000.0f, 5200.0f, 4600.0f, 200.0f, 260.0f, InnerWallThickness);
	// - West wall (X=4000): Always-open doorway at Y=1800
	AddWallWithDoorwayY(4000.0f, 1200.0f, 2400.0f, 1800.0f, 220.0f, 270.0f, InnerWallThickness);
	// - East wall (X=5200): Secondary MouseDragDoor #3 at Y=1800
	AddWallWithDoorwayY(5200.0f, 1200.0f, 2400.0f, 1800.0f, 200.0f, 260.0f, InnerWallThickness);
	// - South wall (Y=2400): Solid wall separating Core from the Maintenance Crawlspace
	AddWallSegment(FVector(4000.0f, 2400.0f - 15.0f, 0.0f), FVector(5200.0f, 2400.0f + 15.0f, CeilingZ));

	// Tight Low-Ceiling Maintenance Crawlspace (X=[4100..5100], Y=[2415..2620], clear height Z=[0..120])
	// Low duct ceiling soffit from Z=120 to Z=400 so ONLY a crouched player (88cm tall) fits!
	AddBoxInstance(TrimPillarInstances, FVector(4100.0f, 2415.0f, 120.0f), FVector(5100.0f, 2640.0f, CeilingZ));
	// South wall of crawlspace (Y=2640) enclosing the tunnel
	AddWallSegment(FVector(4100.0f, 2620.0f, 0.0f), FVector(5100.0f, 2650.0f, CeilingZ));
	// Hazard warning stripes over both low crawlspace entrances
	AddBoxInstance(HazardAccentInstances, FVector(4094.0f, 2415.0f, 122.0f), FVector(4106.0f, 2620.0f, 140.0f));
	AddBoxInstance(HazardAccentInstances, FVector(5094.0f, 2415.0f, 122.0f), FVector(5106.0f, 2620.0f, 140.0f));

	// Central Genetics Console Pillar inside Core (for Breaker #3)
	AddBoxInstance(TrimPillarInstances, FVector(4520.0f, 1740.0f, 0.0f), FVector(4680.0f, 1860.0f, 220.0f));

	// Decorative glass catwalk rail/mullions along East aisle near FlareBox #2
	AddBoxInstance(GlassMullionInstances, FVector(5760.0f, 1600.0f, 0.0f), FVector(5795.0f, 2400.0f, 110.0f));

	// =========================================================================
	// 6. ZONE 4: EXTRACTION BULKHEAD (South-East, X=[4400..5800], Y=[3400..4800])
	//    Connected via BOTH Zone 3 South archway (Y=3400) and Zone 2 South corridor (X=4400)
	// =========================================================================
	// Wall between Zone 3 South aisle and Zone 4 at Y=3400 (open 300cm archway at X=5100)
	AddWallWithDoorwayX(3400.0f, 4400.0f, 5800.0f, 5100.0f, 300.0f, 280.0f, InnerWallThickness);
	// West wall of Zone 4 at X=4400 (open 300cm corridor from Zone 2 South at Y=3700)
	AddWallWithDoorwayY(4400.0f, 3400.0f, 4800.0f, 3700.0f, 300.0f, 280.0f, InnerWallThickness);
	// South perimeter wall of Zone 4 (Y=4800)
	AddWallSegment(FVector(4400.0f, 4800.0f, 0.0f), FVector(5800.0f + OuterWallThickness, 4800.0f + OuterWallThickness, CeilingZ));
	// Seal off unused pocket between Zone 2 South (X=[3400..4400], Y=3400) and Zone 3 South
	// Note: X=[3400..4400], Y=[3400..4000] is an open South-East transition hall connecting Zone 2 South to Zone 4!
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
	// 1. Player Start (Zone 1: Intake Airlock, safe start facing East into shutter)
	SpawnSectorActor<APlayerStart>(FVector(320.0f, 2500.0f, 100.0f), FRotator(0.0f, 0.0f, 0.0f), TEXT("PS_PlayerStart_Zone1"));

	// 2. Primary Intake Airlock Rusty Shutter (Zone 1 -> Zone 2, NOT secondary so never jammed)
	if (APSMouseDragDoor* IntakeShutter = SpawnSectorActor<APSMouseDragDoor>(FVector(1000.0f, 2500.0f, 0.0f), FRotator(0.0f, 0.0f, 0.0f), TEXT("PS_AirlockShutter_Zone1")))
	{
		IntakeShutter->bIsSecondaryDoor = false;
	}

	// 3. Four Secondary Mouse-Drag Doors (GameMode randomly jams 2 of these 4 each run!)
	struct FSecondaryDoorSpec { FVector Loc; float Yaw; const TCHAR* Name; };
	const FSecondaryDoorSpec SecondaryDoors[] = {
		{ FVector(3400.0f, 1400.0f, 0.0f),  0.0f, TEXT("PS_SecondaryDoor_1_Z2Z3_North") },
		{ FVector(3400.0f, 3600.0f, 0.0f),  0.0f, TEXT("PS_SecondaryDoor_2_Z2Z3_South") },
		{ FVector(5200.0f, 1800.0f, 0.0f),  0.0f, TEXT("PS_SecondaryDoor_3_GeneticsEast") },
		{ FVector(4600.0f, 1200.0f, 0.0f), 90.0f, TEXT("PS_SecondaryDoor_4_GeneticsNorth") }
	};
	for (const FSecondaryDoorSpec& Spec : SecondaryDoors)
	{
		if (APSMouseDragDoor* Door = SpawnSectorActor<APSMouseDragDoor>(Spec.Loc, FRotator(0.0f, Spec.Yaw, 0.0f), Spec.Name))
		{
			Door->bIsSecondaryDoor = true;
		}
	}

	// 4. Two Heavy Slam Bulkhead Doors (Zone 2 North & South main loop choke points)
	SpawnSectorActor<APSSlamDoor>(FVector(2200.0f, 1400.0f, 0.0f), FRotator(0.0f, 0.0f, 0.0f), TEXT("PS_SlamDoor_1_HubNorth"));
	SpawnSectorActor<APSSlamDoor>(FVector(2200.0f, 3600.0f, 0.0f), FRotator(0.0f, 0.0f, 0.0f), TEXT("PS_SlamDoor_2_HubSouth"));

	// 5. Two Emergency Flare Boxes (Zone 2 exposed central pillar + Zone 3 East glass catwalk)
	SpawnSectorActor<APSFlareBox>(FVector(2112.0f, 2500.0f, 130.0f), FRotator(0.0f, 180.0f, 0.0f), TEXT("PS_FlareBox_1_CentralPillar"));
	SpawnSectorActor<APSFlareBox>(FVector(5750.0f, 2000.0f, 130.0f), FRotator(0.0f, 180.0f, 0.0f), TEXT("PS_FlareBox_2_EastCatwalk"));

	// 6. Hiding Spots (3 under-desk spots in Zone 2 + 2 overlapping spots inside Zone 3 low crawlspace)
	SpawnSectorActor<APSHidingSpot>(FVector(1750.0f, 1140.0f, 55.0f), FRotator::ZeroRotator, TEXT("PS_HidingSpot_Desk_HubNorth"));
	SpawnSectorActor<APSHidingSpot>(FVector(2650.0f, 3860.0f, 55.0f), FRotator::ZeroRotator, TEXT("PS_HidingSpot_Desk_HubSouth"));
	SpawnSectorActor<APSHidingSpot>(FVector(1850.0f, 2020.0f, 55.0f), FRotator::ZeroRotator, TEXT("PS_HidingSpot_Desk_Observation"));
	SpawnSectorActor<APSHidingSpot>(FVector(4350.0f, 2515.0f, 55.0f), FRotator::ZeroRotator, TEXT("PS_HidingSpot_Crawlspace_West"));
	SpawnSectorActor<APSHidingSpot>(FVector(4850.0f, 2515.0f, 55.0f), FRotator::ZeroRotator, TEXT("PS_HidingSpot_Crawlspace_East"));

	// NavMesh Exclusion over Zone 3 Maintenance Crawlspace (keeps Velociraptor out!)
	if (APSCrawlspaceNavBlocker* NavBlocker = SpawnSectorActor<APSCrawlspaceNavBlocker>(FVector(4600.0f, 2515.0f, 65.0f), FRotator::ZeroRotator, TEXT("PS_CrawlspaceNavExclusion")))
	{
		NavBlocker->ConfigureExtent(FVector(520.0f, 115.0f, 70.0f));
	}

	// 7. Three Candidate Breaker Terminals in Zone 3 (GameMode activates 2 of 3 per run!)
	SpawnSectorActor<APSBreakerTerminal>(FVector(3680.0f, 460.0f, 0.0f), FRotator(0.0f, 90.0f, 0.0f), TEXT("PS_Breaker_1_GeneticsNW"));
	SpawnSectorActor<APSBreakerTerminal>(FVector(5730.0f, 880.0f, 0.0f), FRotator(0.0f, 180.0f, 0.0f), TEXT("PS_Breaker_2_MaintenanceNE"));
	SpawnSectorActor<APSBreakerTerminal>(FVector(4490.0f, 1800.0f, 0.0f), FRotator(0.0f, 180.0f, 0.0f), TEXT("PS_Breaker_3_GeneticsCore"));

	// 8. Zone 4 Extraction Bulkhead (South-East, facing North into Extraction chamber)
	SpawnSectorActor<APSExtractionBulkhead>(FVector(5100.0f, 4680.0f, 0.0f), FRotator(0.0f, -90.0f, 0.0f), TEXT("PS_ExtractionBulkhead_Zone4"));

	// 9. Ten Continuous Multi-Loop Patrol Waypoints across Zones 2, 3, and 4
	struct FWaypointSpec { int32 Index; FVector Loc; const TCHAR* Zone; };
	const FWaypointSpec Waypoints[] = {
		{ 0, FVector(5500.0f, 1400.0f, 50.0f), TEXT("Zone3_East") },
		{ 1, FVector(5500.0f,  800.0f, 50.0f), TEXT("Zone3_NE") },
		{ 2, FVector(3700.0f,  800.0f, 50.0f), TEXT("Zone3_NW") },
		{ 3, FVector(3100.0f, 1400.0f, 50.0f), TEXT("Zone2_NE") },
		{ 4, FVector(1300.0f, 1400.0f, 50.0f), TEXT("Zone2_NW") },
		{ 5, FVector(1300.0f, 2500.0f, 50.0f), TEXT("Zone2_West") },
		{ 6, FVector(1300.0f, 3600.0f, 50.0f), TEXT("Zone2_SW") },
		{ 7, FVector(3100.0f, 3600.0f, 50.0f), TEXT("Zone2_SE") },
		{ 8, FVector(4900.0f, 3800.0f, 50.0f), TEXT("Zone4_Approach") },
		{ 9, FVector(5500.0f, 2900.0f, 50.0f), TEXT("Zone3_SE") }
	};
	for (const FWaypointSpec& WP : Waypoints)
	{
		const FString Label = FString::Printf(TEXT("PS_Waypoint_%02d_%s"), WP.Index, WP.Zone);
		if (APSPatrolWaypoint* WaypointActor = SpawnSectorActor<APSPatrolWaypoint>(WP.Loc, FRotator::ZeroRotator, Label))
		{
			WaypointActor->WaypointIndex = WP.Index;
			WaypointActor->ZoneName = FName(WP.Zone);
		}
	}

	// 10. Velociraptor Predator (spawned in Zone 3 East aisle so Zone 1 start is always safe)
	SpawnSectorActor<APSRaptorCharacter>(FVector(5500.0f, 1500.0f, 100.0f), FRotator(0.0f, 180.0f, 0.0f), TEXT("PS_Velociraptor_Zone3"));
}

void APSSectorBWorldBuilder::BuildAtmosphereAndLighting()
{
	// 1. Dark Atmospheric Exponential Height Fog
	if (AExponentialHeightFog* Fog = SpawnSectorActor<AExponentialHeightFog>(FVector(3000.0f, 2500.0f, 150.0f), FRotator::ZeroRotator, TEXT("PS_SectorB_DarkFog")))
	{
		if (UExponentialHeightFogComponent* FogComp = Fog->GetComponent())
		{
			FogComp->SetFogDensity(0.042f);
			FogComp->SetFogHeightFalloff(0.15f);
			FogComp->SetFogInscatteringColor(FLinearColor(0.012f, 0.020f, 0.028f, 1.0f));
			FogComp->SetFogMaxOpacity(0.85f);
			FogComp->SetStartDistance(250.0f);
		}
	}

	auto SpawnLabLight = [this](const FVector& Loc, const FLinearColor& Color, float Intensity, float Radius, bool bEmergencyFlicker, const FString& Name)
	{
		if (APointLight* Light = SpawnSectorActor<APointLight>(Loc, FRotator::ZeroRotator, Name))
		{
			if (UPointLightComponent* PLC = Cast<UPointLightComponent>(Light->GetLightComponent()))
			{
				PLC->SetMobility(EComponentMobility::Movable);
				PLC->SetLightColor(Color);
				PLC->SetIntensity(Intensity);
				PLC->SetAttenuationRadius(Radius);
				PLC->SetSourceRadius(18.0f);
				PLC->SetCastShadows(true);
			}
			if (bEmergencyFlicker)
			{
				EmergencyRedLights.Add(Light);
			}
		}
	};

	const FLinearColor ColdLabWhite(0.68f, 0.84f, 1.0f, 1.0f);
	const FLinearColor EmergencyRed(1.0f, 0.07f, 0.04f, 1.0f);
	const FLinearColor DimAmber(1.0f, 0.55f, 0.15f, 1.0f);

	// Zone 1: Intake Airlock (dim cold overhead + warm amber airlock indicator)
	SpawnLabLight(FVector(500.0f, 2500.0f, 340.0f), ColdLabWhite, 1600.0f, 750.0f, false, TEXT("PS_Light_Z1_Airlock"));
	SpawnLabLight(FVector(920.0f, 2500.0f, 290.0f), DimAmber, 650.0f, 450.0f, false, TEXT("PS_Light_Z1_ShutterWarn"));

	// Zone 2: Specimen Observation Hub (deliberate dark shadow pockets between cold overhead pools + red choke beacons)
	SpawnLabLight(FVector(2200.0f, 2500.0f, 350.0f), ColdLabWhite, 2200.0f, 900.0f, false, TEXT("PS_Light_Z2_SpecimenHubCenter"));
	SpawnLabLight(FVector(1300.0f, 1400.0f, 340.0f), ColdLabWhite, 1100.0f, 700.0f, false, TEXT("PS_Light_Z2_NorthWest"));
	SpawnLabLight(FVector(1300.0f, 3600.0f, 340.0f), ColdLabWhite, 1100.0f, 700.0f, false, TEXT("PS_Light_Z2_SouthWest"));
	SpawnLabLight(FVector(3100.0f, 2500.0f, 340.0f), ColdLabWhite, 1200.0f, 750.0f, false, TEXT("PS_Light_Z2_EastArch"));
	// Flickering red emergency lights at the 2 Slam Door choke points
	SpawnLabLight(FVector(2200.0f, 1400.0f, 310.0f), EmergencyRed, 950.0f, 650.0f, true, TEXT("PS_Light_Z2_RedSlamNorth"));
	SpawnLabLight(FVector(2200.0f, 3600.0f, 310.0f), EmergencyRed, 950.0f, 650.0f, true, TEXT("PS_Light_Z2_RedSlamSouth"));

	// Zone 3: Genetics & Maintenance Loop
	SpawnLabLight(FVector(3700.0f, 800.0f, 340.0f), ColdLabWhite, 1200.0f, 750.0f, false, TEXT("PS_Light_Z3_GeneticsNW"));
	SpawnLabLight(FVector(5500.0f, 900.0f, 340.0f), EmergencyRed, 950.0f, 700.0f, true, TEXT("PS_Light_Z3_RedMaintenanceNE"));
	SpawnLabLight(FVector(4600.0f, 1800.0f, 340.0f), ColdLabWhite, 1500.0f, 800.0f, false, TEXT("PS_Light_Z3_GeneticsCore"));
	SpawnLabLight(FVector(5500.0f, 2100.0f, 330.0f), ColdLabWhite, 1100.0f, 700.0f, false, TEXT("PS_Light_Z3_EastCatwalk"));
	SpawnLabLight(FVector(4600.0f, 2950.0f, 330.0f), EmergencyRed, 850.0f, 650.0f, true, TEXT("PS_Light_Z3_RedSouthLoop"));

	// Zone 4: Extraction Bulkhead (dramatic red emergency wash + cold overhead)
	SpawnLabLight(FVector(5100.0f, 4100.0f, 350.0f), ColdLabWhite, 1300.0f, 800.0f, false, TEXT("PS_Light_Z4_ExtractionChamber"));
	SpawnLabLight(FVector(4850.0f, 4550.0f, 300.0f), EmergencyRed, 1100.0f, 700.0f, true, TEXT("PS_Light_Z4_RedBeaconWest"));
	SpawnLabLight(FVector(5350.0f, 4550.0f, 300.0f), EmergencyRed, 1100.0f, 700.0f, true, TEXT("PS_Light_Z4_RedBeaconEast"));
}
