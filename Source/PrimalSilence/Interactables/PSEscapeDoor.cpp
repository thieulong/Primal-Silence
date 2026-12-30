#include "Interactables/PSEscapeDoor.h"

#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/PSAudioHelper.h"
#include "Core/PSGameMode.h"
#include "Core/PSMaterialHelper.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Player/PSPlayerCharacter.h"
#include "UObject/ConstructorHelpers.h"

APSEscapeDoor::APSEscapeDoor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);

	// Sleek sci-fi steel header spanning 340 cm width at Z = 382 cm (CanEverAffectNavigation = false)
	FrameTopMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FrameTopMesh"));
	FrameTopMesh->SetupAttachment(SceneRoot);
	FrameTopMesh->SetRelativeLocation(FVector(0.0f, 0.0f, 382.0f));
	FrameTopMesh->SetRelativeScale3D(FVector(0.42f, 3.44f, 0.36f));
	FrameTopMesh->SetCollisionProfileName(TEXT("BlockAll"));
	FrameTopMesh->SetCanEverAffectNavigation(false);

	LeftFrameMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("LeftFrameMesh"));
	LeftFrameMesh->SetupAttachment(SceneRoot);
	LeftFrameMesh->SetRelativeLocation(FVector(0.0f, -155.0f, 182.0f));
	LeftFrameMesh->SetRelativeScale3D(FVector(0.42f, 0.34f, 3.64f));
	LeftFrameMesh->SetCollisionProfileName(TEXT("BlockAll"));
	LeftFrameMesh->SetCanEverAffectNavigation(false);

	RightFrameMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RightFrameMesh"));
	RightFrameMesh->SetupAttachment(SceneRoot);
	RightFrameMesh->SetRelativeLocation(FVector(0.0f, 155.0f, 182.0f));
	RightFrameMesh->SetRelativeScale3D(FVector(0.42f, 0.34f, 3.64f));
	RightFrameMesh->SetCollisionProfileName(TEXT("BlockAll"));
	RightFrameMesh->SetCanEverAffectNavigation(false);

	// Twin reinforced sliding sci-fi bulkhead panels (meet cleanly at Y=0)
	LeftDoorPanelMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("LeftDoorPanelMesh"));
	LeftDoorPanelMesh->SetupAttachment(SceneRoot);
	LeftDoorPanelMesh->SetRelativeLocation(FVector(0.0f, ClosedLeftPanelY, 182.0f));
	LeftDoorPanelMesh->SetRelativeScale3D(FVector(0.18f, 1.38f, 3.64f));
	LeftDoorPanelMesh->SetCollisionProfileName(TEXT("BlockAll"));
	LeftDoorPanelMesh->SetCanEverAffectNavigation(false);

	RightDoorPanelMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RightDoorPanelMesh"));
	RightDoorPanelMesh->SetupAttachment(SceneRoot);
	RightDoorPanelMesh->SetRelativeLocation(FVector(0.0f, ClosedRightPanelY, 182.0f));
	RightDoorPanelMesh->SetRelativeScale3D(FVector(0.18f, 1.38f, 3.64f));
	RightDoorPanelMesh->SetCollisionProfileName(TEXT("BlockAll"));
	RightDoorPanelMesh->SetCanEverAffectNavigation(false);

	// Glowing overhead status light strip (amber/red locked -> emerald green unlocked)
	StatusLightStripMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("StatusLightStripMesh"));
	StatusLightStripMesh->SetupAttachment(SceneRoot);
	StatusLightStripMesh->SetRelativeLocation(FVector(22.5f, 0.0f, 376.0f));
	StatusLightStripMesh->SetRelativeScale3D(FVector(0.04f, 2.76f, 0.09f));
	StatusLightStripMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	StatusLightStripMesh->SetCanEverAffectNavigation(false);
	StatusLightStripMesh->SetCastShadow(false);

	// Wall-mounted security keycard reader pad on right jamb
	KeycardReaderMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("KeycardReaderMesh"));
	KeycardReaderMesh->SetupAttachment(SceneRoot);
	KeycardReaderMesh->SetRelativeLocation(FVector(23.5f, 148.0f, 134.0f));
	KeycardReaderMesh->SetRelativeScale3D(FVector(0.06f, 0.16f, 0.28f));
	KeycardReaderMesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	KeycardReaderMesh->SetCollisionResponseToAllChannels(ECR_Ignore);
	KeycardReaderMesh->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	KeycardReaderMesh->SetCanEverAffectNavigation(false);

	// Localized status accent light in front of header strip
	StatusLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("StatusLight"));
	StatusLight->SetupAttachment(SceneRoot);
	StatusLight->SetRelativeLocation(FVector(46.0f, 0.0f, 355.0f));
	StatusLight->SetIntensityUnits(ELightUnits::Candelas);
	StatusLight->SetIntensity(3.4f);
	StatusLight->SetLightColor(FLinearColor(1.0f, 0.22f, 0.08f));
	StatusLight->SetAttenuationRadius(420.0f);
	StatusLight->SetCastShadows(false);
	StatusLight->SetCanEverAffectNavigation(false);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMeshAsset(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (CubeMeshAsset.Succeeded())
	{
		UStaticMesh* Cube = CubeMeshAsset.Object;
		FrameTopMesh->SetStaticMesh(Cube);
		LeftFrameMesh->SetStaticMesh(Cube);
		RightFrameMesh->SetStaticMesh(Cube);
		LeftDoorPanelMesh->SetStaticMesh(Cube);
		RightDoorPanelMesh->SetStaticMesh(Cube);
		StatusLightStripMesh->SetStaticMesh(Cube);
		KeycardReaderMesh->SetStaticMesh(Cube);
	}
}

void APSEscapeDoor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	ApplyDoorMaterials();
	UpdateStatusVisuals(false);
}

void APSEscapeDoor::BeginPlay()
{
	Super::BeginPlay();
	ApplyDoorMaterials();
	UpdateStatusVisuals(false);
}

void APSEscapeDoor::ApplyDoorMaterials()
{
	if (UMaterialInterface* FrameMat = UPSMaterialHelper::LoadMaterial(PSMaterialPaths::DarkLabWall))
	{
		if (FrameTopMesh) FrameTopMesh->SetMaterial(0, FrameMat);
		if (LeftFrameMesh) LeftFrameMesh->SetMaterial(0, FrameMat);
		if (RightFrameMesh) RightFrameMesh->SetMaterial(0, FrameMat);
	}

	if (UMaterialInterface* PanelMat = UPSMaterialHelper::LoadMaterial(PSMaterialPaths::RustedMetal))
	{
		if (LeftDoorPanelMesh) LeftDoorPanelMesh->SetMaterial(0, PanelMat);
		if (RightDoorPanelMesh) RightDoorPanelMesh->SetMaterial(0, PanelMat);
	}

	if (!StatusStripMaterial)
	{
		StatusStripMaterial = UPSMaterialHelper::CreateDynamicMaterial(
			this, PSMaterialPaths::EmissiveBeacon, FLinearColor(1.0f, 0.24f, 0.06f), 8.0f);
	}
	if (StatusStripMaterial && StatusLightStripMesh)
	{
		StatusLightStripMesh->SetMaterial(0, StatusStripMaterial);
	}

	if (!ReaderPadMaterial)
	{
		ReaderPadMaterial = UPSMaterialHelper::CreateDynamicMaterial(
			this, PSMaterialPaths::EmissiveBeacon, FLinearColor(1.0f, 0.24f, 0.06f), 4.5f);
	}
	if (ReaderPadMaterial && KeycardReaderMesh)
	{
		KeycardReaderMesh->SetMaterial(0, ReaderPadMaterial);
	}
}

void APSEscapeDoor::UpdateStatusVisuals(bool bLockedFlash)
{
	const FLinearColor Color = bIsUnlocked
		? FLinearColor(0.06f, 1.0f, 0.34f)        // Emerald green (unlocked)
		: (bLockedFlash
			? FLinearColor(1.0f, 0.04f, 0.02f)    // Bright red flash on denied access
			: FLinearColor(1.0f, 0.26f, 0.06f));  // Amber-red (locked)

	const float Emissive = bIsUnlocked ? 9.5f : (bLockedFlash ? 16.0f : 7.0f);

	if (StatusStripMaterial)
	{
		StatusStripMaterial->SetVectorParameterValue(TEXT("BaseTint"), Color);
		StatusStripMaterial->SetVectorParameterValue(TEXT("EmissiveColor"), Color);
		StatusStripMaterial->SetScalarParameterValue(TEXT("EmissiveStrength"), Emissive);
	}
	if (ReaderPadMaterial)
	{
		ReaderPadMaterial->SetVectorParameterValue(TEXT("BaseTint"), Color);
		ReaderPadMaterial->SetVectorParameterValue(TEXT("EmissiveColor"), Color);
		ReaderPadMaterial->SetScalarParameterValue(TEXT("EmissiveStrength"), Emissive * 0.65f);
	}
	if (StatusLight)
	{
		StatusLight->SetLightColor(Color);
		StatusLight->SetIntensity(bIsUnlocked ? 4.6f : (bLockedFlash ? 6.2f : 3.4f));
	}
}

void APSEscapeDoor::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	bool bKeepTicking = false;

	if (LockedFlashTimer > 0.0f)
	{
		LockedFlashTimer -= DeltaTime;
		if (LockedFlashTimer <= 0.0f)
		{
			LockedFlashTimer = 0.0f;
			UpdateStatusVisuals(false);
		}
		else
		{
			bKeepTicking = true;
		}
	}

	if (bIsSlidingOpen)
	{
		CurrentSlideOffset = FMath::Min(SlideOpenDistance, CurrentSlideOffset + SlideSpeed * DeltaTime);
		if (LeftDoorPanelMesh)
		{
			LeftDoorPanelMesh->SetRelativeLocation(FVector(0.0f, ClosedLeftPanelY - CurrentSlideOffset, 182.0f));
		}
		if (RightDoorPanelMesh)
		{
			RightDoorPanelMesh->SetRelativeLocation(FVector(0.0f, ClosedRightPanelY + CurrentSlideOffset, 182.0f));
		}

		if (CurrentSlideOffset < SlideOpenDistance - KINDA_SMALL_NUMBER)
		{
			bKeepTicking = true;
		}
		else
		{
			bIsSlidingOpen = false;
		}
	}

	if (!bKeepTicking)
	{
		SetActorTickEnabled(false);
	}
}

FText APSEscapeDoor::GetInteractPrompt() const
{
	if (bIsUnlocked)
	{
		return FText::GetEmpty();
	}

	if (const APSPlayerCharacter* PlayerChar = Cast<APSPlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0)))
	{
		if (PlayerChar->HasAccessCard())
		{
			return FText::FromString(TEXT("[I] Unlock Escape Door (Use Access Card)"));
		}
	}

	return FText::FromString(TEXT("[I] Open Escape Door"));
}

void APSEscapeDoor::OnInteract(AActor* Interactor)
{
	if (bIsUnlocked)
	{
		return;
	}

	APSPlayerCharacter* PlayerChar = Cast<APSPlayerCharacter>(Interactor);
	if (!PlayerChar)
	{
		PlayerChar = Cast<APSPlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0));
	}

	if (PlayerChar && PlayerChar->HasAccessCard())
	{
		UnlockDoor(PlayerChar);
		return;
	}

	// Locked without access card: error buzz SFX, red flash, notify GameMode to spawn distant access card
	UPSAudioHelper::PlayAccessErrorAudio(this, GetActorLocation(), 1.05f, 1.0f);
	LockedFlashTimer = 0.65f;
	UpdateStatusVisuals(true);
	SetActorTickEnabled(true);

	if (APSGameMode* GM = Cast<APSGameMode>(UGameplayStatics::GetGameMode(this)))
	{
		GM->OnEscapeDoorInteractedLocked(this, PlayerChar ? static_cast<AActor*>(PlayerChar) : Interactor);
	}
}

void APSEscapeDoor::UnlockDoor(AActor* Escaper)
{
	if (bIsUnlocked)
	{
		return;
	}

	bIsUnlocked = true;
	bIsSlidingOpen = true;
	LockedFlashTimer = 0.0f;
	UpdateStatusVisuals(false);
	SetActorTickEnabled(true);

	if (LeftDoorPanelMesh)
	{
		LeftDoorPanelMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	if (RightDoorPanelMesh)
	{
		RightDoorPanelMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}

	UPSAudioHelper::PlayAccessGrantedAudio(this, GetActorLocation(), 1.10f, 1.0f);
	UPSAudioHelper::PlayHeavyMetalDoorAudio(this, GetActorLocation(), 1.20f, 1.0f);

	if (APSGameMode* GM = Cast<APSGameMode>(UGameplayStatics::GetGameMode(this)))
	{
		GM->OnEscapeDoorUnlocked(Escaper);
	}

	UE_LOG(LogTemp, Log, TEXT("PSEscapeDoor: UNLOCKED with Security Access Card by %s!"),
		Escaper ? *Escaper->GetName() : TEXT("Unknown"));
}
