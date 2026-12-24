#include "Interactables/PSFlareBox.h"
#include "Core/PSAudioHelper.h"
#include "Core/PSTypes.h"
#include "Player/PSPlayerCharacter.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Perception/AISense_Hearing.h"
#include "UObject/ConstructorHelpers.h"

APSFlareBox::APSFlareBox()
{
	PrimaryActorTick.bCanEverTick = false;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);

	BoxHousingMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BoxHousingMesh"));
	BoxHousingMesh->SetupAttachment(SceneRoot);
	BoxHousingMesh->SetRelativeScale3D(FVector(0.24f, 0.50f, 0.65f));
	BoxHousingMesh->SetCollisionProfileName(TEXT("BlockAll"));

	GlassPanelMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("GlassPanelMesh"));
	GlassPanelMesh->SetupAttachment(SceneRoot);
	GlassPanelMesh->SetRelativeLocation(FVector(14.0f, 0.0f, 0.0f));
	GlassPanelMesh->SetRelativeScale3D(FVector(0.03f, 0.42f, 0.56f));
	GlassPanelMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	InnerFlareMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("InnerFlareMesh"));
	InnerFlareMesh->SetupAttachment(SceneRoot);
	InnerFlareMesh->SetRelativeLocation(FVector(6.0f, 0.0f, 0.0f));
	InnerFlareMesh->SetRelativeScale3D(FVector(0.08f, 0.08f, 0.35f));
	InnerFlareMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	AccentLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("AccentLight"));
	AccentLight->SetupAttachment(SceneRoot);
	AccentLight->SetRelativeLocation(FVector(30.0f, 0.0f, 0.0f));
	AccentLight->SetLightColor(FLinearColor(1.0f, 0.15f, 0.10f, 1.0f));
	AccentLight->SetIntensity(900.0f);
	AccentLight->SetAttenuationRadius(260.0f);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMeshAsset(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (CubeMeshAsset.Succeeded())
	{
		BoxHousingMesh->SetStaticMesh(CubeMeshAsset.Object);
		GlassPanelMesh->SetStaticMesh(CubeMeshAsset.Object);
	}

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderMeshAsset(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (CylinderMeshAsset.Succeeded())
	{
		InnerFlareMesh->SetStaticMesh(CylinderMeshAsset.Object);
	}
}

void APSFlareBox::BeginPlay()
{
	Super::BeginPlay();

	if (UMaterialInstanceDynamic* HousingMat = BoxHousingMesh->CreateAndSetMaterialInstanceDynamic(0))
	{
		HousingMat->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.68f, 0.08f, 0.06f, 1.0f));
	}
	if (UMaterialInstanceDynamic* GlassMat = GlassPanelMesh->CreateAndSetMaterialInstanceDynamic(0))
	{
		GlassMat->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.55f, 0.78f, 0.85f, 0.5f));
	}
	if (UMaterialInstanceDynamic* FlareMat = InnerFlareMesh->CreateAndSetMaterialInstanceDynamic(0))
	{
		FlareMat->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.95f, 0.18f, 0.12f, 1.0f));
	}

	UpdateVisuals();
}

void APSFlareBox::OnInteract(AActor* Interactor)
{
	if (bIsBroken)
	{
		return;
	}

	bIsBroken = true;
	UpdateVisuals();

	if (UWorld* World = GetWorld())
	{
		UPSAudioHelper::PlaySpatialSound(
			World,
			PSAudioPaths::SFX_Glass_Shatter,
			GetActorLocation(),
			1.0f,
			FMath::RandRange(0.95f, 1.05f));

		UAISense_Hearing::ReportNoiseEvent(
			World,
			GetActorLocation(),
			BreakNoiseLoudness,
			Interactor ? Interactor : this,
			BreakNoiseMaxRange,
			PSNoiseTags::FlareBoxBreak);

		APSPlayerCharacter* PlayerChar = Cast<APSPlayerCharacter>(Interactor);
		const bool bInteractorIsPlayer = (PlayerChar != nullptr);
		if (!PlayerChar)
		{
			PlayerChar = Cast<APSPlayerCharacter>(UGameplayStatics::GetPlayerCharacter(World, 0));
		}

		if (PlayerChar)
		{
			PlayerChar->RecordNoiseDebugPing(GetActorLocation(), PSNoiseTags::FlareBoxBreak, BreakNoiseLoudness);

			if (bInteractorIsPlayer)
			{
				PlayerChar->RefillFlaresToMax();
				PlayerChar->TriggerCameraShake(0.75f, 0.25f);
			}
			else if (FVector::DistSquared(PlayerChar->GetActorLocation(), GetActorLocation()) <= FMath::Square(600.0f))
			{
				PlayerChar->TriggerCameraShake(0.75f, 0.25f);
			}
		}
	}
}

FText APSFlareBox::GetInteractPrompt() const
{
	if (bIsBroken)
	{
		return FText::FromString(TEXT("Emergency Flare Box (Empty)"));
	}

	return FText::FromString(TEXT("[E] Smash Glass & Refill Flares (LOUD)"));
}

void APSFlareBox::UpdateVisuals()
{
	if (GlassPanelMesh)
	{
		GlassPanelMesh->SetVisibility(!bIsBroken);
	}

	if (InnerFlareMesh)
	{
		InnerFlareMesh->SetVisibility(!bIsBroken);
	}

	if (AccentLight)
	{
		AccentLight->SetIntensity(bIsBroken ? 120.0f : 900.0f);
	}
}
