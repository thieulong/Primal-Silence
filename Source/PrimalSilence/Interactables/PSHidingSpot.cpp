#include "Interactables/PSHidingSpot.h"
#include "AI/PSRaptorCharacter.h"
#include "Player/PSPlayerCharacter.h"
#include "Player/PSVisibilityComponent.h"
#include "Components/BoxComponent.h"
#include "EngineUtils.h"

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
}
