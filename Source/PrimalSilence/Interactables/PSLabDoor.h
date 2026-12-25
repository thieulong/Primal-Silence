#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Interactables/PSInteractableInterface.h"
#include "PSLabDoor.generated.h"

class UStaticMeshComponent;

/**
 * Type 3 Lab Door: Standard Hinged Industrial Lab Door.
 * - Smooth [E] toggle (SupportsMouseDrag() == false)
 * - Hinged pivot smoothly swings 92 degrees open/closed (385 cm clear height)
 * - RustedMetal industrial door leaf with eye-level smoked glass vision slit
 * - Emits a small localized creak (0.55 volume + AI hearing event 0.35 loudness / 750 cm range)
 */
UCLASS()
class PRIMALSILENCE_API APSLabDoor : public AActor, public IPSInteractableInterface
{
	GENERATED_BODY()

public:
	APSLabDoor();

	virtual void Tick(float DeltaTime) override;

	virtual void OnInteract(AActor* Interactor) override;
	virtual bool SupportsMouseDrag() const override { return false; }
	virtual FText GetInteractPrompt() const override;

	UFUNCTION(BlueprintCallable, Category = "Door")
	void SetDoorOpen(bool bNewOpen, AActor* InstigatorActor = nullptr, bool bImmediate = false);

	UFUNCTION(BlueprintCallable, Category = "Door")
	void PushOpenByRaptor(AActor* RaptorActor);

	UFUNCTION(BlueprintPure, Category = "Door")
	bool IsDoorOpen() const { return bIsOpen; }

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door")
	bool bIsOpen = false;

	/** Swing angle when open (degrees). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door")
	float OpenSwingAngle = 92.0f;

	/** +1.0f swings toward +X, -1.0f swings toward -X. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door")
	float SwingDirection = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door", meta = (ClampMin = "1.0", ClampMax = "15.0"))
	float SwingInterpSpeed = 5.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door|Noise")
	float CreakLoudness = 0.35f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door|Noise")
	float CreakMaxRange = 750.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door|Audio", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float CreakAudioVolume = 0.55f;

protected:
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;

	void ApplyDoorMaterials();
	void UpdateDoorRotation();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USceneComponent> SceneRoot;

	// Industrial steel frame (210 cm opening width, 318 cm clear height)
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> FrameTopMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> HingeJambMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> StrikeJambMesh;

	// Hinged pivot at Y = -99 cm
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USceneComponent> DoorHingePivot;

	// Imported 3D lab door leaf mesh (SM_LabDoor, fallback SM_DoubleDoorsRusted)
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> DoorLeafVisualMesh;

	// Legacy segmented industrial leaf panels (hidden when 3D SM_LabDoor is active)
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> LeafBottomPanel;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> LeafTopPanel;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> LeafHingeSidePanel;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> LeafLatchSidePanel;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> VisionSlitGlassMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> FrontHandleMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> BackHandleMesh;

private:
	float CurrentYawAngle = 0.0f;
};
