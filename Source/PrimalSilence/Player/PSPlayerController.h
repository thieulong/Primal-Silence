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

	UFUNCTION(BlueprintPure, Category = "Debug|Lighting")
	int32 GetBrightnessPresetIndex() const { return BrightnessPresetIndex; }

	UFUNCTION(BlueprintPure, Category = "Debug|Lighting")
	FString GetBrightnessPresetName() const;

	UFUNCTION(BlueprintPure, Category = "Debug|Lighting")
	float GetBrightnessPresetBias() const;

protected:
	void BuildControllerInputMappings();
	void HandleToggleDebugHUD();
	void HandleToggleGhostMode();
	void HandleCycleBrightnessPreset();
	void ApplyBrightnessPreset(bool bShowOnScreenMessage);
	void HandleRestartRun();
	void HandleTapSurface();

	UPROPERTY(Transient)
	TObjectPtr<UInputMappingContext> ControllerMappingContext;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> ToggleDebugHUDAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> ToggleGhostModeAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> CycleBrightnessAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> RestartRunAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> TapSurfaceAction;

	int32 BrightnessPresetIndex = 0;
};
