#include "Interactables/PSSlamDoor.h"
#include "Core/PSAudioHelper.h"
#include "Core/PSTypes.h"
#include "Player/PSPlayerCharacter.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NavAreas/NavArea_Default.h"
#include "NavAreas/NavArea_Null.h"
#include "NavigationSystem.h"
#include "NavModifierComponent.h"
#include "Perception/AISense_Hearing.h"
#include "UObject/ConstructorHelpers.h"

APSSlamDoor::APSSlamDoor()
{
	PrimaryActorTick.bCanEverTick = false;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);

	FrameTopMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FrameTopMesh"));
	FrameTopMesh->SetupAttachment(SceneRoot);
	FrameTopMesh->SetRelativeLocation(FVector(0.0f, 0.0f, 270.0f));
	FrameTopMesh->SetRelativeScale3D(FVector(0.45f, 2.4f, 0.30f));

	DoorPanelMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("DoorPanelMesh"));
	DoorPanelMesh->SetupAttachment(SceneRoot);
	DoorPanelMesh->SetRelativeLocation(OpenPanelRelativeLocation);
	DoorPanelMesh->SetRelativeScale3D(FVector(0.28f, 2.1f, 2.6f));
	DoorPanelMesh->SetCollisionProfileName(TEXT("BlockAll"));

	NavBlockVolume = CreateDefaultSubobject<UBoxComponent>(TEXT("NavBlockVolume"));
	NavBlockVolume->SetupAttachment(SceneRoot);
	NavBlockVolume->SetRelativeLocation(FVector(0.0f, 0.0f, 130.0f));
	NavBlockVolume->SetBoxExtent(FVector(40.0f, 110.0f, 130.0f));
	NavBlockVolume->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	NavBlockVolume->SetCanEverAffectNavigation(true);

	NavModifier = CreateDefaultSubobject<UNavModifierComponent>(TEXT("NavModifier"));
	NavModifier->FailsafeExtent = FVector(45.0f, 115.0f, 135.0f);
	NavModifier->SetAreaClass(UNavArea_Default::StaticClass());

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMeshAsset(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (CubeMeshAsset.Succeeded())
	{
		FrameTopMesh->SetStaticMesh(CubeMeshAsset.Object);
		DoorPanelMesh->SetStaticMesh(CubeMeshAsset.Object);
	}
}

void APSSlamDoor::BeginPlay()
{
	Super::BeginPlay();

	if (UMaterialInstanceDynamic* PanelMat = DoorPanelMesh->CreateAndSetMaterialInstanceDynamic(0))
	{
		PanelMat->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.18f, 0.24f, 0.30f, 1.0f));
	}
	if (UMaterialInstanceDynamic* FrameMat = FrameTopMesh->CreateAndSetMaterialInstanceDynamic(0))
	{
		FrameMat->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.55f, 0.42f, 0.08f, 1.0f));
	}

	ApplyDoorState();
}

void APSSlamDoor::OnInteract(AActor* Interactor)
{
	if (!bIsSlammedClosed)
	{
		SlamClosed(Interactor);
	}
	else
	{
		ForceOpen();
	}
}

FText APSSlamDoor::GetInteractPrompt() const
{
	return bIsSlammedClosed
		? FText::FromString(TEXT("[E] Unlatch Heavy Bulkhead Door"))
		: FText::FromString(TEXT("[E] Slam Heavy Bulkhead Door"));
}

void APSSlamDoor::SlamClosed(AActor* InstigatorActor)
{
	if (bIsSlammedClosed)
	{
		return;
	}

	bIsSlammedClosed = true;
	RaptorRamAccumulatedTime = 0.0f;
	ApplyDoorState();

	if (UWorld* World = GetWorld())
	{
		UPSAudioHelper::PlaySpatialSound(
			World,
			PSAudioPaths::SFX_SlamDoor_Bang,
			GetActorLocation(),
			1.0f,
			FMath::RandRange(0.95f, 1.05f));

		UAISense_Hearing::ReportNoiseEvent(
			World,
			GetActorLocation(),
			SlamNoiseLoudness,
			InstigatorActor ? InstigatorActor : this,
			SlamNoiseMaxRange,
			PSNoiseTags::DoorSlam);

		APSPlayerCharacter* PlayerChar = Cast<APSPlayerCharacter>(InstigatorActor);
		if (!PlayerChar)
		{
			PlayerChar = Cast<APSPlayerCharacter>(UGameplayStatics::GetPlayerCharacter(World, 0));
		}
		if (PlayerChar)
		{
			PlayerChar->RecordNoiseDebugPing(GetActorLocation(), PSNoiseTags::DoorSlam, SlamNoiseLoudness);

			const float DistSq = FVector::DistSquared(PlayerChar->GetActorLocation(), GetActorLocation());
			if (DistSq <= FMath::Square(SlamCameraShakeRadius))
			{
				PlayerChar->TriggerCameraShake(1.0f, 0.35f);
			}
		}
	}
}

void APSSlamDoor::ForceOpen()
{
	if (!bIsSlammedClosed)
	{
		return;
	}

	bIsSlammedClosed = false;
	RaptorRamAccumulatedTime = 0.0f;
	ApplyDoorState();
}

void APSSlamDoor::NotifyRaptorRam(float DeltaTime)
{
	if (!bIsSlammedClosed || DeltaTime <= 0.0f)
	{
		return;
	}

	RaptorRamAccumulatedTime += DeltaTime;

	// Visual rattle feedback while Velociraptor rams the slammed door.
	if (DoorPanelMesh)
	{
		const float ShakeOffset = FMath::Sin(RaptorRamAccumulatedTime * 45.0f) * 4.0f;
		DoorPanelMesh->SetRelativeLocation(ClosedPanelRelativeLocation + FVector(ShakeOffset, 0.0f, 0.0f));
	}

	if (UWorld* World = GetWorld())
	{
		const float Now = World->GetTimeSeconds();
		if (Now - LastRamNoiseTime >= 1.1f)
		{
			LastRamNoiseTime = Now;
			UAISense_Hearing::ReportNoiseEvent(World, GetActorLocation(), 0.85f, this, 2600.0f, PSNoiseTags::DoorSlam);

			if (APSPlayerCharacter* PlayerChar = Cast<APSPlayerCharacter>(UGameplayStatics::GetPlayerCharacter(World, 0)))
			{
				PlayerChar->RecordNoiseDebugPing(GetActorLocation(), PSNoiseTags::DoorSlam, 0.85f);
			}
		}
	}

	if (RaptorRamAccumulatedTime >= RaptorBlockDuration)
	{
		ForceOpen();
		if (UWorld* World = GetWorld())
		{
			UPSAudioHelper::PlaySpatialSound(
				World,
				PSAudioPaths::SFX_SlamDoor_Bang,
				GetActorLocation(),
				1.0f,
				0.88f);

			UAISense_Hearing::ReportNoiseEvent(World, GetActorLocation(), 1.0f, this, 3200.0f, PSNoiseTags::DoorSlam);

			if (APSPlayerCharacter* PlayerChar = Cast<APSPlayerCharacter>(UGameplayStatics::GetPlayerCharacter(World, 0)))
			{
				PlayerChar->RecordNoiseDebugPing(GetActorLocation(), PSNoiseTags::DoorSlam, 1.0f);

				const float DistSq = FVector::DistSquared(PlayerChar->GetActorLocation(), GetActorLocation());
				if (DistSq <= FMath::Square(SlamCameraShakeRadius))
				{
					PlayerChar->TriggerCameraShake(1.0f, 0.35f);
				}
			}
		}
	}
}

void APSSlamDoor::ApplyDoorState()
{
	if (DoorPanelMesh)
	{
		DoorPanelMesh->SetRelativeLocation(bIsSlammedClosed ? ClosedPanelRelativeLocation : OpenPanelRelativeLocation);
		DoorPanelMesh->SetCollisionEnabled(bIsSlammedClosed ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::QueryOnly);
	}

	if (NavBlockVolume)
	{
		NavBlockVolume->SetCollisionEnabled(bIsSlammedClosed ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
		NavBlockVolume->SetCollisionResponseToAllChannels(bIsSlammedClosed ? ECR_Block : ECR_Ignore);
	}

	if (NavModifier)
	{
		NavModifier->SetAreaClass(bIsSlammedClosed ? UNavArea_Null::StaticClass() : UNavArea_Default::StaticClass());
		FNavigationSystem::UpdateComponentData(*NavModifier);
	}
}
