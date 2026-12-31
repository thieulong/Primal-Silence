#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "PSDinoGymPlayerController.generated.h"

class APSRaptorCharacter;
class APSTRexCharacter;
class UInputAction;
class UInputMappingContext;

/**
 * Interactive Showcase Controller for L_DinoGym_Showcase.
 * Programmatic Enhanced Input bindings for all dinosaur showcase keys:
 * 1..0, -, =, M (Roaming vs. Walk-in-Place), N (Cycle Audio Cues), I (Ghost Mode toggle).
 */
UCLASS()
class PRIMALSILENCE_API APSDinoGymPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	APSDinoGymPlayerController();

	virtual void BeginPlay() override;
	virtual void SetupInputComponent() override;

	UFUNCTION(BlueprintPure, Category = "DinoGym")
	int32 GetActiveActionIndex() const { return ActiveActionIndex; }

	UFUNCTION(BlueprintPure, Category = "DinoGym")
	FString GetActiveActionName() const;

	UFUNCTION(BlueprintPure, Category = "DinoGym")
	bool IsWalkInPlace() const { return bWalkInPlace; }

	UFUNCTION(BlueprintPure, Category = "DinoGym")
	FString GetLastAudioCueName() const { return LastAudioCueName; }

	UFUNCTION(BlueprintPure, Category = "DinoGym")
	int32 GetLastAudioCueIndex() const { return LastAudioCueIndex; }

	UFUNCTION(BlueprintPure, Category = "DinoGym")
	APSRaptorCharacter* GetShowcaseRaptor() const;

	UFUNCTION(BlueprintPure, Category = "DinoGym")
	APSTRexCharacter* GetShowcaseTRex() const;

	UFUNCTION(BlueprintPure, Category = "DinoGym")
	bool IsControllingTRex() const { return bControlTRex; }

	UFUNCTION(BlueprintPure, Category = "DinoGym")
	FString GetActiveDinoName() const { return bControlTRex ? TEXT("T-REX (EMBER 2025)") : TEXT("INDORAPTOR (JWE2)"); }

	UFUNCTION(BlueprintPure, Category = "DinoGym|Lighting")
	int32 GetBrightnessPresetIndex() const { return BrightnessPresetIndex; }

	UFUNCTION(BlueprintPure, Category = "DinoGym|Lighting")
	FString GetBrightnessPresetName() const;

	UFUNCTION(BlueprintPure, Category = "DinoGym|Lighting")
	float GetBrightnessPresetBias() const;

	static FString GetActionNameForIndex(int32 ActionIndex);

protected:
	void BuildGymInputMappings();
	void TriggerGymAction(int32 ActionIndex);

	void HandleAction1() { TriggerGymAction(1); }
	void HandleAction2() { TriggerGymAction(2); }
	void HandleAction3() { TriggerGymAction(3); }
	void HandleAction4() { TriggerGymAction(4); }
	void HandleAction5() { TriggerGymAction(5); }
	void HandleAction6() { TriggerGymAction(6); }
	void HandleAction7() { TriggerGymAction(7); }
	void HandleAction8() { TriggerGymAction(8); }
	void HandleAction9() { TriggerGymAction(9); }
	void HandleAction0() { TriggerGymAction(0); }
	void HandleActionMinus() { TriggerGymAction(10); }
	void HandleActionEquals() { TriggerGymAction(11); }
	void HandleActionU() { TriggerGymAction(12); }
	void HandleActionI() { TriggerGymAction(13); }
	void HandleActionO() { TriggerGymAction(14); }
	void HandleActionP() { TriggerGymAction(15); }
	void HandleToggleWalkInPlace();
	void HandleCycleAudioCue();
	void HandleToggleGhostMode();
	void HandleCycleBrightnessPreset();
	void HandleToggleActiveDino();
	void ApplyBrightnessPreset(bool bShowOnScreenMessage);

	UPROPERTY(Transient)
	TObjectPtr<UInputMappingContext> GymMappingContext;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> Action1;
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> Action2;
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> Action3;
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> Action4;
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> Action5;
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> Action6;
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> Action7;
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> Action8;
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> Action9;
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> Action0;
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> ActionMinus;
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> ActionEquals;
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> ActionU;
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> ActionI;
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> ActionO;
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> ActionP;
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> ActionToggleWalkInPlace;
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> ActionCycleAudioCue;
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> ActionToggleGhostMode;
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> ActionCycleBrightness;
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> ActionSwitchDino;

	mutable TWeakObjectPtr<APSRaptorCharacter> CachedRaptor;
	mutable TWeakObjectPtr<APSTRexCharacter> CachedTRex;
	bool bControlTRex = true;
	int32 ActiveActionIndex = 1;
	bool bWalkInPlace = false;
	int32 NextAudioCueIndex = 0;
	int32 LastAudioCueIndex = -1;
	FString LastAudioCueName = TEXT("None (Press [N])");
	int32 BrightnessPresetIndex = 0;
};
