#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PSAudioDirector.generated.h"

class APSRaptorCharacter;
class UAudioComponent;

/**
 * Sector B horror audio director.
 * Drives the 2D lab hum ambient bed, periodic spatialized distant water drips,
 * and the "Uneasy Silence" dynamic ducking system when the Velociraptor is
 * stalking, locked-on, or lurking nearby out of player line-of-sight.
 */
UCLASS()
class PRIMALSILENCE_API APSAudioDirector : public AActor
{
	GENERATED_BODY()

public:
	APSAudioDirector();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;

	UFUNCTION(BlueprintPure, Category = "PrimalSilence|Audio")
	bool IsUneasySilenceActive() const { return bUneasySilenceActive; }

	UFUNCTION(BlueprintPure, Category = "PrimalSilence|Audio")
	float GetCurrentAmbientVolume() const { return CurrentAmbientVolume; }

protected:
	bool ShouldTriggerUneasySilence();
	void UpdateDripAmbience(float DeltaTime);
	APSRaptorCharacter* ResolveRaptor();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USceneComponent> SceneRoot;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> AmbientBedComponent = nullptr;

	/** Normal ambient bed volume when no immediate stealth threat is active. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PrimalSilence|Audio")
	float BaseAmbientVolume = 0.55f;

	/** Ducked ambient volume during "Uneasy Silence". */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PrimalSilence|Audio")
	float UneasySilenceVolume = 0.05f;

	/** Time in seconds to duck from BaseAmbientVolume down to UneasySilenceVolume. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PrimalSilence|Audio")
	float DuckDuration = 1.5f;

	/** Time in seconds to restore from UneasySilenceVolume back up to BaseAmbientVolume. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PrimalSilence|Audio")
	float RestoreDuration = 4.0f;

	/** Distance (cm) within which an out-of-LOS raptor triggers Uneasy Silence. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PrimalSilence|Audio")
	float ProximityThreshold = 1200.0f;

	/** Min/max seconds between spatialized distant pipe drips in Sector B. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PrimalSilence|Audio")
	float DripMinInterval = 6.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PrimalSilence|Audio")
	float DripMaxInterval = 15.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PrimalSilence|Audio")
	float DripVolume = 0.50f;

	/** World-space pipe drip emitter locations across Sector B. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PrimalSilence|Audio")
	TArray<FVector> DripLocations;

private:
	float CurrentAmbientVolume = 0.55f;
	bool bUneasySilenceActive = false;
	float NextDripCountdown = 5.0f;
	float RaptorSearchCooldown = 0.0f;

	TWeakObjectPtr<APSRaptorCharacter> CachedRaptor;
};
