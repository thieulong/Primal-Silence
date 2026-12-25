#include "Interactables/PSBreakerTerminal.h"
#include "Core/PSAudioHelper.h"
#include "Core/PSMaterialHelper.h"
#include "Core/PSTypes.h"
#include "Player/PSPlayerCharacter.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Perception/AISense_Hearing.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

APSBreakerTerminal::APSBreakerTerminal()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);

	CabinetMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CabinetMesh"));
	CabinetMesh->SetupAttachment(SceneRoot);
	CabinetMesh->SetRelativeLocation(FVector(0.0f, 0.0f, 120.0f));
	CabinetMesh->SetRelativeScale3D(FVector(0.45f, 0.85f, 1.35f));
	CabinetMesh->SetCollisionProfileName(TEXT("BlockAll"));

	LeverMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("LeverMesh"));
	LeverMesh->SetupAttachment(CabinetMesh);
	LeverMesh->SetRelativeLocation(FVector(60.0f, 0.0f, 0.0f));
	LeverMesh->SetRelativeRotation(FRotator(-35.0f, 0.0f, 0.0f));
	LeverMesh->SetRelativeScale3D(FVector(0.35f, 0.18f, 0.45f));
	LeverMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	SwitchPropMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SwitchPropMesh"));
	SwitchPropMesh->SetupAttachment(SceneRoot);
	// SM_IndustrialSwitch bounds: Min=(-22.13, -28.47, 59.52), Size=(44.83, 32.71, 66.07), back at +Y=4.24, front at -Y=-28.47.
	// Yaw=+90 deg faces front toward +X (CabinetMesh front face at X=+22.5); Scale=0.50 -> ~22.4x16.4x33.0 cm, centered at Z=122 beside LeverMesh.
	SwitchPropMesh->SetRelativeLocation(FVector(24.1f, 25.0f, 75.7f));
	SwitchPropMesh->SetRelativeRotation(FRotator(0.0f, 90.0f, 0.0f));
	SwitchPropMesh->SetRelativeScale3D(FVector(0.50f));
	SwitchPropMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SwitchPropMesh->SetCanEverAffectNavigation(false);

	IndicatorMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("IndicatorMesh"));
	IndicatorMesh->SetupAttachment(CabinetMesh);
	IndicatorMesh->SetRelativeLocation(FVector(55.0f, 0.0f, 45.0f));
	IndicatorMesh->SetRelativeScale3D(FVector(0.18f, 0.25f, 0.15f));
	IndicatorMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	BeaconHousingMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BeaconHousingMesh"));
	BeaconHousingMesh->SetupAttachment(SceneRoot);
	BeaconHousingMesh->SetRelativeLocation(FVector(0.0f, 0.0f, 212.0f));
	BeaconHousingMesh->SetRelativeScale3D(FVector(0.36f, 0.72f, 0.50f));
	BeaconHousingMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	StatusLightBarMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("StatusLightBarMesh"));
	StatusLightBarMesh->SetupAttachment(SceneRoot);
	StatusLightBarMesh->SetRelativeLocation(FVector(18.0f, 0.0f, 224.0f));
	StatusLightBarMesh->SetRelativeScale3D(FVector(0.12f, 0.78f, 0.18f));
	StatusLightBarMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	BeaconCapMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BeaconCapMesh"));
	BeaconCapMesh->SetupAttachment(SceneRoot);
	BeaconCapMesh->SetRelativeLocation(FVector(0.0f, 0.0f, 248.0f));
	BeaconCapMesh->SetRelativeScale3D(FVector(0.22f, 0.22f, 0.24f));
	BeaconCapMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	IndicatorLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("IndicatorLight"));
	IndicatorLight->SetupAttachment(SceneRoot);
	IndicatorLight->SetRelativeLocation(FVector(48.0f, 0.0f, 245.0f));
	IndicatorLight->SetAttenuationRadius(600.0f);
	IndicatorLight->SetIntensity(0.0f);
	IndicatorLight->SetCastShadows(false);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMeshAsset(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (CubeMeshAsset.Succeeded())
	{
		CabinetMesh->SetStaticMesh(CubeMeshAsset.Object);
		LeverMesh->SetStaticMesh(CubeMeshAsset.Object);
		IndicatorMesh->SetStaticMesh(CubeMeshAsset.Object);
		BeaconHousingMesh->SetStaticMesh(CubeMeshAsset.Object);
		StatusLightBarMesh->SetStaticMesh(CubeMeshAsset.Object);
	}

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderMeshAsset(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (CylinderMeshAsset.Succeeded())
	{
		BeaconCapMesh->SetStaticMesh(CylinderMeshAsset.Object);
	}
}

void APSBreakerTerminal::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	EnsureSwitchPropMeshLoaded();

	if (UMaterialInterface* MetalMat = UPSMaterialHelper::LoadMaterial(PSMaterialPaths::RustedMetal))
	{
		if (CabinetMesh)
		{
			CabinetMesh->SetMaterial(0, MetalMat);
		}
		if (BeaconHousingMesh)
		{
			BeaconHousingMesh->SetMaterial(0, MetalMat);
		}
	}

	if (UMaterialInterface* HazardMat = UPSMaterialHelper::LoadMaterial(PSMaterialPaths::HazardStripe))
	{
		if (LeverMesh)
		{
			LeverMesh->SetMaterial(0, HazardMat);
		}
	}

	if (UMaterialInterface* EmissiveMat = UPSMaterialHelper::LoadMaterial(PSMaterialPaths::EmissiveBeacon))
	{
		if (IndicatorMesh)
		{
			IndicatorMesh->SetMaterial(0, EmissiveMat);
		}
		if (StatusLightBarMesh)
		{
			StatusLightBarMesh->SetMaterial(0, EmissiveMat);
		}
		if (BeaconCapMesh)
		{
			BeaconCapMesh->SetMaterial(0, EmissiveMat);
		}
	}
}

void APSBreakerTerminal::BeginPlay()
{
	Super::BeginPlay();

	EnsureSwitchPropMeshLoaded();

	if (CabinetMesh)
	{
		if (UMaterialInstanceDynamic* CabMat = UPSMaterialHelper::CreateDynamicMaterial(this, PSMaterialPaths::RustedMetal, FLinearColor(0.18f, 0.20f, 0.22f, 1.0f)))
		{
			CabinetMesh->SetMaterial(0, CabMat);
		}
	}
	if (LeverMesh)
	{
		if (UMaterialInstanceDynamic* LeverMat = UPSMaterialHelper::CreateDynamicMaterial(this, PSMaterialPaths::HazardStripe, FLinearColor(0.85f, 0.62f, 0.12f, 1.0f)))
		{
			LeverMesh->SetMaterial(0, LeverMat);
		}
	}
	if (BeaconHousingMesh)
	{
		if (UMaterialInstanceDynamic* HousingMat = UPSMaterialHelper::CreateDynamicMaterial(this, PSMaterialPaths::RustedMetal, FLinearColor(0.12f, 0.13f, 0.15f, 1.0f)))
		{
			BeaconHousingMesh->SetMaterial(0, HousingMat);
		}
	}

	IndicatorMaterial = UPSMaterialHelper::CreateDynamicMaterial(this, PSMaterialPaths::EmissiveBeacon, FLinearColor(0.07f, 0.075f, 0.08f, 1.0f), 0.05f);
	if (IndicatorMesh && IndicatorMaterial)
	{
		IndicatorMesh->SetMaterial(0, IndicatorMaterial);
	}

	StatusBarMaterial = UPSMaterialHelper::CreateDynamicMaterial(this, PSMaterialPaths::EmissiveBeacon, FLinearColor(0.07f, 0.075f, 0.08f, 1.0f), 0.05f);
	if (StatusLightBarMesh && StatusBarMaterial)
	{
		StatusLightBarMesh->SetMaterial(0, StatusBarMaterial);
	}

	BeaconCapMaterial = UPSMaterialHelper::CreateDynamicMaterial(this, PSMaterialPaths::EmissiveBeacon, FLinearColor(0.07f, 0.075f, 0.08f, 1.0f), 0.05f);
	if (BeaconCapMesh && BeaconCapMaterial)
	{
		BeaconCapMesh->SetMaterial(0, BeaconCapMaterial);
	}

	UpdateVisualState();
}

void APSBreakerTerminal::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (!bIsActiveThisRun || bIsPowered)
	{
		SetActorTickEnabled(false);
		return;
	}

	BeaconPulseTime += DeltaTime;
	const float PulseWave = 0.5f + 0.5f * FMath::Sin(BeaconPulseTime * 3.8f);

	if (IndicatorLight)
	{
		IndicatorLight->SetIntensity(FMath::Lerp(2800.0f, 4400.0f, PulseWave));
	}

	const float EmissiveScale = FMath::Lerp(2.0f, 4.0f, PulseWave);
	const FLinearColor PulsedTint(1.0f, 0.25f, 0.04f, 1.0f);
	UMaterialInstanceDynamic* GlowMats[] = { IndicatorMaterial, StatusBarMaterial, BeaconCapMaterial };
	for (UMaterialInstanceDynamic* GlowMat : GlowMats)
	{
		if (GlowMat)
		{
			GlowMat->SetVectorParameterValue(TEXT("BaseTint"), PulsedTint);
			GlowMat->SetScalarParameterValue(TEXT("EmissiveStrength"), EmissiveScale);
		}
	}
}

void APSBreakerTerminal::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(SustainedNoiseTimerHandle);
	}
	Super::EndPlay(EndPlayReason);
}

void APSBreakerTerminal::SetActiveThisRun(bool bNewActive)
{
	bIsActiveThisRun = bNewActive;
	if (!bIsActiveThisRun)
	{
		bIsPowered = false;
	}
	UpdateVisualState();
}

void APSBreakerTerminal::OnInteract(AActor* Interactor)
{
	if (!bIsActiveThisRun || bIsPowered)
	{
		return;
	}

	bIsPowered = true;
	LastInteractor = Interactor;
	SustainedNoiseElapsed = 0.0f;

	UpdateVisualState();

	if (UWorld* World = GetWorld())
	{
		UPSAudioHelper::PlaySpatialSound(
			World,
			PSAudioPaths::SFX_Breaker_ClunkHum,
			GetActorLocation(),
			1.0f,
			1.0f);

		UAISense_Hearing::ReportNoiseEvent(
			World,
			GetActorLocation(),
			ResetNoiseLoudness,
			Interactor ? Interactor : this,
			ResetNoiseMaxRange,
			PSNoiseTags::BreakerReset);

		APSPlayerCharacter* PlayerChar = Cast<APSPlayerCharacter>(Interactor);
		if (!PlayerChar)
		{
			PlayerChar = Cast<APSPlayerCharacter>(UGameplayStatics::GetPlayerCharacter(World, 0));
		}
		if (PlayerChar)
		{
			PlayerChar->RecordNoiseDebugPing(GetActorLocation(), PSNoiseTags::BreakerReset, ResetNoiseLoudness);
		}

		World->GetTimerManager().SetTimer(
			SustainedNoiseTimerHandle,
			this,
			&APSBreakerTerminal::EmitSustainedResetNoise,
			SustainedNoiseInterval,
			true);
	}

	OnBreakerPowered.Broadcast(this);
}

FText APSBreakerTerminal::GetInteractPrompt() const
{
	if (!bIsActiveThisRun)
	{
		return FText::FromString(TEXT("Breaker Terminal (Offline / Bypassed)"));
	}

	if (bIsPowered)
	{
		return FText::FromString(TEXT("Breaker Online"));
	}

	return FText::FromString(TEXT("[E] Reset Electrical Breaker"));
}

void APSBreakerTerminal::EmitSustainedResetNoise()
{
	SustainedNoiseElapsed += SustainedNoiseInterval;
	if (UWorld* World = GetWorld())
	{
		const float PulseLoudness = ResetNoiseLoudness * 0.8f;
		UAISense_Hearing::ReportNoiseEvent(
			World,
			GetActorLocation(),
			PulseLoudness,
			LastInteractor.IsValid() ? LastInteractor.Get() : this,
			ResetNoiseMaxRange * 0.85f,
			PSNoiseTags::BreakerReset);

		APSPlayerCharacter* PlayerChar = Cast<APSPlayerCharacter>(LastInteractor.Get());
		if (!PlayerChar)
		{
			PlayerChar = Cast<APSPlayerCharacter>(UGameplayStatics::GetPlayerCharacter(World, 0));
		}
		if (PlayerChar)
		{
			PlayerChar->RecordNoiseDebugPing(GetActorLocation(), PSNoiseTags::BreakerReset, PulseLoudness);
		}

		if (SustainedNoiseElapsed >= SustainedNoiseDuration)
		{
			World->GetTimerManager().ClearTimer(SustainedNoiseTimerHandle);
		}
	}
}

void APSBreakerTerminal::EnsureSwitchPropMeshLoaded()
{
	if (SwitchPropMesh && !SwitchPropMesh->GetStaticMesh())
	{
		if (UStaticMesh* SwitchAsset = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Environment/LabAssets/IndustrialSwitch/SM_IndustrialSwitch.SM_IndustrialSwitch")))
		{
			SwitchPropMesh->SetStaticMesh(SwitchAsset);
		}
	}
}

void APSBreakerTerminal::UpdateVisualState()
{
	FLinearColor LightColor = FLinearColor(0.07f, 0.075f, 0.08f, 1.0f);
	float EmissiveStrength = 0.05f;
	float LightIntensity = 0.0f;
	bool bShouldPulse = false;

	if (bIsActiveThisRun)
	{
		if (bIsPowered)
		{
			LightColor = FLinearColor(0.08f, 1.0f, 0.25f, 1.0f);
			EmissiveStrength = 3.2f;
			LightIntensity = 3500.0f;
		}
		else
		{
			LightColor = FLinearColor(1.0f, 0.25f, 0.04f, 1.0f);
			EmissiveStrength = 3.5f;
			LightIntensity = 4000.0f;
			bShouldPulse = true;
		}
	}

	if (IndicatorLight)
	{
		IndicatorLight->SetLightColor(LightColor);
		IndicatorLight->SetIntensity(LightIntensity);
		IndicatorLight->SetAttenuationRadius(600.0f);
	}

	UMaterialInstanceDynamic* GlowMats[] = { IndicatorMaterial, StatusBarMaterial, BeaconCapMaterial };
	for (UMaterialInstanceDynamic* GlowMat : GlowMats)
	{
		if (GlowMat)
		{
			GlowMat->SetVectorParameterValue(TEXT("BaseTint"), LightColor);
			GlowMat->SetScalarParameterValue(TEXT("EmissiveStrength"), EmissiveStrength);
		}
	}

	if (LeverMesh)
	{
		LeverMesh->SetRelativeRotation(bIsPowered ? FRotator(35.0f, 0.0f, 0.0f) : FRotator(-35.0f, 0.0f, 0.0f));
	}

	BeaconPulseTime = 0.0f;
	SetActorTickEnabled(bShouldPulse);
}
