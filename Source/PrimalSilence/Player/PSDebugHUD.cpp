#include "Player/PSDebugHUD.h"
#include "Player/PSPlayerCharacter.h"
#include "Player/PSPlayerController.h"
#include "Player/PSVisibilityComponent.h"
#include "Player/PSSignalTrackerComponent.h"
#include "AI/PSRaptorAIController.h"
#include "AI/PSRaptorCharacter.h"
#include "Core/PSGameMode.h"
#include "Interactables/PSExtractionBulkhead.h"

#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/World.h"
#include "EngineUtils.h"

APSDebugHUD::APSDebugHUD()
{
	bShowHUD = true;
	bShowDebugOverlay = false;
	bShowDinoStatusHUD = false;
}

void APSDebugHUD::ToggleDebugOverlay()
{
	bShowDebugOverlay = !bShowDebugOverlay;
	if (bShowDebugOverlay)
	{
		bShowHUD = true;
	}
}

void APSDebugHUD::ToggleDinoStatusHUD()
{
	bShowDinoStatusHUD = !bShowDinoStatusHUD;
	if (bShowDinoStatusHUD)
	{
		bShowHUD = true;
	}
}

void APSDebugHUD::TriggerCaptureFlash()
{
	if (const UWorld* World = GetWorld())
	{
		CaptureFlashStartTime = World->GetTimeSeconds();
	}
}

void APSDebugHUD::DrawHUD()
{
	Super::DrawHUD();

	if (!Canvas || !GetWorld())
	{
		return;
	}

	EPSMatchState MatchState = EPSMatchState::Playing;
	if (const APSGameMode* GM = Cast<APSGameMode>(GetWorld()->GetAuthGameMode()))
	{
		MatchState = GM->GetMatchState();
	}

	if (MatchState == EPSMatchState::Playing)
	{
		DrawCrosshairAndPrompt();
		DrawFlareCounter();
		DrawHudNoticeBanner();
	}
	else
	{
		DrawMatchStateBanner(MatchState);
	}

	DrawCaptureFlash();
	DrawGhostModeBanner();

	if (bShowDebugOverlay)
	{
		DrawDebugOverlay();
	}

	if (bShowDinoStatusHUD)
	{
		DrawDinoStatusHUD();
	}
}

void APSDebugHUD::DrawFlareCounter()
{
	const APSPlayerCharacter* PlayerChar = Cast<APSPlayerCharacter>(GetOwningPawn());
	if (!PlayerChar || !PlayerChar->IsFlareEquipped())
	{
		return;
	}

	UFont* Font = GEngine ? GEngine->GetMediumFont() : nullptr;
	FString CounterText = FString::Printf(TEXT("FLARES: %d / %d"), PlayerChar->GetFlareCount(), PlayerChar->GetMaxFlares());
	if (PlayerChar->IsHoldingLitFlare())
	{
		CounterText += FString::Printf(TEXT("  [LIT %.0fs]"), PlayerChar->GetHeldFlareRemainingTime());
	}

	float TextW = 0.0f;
	float TextH = 0.0f;
	GetTextSize(CounterText, TextW, TextH, Font, 1.15f);

	const float PadX = 14.0f;
	const float PadY = 8.0f;
	const float BoxW = TextW + PadX * 2.0f;
	const float BoxH = TextH + PadY * 2.0f;
	const float X = Canvas->ClipX - BoxW - 24.0f;
	const float Y = Canvas->ClipY - BoxH - 24.0f;

	const bool bLit = PlayerChar->IsHoldingLitFlare();
	const FLinearColor AccentColor = bLit
		? FLinearColor(1.0f, 0.22f, 0.14f, 0.95f)
		: FLinearColor(0.95f, 0.52f, 0.20f, 0.90f);
	const FLinearColor TextColor = bLit
		? FLinearColor(1.0f, 0.78f, 0.72f, 1.0f)
		: FLinearColor(0.96f, 0.92f, 0.86f, 0.98f);

	DrawRect(FLinearColor(0.03f, 0.03f, 0.04f, 0.72f), X, Y, BoxW, BoxH);
	DrawRect(AccentColor, X, Y, 4.0f, BoxH);
	DrawText(CounterText, TextColor, X + PadX, Y + PadY, Font, 1.15f);
}

void APSDebugHUD::DrawHudNoticeBanner()
{
	const APSPlayerCharacter* PlayerChar = Cast<APSPlayerCharacter>(GetOwningPawn());
	if (!PlayerChar)
	{
		return;
	}

	const FString Notice = PlayerChar->GetActiveHudNoticeText();
	if (Notice.IsEmpty())
	{
		return;
	}

	const float Alpha = PlayerChar->GetHudNoticeAlpha();
	UFont* Font = GEngine ? GEngine->GetMediumFont() : nullptr;

	float TextW = 0.0f;
	float TextH = 0.0f;
	GetTextSize(Notice, TextW, TextH, Font, 1.18f);

	const float CenterX = Canvas->ClipX * 0.5f;
	const float PadX = 18.0f;
	const float PadY = 9.0f;
	const float BoxW = TextW + PadX * 2.0f;
	const float BoxH = TextH + PadY * 2.0f;
	const float X = CenterX - BoxW * 0.5f;
	const float Y = 64.0f;

	DrawRect(FLinearColor(0.03f, 0.05f, 0.07f, 0.80f * Alpha), X, Y, BoxW, BoxH);
	DrawRect(FLinearColor(0.96f, 0.72f, 0.18f, 0.95f * Alpha), X, Y, 4.0f, BoxH);
	DrawText(Notice, FLinearColor(0.98f, 0.95f, 0.86f, Alpha), X + PadX, Y + PadY, Font, 1.18f);
}

void APSDebugHUD::DrawGhostModeBanner()
{
	const APSPlayerCharacter* PlayerChar = Cast<APSPlayerCharacter>(GetOwningPawn());
	if (!PlayerChar || !PlayerChar->IsGhostModeInvisible())
	{
		return;
	}

	UFont* Font = GEngine ? GEngine->GetMediumFont() : nullptr;
	const FString BannerText = TEXT("[X] GHOST MODE: INVISIBLE TO DINOSAUR");
	float TextW = 0.0f;
	float TextH = 0.0f;
	GetTextSize(BannerText, TextW, TextH, Font, 1.05f);

	const float X = 18.0f;
	const float Y = 18.0f;
	DrawRect(FLinearColor(0.04f, 0.14f, 0.18f, 0.78f), X - 10.0f, Y - 6.0f, TextW + 20.0f, TextH + 12.0f);
	DrawRect(FLinearColor(0.20f, 0.90f, 0.85f, 0.95f), X - 10.0f, Y - 6.0f, 4.0f, TextH + 12.0f);
	DrawText(BannerText, FLinearColor(0.35f, 0.96f, 0.92f, 1.0f), X, Y, Font, 1.05f);
}

void APSDebugHUD::DrawDinoStatusHUD()
{
	UWorld* World = GetWorld();
	if (!World || !Canvas)
	{
		return;
	}

	const APSPlayerCharacter* PlayerChar = Cast<APSPlayerCharacter>(GetOwningPawn());
	const bool bGhostActive = PlayerChar && PlayerChar->IsGhostModeInvisible();

	// Position in top-left corner, cleanly below the [X] GHOST MODE banner whenever active
	// (and to the right of the [Tab] debug panel if both happen to be open simultaneously)
	const float PanelX = bShowDebugOverlay ? 568.0f : 18.0f;
	const float PanelY = (!bShowDebugOverlay && bGhostActive) ? 54.0f : 16.0f;
	const float PanelW = 340.0f;
	const float LineH = 19.0f;

	UFont* MedFont = GEngine ? GEngine->GetMediumFont() : nullptr;
	UFont* SmallFont = GEngine ? GEngine->GetSmallFont() : nullptr;

	const APSRaptorCharacter* Raptor = nullptr;
	for (TActorIterator<APSRaptorCharacter> It(World); It; ++It)
	{
		if (*It)
		{
			Raptor = *It;
			break;
		}
	}

	const FLinearColor MutedGrey(0.55f, 0.58f, 0.62f, 0.92f);
	const FLinearColor LabelCol(0.76f, 0.80f, 0.84f, 0.95f);
	const FLinearColor ValueCol(0.94f, 0.96f, 0.98f, 0.98f);
	const FLinearColor SeesRed(1.0f, 0.22f, 0.18f, 1.0f);
	const FLinearColor ChaseBrightRed(1.0f, 0.10f, 0.08f, 1.0f);
	const FLinearColor HearsAmber(1.0f, 0.72f, 0.18f, 1.0f);
	const FLinearColor HeaderCyan(0.28f, 0.94f, 0.86f, 1.0f);

	if (!Raptor)
	{
		const float EmptyH = 52.0f;
		DrawRect(FLinearColor(0.02f, 0.03f, 0.05f, 0.82f), PanelX, PanelY, PanelW, EmptyH);
		DrawRect(HeaderCyan, PanelX, PanelY, 4.0f, EmptyH);
		DrawText(TEXT("DINO STATUS [H]"), HeaderCyan, PanelX + 12.0f, PanelY + 8.0f, MedFont, 0.95f);
		DrawText(TEXT("No Indoraptor in level"), MutedGrey, PanelX + 12.0f, PanelY + 28.0f, SmallFont, 1.0f);
		return;
	}

	const APSRaptorAIController* RaptorAI = Cast<APSRaptorAIController>(Raptor->GetController());
	const FString ModeStr = RaptorAI ? RaptorAI->GetDinoStatusSubState() : RaptorStateToString(Raptor->GetCurrentState()).ToUpper();
	const bool bBentDown = Raptor->IsBentDownCamping() || (RaptorAI && RaptorAI->IsBentDownCamping());
	const bool bStaringDown = RaptorAI && RaptorAI->IsStaringDownPlayer();
	const bool bSeesMe = RaptorAI && RaptorAI->HasVisualOnPlayer();
	const bool bChasingMe = RaptorAI && RaptorAI->IsChasingPlayer();

	FString HeardTag;
	float HeardAge = 0.0f;
	const bool bHearsMe = RaptorAI && RaptorAI->HeardPlayerRecently(HeardTag, HeardAge);

	const FString PostureStr = bBentDown
		? TEXT("BENT-DOWN")
		: (Raptor->IsQuadrupedStance() ? TEXT("4-LEGGED (QUADRUPED)") : TEXT("BIPEDAL"));

	const float DistMeters = PlayerChar
		? (FVector::Dist(PlayerChar->GetActorLocation(), Raptor->GetActorLocation()) / 100.0f)
		: 0.0f;
	const float SpeedCmS = Raptor->GetVelocity().Size2D();

	FString ExtrasStr = FString::Printf(TEXT("Speed: %.0f cm/s"), SpeedCmS);
	if (Raptor->IsFlinching())
	{
		ExtrasStr += TEXT(" | FLINCHING");
	}
	if (bGhostActive)
	{
		ExtrasStr += TEXT(" | GHOST MODE");
	}

	const FLinearColor AccentColor = (bChasingMe || bStaringDown)
		? ChaseBrightRed
		: ((bSeesMe || bHearsMe || bBentDown) ? HearsAmber : HeaderCyan);

	const FLinearColor ModeColor = (bChasingMe || bStaringDown)
		? ChaseBrightRed
		: (bBentDown ? HearsAmber : ValueCol);

	const float PanelH = 28.0f + 7.0f * LineH + 10.0f;

	// Dark translucent tactical panel + crisp left accent bar + subtle header divider
	DrawRect(FLinearColor(0.02f, 0.03f, 0.05f, 0.84f), PanelX, PanelY, PanelW, PanelH);
	DrawRect(AccentColor, PanelX, PanelY, 4.0f, PanelH);
	DrawRect(FLinearColor(AccentColor.R, AccentColor.G, AccentColor.B, 0.28f), PanelX + 10.0f, PanelY + 26.0f, PanelW - 20.0f, 1.0f);

	DrawText(TEXT("DINO STATUS [H]"), HeaderCyan, PanelX + 12.0f, PanelY + 6.0f, MedFont, 0.96f);

	float CurY = PanelY + 32.0f;
	auto DrawRow = [&](const TCHAR* Label, const FString& Value, const FLinearColor& ValColor)
	{
		DrawText(Label, LabelCol, PanelX + 12.0f, CurY, SmallFont, 1.02f);
		DrawText(Value, ValColor, PanelX + 114.0f, CurY, SmallFont, 1.02f);
		CurY += LineH;
	};

	DrawRow(TEXT("Mode / State:"), ModeStr, ModeColor);
	DrawRow(TEXT("Posture:"), PostureStr, bBentDown ? HearsAmber : ValueCol);
	DrawRow(TEXT("Sees Me:"), bSeesMe ? TEXT("YES") : TEXT("NO"), bSeesMe ? SeesRed : MutedGrey);
	DrawRow(TEXT("Hears Me:"),
		bHearsMe ? FString::Printf(TEXT("YES (%s, %.1fs ago)"), *HeardTag, HeardAge) : TEXT("NO"),
		bHearsMe ? HearsAmber : MutedGrey);
	DrawRow(TEXT("Chasing Me:"), bChasingMe ? TEXT("YES") : TEXT("NO"), bChasingMe ? ChaseBrightRed : MutedGrey);
	DrawRow(TEXT("Distance:"), FString::Printf(TEXT("%.1f m"), DistMeters), (DistMeters < 10.0f) ? SeesRed : ValueCol);
	DrawRow(TEXT("Extras:"), ExtrasStr, bGhostActive ? HeaderCyan : LabelCol);
}

void APSDebugHUD::DrawCrosshairAndPrompt()
{
	const float CenterX = Canvas->ClipX * 0.5f;
	const float CenterY = Canvas->ClipY * 0.5f;

	// Subtle 4x4 crosshair dot
	DrawRect(FLinearColor(1.0f, 1.0f, 1.0f, 0.55f), CenterX - 2.0f, CenterY - 2.0f, 4.0f, 4.0f);

	const APSPlayerCharacter* PlayerChar = Cast<APSPlayerCharacter>(GetOwningPawn());
	if (!PlayerChar)
	{
		return;
	}

	UFont* Font = GEngine ? GEngine->GetMediumFont() : nullptr;

	// Diegetic interact prompt when looking at an interactable (or nearby pickup: flare / access card)
	const FText Prompt = PlayerChar->GetCurrentInteractPrompt();
	const FText PickupPrompt = PlayerChar->GetPickupPrompt();
	float NextPromptY = CenterY + 28.0f;

	if (!Prompt.IsEmpty())
	{
		const FString PromptStr = Prompt.ToString();
		float TextW = 0.0f;
		float TextH = 0.0f;
		GetTextSize(PromptStr, TextW, TextH, Font, 1.0f);

		const float X = CenterX - TextW * 0.5f;
		const float Y = NextPromptY;

		DrawRect(FLinearColor(0.0f, 0.0f, 0.0f, 0.45f), X - 10.0f, Y - 4.0f, TextW + 20.0f, TextH + 8.0f);
		DrawText(PromptStr, FLinearColor(0.95f, 0.95f, 0.95f, 0.95f), X, Y, Font, 1.0f);
		NextPromptY += TextH + 14.0f;
	}

	if (!PickupPrompt.IsEmpty())
	{
		const FString PickupStr = PickupPrompt.ToString();
		float TextW = 0.0f;
		float TextH = 0.0f;
		GetTextSize(PickupStr, TextW, TextH, Font, 1.0f);

		const float X = CenterX - TextW * 0.5f;
		const float Y = NextPromptY;

		DrawRect(FLinearColor(0.06f, 0.02f, 0.02f, 0.55f), X - 10.0f, Y - 4.0f, TextW + 20.0f, TextH + 8.0f);
		DrawRect(FLinearColor(0.95f, 0.22f, 0.14f, 0.90f), X - 10.0f, Y - 4.0f, 3.0f, TextH + 8.0f);
		DrawText(PickupStr, FLinearColor(1.0f, 0.78f, 0.72f, 0.98f), X, Y, Font, 1.0f);
		NextPromptY += TextH + 14.0f;
	}

	// Subtle ignition feedback when striking a flare
	if (PlayerChar->IsIgnitingFlare())
	{
		const FString IgniteStr = TEXT("Igniting Flare...");
		float TextW = 0.0f;
		float TextH = 0.0f;
		GetTextSize(IgniteStr, TextW, TextH, Font, 1.0f);

		const float X = CenterX - TextW * 0.5f;
		const float Y = FMath::Max(CenterY + 62.0f, NextPromptY);
		DrawText(IgniteStr, FLinearColor(1.0f, 0.35f, 0.25f, 0.9f), X, Y, Font, 1.0f);
		NextPromptY = Y + TextH + 10.0f;
	}

	// Crisp temporary Flare surface-tap feedback (visible even when [Tab] debug overlay is off)
	const FString TapCue = PlayerChar->GetActiveTapCueText();
	if (!TapCue.IsEmpty())
	{
		const float Alpha = PlayerChar->GetTapCueAlpha();
		float TextW = 0.0f;
		float TextH = 0.0f;
		GetTextSize(TapCue, TextW, TextH, Font, 1.05f);

		const float X = CenterX - TextW * 0.5f;
		const float Y = FMath::Max(CenterY + 64.0f, NextPromptY);

		DrawRect(FLinearColor(0.05f, 0.06f, 0.08f, 0.62f * Alpha), X - 12.0f, Y - 5.0f, TextW + 24.0f, TextH + 10.0f);
		DrawRect(FLinearColor(0.95f, 0.68f, 0.22f, 0.92f * Alpha), X - 12.0f, Y - 5.0f, 3.0f, TextH + 10.0f);
		DrawText(TapCue, FLinearColor(0.98f, 0.86f, 0.58f, Alpha), X, Y, Font, 1.05f);
	}
}

void APSDebugHUD::DrawMatchStateBanner(EPSMatchState MatchState)
{
	const float ScreenW = Canvas->ClipX;
	const float ScreenH = Canvas->ClipY;
	const bool bCaptured = (MatchState == EPSMatchState::Captured);

	if (bCaptured)
	{
		const UWorld* World = GetWorld();
		const float ElapsedSinceCapture = World ? (World->GetTimeSeconds() - CaptureFlashStartTime) : 1.0f;
		// Let the face-to-face jumpscare lunge & bite play for 0.55s, then cut INSTANTLY to solid opaque black
		// so the player never sees inside the Indoraptor's mesh!
		if (CaptureFlashStartTime >= 0.0f && ElapsedSinceCapture < 0.55f)
		{
			return;
		}
		DrawRect(FLinearColor(0.0f, 0.0f, 0.0f, 1.0f), 0.0f, 0.0f, ScreenW, ScreenH);
	}
	else
	{
		DrawRect(FLinearColor(0.0f, 0.0f, 0.0f, 0.72f), 0.0f, 0.0f, ScreenW, ScreenH);
	}

	UFont* LargeFont = GEngine ? GEngine->GetLargeFont() : nullptr;
	UFont* MediumFont = GEngine ? GEngine->GetMediumFont() : nullptr;

	const FString Title = bCaptured ? TEXT("CAPTURED") : TEXT("Research Facility Escaped");
	const FLinearColor TitleColor = bCaptured
		? FLinearColor(0.95f, 0.15f, 0.12f, 1.0f)
		: FLinearColor(0.18f, 0.92f, 0.42f, 1.0f);

	const FString Subtext = TEXT("Press [R] to Restart Run");

	float TitleW = 0.0f;
	float TitleH = 0.0f;
	GetTextSize(Title, TitleW, TitleH, LargeFont, 2.0f);

	float SubW = 0.0f;
	float SubH = 0.0f;
	GetTextSize(Subtext, SubW, SubH, MediumFont, 1.2f);

	DrawText(Title, TitleColor, (ScreenW - TitleW) * 0.5f, ScreenH * 0.42f, LargeFont, 2.0f);
	DrawText(Subtext, FLinearColor(0.92f, 0.92f, 0.92f, 1.0f), (ScreenW - SubW) * 0.5f, ScreenH * 0.42f + TitleH + 20.0f, MediumFont, 1.2f);
}

void APSDebugHUD::DrawCaptureFlash()
{
	const UWorld* World = GetWorld();
	if (!World || !Canvas)
	{
		return;
	}

	const float Elapsed = World->GetTimeSeconds() - CaptureFlashStartTime;
	if (Elapsed < 0.0f || Elapsed >= 0.55f)
	{
		// At >= 0.55s the instant opaque black death screen in DrawMatchStateBanner owns the viewport
		return;
	}

	// Brief visceral red impact flash right as the bite snaps shut (0.42s - 0.55s)
	if (Elapsed >= 0.42f)
	{
		const float ScreenW = Canvas->ClipX;
		const float ScreenH = Canvas->ClipY;
		const float Alpha = FMath::Lerp(0.0f, 0.85f, (Elapsed - 0.42f) / 0.13f);
		DrawRect(FLinearColor(0.75f, 0.02f, 0.01f, Alpha), 0.0f, 0.0f, ScreenW, ScreenH);
	}
}

void APSDebugHUD::DrawDebugOverlay()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	UFont* SmallFont = GEngine ? GEngine->GetSmallFont() : nullptr;
	const APSPlayerCharacter* PlayerChar = Cast<APSPlayerCharacter>(GetOwningPawn());
	const APSGameMode* GameMode = Cast<APSGameMode>(World->GetAuthGameMode());

	TArray<FString> Lines;
	Lines.Add(TEXT("=== PRIMAL SILENCE DEBUG [Tab] ==="));

	// Player Stance, Stamina, Stealth, Flares
	if (PlayerChar)
	{
		FString StanceStr = TEXT("Standing");
		if (PlayerChar->bIsCrouched)
		{
			StanceStr = TEXT("Crouched");
		}
		else if (PlayerChar->IsSprinting())
		{
			StanceStr = TEXT("Sprinting");
		}

		Lines.Add(FString::Printf(TEXT("Stance: %s | Speed: %.0f cm/s | Stamina: %.0f / %.0f"),
			*StanceStr,
			PlayerChar->GetVelocity().Size2D(),
			PlayerChar->GetStamina(),
			PlayerChar->GetMaxStamina()));

		if (const UPSVisibilityComponent* VisComp = PlayerChar->GetVisibilityComponent())
		{
			const FPSPlayerStealthSnapshot Snap = VisComp->GetStealthSnapshot();
			Lines.Add(FString::Printf(TEXT("Illumination: %.2f | Hidden: %s | Peeking: %s | HeadYaw: %+.0f deg"),
				Snap.IlluminationScore,
				Snap.bIsHidden ? TEXT("YES") : TEXT("NO"),
				Snap.bIsPeeking ? TEXT("YES") : TEXT("NO"),
				PlayerChar->GetHeadYawOffset()));
		}

		FString FlareStatus = PlayerChar->IsFlareEquipped() ? TEXT("HELD UNLIT") : TEXT("Holstered");
		if (PlayerChar->IsHoldingLitFlare())
		{
			FlareStatus = FString::Printf(TEXT("HELD LIT (%.1fs)"), PlayerChar->GetHeldFlareRemainingTime());
		}
		else if (PlayerChar->IsIgnitingFlare())
		{
			FlareStatus = FString::Printf(TEXT("IGNITING %.0f%%"), PlayerChar->GetFlareIgniteProgress() * 100.0f);
		}

		Lines.Add(FString::Printf(TEXT("Flares [1]: %d / %d (%s) | Tap Chain [LMB]: x%d | Card [3]: %s"),
			PlayerChar->GetFlareCount(),
			PlayerChar->GetMaxFlares(),
			*FlareStatus,
			PlayerChar->GetTapChainCount(),
			PlayerChar->HasAccessCard() ? (PlayerChar->IsAccessCardEquipped() ? TEXT("HELD") : TEXT("OWNED")) : TEXT("NONE")));

		if (const UPSSignalTrackerComponent* Tracker = PlayerChar->GetSignalTrackerComponent())
		{
			Lines.Add(FString::Printf(TEXT("Sci-Fi Tablet [2]: %s | Range: %.1fm%s"),
				Tracker->IsTrackerRaised() ? TEXT("EQUIPPED") : TEXT("HOLSTERED"),
				Tracker->GetTargetDistance() / 100.0f,
				Tracker->IsInterferenceActive() ? TEXT(" [STATIC!]") : TEXT("")));
		}
		Lines.Add(TEXT("Keys: [1]Flare [2]Tablet [3]Card [F]Light Flare [G]Pickup/Throw [LMB]Tap/Drag [R]Interact [Q/E]Peek [X]Ghost [B]Light [H]Dino HUD"));
	}

	// Objectives & Extraction
	if (GameMode)
	{
		int32 Powered = 0;
		int32 Total = 0;
		GameMode->GetActiveBreakersStatus(Powered, Total);
		Lines.Add(FString::Printf(TEXT("Active Breakers: %d / %d"), Powered, Total));
	}

	for (TActorIterator<APSExtractionBulkhead> It(World); It; ++It)
	{
		const APSExtractionBulkhead* Bulkhead = *It;
		if (!Bulkhead)
		{
			continue;
		}

		FString BulkheadStatus = TEXT("LOCKED");
		if (Bulkhead->IsOpen())
		{
			BulkheadStatus = TEXT("OPEN (EXTRACT!)");
		}
		else if (Bulkhead->IsGrinding())
		{
			BulkheadStatus = FString::Printf(TEXT("GRINDING (%.1fs left)"), Bulkhead->GetRemainingGrindTime());
		}
		else if (Bulkhead->AreBreakersUnlocked())
		{
			BulkheadStatus = TEXT("UNLOCKED (PULL OVERRIDE)");
		}

		Lines.Add(FString::Printf(TEXT("Extraction Bulkhead: %s"), *BulkheadStatus));
		break;
	}

	// Raptor AI State, Live Sight Diagnostic & Distance
	bool bFoundRaptor = false;
	const bool bGhostActive = PlayerChar && PlayerChar->IsGhostModeInvisible();
	for (TActorIterator<APSRaptorCharacter> It(World); It; ++It)
	{
		const APSRaptorCharacter* Raptor = *It;
		if (!Raptor)
		{
			continue;
		}

		bFoundRaptor = true;
		const APSRaptorAIController* RaptorAI = Cast<APSRaptorAIController>(Raptor->GetController());
		const bool bSeesPlayer = RaptorAI && RaptorAI->HasVisualOnPlayer();
		const FString SubStatus = RaptorAI ? RaptorAI->GetAIDebugSubStatus() : FString();
		const float DistMeters = PlayerChar ? (FVector::Dist(PlayerChar->GetActorLocation(), Raptor->GetActorLocation()) / 100.0f) : 0.0f;
		Lines.Add(FString::Printf(TEXT("Raptor %s%s | SeesPlayer: %s | Dist: %.1fm | GhostMode: %s%s"),
			*RaptorStateToString(Raptor->GetCurrentState()),
			SubStatus.IsEmpty() ? TEXT("") : *FString::Printf(TEXT(" [%s]"), *SubStatus),
			bSeesPlayer ? TEXT("YES") : TEXT("NO"),
			DistMeters,
			bGhostActive ? TEXT("ON") : TEXT("OFF"),
			Raptor->IsFlinching() ? TEXT(" [FLINCHING]") : TEXT("")));
		break;
	}
	if (!bFoundRaptor)
	{
		Lines.Add(TEXT("Raptor AI: NONE IN LEVEL"));
	}

	if (const APSPlayerController* PSController = Cast<APSPlayerController>(GetOwningPlayerController()))
	{
		Lines.Add(FString::Printf(TEXT("Lighting [B]: %s (%+.1f EV)"),
			*PSController->GetBrightnessPresetName(),
			PSController->GetBrightnessPresetBias()));
	}

	// Recent noise pings
	if (PlayerChar)
	{
		const TArray<FPSNoiseDebugPing>& Pings = PlayerChar->GetRecentNoisePings();
		const float Now = World->GetTimeSeconds();
		Lines.Add(FString::Printf(TEXT("Recent Noise Pings (%d):"), Pings.Num()));

		const int32 StartIdx = FMath::Max(0, Pings.Num() - 5);
		for (int32 i = Pings.Num() - 1; i >= StartIdx; --i)
		{
			const FPSNoiseDebugPing& Ping = Pings[i];
			const float Age = FMath::Max(0.0f, Now - Ping.Timestamp);
			Lines.Add(FString::Printf(TEXT("  - %s | Loud: %.2f | %.1fs ago"), *Ping.Tag.ToString(), Ping.Loudness, Age));
		}

		// Project 3D noise ping markers onto viewport
		for (const FPSNoiseDebugPing& Ping : Pings)
		{
			const FVector ScreenPos = Project(Ping.Location + FVector(0.0f, 0.0f, 35.0f));
			if (ScreenPos.Z > 0.0f)
			{
				const float AgeAlpha = FMath::Clamp(1.0f - (Now - Ping.Timestamp) / 8.0f, 0.1f, 1.0f);
				const FLinearColor PingColor(1.0f, 0.72f, 0.18f, AgeAlpha);
				DrawRect(PingColor, ScreenPos.X - 4.0f, ScreenPos.Y - 4.0f, 8.0f, 8.0f);
				DrawText(FString::Printf(TEXT("%s (%.2f)"), *Ping.Tag.ToString(), Ping.Loudness),
					PingColor, ScreenPos.X + 8.0f, ScreenPos.Y - 6.0f, SmallFont, 0.9f);
			}
		}
	}

	// Draw compact panel background
	const float PanelX = 16.0f;
	const float PanelY = 16.0f;
	const float LineHeight = 16.0f;
	const float PanelW = 540.0f;
	const float PanelH = 14.0f + Lines.Num() * LineHeight;

	DrawRect(FLinearColor(0.02f, 0.03f, 0.05f, 0.76f), PanelX, PanelY, PanelW, PanelH);

	float CurY = PanelY + 8.0f;
	for (int32 i = 0; i < Lines.Num(); ++i)
	{
		const FLinearColor LineColor = (i == 0)
			? FLinearColor(0.35f, 0.92f, 0.85f, 1.0f)
			: FLinearColor(0.92f, 0.94f, 0.96f, 0.95f);
		DrawText(Lines[i], LineColor, PanelX + 10.0f, CurY, SmallFont, 1.0f);
		CurY += LineHeight;
	}
}

FString APSDebugHUD::RaptorStateToString(EPSRaptorState State)
{
	switch (State)
	{
	case EPSRaptorState::Patrol:			return TEXT("Patrol");
	case EPSRaptorState::Investigate:		return TEXT("Investigate");
	case EPSRaptorState::SuspiciousLockOn:	return TEXT("SuspiciousLockOn");
	case EPSRaptorState::StalkAmbush:		return TEXT("StalkAmbush");
	case EPSRaptorState::Chase:				return TEXT("Chase");
	case EPSRaptorState::Search:			return TEXT("Search");
	default:								return TEXT("Unknown");
	}
}
