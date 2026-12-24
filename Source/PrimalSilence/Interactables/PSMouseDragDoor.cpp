#include "Interactables/PSMouseDragDoor.h"
#include "Core/PSAudioHelper.h"
#include "Core/PSTypes.h"
#include "Player/PSPlayerCharacter.h"
#include "Components/StaticMeshComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Perception/AISense_Hearing.h"
#include "UObject/ConstructorHelpers.h"

APSMouseDragDoor::APSMouseDragDoor()
{
	PrimaryActorTick.bCanEverTick = false;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);

	FrameTopMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FrameTopMesh"));
	FrameTopMesh->SetupAttachment(SceneRoot);
	FrameTopMesh->SetRelativeLocation(FVector(0.0f, 0.0f, 260.0f));
	FrameTopMesh->SetRelativeScale3D(FVector(0.35f, 2.2f, 0.25f));

	DoorPanelMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("DoorPanelMesh"));
	DoorPanelMesh->SetupAttachment(SceneRoot);
	DoorPanelMesh->SetRelativeLocation(ClosedPanelRelativeLocation);
	DoorPanelMesh->SetRelativeScale3D(FVector(0.18f, 2.0f, 2.5f));
	DoorPanelMesh->SetCollisionProfileName(TEXT("BlockAll"));

	JamBarMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("JamBarMesh"));
	JamBarMesh->SetupAttachment(SceneRoot);
	JamBarMesh->SetRelativeLocation(FVector(12.0f, 0.0f, 120.0f));
	JamBarMesh->SetRelativeRotation(FRotator(0.0f, 0.0f, 18.0f));
	JamBarMesh->SetRelativeScale3D(FVector(0.12f, 2.1f, 0.16f));
	JamBarMesh->SetVisibility(false);
	JamBarMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMeshAsset(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (CubeMeshAsset.Succeeded())
	{
		FrameTopMesh->SetStaticMesh(CubeMeshAsset.Object);
		DoorPanelMesh->SetStaticMesh(CubeMeshAsset.Object);
		JamBarMesh->SetStaticMesh(CubeMeshAsset.Object);
	}
}

void APSMouseDragDoor::BeginPlay()
{
	Super::BeginPlay();

	if (UMaterialInstanceDynamic* PanelMat = DoorPanelMesh->CreateAndSetMaterialInstanceDynamic(0))
	{
		PanelMat->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.28f, 0.22f, 0.18f, 1.0f));
	}
	if (UMaterialInstanceDynamic* FrameMat = FrameTopMesh->CreateAndSetMaterialInstanceDynamic(0))
	{
		FrameMat->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.12f, 0.13f, 0.14f, 1.0f));
	}
	if (UMaterialInstanceDynamic* JamMat = JamBarMesh->CreateAndSetMaterialInstanceDynamic(0))
	{
		JamMat->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.65f, 0.12f, 0.08f, 1.0f));
	}

	UpdateDoorVisuals();
}

void APSMouseDragDoor::OnInteract(AActor* Interactor)
{
	if (bIsJammed)
	{
		if (UWorld* World = GetWorld())
		{
			const float Now = World->GetTimeSeconds();
			if (Now - LastNoiseEmitTime >= NoiseEmitCooldown)
			{
				LastNoiseEmitTime = Now;
				UAISense_Hearing::ReportNoiseEvent(World, GetActorLocation(), 0.25f, Interactor ? Interactor : this, 900.0f, PSNoiseTags::DoorDrag);

				APSPlayerCharacter* PlayerChar = Cast<APSPlayerCharacter>(Interactor);
				if (!PlayerChar)
				{
					PlayerChar = Cast<APSPlayerCharacter>(UGameplayStatics::GetPlayerCharacter(World, 0));
				}
				if (PlayerChar)
				{
					PlayerChar->RecordNoiseDebugPing(GetActorLocation(), PSNoiseTags::DoorDrag, 0.25f);
				}

				if (Now - LastCreakAudioTime >= CreakAudioCooldown)
				{
					LastCreakAudioTime = Now;
					UPSAudioHelper::PlaySpatialSound(World, PSAudioPaths::SFX_Shutter_CreakSlow, GetActorLocation(), 0.45f, 0.80f);
				}
			}
		}
		return;
	}

	bIsBeingDragged = true;
}

void APSMouseDragDoor::OnInteractRelease(AActor* Interactor)
{
	bIsBeingDragged = false;
}

void APSMouseDragDoor::OnMouseDragDelta(AActor* Interactor, float DeltaX, float DeltaY)
{
	if (bIsJammed)
	{
		return;
	}

	// Dragging up (DeltaY) or right (DeltaX) opens the shutter; opposite closes it.
	const float CombinedDelta = DeltaY + (DeltaX * 0.5f);
	if (FMath::IsNearlyZero(CombinedDelta, 0.01f))
	{
		return;
	}

	const float PrevProgress = OpenProgress;
	OpenProgress = FMath::Clamp(OpenProgress + (CombinedDelta * DragSensitivity), 0.0f, 1.0f);

	if (FMath::IsNearlyEqual(OpenProgress, PrevProgress))
	{
		return;
	}

	UpdateDoorVisuals();

	if (UWorld* World = GetWorld())
	{
		const float Now = World->GetTimeSeconds();
		const float DragSpeed = FMath::Abs(CombinedDelta);

		// Spatialized 3D drag audio with separate slow creak and loud screech cooldowns.
		if (DragSpeed >= LoudDeltaThreshold)
		{
			if (Now - LastScreechAudioTime >= ScreechAudioCooldown)
			{
				LastScreechAudioTime = Now;
				UPSAudioHelper::PlaySpatialSound(
					World,
					PSAudioPaths::SFX_Shutter_ScreechLoud,
					GetActorLocation(),
					1.0f,
					FMath::RandRange(0.95f, 1.06f));
			}
		}
		else if (Now - LastCreakAudioTime >= CreakAudioCooldown && Now - LastScreechAudioTime >= 0.35f)
		{
			LastCreakAudioTime = Now;
			const float Alpha = FMath::Clamp(DragSpeed / FMath::Max(0.1f, LoudDeltaThreshold), 0.0f, 1.0f);
			const float Volume = FMath::Lerp(0.35f, 0.85f, Alpha);
			UPSAudioHelper::PlaySpatialSound(
				World,
				PSAudioPaths::SFX_Shutter_CreakSlow,
				GetActorLocation(),
				Volume,
				FMath::RandRange(0.94f, 1.06f));
		}

		if (Now - LastNoiseEmitTime >= NoiseEmitCooldown)
		{
			LastNoiseEmitTime = Now;

			float ReportedLoudness = 0.08f;
			if (DragSpeed >= QuietDeltaThreshold)
			{
				const float Alpha = FMath::Clamp((DragSpeed - QuietDeltaThreshold) / FMath::Max(0.1f, LoudDeltaThreshold - QuietDeltaThreshold), 0.0f, 1.0f);
				ReportedLoudness = FMath::Lerp(0.25f, 1.0f, Alpha);
				const float MaxRange = FMath::Lerp(700.0f, 2800.0f, Alpha);
				UAISense_Hearing::ReportNoiseEvent(World, GetActorLocation(), ReportedLoudness, Interactor ? Interactor : this, MaxRange, PSNoiseTags::DoorDrag);
			}
			else
			{
				// Very slow, deliberate drag keeps acoustic signature minimal.
				UAISense_Hearing::ReportNoiseEvent(World, GetActorLocation(), ReportedLoudness, Interactor ? Interactor : this, 300.0f, PSNoiseTags::DoorDrag);
			}

			APSPlayerCharacter* PlayerChar = Cast<APSPlayerCharacter>(Interactor);
			if (!PlayerChar)
			{
				PlayerChar = Cast<APSPlayerCharacter>(UGameplayStatics::GetPlayerCharacter(World, 0));
			}
			if (PlayerChar)
			{
				PlayerChar->RecordNoiseDebugPing(GetActorLocation(), PSNoiseTags::DoorDrag, ReportedLoudness);
			}
		}
	}
}

FText APSMouseDragDoor::GetInteractPrompt() const
{
	if (bIsJammed)
	{
		return FText::FromString(TEXT("Jammed Shutter (Blocked)"));
	}

	if (bIsBeingDragged)
	{
		return FText::FromString(TEXT("Drag Mouse Slowly to Move Shutter"));
	}

	return OpenProgress > 0.5f
		? FText::FromString(TEXT("[Hold LMB + Drag] Close Rusty Shutter"))
		: FText::FromString(TEXT("[Hold LMB + Drag] Open Rusty Shutter"));
}

void APSMouseDragDoor::SetJammed(bool bNewJammed)
{
	bIsJammed = bNewJammed;
	if (bIsJammed)
	{
		OpenProgress = 0.0f;
		bIsBeingDragged = false;
	}
	UpdateDoorVisuals();
}

void APSMouseDragDoor::UpdateDoorVisuals()
{
	if (DoorPanelMesh)
	{
		const FVector TargetLocation = ClosedPanelRelativeLocation + (SlideOffset * OpenProgress);
		DoorPanelMesh->SetRelativeLocation(TargetLocation);
	}

	if (JamBarMesh)
	{
		JamBarMesh->SetVisibility(bIsJammed);
	}
}
