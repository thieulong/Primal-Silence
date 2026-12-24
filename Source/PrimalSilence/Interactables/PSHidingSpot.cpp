#include "Interactables/PSHidingSpot.h"
#include "AI/PSRaptorCharacter.h"
#include "Core/PSMaterialHelper.h"
#include "Player/PSPlayerCharacter.h"
#include "Player/PSVisibilityComponent.h"
#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

APSHidingSpot::APSHidingSpot()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);

	HideVolume = CreateDefaultSubobject<UBoxComponent>(TEXT("HideVolume"));
	HideVolume->SetupAttachment(SceneRoot);
	HideVolume->SetBoxExtent(HideBoxExtent);
	HideVolume->SetCollisionProfileName(TEXT("Trigger"));
	HideVolume->SetGenerateOverlapEvents(true);

	FloorClearanceStripMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FloorClearanceStripMesh"));
	FloorClearanceStripMesh->SetupAttachment(SceneRoot);
	FloorClearanceStripMesh->SetRelativeLocation(FVector(0.0f, 0.0f, -53.5f));
	FloorClearanceStripMesh->SetRelativeScale3D(FVector(0.18f, 1.35f, 0.025f));
	FloorClearanceStripMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FloorClearanceStripMesh->SetCastShadow(false);

	DiegeticCueLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("DiegeticCueLight"));
	DiegeticCueLight->SetupAttachment(SceneRoot);
	DiegeticCueLight->SetRelativeLocation(FVector(0.0f, 0.0f, -32.0f));
	DiegeticCueLight->SetLightColor(DiegeticCueColor);
	DiegeticCueLight->SetIntensity(600.0f);
	DiegeticCueLight->SetAttenuationRadius(220.0f);
	DiegeticCueLight->SetCastShadows(false);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMeshAsset(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (CubeMeshAsset.Succeeded())
	{
		FloorClearanceStripMesh->SetStaticMesh(CubeMeshAsset.Object);
	}
}

void APSHidingSpot::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	if (UMaterialInterface* EmissiveMat = UPSMaterialHelper::LoadMaterial(PSMaterialPaths::EmissiveBeacon))
	{
		if (FloorClearanceStripMesh)
		{
			FloorClearanceStripMesh->SetMaterial(0, EmissiveMat);
		}
	}
}

void APSHidingSpot::BeginPlay()
{
	Super::BeginPlay();

	if (HideVolume)
	{
		HideVolume->SetBoxExtent(HideBoxExtent);
		HideVolume->OnComponentBeginOverlap.AddDynamic(this, &APSHidingSpot::HandleVolumeBeginOverlap);
		HideVolume->OnComponentEndOverlap.AddDynamic(this, &APSHidingSpot::HandleVolumeEndOverlap);
	}

	FloorStripMaterial = UPSMaterialHelper::CreateDynamicMaterial(this, PSMaterialPaths::EmissiveBeacon, DiegeticCueColor, 1.85f);
	if (FloorClearanceStripMesh && FloorStripMaterial)
	{
		FloorClearanceStripMesh->SetMaterial(0, FloorStripMaterial);
	}

	UpdateDiegeticCueVisuals();
}

void APSHidingSpot::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (!bPlayerInsideVolume || !TrackedPlayer.IsValid())
	{
		SetActorTickEnabled(false);
		return;
	}

	APSPlayerCharacter* PlayerChar = TrackedPlayer.Get();
	const bool bShouldBeConcealed = PlayerChar->bIsCrouched;

	if (bShouldBeConcealed && !bPlayerConcealed)
	{
		const bool bUnseen = !DoesAnyRaptorHaveLOS(PlayerChar);
		SetPlayerConcealedState(PlayerChar, true, bUnseen);
	}
	else if (!bShouldBeConcealed && bPlayerConcealed)
	{
		SetPlayerConcealedState(PlayerChar, false, false);
	}
}

FVector APSHidingSpot::GetSearchCheckLocation() const
{
	return GetActorLocation() + (GetActorForwardVector() * 140.0f);
}

void APSHidingSpot::HandleVolumeBeginOverlap(
	UPrimitiveComponent* OverlappedComponent,
	AActor* OtherActor,
	UPrimitiveComponent* OtherComp,
	int32 OtherBodyIndex,
	bool bFromSweep,
	const FHitResult& SweepResult)
{
	APSPlayerCharacter* PlayerChar = Cast<APSPlayerCharacter>(OtherActor);
	if (!PlayerChar)
	{
		return;
	}

	TrackedPlayer = PlayerChar;
	bPlayerInsideVolume = true;
	SetActorTickEnabled(true);

	if (PlayerChar->bIsCrouched)
	{
		const bool bUnseen = !DoesAnyRaptorHaveLOS(PlayerChar);
		SetPlayerConcealedState(PlayerChar, true, bUnseen);
	}
}

void APSHidingSpot::HandleVolumeEndOverlap(
	UPrimitiveComponent* OverlappedComponent,
	AActor* OtherActor,
	UPrimitiveComponent* OtherComp,
	int32 OtherBodyIndex)
{
	APSPlayerCharacter* PlayerChar = Cast<APSPlayerCharacter>(OtherActor);
	if (!PlayerChar || PlayerChar != TrackedPlayer.Get())
	{
		return;
	}

	if (bPlayerConcealed)
	{
		SetPlayerConcealedState(PlayerChar, false, false);
	}

	bPlayerInsideVolume = false;
	TrackedPlayer.Reset();
	SetActorTickEnabled(false);
}

bool APSHidingSpot::DoesAnyRaptorHaveLOS(const AActor* PlayerActor) const
{
	UWorld* World = GetWorld();
	if (!World || !PlayerActor)
	{
		return false;
	}

	for (TActorIterator<APSRaptorCharacter> It(World); It; ++It)
	{
		APSRaptorCharacter* Raptor = *It;
		if (Raptor && Raptor->HasLineOfSightToActor(PlayerActor))
		{
			return true;
		}
	}

	return false;
}

void APSHidingSpot::SetPlayerConcealedState(APSPlayerCharacter* PlayerChar, bool bNewConcealed, bool bNewEnteredUnseen)
{
	bPlayerConcealed = bNewConcealed;
	bEnteredUnseen = bNewConcealed ? bNewEnteredUnseen : true;

	if (PlayerChar)
	{
		if (UPSVisibilityComponent* VisComp = PlayerChar->GetVisibilityComponent())
		{
			VisComp->SetHiddenState(bPlayerConcealed, bPlayerConcealed ? bEnteredUnseen : false);
		}
	}

	UpdateDiegeticCueVisuals();
}

void APSHidingSpot::UpdateDiegeticCueVisuals()
{
	const float SafeIntensity = FMath::Clamp(DiegeticCueIntensity, 0.0f, 800.0f);
	const float SafeRadius = FMath::Clamp(DiegeticCueRadius, 50.0f, 250.0f);

	if (FloorClearanceStripMesh)
	{
		FloorClearanceStripMesh->SetVisibility(bShowDiegeticCue);
	}

	if (FloorStripMaterial)
	{
		const float EmissiveScale = bPlayerConcealed ? 0.85f : 1.85f;
		FloorStripMaterial->SetVectorParameterValue(TEXT("BaseTint"), DiegeticCueColor);
		FloorStripMaterial->SetScalarParameterValue(TEXT("EmissiveStrength"), EmissiveScale);
	}

	if (DiegeticCueLight)
	{
		DiegeticCueLight->SetVisibility(bShowDiegeticCue);
		DiegeticCueLight->SetLightColor(DiegeticCueColor);
		DiegeticCueLight->SetAttenuationRadius(SafeRadius);
		DiegeticCueLight->SetIntensity(bShowDiegeticCue ? (bPlayerConcealed ? SafeIntensity * 0.35f : SafeIntensity) : 0.0f);
	}
}
