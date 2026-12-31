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
	UFont* MediumFont = GEngine ? GEngine->GetMediumFont() : nullptr;

	const bool bControllingTRex = GymPC ? GymPC->IsControllingTRex() : true;
	const FString ActiveDinoName = GymPC ? GymPC->GetActiveDinoName() : TEXT("T-REX (EMBER 2025)");
	const int32 ActiveAction = GymPC ? GymPC->GetActiveActionIndex() : 1;
	const FString ActiveActionName = GymPC ? GymPC->GetActiveActionName() : TEXT("Patrol Walk (Zero-Skate)");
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
	const FLinearColor NormalRowColor(0.92f, 0.95f, 0.98f, 0.96f);
	const FLinearColor DimRowColor(0.70f, 0.76f, 0.82f, 0.92f);

	TArray<FLegendRow> Rows;
	Rows.Add({ TEXT("=== DINOSAUR SHOWCASE GYM (DinoGym) ==="), HeaderColor });
	Rows.Add({ FString::Printf(TEXT("[T] Switch Dino : %s"), *ActiveDinoName), StatusHighlight });
	Rows.Add({ FString::Printf(TEXT("Active Action   : %s"), *ActiveActionName), ActiveRowColor });
	Rows.Add({ FString::Printf(TEXT("Movement [M]    : %s"), bWalkInPlace ? TEXT("WALK-IN-PLACE (Treadmill)") : TEXT("ROAMING (Free Arena)")),
		bWalkInPlace ? FLinearColor(1.0f, 0.68f, 0.25f, 1.0f) : ActiveRowColor });
	Rows.Add({ FString::Printf(TEXT("Ghost [G]       : %s  |  [B] %s (%+.1f EV)"),
		bGhost ? TEXT("INVISIBLE") : TEXT("VISIBLE"), *LightingName, LightingBias), HeaderColor });
	Rows.Add({ TEXT("--------------------------------------------------"), DimRowColor });

	struct FKeyBindEntry { const TCHAR* KeyLabel; int32 ActionIndex; const TCHAR* Desc; };
	static const FKeyBindEntry TRexKeyEntries[] = {
		{ TEXT("[1]"), 1,  TEXT("Patrol Walk (Zero-Skate + Footsteps)") },
		{ TEXT("[2]"), 2,  TEXT("Slow Stalk / Low-Head Patrol") },
		{ TEXT("[3]"), 3,  TEXT("Sprint / Chase Run (Apex Charge)") },
		{ TEXT("[4]"), 4,  TEXT("Search / Investigate") },
		{ TEXT("[5]"), 5,  TEXT("Scan / Look Around (L / R / Fwd)") },
		{ TEXT("[6]"), 6,  TEXT("Apex Roar (+ Camera Shake)") },
		{ TEXT("[7]"), 7,  TEXT("Bite / Lunge") },
		{ TEXT("[8]"), 8,  TEXT("Kill / Thrash (Human Bite + Shake)") },
		{ TEXT("[9]"), 9,  TEXT("Smash / Headbutt") },
		{ TEXT("[0]"), 0,  TEXT("Stunned / Flare Flinch") },
		{ TEXT("[-]"), 10, TEXT("Camping / Ambush Wait (Low Hold)") },
		{ TEXT("[=]"), 11, TEXT("Sleeping / Resting (Curled Flat)") },
		{ TEXT("[U]"), 12, TEXT("Ground & Air Sniffing (Sniff Trail)") },
		{ TEXT("[I]"), 13, TEXT("Curious Cover / Car Peek (Eye Tilt)") },
		{ TEXT("[O]"), 14, TEXT("Territorial Foot-Stomp & Growl") },
		{ TEXT("[P]"), 15, TEXT("Sleep -> Wake-Up Stand & Roar") }
	};

	static const FKeyBindEntry RaptorKeyEntries[] = {
		{ TEXT("[1]"), 1,  TEXT("Patrol (4-Legged)") },
		{ TEXT("[2]"), 2,  TEXT("Patrol (2-Legged Brief)") },
		{ TEXT("[3]"), 3,  TEXT("Run / Chase (2-Legged)") },
		{ TEXT("[4]"), 4,  TEXT("Attack (Hiss Lunge)") },
		{ TEXT("[5]"), 5,  TEXT("Search (Scan & Growl)") },
		{ TEXT("[6]"), 6,  TEXT("Sneak Attack (Silent Stalk + Jumpscare)") },
		{ TEXT("[7]"), 7,  TEXT("Roar (Scream / Screech)") },
		{ TEXT("[8]"), 8,  TEXT("Curious (Head Tilt + Tail Wiggle)") },
		{ TEXT("[9]"), 9,  TEXT("Bend Down (Low Quadruped Look-Up)") },
		{ TEXT("[0]"), 0,  TEXT("Stand Up (Tall Bipedal Scan)") },
		{ TEXT("[-]"), 10, TEXT("Disappointed Head Shake") },
		{ TEXT("[=]"), 11, TEXT("Glass-Door Reroute Test") }
	};

	const FKeyBindEntry* ActiveEntries = bControllingTRex ? TRexKeyEntries : RaptorKeyEntries;
	const int32 NumEntries = bControllingTRex ? 16 : 12;
	for (int32 i = 0; i < NumEntries; ++i)
	{
		const FKeyBindEntry& Entry = ActiveEntries[i];
		const bool bIsActive = (Entry.ActionIndex == ActiveAction);
		const FString Prefix = bIsActive ? TEXT("> ") : TEXT("  ");
		Rows.Add({
			FString::Printf(TEXT("%s%-4s %s"), *Prefix, Entry.KeyLabel, Entry.Desc),
			bIsActive ? ActiveRowColor : NormalRowColor
		});
	}

	Rows.Add({ TEXT("--------------------------------------------------"), DimRowColor });
	Rows.Add({ TEXT("  [T] Switch EMBER T-REX / INDORAPTOR  |  [M] Roam/Treadmill"), NormalRowColor });
	Rows.Add({ FString::Printf(TEXT("  [N] Audio: %s%s"),
		*LastAudioName,
		(LastAudioIdx >= 0) ? *FString::Printf(TEXT(" (%d/%d)"), LastAudioIdx + 1, TotalCues) : TEXT("")),
		DimRowColor });
	Rows.Add({ TEXT("  [B] Lighting (+3.6/+4.5/+2.6)  |  [G] Ghost"), DimRowColor });

	const float PanelX = 18.0f;
	const float PanelY = 18.0f;
	const float LineH = 26.0f;
	const float PanelW = 700.0f;
	const float PanelH = 26.0f + Rows.Num() * LineH;

	DrawRect(FLinearColor(0.03f, 0.05f, 0.08f, 0.84f), PanelX, PanelY, PanelW, PanelH);
	DrawRect(FLinearColor(0.22f, 0.90f, 0.92f, 0.95f), PanelX, PanelY, 6.0f, PanelH);

	float CurY = PanelY + 12.0f;
	for (const FLegendRow& Row : Rows)
	{
		DrawText(Row.Text, Row.Color, PanelX + 18.0f, CurY, MediumFont, 1.18f);
		CurY += LineH;
	}
}
