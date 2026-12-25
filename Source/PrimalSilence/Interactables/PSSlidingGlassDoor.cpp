#include "Interactables/PSSlidingGlassDoor.h"

#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/PSAudioHelper.h"
#include "Core/PSMaterialHelper.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

APSSlidingGlassDoor::APSSlidingGlassDoor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);

	// Sleek brushed-aluminum outer track header (spans Z = [385..403], 385 cm clear height!)
	FrameTopMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FrameTopMesh"));
	FrameTopMesh->SetupAttachment(SceneRoot);
	FrameTopMesh->SetRelativeLocation(FVector(0.0f, 0.0f, 394.0f));
	FrameTopMesh->SetRelativeScale3D(FVector(0.36f, 2.86f, 0.18f));
	FrameTopMesh->SetCollisionProfileName(TEXT("BlockAll"));

	LeftJambMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("LeftJambMesh"));
	LeftJambMesh->SetupAttachment(SceneRoot);
	LeftJambMesh->SetRelativeLocation(FVector(0.0f, -137.0f, 192.5f));
	LeftJambMesh->SetRelativeScale3D(FVector(0.36f, 0.08f, 3.85f));
	LeftJambMesh->SetCollisionProfileName(TEXT("BlockAll"));

	RightJambMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RightJambMesh"));
	RightJambMesh->SetupAttachment(SceneRoot);
	RightJambMesh->SetRelativeLocation(FVector(0.0f, 137.0f, 192.5f));
	RightJambMesh->SetRelativeScale3D(FVector(0.36f, 0.08f, 3.85f));
	RightJambMesh->SetCollisionProfileName(TEXT("BlockAll"));

	// Subtle cyan access switches on both sides of left jamb (ECC_Visibility blocked for reliable [E] focus)
	FrontSwitchMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FrontSwitchMesh"));
	FrontSwitchMesh->SetupAttachment(SceneRoot);
	FrontSwitchMesh->SetRelativeLocation(FVector(21.0f, -137.0f, 132.0f));
	FrontSwitchMesh->SetRelativeScale3D(FVector(0.05f, 0.14f, 0.24f));
	FrontSwitchMesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	FrontSwitchMesh->SetCollisionResponseToAllChannels(ECR_Ignore);
	FrontSwitchMesh->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);

	BackSwitchMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BackSwitchMesh"));
	BackSwitchMesh->SetupAttachment(SceneRoot);
	BackSwitchMesh->SetRelativeLocation(FVector(-21.0f, -137.0f, 132.0f));
	BackSwitchMesh->SetRelativeScale3D(FVector(0.05f, 0.14f, 0.24f));
	BackSwitchMesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	BackSwitchMesh->SetCollisionResponseToAllChannels(ECR_Ignore);
	BackSwitchMesh->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);

	auto BuildGlassLeaf = [this](
		const TCHAR* Prefix,
		float ClosedY,
		float MeetingStileLocalY,
		TObjectPtr<USceneComponent>& OutLeafRoot,
		TObjectPtr<UStaticMeshComponent>& OutGlassVisual,
		TObjectPtr<UBoxComponent>& OutGlassCollision,
		TObjectPtr<UStaticMeshComponent>& OutTopRail,
		TObjectPtr<UStaticMeshComponent>& OutBottomRail,
		TObjectPtr<UStaticMeshComponent>& OutMeetingStile)
	{
		OutLeafRoot = CreateDefaultSubobject<USceneComponent>(*FString::Printf(TEXT("%sLeafRoot"), Prefix));
		OutLeafRoot->SetupAttachment(SceneRoot);
		OutLeafRoot->SetRelativeLocation(FVector(0.0f, ClosedY, 0.0f));

		// Smoked translucent visual glass pane (NoCollision, no shadow)
		OutGlassVisual = CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("%sGlassVisual"), Prefix));
		OutGlassVisual->SetupAttachment(OutLeafRoot);
		OutGlassVisual->SetRelativeLocation(FVector(0.0f, 0.0f, 193.5f));
		OutGlassVisual->SetRelativeScale3D(FVector(0.04f, 1.24f, 3.53f));
		OutGlassVisual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		OutGlassVisual->SetCastShadow(false);

		// Physical glass blocker that IGNORES ECC_Visibility & ECC_Camera so player & Indoraptor see right through it!
		OutGlassCollision = CreateDefaultSubobject<UBoxComponent>(*FString::Printf(TEXT("%sGlassCollision"), Prefix));
		OutGlassCollision->SetupAttachment(OutLeafRoot);
		OutGlassCollision->SetRelativeLocation(FVector(0.0f, 0.0f, 192.5f));
		OutGlassCollision->SetBoxExtent(FVector(6.0f, 66.0f, 191.5f));
		OutGlassCollision->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		OutGlassCollision->SetCollisionResponseToAllChannels(ECR_Block);
		OutGlassCollision->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
		OutGlassCollision->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);

		// Sleek brushed-aluminum top rail, bottom kick rail, and central vertical handle stile (block ECC_Visibility for [E] aim)
		OutTopRail = CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("%sTopRail"), Prefix));
		OutTopRail->SetupAttachment(OutLeafRoot);
		OutTopRail->SetRelativeLocation(FVector(0.0f, 0.0f, 377.0f));
		OutTopRail->SetRelativeScale3D(FVector(0.09f, 1.32f, 0.14f));
		OutTopRail->SetCollisionProfileName(TEXT("BlockAll"));

		OutBottomRail = CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("%sBottomRail"), Prefix));
		OutBottomRail->SetupAttachment(OutLeafRoot);
		OutBottomRail->SetRelativeLocation(FVector(0.0f, 0.0f, 10.0f));
		OutBottomRail->SetRelativeScale3D(FVector(0.09f, 1.32f, 0.18f));
		OutBottomRail->SetCollisionProfileName(TEXT("BlockAll"));

		OutMeetingStile = CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("%sMeetingStile"), Prefix));
		OutMeetingStile->SetupAttachment(OutLeafRoot);
		OutMeetingStile->SetRelativeLocation(FVector(0.0f, MeetingStileLocalY, 192.5f));
		OutMeetingStile->SetRelativeScale3D(FVector(0.11f, 0.09f, 3.83f));
		OutMeetingStile->SetCollisionProfileName(TEXT("BlockAll"));
	};

	BuildGlassLeaf(TEXT("Left"), ClosedLeftLeafY, 61.5f, LeftLeafRoot, LeftGlassVisualMesh, LeftGlassCollisionBox, LeftTopRailMesh, LeftBottomRailMesh, LeftMeetingStileMesh);
	BuildGlassLeaf(TEXT("Right"), ClosedRightLeafY, -61.5f, RightLeafRoot, RightGlassVisualMesh, RightGlassCollisionBox, RightTopRailMesh, RightBottomRailMesh, RightMeetingStileMesh);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMeshAsset(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (CubeMeshAsset.Succeeded())
	{
		UStaticMesh* Cube = CubeMeshAsset.Object;
		FrameTopMesh->SetStaticMesh(Cube);
		LeftJambMesh->SetStaticMesh(Cube);
		RightJambMesh->SetStaticMesh(Cube);
		FrontSwitchMesh->SetStaticMesh(Cube);
		BackSwitchMesh->SetStaticMesh(Cube);
		LeftGlassVisualMesh->SetStaticMesh(Cube);
		LeftTopRailMesh->SetStaticMesh(Cube);
		LeftBottomRailMesh->SetStaticMesh(Cube);
		LeftMeetingStileMesh->SetStaticMesh(Cube);
		RightGlassVisualMesh->SetStaticMesh(Cube);
		RightTopRailMesh->SetStaticMesh(Cube);
		RightBottomRailMesh->SetStaticMesh(Cube);
		RightMeetingStileMesh->SetStaticMesh(Cube);
	}
}

void APSSlidingGlassDoor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	ApplyDoorMaterials();
	OpenProgress = bIsOpen ? 1.0f : 0.0f;
	UpdateLeafPositions();
}

void APSSlidingGlassDoor::BeginPlay()
{
	Super::BeginPlay();
	ApplyDoorMaterials();
	OpenProgress = bIsOpen ? 1.0f : 0.0f;
	UpdateLeafPositions();
}

void APSSlidingGlassDoor::ApplyDoorMaterials()
{
	// Brushed sleek industrial aluminum frame & rails
	if (UMaterialInstanceDynamic* AluminumFrameMat = UPSMaterialHelper::CreateDynamicMaterial(this, PSMaterialPaths::RustedMetal, FLinearColor(0.28f, 0.31f, 0.35f, 1.0f), 0.0f))
	{
		if (FrameTopMesh) FrameTopMesh->SetMaterial(0, AluminumFrameMat);
		if (LeftJambMesh) LeftJambMesh->SetMaterial(0, AluminumFrameMat);
		if (RightJambMesh) RightJambMesh->SetMaterial(0, AluminumFrameMat);
	}

	if (UMaterialInstanceDynamic* LeafTrimMat = UPSMaterialHelper::CreateDynamicMaterial(this, PSMaterialPaths::RustedMetal, FLinearColor(0.36f, 0.40f, 0.44f, 1.0f), 0.0f))
	{
		if (LeftTopRailMesh) LeftTopRailMesh->SetMaterial(0, LeafTrimMat);
		if (LeftBottomRailMesh) LeftBottomRailMesh->SetMaterial(0, LeafTrimMat);
		if (LeftMeetingStileMesh) LeftMeetingStileMesh->SetMaterial(0, LeafTrimMat);
		if (RightTopRailMesh) RightTopRailMesh->SetMaterial(0, LeafTrimMat);
		if (RightBottomRailMesh) RightBottomRailMesh->SetMaterial(0, LeafTrimMat);
		if (RightMeetingStileMesh) RightMeetingStileMesh->SetMaterial(0, LeafTrimMat);
	}

	// Neutral smoked reflective ContainmentGlass (0 emissive so flares & silhouettes reflect eerily)
	if (UMaterialInstanceDynamic* GlassMat = UPSMaterialHelper::CreateDynamicMaterial(this, PSMaterialPaths::ContainmentGlass, FLinearColor(0.08f, 0.09f, 0.10f, 1.0f), 0.0f))
	{
		if (LeftGlassVisualMesh) LeftGlassVisualMesh->SetMaterial(0, GlassMat);
		if (RightGlassVisualMesh) RightGlassVisualMesh->SetMaterial(0, GlassMat);
	}

	// Subtle cool-cyan access touchpads
	if (UMaterialInstanceDynamic* SwitchMat = UPSMaterialHelper::CreateDynamicMaterial(this, PSMaterialPaths::EmissiveBeacon, FLinearColor(0.14f, 0.82f, 0.90f, 1.0f), 1.8f))
	{
		if (FrontSwitchMesh) FrontSwitchMesh->SetMaterial(0, SwitchMat);
		if (BackSwitchMesh) BackSwitchMesh->SetMaterial(0, SwitchMat);
	}
}

void APSSlidingGlassDoor::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	const float Target = bIsOpen ? 1.0f : 0.0f;
	OpenProgress = FMath::FInterpConstantTo(OpenProgress, Target, DeltaTime, SlideSpeed);
	UpdateLeafPositions();

	if (FMath::IsNearlyEqual(OpenProgress, Target, 0.001f))
	{
		OpenProgress = Target;
		UpdateLeafPositions();
		SetActorTickEnabled(false);
	}
}

void APSSlidingGlassDoor::OnInteract(AActor* Interactor)
{
	SetDoorOpen(!bIsOpen, false);
}

FText APSSlidingGlassDoor::GetInteractPrompt() const
{
	return bIsOpen
		? FText::FromString(TEXT("[E] Close Glass Lab Door"))
		: FText::FromString(TEXT("[E] Slide Open Glass Lab Door"));
}

void APSSlidingGlassDoor::SetDoorOpen(bool bNewOpen, bool bImmediate)
{
	const bool bChanged = (bIsOpen != bNewOpen);
	bIsOpen = bNewOpen;

	if (bImmediate)
	{
		OpenProgress = bIsOpen ? 1.0f : 0.0f;
		UpdateLeafPositions();
		SetActorTickEnabled(false);
		return;
	}

	if (bChanged)
	{
		SetActorTickEnabled(true);

		// Nearly silent pneumatic glass slide sound (low volume, ZERO AI hearing alert!)
		if (UWorld* World = GetWorld())
		{
			UPSAudioHelper::PlayGlassDoorAudio(
				World,
				GetActorLocation() + FVector(0.0f, 0.0f, 140.0f),
				SlideAudioVolume,
				FMath::RandRange(0.96f, 1.06f));
		}
	}
}

void APSSlidingGlassDoor::PushOpenByRaptor(AActor* RaptorActor)
{
	if (bIsOpen)
	{
		return;
	}

	bIsOpen = true;
	SetActorTickEnabled(true);

	if (UWorld* World = GetWorld())
	{
		UPSAudioHelper::PlayGlassDoorAudio(
			World,
			GetActorLocation() + FVector(0.0f, 0.0f, 140.0f),
			0.95f,
			FMath::FRandRange(0.88f, 0.96f));
	}
}

void APSSlidingGlassDoor::UpdateLeafPositions()
{
	const float SmoothAlpha = FMath::SmoothStep(0.0f, 1.0f, OpenProgress);

	if (LeftLeafRoot)
	{
		LeftLeafRoot->SetRelativeLocation(FVector(0.0f, ClosedLeftLeafY - (LeafSlideDistance * SmoothAlpha), 0.0f));
	}

	if (RightLeafRoot)
	{
		RightLeafRoot->SetRelativeLocation(FVector(0.0f, ClosedRightLeafY + (LeafSlideDistance * SmoothAlpha), 0.0f));
	}
}
