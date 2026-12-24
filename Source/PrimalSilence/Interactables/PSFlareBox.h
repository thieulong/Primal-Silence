#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Interactables/PSInteractableInterface.h"
#include "PSFlareBox.generated.h"

class UPointLightComponent;
class UStaticMeshComponent;

UCLASS()
class PRIMALSILENCE_API APSFlareBox : public AActor, public IPSInteractableInterface
{
	GENERATED_BODY()

public:
	APSFlareBox();

	virtual void OnInteract(AActor* Interactor) override;
	virtual FText GetInteractPrompt() const override;

	UFUNCTION(BlueprintPure, Category = "FlareBox")
	bool IsBroken() const { return bIsBroken; }

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "FlareBox")
	bool bIsBroken = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FlareBox|Noise")
	float BreakNoiseLoudness = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FlareBox|Noise")
	float BreakNoiseMaxRange = 4500.0f;

protected:
	virtual void BeginPlay() override;

	void UpdateVisuals();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USceneComponent> SceneRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> BoxHousingMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> GlassPanelMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> InnerFlareMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UPointLightComponent> AccentLight;
};
