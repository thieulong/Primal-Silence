#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "PSPlayerController.generated.h"

class UInputMappingContext;
class UInputAction;

UCLASS()
class PRIMALSILENCE_API APSPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	APSPlayerController();

	virtual void BeginPlay() override;
	virtual void SetupInputComponent() override;

protected:
	void BuildControllerInputMappings();
	void HandleToggleDebugHUD();
	void HandleToggleGhostMode();
	void HandleRestartRun();

	UPROPERTY(Transient)
	TObjectPtr<UInputMappingContext> ControllerMappingContext;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> ToggleDebugHUDAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> ToggleGhostModeAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> RestartRunAction;
};
