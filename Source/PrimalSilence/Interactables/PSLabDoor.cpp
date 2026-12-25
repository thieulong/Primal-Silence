#include "Interactables/PSLabDoor.h"

#include "Components/StaticMeshComponent.h"
#include "Core/PSAudioHelper.h"
#include "Core/PSMaterialHelper.h"
#include "Core/PSTypes.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Perception/AISense_Hearing.h"
#include "Player/PSPlayerCharacter.h"
#include "UObject/ConstructorHelpers.h"

APSLabDoor::APSLabDoor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);

	// Steel doorframe for 210 cm doorway with 385 cm clear height
	FrameTopMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FrameTopMesh"));
	FrameTopMesh->SetupAttachment(SceneRoot);
	FrameTopMesh->SetRelativeLocation(FVector(0.0f, 0.0f, 395.0f));
	FrameTopMesh->SetRelativeScale3D(FVector(0.36f, 2.20f, 0.20f));
	FrameTopMesh->SetCollisionProfileName(TEXT("BlockAll"));

	HingeJambMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("HingeJambMesh"));
	HingeJambMesh->SetupAttachment(SceneRoot);
	HingeJambMesh->SetRelativeLocation(FVector(0.0f, -104.0f, 192.5f));
	HingeJambMesh->SetRelativeScale3D(FVector(0.36f, 0.10f, 3.85f));
	HingeJambMesh->SetCollisionProfileName(TEXT("BlockAll"));

	StrikeJambMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("StrikeJambMesh"));
	StrikeJambMesh->SetupAttachment(SceneRoot);
	StrikeJambMesh->SetRelativeLocation(FVector(0.0f, 104.0f, 192.5f));
	StrikeJambMesh->SetRelativeScale3D(FVector(0.36f, 0.10f, 3.85f));
	StrikeJambMesh->SetCollisionProfileName(TEXT("BlockAll"));

	// Hinged pivot anchored on the inner edge of HingeJambMesh
	DoorHingePivot = CreateDefaultSubobject<USceneComponent>(TEXT("DoorHingePivot"));
	DoorHingePivot->SetupAttachment(SceneRoot);
	DoorHingePivot->SetRelativeLocation(FVector(0.0f, -99.0f, 0.0f));

	// Upgraded 3D Lab Door Leaf (SM_LabDoor, fallback SM_DoubleDoorsRusted)
	DoorLeafVisualMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("DoorLeafVisualMesh"));
	DoorLeafVisualMesh->SetupAttachment(DoorHingePivot);
	DoorLeafVisualMesh->SetCollisionProfileName(TEXT("BlockAll"));
	DoorLeafVisualMesh->SetVisibility(false);
	DoorLeafVisualMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	DoorLeafVisualMesh->SetCanEverAffectNavigation(false);

	// Industrial door leaf: 198 cm wide (Y = [0..198] in pivot space) x 383 cm tall (Z = [1..384])
	// Segmented around a 44 cm wide x 106 cm tall vertical vision slit at Y = [122..166], Z = [128..234]
	LeafBottomPanel = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("LeafBottomPanel"));
	LeafBottomPanel->SetupAttachment(DoorHingePivot);
	LeafBottomPanel->SetRelativeLocation(FVector(0.0f, 99.0f, 64.5f));
	LeafBottomPanel->SetRelativeScale3D(FVector(0.14f, 1.98f, 1.27f));
	LeafBottomPanel->SetCollisionProfileName(TEXT("BlockAll"));
	LeafBottomPanel->SetCanEverAffectNavigation(false);

	LeafTopPanel = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("LeafTopPanel"));
	LeafTopPanel->SetupAttachment(DoorHingePivot);
	LeafTopPanel->SetRelativeLocation(FVector(0.0f, 99.0f, 309.0f));
	LeafTopPanel->SetRelativeScale3D(FVector(0.14f, 1.98f, 1.50f));
	LeafTopPanel->SetCollisionProfileName(TEXT("BlockAll"));
	LeafTopPanel->SetCanEverAffectNavigation(false);

	LeafHingeSidePanel = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("LeafHingeSidePanel"));
	LeafHingeSidePanel->SetupAttachment(DoorHingePivot);
	LeafHingeSidePanel->SetRelativeLocation(FVector(0.0f, 61.0f, 181.0f));
	LeafHingeSidePanel->SetRelativeScale3D(FVector(0.14f, 1.22f, 1.06f));
	LeafHingeSidePanel->SetCollisionProfileName(TEXT("BlockAll"));
	LeafHingeSidePanel->SetCanEverAffectNavigation(false);

	LeafLatchSidePanel = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("LeafLatchSidePanel"));
	LeafLatchSidePanel->SetupAttachment(DoorHingePivot);
	LeafLatchSidePanel->SetRelativeLocation(FVector(0.0f, 182.0f, 181.0f));
	LeafLatchSidePanel->SetRelativeScale3D(FVector(0.14f, 0.32f, 1.06f));
	LeafLatchSidePanel->SetCollisionProfileName(TEXT("BlockAll"));
	LeafLatchSidePanel->SetCanEverAffectNavigation(false);

	// Small eye-level glass vision slit (NoCollision so sightlines pass cleanly through the slit)
	VisionSlitGlassMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("VisionSlitGlassMesh"));
	VisionSlitGlassMesh->SetupAttachment(DoorHingePivot);
	VisionSlitGlassMesh->SetRelativeLocation(FVector(0.0f, 144.0f, 181.0f));
	VisionSlitGlassMesh->SetRelativeScale3D(FVector(0.04f, 0.44f, 1.06f));
	VisionSlitGlassMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	VisionSlitGlassMesh->SetCastShadow(false);
	VisionSlitGlassMesh->SetCanEverAffectNavigation(false);

	// Industrial lever/push handles on both faces of the door leaf
	FrontHandleMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FrontHandleMesh"));
	FrontHandleMesh->SetupAttachment(DoorHingePivot);
	FrontHandleMesh->SetRelativeLocation(FVector(10.0f, 178.0f, 114.0f));
	FrontHandleMesh->SetRelativeScale3D(FVector(0.06f, 0.24f, 0.08f));
	FrontHandleMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FrontHandleMesh->SetCanEverAffectNavigation(false);

	BackHandleMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BackHandleMesh"));
	BackHandleMesh->SetupAttachment(DoorHingePivot);
	BackHandleMesh->SetRelativeLocation(FVector(-10.0f, 178.0f, 114.0f));
	BackHandleMesh->SetRelativeScale3D(FVector(0.06f, 0.24f, 0.08f));
	BackHandleMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	BackHandleMesh->SetCanEverAffectNavigation(false);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMeshAsset(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (CubeMeshAsset.Succeeded())
	{
		UStaticMesh* Cube = CubeMeshAsset.Object;
		FrameTopMesh->SetStaticMesh(Cube);
		HingeJambMesh->SetStaticMesh(Cube);
		StrikeJambMesh->SetStaticMesh(Cube);
		LeafBottomPanel->SetStaticMesh(Cube);
		LeafTopPanel->SetStaticMesh(Cube);
		LeafHingeSidePanel->SetStaticMesh(Cube);
		LeafLatchSidePanel->SetStaticMesh(Cube);
		VisionSlitGlassMesh->SetStaticMesh(Cube);
		FrontHandleMesh->SetStaticMesh(Cube);
		BackHandleMesh->SetStaticMesh(Cube);
	}

	// Prefer imported SM_LabDoor (fallback SM_DoubleDoorsRusted), scaled cleanly to 198 x 383 cm inside 385 cm doorway
	static ConstructorHelpers::FObjectFinder<UStaticMesh> LabDoorMeshAsset(TEXT("/Game/Environment/LabAssets/LabDoor/SM_LabDoor.SM_LabDoor"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> FallbackDoorMeshAsset(TEXT("/Game/Environment/LabAssets/DoubleDoorsRusted/SM_DoubleDoorsRusted.SM_DoubleDoorsRusted"));

	UStaticMesh* CustomDoorMesh = nullptr;
	bool bIsPrimaryLabDoor = false;
	if (LabDoorMeshAsset.Succeeded())
	{
		CustomDoorMesh = LabDoorMeshAsset.Object;
		bIsPrimaryLabDoor = true;
	}
	else if (FallbackDoorMeshAsset.Succeeded())
	{
		CustomDoorMesh = FallbackDoorMeshAsset.Object;
	}

	if (CustomDoorMesh && DoorLeafVisualMesh)
	{
		const FBox Bounds = CustomDoorMesh->GetBoundingBox();
		const FVector Size = Bounds.GetSize();

		DoorLeafVisualMesh->SetStaticMesh(CustomDoorMesh);
		DoorLeafVisualMesh->SetVisibility(true);
		DoorLeafVisualMesh->SetCollisionProfileName(TEXT("BlockAll"));
		DoorLeafVisualMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);

		if (bIsPrimaryLabDoor)
		{
			// SM_LabDoor local axes: X=width (~103.57cm), -Y=height (~187.54cm, Y=[-187.54..0]), Z=thickness (~15.22cm)
			// Map local +X -> Pivot +Y (width 198cm), local +Y -> Pivot -Z (height 383cm), local +Z -> Pivot -X (thickness)
			const float ScaleX = (Size.X > 1.0f) ? (198.0f / Size.X) : 1.91f;
			const float ScaleY = (Size.Y > 1.0f) ? (383.0f / Size.Y) : 2.04f;
			const float ScaleZ = 1.15f;
			const FRotator LeafRot = FMatrix(
				FVector(0.0f, 1.0f, 0.0f),
				FVector(0.0f, 0.0f, -1.0f),
				FVector(-1.0f, 0.0f, 0.0f),
				FVector::ZeroVector).Rotator();

			DoorLeafVisualMesh->SetRelativeRotation(LeafRot);
			DoorLeafVisualMesh->SetRelativeScale3D(FVector(ScaleX, ScaleY, ScaleZ));
			DoorLeafVisualMesh->SetRelativeLocation(FVector(0.0f, 99.0f, 1.0f));
		}
		else
		{
			// SM_DoubleDoorsRusted local axes: X=width (~335.19cm), Y=thickness (~22.10cm), Z=height (~347.67cm, MinZ~1.15)
			const float ScaleX = (Size.X > 1.0f) ? (198.0f / Size.X) : 0.59f;
			const float ScaleY = 0.85f;
			const float ScaleZ = (Size.Z > 1.0f) ? (383.0f / Size.Z) : 1.10f;
			DoorLeafVisualMesh->SetRelativeRotation(FRotator(0.0f, 90.0f, 0.0f));
			DoorLeafVisualMesh->SetRelativeScale3D(FVector(ScaleX, ScaleY, ScaleZ));
			DoorLeafVisualMesh->SetRelativeLocation(FVector(0.0f, 99.0f, 1.0f - (Bounds.Min.Z * ScaleZ)));
		}

		// Hide legacy primitive leaf cubes so zero Z-fighting or clipping occurs
		UStaticMeshComponent* LegacyLeafParts[] = {
			LeafBottomPanel, LeafTopPanel, LeafHingeSidePanel, LeafLatchSidePanel,
			VisionSlitGlassMesh, FrontHandleMesh, BackHandleMesh
		};
		for (UStaticMeshComponent* Part : LegacyLeafParts)
		{
			if (Part)
			{
				Part->SetVisibility(false);
				Part->SetHiddenInGame(true);
				Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			}
		}
	}
}

void APSLabDoor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	ApplyDoorMaterials();
	CurrentYawAngle = bIsOpen ? (OpenSwingAngle * SwingDirection) : 0.0f;
	UpdateDoorRotation();
}

void APSLabDoor::BeginPlay()
{
	Super::BeginPlay();
	ApplyDoorMaterials();
	CurrentYawAngle = bIsOpen ? (OpenSwingAngle * SwingDirection) : 0.0f;
	UpdateDoorRotation();
}

void APSLabDoor::ApplyDoorMaterials()
{
	if (UMaterialInstanceDynamic* FrameMat = UPSMaterialHelper::CreateDynamicMaterial(this, PSMaterialPaths::RustedMetal, FLinearColor(0.14f, 0.15f, 0.17f, 1.0f), 0.0f))
	{
		if (FrameTopMesh) FrameTopMesh->SetMaterial(0, FrameMat);
		if (HingeJambMesh) HingeJambMesh->SetMaterial(0, FrameMat);
		if (StrikeJambMesh) StrikeJambMesh->SetMaterial(0, FrameMat);
	}

	if (UMaterialInstanceDynamic* LeafMat = UPSMaterialHelper::CreateDynamicMaterial(this, PSMaterialPaths::RustedMetal, FLinearColor(0.22f, 0.25f, 0.26f, 1.0f), 0.0f))
	{
		if (LeafBottomPanel) LeafBottomPanel->SetMaterial(0, LeafMat);
		if (LeafTopPanel) LeafTopPanel->SetMaterial(0, LeafMat);
		if (LeafHingeSidePanel) LeafHingeSidePanel->SetMaterial(0, LeafMat);
		if (LeafLatchSidePanel) LeafLatchSidePanel->SetMaterial(0, LeafMat);
	}

	if (UMaterialInstanceDynamic* HandleMat = UPSMaterialHelper::CreateDynamicMaterial(this, PSMaterialPaths::RustedMetal, FLinearColor(0.45f, 0.44f, 0.40f, 1.0f), 0.0f))
	{
		if (FrontHandleMesh) FrontHandleMesh->SetMaterial(0, HandleMat);
		if (BackHandleMesh) BackHandleMesh->SetMaterial(0, HandleMat);
	}

	if (UMaterialInstanceDynamic* GlassMat = UPSMaterialHelper::CreateDynamicMaterial(this, PSMaterialPaths::ContainmentGlass, FLinearColor(0.08f, 0.09f, 0.10f, 1.0f), 0.0f))
	{
		if (VisionSlitGlassMesh) VisionSlitGlassMesh->SetMaterial(0, GlassMat);
	}
}

void APSLabDoor::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	const float TargetYaw = bIsOpen ? (OpenSwingAngle * SwingDirection) : 0.0f;
	CurrentYawAngle = FMath::FInterpTo(CurrentYawAngle, TargetYaw, DeltaTime, SwingInterpSpeed);
	UpdateDoorRotation();

	if (FMath::IsNearlyEqual(CurrentYawAngle, TargetYaw, 0.25f))
	{
		CurrentYawAngle = TargetYaw;
		UpdateDoorRotation();
		SetActorTickEnabled(false);
	}
}

void APSLabDoor::OnInteract(AActor* Interactor)
{
	SetDoorOpen(!bIsOpen, Interactor, false);
}

FText APSLabDoor::GetInteractPrompt() const
{
	return bIsOpen
		? FText::FromString(TEXT("[E] Close Lab Door"))
		: FText::FromString(TEXT("[E] Open Lab Door"));
}

void APSLabDoor::SetDoorOpen(bool bNewOpen, AActor* InstigatorActor, bool bImmediate)
{
	const bool bChanged = (bIsOpen != bNewOpen);
	bIsOpen = bNewOpen;

	if (bImmediate)
	{
		CurrentYawAngle = bIsOpen ? (OpenSwingAngle * SwingDirection) : 0.0f;
		UpdateDoorRotation();
		SetActorTickEnabled(false);
		return;
	}

	if (bChanged)
	{
		SetActorTickEnabled(true);

		if (UWorld* World = GetWorld())
		{
			const FVector SoundLoc = GetActorLocation() + FVector(0.0f, 0.0f, 140.0f);
			UPSAudioHelper::PlayLabDoorAudio(
				World,
				SoundLoc,
				CreakAudioVolume,
				FMath::RandRange(0.95f, 1.06f));

			UAISense_Hearing::ReportNoiseEvent(
				World,
				SoundLoc,
				CreakLoudness,
				InstigatorActor ? InstigatorActor : this,
				CreakMaxRange,
				PSNoiseTags::DoorDrag);

			APSPlayerCharacter* PlayerChar = Cast<APSPlayerCharacter>(InstigatorActor);
			if (!PlayerChar)
			{
				PlayerChar = Cast<APSPlayerCharacter>(UGameplayStatics::GetPlayerCharacter(World, 0));
			}
			if (PlayerChar)
			{
				PlayerChar->RecordNoiseDebugPing(SoundLoc, PSNoiseTags::DoorDrag, CreakLoudness);
			}
		}
	}
}

void APSLabDoor::PushOpenByRaptor(AActor* RaptorActor)
{
	if (bIsOpen)
	{
		return;
	}

	if (RaptorActor)
	{
		const FVector ToDoor = (GetActorLocation() - RaptorActor->GetActorLocation()).GetSafeNormal2D();
		const float SideDot = FVector::DotProduct(GetActorForwardVector(), ToDoor);
		if (!FMath::IsNearlyZero(SideDot, 0.05f))
		{
			SwingDirection = (SideDot >= 0.0f) ? 1.0f : -1.0f;
		}
	}

	bIsOpen = true;
	SetActorTickEnabled(true);

	if (UWorld* World = GetWorld())
	{
		const FVector SoundLoc = GetActorLocation() + FVector(0.0f, 0.0f, 140.0f);
		UPSAudioHelper::PlayLabDoorAudio(
			World,
			SoundLoc,
			1.0f,
			FMath::FRandRange(0.86f, 0.96f));
	}
}

void APSLabDoor::UpdateDoorRotation()
{
	if (DoorHingePivot)
	{
		DoorHingePivot->SetRelativeRotation(FRotator(0.0f, CurrentYawAngle, 0.0f));
	}
}
