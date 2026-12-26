#include "Interactables/PSAccessCardPickup.h"

#include "Components/PointLightComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/PSAudioHelper.h"
#include "Core/PSGameMode.h"
#include "Kismet/GameplayStatics.h"
#include "Player/PSPlayerCharacter.h"
#include "UObject/ConstructorHelpers.h"

APSAccessCardPickup::APSAccessCardPickup()
{
	PrimaryActorTick.bCanEverTick = true;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);

	CardMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CardMesh"));
	CardMesh->SetupAttachment(SceneRoot);
	// Rest flat on the floor (SM_PS_AccessCard bounds Z=[-0.36..+1.84] cm)
	CardMesh->SetRelativeLocation(FVector(0.0f, 0.0f, 0.5f));
	CardMesh->SetRelativeRotation(FRotator(0.0f, 0.0f, 0.0f));
	CardMesh->SetRelativeScale3D(FVector(1.0f, 1.0f, 1.0f));
	CardMesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	CardMesh->SetCollisionResponseToAllChannels(ECR_Ignore);
	CardMesh->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	CardMesh->SetCanEverAffectNavigation(false);
	CardMesh->SetCastShadow(true);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CardMeshAsset(
		TEXT("/Game/Assets/Tools/AccessCard/SM_PS_AccessCard.SM_PS_AccessCard"));
	if (CardMeshAsset.Succeeded())
	{
		CardMesh->SetStaticMesh(CardMeshAsset.Object);
	}
	else
	{
		static ConstructorHelpers::FObjectFinder<UStaticMesh> FallbackCube(TEXT("/Engine/BasicShapes/Cube.Cube"));
		if (FallbackCube.Succeeded())
		{
			CardMesh->SetStaticMesh(FallbackCube.Object);
			CardMesh->SetRelativeScale3D(FVector(0.14f, 0.24f, 0.015f));
		}
	}

	PickupProximitySphere = CreateDefaultSubobject<USphereComponent>(TEXT("PickupProximitySphere"));
	PickupProximitySphere->SetupAttachment(SceneRoot);
	PickupProximitySphere->InitSphereRadius(150.0f);
	PickupProximitySphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	PickupProximitySphere->SetCollisionResponseToAllChannels(ECR_Ignore);
	PickupProximitySphere->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	PickupProximitySphere->SetCanEverAffectNavigation(false);

	// Subtle cyan-white glinting indicator light so the player can spot the card on dark facility floors
	GlintLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("GlintLight"));
	GlintLight->SetupAttachment(SceneRoot);
	GlintLight->SetRelativeLocation(FVector(0.0f, 0.0f, 16.0f));
	GlintLight->SetIntensityUnits(ELightUnits::Candelas);
	GlintLight->SetIntensity(1.2f);
	GlintLight->SetLightColor(FLinearColor(0.35f, 0.88f, 1.0f));
	GlintLight->SetAttenuationRadius(190.0f);
	GlintLight->SetCastShadows(false);
	GlintLight->SetCanEverAffectNavigation(false);
}

void APSAccessCardPickup::BeginPlay()
{
	Super::BeginPlay();
}

void APSAccessCardPickup::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (bIsPickedUp)
	{
		return;
	}

	GlintPulseTime += DeltaTime;
	if (GlintLight)
	{
		const float Pulse = 0.5f + 0.5f * FMath::Sin(GlintPulseTime * 3.4f);
		GlintLight->SetIntensity(FMath::Lerp(0.45f, 1.85f, Pulse));
	}
}

void APSAccessCardPickup::OnPickedUp(APSPlayerCharacter* Player)
{
	if (bIsPickedUp || !Player)
	{
		return;
	}

	bIsPickedUp = true;

	Player->GrantAccessCard();
	UPSAudioHelper::PlaySound2D(this, PSAudioPaths::SFX_Tracker_Beep, 0.78f, 1.35f);

	if (APSGameMode* GM = Cast<APSGameMode>(UGameplayStatics::GetGameMode(this)))
	{
		GM->OnAccessCardPickedUp(Player);
	}

	UE_LOG(LogTemp, Log, TEXT("PSAccessCardPickup: Picked up by %s at %s"),
		*Player->GetName(), *GetActorLocation().ToCompactString());

	Destroy();
}

FText APSAccessCardPickup::GetPickupPrompt() const
{
	if (bIsPickedUp)
	{
		return FText::GetEmpty();
	}
	return FText::FromString(TEXT("[G] Pick Up Security Access Card"));
}
