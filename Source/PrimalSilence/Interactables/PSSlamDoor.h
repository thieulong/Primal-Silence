#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Interactables/PSInteractableInterface.h"
#include "PSSlamDoor.generated.h"

class UBoxComponent;
class UMaterialInstanceDynamic;
class UNavModifierComponent;
class UPointLightComponent;
class UStaticMeshComponent;

UCLASS()
class PRIMALSILENCE_API APSSlamDoor : public AActor, public IPSInteractableInterface
{
	GENERATED_BODY()

public:
	APSSlamDoor();

	virtual void OnInteract(AActor* Interactor) override;
	virtual FText GetInteractPrompt() const override;

	UFUNCTION(BlueprintCallable, Category = "SlamDoor")
	void SlamClosed(AActor* InstigatorActor = nullptr);

	UFUNCTION(BlueprintCallable, Category = "SlamDoor")
	void ForceOpen();

	UFUNCTION(BlueprintCallable, Category = "SlamDoor")
	void PushOpenByRaptor(AActor* RaptorActor);

	UFUNCTION(BlueprintPure, Category = "SlamDoor")
	bool IsBlockingRaptor() const { return bIsSlammedClosed; }

	UFUNCTION(BlueprintCallable, Category = "SlamDoor")
	void NotifyRaptorRam(float DeltaTime);

	UFUNCTION(BlueprintPure, Category = "SlamDoor")
	float GetRemainingBlockTime() const { return FMath::Max(0.0f, RaptorBlockDuration - RaptorRamAccumulatedTime); }

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "SlamDoor")
	bool bIsSlammedClosed = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SlamDoor")
	float RaptorBlockDuration = 4.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SlamDoor|Noise")
	float SlamNoiseLoudness = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SlamDoor|Noise")
	float SlamNoiseMaxRange = 3200.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SlamDoor|Feedback")
	float SlamCameraShakeRadius = 800.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SlamDoor")
	FVector ClosedPanelRelativeLocation = FVector(0.0f, 0.0f, 192.5f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SlamDoor")
	FVector OpenPanelRelativeLocation = FVector(0.0f, 210.0f, 192.5f);

protected:
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;

	void ApplyDoorState();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USceneComponent> SceneRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> FrameTopMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> ControlJambPostMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> FrontControlPanelMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> BackControlPanelMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TArray<TObjectPtr<UStaticMeshComponent>> HazardStripeMeshes;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UPointLightComponent> FrontIndicatorLight;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UPointLightComponent> BackIndicatorLight;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> DoorPanelMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UBoxComponent> NavBlockVolume;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UNavModifierComponent> NavModifier;

private:
	float RaptorRamAccumulatedTime = 0.0f;
	float LastRamNoiseTime = -10.0f;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> FrontPanelMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> BackPanelMaterial;

	bool bUsingCustomDoorMesh = false;
};
