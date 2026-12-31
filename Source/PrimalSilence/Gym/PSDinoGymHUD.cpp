#include "Gym/PSDinoGymHUD.h"

#include "Core/PSAudioHelper.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Gym/PSDinoGymPlayerController.h"
#include "Player/PSPlayerCharacter.h"

APSDinoGymHUD::APSDinoGymHUD()
{
}

void APSDinoGymHUD::DrawHUD()
{
	Super::DrawHUD();

	if (!Canvas || !GetWorld())
	{
		return;
	}

	DrawCrosshairAndPrompt();
	DrawGymLegendPanel();
}

void APSDinoGymHUD::DrawCrosshairAndPrompt()
{
	const float CenterX = Canvas->ClipX * 0.5f;
	const float CenterY = Canvas->ClipY * 0.5f;

	// Clean subtle crosshair dot
	DrawRect(FLinearColor(1.0f, 1.0f, 1.0f, 0.55f), CenterX - 2.0f, CenterY - 2.0f, 4.0f, 4.0f);

	const APSPlayerCharacter* PlayerChar = Cast<APSPlayerCharacter>(GetOwningPawn());
	if (!PlayerChar)
	{
		return;
	}

	const FText Prompt = PlayerChar->GetCurrentInteractPrompt();
	if (!Prompt.IsEmpty())
	{
		UFont* MediumFont = GEngine ? GEngine->GetMediumFont() : nullptr;
		const FString PromptStr = Prompt.ToString();
		float TextW = 0.0f;
		float TextH = 0.0f;
		constexpr float PromptScale = 1.50f;
		GetTextSize(PromptStr, TextW, TextH, MediumFont, PromptScale);

		const float X = CenterX - TextW * 0.5f;
		const float Y = CenterY + 34.0f;
		DrawRect(FLinearColor(0.02f, 0.04f, 0.06f, 0.72f), X - 16.0f, Y - 8.0f, TextW + 32.0f, TextH + 16.0f);
		DrawText(PromptStr, FLinearColor(0.95f, 0.97f, 1.0f, 0.98f), X, Y, MediumFont, PromptScale);
	}
}

void APSDinoGymHUD::DrawGymLegendPanel()
{
	const APSDinoGymPlayerController* GymPC = Cast<APSDinoGymPlayerController>(GetOwningPlayerController());
	const APSPlayerCharacter* PlayerChar = Cast<APSPlayerCharacter>(GetOwningPawn());
	UFont* SmallFont = GEngine ? GEngine->GetSmallFont() : nullptr;

	const int32 ActiveAction = GymPC ? GymPC->GetActiveActionIndex() : 1;
	const FString ActiveActionName = GymPC ? GymPC->GetActiveActionName() : TEXT("Patrol (4-Legged)");
	const bool bWalkInPlace = GymPC ? GymPC->IsWalkInPlace() : false;
	const FString LastAudioName = GymPC ? GymPC->GetLastAudioCueName() : TEXT("None (Press [N])");
	const int32 LastAudioIdx = GymPC ? GymPC->GetLastAudioCueIndex() : -1;
	const int32 TotalCues = FMath::Max(1, UPSAudioHelper::GetRaptorAudioCueCount());
	const bool bGhost = PlayerChar ? PlayerChar->IsGhostModeInvisible() : true;
	const FString LightingName = GymPC ? GymPC->GetBrightnessPresetName() : TEXT("Bright Studio");
	const float LightingBias = GymPC ? GymPC->GetBrightnessPresetBias() : 3.6f;

	struct FLegendRow
	{
		FString Text;
		FLinearColor Color;
	};

	const FLinearColor HeaderColor(0.28f, 0.94f, 0.92f, 1.0f);
	const FLinearColor StatusHighlight(1.0f, 0.84f, 0.30f, 1.0f);
	const FLinearColor ActiveRowColor(0.30f, 1.0f, 0.62f, 1.0f);
	const FLinearColor NormalRowColor(0.90f, 0.93f, 0.96f, 0.95f);
	const FLinearColor DimRowColor(0.68f, 0.74f, 0.80f, 0.92f);

	TArray<FLegendRow> Rows;
	Rows.Add({ TEXT("=== DINOSAUR SHOWCASE GYM (DinoGym) ==="), HeaderColor });
	Rows.Add({ FString::Printf(TEXT("Active Action : %s"), *ActiveActionName), StatusHighlight });
	Rows.Add({ FString::Printf(TEXT("Movement [M]  : %s"), bWalkInPlace ? TEXT("WALK-IN-PLACE (Treadmill)") : TEXT("ROAMING (Free Arena)")),
		bWalkInPlace ? FLinearColor(1.0f, 0.68f, 0.25f, 1.0f) : ActiveRowColor });
	Rows.Add({ FString::Printf(TEXT("Audio [N]     : %s%s"),
		*LastAudioName,
		(LastAudioIdx >= 0) ? *FString::Printf(TEXT(" (%d/%d)"), LastAudioIdx + 1, TotalCues) : TEXT("")),
		StatusHighlight });
	Rows.Add({ FString::Printf(TEXT("Ghost Mode [I]: %s"), bGhost ? TEXT("INVISIBLE (Safe Inspection)") : TEXT("VISIBLE (AI Can Detect)")),
		bGhost ? HeaderColor : FLinearColor(1.0f, 0.36f, 0.28f, 1.0f) });
	Rows.Add({ FString::Printf(TEXT("[B] Lighting  : %s (%+.1f EV)"), *LightingName, LightingBias), HeaderColor });
	Rows.Add({ TEXT("--------------------------------------------------"), DimRowColor });

	struct FKeyBindEntry { const TCHAR* KeyLabel; int32 ActionIndex; const TCHAR* Desc; };
	const FKeyBindEntry KeyEntries[] = {
		{ TEXT("[1]"), 1,  TEXT("Patrol (4-Legged)") },
		{ TEXT("[2]"), 2,  TEXT("Patrol (2-Legged Brief)") },
		{ TEXT("[3]"), 3,  TEXT("Run / Chase (2-Legged)") },
		{ TEXT("[4]"), 4,  TEXT("Attack (Hiss Lunge)") },
		{ TEXT("[5]"), 5,  TEXT("Search (Scan & Growl)") },
		{ TEXT("[6]"), 6,  TEXT("Sneak Attack (Silent Stalk + Jumpscare)") },
		{ TEXT("[7]"), 7,  TEXT("Roar (Scream / Screech)") },
		{ TEXT("[8]"), 8,  TEXT("Curious (Head Tilt + Slight Tail Wiggle)") },
		{ TEXT("[9]"), 9,  TEXT("Bend Down (Low Quadruped Look-Up)") },
		{ TEXT("[0]"), 0,  TEXT("Stand Up (Tall Bipedal Scan)") },
		{ TEXT("[-]"), 10, TEXT("Disappointed Head Shake") },
		{ TEXT("[=]"), 11, TEXT("Glass-Door Reroute Test") }
	};

	for (const FKeyBindEntry& Entry : KeyEntries)
	{
		const bool bIsActive = (Entry.ActionIndex == ActiveAction);
		const FString Prefix = bIsActive ? TEXT("> ") : TEXT("  ");
		Rows.Add({
			FString::Printf(TEXT("%s%-4s %s"), *Prefix, Entry.KeyLabel, Entry.Desc),
			bIsActive ? ActiveRowColor : NormalRowColor
		});
	}

	Rows.Add({ TEXT("--------------------------------------------------"), DimRowColor });
	Rows.Add({ TEXT("  [M]  Toggle Roaming vs. Walk-in-Place"), NormalRowColor });
	Rows.Add({ TEXT("  [N]  Cycle Raptor Audio Cues"), NormalRowColor });
	Rows.Add({ TEXT("  [B]  Cycle Studio Lighting (+3.6 / +4.5 / +2.6 EV)"), NormalRowColor });
	Rows.Add({ TEXT("  [I]  Toggle Ghost Mode | [R] Open/Close Glass Door"), DimRowColor });
	Rows.Add({ TEXT("  Scale Wall Behind Dino: 1m .. 10m Bars"), DimRowColor });

	const float PanelX = 18.0f;
	const float PanelY = 18.0f;
	const float LineH = 23.0f;
	const float PanelW = 600.0f;
	const float PanelH = 24.0f + Rows.Num() * LineH;

	// Translucent dark studio HUD panel with crisp cyan left accent strip
	DrawRect(FLinearColor(0.03f, 0.05f, 0.08f, 0.82f), PanelX, PanelY, PanelW, PanelH);
	DrawRect(FLinearColor(0.22f, 0.90f, 0.92f, 0.95f), PanelX, PanelY, 5.0f, PanelH);

	float CurY = PanelY + 12.0f;
	for (const FLegendRow& Row : Rows)
	{
		DrawText(Row.Text, Row.Color, PanelX + 16.0f, CurY, SmallFont, 1.28f);
		CurY += LineH;
	}
}
