#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Interactables/PSInteractableInterface.h"
#include "PSSlidingGlassDoor.generated.h"

class UBoxComponent;
class UStaticMeshComponent;

/**
 * Type 2 Lab Door: Sleek bi-parting pneumatic sliding glass lab door.
 * - Smooth [E] toggle (SupportsMouseDrag() == false)
 * - 385 cm clear height when open (+30% Indoraptor-safe)
 * - Neutral smoked reflective ContainmentGlass (ignores ECC_Visibility so player & Indoraptor see through it)
 * - Nearly silent pneumatic slide (0.25 volume, ZERO AI hearing alert)
 */
UCLASS()
class PRIMALSILENCE_API APSSlidingGlassDoor : public AActor, public IPSInteractableInterface
{
	GENERATED_BODY()

public:
	APSSlidingGlassDoor();

	virtual void Tick(float DeltaTime) override;

	virtual void OnInteract(AActor* Interactor) override;
	virtual bool SupportsMouseDrag() const override { return false; }
	virtual FText GetInteractPrompt() const override;

	UFUNCTION(BlueprintCallable, Category = "Door")
	void SetDoorOpen(bool bNewOpen, bool bImmediate = false);

	UFUNCTION(BlueprintCallable, Category = "Door")
	void PushOpenByRaptor(AActor* RaptorActor);

	UFUNCTION(BlueprintPure, Category = "Door")
	bool IsDoorOpen() const { return bIsOpen; }

	UFUNCTION(BlueprintPure, Category = "Door")
	float GetOpenProgress() const { return OpenProgress; }

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door")
	bool bIsOpen = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door", meta = (ClampMin = "0.5", ClampMax = "12.0"))
	float SlideSpeed = 3.4f;

	/** Distance each leaf slides outward along local Y when fully open (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door")
	float LeafSlideDistance = 132.0f;

	/** Soft pneumatic slide sound volume (nearly silent). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door|Audio", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float SlideAudioVolume = 0.25f;

protected:
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;

	void UpdateLeafPositions();
	void ApplyDoorMaterials();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USceneComponent> SceneRoot;

	// Outer aluminum frame (318 cm clear opening height, 280 cm overall width)
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> FrameTopMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> LeftJambMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> RightJambMesh;

	// Wall-mounted touch keypads on both sides so [E] always works even when fully slid open
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> FrontSwitchMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> BackSwitchMesh;

	// Bi-parting left & right glass door leaves
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USceneComponent> LeftLeafRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> LeftGlassVisualMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UBoxComponent> LeftGlassCollisionBox;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> LeftTopRailMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> LeftBottomRailMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> LeftMeetingStileMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USceneComponent> RightLeafRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> RightGlassVisualMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UBoxComponent> RightGlassCollisionBox;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> RightTopRailMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> RightBottomRailMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> RightMeetingStileMesh;

private:
	float OpenProgress = 0.0f;
	float ClosedLeftLeafY = -66.5f;
	float ClosedRightLeafY = 66.5f;
};
