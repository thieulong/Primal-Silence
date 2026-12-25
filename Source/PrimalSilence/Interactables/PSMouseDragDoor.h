#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Interactables/PSInteractableInterface.h"
#include "PSMouseDragDoor.generated.h"

class UAudioComponent;
class UStaticMeshComponent;

UCLASS()
class PRIMALSILENCE_API APSMouseDragDoor : public AActor, public IPSInteractableInterface
{
	GENERATED_BODY()

public:
	APSMouseDragDoor();

	virtual void Tick(float DeltaTime) override;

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
	FVector ClosedPanelRelativeLocation = FVector(0.0f, 0.0f, 192.5f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door")
	FVector SlideOffset = FVector(0.0f, 0.0f, 385.0f);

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
	void UpdateDragLoopAudio(int32 Direction, float DragSpeed, float Now);
	void StopDragLoopAudio(float FadeOutSec = 0.08f);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USceneComponent> SceneRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> FrameTopMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> DoorPanelMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> JamBarMesh;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> DragLoopAudioComp;

private:
	float LastNoiseEmitTime = -10.0f;
	float LastCreakAudioTime = -10.0f;
	float LastDragMoveTime = -10.0f;
	int32 CurrentDragLoopDir = 0; // +1 = Up, -1 = Down, 0 = None
	bool bIsBeingDragged = false;
};
