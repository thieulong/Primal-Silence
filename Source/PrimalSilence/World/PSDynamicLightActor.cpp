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
	// Stagger initial long ON/OFF window asynchronously across corridors for moody horror pacing
	StageDuration = (ResolvedPattern == EPSFlickerPattern::DyingTubeStruggle)
		? FlickerRng.FRandRange(2.5f, 5.5f)
		: FlickerRng.FRandRange(3.5f, 8.0f);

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
	// Pattern A (Moody Failing Ballast):
	// Long steady ON (4.5-9.0s) -> slow heavy electrical sputter (0.18-0.42s) -> long dark OFF blackout (2.5-6.0s) -> slow re-ignition
	StageElapsed += DeltaTime;
	if (StageElapsed >= StageDuration)
	{
		StageElapsed = 0.0f;
		PatternStage = (PatternStage + 1) % 7;
		switch (PatternStage)
		{
		case 0: // Long steady ON (100%)
			StageDuration = FlickerRng.FRandRange(4.5f, 9.0f);
			break;
		case 1: // Slow sputter dip (18%)
			StageDuration = FlickerRng.FRandRange(0.18f, 0.34f);
			break;
		case 2: // Heavy rebound pulse (82%)
			StageDuration = FlickerRng.FRandRange(0.20f, 0.36f);
			break;
		case 3: // Long dark OFF / blackout hold
			StageDuration = FlickerRng.FRandRange(2.5f, 6.0f);
			break;
		case 4: // Slow electrical struggle pulse (42%)
			StageDuration = FlickerRng.FRandRange(0.22f, 0.40f);
			break;
		case 5: // Brief dip before ignition (10%)
			StageDuration = FlickerRng.FRandRange(0.18f, 0.30f);
			break;
		case 6: // Slow heavy re-ignition transition back to ON
		default:
			StageDuration = FlickerRng.FRandRange(0.24f, 0.42f);
			break;
		}
	}

	const float Alpha = (StageDuration > KINDA_SMALL_NUMBER) ? FMath::Clamp(StageElapsed / StageDuration, 0.0f, 1.0f) : 1.0f;
	const float SubtleHum = FMath::Sin(ElapsedTime * 14.0f) * 0.014f + FMath::Sin(ElapsedTime * 7.3f) * 0.010f;
	switch (PatternStage)
	{
	case 0:  return 1.00f + SubtleHum;
	case 1:  return FMath::Lerp(0.42f, 0.14f, Alpha) + SubtleHum * 0.5f;
	case 2:  return 0.82f + SubtleHum;
	case 3:  return 0.03f;
	case 4:  return FMath::Lerp(0.15f, 0.48f, Alpha) + SubtleHum;
	case 5:  return 0.08f;
	case 6:
	default: return FMath::Lerp(0.30f, 1.00f, Alpha) + SubtleHum * 0.6f;
	}
}

float APSDynamicLightActor::EvaluateBrownoutSputter(float DeltaTime)
{
	// Pattern B (Slow Brownout Blackout):
	// Long steady ON (4.5-9.0s) -> heavy voltage sag (0.20-0.42s) -> long dark OFF blackout (2.5-6.0s) -> slow recovery
	StageElapsed += DeltaTime;
	if (StageElapsed >= StageDuration)
	{
		StageElapsed = 0.0f;
		PatternStage = (PatternStage + 1) % 6;
		switch (PatternStage)
		{
		case 0: // Long steady ON (100%)
			StageDuration = FlickerRng.FRandRange(4.5f, 9.0f);
			break;
		case 1: // Slow sag 1 (48%)
			StageDuration = FlickerRng.FRandRange(0.22f, 0.38f);
			break;
		case 2: // Deep sag 2 (16%)
			StageDuration = FlickerRng.FRandRange(0.24f, 0.42f);
			break;
		case 3: // Long dark OFF / blackout hold
			StageDuration = FlickerRng.FRandRange(2.5f, 6.0f);
			break;
		case 4: // Heavy partial rebound (56%)
			StageDuration = FlickerRng.FRandRange(0.20f, 0.36f);
			break;
		case 5: // Slow heavy electrical recovery back to 100%
		default:
			StageDuration = FlickerRng.FRandRange(0.26f, 0.42f);
			break;
		}
	}

	const float T = ElapsedTime;
	const float Alpha = (StageDuration > KINDA_SMALL_NUMBER) ? FMath::Clamp(StageElapsed / StageDuration, 0.0f, 1.0f) : 1.0f;
	const float Hum = FMath::Sin(T * 12.0f) * 0.015f + FMath::Sin(T * 23.0f) * 0.010f;

	switch (PatternStage)
	{
	case 0:
		return 1.00f + Hum;
	case 1:
		return FMath::Lerp(0.75f, 0.42f, Alpha) + Hum;
	case 2:
		return FMath::Lerp(0.35f, 0.12f, Alpha) + Hum * 0.5f;
	case 3:
		return 0.03f;
	case 4:
		return 0.56f + FMath::Sin(T * 28.0f) * 0.03f;
	case 5:
	default:
	{
		const float Ramp = FMath::Lerp(0.28f, 1.00f, Alpha);
		const float HeavyDip = (FMath::Sin(T * 24.0f) < -0.55f) ? -0.18f * (1.0f - Alpha * 0.7f) : 0.0f;
		return FMath::Clamp(Ramp + HeavyDip, 0.12f, 1.02f);
	}
	}
}

float APSDynamicLightActor::EvaluateDyingTubeStruggle(float DeltaTime)
{
	// Pattern C (Dying Fluorescent Tube):
	// Long dark OFF (2.5-6.0s) -> slow heavy struggle pulses (0.18-0.40s) -> long steady ON (4.5-9.0s) -> slow fade out
	StageElapsed += DeltaTime;
	if (StageElapsed >= StageDuration)
	{
		StageElapsed = 0.0f;
		PatternStage = (PatternStage + 1) % 7;
		switch (PatternStage)
		{
		case 0: // Long dark OFF / blackout hold
			StageDuration = FlickerRng.FRandRange(2.5f, 6.0f);
			break;
		case 1: // Slow struggle pulse 1 (38%)
			StageDuration = FlickerRng.FRandRange(0.20f, 0.36f);
			break;
		case 2: // Heavy gap between struggles (10%)
			StageDuration = FlickerRng.FRandRange(0.22f, 0.38f);
			break;
		case 3: // Slow struggle pulse 2 (54%)
			StageDuration = FlickerRng.FRandRange(0.22f, 0.40f);
			break;
		case 4: // Pre-ignition dip (14%)
			StageDuration = FlickerRng.FRandRange(0.18f, 0.30f);
			break;
		case 5: // Long steady ON (100%)
			StageDuration = FlickerRng.FRandRange(4.5f, 9.0f);
			break;
		case 6: // Slow electrical drop-out into darkness
		default:
			StageDuration = FlickerRng.FRandRange(0.22f, 0.40f);
			break;
		}
	}

	const float T = ElapsedTime;
	const float Alpha = (StageDuration > KINDA_SMALL_NUMBER) ? FMath::Clamp(StageElapsed / StageDuration, 0.0f, 1.0f) : 1.0f;
	const float Flutter = FMath::Sin(T * 16.0f) * 0.015f + FMath::Sin(T * 9.5f) * 0.010f;

	switch (PatternStage)
	{
	case 0:  return 0.04f;
	case 1:  return 0.38f + Flutter;
	case 2:  return 0.10f + Flutter * 0.5f;
	case 3:  return 0.54f + Flutter;
	case 4:  return 0.14f;
	case 5:  return 1.00f + Flutter;
	case 6:
	default: return FMath::Lerp(0.45f, 0.04f, Alpha);
	}
}
