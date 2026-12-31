#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PSSteamVent.generated.h"

class UAudioComponent;
class UMaterialInstanceDynamic;
class USceneComponent;
class UStaticMeshComponent;

UCLASS(Blueprintable)
class PRIMALSILENCE_API APSSteamVent : public AActor
{
	GENERATED_BODY()

public:
	APSSteamVent();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaTime) override;

	/** Immediately triggers a peak-density active steam burst (also works in Editor for QA capture). */
	UFUNCTION(BlueprintCallable, Category = "SteamVent")
	void ForceSteamBurstPreview();

	/** Minimum seconds between random pressurized steam bursts. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SteamVent")
	float MinInterval = 4.5f;

	/** Maximum seconds between random pressurized steam bursts. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SteamVent")
	float MaxInterval = 10.0f;

	/** Minimum duration (seconds) of each steam burst before dissipating. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SteamVent")
	float MinBurstDuration = 2.5f;

	/** Maximum duration (seconds) of each steam burst before dissipating. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SteamVent")
	float MaxBurstDuration = 4.0f;

	/** Forward reach of the pressurized steam jet in centimeters. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SteamVent")
	float JetLengthCm = 320.0f;

	/** Lateral expansion radius of the billowing steam cloud in centimeters. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SteamVent")
	float JetSpreadCm = 165.0f;

	/** Peak opacity of individual overlapping steam puff layers. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SteamVent")
	float PeakOpacity = 0.86f;

	/** Cool white-grey pressurized hot steam tint. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SteamVent")
	FLinearColor SteamColor = FLinearColor(0.78f, 0.85f, 0.90f, 1.0f);

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USceneComponent> SceneRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> NozzleMesh;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> SteamPuffMeshes;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> SteamPuffMaterials;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> SteamAudioComp;

private:
	static constexpr int32 NumSteamPuffs = 14;

	bool bPuffsInitialized = false;
	bool bIsBursting = false;
	float CooldownTimer = 2.5f;
	float BurstElapsed = 0.0f;
	float CurrentBurstDuration = 3.2f;

	FRandomStream VentRng;
	TArray<float> PuffPhases;
	TArray<float> PuffRates;
	TArray<FVector2D> PuffLateralDirs;
	TArray<float> PuffSizeScales;
	TArray<float> PuffSpinAngles;
	TArray<float> PuffSpinRates;

	void EnsurePuffsInitialized();
	void StartSteamBurst(bool bPlayAudio);
	void StopSteamBurst();
	void UpdateSteamPuffs(float DeltaTime, bool bPreviewMode);
};
