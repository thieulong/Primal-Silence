#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "Core/PSTypes.h"
#include "PSGameMode.generated.h"

class APSBreakerTerminal;
class APSExtractionBulkhead;
class APSMouseDragDoor;

UCLASS()
class PRIMALSILENCE_API APSGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	APSGameMode();

	virtual void BeginPlay() override;

	/** Runs the Sector B replayability randomizer (jams 2 of 4 secondary doors, activates 2 of 3 breakers). */
	UFUNCTION(BlueprintCallable, Category = "PrimalSilence|Run")
	void InitializeRunRandomizer();

	UFUNCTION(BlueprintCallable, Category = "PrimalSilence|Match")
	void NotifyPlayerCaptured();

	UFUNCTION(BlueprintCallable, Category = "PrimalSilence|Match")
	void NotifyPlayerExtracted();

	UFUNCTION(BlueprintCallable, Category = "PrimalSilence|Match")
	void RestartRun();

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "PrimalSilence|Objectives")
	void GetActiveBreakersStatus(int32& OutPowered, int32& OutTotal) const;

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "PrimalSilence|Match")
	EPSMatchState GetMatchState() const { return MatchState; }

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "PrimalSilence|Objectives")
	bool AreAllBreakersPowered() const { return ActiveBreakersTotal > 0 && ActiveBreakersPowered >= ActiveBreakersTotal; }

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "PrimalSilence|Objectives")
	int32 GetActiveBreakersPowered() const { return ActiveBreakersPowered; }

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "PrimalSilence|Objectives")
	int32 GetActiveBreakersTotal() const { return ActiveBreakersTotal; }

	bool IsRunRandomizerInitialized() const { return bRunRandomizerInitialized; }

protected:
	UFUNCTION()
	void HandleBreakerPowered(APSBreakerTerminal* Terminal);

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PrimalSilence|Run")
	int32 NumSecondaryDoorsToJam = 2;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PrimalSilence|Run")
	int32 NumBreakersToActivate = 2;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "PrimalSilence|Match")
	EPSMatchState MatchState = EPSMatchState::Playing;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "PrimalSilence|Objectives")
	int32 ActiveBreakersTotal = 2;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "PrimalSilence|Objectives")
	int32 ActiveBreakersPowered = 0;

private:
	bool bRunRandomizerInitialized = false;

	TSet<TWeakObjectPtr<APSBreakerTerminal>> PoweredBreakers;
};
