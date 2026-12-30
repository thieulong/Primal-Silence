#include "World/PSDynamicLightActor.h"

#include "Core/PSMaterialHelper.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

APSDynamicLightActor::APSDynamicLightActor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);
	SceneRoot->SetCanEverAffectNavigation(false);

	// Compact ceiling-mounted dark metal housing (hidden in FlickeringCeiling mode)
	BeaconHousingMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BeaconHousingMesh"));
	BeaconHousingMesh->SetupAttachment(SceneRoot);
	BeaconHousingMesh->SetRelativeLocation(FVector(0.0f, 0.0f, -4.0f));
	BeaconHousingMesh->SetRelativeScale3D(FVector(0.26f, 0.26f, 0.08f));
	BeaconHousingMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	BeaconHousingMesh->SetCollisionProfileName(TEXT("NoCollision"));
	BeaconHousingMesh->SetGenerateOverlapEvents(false);
	BeaconHousingMesh->SetCanEverAffectNavigation(false);
	BeaconHousingMesh->SetCastShadow(false);

	// Glowing emissive dome beneath housing (hidden in FlickeringCeiling mode)
	BeaconDomeMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BeaconDomeMesh"));
	BeaconDomeMesh->SetupAttachment(SceneRoot);
	BeaconDomeMesh->SetRelativeLocation(FVector(0.0f, 0.0f, -12.0f));
	BeaconDomeMesh->SetRelativeScale3D(FVector(0.20f, 0.20f, 0.16f));
	BeaconDomeMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	BeaconDomeMesh->SetCollisionProfileName(TEXT("NoCollision"));
	BeaconDomeMesh->SetGenerateOverlapEvents(false);
	BeaconDomeMesh->SetCanEverAffectNavigation(false);
	BeaconDomeMesh->SetCastShadow(false);

	// Ceiling-mounted flickering fluorescent light
	CeilingLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("CeilingLight"));
	CeilingLight->SetupAttachment(SceneRoot);
	CeilingLight->SetRelativeLocation(FVector(0.0f, 0.0f, -10.0f));
	CeilingLight->SetIntensityUnits(ELightUnits::Candelas);
	CeilingLight->SetIntensity(BaseIntensity);
	CeilingLight->SetLightColor(FlickerColor);
	CeilingLight->SetAttenuationRadius(AttenuationRadius);
	CeilingLight->SetSourceRadius(18.0f);
	CeilingLight->SetCastShadows(false);
	CeilingLight->SetCanEverAffectNavigation(false);

	// Rotating pivot for emergency beacon sweep
	BeaconPivot = CreateDefaultSubobject<USceneComponent>(TEXT("BeaconPivot"));
	BeaconPivot->SetupAttachment(SceneRoot);
	BeaconPivot->SetRelativeLocation(FVector(0.0f, 0.0f, -16.0f));
	BeaconPivot->SetCanEverAffectNavigation(false);

	BeaconSpotLight = CreateDefaultSubobject<USpotLightComponent>(TEXT("BeaconSpotLight"));
	BeaconSpotLight->SetupAttachment(BeaconPivot);
	BeaconSpotLight->SetRelativeRotation(FRotator(BeaconPitchDeg, 0.0f, 0.0f));
	BeaconSpotLight->SetIntensityUnits(ELightUnits::Candelas);
	BeaconSpotLight->SetIntensity(BaseIntensity * 1.8f);
	BeaconSpotLight->SetLightColor(BeaconColor);
	BeaconSpotLight->SetAttenuationRadius(AttenuationRadius * 1.35f);
	BeaconSpotLight->SetInnerConeAngle(BeaconInnerConeAngle);
	BeaconSpotLight->SetOuterConeAngle(BeaconOuterConeAngle);
	BeaconSpotLight->SetSourceRadius(10.0f);
	BeaconSpotLight->SetCastShadows(true);
	BeaconSpotLight->SetCanEverAffectNavigation(false);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderAsset(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (CylinderAsset.Succeeded())
	{
		BeaconHousingMesh->SetStaticMesh(CylinderAsset.Object);
	}

	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereAsset(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	if (SphereAsset.Succeeded())
	{
		BeaconDomeMesh->SetStaticMesh(SphereAsset.Object);
	}
}

void APSDynamicLightActor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	ApplyModeConfiguration();
}

void APSDynamicLightActor::BeginPlay()
{
	Super::BeginPlay();

	// Deterministically seed from world location + actor name so lights NEVER synchronize
	const FVector Loc = GetActorLocation();
	const uint32 LocHash = HashCombine(
		HashCombine(GetTypeHash(FMath::RoundToInt(Loc.X)), GetTypeHash(FMath::RoundToInt(Loc.Y))),
		GetTypeHash(FMath::RoundToInt(Loc.Z)));
	const uint32 NameHash = GetTypeHash(GetName());
	const int32 DeterministicSeed = static_cast<int32>((LocHash ^ (NameHash * 2654435761u)) & 0x7FFFFFFFu);
	FlickerRng.Initialize(DeterministicSeed);

	if (FMath::IsNearlyZero(FlickerPhaseOffset))
	{
		FlickerPhaseOffset = FlickerRng.FRandRange(0.15f, 19.75f);
	}

	if (FlickerPattern == EPSFlickerPattern::Auto)
	{
		switch (DeterministicSeed % 3)
		{
		case 0:
			ResolvedPattern = EPSFlickerPattern::FailingBallastStutter;
			break;
		case 1:
			ResolvedPattern = EPSFlickerPattern::BrownoutSputter;
			break;
		default:
			ResolvedPattern = EPSFlickerPattern::DyingTubeStruggle;
			break;
		}
	}
	else
	{
		ResolvedPattern = FlickerPattern;
	}

	ElapsedTime = FlickerPhaseOffset;
	PatternStage = 0;
	StageElapsed = 0.0f;
	// Stagger initial steady/dim window so corridor lights begin flickering asynchronously right away
	StageDuration = (ResolvedPattern == EPSFlickerPattern::DyingTubeStruggle)
		? FlickerRng.FRandRange(0.75f, 1.85f)
		: FlickerRng.FRandRange(0.85f, 2.90f);

	ApplyModeConfiguration();
}

void APSDynamicLightActor::ApplyModeConfiguration()
{
	const bool bIsBeacon = (LightMode == EPSDynamicLightMode::RotatingBeacon);

	if (BeaconHousingMesh)
	{
		BeaconHousingMesh->SetVisibility(bIsBeacon, true);
		BeaconHousingMesh->SetHiddenInGame(!bIsBeacon, true);
		BeaconHousingMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		BeaconHousingMesh->SetCanEverAffectNavigation(false);
		if (bIsBeacon)
		{
			if (UMaterialInterface* MetalMat = UPSMaterialHelper::LoadMaterial(PSMaterialPaths::DarkLabWall))
			{
				BeaconHousingMesh->SetMaterial(0, MetalMat);
			}
		}
	}

	if (BeaconDomeMesh)
	{
		BeaconDomeMesh->SetVisibility(bIsBeacon, true);
		BeaconDomeMesh->SetHiddenInGame(!bIsBeacon, true);
		BeaconDomeMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		BeaconDomeMesh->SetCanEverAffectNavigation(false);
		if (bIsBeacon)
		{
			DomeMaterial = UPSMaterialHelper::CreateDynamicMaterial(
				this,
				PSMaterialPaths::EmissiveBeacon,
				BeaconColor,
				6.5f);
			if (DomeMaterial)
			{
				BeaconDomeMesh->SetMaterial(0, DomeMaterial);
			}
		}
	}

	if (CeilingLight)
	{
		CeilingLight->SetVisibility(!bIsBeacon, true);
		CeilingLight->SetIntensityUnits(ELightUnits::Candelas);
		CeilingLight->SetLightColor(FlickerColor);
		CeilingLight->SetIntensity(bIsBeacon ? 0.0f : BaseIntensity);
		CeilingLight->SetAttenuationRadius(AttenuationRadius);
		CeilingLight->SetCanEverAffectNavigation(false);
	}

	if (BeaconSpotLight)
	{
		BeaconSpotLight->SetVisibility(bIsBeacon, true);
		BeaconSpotLight->SetRelativeRotation(FRotator(BeaconPitchDeg, 0.0f, 0.0f));
		BeaconSpotLight->SetIntensityUnits(ELightUnits::Candelas);
		BeaconSpotLight->SetLightColor(BeaconColor);
		BeaconSpotLight->SetIntensity(bIsBeacon ? (BaseIntensity * 1.8f) : 0.0f);
		BeaconSpotLight->SetAttenuationRadius(AttenuationRadius * 1.35f);
		BeaconSpotLight->SetInnerConeAngle(BeaconInnerConeAngle);
		BeaconSpotLight->SetOuterConeAngle(BeaconOuterConeAngle);
		BeaconSpotLight->SetCanEverAffectNavigation(false);
	}
}

void APSDynamicLightActor::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	ElapsedTime += DeltaTime;

	if (LightMode == EPSDynamicLightMode::RotatingBeacon)
	{
		if (BeaconPivot)
		{
			BeaconPivot->AddRelativeRotation(FRotator(0.0f, RotationSpeedDegPerSec * DeltaTime, 0.0f));
		}

		if (DomeMaterial)
		{
			const float Pulse = 5.5f + 2.0f * FMath::Sin(ElapsedTime * 6.0f);
			DomeMaterial->SetScalarParameterValue(TEXT("EmissiveStrength"), Pulse);
		}
		return;
	}

	if (!CeilingLight)
	{
		return;
	}

	float Scale = 1.0f;
	switch (ResolvedPattern)
	{
	case EPSFlickerPattern::FailingBallastStutter:
		Scale = EvaluateFailingBallastStutter(DeltaTime);
		break;
	case EPSFlickerPattern::BrownoutSputter:
		Scale = EvaluateBrownoutSputter(DeltaTime);
		break;
	case EPSFlickerPattern::DyingTubeStruggle:
		Scale = EvaluateDyingTubeStruggle(DeltaTime);
		break;
	default:
		Scale = EvaluateFailingBallastStutter(DeltaTime);
		break;
	}

	CeilingLight->SetIntensity(BaseIntensity * FMath::Clamp(Scale, 0.02f, 1.06f));
}

float APSDynamicLightActor::EvaluateFailingBallastStutter(float DeltaTime)
{
	// Pattern A (Failing Ballast Stutter):
	// steady 100% -> rapid triple-stutter (10% / 95% / 15% / 90% / 5%) -> brief dark pause (0.25s) -> snap back 100%
	StageElapsed += DeltaTime;
	if (StageElapsed >= StageDuration)
	{
		StageElapsed = 0.0f;
		PatternStage = (PatternStage + 1) % 7;
		switch (PatternStage)
		{
		case 0: // Steady 100%
			StageDuration = FlickerRng.FRandRange(2.1f, 4.6f);
			break;
		case 1: // Drop 1: 10%
			StageDuration = FlickerRng.FRandRange(0.050f, 0.075f);
			break;
		case 2: // Flash 1: 95%
			StageDuration = FlickerRng.FRandRange(0.040f, 0.060f);
			break;
		case 3: // Drop 2: 15%
			StageDuration = FlickerRng.FRandRange(0.050f, 0.075f);
			break;
		case 4: // Flash 2: 90%
			StageDuration = FlickerRng.FRandRange(0.040f, 0.060f);
			break;
		case 5: // Drop 3: 5%
			StageDuration = FlickerRng.FRandRange(0.060f, 0.085f);
			break;
		case 6: // Brief dark pause (0.25s) before snapping back to 100%
		default:
			StageDuration = 0.25f;
			break;
		}
	}

	const float Buzz = FMath::Sin(ElapsedTime * 48.0f) * 0.022f + FMath::Sin(ElapsedTime * 19.3f) * 0.015f;
	switch (PatternStage)
	{
	case 0:  return 1.00f + Buzz;
	case 1:  return 0.10f + FMath::Sin(ElapsedTime * 95.0f) * 0.015f;
	case 2:  return 0.95f + Buzz * 0.5f;
	case 3:  return 0.15f + FMath::Sin(ElapsedTime * 105.0f) * 0.018f;
	case 4:  return 0.90f + Buzz * 0.5f;
	case 5:  return 0.05f;
	case 6:
	default: return 0.04f;
	}
}

float APSDynamicLightActor::EvaluateBrownoutSputter(float DeltaTime)
{
	// Pattern B (Brownout Sputter):
	// 100% -> uneven sag (45% -> 20% -> 65% -> 12%) -> crackle recovery
	StageElapsed += DeltaTime;
	if (StageElapsed >= StageDuration)
	{
		StageElapsed = 0.0f;
		PatternStage = (PatternStage + 1) % 6;
		switch (PatternStage)
		{
		case 0: // Steady 100%
			StageDuration = FlickerRng.FRandRange(1.9f, 4.3f);
			break;
		case 1: // Sag 1: 45%
			StageDuration = FlickerRng.FRandRange(0.11f, 0.18f);
			break;
		case 2: // Sag 2: 20%
			StageDuration = FlickerRng.FRandRange(0.13f, 0.21f);
			break;
		case 3: // Partial rebound: 65%
			StageDuration = FlickerRng.FRandRange(0.09f, 0.15f);
			break;
		case 4: // Deep sag: 12%
			StageDuration = FlickerRng.FRandRange(0.14f, 0.24f);
			break;
		case 5: // Crackle recovery
		default:
			StageDuration = FlickerRng.FRandRange(0.24f, 0.36f);
			break;
		}
	}

	const float T = ElapsedTime;
	const float Alpha = (StageDuration > KINDA_SMALL_NUMBER) ? FMath::Clamp(StageElapsed / StageDuration, 0.0f, 1.0f) : 1.0f;
	const float Hum = FMath::Sin(T * 31.4f) * 0.025f + FMath::Sin(T * 73.1f) * 0.018f;

	switch (PatternStage)
	{
	case 0:
		return 1.00f + Hum;
	case 1:
		return FMath::Lerp(0.55f, 0.45f, Alpha) + FMath::Sin(T * 88.0f) * 0.035f;
	case 2:
		return FMath::Lerp(0.28f, 0.20f, Alpha) + FMath::Sin(T * 112.0f) * 0.030f;
	case 3:
		return 0.65f + FMath::Sin(T * 96.0f) * 0.045f;
	case 4:
		return 0.12f + ((FMath::Sin(T * 130.0f) > 0.6f) ? 0.06f : 0.0f);
	case 5:
	default:
	{
		// Crackle recovery: erratic stepping pulses ramping back up to 100%
		const float Ramp = FMath::Lerp(0.32f, 1.00f, Alpha);
		const float CrackleWave = FMath::Sin(T * 145.0f) * FMath::Cos(T * 61.0f);
		const float CrackleDrop = (CrackleWave < -0.25f) ? -0.34f * (1.0f - Alpha * 0.65f) : 0.05f * (1.0f - Alpha);
		return FMath::Clamp(Ramp + CrackleDrop, 0.14f, 1.02f);
	}
	}
}

float APSDynamicLightActor::EvaluateDyingTubeStruggle(float DeltaTime)
{
	// Pattern C (Dying Tube Struggle):
	// dim 15% -> weak 40% double-flash -> burst 100% for 2-4s -> sudden drop out
	StageElapsed += DeltaTime;
	if (StageElapsed >= StageDuration)
	{
		StageElapsed = 0.0f;
		PatternStage = (PatternStage + 1) % 7;
		switch (PatternStage)
		{
		case 0: // Dim 15% struggle
			StageDuration = FlickerRng.FRandRange(1.0f, 2.0f);
			break;
		case 1: // Weak 40% flash 1
			StageDuration = FlickerRng.FRandRange(0.065f, 0.095f);
			break;
		case 2: // Brief gap between double-flash
			StageDuration = FlickerRng.FRandRange(0.070f, 0.110f);
			break;
		case 3: // Weak 40% flash 2
			StageDuration = FlickerRng.FRandRange(0.075f, 0.110f);
			break;
		case 4: // Pre-ignition dip before full burst
			StageDuration = FlickerRng.FRandRange(0.080f, 0.120f);
			break;
		case 5: // Burst 100% for 2-4s
			StageDuration = FlickerRng.FRandRange(2.0f, 4.0f);
			break;
		case 6: // Sudden drop out
		default:
			StageDuration = FlickerRng.FRandRange(0.14f, 0.24f);
			break;
		}
	}

	const float T = ElapsedTime;
	const float Flutter = FMath::Sin(T * 62.0f) * 0.020f + FMath::Sin(T * 27.5f) * 0.012f;

	switch (PatternStage)
	{
	case 0:  return 0.15f + Flutter;
	case 1:  return 0.40f + FMath::Sin(T * 90.0f) * 0.03f;
	case 2:  return 0.14f + Flutter * 0.5f;
	case 3:  return 0.40f + FMath::Sin(T * 98.0f) * 0.03f;
	case 4:  return 0.12f;
	case 5:  return 1.00f + FMath::Sin(T * 51.0f) * 0.025f;
	case 6:
	default: return 0.06f;
	}
}
