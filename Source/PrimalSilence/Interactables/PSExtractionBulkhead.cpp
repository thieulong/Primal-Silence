#include "Interactables/PSExtractionBulkhead.h"
#include "Core/PSAudioHelper.h"
#include "Core/PSGameMode.h"
#include "Core/PSMaterialHelper.h"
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

	LeftFrameRibMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("LeftFrameRibMesh"));
	LeftFrameRibMesh->SetupAttachment(SceneRoot);
	LeftFrameRibMesh->SetRelativeLocation(FVector(0.0f, -175.0f, 150.0f));
	LeftFrameRibMesh->SetRelativeScale3D(FVector(0.72f, 0.34f, 3.0f));
	LeftFrameRibMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	RightFrameRibMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RightFrameRibMesh"));
	RightFrameRibMesh->SetupAttachment(SceneRoot);
	RightFrameRibMesh->SetRelativeLocation(FVector(0.0f, 175.0f, 150.0f));
	RightFrameRibMesh->SetRelativeScale3D(FVector(0.72f, 0.34f, 3.0f));
	RightFrameRibMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	LeftButtressRibMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("LeftButtressRibMesh"));
	LeftButtressRibMesh->SetupAttachment(SceneRoot);
	LeftButtressRibMesh->SetRelativeLocation(FVector(-38.0f, -168.0f, 150.0f));
	LeftButtressRibMesh->SetRelativeScale3D(FVector(0.26f, 0.16f, 2.9f));
	LeftButtressRibMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	RightButtressRibMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RightButtressRibMesh"));
	RightButtressRibMesh->SetupAttachment(SceneRoot);
	RightButtressRibMesh->SetRelativeLocation(FVector(-38.0f, 168.0f, 150.0f));
	RightButtressRibMesh->SetRelativeScale3D(FVector(0.26f, 0.16f, 2.9f));
	RightButtressRibMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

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

	ConsoleScreenMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ConsoleScreenMesh"));
	ConsoleScreenMesh->SetupAttachment(SceneRoot);
	ConsoleScreenMesh->SetRelativeLocation(FVector(-118.0f, -155.0f, 132.0f));
	ConsoleScreenMesh->SetRelativeScale3D(FVector(0.06f, 0.44f, 0.34f));
	ConsoleScreenMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	SwitchPropMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SwitchPropMesh"));
	SwitchPropMesh->SetupAttachment(SceneRoot);
	// SM_IndustrialSwitch bounds: Min=(-22.13, -28.47, 59.52), Size=(44.83, 32.71, 66.07), back at +Y=4.24, front at -Y=-28.47.
	// Yaw=-90 deg faces front toward -X (OverrideConsoleMesh front face at X=-117.5); Scale=0.48 -> ~21.5x15.7x31.7 cm, centered at Z=92 below ConsoleScreenMesh.
	SwitchPropMesh->SetRelativeLocation(FVector(-119.0f, -155.0f, 47.6f));
	SwitchPropMesh->SetRelativeRotation(FRotator(0.0f, -90.0f, 0.0f));
	SwitchPropMesh->SetRelativeScale3D(FVector(0.48f));
	SwitchPropMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SwitchPropMesh->SetCanEverAffectNavigation(false);

	OverheadBeaconMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("OverheadBeaconMesh"));
	OverheadBeaconMesh->SetupAttachment(SceneRoot);
	OverheadBeaconMesh->SetRelativeLocation(FVector(-40.0f, 0.0f, 295.0f));
	OverheadBeaconMesh->SetRelativeScale3D(FVector(0.28f, 0.28f, 0.24f));
	OverheadBeaconMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	StatusLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("StatusLight"));
	StatusLight->SetupAttachment(SceneRoot);
	StatusLight->SetRelativeLocation(FVector(-65.0f, 0.0f, 275.0f));
	StatusLight->SetAttenuationRadius(900.0f);
	StatusLight->SetIntensity(6000.0f);
	StatusLight->SetCastShadows(false);

	ConsoleLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("ConsoleLight"));
	ConsoleLight->SetupAttachment(SceneRoot);
	ConsoleLight->SetRelativeLocation(FVector(-135.0f, -155.0f, 138.0f));
	ConsoleLight->SetAttenuationRadius(320.0f);
	ConsoleLight->SetIntensity(1600.0f);
	ConsoleLight->SetCastShadows(false);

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
		LeftFrameRibMesh->SetStaticMesh(CubeMeshAsset.Object);
		RightFrameRibMesh->SetStaticMesh(CubeMeshAsset.Object);
		LeftButtressRibMesh->SetStaticMesh(CubeMeshAsset.Object);
		RightButtressRibMesh->SetStaticMesh(CubeMeshAsset.Object);
		LeftDoorLeafMesh->SetStaticMesh(CubeMeshAsset.Object);
		RightDoorLeafMesh->SetStaticMesh(CubeMeshAsset.Object);
		OverrideConsoleMesh->SetStaticMesh(CubeMeshAsset.Object);
		ConsoleScreenMesh->SetStaticMesh(CubeMeshAsset.Object);
	}

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderMeshAsset(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (CylinderMeshAsset.Succeeded())
	{
		OverheadBeaconMesh->SetStaticMesh(CylinderMeshAsset.Object);
	}
}

void APSExtractionBulkhead::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	EnsureSwitchPropMeshLoaded();

	if (UMaterialInterface* HazardMat = UPSMaterialHelper::LoadMaterial(PSMaterialPaths::HazardStripe))
	{
		if (FrameTopMesh)
		{
			FrameTopMesh->SetMaterial(0, HazardMat);
		}
	}

	if (UMaterialInterface* MetalMat = UPSMaterialHelper::LoadMaterial(PSMaterialPaths::RustedMetal))
	{
		UStaticMeshComponent* MetalMeshes[] = {
			LeftFrameRibMesh, RightFrameRibMesh,
			LeftButtressRibMesh, RightButtressRibMesh,
			LeftDoorLeafMesh, RightDoorLeafMesh,
			OverrideConsoleMesh
		};
		for (UStaticMeshComponent* MeshComp : MetalMeshes)
		{
			if (MeshComp)
			{
				MeshComp->SetMaterial(0, MetalMat);
			}
		}
	}

	if (UMaterialInterface* EmissiveMat = UPSMaterialHelper::LoadMaterial(PSMaterialPaths::EmissiveBeacon))
	{
		if (ConsoleScreenMesh)
		{
			ConsoleScreenMesh->SetMaterial(0, EmissiveMat);
		}
		if (OverheadBeaconMesh)
		{
			OverheadBeaconMesh->SetMaterial(0, EmissiveMat);
		}
	}
}

void APSExtractionBulkhead::BeginPlay()
{
	Super::BeginPlay();

	EnsureSwitchPropMeshLoaded();

	if (FrameTopMesh)
	{
		if (UMaterialInstanceDynamic* FrameMat = UPSMaterialHelper::CreateDynamicMaterial(this, PSMaterialPaths::HazardStripe, FLinearColor(0.95f, 0.75f, 0.18f, 1.0f)))
		{
			FrameTopMesh->SetMaterial(0, FrameMat);
		}
	}
	if (LeftFrameRibMesh)
	{
		if (UMaterialInstanceDynamic* LeftRibMat = UPSMaterialHelper::CreateDynamicMaterial(this, PSMaterialPaths::RustedMetal, FLinearColor(0.14f, 0.15f, 0.17f, 1.0f)))
		{
			LeftFrameRibMesh->SetMaterial(0, LeftRibMat);
		}
	}
	if (RightFrameRibMesh)
	{
		if (UMaterialInstanceDynamic* RightRibMat = UPSMaterialHelper::CreateDynamicMaterial(this, PSMaterialPaths::RustedMetal, FLinearColor(0.14f, 0.15f, 0.17f, 1.0f)))
		{
			RightFrameRibMesh->SetMaterial(0, RightRibMat);
		}
	}
	if (LeftButtressRibMesh)
	{
		if (UMaterialInstanceDynamic* LeftButtressMat = UPSMaterialHelper::CreateDynamicMaterial(this, PSMaterialPaths::RustedMetal, FLinearColor(0.20f, 0.22f, 0.25f, 1.0f)))
		{
			LeftButtressRibMesh->SetMaterial(0, LeftButtressMat);
		}
	}
	if (RightButtressRibMesh)
	{
		if (UMaterialInstanceDynamic* RightButtressMat = UPSMaterialHelper::CreateDynamicMaterial(this, PSMaterialPaths::RustedMetal, FLinearColor(0.20f, 0.22f, 0.25f, 1.0f)))
		{
			RightButtressRibMesh->SetMaterial(0, RightButtressMat);
		}
	}
	if (LeftDoorLeafMesh)
	{
		if (UMaterialInstanceDynamic* LeafMatL = UPSMaterialHelper::CreateDynamicMaterial(this, PSMaterialPaths::RustedMetal, FLinearColor(0.24f, 0.26f, 0.30f, 1.0f)))
		{
			LeftDoorLeafMesh->SetMaterial(0, LeafMatL);
		}
	}
	if (RightDoorLeafMesh)
	{
		if (UMaterialInstanceDynamic* LeafMatR = UPSMaterialHelper::CreateDynamicMaterial(this, PSMaterialPaths::RustedMetal, FLinearColor(0.24f, 0.26f, 0.30f, 1.0f)))
		{
			RightDoorLeafMesh->SetMaterial(0, LeafMatR);
		}
	}
	if (OverrideConsoleMesh)
	{
		if (UMaterialInstanceDynamic* ConsoleMat = UPSMaterialHelper::CreateDynamicMaterial(this, PSMaterialPaths::RustedMetal, FLinearColor(0.16f, 0.18f, 0.20f, 1.0f)))
		{
			OverrideConsoleMesh->SetMaterial(0, ConsoleMat);
		}
	}

	ConsoleScreenMaterial = UPSMaterialHelper::CreateDynamicMaterial(this, PSMaterialPaths::EmissiveBeacon, FLinearColor(1.0f, 0.08f, 0.05f, 1.0f), 3.4f);
	if (ConsoleScreenMesh && ConsoleScreenMaterial)
	{
		ConsoleScreenMesh->SetMaterial(0, ConsoleScreenMaterial);
	}

	OverheadBeaconMaterial = UPSMaterialHelper::CreateDynamicMaterial(this, PSMaterialPaths::EmissiveBeacon, FLinearColor(1.0f, 0.07f, 0.04f, 1.0f), 3.8f);
	if (OverheadBeaconMesh && OverheadBeaconMaterial)
	{
		OverheadBeaconMesh->SetMaterial(0, OverheadBeaconMaterial);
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

	if (bIsOpen)
	{
		SetActorTickEnabled(false);
		return;
	}

	BeaconPulseTime += DeltaTime;

	if (!bIsGrinding)
	{
		// Overhead pulsing red extraction beacon while closed (locked or awaiting override).
		const float SlowPulse = 0.5f + 0.5f * FMath::Sin(BeaconPulseTime * 2.6f);
		if (StatusLight)
		{
			StatusLight->SetIntensity(FMath::Lerp(4200.0f, 6400.0f, SlowPulse));
		}
		if (OverheadBeaconMaterial)
		{
			const float EmissiveScale = FMath::Lerp(2.2f, 4.5f, SlowPulse);
			OverheadBeaconMaterial->SetVectorParameterValue(TEXT("BaseTint"), FLinearColor(1.0f, 0.07f, 0.04f, 1.0f));
			OverheadBeaconMaterial->SetScalarParameterValue(TEXT("EmissiveStrength"), EmissiveScale);
		}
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

	// Urgent flashing bright red on both overhead beacon and status console during 15s hydraulic grind.
	const float FastFlash = 0.5f + 0.5f * FMath::Sin(BeaconPulseTime * 16.0f);
	if (StatusLight)
	{
		StatusLight->SetIntensity(FMath::Lerp(2400.0f, 7200.0f, FastFlash));
	}
	if (ConsoleLight)
	{
		ConsoleLight->SetIntensity(FMath::Lerp(450.0f, 2400.0f, FastFlash));
	}

	const float FlashScale = FMath::Lerp(1.2f, 4.8f, FastFlash);
	const FLinearColor FlashRed(1.0f, 0.06f, 0.03f, 1.0f);
	if (ConsoleScreenMaterial)
	{
		ConsoleScreenMaterial->SetVectorParameterValue(TEXT("BaseTint"), FlashRed);
		ConsoleScreenMaterial->SetScalarParameterValue(TEXT("EmissiveStrength"), FlashScale);
	}
	if (OverheadBeaconMaterial)
	{
		OverheadBeaconMaterial->SetVectorParameterValue(TEXT("BaseTint"), FlashRed);
		OverheadBeaconMaterial->SetScalarParameterValue(TEXT("EmissiveStrength"), FlashScale);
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

void APSExtractionBulkhead::EnsureSwitchPropMeshLoaded()
{
	if (SwitchPropMesh && !SwitchPropMesh->GetStaticMesh())
	{
		if (UStaticMesh* SwitchAsset = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Environment/LabAssets/IndustrialSwitch/SM_IndustrialSwitch.SM_IndustrialSwitch")))
		{
			SwitchPropMesh->SetStaticMesh(SwitchAsset);
		}
	}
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
	FLinearColor ConsoleColor(1.0f, 0.08f, 0.05f, 1.0f);
	float ConsoleEmissiveStrength = 3.4f;
	FLinearColor BeaconColor(1.0f, 0.07f, 0.04f, 1.0f);
	float BeaconEmissiveStrength = 3.8f;
	float BeaconIntensity = 6000.0f;
	float ConsoleIntensity = 1600.0f;

	if (bIsOpen)
	{
		ConsoleColor = FLinearColor(0.08f, 1.0f, 0.25f, 1.0f);
		ConsoleEmissiveStrength = 3.6f;
		BeaconColor = FLinearColor(0.08f, 1.0f, 0.25f, 1.0f);
		BeaconEmissiveStrength = 3.8f;
		BeaconIntensity = 5500.0f;
		ConsoleIntensity = 1800.0f;
	}
	else if (bIsGrinding)
	{
		ConsoleColor = FLinearColor(1.0f, 0.06f, 0.03f, 1.0f);
		ConsoleEmissiveStrength = 4.2f;
		BeaconColor = FLinearColor(1.0f, 0.06f, 0.03f, 1.0f);
		BeaconEmissiveStrength = 4.5f;
		BeaconIntensity = 6500.0f;
		ConsoleIntensity = 2000.0f;
	}
	else if (bBreakersUnlocked)
	{
		// Amber/green ready console while overhead beacon pulses red to anchor extraction landmark.
		ConsoleColor = FLinearColor(0.75f, 1.0f, 0.12f, 1.0f);
		ConsoleEmissiveStrength = 3.2f;
		BeaconColor = FLinearColor(1.0f, 0.08f, 0.04f, 1.0f);
		BeaconEmissiveStrength = 3.8f;
		BeaconIntensity = 6000.0f;
		ConsoleIntensity = 1800.0f;
	}

	if (StatusLight)
	{
		StatusLight->SetLightColor(BeaconColor);
		StatusLight->SetIntensity(BeaconIntensity);
		StatusLight->SetAttenuationRadius(900.0f);
	}

	if (ConsoleLight)
	{
		ConsoleLight->SetLightColor(ConsoleColor);
		ConsoleLight->SetIntensity(ConsoleIntensity);
		ConsoleLight->SetAttenuationRadius(320.0f);
	}

	if (ConsoleScreenMaterial)
	{
		ConsoleScreenMaterial->SetVectorParameterValue(TEXT("BaseTint"), ConsoleColor);
		ConsoleScreenMaterial->SetScalarParameterValue(TEXT("EmissiveStrength"), ConsoleEmissiveStrength);
	}

	if (OverheadBeaconMaterial)
	{
		OverheadBeaconMaterial->SetVectorParameterValue(TEXT("BaseTint"), BeaconColor);
		OverheadBeaconMaterial->SetScalarParameterValue(TEXT("EmissiveStrength"), BeaconEmissiveStrength);
	}

	SetActorTickEnabled(!bIsOpen);
}
