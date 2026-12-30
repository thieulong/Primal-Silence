#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PSFlareActor.generated.h"

class USphereComponent;
class USceneComponent;
class UStaticMeshComponent;
class UPointLightComponent;
class UAIPerceptionStimuliSourceComponent;
class UAudioComponent;
class UMaterialInstanceDynamic;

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
	void LaunchFlare(const FVector& Impulse, APawn* InInstigator, float InRemainingBurnTime = 60.0f, bool bInStartLit = true);

	UFUNCTION(BlueprintPure, Category = "Flare")
	bool IsLit() const { return bIsLit && RemainingBurnTime > 0.0f; }

	UFUNCTION(BlueprintPure, Category = "Flare")
	bool IsBurnedOut() const { return RemainingBurnTime <= 0.0f; }

	UFUNCTION(BlueprintPure, Category = "Flare")
	bool IsSettled() const { return bHasSettled; }

	UFUNCTION(BlueprintPure, Category = "Flare")
	bool CanBePickedUp() const { return bIsLit ? (RemainingBurnTime > 0.5f) : (RemainingBurnTime > 0.0f); }

	UFUNCTION(BlueprintPure, Category = "Flare")
	float GetRemainingBurnTime() const { return RemainingBurnTime; }

	UFUNCTION(BlueprintPure, Category = "Flare")
	float GetCurrentSmokeRadiusCm() const;

	UFUNCTION(BlueprintCallable, Category = "Flare")
	void TriggerNearbyRaptorFlinch();

protected:
	UFUNCTION()
	void OnFlareHit(
		UPrimitiveComponent* HitComp,
		AActor* OtherActor,
		UPrimitiveComponent* OtherComp,
		FVector NormalImpulse,
		const FHitResult& Hit);

	void SetupFlameAndSmokeVisuals();
	void SetLitVisualState(bool bLit);
	void UpdatePhysicsSettlingAndRollAudio(float DeltaTime);
	void UpdateFlameAndSmokeVFX(float DeltaTime);
	void StopBurnAudio();
	void StopRollAudio();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USphereComponent> CollisionSphere;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> FlareMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USceneComponent> FlareTipAnchor;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> FlamePlumePrimary;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> FlamePlumeSecondary;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UPointLightComponent> FlareLight;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UAIPerceptionStimuliSourceComponent> StimuliSource;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> SparkMeshes;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> SparkMaterials;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> SmokePuffMeshes;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> SmokePuffMaterials;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> TipMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> FlamePrimaryMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> FlameSecondaryMaterial;

	UPROPERTY(EditDefaultsOnly, Category = "Flare")
	float BurnDuration = 60.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Flare")
	float BaseLightIntensity = 3800.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Flare")
	float FlinchRadius = 300.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Flare")
	float NoiseEmitInterval = 2.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Flare")
	float FlinchCheckInterval = 0.25f;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> BurnLoopAudioComp;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> RollLoopAudioComp;

	static constexpr int32 NumSparks = 8;
	TArray<FVector> SparkPositions;
	TArray<FVector> SparkVelocities;
	TArray<float> SparkAges;
	TArray<float> SparkLifetimes;
	TArray<float> SparkSizes;

	static constexpr int32 NumSmokePuffs = 26;
	TArray<float> SmokePuffPhases;
	TArray<float> SmokePuffPhaseRates;
	TArray<FVector2D> SmokePuffDriftDirs;
	TArray<float> SmokePuffRadialFracs;
	TArray<float> SmokePuffAngles;
	TArray<float> SmokePuffSpinRates;
	TArray<float> SmokePuffSizeScales;

	float RemainingBurnTime = 60.0f;
	float NoiseTimer = 0.0f;
	float FlinchCheckTimer = 0.0f;
	float FlickerPhase = 0.0f;
	float LastDropHitTime = -10.0f;
	float LastBounceTime = -10.0f;
	float TimeSinceLaunch = 0.0f;
	float SettleStillTime = 0.0f;
	float SmokeElapsedTime = 0.0f;
	int32 GroundBounceCount = 0;
	bool bIsLit = true;
	bool bLaunchedExplicitly = false;
	bool bHasLanded = false;
	bool bBounceEnergySettled = false;
	bool bHasSettled = false;
};
