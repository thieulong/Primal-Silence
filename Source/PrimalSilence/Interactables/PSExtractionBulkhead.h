#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Interactables/PSInteractableInterface.h"
#include "PSExtractionBulkhead.generated.h"

class UBoxComponent;
class UMaterialInstanceDynamic;
class UPointLightComponent;
class UPrimitiveComponent;
class UStaticMeshComponent;
struct FHitResult;

UCLASS()
class PRIMALSILENCE_API APSExtractionBulkhead : public AActor, public IPSInteractableInterface
{
	GENERATED_BODY()

public:
	APSExtractionBulkhead();

	virtual void Tick(float DeltaTime) override;

	virtual void OnInteract(AActor* Interactor) override;
	virtual FText GetInteractPrompt() const override;

	UFUNCTION(BlueprintCallable, Category = "Extraction")
	void SetBreakersUnlocked(bool bUnlocked);

	UFUNCTION(BlueprintPure, Category = "Extraction")
	bool AreBreakersUnlocked() const { return bBreakersUnlocked; }

	UFUNCTION(BlueprintPure, Category = "Extraction")
	bool IsGrinding() const { return bIsGrinding; }

	UFUNCTION(BlueprintPure, Category = "Extraction")
	bool IsOpen() const { return bIsOpen; }

	UFUNCTION(BlueprintPure, Category = "Extraction")
	float GetRemainingGrindTime() const { return bIsGrinding ? FMath::Max(0.0f, GrindTimeRemaining) : 0.0f; }

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Extraction")
	bool bBreakersUnlocked = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Extraction")
	bool bIsGrinding = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Extraction")
	bool bIsOpen = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Extraction")
	float GrindDuration = 15.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Extraction|Noise")
	float GrindNoiseInterval = 2.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Extraction|Noise")
	float GrindNoiseLoudness = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Extraction|Noise")
	float GrindNoiseMaxRange = 4500.0f;

protected:
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;

	UFUNCTION()
	void HandleExtractionOverlap(
		UPrimitiveComponent* OverlappedComponent,
		AActor* OtherActor,
		UPrimitiveComponent* OtherComp,
		int32 OtherBodyIndex,
		bool bFromSweep,
		const FHitResult& SweepResult);

	void EnsureSwitchPropMeshLoaded();
	void CompleteBulkheadOpen();
	void UpdateVisuals();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USceneComponent> SceneRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> FrameTopMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> LeftFrameRibMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> RightFrameRibMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> LeftButtressRibMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> RightButtressRibMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> LeftDoorLeafMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> RightDoorLeafMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> OverrideConsoleMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> ConsoleScreenMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> SwitchPropMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> OverheadBeaconMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UPointLightComponent> StatusLight;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UPointLightComponent> ConsoleLight;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UBoxComponent> ExtractionTriggerVolume;

private:
	float GrindTimeRemaining = 0.0f;
	float NextGrindNoiseTimer = 0.0f;
	float BeaconPulseTime = 0.0f;
	bool bExtractionNotified = false;
	TWeakObjectPtr<AActor> GrindInstigator;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> ConsoleScreenMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> OverheadBeaconMaterial;
};
