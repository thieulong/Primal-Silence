#include "Interactables/PSMouseDragDoor.h"
#include "Core/PSAudioHelper.h"
#include "Core/PSMaterialHelper.h"
#include "Core/PSTypes.h"
#include "Player/PSPlayerCharacter.h"
#include "Components/AudioComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Perception/AISense_Hearing.h"
#include "Sound/SoundWave.h"
#include "UObject/ConstructorHelpers.h"

APSMouseDragDoor::APSMouseDragDoor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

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

		UPSAudioHelper::PlayShutterLatchAudio(
			World,
			GetActorLocation(),
			0.65f,
			FMath::RandRange(0.95f, 1.05f));
	}
}

void APSMouseDragDoor::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	UWorld* World = GetWorld();
	const float Now = World ? World->GetTimeSeconds() : 0.0f;

	if (DragLoopAudioComp && DragLoopAudioComp->IsPlaying())
	{
		if (!bIsBeingDragged || (Now - LastDragMoveTime) > 0.08f)
		{
			StopDragLoopAudio(0.08f);
		}
	}

	if (!bIsBeingDragged && (!DragLoopAudioComp || !DragLoopAudioComp->IsPlaying()))
	{
		SetActorTickEnabled(false);
	}
}

void APSMouseDragDoor::UpdateDragLoopAudio(int32 Direction, float DragSpeed, float Now)
{
	LastDragMoveTime = Now;

	const TCHAR* DesiredPath = (Direction > 0)
		? PSAudioPaths::Lab_Shutter_PullUp_Loop
		: PSAudioPaths::Lab_Shutter_PullDown_Loop;

	const float Alpha = FMath::Clamp(DragSpeed / FMath::Max(0.1f, LoudDeltaThreshold), 0.0f, 1.0f);
	const float TargetPitch = FMath::Lerp(0.78f, 1.32f, Alpha);
	const float TargetVolume = FMath::Lerp(0.28f, 1.0f, Alpha);

	if (!DragLoopAudioComp)
	{
		DragLoopAudioComp = UPSAudioHelper::SpawnAttachedLoop(
			DoorPanelMesh ? static_cast<USceneComponent*>(DoorPanelMesh.Get()) : SceneRoot.Get(),
			DesiredPath,
			true,
			TargetVolume);
		CurrentDragLoopDir = Direction;
		if (DragLoopAudioComp)
		{
			DragLoopAudioComp->SetPitchMultiplier(TargetPitch);
			DragLoopAudioComp->SetVolumeMultiplier(TargetVolume);
			DragLoopAudioComp->Play();
		}
		return;
	}

	if (CurrentDragLoopDir != Direction)
	{
		if (USoundWave* NewSound = UPSAudioHelper::LoadSound(DesiredPath))
		{
			DragLoopAudioComp->Stop();
			DragLoopAudioComp->SetSound(NewSound);
			CurrentDragLoopDir = Direction;
		}
	}

	DragLoopAudioComp->SetPitchMultiplier(TargetPitch);
	DragLoopAudioComp->SetVolumeMultiplier(TargetVolume);

	if (!DragLoopAudioComp->IsPlaying())
	{
		DragLoopAudioComp->Play();
	}
}

void APSMouseDragDoor::StopDragLoopAudio(float FadeOutSec)
{
	if (DragLoopAudioComp && DragLoopAudioComp->IsPlaying())
	{
		if (FadeOutSec > KINDA_SMALL_NUMBER)
		{
			DragLoopAudioComp->FadeOut(FadeOutSec, 0.0f);
		}
		else
		{
			DragLoopAudioComp->Stop();
		}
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
					UPSAudioHelper::PlayShutterLatchAudio(World, GetActorLocation(), 0.55f, 0.82f);
				}
			}
		}
		return;
	}

	bIsBeingDragged = true;
	SetActorTickEnabled(true);
	EmitLatchClickNoise(Interactor);
}

void APSMouseDragDoor::OnInteractRelease(AActor* Interactor)
{
	const bool bWasDragging = bIsBeingDragged;
	bIsBeingDragged = false;
	StopDragLoopAudio(0.08f);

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
		// Shutter hit top or bottom travel limit -> stop continuous drag loop immediately
		StopDragLoopAudio(0.08f);
		return;
	}

	UpdateDoorVisuals();

	if (UWorld* World = GetWorld())
	{
		const float Now = World->GetTimeSeconds();
		const float DragSpeed = FMath::Abs(CombinedDelta);
		const int32 DragDir = (CombinedDelta > 0.0f) ? 1 : -1;

		SetActorTickEnabled(true);
		UpdateDragLoopAudio(DragDir, DragSpeed, Now);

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
