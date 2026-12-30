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
	PrimaryActorTick.bStartWithTickEnabled = true;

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

	// Wall-mounted OMNY Card Reader assembly on right jamb (X=+29, Y=+155, Z=112)
	// SM_OMNYCardReader local bounds: Min=(-62,-70,60), Max=(62,43.73,283), Front face normal = local +Y, Rear mount = local -Y.
	// Yaw = -90 deg maps local +Y -> +X (facing outward toward player), local -Y -> -X (rear mount flush against jamb), local +X -> -Y (left-to-right).
	CardReaderRoot = CreateDefaultSubobject<USceneComponent>(TEXT("CardReaderRoot"));
	CardReaderRoot->SetupAttachment(SceneRoot);
	CardReaderRoot->SetRelativeLocation(FVector(29.0f, 155.0f, 112.0f));
	CardReaderRoot->SetRelativeRotation(FRotator(0.0f, -90.0f, 0.0f));
	CardReaderRoot->SetRelativeScale3D(FVector(0.17f, 0.17f, 0.17f));

	KeycardReaderMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("KeycardReaderMesh"));
	KeycardReaderMesh->SetupAttachment(CardReaderRoot);
	KeycardReaderMesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	KeycardReaderMesh->SetCollisionResponseToAllChannels(ECR_Ignore);
	KeycardReaderMesh->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	KeycardReaderMesh->SetCanEverAffectNavigation(false);

	OMNYUpperHousingMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("OMNYUpperHousingMesh"));
	OMNYUpperHousingMesh->SetupAttachment(CardReaderRoot);
	OMNYUpperHousingMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	OMNYUpperHousingMesh->SetCanEverAffectNavigation(false);

	OMNYBezelMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("OMNYBezelMesh"));
	OMNYBezelMesh->SetupAttachment(CardReaderRoot);
	OMNYBezelMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	OMNYBezelMesh->SetCanEverAffectNavigation(false);

	OMNYScreenMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("OMNYScreenMesh"));
	OMNYScreenMesh->SetupAttachment(CardReaderRoot);
	OMNYScreenMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	OMNYScreenMesh->SetCanEverAffectNavigation(false);

	// Glowing top indicator light bar on the OMNY Card Reader (Red = Access Required, Green = Access Granted)
	OMNYIndicatorBarMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("OMNYIndicatorBarMesh"));
	OMNYIndicatorBarMesh->SetupAttachment(CardReaderRoot);
	OMNYIndicatorBarMesh->SetRelativeLocation(FVector(0.0f, 38.0f, 267.0f));
	OMNYIndicatorBarMesh->SetRelativeScale3D(FVector(0.62f, 0.14f, 0.14f));
	OMNYIndicatorBarMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	OMNYIndicatorBarMesh->SetCanEverAffectNavigation(false);
	OMNYIndicatorBarMesh->SetCastShadow(false);

	ReaderIndicatorLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("ReaderIndicatorLight"));
	ReaderIndicatorLight->SetupAttachment(SceneRoot);
	ReaderIndicatorLight->SetRelativeLocation(FVector(42.0f, 155.0f, 158.0f));
	ReaderIndicatorLight->SetIntensityUnits(ELightUnits::Candelas);
	ReaderIndicatorLight->SetIntensity(1.6f);
	ReaderIndicatorLight->SetLightColor(FLinearColor(1.0f, 0.06f, 0.04f));
	ReaderIndicatorLight->SetAttenuationRadius(160.0f);
	ReaderIndicatorLight->SetCastShadows(false);
	ReaderIndicatorLight->SetCanEverAffectNavigation(false);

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
		OMNYIndicatorBarMesh->SetStaticMesh(Cube);
	}

	// Load imported OMNY Card Reader sub-meshes cleanly (with cube fallback if asset missing)
	static ConstructorHelpers::FObjectFinder<UStaticMesh> OMNYBodyFinder(TEXT("/Game/Assets/Lab/CardReader/OMNYcard_reader/StaticMeshes/OMNY_Main_Body.OMNY_Main_Body"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> OMNYUpperFinder(TEXT("/Game/Assets/Lab/CardReader/OMNYcard_reader/StaticMeshes/Upper_Metal_Housing.Upper_Metal_Housing"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> OMNYBezelFinder(TEXT("/Game/Assets/Lab/CardReader/OMNYcard_reader/StaticMeshes/Front_Bezel.Front_Bezel"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> OMNYScreenFinder(TEXT("/Game/Assets/Lab/CardReader/OMNYcard_reader/StaticMeshes/Recessed_Screen.Recessed_Screen"));
	if (OMNYBodyFinder.Succeeded())
	{
		KeycardReaderMesh->SetStaticMesh(OMNYBodyFinder.Object);
		if (OMNYUpperFinder.Succeeded()) OMNYUpperHousingMesh->SetStaticMesh(OMNYUpperFinder.Object);
		if (OMNYBezelFinder.Succeeded()) OMNYBezelMesh->SetStaticMesh(OMNYBezelFinder.Object);
		if (OMNYScreenFinder.Succeeded()) OMNYScreenMesh->SetStaticMesh(OMNYScreenFinder.Object);
	}
	else if (CubeMeshAsset.Succeeded())
	{
		CardReaderRoot->SetRelativeScale3D(FVector(1.0f, 1.0f, 1.0f));
		KeycardReaderMesh->SetStaticMesh(CubeMeshAsset.Object);
		KeycardReaderMesh->SetRelativeScale3D(FVector(0.16f, 0.06f, 0.28f));
	}
}

void APSEscapeDoor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	ResolveCardReaderMeshes();
	ApplyDoorMaterials();
	UpdateStatusVisuals(false);
}

void APSEscapeDoor::BeginPlay()
{
	Super::BeginPlay();
	ResolveCardReaderMeshes();
	ApplyDoorMaterials();
	UpdateStatusVisuals(false);
}

void APSEscapeDoor::ResolveCardReaderMeshes()
{
	if (!KeycardReaderMesh || !CardReaderRoot)
	{
		return;
	}

	auto TryLoadMesh = [](const TCHAR* AssetPath) -> UStaticMesh*
	{
		return Cast<UStaticMesh>(StaticLoadObject(UStaticMesh::StaticClass(), nullptr, AssetPath, nullptr, LOAD_Quiet | LOAD_NoWarn));
	};

	// Prefer unified imported OMNYcard reader static mesh if present in /Game/Props/CardReader/
	UStaticMesh* UnifiedReaderMesh = TryLoadMesh(TEXT("/Game/Props/CardReader/SM_OMNYCardReader.SM_OMNYCardReader"));
	if (!UnifiedReaderMesh)
	{
		UnifiedReaderMesh = TryLoadMesh(TEXT("/Game/Props/CardReader/OMNYcard_reader.OMNYcard_reader"));
	}

	if (UnifiedReaderMesh)
	{
		KeycardReaderMesh->SetStaticMesh(UnifiedReaderMesh);
		KeycardReaderMesh->SetRelativeLocation(FVector::ZeroVector);
		KeycardReaderMesh->SetRelativeRotation(FRotator::ZeroRotator);
		KeycardReaderMesh->SetRelativeScale3D(FVector::OneVector);

		if (OMNYUpperHousingMesh) { OMNYUpperHousingMesh->SetVisibility(false); }
		if (OMNYBezelMesh) { OMNYBezelMesh->SetVisibility(false); }
		if (OMNYScreenMesh) { OMNYScreenMesh->SetVisibility(false); }

		// Auto-scale cleanly to a realistic ~38 cm tall wall-mounted card reader based on imported bounds.
		// SM_OMNYCardReader front screen/bezel faces local +Y (Rear Mount at local -Y), so Yaw = -90 deg faces local +Y outward (+X toward player)!
		const FBoxSphereBounds LocalBounds = UnifiedReaderMesh->GetBounds();
		const float MeshHeight = FMath::Max(1.0f, LocalBounds.BoxExtent.Z * 2.0f);
		const float UniformScale = FMath::Clamp(38.0f / MeshHeight, 0.05f, 2.5f);
		// RightFrameMesh front face is at X = +21.0 cm; offset CardReaderRoot so rear mount sits cleanly against jamb and front face protrudes outward (+X)
		const float RearDepthCm = FMath::Max(0.0f, -(LocalBounds.Origin.Y - LocalBounds.BoxExtent.Y)) * UniformScale;
		const float MountX = 21.0f + FMath::Clamp(RearDepthCm * 0.72f, 4.0f, 10.0f);
		CardReaderRoot->SetRelativeLocation(FVector(MountX, 155.0f, 112.0f));
		CardReaderRoot->SetRelativeRotation(FRotator(0.0f, -90.0f, 0.0f));
		CardReaderRoot->SetRelativeScale3D(FVector(UniformScale));

		if (OMNYIndicatorBarMesh)
		{
			const float TopZ = LocalBounds.Origin.Z + LocalBounds.BoxExtent.Z * 0.88f;
			const float FrontY = LocalBounds.Origin.Y + LocalBounds.BoxExtent.Y * 0.98f;
			const float WidthScale = FMath::Clamp((LocalBounds.BoxExtent.X * 1.05f) / 100.0f, 0.08f, 0.80f);
			const float ThinScale = FMath::Clamp(2.0f / (100.0f * UniformScale), 0.02f, 0.25f);
			OMNYIndicatorBarMesh->SetRelativeLocation(FVector(0.0f, FrontY, TopZ));
			OMNYIndicatorBarMesh->SetRelativeScale3D(FVector(WidthScale, ThinScale, ThinScale));
		}
	}
}

void APSEscapeDoor::ApplyDoorMaterials()
{
	if (UMaterialInterface* FrameMat = UPSMaterialHelper::LoadMaterial(PSMaterialPaths::DarkLabWall))
	{
		if (FrameTopMesh) FrameTopMesh->SetMaterial(0, FrameMat);
		if (LeftFrameMesh) LeftFrameMesh->SetMaterial(0, FrameMat);
		if (RightFrameMesh) RightFrameMesh->SetMaterial(0, FrameMat);
	}

	// Milestone 18C: Dark weathered sci-fi heavy steel panels (replaces mottled beige placeholder)
	UMaterialInstanceDynamic* DarkSteelPanelMat = UPSMaterialHelper::CreateDynamicMaterial(
		this, PSMaterialPaths::DarkLabWall, FLinearColor(0.038f, 0.044f, 0.054f), 0.0f);
	if (DarkSteelPanelMat)
	{
		DarkSteelPanelMat->SetScalarParameterValue(TEXT("Metallic"), 0.78f);
		DarkSteelPanelMat->SetScalarParameterValue(TEXT("Roughness"), 0.42f);
		if (LeftDoorPanelMesh) LeftDoorPanelMesh->SetMaterial(0, DarkSteelPanelMat);
		if (RightDoorPanelMesh) RightDoorPanelMesh->SetMaterial(0, DarkSteelPanelMat);
	}
	else if (UMaterialInterface* FallbackSteel = UPSMaterialHelper::LoadMaterial(PSMaterialPaths::DarkLabWall))
	{
		if (LeftDoorPanelMesh) LeftDoorPanelMesh->SetMaterial(0, FallbackSteel);
		if (RightDoorPanelMesh) RightDoorPanelMesh->SetMaterial(0, FallbackSteel);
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
			this, PSMaterialPaths::EmissiveBeacon, FLinearColor(1.0f, 0.06f, 0.04f), 9.0f);
	}
	if (ReaderPadMaterial && OMNYIndicatorBarMesh)
	{
		OMNYIndicatorBarMesh->SetMaterial(0, ReaderPadMaterial);
	}
}

void APSEscapeDoor::UpdateStatusVisuals(bool bLockedFlash)
{
	// Solid RED by default while locked/idle; switches to glowing GREEN ONLY when unlocked via Access Card swipe!
	const bool bShowGreen = bIsUnlocked;
	const FLinearColor Color = bShowGreen
		? FLinearColor(0.06f, 1.0f, 0.34f)        // Glowing emerald green (Unlocked via Access Card swipe)
		: (bLockedFlash
			? FLinearColor(1.0f, 0.02f, 0.02f)    // Bright crimson flash on denied access
			: FLinearColor(1.0f, 0.06f, 0.04f));  // Solid crisp red (Locked / Idle)

	const float Emissive = bShowGreen ? 11.0f : (bLockedFlash ? 18.0f : 8.5f);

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
		ReaderPadMaterial->SetScalarParameterValue(TEXT("EmissiveStrength"), Emissive * 1.15f);
	}
	if (ReaderIndicatorLight)
	{
		ReaderIndicatorLight->SetLightColor(Color);
		ReaderIndicatorLight->SetIntensity(bShowGreen ? 2.4f : (bLockedFlash ? 3.2f : 1.6f));
		ReaderIndicatorLight->SetAttenuationRadius(160.0f);
	}
	if (StatusLight)
	{
		StatusLight->SetLightColor(Color);
		StatusLight->SetIntensity(bShowGreen ? 4.6f : (bLockedFlash ? 6.2f : 3.4f));
	}
}

void APSEscapeDoor::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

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
			// Crisp bright-RED denied-access blink (~6 Hz) while LockedFlashTimer is active
			const bool bBlinkHigh = (FMath::FloorToInt(LockedFlashTimer * 6.5f) % 2) == 0;
			UpdateStatusVisuals(bBlinkHigh);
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

		if (CurrentSlideOffset >= SlideOpenDistance - KINDA_SMALL_NUMBER)
		{
			bIsSlidingOpen = false;
		}
	}

	if (bPendingEscapeNotify)
	{
		EscapeTriggerDelayTimer -= DeltaTime;
		if (EscapeTriggerDelayTimer <= 0.0f)
		{
			bPendingEscapeNotify = false;
			if (APSGameMode* GM = Cast<APSGameMode>(UGameplayStatics::GetGameMode(this)))
			{
				GM->OnEscapeDoorUnlocked(PendingEscaper.Get());
			}
		}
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
			return FText::FromString(TEXT("[R] Unlock Escape Door (Swipe Access Card)"));
		}
	}

	return FText::FromString(TEXT("[R] Open Escape Door"));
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
		UnlockAndOpen(PlayerChar);
		return;
	}

	// Locked without access card: error buzz SFX, bright RED blink, notify GameMode to spawn distant access card
	UPSAudioHelper::PlayAccessErrorAudio(this, GetActorLocation(), 1.05f, 1.0f);
	LockedFlashTimer = 0.92f;
	UpdateStatusVisuals(true);
	SetActorTickEnabled(true);

	if (APSGameMode* GM = Cast<APSGameMode>(UGameplayStatics::GetGameMode(this)))
	{
		GM->OnEscapeDoorInteractedLocked(this, PlayerChar ? static_cast<AActor*>(PlayerChar) : Interactor);
	}
}

void APSEscapeDoor::UnlockAndOpen(AActor* Escaper)
{
	UnlockDoor(Escaper);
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

	// Let the Exit Door smoothly animate open (~2.1s) so the exterior beyond becomes visible before victory triggers
	bPendingEscapeNotify = true;
	EscapeTriggerDelayTimer = 2.1f;
	PendingEscaper = Escaper;

	UE_LOG(LogTemp, Log, TEXT("PSEscapeDoor: UNLOCKED with Security Access Card by %s — sliding open!"),
		Escaper ? *Escaper->GetName() : TEXT("Unknown"));
}
