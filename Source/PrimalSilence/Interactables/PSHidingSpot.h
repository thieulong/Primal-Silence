#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PSHidingSpot.generated.h"

class APSPlayerCharacter;
class UBoxComponent;
class UPrimitiveComponent;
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

protected:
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

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USceneComponent> SceneRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UBoxComponent> HideVolume;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "HidingSpot")
	bool bPlayerInsideVolume = false;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "HidingSpot")
	bool bPlayerConcealed = false;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "HidingSpot")
	bool bEnteredUnseen = true;

private:
	TWeakObjectPtr<APSPlayerCharacter> TrackedPlayer;
};
