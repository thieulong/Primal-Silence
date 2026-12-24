#include "Interactables/PSExtractionBulkhead.h"
#include "Core/PSAudioHelper.h"
#include "Core/PSGameMode.h"
#include "Core/PSTypes.h"
#include "Player/PSPlayerCharacter.h"
#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Perception/AISense_Hearing.h"
#include "UObject/ConstructorHelpers.h"

APSExtractionBulkhead::APSExtractionBulkhead()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);

	FrameTopMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FrameTopMesh"));
	FrameTopMesh->SetupAttachment(SceneRoot);
	FrameTopMesh->SetRelativeLocation(FVector(0.0f, 0.0f, 300.0f));
	FrameTopMesh->SetRelativeScale3D(FVector(0.65f, 3.6f, 0.40f));

	LeftDoorLeafMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("LeftDoorLeafMesh"));
	LeftDoorLeafMesh->SetupAttachment(SceneRoot);
	LeftDoorLeafMesh->SetRelativeLocation(FVector(0.0f, -80.0f, 145.0f));
	LeftDoorLeafMesh->SetRelativeScale3D(FVector(0.45f, 1.6f, 2.9f));
	LeftDoorLeafMesh->SetCollisionProfileName(TEXT("BlockAll"));

	RightDoorLeafMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RightDoorLeafMesh"));
	RightDoorLeafMesh->SetupAttachment(SceneRoot);
	RightDoorLeafMesh->SetRelativeLocation(FVector(0.0f, 80.0f, 145.0f));
	RightDoorLeafMesh->SetRelativeScale3D(FVector(0.45f, 1.6f, 2.9f));
	RightDoorLeafMesh->SetCollisionProfileName(TEXT("BlockAll"));

	OverrideConsoleMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("OverrideConsoleMesh"));
	OverrideConsoleMesh->SetupAttachment(SceneRoot);
	OverrideConsoleMesh->SetRelativeLocation(FVector(-95.0f, -155.0f, 105.0f));
	OverrideConsoleMesh->SetRelativeScale3D(FVector(0.45f, 0.55f, 1.15f));
	OverrideConsoleMesh->SetCollisionProfileName(TEXT("BlockAll"));

	StatusLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("StatusLight"));
	StatusLight->SetupAttachment(SceneRoot);
	StatusLight->SetRelativeLocation(FVector(-65.0f, 0.0f, 275.0f));
	StatusLight->SetAttenuationRadius(600.0f);
	StatusLight->SetIntensity(2400.0f);

	ExtractionTriggerVolume = CreateDefaultSubobject<UBoxComponent>(TEXT("ExtractionTriggerVolume"));
	ExtractionTriggerVolume->SetupAttachment(SceneRoot);
	ExtractionTriggerVolume->SetRelativeLocation(FVector(140.0f, 0.0f, 140.0f));
	ExtractionTriggerVolume->SetBoxExtent(FVector(130.0f, 160.0f, 140.0f));
	ExtractionTriggerVolume->SetCollisionProfileName(TEXT("Trigger"));
	ExtractionTriggerVolume->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ExtractionTriggerVolume->SetGenerateOverlapEvents(true);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMeshAsset(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (CubeMeshAsset.Succeeded())
	{
		FrameTopMesh->SetStaticMesh(CubeMeshAsset.Object);
		LeftDoorLeafMesh->SetStaticMesh(CubeMeshAsset.Object);
		RightDoorLeafMesh->SetStaticMesh(CubeMeshAsset.Object);
		OverrideConsoleMesh->SetStaticMesh(CubeMeshAsset.Object);
	}
}

void APSExtractionBulkhead::BeginPlay()
{
	Super::BeginPlay();

	if (UMaterialInstanceDynamic* LeafMatL = LeftDoorLeafMesh->CreateAndSetMaterialInstanceDynamic(0))
	{
		LeafMatL->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.20f, 0.22f, 0.25f, 1.0f));
	}
	if (UMaterialInstanceDynamic* LeafMatR = RightDoorLeafMesh->CreateAndSetMaterialInstanceDynamic(0))
	{
		LeafMatR->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.20f, 0.22f, 0.25f, 1.0f));
	}
	if (UMaterialInstanceDynamic* ConsoleMat = OverrideConsoleMesh->CreateAndSetMaterialInstanceDynamic(0))
	{
		ConsoleMat->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.60f, 0.42f, 0.08f, 1.0f));
	}

	if (ExtractionTriggerVolume)
	{
		ExtractionTriggerVolume->OnComponentBeginOverlap.AddDynamic(this, &APSExtractionBulkhead::HandleExtractionOverlap);
	}

	UpdateVisuals();
}

void APSExtractionBulkhead::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (!bIsGrinding)
	{
		SetActorTickEnabled(false);
		return;
	}

	GrindTimeRemaining = FMath::Max(0.0f, GrindTimeRemaining - DeltaTime);
	NextGrindNoiseTimer -= DeltaTime;

	// Subtle hydraulic shudder + gradual crack-open progress while grinding.
	const float Progress = 1.0f - (GrindTimeRemaining / FMath::Max(0.1f, GrindDuration));
	const float Shudder = FMath::Sin(Progress * 120.0f) * 2.5f;
	const float PartialSlide = Progress * 35.0f;

	if (LeftDoorLeafMesh)
	{
		LeftDoorLeafMesh->SetRelativeLocation(FVector(Shudder, -80.0f - PartialSlide, 145.0f));
	}
	if (RightDoorLeafMesh)
	{
		RightDoorLeafMesh->SetRelativeLocation(FVector(-Shudder, 80.0f + PartialSlide, 145.0f));
	}

	if (StatusLight)
	{
		const float Pulse = 1600.0f + (FMath::Sin(Progress * 45.0f) * 1200.0f);
		StatusLight->SetIntensity(Pulse);
	}

	if (NextGrindNoiseTimer <= 0.0f)
	{
		NextGrindNoiseTimer = GrindNoiseInterval;
		if (UWorld* World = GetWorld())
		{
			UAISense_Hearing::ReportNoiseEvent(
				World,
				GetActorLocation(),
				GrindNoiseLoudness,
				GrindInstigator.IsValid() ? GrindInstigator.Get() : this,
				GrindNoiseMaxRange,
				PSNoiseTags::ExtractionGrind);

			APSPlayerCharacter* PlayerChar = Cast<APSPlayerCharacter>(GrindInstigator.Get());
			if (!PlayerChar)
			{
				PlayerChar = Cast<APSPlayerCharacter>(UGameplayStatics::GetPlayerCharacter(World, 0));
			}
			if (PlayerChar)
			{
				PlayerChar->RecordNoiseDebugPing(GetActorLocation(), PSNoiseTags::ExtractionGrind, GrindNoiseLoudness);
			}
		}
	}

	if (GrindTimeRemaining <= 0.0f)
	{
		CompleteBulkheadOpen();
	}
}

void APSExtractionBulkhead::SetBreakersUnlocked(bool bUnlocked)
{
	bBreakersUnlocked = bUnlocked;
	UpdateVisuals();
}

void APSExtractionBulkhead::OnInteract(AActor* Interactor)
{
	if (!bBreakersUnlocked || bIsGrinding || bIsOpen)
	{
		return;
	}

	bIsGrinding = true;
	GrindTimeRemaining = GrindDuration;
	NextGrindNoiseTimer = GrindNoiseInterval;
	GrindInstigator = Interactor;

	SetActorTickEnabled(true);
	UpdateVisuals();

	if (UWorld* World = GetWorld())
	{
		UPSAudioHelper::PlaySpatialSound(
			World,
			PSAudioPaths::SFX_Extraction_Grind15s,
			GetActorLocation(),
			1.0f,
			1.0f);

		UAISense_Hearing::ReportNoiseEvent(
			World,
			GetActorLocation(),
			GrindNoiseLoudness,
			Interactor ? Interactor : this,
			GrindNoiseMaxRange,
			PSNoiseTags::ExtractionGrind);

		APSPlayerCharacter* PlayerChar = Cast<APSPlayerCharacter>(Interactor);
		if (!PlayerChar)
		{
			PlayerChar = Cast<APSPlayerCharacter>(UGameplayStatics::GetPlayerCharacter(World, 0));
		}
		if (PlayerChar)
		{
			PlayerChar->RecordNoiseDebugPing(GetActorLocation(), PSNoiseTags::ExtractionGrind, GrindNoiseLoudness);
		}
	}
}

FText APSExtractionBulkhead::GetInteractPrompt() const
{
	if (!bBreakersUnlocked)
	{
		return FText::FromString(TEXT("Extraction Bulkhead Locked — Restore Sector B Breakers"));
	}

	if (bIsGrinding)
	{
		const int32 SecondsLeft = FMath::CeilToInt(GrindTimeRemaining);
		return FText::FromString(FString::Printf(TEXT("Hydraulic Override Cycling... %ds"), SecondsLeft));
	}

	if (bIsOpen)
	{
		return FText::FromString(TEXT("Bulkhead Open — Proceed to Extraction"));
	}

	return FText::FromString(TEXT("[E] Pull Hydraulic Extraction Override (15s LOUD)"));
}

void APSExtractionBulkhead::CompleteBulkheadOpen()
{
	bIsGrinding = false;
	bIsOpen = true;
	SetActorTickEnabled(false);

	if (LeftDoorLeafMesh)
	{
		LeftDoorLeafMesh->SetRelativeLocation(FVector(0.0f, -210.0f, 145.0f));
		LeftDoorLeafMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	if (RightDoorLeafMesh)
	{
		RightDoorLeafMesh->SetRelativeLocation(FVector(0.0f, 210.0f, 145.0f));
		RightDoorLeafMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}

	if (ExtractionTriggerVolume)
	{
		ExtractionTriggerVolume->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	}

	if (UWorld* World = GetWorld())
	{
		UPSAudioHelper::PlaySpatialSound(
			World,
			PSAudioPaths::SFX_Extraction_Open,
			GetActorLocation(),
			1.0f,
			1.0f);
	}

	UpdateVisuals();
}

void APSExtractionBulkhead::HandleExtractionOverlap(
	UPrimitiveComponent* OverlappedComponent,
	AActor* OtherActor,
	UPrimitiveComponent* OtherComp,
	int32 OtherBodyIndex,
	bool bFromSweep,
	const FHitResult& SweepResult)
{
	if (!bIsOpen || bExtractionNotified)
	{
		return;
	}

	if (!Cast<APSPlayerCharacter>(OtherActor))
	{
		return;
	}

	bExtractionNotified = true;

	if (UWorld* World = GetWorld())
	{
		if (APSGameMode* GameMode = Cast<APSGameMode>(World->GetAuthGameMode()))
		{
			GameMode->NotifyPlayerExtracted();
		}
	}
}

void APSExtractionBulkhead::UpdateVisuals()
{
	if (!StatusLight)
	{
		return;
	}

	if (bIsOpen)
	{
		StatusLight->SetLightColor(FLinearColor(0.10f, 0.95f, 0.25f, 1.0f));
		StatusLight->SetIntensity(3200.0f);
	}
	else if (bIsGrinding)
	{
		StatusLight->SetLightColor(FLinearColor(1.0f, 0.45f, 0.05f, 1.0f));
		StatusLight->SetIntensity(2600.0f);
	}
	else if (bBreakersUnlocked)
	{
		StatusLight->SetLightColor(FLinearColor(1.0f, 0.78f, 0.10f, 1.0f));
		StatusLight->SetIntensity(2200.0f);
	}
	else
	{
		StatusLight->SetLightColor(FLinearColor(0.95f, 0.10f, 0.08f, 1.0f));
		StatusLight->SetIntensity(1800.0f);
	}
}
