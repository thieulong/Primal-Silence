#include "Core/PSAudioDirector.h"

#include "AI/PSRaptorCharacter.h"
#include "Components/AudioComponent.h"
#include "Core/PSAudioHelper.h"
#include "Core/PSTypes.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"

APSAudioDirector::APSAudioDirector()
{
	PrimaryActorTick.bCanEverTick = true;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);

	// Distributed ceiling pipe locations across Sector B (6000x5000 cm facility).
	DripLocations = {
		FVector(500.0f, 2500.0f, 350.0f),   // Zone 1 Intake Airlock
		FVector(1500.0f, 1400.0f, 360.0f),  // Zone 2 North Corridor
		FVector(2800.0f, 1400.0f, 360.0f),  // Zone 2 North-East Corridor
		FVector(2200.0f, 2500.0f, 370.0f),  // Zone 2 Specimen Observation Hub
		FVector(1500.0f, 3600.0f, 360.0f),  // Zone 2 South Corridor
		FVector(3000.0f, 3600.0f, 360.0f),  // Zone 2 South-East Corridor
		FVector(4200.0f, 1600.0f, 350.0f),  // Zone 3 Genetics / Maintenance
		FVector(4800.0f, 3400.0f, 350.0f)   // Zone 4 Extraction Approach
	};
}

void APSAudioDirector::BeginPlay()
{
	Super::BeginPlay();

	CurrentAmbientVolume = BaseAmbientVolume;
	bUneasySilenceActive = false;
	NextDripCountdown = FMath::FRandRange(DripMinInterval * 0.5f, DripMaxInterval);

	AmbientBedComponent = UPSAudioHelper::SpawnAttachedLoop(
		SceneRoot,
		PSAudioPaths::AMB_Lab_HumDrone,
		false,
		CurrentAmbientVolume);

	ResolveRaptor();
}

void APSAudioDirector::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (RaptorSearchCooldown > 0.0f)
	{
		RaptorSearchCooldown -= DeltaTime;
	}

	bUneasySilenceActive = ShouldTriggerUneasySilence();

	const float TargetVolume = bUneasySilenceActive ? UneasySilenceVolume : BaseAmbientVolume;
	const float VolumeSpan = FMath::Max(0.01f, FMath::Abs(BaseAmbientVolume - UneasySilenceVolume));
	const float InterpDuration = bUneasySilenceActive ? FMath::Max(0.05f, DuckDuration) : FMath::Max(0.05f, RestoreDuration);
	const float InterpRate = VolumeSpan / InterpDuration;

	CurrentAmbientVolume = FMath::FInterpConstantTo(CurrentAmbientVolume, TargetVolume, DeltaTime, InterpRate);

	if (AmbientBedComponent)
	{
		AmbientBedComponent->SetVolumeMultiplier(CurrentAmbientVolume);
	}

	UpdateDripAmbience(DeltaTime);
}

APSRaptorCharacter* APSAudioDirector::ResolveRaptor()
{
	if (CachedRaptor.IsValid())
	{
		return CachedRaptor.Get();
	}

	if (RaptorSearchCooldown > 0.0f)
	{
		return nullptr;
	}

	RaptorSearchCooldown = 1.0f;

	if (UWorld* World = GetWorld())
	{
		for (TActorIterator<APSRaptorCharacter> It(World); It; ++It)
		{
			if (APSRaptorCharacter* Raptor = *It)
			{
				CachedRaptor = Raptor;
				return Raptor;
			}
		}
	}

	return nullptr;
}

bool APSAudioDirector::ShouldTriggerUneasySilence()
{
	APSRaptorCharacter* Raptor = ResolveRaptor();
	if (!Raptor)
	{
		return false;
	}

	const EPSRaptorState RaptorState = Raptor->GetCurrentState();
	if (RaptorState == EPSRaptorState::StalkAmbush || RaptorState == EPSRaptorState::SuspiciousLockOn)
	{
		return true;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}

	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	APawn* PlayerPawn = PC ? PC->GetPawn() : nullptr;
	if (!PC || !PlayerPawn)
	{
		return false;
	}

	FVector CameraLocation = FVector::ZeroVector;
	FRotator CameraRotation = FRotator::ZeroRotator;
	PC->GetPlayerViewPoint(CameraLocation, CameraRotation);

	const FVector RaptorTargetLoc = Raptor->GetActorLocation() + FVector(0.0f, 0.0f, 60.0f);
	const float DistSq = FVector::DistSquared(CameraLocation, RaptorTargetLoc);
	if (DistSq > FMath::Square(ProximityThreshold))
	{
		return false;
	}

	// Trigger Uneasy Silence when raptor is within 1200 cm AND out of player LOS.
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(PSAudioDirectorLOS), true);
	QueryParams.AddIgnoredActor(PlayerPawn);
	QueryParams.AddIgnoredActor(Raptor);

	FHitResult HitResult;
	const bool bBlocked = World->LineTraceSingleByChannel(
		HitResult,
		CameraLocation,
		RaptorTargetLoc,
		ECC_Visibility,
		QueryParams);

	return bBlocked;
}

void APSAudioDirector::UpdateDripAmbience(float DeltaTime)
{
	NextDripCountdown -= DeltaTime;
	if (NextDripCountdown > 0.0f)
	{
		return;
	}

	NextDripCountdown = FMath::FRandRange(DripMinInterval, DripMaxInterval);

	// Hold drips during Uneasy Silence to heighten the suffocating quiet.
	if (bUneasySilenceActive || DripLocations.Num() == 0)
	{
		return;
	}

	const int32 Index = FMath::RandRange(0, DripLocations.Num() - 1);
	const FVector& DripLoc = DripLocations[Index];
	const float Volume = DripVolume * FMath::FRandRange(0.75f, 1.15f);
	const float Pitch = FMath::FRandRange(0.85f, 1.18f);

	UPSAudioHelper::PlaySpatialSound(this, PSAudioPaths::AMB_Distant_Drip, DripLoc, Volume, Pitch);
}
