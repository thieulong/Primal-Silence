#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Interactables/PSInteractableInterface.h"
#include "PSMouseDragDoor.generated.h"

class UStaticMeshComponent;

UCLASS()
class PRIMALSILENCE_API APSMouseDragDoor : public AActor, public IPSInteractableInterface
{
	GENERATED_BODY()

public:
	APSMouseDragDoor();

	virtual void OnInteract(AActor* Interactor) override;
	virtual void OnInteractRelease(AActor* Interactor) override;
	virtual void OnMouseDragDelta(AActor* Interactor, float DeltaX, float DeltaY) override;
	virtual bool SupportsMouseDrag() const override { return !bIsJammed; }
	virtual FText GetInteractPrompt() const override;

	UFUNCTION(BlueprintCallable, Category = "Door")
	void SetJammed(bool bNewJammed);

	UFUNCTION(BlueprintPure, Category = "Door")
	bool IsJammed() const { return bIsJammed; }

	UFUNCTION(BlueprintPure, Category = "Door")
	float GetOpenProgress() const { return OpenProgress; }

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door")
	bool bIsSecondaryDoor = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Door")
	bool bIsJammed = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float OpenProgress = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door")
	FVector ClosedPanelRelativeLocation = FVector(0.0f, 0.0f, 145.0f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door")
	FVector SlideOffset = FVector(0.0f, 0.0f, 285.0f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door")
	float DragSensitivity = 0.012f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door|Noise")
	float QuietDeltaThreshold = 0.8f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door|Noise")
	float LoudDeltaThreshold = 3.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door|Noise")
	float NoiseEmitCooldown = 0.25f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door|Audio")
	float CreakAudioCooldown = 0.55f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door|Audio")
	float ScreechAudioCooldown = 0.75f;

protected:
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;

	void UpdateDoorVisuals();
	void EmitLatchClickNoise(AActor* Interactor);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USceneComponent> SceneRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> FrameTopMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> DoorPanelMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> JamBarMesh;

private:
	float LastNoiseEmitTime = -10.0f;
	float LastCreakAudioTime = -10.0f;
	float LastScreechAudioTime = -10.0f;
	bool bIsBeingDragged = false;
};
