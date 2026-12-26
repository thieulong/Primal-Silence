#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "Core/PSTypes.h"
#include "PSDebugHUD.generated.h"

UCLASS()
class PRIMALSILENCE_API APSDebugHUD : public AHUD
{
	GENERATED_BODY()

public:
	APSDebugHUD();

	virtual void DrawHUD() override;

	UFUNCTION(BlueprintCallable, Category = "HUD")
	void ToggleDebugOverlay();

	UFUNCTION(BlueprintCallable, Category = "HUD")
	void TriggerCaptureFlash();

	UFUNCTION(BlueprintPure, Category = "HUD")
	bool IsDebugOverlayVisible() const { return bShowDebugOverlay; }

protected:
	void DrawCrosshairAndPrompt();
	void DrawFlareCounter();
	void DrawHudNoticeBanner();
	void DrawGhostModeBanner();
	void DrawMatchStateBanner(EPSMatchState MatchState);
	void DrawCaptureFlash();
	void DrawDebugOverlay();

	static FString RaptorStateToString(EPSRaptorState State);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "HUD")
	bool bShowDebugOverlay = false;

	float CaptureFlashStartTime = -10.0f;
	float CaptureFlashDuration = 0.65f;
};
