#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "PSDinoGymGameMode.generated.h"

/**
 * GameMode for L_DinoGym_Showcase.
 * - Uses APSPlayerCharacter, APSDinoGymPlayerController, and APSDinoGymHUD
 * - Automatically enables Ghost/Invisible Mode on the player so they can inspect safely from any angle
 * - Puts all spawned APSRaptorCharacter actors into Showcase Mode and pauses standard Sector B AI
 */
UCLASS()
class PRIMALSILENCE_API APSDinoGymGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	APSDinoGymGameMode();

	virtual void BeginPlay() override;
	virtual void RestartPlayer(AController* NewPlayer) override;

protected:
	void ConfigureGymSession();
	void EnableGhostModeOnPlayer(AController* Controller);
};
