#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "PSDinoGymHUD.generated.h"

/**
 * Clean translucent left-side key legend HUD for L_DinoGym_Showcase.
 * Displays all showcase keys (1..0, -, =, M, N), active mode/action,
 * Roaming vs. Walk-in-Place status, and last triggered audio cue name.
 */
UCLASS()
class PRIMALSILENCE_API APSDinoGymHUD : public AHUD
{
	GENERATED_BODY()

public:
	APSDinoGymHUD();

	virtual void DrawHUD() override;

protected:
	void DrawCrosshairAndPrompt();
	void DrawGymLegendPanel();
};
