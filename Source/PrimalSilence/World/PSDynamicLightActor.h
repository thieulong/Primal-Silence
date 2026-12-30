#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PSDynamicLightActor.generated.h"

class UMaterialInstanceDynamic;
class UPointLightComponent;
class USceneComponent;
class USpotLightComponent;
class UStaticMeshComponent;

UENUM(BlueprintType)
enum class EPSDynamicLightMode : uint8
{
	FlickeringCeiling UMETA(DisplayName = "Flickering Ceiling"),
	RotatingBeacon    UMETA(DisplayName = "Rotating Beacon")
};

UENUM(BlueprintType)
enum class EPSFlickerPattern : uint8
{
	Auto                  UMETA(DisplayName = "Auto (Deterministic Seed)"),
	FailingBallastStutter UMETA(DisplayName = "Pattern A: Failing Ballast Stutter"),
	BrownoutSputter       UMETA(DisplayName = "Pattern B: Brownout Sputter"),
	DyingTubeStruggle     UMETA(DisplayName = "Pattern C: Dying Tube Struggle")
};

UCLASS()
class PRIMALSILENCE_API APSDynamicLightActor : public AActor
{
	GENERATED_BODY()

public:
	APSDynamicLightActor();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DynamicLight")
	EPSDynamicLightMode LightMode = EPSDynamicLightMode::FlickeringCeiling;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DynamicLight")
	float BaseIntensity = 6.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DynamicLight")
	float AttenuationRadius = 880.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DynamicLight|Flicker")
	FLinearColor FlickerColor = FLinearColor(0.84f, 0.91f, 1.0f, 1.0f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DynamicLight|Flicker")
	float FlickerPhaseOffset = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DynamicLight|Flicker")
	EPSFlickerPattern FlickerPattern = EPSFlickerPattern::Auto;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DynamicLight|Beacon")
	FLinearColor BeaconColor = FLinearColor(1.0f, 0.16f, 0.04f, 1.0f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DynamicLight|Beacon")
	float RotationSpeedDegPerSec = 140.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DynamicLight|Beacon")
	float BeaconPitchDeg = -22.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DynamicLight|Beacon")
	float BeaconOuterConeAngle = 46.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DynamicLight|Beacon")
	float BeaconInnerConeAngle = 20.0f;

protected:
	void ApplyModeConfiguration();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USceneComponent> SceneRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> BeaconHousingMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> BeaconDomeMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UPointLightComponent> CeilingLight;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USceneComponent> BeaconPivot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USpotLightComponent> BeaconSpotLight;

private:
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> DomeMaterial;

	float ElapsedTime = 0.0f;
	EPSFlickerPattern ResolvedPattern = EPSFlickerPattern::FailingBallastStutter;
	FRandomStream FlickerRng;
	int32 PatternStage = 0;
	float StageElapsed = 0.0f;
	float StageDuration = 2.0f;

	float EvaluateFailingBallastStutter(float DeltaTime);
	float EvaluateBrownoutSputter(float DeltaTime);
	float EvaluateDyingTubeStruggle(float DeltaTime);
};
