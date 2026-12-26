#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PSAccessCardPickup.generated.h"

class APSPlayerCharacter;
class UPointLightComponent;
class USceneComponent;
class USphereComponent;
class UStaticMeshComponent;

UCLASS()
class PRIMALSILENCE_API APSAccessCardPickup : public AActor
{
	GENERATED_BODY()

public:
	APSAccessCardPickup();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;

	UFUNCTION(BlueprintCallable, Category = "PrimalSilence|Mission")
	void OnPickedUp(APSPlayerCharacter* Player);

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "PrimalSilence|Mission")
	bool IsPickedUp() const { return bIsPickedUp; }

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "PrimalSilence|Mission")
	FText GetPickupPrompt() const;

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USceneComponent> SceneRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> CardMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USphereComponent> PickupProximitySphere;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UPointLightComponent> GlintLight;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Mission")
	bool bIsPickedUp = false;

private:
	float GlintPulseTime = 0.0f;
};
