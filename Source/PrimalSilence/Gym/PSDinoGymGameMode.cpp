#include "Gym/PSDinoGymGameMode.h"

#include "AI/PSRaptorAIController.h"
#include "AI/PSRaptorCharacter.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Gym/PSDinoGymHUD.h"
#include "Gym/PSDinoGymPlayerController.h"
#include "Player/PSPlayerCharacter.h"

APSDinoGymGameMode::APSDinoGymGameMode()
{
	DefaultPawnClass = APSPlayerCharacter::StaticClass();
	PlayerControllerClass = APSDinoGymPlayerController::StaticClass();
	HUDClass = APSDinoGymHUD::StaticClass();
}

void APSDinoGymGameMode::BeginPlay()
{
	Super::BeginPlay();

	ConfigureGymSession();
}

void APSDinoGymGameMode::RestartPlayer(AController* NewPlayer)
{
	Super::RestartPlayer(NewPlayer);

	EnableGhostModeOnPlayer(NewPlayer);
}

void APSDinoGymGameMode::EnableGhostModeOnPlayer(AController* Controller)
{
	if (!Controller)
	{
		return;
	}

	if (APSPlayerCharacter* PlayerChar = Cast<APSPlayerCharacter>(Controller->GetPawn()))
	{
		PlayerChar->bGhostModeInvisible = true;
	}
}

void APSDinoGymGameMode::ConfigureGymSession()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	// Ensure every player pawn starts in Ghost/Invisible Mode for safe close-up inspection
	for (TActorIterator<APSPlayerCharacter> It(World); It; ++It)
	{
		if (APSPlayerCharacter* PlayerChar = *It)
		{
			PlayerChar->bGhostModeInvisible = true;
		}
	}

	// Put all Indoraptors into Showcase Mode (default Roaming = true, WalkInPlace = false) & pause Sector B AI loop
	for (TActorIterator<APSRaptorCharacter> It(World); It; ++It)
	{
		if (APSRaptorCharacter* Raptor = *It)
		{
			Raptor->SetShowcaseMode(true, false);
			if (APSRaptorAIController* RaptorAI = Cast<APSRaptorAIController>(Raptor->GetController()))
			{
				RaptorAI->SetShowcasePaused(true);
			}
		}
	}

	UE_LOG(LogTemp, Log, TEXT("PSDinoGymGameMode: Dinosaur Showcase Gym active (Ghost Mode ON, Indoraptor Showcase Mode ON)."));
}
