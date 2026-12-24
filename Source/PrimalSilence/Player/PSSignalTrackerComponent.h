#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "PSSignalTrackerComponent.generated.h"

class UStaticMeshComponent;
class UPointLightComponent;
class UMaterialInstanceDynamic;

UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent))
class PRIMALSILENCE_API UPSSignalTrackerComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	UPSSignalTrackerComponent();

	virtual void OnRegister() override;
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	UFUNCTION(BlueprintCallable, Category = "Tools")
	void ToggleTracker();

	UFUNCTION(BlueprintCallable, Category = "Tools")
	void SetTrackerRaised(bool bRaised);

	UFUNCTION(BlueprintPure, Category = "Tools")
	bool IsTrackerRaised() const { return bIsRaised; }

	UFUNCTION(BlueprintPure, Category = "Tools")
	bool HasTarget() const { return CurrentTargetActor.IsValid(); }

	UFUNCTION(BlueprintPure, Category = "Tools")
	float GetTargetDistance() const { return CachedTargetDistance; }

	UFUNCTION(BlueprintPure, Category = "Tools")
	bool IsTrackingExtraction() const { return bTrackingExtraction; }

protected:
	void SetupVisualComponents();
	void RefreshTarget();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> BodyMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USceneComponent> NeedlePivot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> NeedleMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> StatusLEDMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UPointLightComponent> ScreenGlowLight;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> LEDMaterial;

	UPROPERTY(EditDefaultsOnly, Category = "Tracker")
	FVector LoweredRelativeLocation = FVector(26.0f, 20.0f, -44.0f);

	UPROPERTY(EditDefaultsOnly, Category = "Tracker")
	FVector RaisedRelativeLocation = FVector(34.0f, 16.0f, -15.0f);

	UPROPERTY(EditDefaultsOnly, Category = "Tracker")
	float RaiseSpeed = 7.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Tracker")
	float TargetRefreshInterval = 0.25f;

	bool bIsRaised = false;
	float RaiseAlpha = 0.0f;
	float TargetRefreshTimer = 0.0f;
	float PulsePhase = 0.0f;

	TWeakObjectPtr<AActor> CurrentTargetActor;
	float CachedTargetDistance = 0.0f;
	bool bTrackingExtraction = false;
	bool bVisualsInitialized = false;
};
