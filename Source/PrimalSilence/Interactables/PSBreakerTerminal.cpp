#include "Interactables/PSBreakerTerminal.h"
#include "Core/PSAudioHelper.h"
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
	PrimaryActorTick.bCanEverTick = false;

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

	IndicatorMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("IndicatorMesh"));
	IndicatorMesh->SetupAttachment(CabinetMesh);
	IndicatorMesh->SetRelativeLocation(FVector(55.0f, 0.0f, 45.0f));
	IndicatorMesh->SetRelativeScale3D(FVector(0.18f, 0.25f, 0.15f));
	IndicatorMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	IndicatorLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("IndicatorLight"));
	IndicatorLight->SetupAttachment(SceneRoot);
	IndicatorLight->SetRelativeLocation(FVector(50.0f, 0.0f, 185.0f));
	IndicatorLight->SetAttenuationRadius(350.0f);
	IndicatorLight->SetIntensity(1200.0f);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMeshAsset(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (CubeMeshAsset.Succeeded())
	{
		CabinetMesh->SetStaticMesh(CubeMeshAsset.Object);
		LeverMesh->SetStaticMesh(CubeMeshAsset.Object);
		IndicatorMesh->SetStaticMesh(CubeMeshAsset.Object);
	}
}

void APSBreakerTerminal::BeginPlay()
{
	Super::BeginPlay();

	if (UMaterialInstanceDynamic* CabMat = CabinetMesh->CreateAndSetMaterialInstanceDynamic(0))
	{
		CabMat->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.16f, 0.18f, 0.20f, 1.0f));
	}
	if (UMaterialInstanceDynamic* LeverMat = LeverMesh->CreateAndSetMaterialInstanceDynamic(0))
	{
		LeverMat->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.75f, 0.55f, 0.10f, 1.0f));
	}

	UpdateVisualState();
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

void APSBreakerTerminal::UpdateVisualState()
{
	FLinearColor StatusColor = FLinearColor(0.08f, 0.08f, 0.08f, 1.0f);
	float LightIntensity = 0.0f;

	if (bIsActiveThisRun)
	{
		if (bIsPowered)
		{
			StatusColor = FLinearColor(0.10f, 0.90f, 0.25f, 1.0f);
			LightIntensity = 1800.0f;
		}
		else
		{
			StatusColor = FLinearColor(0.95f, 0.28f, 0.05f, 1.0f);
			LightIntensity = 1600.0f;
		}
	}

	if (IndicatorLight)
	{
		IndicatorLight->SetLightColor(StatusColor);
		IndicatorLight->SetIntensity(LightIntensity);
	}

	if (IndicatorMesh)
	{
		if (UMaterialInstanceDynamic* IndMat = IndicatorMesh->CreateAndSetMaterialInstanceDynamic(0))
		{
			IndMat->SetVectorParameterValue(TEXT("Color"), StatusColor);
		}
	}

	if (LeverMesh)
	{
		LeverMesh->SetRelativeRotation(bIsPowered ? FRotator(35.0f, 0.0f, 0.0f) : FRotator(-35.0f, 0.0f, 0.0f));
	}
}
