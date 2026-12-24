#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PSHidingSpot.generated.h"

class APSPlayerCharacter;
class UBoxComponent;
class UMaterialInstanceDynamic;
class UPointLightComponent;
class UPrimitiveComponent;
class UStaticMeshComponent;
struct FHitResult;

UCLASS()
class PRIMALSILENCE_API APSHidingSpot : public AActor
{
	GENERATED_BODY()

public:
	APSHidingSpot();

	virtual void Tick(float DeltaTime) override;

	UFUNCTION(BlueprintPure, Category = "HidingSpot")
	bool IsPlayerConcealed() const { return bPlayerConcealed; }

	UFUNCTION(BlueprintPure, Category = "HidingSpot")
	bool WasEnteredUnseen() const { return bEnteredUnseen; }

	UFUNCTION(BlueprintPure, Category = "HidingSpot")
	FVector GetSearchCheckLocation() const;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HidingSpot")
	FName SpotLabel = TEXT("Under-Desk Hide");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HidingSpot")
	FVector HideBoxExtent = FVector(90.0f, 90.0f, 65.0f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HidingSpot|Visuals")
	bool bShowDiegeticCue = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HidingSpot|Visuals")
	FLinearColor DiegeticCueColor = FLinearColor(0.22f, 0.78f, 0.85f, 1.0f);

	// Keep dim enough to preserve shadow stealth and never trigger PSVisibilityComponent floodlight illumination.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HidingSpot|Visuals", meta = (ClampMin = "0.0", ClampMax = "800.0"))
	float DiegeticCueIntensity = 600.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HidingSpot|Visuals", meta = (ClampMin = "50.0", ClampMax = "250.0"))
	float DiegeticCueRadius = 220.0f;

protected:
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;

	UFUNCTION()
	void HandleVolumeBeginOverlap(
		UPrimitiveComponent* OverlappedComponent,
		AActor* OtherActor,
		UPrimitiveComponent* OtherComp,
		int32 OtherBodyIndex,
		bool bFromSweep,
		const FHitResult& SweepResult);

	UFUNCTION()
	void HandleVolumeEndOverlap(
		UPrimitiveComponent* OverlappedComponent,
		AActor* OtherActor,
		UPrimitiveComponent* OtherComp,
		int32 OtherBodyIndex);

	bool DoesAnyRaptorHaveLOS(const AActor* PlayerActor) const;
	void SetPlayerConcealedState(APSPlayerCharacter* PlayerChar, bool bNewConcealed, bool bNewEnteredUnseen);
	void UpdateDiegeticCueVisuals();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USceneComponent> SceneRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UBoxComponent> HideVolume;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> FloorClearanceStripMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UPointLightComponent> DiegeticCueLight;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "HidingSpot")
	bool bPlayerInsideVolume = false;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "HidingSpot")
	bool bPlayerConcealed = false;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "HidingSpot")
	bool bEnteredUnseen = true;

private:
	TWeakObjectPtr<APSPlayerCharacter> TrackedPlayer;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> FloorStripMaterial;
};
