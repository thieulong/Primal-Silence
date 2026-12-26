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
	NextDipTime = ElapsedTime + 1.8f + FMath::Fmod(FlickerPhaseOffset * 1.37f, 3.2f);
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

	// FlickeringCeiling: organic multi-frequency fluorescent buzz + occasional brief dip/stutter
	if (!CeilingLight)
	{
		return;
	}

	const float T = ElapsedTime;
	const float BuzzA = FMath::Sin(T * 17.3f) * 0.05f;
	const float BuzzB = FMath::Sin(T * 43.7f + 1.1f) * 0.04f;
	const float SlowDrift = FMath::Sin(T * 3.1f + 0.4f) * 0.06f;
	float Scale = FMath::Clamp(0.95f + BuzzA + BuzzB + SlowDrift, 0.72f, 1.06f);

	if (DipRemaining > 0.0f)
	{
		DipRemaining -= DeltaTime;
		// Rapid stutter inside the dip window
		const float Stutter = (FMath::Sin(T * 68.0f) > 0.15f) ? DipTargetScale : FMath::Min(0.75f, DipTargetScale + 0.38f);
		Scale = Stutter;
	}
	else if (T >= NextDipTime)
	{
		const float Hash = FMath::Frac(FMath::Sin(T * 12.9898f + FlickerPhaseOffset) * 43758.5453f);
		DipRemaining = 0.09f + Hash * 0.24f;
		DipTargetScale = 0.12f + FMath::Frac(Hash * 7.13f) * 0.26f;
		NextDipTime = T + 2.4f + FMath::Frac(Hash * 3.71f) * 4.8f;
	}

	CeilingLight->SetIntensity(BaseIntensity * Scale);
}
