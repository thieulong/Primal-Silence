#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PSFlareActor.generated.h"

class USphereComponent;
class UStaticMeshComponent;
class UPointLightComponent;
class UAIPerceptionStimuliSourceComponent;
class UAudioComponent;

UCLASS()
class PRIMALSILENCE_API APSFlareActor : public AActor
{
	GENERATED_BODY()

public:
	APSFlareActor();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaTime) override;

	UFUNCTION(BlueprintCallable, Category = "Flare")
	void LaunchFlare(const FVector& Impulse, APawn* InInstigator, float InRemainingBurnTime = 45.0f);

	UFUNCTION(BlueprintPure, Category = "Flare")
	bool IsLit() const { return bIsLit && RemainingBurnTime > 0.0f; }

	UFUNCTION(BlueprintPure, Category = "Flare")
	float GetRemainingBurnTime() const { return RemainingBurnTime; }

	UFUNCTION(BlueprintCallable, Category = "Flare")
	void TriggerNearbyRaptorFlinch();

protected:
	void StopBurnAudio();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USphereComponent> CollisionSphere;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> FlareMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UPointLightComponent> FlareLight;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UAIPerceptionStimuliSourceComponent> StimuliSource;

	UPROPERTY(EditDefaultsOnly, Category = "Flare")
	float BurnDuration = 45.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Flare")
	float BaseLightIntensity = 4800.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Flare")
	float FlinchRadius = 300.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Flare")
	float NoiseEmitInterval = 2.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Flare")
	float FlinchCheckInterval = 0.25f;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> BurnLoopAudioComp;

	float RemainingBurnTime = 45.0f;
	float NoiseTimer = 0.0f;
	float FlinchCheckTimer = 0.0f;
	float FlickerPhase = 0.0f;
	bool bIsLit = true;
};
