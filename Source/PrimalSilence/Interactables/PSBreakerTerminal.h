#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Interactables/PSInteractableInterface.h"
#include "PSBreakerTerminal.generated.h"

class UMaterialInstanceDynamic;
class UPointLightComponent;
class UStaticMeshComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnBreakerPowered, APSBreakerTerminal*, Terminal);

UCLASS()
class PRIMALSILENCE_API APSBreakerTerminal : public AActor, public IPSInteractableInterface
{
	GENERATED_BODY()

public:
	APSBreakerTerminal();

	virtual void Tick(float DeltaTime) override;

	virtual void OnInteract(AActor* Interactor) override;
	virtual FText GetInteractPrompt() const override;

	UFUNCTION(BlueprintCallable, Category = "Breaker")
	void SetActiveThisRun(bool bNewActive);

	UFUNCTION(BlueprintPure, Category = "Breaker")
	bool IsActiveThisRun() const { return bIsActiveThisRun; }

	UFUNCTION(BlueprintPure, Category = "Breaker")
	bool IsPowered() const { return bIsPowered; }

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Breaker")
	bool bIsActiveThisRun = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Breaker")
	bool bIsPowered = false;

	UPROPERTY(BlueprintAssignable, Category = "Breaker")
	FOnBreakerPowered OnBreakerPowered;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breaker|Noise")
	float ResetNoiseLoudness = 0.9f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breaker|Noise")
	float ResetNoiseMaxRange = 3500.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breaker|Noise")
	float SustainedNoiseDuration = 3.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breaker|Noise")
	float SustainedNoiseInterval = 0.75f;

protected:
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	void EnsureSwitchPropMeshLoaded();
	void UpdateVisualState();
	void EmitSustainedResetNoise();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USceneComponent> SceneRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> CabinetMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> LeverMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> SwitchPropMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> IndicatorMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> BeaconHousingMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> StatusLightBarMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> BeaconCapMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UPointLightComponent> IndicatorLight;

private:
	FTimerHandle SustainedNoiseTimerHandle;
	float SustainedNoiseElapsed = 0.0f;
	float BeaconPulseTime = 0.0f;
	TWeakObjectPtr<AActor> LastInteractor;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> IndicatorMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> StatusBarMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> BeaconCapMaterial;
};
