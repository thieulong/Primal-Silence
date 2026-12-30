#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Interactables/PSInteractableInterface.h"
#include "PSEscapeDoor.generated.h"

class UMaterialInstanceDynamic;
class UPointLightComponent;
class USceneComponent;
class UStaticMeshComponent;

UCLASS()
class PRIMALSILENCE_API APSEscapeDoor : public AActor, public IPSInteractableInterface
{
	GENERATED_BODY()

public:
	APSEscapeDoor();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;

	// IPSInteractableInterface
	virtual void OnInteract(AActor* Interactor) override;
	virtual FText GetInteractPrompt() const override;

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "PrimalSilence|Mission")
	bool IsUnlocked() const { return bIsUnlocked; }

	/** Unlocks the escape door (turns card reader LED glowing green and slides panels open). */
	UFUNCTION(BlueprintCallable, Category = "PrimalSilence|Mission")
	void UnlockAndOpen(AActor* Escaper = nullptr);

protected:
	void ResolveCardReaderMeshes();
	void ApplyDoorMaterials();
	void UpdateStatusVisuals(bool bLockedFlash = false);
	void UnlockDoor(AActor* Escaper);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USceneComponent> SceneRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> FrameTopMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> LeftFrameMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> RightFrameMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> LeftDoorPanelMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> RightDoorPanelMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> StatusLightStripMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USceneComponent> CardReaderRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> KeycardReaderMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> OMNYUpperHousingMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> OMNYBezelMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> OMNYScreenMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> OMNYIndicatorBarMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UPointLightComponent> ReaderIndicatorLight;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UPointLightComponent> StatusLight;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Mission")
	bool bIsUnlocked = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mission")
	float SlideOpenDistance = 132.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mission")
	float SlideSpeed = 115.0f;

private:
	static constexpr float ClosedLeftPanelY = -69.0f;
	static constexpr float ClosedRightPanelY = 69.0f;

	float CurrentSlideOffset = 0.0f;
	float LockedFlashTimer = 0.0f;
	float EscapeTriggerDelayTimer = 0.0f;
	bool bIsSlidingOpen = false;
	bool bPendingEscapeNotify = false;
	bool bLastPlayerHeldAccessCard = false;
	TWeakObjectPtr<AActor> PendingEscaper;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> StatusStripMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> ReaderPadMaterial;
};
