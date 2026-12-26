#include "Player/PSVisibilityComponent.h"
#include "Player/PSPlayerCharacter.h"
#include "Player/PSFlareActor.h"
#include "Components/PointLightComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "UObject/UObjectIterator.h"

UPSVisibilityComponent::UPSVisibilityComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

void UPSVisibilityComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	RecentMouseDelta = FMath::FInterpTo(RecentMouseDelta, 0.0f, DeltaTime, MouseDeltaDecaySpeed);

	LightScanTimer -= DeltaTime;
	if (LightScanTimer <= 0.0f)
	{
		LightScanTimer = LightScanInterval;
		CachedEnvLightScore = ComputeEnvironmentLightContribution();
	}

	UpdateIlluminationScore();
}

void UPSVisibilityComponent::SetHiddenState(bool bInIsHidden, bool bInEnteredUnseen)
{
	bIsHidden = bInIsHidden;
	bEnteredHideUnseen = bInIsHidden ? bInEnteredUnseen : false;
	UpdateIlluminationScore();
}

void UPSVisibilityComponent::SetIsHidden(bool bInIsHidden)
{
	bIsHidden = bInIsHidden;
	if (!bIsHidden)
	{
		bEnteredHideUnseen = false;
	}
	UpdateIlluminationScore();
}

void UPSVisibilityComponent::SetEnteredHideUnseen(bool bInEnteredUnseen)
{
	bEnteredHideUnseen = bInEnteredUnseen;
}

void UPSVisibilityComponent::NotifyMouseLookInput(float DeltaX, float DeltaY)
{
	const float Magnitude = FMath::Sqrt(DeltaX * DeltaX + DeltaY * DeltaY);
	RecentMouseDelta = FMath::Max(RecentMouseDelta, Magnitude);
}

FPSPlayerStealthSnapshot UPSVisibilityComponent::GetStealthSnapshot() const
{
	FPSPlayerStealthSnapshot Snapshot;
	Snapshot.IlluminationScore = CachedIlluminationScore;
	Snapshot.bIsHidden = bIsHidden;
	Snapshot.bEnteredHideUnseen = bEnteredHideUnseen;
	Snapshot.RecentMouseDelta = RecentMouseDelta;

	if (const ACharacter* OwnerChar = Cast<ACharacter>(GetOwner()))
	{
		Snapshot.bIsCrouched = OwnerChar->bIsCrouched;
		Snapshot.MoveSpeed = OwnerChar->GetVelocity().Size2D();
	}

	if (const APSPlayerCharacter* PlayerChar = Cast<APSPlayerCharacter>(GetOwner()))
	{
		Snapshot.bIsPeeking = PlayerChar->IsPeeking();
	}

	return Snapshot;
}

float UPSVisibilityComponent::ComputeEnvironmentLightContribution() const
{
	const AActor* OwnerActor = GetOwner();
	UWorld* World = GetWorld();
	if (!OwnerActor || !World)
	{
		return 0.0f;
	}

	const FVector PlayerLoc = OwnerActor->GetActorLocation();
	float BestLightScore = 0.0f;

	// Check nearby lit thrown flares
	for (TActorIterator<APSFlareActor> It(World); It; ++It)
	{
		const APSFlareActor* Flare = *It;
		if (!Flare || !Flare->IsLit())
		{
			continue;
		}

		const float Dist = FVector::Dist(PlayerLoc, Flare->GetActorLocation());
		if (Dist < 1200.0f)
		{
			const float FlareScore = FMath::GetMappedRangeValueClamped(FVector2D(150.0f, 1200.0f), FVector2D(0.80f, 0.0f), Dist);
			BestLightScore = FMath::Max(BestLightScore, FlareScore);
		}
	}

	// Check nearby bright point lights with LOS shadow test
	const APSPlayerCharacter* PlayerChar = Cast<APSPlayerCharacter>(OwnerActor);
	const UPointLightComponent* IgnoredHeldLight = PlayerChar ? PlayerChar->GetHeldFlareLight() : nullptr;

	FCollisionQueryParams TraceParams(SCENE_QUERY_STAT(PSVisibilityLightTrace), false, OwnerActor);

	for (TObjectIterator<UPointLightComponent> LightIt; LightIt; ++LightIt)
	{
		const UPointLightComponent* PointLight = *LightIt;
		if (!PointLight || PointLight == IgnoredHeldLight || PointLight->GetWorld() != World)
		{
			continue;
		}

		if (!PointLight->IsVisible() || PointLight->Intensity < 100.0f || PointLight->AttenuationRadius <= 100.0f)
		{
			continue;
		}

		// Ignore tiny diegetic lights (e.g. signal tracker glow)
		if (PointLight->GetOwner() == OwnerActor)
		{
			continue;
		}

		const FVector LightLoc = PointLight->GetComponentLocation();
		const float Dist = FVector::Dist(PlayerLoc, LightLoc);
		if (Dist > PointLight->AttenuationRadius)
		{
			continue;
		}

		// Line of sight check so walls/desks provide real shadow cover
		FHitResult Hit;
		if (World->LineTraceSingleByChannel(Hit, LightLoc, PlayerLoc, ECC_Visibility, TraceParams))
		{
			if (Hit.GetActor() != OwnerActor)
			{
				continue;
			}
		}

		const float DistanceFactor = 1.0f - FMath::Clamp(Dist / PointLight->AttenuationRadius, 0.0f, 1.0f);
		const float IntensityFactor = FMath::Clamp(PointLight->Intensity / 3500.0f, 0.1f, 1.0f);
		const float LightContribution = DistanceFactor * DistanceFactor * IntensityFactor * 0.75f;
		BestLightScore = FMath::Max(BestLightScore, LightContribution);
	}

	return BestLightScore;
}

void UPSVisibilityComponent::UpdateIlluminationScore()
{
	float Score = BaseAmbientIllumination + CachedEnvLightScore;

	const AActor* OwnerActor = GetOwner();
	if (const APSPlayerCharacter* PlayerChar = Cast<APSPlayerCharacter>(OwnerActor))
	{
		if (PlayerChar->IsHoldingLitFlare())
		{
			Score += HeldFlareIlluminationBonus;
		}
		if (PlayerChar->bIsCrouched)
		{
			Score -= CrouchIlluminationPenalty;
		}
	}
	else if (const ACharacter* OwnerChar = Cast<ACharacter>(OwnerActor))
	{
		if (OwnerChar->bIsCrouched)
		{
			Score -= CrouchIlluminationPenalty;
		}
	}

	if (bIsHidden)
	{
		Score -= HiddenIlluminationPenalty;
	}

	CachedIlluminationScore = FMath::Clamp(Score, 0.0f, 1.0f);
}
