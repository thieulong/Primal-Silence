#include "Gym/PSDinoGymBuilder.h"

#include "AI/PSRaptorCharacter.h"
#include "AI/PSTRexCharacter.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Core/PSMaterialHelper.h"
#include "Engine/PointLight.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerStart.h"
#include "Interactables/PSSlidingGlassDoor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NavMesh/NavMeshBoundsVolume.h"
#include "NavigationSystem.h"
#include "UObject/ConstructorHelpers.h"

namespace DinoGymConsts
{
	constexpr float ArenaHalfExtent = 2500.0f; // 50m x 50m showcase arena ([-2500..+2500]) ready for Map 2 giant dino!
	constexpr float ArenaCeilingZ = 1600.0f;   // Tall 16m studio bay
	constexpr float WallThickness = 50.0f;
	constexpr float FloorThickness = 50.0f;
}

APSDinoGymBuilder::APSDinoGymBuilder()
{
	PrimaryActorTick.bCanEverTick = false;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SceneRoot->SetMobility(EComponentMobility::Static);
	SetRootComponent(SceneRoot);

	auto SetupISM = [this](const TCHAR* Name, bool bHasCollision = true, bool bAffectsNav = true) -> UInstancedStaticMeshComponent*
	{
		UInstancedStaticMeshComponent* Comp = CreateDefaultSubobject<UInstancedStaticMeshComponent>(Name);
		Comp->SetupAttachment(SceneRoot);
		Comp->SetMobility(EComponentMobility::Static);
		if (bHasCollision)
		{
			Comp->SetCollisionProfileName(TEXT("BlockAll"));
		}
		else
		{
			Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
		Comp->SetCanEverAffectNavigation(bAffectsNav);
		return Comp;
	};

	FloorInstances = SetupISM(TEXT("FloorInstances"), true, true);
	GridMinorInstances = SetupISM(TEXT("GridMinorInstances"), false, false);
	GridMajorInstances = SetupISM(TEXT("GridMajorInstances"), false, false);
	WallInstances = SetupISM(TEXT("WallInstances"), true, true);

	CeilingMesh = SetupISM(TEXT("CeilingMesh"), true, false);
	CeilingMesh->ComponentTags.Add(FName(TEXT("CeilingMesh")));

	TrimFrameInstances = SetupISM(TEXT("TrimFrameInstances"), true, true);
	HazardBarInstances = SetupISM(TEXT("HazardBarInstances"), false, false);
	BeaconCyanInstances = SetupISM(TEXT("BeaconCyanInstances"), false, false);
	BeaconAmberInstances = SetupISM(TEXT("BeaconAmberInstances"), false, false);
	StudioLightPanelInstances = SetupISM(TEXT("StudioLightPanelInstances"), false, false);
	StudioLightPanelInstances->SetCastShadow(false);

	ObservationGlassInstances = SetupISM(TEXT("ObservationGlassInstances"), false, false);
	ObservationGlassInstances->SetCastShadow(false);

	GlassCollisionInstances = SetupISM(TEXT("GlassCollisionInstances"), true, true);
	GlassCollisionInstances->SetVisibility(false);
	GlassCollisionInstances->SetHiddenInGame(true);
	GlassCollisionInstances->SetCastShadow(false);
	GlassCollisionInstances->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	GlassCollisionInstances->SetCollisionResponseToAllChannels(ECR_Block);
	GlassCollisionInstances->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
	GlassCollisionInstances->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMeshAsset(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (CubeMeshAsset.Succeeded())
	{
		UStaticMesh* Cube = CubeMeshAsset.Object;
		FloorInstances->SetStaticMesh(Cube);
		GridMinorInstances->SetStaticMesh(Cube);
		GridMajorInstances->SetStaticMesh(Cube);
		WallInstances->SetStaticMesh(Cube);
		CeilingMesh->SetStaticMesh(Cube);
		TrimFrameInstances->SetStaticMesh(Cube);
		HazardBarInstances->SetStaticMesh(Cube);
		BeaconCyanInstances->SetStaticMesh(Cube);
		BeaconAmberInstances->SetStaticMesh(Cube);
		StudioLightPanelInstances->SetStaticMesh(Cube);
		ObservationGlassInstances->SetStaticMesh(Cube);
		GlassCollisionInstances->SetStaticMesh(Cube);
	}
}

void APSDinoGymBuilder::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	ApplyStudioMaterials();
}

void APSDinoGymBuilder::BeginPlay()
{
	Super::BeginPlay();

	ApplyStudioMaterials();

	if (bAutoBuildOnBeginPlayIfEmpty && !bHasBuiltGeometry && FloorInstances && FloorInstances->GetInstanceCount() == 0)
	{
		BuildDinoGym();
	}
}

void APSDinoGymBuilder::ApplyStudioMaterials()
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

	// Clean neutral studio concrete floor & crisp 1m / 5m metric grid lines (zero checkerboard!)
	ApplyMat(FloorInstances, PSMaterialPaths::WetConcrete, FLinearColor(0.24f, 0.26f, 0.29f, 1.0f), 0.0f);
	ApplyMat(GridMinorInstances, PSMaterialPaths::DarkLabWall, FLinearColor(0.11f, 0.13f, 0.16f, 1.0f), 0.0f);
	ApplyMat(GridMajorInstances, PSMaterialPaths::DarkLabWall, FLinearColor(0.42f, 0.48f, 0.54f, 1.0f), 0.0f);

	// Bright clean studio enclosure walls & ceiling
	ApplyMat(WallInstances, PSMaterialPaths::DarkLabWall, FLinearColor(0.30f, 0.32f, 0.35f, 1.0f), 0.0f);
	ApplyMat(CeilingMesh, PSMaterialPaths::DarkLabWall, FLinearColor(0.22f, 0.24f, 0.27f, 1.0f), 0.0f);

	// Structural aluminum frames & scale wall backing trim
	ApplyMat(TrimFrameInstances, PSMaterialPaths::RustedMetal, FLinearColor(0.22f, 0.24f, 0.28f, 1.0f), 0.0f);

	// Scale Reference Wall meter bars (1m / 2m / 3m / 4m)
	ApplyMat(HazardBarInstances, PSMaterialPaths::HazardStripe, FLinearColor(0.92f, 0.68f, 0.08f, 1.0f), 0.15f);
	ApplyMat(BeaconCyanInstances, PSMaterialPaths::EmissiveBeacon, FLinearColor(0.14f, 0.88f, 0.96f, 1.0f), 2.8f);
	ApplyMat(BeaconAmberInstances, PSMaterialPaths::EmissiveBeacon, FLinearColor(1.0f, 0.62f, 0.12f, 1.0f), 2.8f);

	// Overhead neutral studio softbox panels
	ApplyMat(StudioLightPanelInstances, PSMaterialPaths::EmissiveBeacon, FLinearColor(0.96f, 0.98f, 1.0f, 1.0f), 3.4f);

	// Neutral smoked glass partition for the Glass-Door Barrier Test Corner
	ApplyMat(ObservationGlassInstances, PSMaterialPaths::ContainmentGlass, FLinearColor(0.12f, 0.14f, 0.16f, 1.0f), 0.0f);
}

void APSDinoGymBuilder::ClearDinoGym()
{
	for (const TWeakObjectPtr<AActor>& ActorPtr : SpawnedActors)
	{
		if (AActor* Actor = ActorPtr.Get())
		{
			Actor->Destroy();
		}
	}
	SpawnedActors.Empty();

	auto ClearISM = [](UInstancedStaticMeshComponent* Comp)
	{
		if (Comp)
		{
			Comp->ClearInstances();
		}
	};

	ClearISM(FloorInstances);
	ClearISM(GridMinorInstances);
	ClearISM(GridMajorInstances);
	ClearISM(WallInstances);
	ClearISM(CeilingMesh);
	ClearISM(TrimFrameInstances);
	ClearISM(HazardBarInstances);
	ClearISM(BeaconCyanInstances);
	ClearISM(BeaconAmberInstances);
	ClearISM(StudioLightPanelInstances);
	ClearISM(ObservationGlassInstances);
	ClearISM(GlassCollisionInstances);

	bHasBuiltGeometry = false;
}

void APSDinoGymBuilder::BuildDinoGym()
{
	ClearDinoGym();
	SetActorLocationAndRotation(FVector::ZeroVector, FRotator::ZeroRotator);

	BuildArenaGeometry();
	BuildScaleReferenceWall();
	BuildGlassBarrierTestCorner();
	BuildStudioLighting();
	BuildShowcaseActors();
	ApplyStudioMaterials();
	UpdateNavMeshBounds();

	bHasBuiltGeometry = true;

	if (UWorld* World = GetWorld())
	{
		if (UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World))
		{
			NavSys->Build();
		}
	}

	UE_LOG(LogTemp, Log, TEXT("PSDinoGymBuilder: Built 50m x 50m x 16m Interactive Dinosaur Showcase Gym (%d spawned actors)."), SpawnedActors.Num());
}

void APSDinoGymBuilder::AddBoxInstance(UInstancedStaticMeshComponent* TargetISM, const FVector& MinCorner, const FVector& MaxCorner)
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
	TargetISM->AddInstance(FTransform(FRotator::ZeroRotator, Center, Size / 100.0f));
}

void APSDinoGymBuilder::AddObservationGlassPartitionX(float WallY, float StartX, float EndX, float WallHeight, float Thickness)
{
	const float Span = EndX - StartX;
	if (Span <= 20.0f)
	{
		return;
	}

	const float HalfT = Thickness * 0.5f;
	// Lower knee wall (0..90cm) & upper header (385..WallHeight)
	AddBoxInstance(WallInstances, FVector(StartX, WallY - HalfT, 0.0f), FVector(EndX, WallY + HalfT, 90.0f));
	if (WallHeight > 385.0f)
	{
		AddBoxInstance(WallInstances, FVector(StartX, WallY - HalfT, 385.0f), FVector(EndX, WallY + HalfT, WallHeight));
	}

	// Glass collision pane (blocks Pawns/Physics, ignores Visibility/Camera so Indoraptor sees through!)
	AddBoxInstance(GlassCollisionInstances, FVector(StartX, WallY - 6.0f, 90.0f), FVector(EndX, WallY + 6.0f, 385.0f));
	// Translucent smoked glass visual pane
	AddBoxInstance(ObservationGlassInstances, FVector(StartX, WallY - 3.0f, 94.0f), FVector(EndX, WallY + 3.0f, 381.0f));

	// Brushed steel sills & vertical mullions
	AddBoxInstance(TrimFrameInstances, FVector(StartX, WallY - HalfT - 2.0f, 86.0f), FVector(EndX, WallY + HalfT + 2.0f, 96.0f));
	AddBoxInstance(TrimFrameInstances, FVector(StartX, WallY - HalfT - 2.0f, 377.0f), FVector(EndX, WallY + HalfT + 2.0f, 387.0f));

	const int32 NumPanels = FMath::Max(1, FMath::RoundToInt(Span / 220.0f));
	const float MullionHalfW = 7.0f;
	for (int32 i = 0; i <= NumPanels; ++i)
	{
		const float Alpha = static_cast<float>(i) / static_cast<float>(NumPanels);
		const float X = FMath::Lerp(StartX + MullionHalfW, EndX - MullionHalfW, Alpha);
		AddBoxInstance(TrimFrameInstances, FVector(X - MullionHalfW, WallY - 9.0f, 96.0f), FVector(X + MullionHalfW, WallY + 9.0f, 377.0f));
	}
}

template <typename T>
T* APSDinoGymBuilder::SpawnGymActor(const FVector& Location, const FRotator& Rotation, const FString& Label)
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

void APSDinoGymBuilder::BuildArenaGeometry()
{
	using namespace DinoGymConsts;

	// Master 50m x 50m floor slab + tall 16m studio ceiling (CeilingMesh tagged for top-down visibility toggle)
	AddBoxInstance(FloorInstances,
		FVector(-ArenaHalfExtent - WallThickness, -ArenaHalfExtent - WallThickness, -FloorThickness),
		FVector(ArenaHalfExtent + WallThickness, ArenaHalfExtent + WallThickness, 0.0f));
	AddBoxInstance(CeilingMesh,
		FVector(-ArenaHalfExtent - WallThickness, -ArenaHalfExtent - WallThickness, ArenaCeilingZ),
		FVector(ArenaHalfExtent + WallThickness, ArenaHalfExtent + WallThickness, ArenaCeilingZ + FloorThickness));

	// Clean 1m (100 cm) metric grid lines across the full 50m x 50m floor (accentuated every 5m, zero checkerboard!)
	for (int32 Meter = -25; Meter <= 25; ++Meter)
	{
		const float Coord = static_cast<float>(Meter) * 100.0f;
		const bool bMajor = (Meter % 5 == 0);
		UInstancedStaticMeshComponent* TargetGrid = bMajor ? GridMajorInstances.Get() : GridMinorInstances.Get();
		const float HalfLineW = bMajor ? 2.8f : 1.3f;
		const float LineTopZ = bMajor ? 1.2f : 0.8f;

		// X-parallel grid line
		AddBoxInstance(TargetGrid,
			FVector(-ArenaHalfExtent, Coord - HalfLineW, 0.1f),
			FVector(ArenaHalfExtent, Coord + HalfLineW, LineTopZ));
		// Y-parallel grid line
		AddBoxInstance(TargetGrid,
			FVector(Coord - HalfLineW, -ArenaHalfExtent, 0.1f),
			FVector(Coord + HalfLineW, ArenaHalfExtent, LineTopZ));
	}

	// Spacious showcase center zone ring border (8m x 8m square around dinosaur showcase origin)
	AddBoxInstance(BeaconCyanInstances, FVector(-400.0f, -404.0f, 0.4f), FVector(400.0f, -396.0f, 1.8f));
	AddBoxInstance(BeaconCyanInstances, FVector(-400.0f,  396.0f, 0.4f), FVector(400.0f,  404.0f, 1.8f));
	AddBoxInstance(BeaconCyanInstances, FVector(-404.0f, -400.0f, 0.4f), FVector(-396.0f, 400.0f, 1.8f));
	AddBoxInstance(BeaconCyanInstances, FVector( 396.0f, -400.0f, 0.4f), FVector( 404.0f, 400.0f, 1.8f));

	// Clean 50m x 50m x 16m perimeter studio walls (snapped at corners, zero z-fighting)
	AddBoxInstance(WallInstances, FVector(-ArenaHalfExtent - WallThickness, -ArenaHalfExtent, 0.0f), FVector(-ArenaHalfExtent, ArenaHalfExtent, ArenaCeilingZ));
	AddBoxInstance(WallInstances, FVector(ArenaHalfExtent, -ArenaHalfExtent, 0.0f), FVector(ArenaHalfExtent + WallThickness, ArenaHalfExtent, ArenaCeilingZ));
	AddBoxInstance(WallInstances, FVector(-ArenaHalfExtent - WallThickness, -ArenaHalfExtent - WallThickness, 0.0f), FVector(ArenaHalfExtent + WallThickness, -ArenaHalfExtent, ArenaCeilingZ));
	AddBoxInstance(WallInstances, FVector(-ArenaHalfExtent - WallThickness, ArenaHalfExtent, 0.0f), FVector(ArenaHalfExtent + WallThickness, ArenaHalfExtent + WallThickness, ArenaCeilingZ));
}

void APSDinoGymBuilder::BuildScaleReferenceWall()
{
	// Sleek 14m-wide, 10.5m-tall calibration wall behind the showcase zone (X = +480 cm, facing -X)
	// Scales cleanly from Indoraptor (~3.4m) up to Map 2's much larger dinosaur (up to 10m tall)!
	constexpr float WallFaceX = 480.0f;
	constexpr float WallBackX = 515.0f;
	constexpr float MinY = -700.0f;
	constexpr float MaxY = 700.0f;
	constexpr float WallTopZ = 1050.0f;

	// Main studio calibration backdrop wall + heavy steel framing columns
	AddBoxInstance(WallInstances, FVector(WallFaceX, MinY, 0.0f), FVector(WallBackX, MaxY, WallTopZ));
	AddBoxInstance(TrimFrameInstances, FVector(WallFaceX - 8.0f, MinY - 18.0f, 0.0f), FVector(WallBackX + 8.0f, MinY, WallTopZ + 16.0f));
	AddBoxInstance(TrimFrameInstances, FVector(WallFaceX - 8.0f, MaxY, 0.0f), FVector(WallBackX + 8.0f, MaxY + 18.0f, WallTopZ + 16.0f));
	AddBoxInstance(TrimFrameInstances, FVector(WallFaceX - 8.0f, MinY - 18.0f, WallTopZ), FVector(WallBackX + 8.0f, MaxY + 18.0f, WallTopZ + 18.0f));

	// Vertical 1m calibration ruler ticks along the front face (X = WallFaceX - 3)
	for (int32 MeterY = -7; MeterY <= 7; ++MeterY)
	{
		const float Y = static_cast<float>(MeterY) * 100.0f;
		AddBoxInstance(TrimFrameInstances,
			FVector(WallFaceX - 2.5f, Y - 1.5f, 0.0f),
			FVector(WallFaceX, Y + 1.5f, WallTopZ));
	}

	// Half-meter subtle hairline reference bars (0.5m..9.5m)
	for (int32 HalfM = 0; HalfM < 10; ++HalfM)
	{
		const float Z = static_cast<float>(HalfM) * 100.0f + 50.0f;
		AddBoxInstance(TrimFrameInstances,
			FVector(WallFaceX - 3.0f, MinY + 12.0f, Z - 1.5f),
			FVector(WallFaceX, MaxY - 12.0f, Z + 1.5f));
	}

	// Crisp primary horizontal meter bars at 1m..10m
	for (int32 Meter = 1; Meter <= 10; ++Meter)
	{
		const float Z = static_cast<float>(Meter) * 100.0f;
		AddBoxInstance(HazardBarInstances,
			FVector(WallFaceX - 5.0f, MinY + 6.0f, Z - 3.5f),
			FVector(WallFaceX, MaxY - 6.0f, Z + 3.5f));

		UInstancedStaticMeshComponent* AccentComp = (Meter % 2 == 1) ? BeaconCyanInstances.Get() : BeaconAmberInstances.Get();
		AddBoxInstance(AccentComp,
			FVector(WallFaceX - 6.5f, MinY + 6.0f, Z - 1.2f),
			FVector(WallFaceX - 4.5f, MaxY - 6.0f, Z + 1.2f));

		const int32 PipCount = FMath::Min(Meter, 5);
		for (int32 Pip = 0; Pip < PipCount; ++Pip)
		{
			const float PipYLeft = MinY + 26.0f + Pip * 22.0f;
			AddBoxInstance(AccentComp,
				FVector(WallFaceX - 8.0f, PipYLeft, Z + 8.0f),
				FVector(WallFaceX - 2.0f, PipYLeft + 12.0f, Z + 28.0f));

			const float PipYRight = MaxY - 38.0f - Pip * 22.0f;
			AddBoxInstance(AccentComp,
				FVector(WallFaceX - 8.0f, PipYRight, Z + 8.0f),
				FVector(WallFaceX - 2.0f, PipYRight + 12.0f, Z + 28.0f));
		}
	}
}

void APSDinoGymBuilder::BuildGlassBarrierTestCorner()
{
	// Glass-Door Barrier Test Corner moved to Y = +1050 cm so center showcase arena stays wide open
	constexpr float GlassWallY = 1050.0f;
	constexpr float WallTopZ = 420.0f;

	AddObservationGlassPartitionX(GlassWallY, -250.0f, 10.0f, WallTopZ);
	AddObservationGlassPartitionX(GlassWallY, 290.0f, 550.0f, WallTopZ);
	AddBoxInstance(WallInstances, FVector(10.0f, GlassWallY - 13.0f, 385.0f), FVector(290.0f, GlassWallY + 13.0f, WallTopZ));

	AddBoxInstance(TrimFrameInstances, FVector(-268.0f, GlassWallY - 18.0f, 0.0f), FVector(-250.0f, GlassWallY + 18.0f, WallTopZ));
	AddBoxInstance(TrimFrameInstances, FVector(550.0f, GlassWallY - 18.0f, 0.0f), FVector(568.0f, GlassWallY + 18.0f, WallTopZ));
	AddBoxInstance(WallInstances, FVector(540.0f, GlassWallY + 18.0f, 0.0f), FVector(570.0f, 1500.0f, WallTopZ));

	AddBoxInstance(HazardBarInstances, FVector(-250.0f, GlassWallY - 38.0f, 0.5f), FVector(550.0f, GlassWallY - 22.0f, 1.8f));
	AddBoxInstance(BeaconAmberInstances, FVector(-390.0f, GlassWallY - 120.0f, 0.5f), FVector(-376.0f, 1370.0f, 1.8f));

	if (APSSlidingGlassDoor* GlassDoor = SpawnGymActor<APSSlidingGlassDoor>(FVector(150.0f, GlassWallY, 0.0f), FRotator(0.0f, 90.0f, 0.0f), TEXT("PS_DinoGym_SlidingGlassDoor")))
	{
		GlassDoor->SetDoorOpen(false, true);
	}
}

void APSDinoGymBuilder::BuildStudioLighting()
{
	using namespace DinoGymConsts;

	// 1. Bright Studio Exposure Lock (Unbound PostProcessVolume: AEM_Histogram, Min == Max == 0.35f, AutoExposureBias = 3.6f)
	if (APostProcessVolume* PPV = SpawnGymActor<APostProcessVolume>(FVector(0.0f, 0.0f, 250.0f), FRotator::ZeroRotator, TEXT("PS_DinoGym_StudioExposureLock")))
	{
		PPV->bUnbound = true;
		PPV->Priority = 10.0f;

		FPostProcessSettings& PP = PPV->Settings;
		PP.bOverride_AutoExposureMethod = true;
		PP.AutoExposureMethod = EAutoExposureMethod::AEM_Histogram;
		PP.bOverride_AutoExposureMinBrightness = true;
		PP.AutoExposureMinBrightness = 0.35f;
		PP.bOverride_AutoExposureMaxBrightness = true;
		PP.AutoExposureMaxBrightness = 0.35f;
		PP.bOverride_AutoExposureBias = true;
		PP.AutoExposureBias = 3.6f;
		PP.bOverride_AutoExposureSpeedUp = true;
		PP.AutoExposureSpeedUp = 20.0f;
		PP.bOverride_AutoExposureSpeedDown = true;
		PP.AutoExposureSpeedDown = 20.0f;
		PP.bOverride_VignetteIntensity = true;
		PP.VignetteIntensity = 0.05f;
		PP.bOverride_ColorSaturation = true;
		PP.ColorSaturation = FVector4(1.0f, 1.0f, 1.0f, 1.0f);
	}

	// 2. Physical Overhead Studio Softbox Light Rigs (anchored cleanly to ArenaCeilingZ = 1600 cm for spacious 50m x 50m x 16m arena)
	struct FStudioRigSpec { FVector Pos; float Intensity; float Radius; bool bCastShadows; const TCHAR* Name; };
	const FStudioRigSpec StudioRigs[] = {
		{ FVector(-500.0f,     0.0f, 1320.0f), 14500.0f, 3800.0f, true,  TEXT("PS_DinoGym_KeyLight_Front") },
		{ FVector( 180.0f,  -620.0f, 1320.0f), 11800.0f, 3600.0f, false, TEXT("PS_DinoGym_FillLight_Left") },
		{ FVector( 180.0f,   620.0f, 1320.0f), 11800.0f, 3600.0f, false, TEXT("PS_DinoGym_FillLight_Right") },
		{ FVector(-1150.0f, -900.0f, 1320.0f), 10200.0f, 3600.0f, false, TEXT("PS_DinoGym_StudioGrid_SW") },
		{ FVector(-1150.0f,  900.0f, 1320.0f), 10200.0f, 3600.0f, false, TEXT("PS_DinoGym_StudioGrid_NW") },
		{ FVector( 150.0f,  1250.0f, 1320.0f), 11000.0f, 3400.0f, false, TEXT("PS_DinoGym_GlassCornerLight") },
		{ FVector( 1350.0f,    0.0f, 1320.0f), 10200.0f, 3600.0f, false, TEXT("PS_DinoGym_EastArenaFill") },
		{ FVector(-1550.0f,    0.0f, 1320.0f), 10200.0f, 3600.0f, false, TEXT("PS_DinoGym_WestArenaFill") }
	};

	const FLinearColor NeutralStudioWhite(0.97f, 0.985f, 1.0f, 1.0f);

	for (const FStudioRigSpec& Rig : StudioRigs)
	{
		// Suspended aluminum softbox frame + vertical ceiling struts + glowing diffuser panel
		AddBoxInstance(TrimFrameInstances,
			FVector(Rig.Pos.X - 110.0f, Rig.Pos.Y - 55.0f, Rig.Pos.Z + 12.0f),
			FVector(Rig.Pos.X + 110.0f, Rig.Pos.Y + 55.0f, Rig.Pos.Z + 26.0f));
		AddBoxInstance(TrimFrameInstances,
			FVector(Rig.Pos.X - 88.0f, Rig.Pos.Y - 5.0f, Rig.Pos.Z + 26.0f),
			FVector(Rig.Pos.X - 78.0f, Rig.Pos.Y + 5.0f, ArenaCeilingZ));
		AddBoxInstance(TrimFrameInstances,
			FVector(Rig.Pos.X + 78.0f, Rig.Pos.Y - 5.0f, Rig.Pos.Z + 26.0f),
			FVector(Rig.Pos.X + 88.0f, Rig.Pos.Y + 5.0f, ArenaCeilingZ));
		AddBoxInstance(StudioLightPanelInstances,
			FVector(Rig.Pos.X - 96.0f, Rig.Pos.Y - 44.0f, Rig.Pos.Z + 6.0f),
			FVector(Rig.Pos.X + 96.0f, Rig.Pos.Y + 44.0f, Rig.Pos.Z + 12.0f));

		if (APointLight* Light = SpawnGymActor<APointLight>(Rig.Pos - FVector(0.0f, 0.0f, 8.0f), FRotator::ZeroRotator, Rig.Name))
		{
			if (UPointLightComponent* PLC = Cast<UPointLightComponent>(Light->GetLightComponent()))
			{
				PLC->SetMobility(EComponentMobility::Movable);
				PLC->SetLightColor(NeutralStudioWhite);
				// Balanced studio intensity calibrated for +3.6 EV exposure lock across 50m x 50m x 16m bay
				PLC->SetIntensity(Rig.Intensity * 0.34f);
				PLC->SetAttenuationRadius(Rig.Radius * 1.45f);
				PLC->SetSourceRadius(48.0f);
				PLC->SetCastShadows(Rig.bCastShadows);
			}
		}
	}

	// 3. Four Shadowless 360-degree Neutral-White Soft Fill Lights at Z = 360 cm around the center showcase pad
	struct FSoftFillSpec { FVector Pos; const TCHAR* Name; };
	const FSoftFillSpec SoftFills[] = {
		{ FVector( 420.0f,  680.0f, 360.0f), TEXT("PS_DinoGym_SoftFill_NE") },
		{ FVector(-680.0f,  680.0f, 360.0f), TEXT("PS_DinoGym_SoftFill_NW") },
		{ FVector( 420.0f, -680.0f, 360.0f), TEXT("PS_DinoGym_SoftFill_SE") },
		{ FVector(-680.0f, -680.0f, 360.0f), TEXT("PS_DinoGym_SoftFill_SW") }
	};
	const FLinearColor SoftFillWhite(0.96f, 0.98f, 1.0f, 1.0f);
	for (const FSoftFillSpec& Fill : SoftFills)
	{
		if (APointLight* FillLight = SpawnGymActor<APointLight>(Fill.Pos, FRotator::ZeroRotator, Fill.Name))
		{
			if (UPointLightComponent* PLC = Cast<UPointLightComponent>(FillLight->GetLightComponent()))
			{
				PLC->SetMobility(EComponentMobility::Movable);
				PLC->SetLightColor(SoftFillWhite);
				PLC->SetIntensity(1400.0f);
				PLC->SetAttenuationRadius(3400.0f);
				PLC->SetSourceRadius(52.0f);
				PLC->SetCastShadows(false);
			}
		}
	}
}

void APSDinoGymBuilder::BuildShowcaseActors()
{
	// 1. Player Start facing the showcase pad & 10m Scale Reference Wall with clear spacious framing for the 5.2m T-Rex
	SpawnGymActor<APlayerStart>(FVector(-1250.0f, -120.0f, 100.0f), FRotator(0.0f, 6.0f, 0.0f), TEXT("PS_DinoGym_PlayerStart"));

	// 2. Apex T-Rex (Turok) positioned at center showcase pad (default active! CapsuleHalfHeight = 220cm -> Z = 224cm)
	SpawnGymActor<APSTRexCharacter>(FVector(0.0f, 0.0f, 224.0f), FRotator(0.0f, 180.0f, 0.0f), TEXT("PS_DinoGym_TRex"));

	// 3. JWE2 Indoraptor cleanly offset to the side pad (Y = -740cm) so both dinosaurs fit comfortably without colliding
	SpawnGymActor<APSRaptorCharacter>(FVector(60.0f, -740.0f, 152.0f), FRotator(0.0f, 180.0f, 0.0f), TEXT("PS_DinoGym_Indoraptor"));
}

void APSDinoGymBuilder::UpdateNavMeshBounds()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
	const FVector TargetOrigin(0.0f, 0.0f, 750.0f);
	const FVector TargetExtent(2600.0f, 2600.0f, 850.0f);

	for (TActorIterator<ANavMeshBoundsVolume> It(World); It; ++It)
	{
		ANavMeshBoundsVolume* NavVol = *It;
		if (!NavVol)
		{
			continue;
		}

		NavVol->SetActorLocationAndRotation(TargetOrigin, FRotator::ZeroRotator);
		NavVol->SetActorScale3D(TargetExtent / 100.0f);

		if (NavSys)
		{
			NavSys->OnNavigationBoundsUpdated(NavVol);
		}
	}
}
