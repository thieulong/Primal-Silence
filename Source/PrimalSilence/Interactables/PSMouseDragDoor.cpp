#include "Interactables/PSMouseDragDoor.h"
#include "Core/PSAudioHelper.h"
#include "Core/PSMaterialHelper.h"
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
	FrameTopMesh->SetRelativeLocation(FVector(0.0f, 0.0f, 395.0f));
	FrameTopMesh->SetRelativeScale3D(FVector(0.35f, 2.2f, 0.20f));

	DoorPanelMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("DoorPanelMesh"));
	DoorPanelMesh->SetupAttachment(SceneRoot);
	DoorPanelMesh->SetRelativeLocation(ClosedPanelRelativeLocation);
	DoorPanelMesh->SetRelativeScale3D(FVector(0.18f, 2.0f, 3.85f));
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

void APSMouseDragDoor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	if (UMaterialInterface* MetalMat = UPSMaterialHelper::LoadMaterial(PSMaterialPaths::RustedMetal))
	{
		if (DoorPanelMesh)
		{
			DoorPanelMesh->SetMaterial(0, MetalMat);
		}
		if (FrameTopMesh)
		{
			FrameTopMesh->SetMaterial(0, MetalMat);
		}
	}

	if (UMaterialInterface* HazardMat = UPSMaterialHelper::LoadMaterial(PSMaterialPaths::HazardStripe))
	{
		if (JamBarMesh)
		{
			JamBarMesh->SetMaterial(0, HazardMat);
		}
	}
}

void APSMouseDragDoor::BeginPlay()
{
	Super::BeginPlay();

	if (DoorPanelMesh)
	{
		if (UMaterialInstanceDynamic* PanelMat = UPSMaterialHelper::CreateDynamicMaterial(this, PSMaterialPaths::RustedMetal, FLinearColor(0.32f, 0.24f, 0.18f, 1.0f)))
		{
			DoorPanelMesh->SetMaterial(0, PanelMat);
		}
	}
	if (FrameTopMesh)
	{
		if (UMaterialInstanceDynamic* FrameMat = UPSMaterialHelper::CreateDynamicMaterial(this, PSMaterialPaths::RustedMetal, FLinearColor(0.16f, 0.17f, 0.19f, 1.0f)))
		{
			FrameTopMesh->SetMaterial(0, FrameMat);
		}
	}
	if (JamBarMesh)
	{
		if (UMaterialInstanceDynamic* JamMat = UPSMaterialHelper::CreateDynamicMaterial(this, PSMaterialPaths::HazardStripe, FLinearColor(0.85f, 0.22f, 0.12f, 1.0f)))
		{
			JamBarMesh->SetMaterial(0, JamMat);
		}
	}

	UpdateDoorVisuals();
}

void APSMouseDragDoor::EmitLatchClickNoise(AActor* Interactor)
{
	if (UWorld* World = GetWorld())
	{
		constexpr float LatchLoudness = 0.35f;
		constexpr float LatchMaxRange = 700.0f;

		UAISense_Hearing::ReportNoiseEvent(World, GetActorLocation(), LatchLoudness, Interactor ? Interactor : this, LatchMaxRange, PSNoiseTags::DoorDrag);

		APSPlayerCharacter* PlayerChar = Cast<APSPlayerCharacter>(Interactor);
		if (!PlayerChar)
		{
			PlayerChar = Cast<APSPlayerCharacter>(UGameplayStatics::GetPlayerCharacter(World, 0));
		}
		if (PlayerChar)
		{
			PlayerChar->RecordNoiseDebugPing(GetActorLocation(), PSNoiseTags::DoorDrag, LatchLoudness);
		}

		UPSAudioHelper::PlaySpatialSound(
			World,
			PSAudioPaths::SFX_Shutter_CreakSlow,
			GetActorLocation(),
			0.35f,
			FMath::RandRange(0.96f, 1.04f));
	}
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
	EmitLatchClickNoise(Interactor);
}

void APSMouseDragDoor::OnInteractRelease(AActor* Interactor)
{
	const bool bWasDragging = bIsBeingDragged;
	bIsBeingDragged = false;

	if (!bIsJammed && bWasDragging)
	{
		EmitLatchClickNoise(Interactor);
	}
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

			float ReportedLoudness = 0.35f;
			if (DragSpeed >= QuietDeltaThreshold)
			{
				const float Alpha = FMath::Clamp((DragSpeed - QuietDeltaThreshold) / FMath::Max(0.1f, LoudDeltaThreshold - QuietDeltaThreshold), 0.0f, 1.0f);
				ReportedLoudness = FMath::Lerp(0.35f, 1.0f, Alpha);
				const float MaxRange = FMath::Lerp(850.0f, 3000.0f, Alpha);
				UAISense_Hearing::ReportNoiseEvent(World, GetActorLocation(), ReportedLoudness, Interactor ? Interactor : this, MaxRange, PSNoiseTags::DoorDrag);
			}
			else
			{
				// Slow, deliberate drag still emits audible nearby metallic scrape (850 cm).
				UAISense_Hearing::ReportNoiseEvent(World, GetActorLocation(), ReportedLoudness, Interactor ? Interactor : this, 850.0f, PSNoiseTags::DoorDrag);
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
