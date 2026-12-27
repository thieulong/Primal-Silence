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

	// Desynchronize multiple lights organically from world position when no explicit offset is set
	if (FMath::IsNearlyZero(FlickerPhaseOffset))
	{
		const FVector Loc = GetActorLocation();
		FlickerPhaseOffset = FMath::Fmod(FMath::Abs(Loc.X * 0.013f + Loc.Y * 0.019f + Loc.Z * 0.031f), 17.3f);
	}

	ElapsedTime = FlickerPhaseOffset;
	// Stagger initial dip within 1.0 - 3.2 s so players immediately notice flickering corridors
	NextDipTime = ElapsedTime + 1.0f + FMath::Fmod(FlickerPhaseOffset * 0.73f, 2.2f);
	bInDipSequence = false;
	DipElapsed = 0.0f;
	DipDuration = 0.0f;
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

	// FlickeringCeiling: unmistakable organic horror fluorescent buzz + sharp dips down to 12%-25%
	// with rapid double-stutters every 2.5-6.0 s
	if (!CeilingLight)
	{
		return;
	}

	const float T = ElapsedTime;
	const float BuzzA = FMath::Sin(T * 21.7f) * 0.045f;
	const float BuzzB = FMath::Sin(T * 53.3f + 1.3f) * 0.035f;
	const float VoltageSag = FMath::Sin(T * 4.7f + 0.6f) * 0.055f;
	float Scale = FMath::Clamp(0.96f + BuzzA + BuzzB + VoltageSag, 0.80f, 1.06f);

	if (bInDipSequence)
	{
		DipElapsed += DeltaTime;
		if (DipElapsed >= DipDuration)
		{
			bInDipSequence = false;
		}
		else if (DipElapsed < StutterFirstDropEnd)
		{
			// Sharp first fluorescent drop into 12%-25% range
			const float MicroChatter = (FMath::Sin(T * 92.0f) > 0.45f) ? 0.04f : 0.0f;
			Scale = FMath::Clamp(DipTargetScale + MicroChatter, 0.12f, 0.25f);
		}
		else if (DipElapsed < StutterFlashEnd)
		{
			// Brief erratic flash-back between the double-stutter drops
			Scale = 0.84f + 0.08f * FMath::Sin(T * 64.0f);
		}
		else
		{
			// Second sharp drop (double-stutter) with rapid tail recovery
			const float TailStart = DipDuration - 0.055f;
			if (DipElapsed < TailStart)
			{
				const float DeepScale = FMath::Clamp(DipTargetScale * 0.90f, 0.12f, 0.25f);
				const float MicroChatter = (FMath::Sin(T * 108.0f + 0.9f) > 0.55f) ? 0.05f : 0.0f;
				Scale = FMath::Clamp(DeepScale + MicroChatter, 0.12f, 0.25f);
			}
			else
			{
				const float Alpha = FMath::Clamp((DipElapsed - TailStart) / 0.055f, 0.0f, 1.0f);
				Scale = FMath::Lerp(DipTargetScale, 0.96f, Alpha);
			}
		}
	}
	else if (T >= NextDipTime)
	{
		const float Hash1 = FMath::Frac(FMath::Sin(T * 12.9898f + FlickerPhaseOffset) * 43758.5453f);
		const float Hash2 = FMath::Frac(FMath::Sin(T * 78.233f + FlickerPhaseOffset * 1.91f) * 19341.731f);
		const float Hash3 = FMath::Frac(FMath::Sin(T * 39.425f + FlickerPhaseOffset * 3.17f) * 28417.193f);

		bInDipSequence = true;
		DipElapsed = 0.0f;
		// Sharp dip target strictly in 12%-25% intensity
		DipTargetScale = 0.12f + Hash1 * 0.13f;
		// Organic double-stutter timing (~0.38 - 0.62 s total)
		StutterFirstDropEnd = 0.10f + Hash2 * 0.07f;
		StutterFlashEnd = StutterFirstDropEnd + 0.055f + Hash3 * 0.040f;
		DipDuration = StutterFlashEnd + 0.16f + Hash1 * 0.14f + 0.055f;
		// Next double-stutter dip every 2.5 - 6.0 s
		NextDipTime = T + DipDuration + 2.5f + Hash2 * 3.5f;
		Scale = DipTargetScale;
	}

	CeilingLight->SetIntensity(BaseIntensity * Scale);
}
