#include "Core/PSSectorBLayoutActor.h"

#include "AI/PSPatrolWaypoint.h"
#include "AI/PSRaptorCharacter.h"
#include "Components/BoxComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Core/PSAudioDirector.h"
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
	constexpr float CeilingZ = 420.0f;
	constexpr float FloorThickness = 50.0f;
	constexpr float CeilingThickness = 50.0f;
	constexpr float OuterWallThickness = 40.0f;
	constexpr float InnerWallThickness = 30.0f;
	constexpr float CrawlspaceCeilingZ = 125.0f;
}

// ============================================================================
// APSCrawlspaceNavBlocker
// ============================================================================

APSCrawlspaceNavBlocker::APSCrawlspaceNavBlocker()
{
	PrimaryActorTick.bCanEverTick = false;

	NavExclusionBox = CreateDefaultSubobject<UBoxComponent>(TEXT("NavExclusionBox"));
	SetRootComponent(NavExclusionBox);
	NavExclusionBox->SetBoxExtent(FVector(730.0f, 118.0f, 70.0f));
	NavExclusionBox->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	NavExclusionBox->SetCanEverAffectNavigation(true);

	NavModifier = CreateDefaultSubobject<UNavModifierComponent>(TEXT("NavModifier"));
	NavModifier->FailsafeExtent = FVector(730.0f, 118.0f, 70.0f);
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

	TrimPillarInstances = SetupISM(TEXT("TrimPillarInstances"));
	GlassMullionInstances = SetupISM(TEXT("GlassMullionInstances"));
	HazardAccentInstances = SetupISM(TEXT("HazardAccentInstances"), false);
	HazardRedInstances = SetupISM(TEXT("HazardRedInstances"), false);
	PipeCylinderInstances = SetupISM(TEXT("PipeCylinderInstances"), false);
	SpecimenGlassInstances = SetupISM(TEXT("SpecimenGlassInstances"));
	CyanScreenInstances = SetupISM(TEXT("CyanScreenInstances"), false);
	AmberScreenInstances = SetupISM(TEXT("AmberScreenInstances"), false);

	// Floor hazard stripes & ceiling pipes shouldn't snag movement/navigation.
	HazardAccentInstances->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	HazardRedInstances->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	CyanScreenInstances->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	AmberScreenInstances->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	GlassCollisionInstances = SetupISM(TEXT("GlassCollisionInstances"));
	GlassCollisionInstances->SetVisibility(false);
	GlassCollisionInstances->SetCastShadow(false);
	GlassCollisionInstances->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	GlassCollisionInstances->SetCollisionResponseToAllChannels(ECR_Block);
	// Let player & Velociraptor sight lines pass cleanly through specimen & vestibule observation windows.
	GlassCollisionInstances->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
	GlassCollisionInstances->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMeshAsset(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (CubeMeshAsset.Succeeded())
	{
		WallInstances->SetStaticMesh(CubeMeshAsset.Object);
		FloorInstances->SetStaticMesh(CubeMeshAsset.Object);
		CeilingMesh->SetStaticMesh(CubeMeshAsset.Object);
		TrimPillarInstances->SetStaticMesh(CubeMeshAsset.Object);
		GlassMullionInstances->SetStaticMesh(CubeMeshAsset.Object);
		GlassCollisionInstances->SetStaticMesh(CubeMeshAsset.Object);
		HazardAccentInstances->SetStaticMesh(CubeMeshAsset.Object);
		HazardRedInstances->SetStaticMesh(CubeMeshAsset.Object);
		CyanScreenInstances->SetStaticMesh(CubeMeshAsset.Object);
		AmberScreenInstances->SetStaticMesh(CubeMeshAsset.Object);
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
		const float Dip = (FMath::Sin(Phase * 0.43f) > 0.94f) ? 0.32f : 1.0f;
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

	ApplyColor(WallInstances, FLinearColor(0.085f, 0.095f, 0.105f, 1.0f));          // Dark lab concrete
	ApplyColor(FloorInstances, FLinearColor(0.05f, 0.055f, 0.062f, 1.0f));          // Industrial slate floor
	ApplyColor(CeilingMesh, FLinearColor(0.04f, 0.045f, 0.052f, 1.0f));             // Enclosed dark ceiling
	ApplyColor(TrimPillarInstances, FLinearColor(0.14f, 0.16f, 0.18f, 1.0f));       // Gunmetal steel, desks, racks, crates
	ApplyColor(GlassMullionInstances, FLinearColor(0.15f, 0.36f, 0.44f, 1.0f));     // Observation cyan-steel mullions
	ApplyColor(HazardAccentInstances, FLinearColor(0.82f, 0.60f, 0.05f, 1.0f));     // Industrial yellow hazard stripes
	ApplyColor(HazardRedInstances, FLinearColor(0.55f, 0.08f, 0.06f, 1.0f));        // Containment red warning trim
	ApplyColor(PipeCylinderInstances, FLinearColor(0.17f, 0.19f, 0.22f, 1.0f));     // Overhead ductwork & metallic cylinder caps
	ApplyColor(SpecimenGlassInstances, FLinearColor(0.14f, 0.62f, 0.56f, 1.0f));    // Illuminated cryo-specimen vat glass
	ApplyColor(CyanScreenInstances, FLinearColor(0.15f, 0.85f, 0.95f, 1.0f));       // Emissive-style cyan security/server screens
	ApplyColor(AmberScreenInstances, FLinearColor(0.95f, 0.55f, 0.08f, 1.0f));      // Amber warning monitor & LED strips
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
	ClearISM(TrimPillarInstances);
	ClearISM(GlassMullionInstances);
	ClearISM(GlassCollisionInstances);
	ClearISM(HazardAccentInstances);
	ClearISM(HazardRedInstances);
	ClearISM(PipeCylinderInstances);
	ClearISM(SpecimenGlassInstances);
	ClearISM(CyanScreenInstances);
	ClearISM(AmberScreenInstances);

	bHasBuiltGeometry = false;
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
	ApplyGreyboxMaterials();

	bHasBuiltGeometry = true;

	if (UWorld* World = GetWorld())
	{
		if (UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World))
		{
			NavSys->Build();
		}
	}

	UE_LOG(LogTemp, Log, TEXT("PSSectorBWorldBuilder: Built 80m x 65m Sector B (%d walls, %d trim/props, %d pipes, %d spawned actors)."),
		WallInstances ? WallInstances->GetInstanceCount() : 0,
		TrimPillarInstances ? TrimPillarInstances->GetInstanceCount() : 0,
		PipeCylinderInstances ? PipeCylinderInstances->GetInstanceCount() : 0,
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
	// /Engine/BasicShapes/Cube is 100x100x100 cm.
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
	// /Engine/BasicShapes/Cylinder has diameter 100cm (radius 50cm) and height 100cm along local Z.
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
	// Door lintel above opening
	AddWallSegment(FVector(DoorMinX, WallY - HalfT, DoorHeight), FVector(DoorMaxX, WallY + HalfT, SectorBConsts::CeilingZ));
	// Hazard stripe above lintel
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
	// Door lintel above opening
	AddWallSegment(FVector(WallX - HalfT, DoorMinY, DoorHeight), FVector(WallX + HalfT, DoorMaxY, SectorBConsts::CeilingZ));
	// Hazard stripe above lintel
	AddBoxInstance(HazardRedInstances, FVector(WallX - HalfT - 4.0f, DoorMinY, DoorHeight + 8.0f), FVector(WallX + HalfT + 4.0f, DoorMaxY, DoorHeight + 24.0f));
}

void APSSectorBWorldBuilder::AddObservationGlassWallX(float WallY, float StartX, float EndX, float Thickness)
{
	const float HalfT = Thickness * 0.5f;
	// Solid waist-high base (0..100cm) and upper soffit (305..420cm)
	AddWallSegment(FVector(StartX, WallY - HalfT, 0.0f), FVector(EndX, WallY + HalfT, 100.0f));
	AddWallSegment(FVector(StartX, WallY - HalfT, 305.0f), FVector(EndX, WallY + HalfT, SectorBConsts::CeilingZ));

	// Invisible glass collision pane (blocks Pawns/Physics, ignores Visibility/Camera so LOS works!)
	AddBoxInstance(GlassCollisionInstances, FVector(StartX, WallY - 6.0f, 100.0f), FVector(EndX, WallY + 6.0f, 305.0f));

	// Cyan-tinted steel observation mullions every 250cm + top/bottom sills
	AddBoxInstance(GlassMullionInstances, FVector(StartX, WallY - HalfT - 2.0f, 96.0f), FVector(EndX, WallY + HalfT + 2.0f, 108.0f));
	AddBoxInstance(GlassMullionInstances, FVector(StartX, WallY - HalfT - 2.0f, 297.0f), FVector(EndX, WallY + HalfT + 2.0f, 309.0f));

	for (float X = StartX; X <= EndX + 1.0f; X += 250.0f)
	{
		const float ClampedX = FMath::Min(X, EndX);
		AddBoxInstance(GlassMullionInstances, FVector(ClampedX - 8.0f, WallY - 10.0f, 100.0f), FVector(ClampedX + 8.0f, WallY + 10.0f, 305.0f));
	}
}

void APSSectorBWorldBuilder::AddObservationGlassWallY(float WallX, float StartY, float EndY, float Thickness)
{
	const float HalfT = Thickness * 0.5f;
	// Solid waist-high base (0..100cm) and upper soffit (305..420cm)
	AddWallSegment(FVector(WallX - HalfT, StartY, 0.0f), FVector(WallX + HalfT, EndY, 100.0f));
	AddWallSegment(FVector(WallX - HalfT, StartY, 305.0f), FVector(WallX + HalfT, EndY, SectorBConsts::CeilingZ));

	// Invisible glass collision pane (blocks Pawns/Physics, ignores Visibility/Camera so LOS works!)
	AddBoxInstance(GlassCollisionInstances, FVector(WallX - 6.0f, StartY, 100.0f), FVector(WallX + 6.0f, EndY, 305.0f));

	// Cyan-tinted steel observation mullions every 240cm + top/bottom sills
	AddBoxInstance(GlassMullionInstances, FVector(WallX - HalfT - 2.0f, StartY, 96.0f), FVector(WallX + HalfT + 2.0f, EndY, 108.0f));
	AddBoxInstance(GlassMullionInstances, FVector(WallX - HalfT - 2.0f, StartY, 297.0f), FVector(WallX + HalfT + 2.0f, EndY, 309.0f));

	for (float Y = StartY; Y <= EndY + 1.0f; Y += 240.0f)
	{
		const float ClampedY = FMath::Min(Y, EndY);
		AddBoxInstance(GlassMullionInstances, FVector(WallX - 10.0f, ClampedY - 8.0f, 100.0f), FVector(WallX + 10.0f, ClampedY + 8.0f, 305.0f));
	}
}

void APSSectorBWorldBuilder::AddLabDesk(const FVector& CenterBottom, float YawDegrees)
{
	// 230cm wide x 110cm deep x 112cm clear underside height (crouched player fits easily underneath)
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

	// Small lab monitor prop on top of the desk
	AddBoxInstance(TrimPillarInstances,
		FVector(CenterBottom.X - 24.0f, CenterBottom.Y - 12.0f, TopMaxZ),
		FVector(CenterBottom.X + 24.0f, CenterBottom.Y + 12.0f, TopMaxZ + 38.0f));
	AddBoxInstance(CyanScreenInstances,
		FVector(CenterBottom.X - 20.0f, CenterBottom.Y - 14.0f, TopMaxZ + 6.0f),
		FVector(CenterBottom.X + 20.0f, CenterBottom.Y + 14.0f, TopMaxZ + 34.0f));
}

void APSSectorBWorldBuilder::AddServerRack(const FVector& CenterBottom, float YawDegrees, bool bAmberLED)
{
	// 180cm wide x 100cm deep x 225cm tall industrial server cabinet
	const bool bRotated = FMath::Abs(FMath::Fmod(YawDegrees, 180.0f)) > 45.0f;
	const float HalfX = bRotated ? 50.0f : 90.0f;
	const float HalfY = bRotated ? 90.0f : 50.0f;

	AddBoxInstance(TrimPillarInstances,
		FVector(CenterBottom.X - HalfX, CenterBottom.Y - HalfY, 0.0f),
		FVector(CenterBottom.X + HalfX, CenterBottom.Y + HalfY, 225.0f));

	// Blinking-style LED status strips on both long faces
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

void APSSectorBWorldBuilder::AddSpecimenCylinder(const FVector& CenterBottom, bool bBreached)
{
	// Heavy metallic base pedestal (Z = 0..55, radius 85cm)
	AddCylinderInstance(PipeCylinderInstances, CenterBottom + FVector(0.0f, 0.0f, 27.5f), 85.0f, 55.0f);
	// Hazard collar ring around base
	AddBoxInstance(HazardAccentInstances,
		CenterBottom + FVector(-88.0f, -88.0f, 44.0f),
		CenterBottom + FVector(88.0f, 88.0f, 54.0f));

	if (!bBreached)
	{
		// Intact tall illuminated glass containment vat (Z = 55..335, radius 68cm)
		AddCylinderInstance(SpecimenGlassInstances, CenterBottom + FVector(0.0f, 0.0f, 195.0f), 68.0f, 280.0f);
		// Upper metallic cap + ceiling cryo-feed conduit (Z = 335..420)
		AddCylinderInstance(PipeCylinderInstances, CenterBottom + FVector(0.0f, 0.0f, 360.0f), 86.0f, 50.0f);
		AddCylinderInstance(PipeCylinderInstances, CenterBottom + FVector(0.0f, 0.0f, 400.0f), 32.0f, 40.0f);
	}
	else
	{
		// Breached & empty specimen cylinder: jagged lower glass rim, tilted cap & debris on floor!
		AddCylinderInstance(SpecimenGlassInstances, CenterBottom + FVector(0.0f, 0.0f, 75.0f), 68.0f, 40.0f);
		// Hanging ceiling cryo-feed pipe
		AddCylinderInstance(PipeCylinderInstances, CenterBottom + FVector(0.0f, 0.0f, 390.0f), 32.0f, 60.0f);
		// Heavy top cap knocked onto the floor and tilted at an angle
		AddCylinderInstance(PipeCylinderInstances, CenterBottom + FVector(-125.0f, 95.0f, 36.0f), 82.0f, 42.0f, FRotator(22.0f, 35.0f, -18.0f));
		// Shattered cyan glass shard debris around base
		AddRotatedBoxInstance(SpecimenGlassInstances, CenterBottom + FVector(-95.0f, -45.0f, 6.0f), FVector(48.0f, 32.0f, 8.0f), FRotator(4.0f, 28.0f, 6.0f));
		AddRotatedBoxInstance(SpecimenGlassInstances, CenterBottom + FVector(85.0f, 70.0f, 6.0f), FVector(56.0f, 28.0f, 8.0f), FRotator(-5.0f, -42.0f, 3.0f));
		AddRotatedBoxInstance(SpecimenGlassInstances, CenterBottom + FVector(-40.0f, 115.0f, 6.0f), FVector(42.0f, 26.0f, 8.0f), FRotator(3.0f, 65.0f, -4.0f));
	}
}

void APSSectorBWorldBuilder::AddCargoCrate(const FVector& CenterBottom, const FVector& Size, float YawDegrees)
{
	const FVector Center = CenterBottom + FVector(0.0f, 0.0f, Size.Z * 0.5f);
	AddRotatedBoxInstance(TrimPillarInstances, Center, Size, FRotator(0.0f, YawDegrees, 0.0f));
	// Yellow hazard band near top of crate
	AddRotatedBoxInstance(HazardAccentInstances,
		CenterBottom + FVector(0.0f, 0.0f, Size.Z - 18.0f),
		FVector(Size.X + 4.0f, Size.Y + 4.0f, 12.0f),
		FRotator(0.0f, YawDegrees, 0.0f));
}

void APSSectorBWorldBuilder::AddOverturnedCart(const FVector& CenterBottom, float YawDegrees)
{
	// Tipped metallic lab supply cart providing waist-high cover
	AddRotatedBoxInstance(TrimPillarInstances,
		CenterBottom + FVector(0.0f, 0.0f, 45.0f),
		FVector(140.0f, 80.0f, 76.0f),
		FRotator(18.0f, YawDegrees, 72.0f));
	AddRotatedBoxInstance(HazardRedInstances,
		CenterBottom + FVector(28.0f, -15.0f, 14.0f),
		FVector(42.0f, 32.0f, 24.0f),
		FRotator(0.0f, YawDegrees + 32.0f, 0.0f));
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
	// Cylinder local Z aligned along World X -> Pitch = 90 deg
	AddCylinderInstance(PipeCylinderInstances, FVector((StartX + EndX) * 0.5f, Y, Z), Radius, Len, FRotator(90.0f, 0.0f, 0.0f));
}

void APSSectorBWorldBuilder::AddOverheadPipeY(float X, float Z, float StartY, float EndY, float Radius)
{
	const float Len = EndY - StartY;
	if (Len <= 1.0f)
	{
		return;
	}
	// Cylinder local Z aligned along World Y -> Roll = 90 deg
	AddCylinderInstance(PipeCylinderInstances, FVector(X, (StartY + EndY) * 0.5f, Z), Radius, Len, FRotator(0.0f, 0.0f, 90.0f));
}

void APSSectorBWorldBuilder::BuildArchitecture()
{
	using namespace SectorBConsts;

	// =========================================================================
	// 1. MASTER FLOOR & SEPARATE ENCLOSED CEILING (80m x 65m = 8000 x 6500 cm)
	//    CeilingMesh is separate & tagged "CeilingMesh" for top-down map captures.
	// =========================================================================
	AddBoxInstance(FloorInstances, FVector(-50.0f, -50.0f, -FloorThickness), FVector(8100.0f, 6550.0f, 0.0f));
	AddBoxInstance(CeilingMesh, FVector(-50.0f, -50.0f, CeilingZ), FVector(8100.0f, 6550.0f, CeilingZ + CeilingThickness));

	// =========================================================================
	// 2. ZONE 1: INTAKE AIRLOCK & SECURITY VESTIBULE (West, X=[0..1500], Y=[1800..4400])
	// =========================================================================
	AddWallSegment(FVector(0.0f, 1800.0f, 0.0f), FVector(OuterWallThickness, 4400.0f, CeilingZ));                       // West back wall
	AddWallSegment(FVector(0.0f, 1800.0f - OuterWallThickness, 0.0f), FVector(1500.0f, 1800.0f, CeilingZ));            // North airlock wall
	AddWallSegment(FVector(0.0f, 4400.0f, 0.0f), FVector(1500.0f, 4400.0f + OuterWallThickness, CeilingZ));            // South airlock wall

	// Zone 1 -> Zone 2 East boundary wall at X=1500 (also forms Zone 2's West perimeter Y=[400..6100]):
	// - Y=[400..1880]: Solid West wall of Zone 2 North
	// - Y=[1880..2920]: CLEAR GLASS VIEWPORT WALL looking straight into Zone 2 Specimen Hub!
	// - Y=[2920..3280]: Intake Shutter Doorway centered at Y=3100 (width 200cm, height 260cm)
	// - Y=[3280..4320]: Secondary Glass Viewport Wall on South side of shutter
	// - Y=[4320..6100]: Solid West wall of Zone 2 South
	AddWallSegment(FVector(1500.0f - 15.0f, 400.0f, 0.0f), FVector(1500.0f + 15.0f, 1880.0f, CeilingZ));
	AddObservationGlassWallY(1500.0f, 1880.0f, 2920.0f);
	AddWallWithDoorwayY(1500.0f, 2920.0f, 3280.0f, 3100.0f, 200.0f, 260.0f, InnerWallThickness);
	AddObservationGlassWallY(1500.0f, 3280.0f, 4320.0f);
	AddWallSegment(FVector(1500.0f - 15.0f, 4320.0f, 0.0f), FVector(1500.0f + 15.0f, 6100.0f, CeilingZ));

	// =========================================================================
	// 3. ZONE 2: CRYO-SPECIMEN OBSERVATION HUB (Center, X=[1500..4600], Y=[400..6100])
	// =========================================================================
	// Outer North & South perimeter walls of Zone 2
	AddWallSegment(FVector(1500.0f, 400.0f - OuterWallThickness, 0.0f), FVector(4600.0f, 400.0f, CeilingZ));
	AddWallSegment(FVector(1500.0f, 6100.0f, 0.0f), FVector(5200.0f, 6100.0f + OuterWallThickness, CeilingZ));

	// Central Cryo-Specimen Observation Room (X=[2300..3800], Y=[2100..4100])
	// North & South walls are full glass observation windows for cross-corridor sightlines!
	AddObservationGlassWallX(2100.0f, 2300.0f, 3800.0f);
	AddObservationGlassWallX(4100.0f, 2300.0f, 3800.0f);
	// West wall (X=2300): Glass windows flanking an open 280cm central archway at Y=3100
	// (Gives direct sightline from Zone 1 glass viewport straight to Specimen Cylinders & Flare Box #1!)
	AddObservationGlassWallY(2300.0f, 2100.0f, 2920.0f);
	AddWallWithDoorwayY(2300.0f, 2920.0f, 3280.0f, 3100.0f, 280.0f, 280.0f, InnerWallThickness);
	AddObservationGlassWallY(2300.0f, 3280.0f, 4100.0f);
	// East wall (X=3800): Glass windows flanking an open 280cm central archway at Y=3100
	AddObservationGlassWallY(3800.0f, 2100.0f, 2920.0f);
	AddWallWithDoorwayY(3800.0f, 2920.0f, 3280.0f, 3100.0f, 280.0f, 280.0f, InnerWallThickness);
	AddObservationGlassWallY(3800.0f, 3280.0f, 4100.0f);

	// Exposed Central Specimen Pillar at (3050, 3100) holding Emergency Flare Box #1
	AddBoxInstance(TrimPillarInstances, FVector(2960.0f, 3010.0f, 0.0f), FVector(3140.0f, 3190.0f, CeilingZ));
	AddBoxInstance(HazardAccentInstances, FVector(2956.0f, 3006.0f, 185.0f), FVector(3144.0f, 3194.0f, 205.0f));

	// Two Main Loop Choke-Point Bulkhead Partitions for APSSlamDoor #1 (North) and #2 (South)
	AddWallWithDoorwayY(3050.0f, 400.0f, 2100.0f, 1250.0f, 210.0f, 265.0f, InnerWallThickness);
	AddWallWithDoorwayY(3050.0f, 4100.0f, 6100.0f, 5100.0f, 210.0f, 265.0f, InnerWallThickness);

	// =========================================================================
	// 4. ZONE 2 <-> ZONE 3 DIVIDING WALL (X = 4600, Y = [400..6100])
	//    - North crossing (Y=1250): Secondary MouseDragDoor #1
	//    - Center crossing (Y=3100): Always-open 280cm bulkhead archway (guarantees reachability!)
	//    - South crossing (Y=5100): Secondary MouseDragDoor #2
	// =========================================================================
	AddWallWithDoorwayY(4600.0f, 400.0f, 2100.0f, 1250.0f, 200.0f, 260.0f, InnerWallThickness);
	AddWallWithDoorwayY(4600.0f, 2100.0f, 4100.0f, 3100.0f, 280.0f, 290.0f, InnerWallThickness);
	AddWallWithDoorwayY(4600.0f, 4100.0f, 6100.0f, 5100.0f, 200.0f, 260.0f, InnerWallThickness);

	// =========================================================================
	// 5. ZONE 3: GENETICS, SERVER WING & MAINTENANCE LOOP (East/NE, X=[4600..7800], Y=[400..4400])
	// =========================================================================
	// Outer North wall of Zone 3 (Y=400)
	AddWallSegment(FVector(4600.0f, 400.0f - OuterWallThickness, 0.0f), FVector(7800.0f + OuterWallThickness, 400.0f, CeilingZ));
	// Outer East perimeter wall (X=7800) with recessed Extraction Bulkhead Alcove at Y=[5080..5420]
	AddWallSegment(FVector(7800.0f, 400.0f, 0.0f), FVector(7800.0f + OuterWallThickness, 5080.0f, CeilingZ));
	AddWallSegment(FVector(7800.0f, 5420.0f, 0.0f), FVector(7800.0f + OuterWallThickness, 6100.0f + OuterWallThickness, CeilingZ));

	// Recessed Extraction Exit Alcove behind APSExtractionBulkhead (X=[7800..8040], Y=[5080..5420])
	AddWallSegment(FVector(8020.0f, 5050.0f, 0.0f), FVector(8060.0f, 5450.0f, CeilingZ));
	AddWallSegment(FVector(7800.0f, 5050.0f, 0.0f), FVector(8060.0f, 5080.0f, CeilingZ));
	AddWallSegment(FVector(7800.0f, 5420.0f, 0.0f), FVector(8060.0f, 5450.0f, CeilingZ));

	// Genetics Lab Core (X=[5300..6900], Y=[2000..3300])
	// - North wall (Y=2000): Secondary MouseDragDoor #3 at X=6100
	AddWallWithDoorwayX(2000.0f, 5300.0f, 6900.0f, 6100.0f, 200.0f, 260.0f, InnerWallThickness);
	// - West wall (X=5300): Always-open 240cm archway at Y=2650
	AddWallWithDoorwayY(5300.0f, 2000.0f, 3300.0f, 2650.0f, 240.0f, 280.0f, InnerWallThickness);
	// - East wall (X=6900): Secondary MouseDragDoor #4 at Y=2650
	AddWallWithDoorwayY(6900.0f, 2000.0f, 3300.0f, 2650.0f, 200.0f, 260.0f, InnerWallThickness);
	// - South wall (Y=3300): Solid wall separating Genetics Core from Maintenance Crawlspace
	AddWallSegment(FVector(5300.0f, 3300.0f - 15.0f, 0.0f), FVector(6900.0f, 3300.0f + 15.0f, CeilingZ));

	// Tight Low-Ceiling Maintenance Crawlspace (X=[5400..6800], Y=[3315..3540], clear height Z=[0..125])
	AddBoxInstance(TrimPillarInstances, FVector(5400.0f, 3315.0f, CrawlspaceCeilingZ), FVector(6800.0f, 3570.0f, CeilingZ));
	AddWallSegment(FVector(5400.0f, 3540.0f, 0.0f), FVector(6800.0f, 3570.0f, CeilingZ));
	// Yellow/red hazard framing around both low crawlspace entrances (West X=5400 and East X=6800)
	AddBoxInstance(HazardAccentInstances, FVector(5392.0f, 3315.0f, CrawlspaceCeilingZ + 2.0f), FVector(5408.0f, 3540.0f, CrawlspaceCeilingZ + 22.0f));
	AddBoxInstance(HazardAccentInstances, FVector(6792.0f, 3315.0f, CrawlspaceCeilingZ + 2.0f), FVector(6808.0f, 3540.0f, CrawlspaceCeilingZ + 22.0f));
	AddBoxInstance(HazardRedInstances, FVector(5394.0f, 3315.0f, CrawlspaceCeilingZ + 24.0f), FVector(5406.0f, 3540.0f, CrawlspaceCeilingZ + 34.0f));
	AddBoxInstance(HazardRedInstances, FVector(6794.0f, 3315.0f, CrawlspaceCeilingZ + 24.0f), FVector(6806.0f, 3540.0f, CrawlspaceCeilingZ + 34.0f));

	// Central Genetics Console Pillar inside Core (for Breaker #3)
	AddBoxInstance(TrimPillarInstances, FVector(6020.0f, 2570.0f, 0.0f), FVector(6180.0f, 2730.0f, 230.0f));
	AddBoxInstance(HazardAccentInstances, FVector(6016.0f, 2566.0f, 210.0f), FVector(6184.0f, 2734.0f, 224.0f));

	// =========================================================================
	// 6. ZONE 4: EXTRACTION BULKHEAD BAY (South-East, X=[5200..7800], Y=[4400..6100])
	//    Connected via BOTH Zone 3 South Maintenance archway (Y=4400) and SE Transition Hall (X=5200)
	// =========================================================================
	// North wall of Zone 4 at Y=4400 (open 320cm archway at X=6500)
	AddWallWithDoorwayX(4400.0f, 5200.0f, 7800.0f, 6500.0f, 320.0f, 290.0f, InnerWallThickness);
	// West wall of Zone 4 at X=5200 (open 320cm archway at Y=5250)
	AddWallWithDoorwayY(5200.0f, 4400.0f, 6100.0f, 5250.0f, 320.0f, 290.0f, InnerWallThickness);
	// South perimeter wall of Zone 4 (Y=6100)
	AddWallSegment(FVector(5200.0f, 6100.0f, 0.0f), FVector(7800.0f + OuterWallThickness, 6100.0f + OuterWallThickness, CeilingZ));
}

void APSSectorBWorldBuilder::BuildPropsAndDetails()
{
	using namespace SectorBConsts;

	// =========================================================================
	// ZONE 1 PROPS: Security Desk, Monitor Bank, Ductwork, Floor Hazard Guides
	// =========================================================================
	AddLabDesk(FVector(850.0f, 2180.0f, 0.0f), 0.0f);
	// Wall-mounted security monitor bank on North wall of Zone 1 (Y=1818)
	for (int32 i = 0; i < 4; ++i)
	{
		const float MonX = 480.0f + i * 190.0f;
		AddBoxInstance(TrimPillarInstances, FVector(MonX - 65.0f, 1806.0f, 155.0f), FVector(MonX + 65.0f, 1824.0f, 245.0f));
		UInstancedStaticMeshComponent* ScreenComp = (i == 2) ? AmberScreenInstances.Get() : CyanScreenInstances.Get();
		AddBoxInstance(ScreenComp, FVector(MonX - 56.0f, 1822.0f, 164.0f), FVector(MonX + 56.0f, 1828.0f, 236.0f));
	}
	// South wall equipment locker in Zone 1
	AddBoxInstance(TrimPillarInstances, FVector(520.0f, 4280.0f, 0.0f), FVector(920.0f, 4390.0f, 230.0f));
	AddFloorHazardStripeX(3100.0f, 300.0f, 1460.0f, 28.0f);
	AddOverheadPipeX(2350.0f, 375.0f, 40.0f, 1480.0f, 16.0f);
	AddOverheadPipeX(3850.0f, 375.0f, 40.0f, 1480.0f, 16.0f);
	AddOverheadPipeY(1150.0f, 392.0f, 1820.0f, 4380.0f, 14.0f);

	// =========================================================================
	// ZONE 2 PROPS: 4 Cryo-Specimen Cylinders, 4 Under-Desk Hiding Desks,
	//               Server Racks, Overturned Carts, Ceiling Ribs, Hazard Stripes
	// =========================================================================
	// 4 Tall Illuminated Specimen Containment Cylinders inside Observation Room (SW is breached!)
	AddSpecimenCylinder(FVector(2650.0f, 2480.0f, 0.0f), false); // NW intact
	AddSpecimenCylinder(FVector(3450.0f, 2480.0f, 0.0f), false); // NE intact
	AddSpecimenCylinder(FVector(2650.0f, 3720.0f, 0.0f), true);  // SW BREACHED & EMPTY
	AddSpecimenCylinder(FVector(3450.0f, 3720.0f, 0.0f), false); // SE intact

	// 4 Under-Desk Hiding Desks in Zone 2 (matched 1:1 with APSHidingSpot actors)
	AddLabDesk(FVector(2150.0f, 580.0f, 0.0f), 0.0f);   // North-West Corridor
	AddLabDesk(FVector(3950.0f, 580.0f, 0.0f), 0.0f);   // North-East Corridor
	AddLabDesk(FVector(2150.0f, 5920.0f, 0.0f), 0.0f);  // South-West Corridor
	AddLabDesk(FVector(3050.0f, 2260.0f, 0.0f), 0.0f);  // Inside Specimen Observation Hub

	// Server Racks & Lab Equipment along Zone 2 outer walls
	AddServerRack(FVector(2650.0f, 500.0f, 0.0f), 0.0f, false);
	AddServerRack(FVector(3500.0f, 500.0f, 0.0f), 0.0f, true);
	AddServerRack(FVector(3600.0f, 5980.0f, 0.0f), 0.0f, false);

	// Overturned Supply Carts for atmospheric stealth cover in Zone 2 corridors
	AddOverturnedCart(FVector(2480.0f, 1650.0f, 0.0f), 25.0f);
	AddOverturnedCart(FVector(3620.0f, 4550.0f, 0.0f), -38.0f);

	// Structural Ceiling Ribs across Zone 2
	for (float RibX = 1800.0f; RibX <= 4400.0f; RibX += 650.0f)
	{
		AddBoxInstance(TrimPillarInstances, FVector(RibX - 20.0f, 400.0f, CeilingZ - 32.0f), FVector(RibX + 20.0f, 6100.0f, CeilingZ));
	}
	// Overhead Pipework & Floor Hazard Sightline Guides in Zone 2
	AddOverheadPipeX(1250.0f, 365.0f, 1520.0f, 4580.0f, 16.0f);
	AddOverheadPipeX(5100.0f, 365.0f, 1520.0f, 4580.0f, 16.0f);
	AddFloorHazardStripeY(1900.0f, 1250.0f, 5100.0f, 22.0f);
	AddFloorHazardStripeY(4180.0f, 1250.0f, 5100.0f, 22.0f);
	AddFloorHazardStripeX(1250.0f, 1900.0f, 4550.0f, 22.0f);
	AddFloorHazardStripeX(5100.0f, 1900.0f, 4550.0f, 22.0f);

	// =========================================================================
	// ZONE 3 PROPS: Parallel Server Rack Aisles, Lab Tables, Glass Catwalk, Pipes
	// =========================================================================
	// Parallel Server Rack Aisles (Row A at Y=1050, Row B at Y=1550)
	AddServerRack(FVector(5200.0f, 1050.0f, 0.0f), 0.0f, false);
	AddServerRack(FVector(5410.0f, 1050.0f, 0.0f), 0.0f, true);
	AddServerRack(FVector(5900.0f, 1050.0f, 0.0f), 0.0f, false);
	AddServerRack(FVector(6110.0f, 1050.0f, 0.0f), 0.0f, false);

	AddServerRack(FVector(5200.0f, 1550.0f, 0.0f), 0.0f, true);
	AddServerRack(FVector(5410.0f, 1550.0f, 0.0f), 0.0f, false);
	AddServerRack(FVector(5900.0f, 1550.0f, 0.0f), 0.0f, true);
	AddServerRack(FVector(6110.0f, 1550.0f, 0.0f), 0.0f, false);

	// Genetics Core Lab Benches (North-East & South-West corners inside Core)
	AddLabDesk(FVector(5620.0f, 2220.0f, 0.0f), 0.0f);
	AddLabDesk(FVector(6520.0f, 3060.0f, 0.0f), 0.0f);

	// East Glass Catwalk Railing & Mullions near Flare Box #2
	AddBoxInstance(GlassMullionInstances, FVector(7745.0f, 1800.0f, 0.0f), FVector(7792.0f, 3200.0f, 115.0f));
	for (float CatY = 1800.0f; CatY <= 3200.0f; CatY += 280.0f)
	{
		AddBoxInstance(GlassMullionInstances, FVector(7742.0f, CatY - 8.0f, 115.0f), FVector(7792.0f, CatY + 8.0f, 290.0f));
	}
	// Overhead Pipework in Zone 3
	AddOverheadPipeX(750.0f, 370.0f, 4620.0f, 7780.0f, 16.0f);
	AddOverheadPipeX(3950.0f, 370.0f, 4620.0f, 7780.0f, 18.0f);
	AddOverheadPipeY(7350.0f, 388.0f, 420.0f, 4380.0f, 16.0f);

	// =========================================================================
	// ZONE 4 PROPS: Reinforced Bulkhead Ribs & Industrial Cargo Crates (Last-Stand Cover)
	// =========================================================================
	for (float RibX = 5600.0f; RibX <= 7400.0f; RibX += 450.0f)
	{
		// Ceiling bulkhead ribs + wall buttresses
		AddBoxInstance(TrimPillarInstances, FVector(RibX - 24.0f, 4415.0f, CeilingZ - 42.0f), FVector(RibX + 24.0f, 6100.0f, CeilingZ));
		AddBoxInstance(TrimPillarInstances, FVector(RibX - 24.0f, 4415.0f, 0.0f), FVector(RibX + 24.0f, 4475.0f, CeilingZ));
		AddBoxInstance(TrimPillarInstances, FVector(RibX - 24.0f, 6040.0f, 0.0f), FVector(RibX + 24.0f, 6100.0f, CeilingZ));
	}

	// Industrial Cargo Crate Cover Clusters (leaving wide 300+cm kiting lanes around all sides!)
	AddCargoCrate(FVector(5920.0f, 4860.0f, 0.0f), FVector(165.0f, 130.0f, 135.0f), 8.0f);
	AddCargoCrate(FVector(6090.0f, 4940.0f, 0.0f), FVector(120.0f, 110.0f, 95.0f), -14.0f);
	AddCargoCrate(FVector(5940.0f, 5660.0f, 0.0f), FVector(175.0f, 130.0f, 145.0f), -10.0f);
	AddCargoCrate(FVector(6860.0f, 5240.0f, 0.0f), FVector(150.0f, 180.0f, 130.0f), 4.0f);
	AddCargoCrate(FVector(6860.0f, 5240.0f, 130.0f), FVector(95.0f, 105.0f, 85.0f), 18.0f);

	// Extraction Bay Floor Hazard Guides leading to Bulkhead
	AddFloorHazardStripeX(5250.0f, 5240.0f, 7640.0f, 32.0f);
	AddFloorHazardStripeY(6500.0f, 4440.0f, 5250.0f, 26.0f);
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
	SpawnSectorActor<APlayerStart>(FVector(420.0f, 3100.0f, 100.0f), FRotator(0.0f, 0.0f, 0.0f), TEXT("PS_PlayerStart_Zone1"));

	// 2. Primary Intake Airlock Rusty Shutter (Zone 1 -> Zone 2, NOT secondary so never jammed)
	if (APSMouseDragDoor* IntakeShutter = SpawnSectorActor<APSMouseDragDoor>(FVector(1500.0f, 3100.0f, 0.0f), FRotator(0.0f, 0.0f, 0.0f), TEXT("PS_AirlockShutter_Zone1")))
	{
		IntakeShutter->bIsSecondaryDoor = false;
	}

	// 3. Four Secondary Mouse-Drag Doors (GameMode randomly jams 2 of these 4 each run!)
	struct FSecondaryDoorSpec { FVector Loc; float Yaw; const TCHAR* Name; };
	const FSecondaryDoorSpec SecondaryDoors[] = {
		{ FVector(4600.0f, 1250.0f, 0.0f),  0.0f, TEXT("PS_SecondaryDoor_1_Z2Z3_North") },
		{ FVector(4600.0f, 5100.0f, 0.0f),  0.0f, TEXT("PS_SecondaryDoor_2_Z2Z3_South") },
		{ FVector(6100.0f, 2000.0f, 0.0f), 90.0f, TEXT("PS_SecondaryDoor_3_GeneticsNorth") },
		{ FVector(6900.0f, 2650.0f, 0.0f),  0.0f, TEXT("PS_SecondaryDoor_4_GeneticsEast") }
	};
	for (const FSecondaryDoorSpec& Spec : SecondaryDoors)
	{
		if (APSMouseDragDoor* Door = SpawnSectorActor<APSMouseDragDoor>(Spec.Loc, FRotator(0.0f, Spec.Yaw, 0.0f), Spec.Name))
		{
			Door->bIsSecondaryDoor = true;
		}
	}

	// 4. Two Heavy Slam Bulkhead Doors (Zone 2 North & South main loop choke points)
	SpawnSectorActor<APSSlamDoor>(FVector(3050.0f, 1250.0f, 0.0f), FRotator(0.0f, 0.0f, 0.0f), TEXT("PS_SlamDoor_1_HubNorth"));
	SpawnSectorActor<APSSlamDoor>(FVector(3050.0f, 5100.0f, 0.0f), FRotator(0.0f, 0.0f, 0.0f), TEXT("PS_SlamDoor_2_HubSouth"));

	// 5. Two Emergency Flare Boxes (Zone 2 central pillar visible from Zone 1 glass + Zone 3 East catwalk)
	SpawnSectorActor<APSFlareBox>(FVector(2952.0f, 3100.0f, 130.0f), FRotator(0.0f, 180.0f, 0.0f), TEXT("PS_FlareBox_1_CentralPillar"));
	SpawnSectorActor<APSFlareBox>(FVector(7730.0f, 2500.0f, 130.0f), FRotator(0.0f, 180.0f, 0.0f), TEXT("PS_FlareBox_2_EastCatwalk"));

	// 6. Hiding Spots (4 under-desk spots in Zone 2 + 2 inside Zone 3 low crawlspace)
	SpawnSectorActor<APSHidingSpot>(FVector(2150.0f, 580.0f, 55.0f), FRotator::ZeroRotator, TEXT("PS_HidingSpot_Desk_HubNW"));
	SpawnSectorActor<APSHidingSpot>(FVector(3950.0f, 580.0f, 55.0f), FRotator::ZeroRotator, TEXT("PS_HidingSpot_Desk_HubNE"));
	SpawnSectorActor<APSHidingSpot>(FVector(2150.0f, 5920.0f, 55.0f), FRotator::ZeroRotator, TEXT("PS_HidingSpot_Desk_HubSW"));
	SpawnSectorActor<APSHidingSpot>(FVector(3050.0f, 2260.0f, 55.0f), FRotator::ZeroRotator, TEXT("PS_HidingSpot_Desk_Observation"));
	SpawnSectorActor<APSHidingSpot>(FVector(5750.0f, 3428.0f, 55.0f), FRotator::ZeroRotator, TEXT("PS_HidingSpot_Crawlspace_West"));
	SpawnSectorActor<APSHidingSpot>(FVector(6450.0f, 3428.0f, 55.0f), FRotator::ZeroRotator, TEXT("PS_HidingSpot_Crawlspace_East"));

	// NavMesh Exclusion over Zone 3 Maintenance Crawlspace (UNavArea_Null keeps Velociraptor out!)
	if (APSCrawlspaceNavBlocker* NavBlocker = SpawnSectorActor<APSCrawlspaceNavBlocker>(FVector(6100.0f, 3428.0f, 65.0f), FRotator::ZeroRotator, TEXT("PS_CrawlspaceNavExclusion")))
	{
		NavBlocker->ConfigureExtent(FVector(730.0f, 118.0f, 70.0f));
	}

	// 7. Three Candidate Breaker Terminals in Zone 3 (GameMode activates 2 of 3 per run!)
	SpawnSectorActor<APSBreakerTerminal>(FVector(4950.0f, 470.0f, 0.0f), FRotator(0.0f, 90.0f, 0.0f), TEXT("PS_Breaker_1_ServerWingNW"));
	SpawnSectorActor<APSBreakerTerminal>(FVector(7720.0f, 1050.0f, 0.0f), FRotator(0.0f, 180.0f, 0.0f), TEXT("PS_Breaker_2_MaintenanceNE"));
	SpawnSectorActor<APSBreakerTerminal>(FVector(5990.0f, 2650.0f, 0.0f), FRotator(0.0f, 180.0f, 0.0f), TEXT("PS_Breaker_3_GeneticsCore"));

	// 8. Zone 4 Extraction Bulkhead (East exit wall, Yaw=0 -> console faces West into bay, trigger inside East alcove)
	SpawnSectorActor<APSExtractionBulkhead>(FVector(7760.0f, 5250.0f, 0.0f), FRotator(0.0f, 0.0f, 0.0f), TEXT("PS_ExtractionBulkhead_Zone4"));

	// 9. Fourteen Continuous Multi-Loop Patrol Waypoints across Zones 2, 3, and 4 (NONE in Zone 1!)
	struct FWaypointSpec { int32 Index; FVector Loc; const TCHAR* Zone; const TCHAR* Suffix; };
	const FWaypointSpec Waypoints[] = {
		{  0, FVector(6200.0f, 1250.0f, 50.0f), TEXT("Zone3"), TEXT("ServerWingNorth") },
		{  1, FVector(7350.0f, 1250.0f, 50.0f), TEXT("Zone3"), TEXT("MaintenanceNE") },
		{  2, FVector(7350.0f, 2650.0f, 50.0f), TEXT("Zone3"), TEXT("EastCatwalk") },
		{  3, FVector(7350.0f, 3950.0f, 50.0f), TEXT("Zone3"), TEXT("MaintenanceSE") },
		{  4, FVector(6500.0f, 4900.0f, 50.0f), TEXT("Zone4"), TEXT("ExtractionNorth") },
		{  5, FVector(6450.0f, 5650.0f, 50.0f), TEXT("Zone4"), TEXT("ExtractionSouth") },
		{  6, FVector(5000.0f, 5250.0f, 50.0f), TEXT("Zone4"), TEXT("TransitionHall") },
		{  7, FVector(4150.0f, 5100.0f, 50.0f), TEXT("Zone2"), TEXT("HubSE") },
		{  8, FVector(1900.0f, 5100.0f, 50.0f), TEXT("Zone2"), TEXT("HubSW") },
		{  9, FVector(1900.0f, 3100.0f, 50.0f), TEXT("Zone2"), TEXT("HubWestPromenade") },
		{ 10, FVector(1900.0f, 1250.0f, 50.0f), TEXT("Zone2"), TEXT("HubNW") },
		{ 11, FVector(4150.0f, 1250.0f, 50.0f), TEXT("Zone2"), TEXT("HubNE") },
		{ 12, FVector(4950.0f, 2650.0f, 50.0f), TEXT("Zone3"), TEXT("GeneticsWestArch") },
		{ 13, FVector(6100.0f, 2950.0f, 50.0f), TEXT("Zone3"), TEXT("GeneticsCore") }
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

	// 10. Velociraptor Predator (spawned in Zone 3 Server Wing South aisle so Zone 1 start is always safe)
	SpawnSectorActor<APSRaptorCharacter>(FVector(6200.0f, 1800.0f, 100.0f), FRotator(0.0f, 180.0f, 0.0f), TEXT("PS_Velociraptor_Zone3"));

	// 11. Sector B Horror Audio Director (2D hum bed, Uneasy Silence ducking, pipe drip emitters)
	SpawnSectorActor<APSAudioDirector>(FVector(4000.0f, 3250.0f, 360.0f), FRotator::ZeroRotator, TEXT("PS_AudioDirector"));
}

void APSSectorBWorldBuilder::BuildAtmosphereAndLighting()
{
	// 1. Dark Atmospheric Exponential Height Fog
	if (AExponentialHeightFog* Fog = SpawnSectorActor<AExponentialHeightFog>(FVector(4000.0f, 3250.0f, 150.0f), FRotator::ZeroRotator, TEXT("PS_SectorB_DarkFog")))
	{
		if (UExponentialHeightFogComponent* FogComp = Fog->GetComponent())
		{
			FogComp->SetFogDensity(0.036f);
			FogComp->SetFogHeightFalloff(0.14f);
			FogComp->SetFogInscatteringColor(FLinearColor(0.012f, 0.022f, 0.030f, 1.0f));
			FogComp->SetFogMaxOpacity(0.84f);
			FogComp->SetStartDistance(280.0f);
		}
	}

	auto SpawnLabLight = [this](const FVector& Loc, const FLinearColor& Color, float Intensity, float Radius, bool bEmergencyFlicker, const FString& Name, bool bCastShadows = true)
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
				PLC->SetCastShadows(bCastShadows);
			}
			if (bEmergencyFlicker)
			{
				EmergencyRedLights.Add(Light);
			}
		}
	};

	const FLinearColor ColdLabWhite(0.68f, 0.84f, 1.0f, 1.0f);
	const FLinearColor EmergencyRed(1.0f, 0.07f, 0.04f, 1.0f);
	const FLinearColor DimAmber(1.0f, 0.55f, 0.14f, 1.0f);
	const FLinearColor CryoCyan(0.16f, 0.92f, 0.82f, 1.0f);

	// Zone 1: Intake Airlock & Security Vestibule
	SpawnLabLight(FVector(550.0f, 3100.0f, 355.0f), ColdLabWhite, 1750.0f, 900.0f, false, TEXT("PS_Light_Z1_AirlockCenter"));
	SpawnLabLight(FVector(850.0f, 2220.0f, 250.0f), CryoCyan, 650.0f, 520.0f, false, TEXT("PS_Light_Z1_SecurityMonitors"), false);
	SpawnLabLight(FVector(1410.0f, 3100.0f, 315.0f), EmergencyRed, 950.0f, 600.0f, true, TEXT("PS_Light_Z1_ShutterWarningBeacon"));

	// Zone 2: Cryo-Specimen Observation Hub (layered cold pools + cyan cryo-cylinder glow + red slam choke beacons)
	SpawnLabLight(FVector(3050.0f, 3100.0f, 365.0f), ColdLabWhite, 2200.0f, 1100.0f, false, TEXT("PS_Light_Z2_ObservationCenter"));
	SpawnLabLight(FVector(1900.0f, 3100.0f, 355.0f), ColdLabWhite, 1300.0f, 850.0f, false, TEXT("PS_Light_Z2_WestPromenade"));
	SpawnLabLight(FVector(1900.0f, 1250.0f, 355.0f), ColdLabWhite, 1150.0f, 800.0f, false, TEXT("PS_Light_Z2_NorthWest"));
	SpawnLabLight(FVector(1900.0f, 5100.0f, 355.0f), ColdLabWhite, 1150.0f, 800.0f, false, TEXT("PS_Light_Z2_SouthWest"));
	SpawnLabLight(FVector(4150.0f, 3100.0f, 355.0f), ColdLabWhite, 1350.0f, 850.0f, false, TEXT("PS_Light_Z2_EastPromenade"));
	// Cryo-Specimen Cylinder illumination (3 intact cyan-green + 1 breached flickering amber/red fault!)
	SpawnLabLight(FVector(2650.0f, 2480.0f, 220.0f), CryoCyan, 1350.0f, 550.0f, false, TEXT("PS_Light_Z2_CryoVat_NW"), false);
	SpawnLabLight(FVector(3450.0f, 2480.0f, 220.0f), CryoCyan, 1350.0f, 550.0f, false, TEXT("PS_Light_Z2_CryoVat_NE"), false);
	SpawnLabLight(FVector(2650.0f, 3720.0f, 160.0f), DimAmber, 700.0f, 420.0f, true, TEXT("PS_Light_Z2_CryoVat_SW_Breached"), false);
	SpawnLabLight(FVector(3450.0f, 3720.0f, 220.0f), CryoCyan, 1350.0f, 550.0f, false, TEXT("PS_Light_Z2_CryoVat_SE"), false);
	// Flickering red emergency lights at the 2 Slam Door choke points
	SpawnLabLight(FVector(3050.0f, 1250.0f, 325.0f), EmergencyRed, 1050.0f, 750.0f, true, TEXT("PS_Light_Z2_RedSlamNorth"));
	SpawnLabLight(FVector(3050.0f, 5100.0f, 325.0f), EmergencyRed, 1050.0f, 750.0f, true, TEXT("PS_Light_Z2_RedSlamSouth"));

	// Zone 3: Genetics, Server Wing & Maintenance Loop
	SpawnLabLight(FVector(5550.0f, 1300.0f, 355.0f), ColdLabWhite, 1400.0f, 950.0f, false, TEXT("PS_Light_Z3_ServerWingCenter"));
	SpawnLabLight(FVector(5550.0f, 1300.0f, 190.0f), CryoCyan, 650.0f, 600.0f, false, TEXT("PS_Light_Z3_ServerLEDWash"), false);
	SpawnLabLight(FVector(7350.0f, 1050.0f, 350.0f), EmergencyRed, 1050.0f, 800.0f, true, TEXT("PS_Light_Z3_RedMaintenanceNE"));
	SpawnLabLight(FVector(6100.0f, 2650.0f, 355.0f), ColdLabWhite, 1650.0f, 950.0f, false, TEXT("PS_Light_Z3_GeneticsCore"));
	SpawnLabLight(FVector(7350.0f, 2550.0f, 350.0f), ColdLabWhite, 1250.0f, 850.0f, false, TEXT("PS_Light_Z3_EastCatwalk"));
	SpawnLabLight(FVector(6100.0f, 3950.0f, 345.0f), EmergencyRed, 950.0f, 780.0f, true, TEXT("PS_Light_Z3_RedMaintenanceSouth"));

	// Zone 4: Extraction Bulkhead Bay (dramatic red beacons + cold overhead bay pool)
	SpawnLabLight(FVector(6450.0f, 5250.0f, 365.0f), ColdLabWhite, 1550.0f, 1050.0f, false, TEXT("PS_Light_Z4_ExtractionBayCenter"));
	SpawnLabLight(FVector(7450.0f, 4850.0f, 320.0f), EmergencyRed, 1250.0f, 850.0f, true, TEXT("PS_Light_Z4_RedBeaconNorth"));
	SpawnLabLight(FVector(7450.0f, 5650.0f, 320.0f), EmergencyRed, 1250.0f, 850.0f, true, TEXT("PS_Light_Z4_RedBeaconSouth"));
}
