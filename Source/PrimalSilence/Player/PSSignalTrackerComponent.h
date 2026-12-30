#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "Core/PSTypes.h"
#include "PSSignalTrackerComponent.generated.h"

class UStaticMeshComponent;
class UPointLightComponent;
class UMaterialInstanceDynamic;
class UCanvasRenderTarget2D;
class UCanvas;
class APSRaptorCharacter;
class APSEscapeDoor;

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
	bool IsTrackerFullyLowered() const { return !bIsRaised && RaiseAlpha <= KINDA_SMALL_NUMBER; }

	UFUNCTION(BlueprintPure, Category = "Tools")
	bool HasTarget() const { return CurrentTargetActor.IsValid(); }

	UFUNCTION(BlueprintPure, Category = "Tools")
	float GetTargetDistance() const { return CachedTargetDistance; }

	UFUNCTION(BlueprintPure, Category = "Tools")
	bool IsTrackingExtraction() const { return bTrackingExtraction; }

	UFUNCTION(BlueprintPure, Category = "Tools")
	bool IsInterferenceActive() const { return bRaptorInterferenceActive; }

	UFUNCTION(BlueprintPure, Category = "Tools")
	EPSMissionStage GetCurrentMissionStage() const { return CurrentMissionStage; }

	UFUNCTION(BlueprintPure, Category = "Tools")
	bool IsEscapeDoorProximityActive() const { return bEscapeDoorProximityActive; }

protected:
	void SetupVisualComponents();
	void RefreshTarget();

	UFUNCTION()
	void DrawRadarCanvas(UCanvas* Canvas, int32 Width, int32 Height);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> BodyMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> LeftGripRailMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> RightGripRailMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> PowerLEDMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TArray<TObjectPtr<UStaticMeshComponent>> CornerBoltMeshes;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UPointLightComponent> ScreenGlowLight;

	UPROPERTY(Transient)
	TObjectPtr<UCanvasRenderTarget2D> RadarRenderTarget;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> ScreenMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> PowerLEDMaterial;

	float PowerLEDPulsePhase = 0.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Tracker")
	FVector LoweredRelativeLocation = FVector(34.0f, 4.0f, -39.5f);

	UPROPERTY(EditDefaultsOnly, Category = "Tracker")
	FVector RaisedRelativeLocation = FVector(34.0f, 4.0f, -11.5f);

	UPROPERTY(EditDefaultsOnly, Category = "Tracker")
	float EquipAnimDuration = 0.22f;

	UPROPERTY(EditDefaultsOnly, Category = "Tracker")
	float TargetRefreshInterval = 0.25f;

	UPROPERTY(EditDefaultsOnly, Category = "Tracker")
	float RaptorInterferenceRange = 1400.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Tracker")
	float EscapeDoorProximityRange = 1200.0f;

	bool bIsRaised = false;
	float RaiseAlpha = 0.0f;
	float TargetRefreshTimer = 0.0f;
	float PulsePhase = 0.0f;
	float RadarSweepAngle = 0.0f;
	float CanvasUpdateTimer = 0.0f;
	float SmoothedRelYawDeg = 0.0f;
	float EscapeDoorBlinkPhase = 0.0f;

	TWeakObjectPtr<AActor> CurrentTargetActor;
	TWeakObjectPtr<APSRaptorCharacter> CachedRaptor;
	TWeakObjectPtr<APSEscapeDoor> CachedEscapeDoor;
	EPSMissionStage CurrentMissionStage = EPSMissionStage::ReachEscapeDoor;
	bool bUsingMissionStageTarget = false;
	float CachedTargetDistance = 0.0f;
	float CachedEscapeDoorDistance = MAX_flt;
	bool bTrackingExtraction = false;
	bool bRaptorInterferenceActive = false;
	bool bEscapeDoorProximityActive = false;
	float InterferenceIntensity = 0.0f;
	bool bVisualsInitialized = false;
};
