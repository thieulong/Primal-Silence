#include "Interactables/PSFlareBox.h"
#include "Core/PSAudioHelper.h"
#include "Core/PSMaterialHelper.h"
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

	TrimTopMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TrimTopMesh"));
	TrimTopMesh->SetupAttachment(SceneRoot);
	TrimTopMesh->SetRelativeLocation(FVector(14.5f, 0.0f, 30.5f));
	TrimTopMesh->SetRelativeScale3D(FVector(0.05f, 0.54f, 0.045f));
	TrimTopMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	TrimBottomMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TrimBottomMesh"));
	TrimBottomMesh->SetupAttachment(SceneRoot);
	TrimBottomMesh->SetRelativeLocation(FVector(14.5f, 0.0f, -30.5f));
	TrimBottomMesh->SetRelativeScale3D(FVector(0.05f, 0.54f, 0.045f));
	TrimBottomMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	TrimLeftMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TrimLeftMesh"));
	TrimLeftMesh->SetupAttachment(SceneRoot);
	TrimLeftMesh->SetRelativeLocation(FVector(14.5f, -24.5f, 0.0f));
	TrimLeftMesh->SetRelativeScale3D(FVector(0.05f, 0.045f, 0.65f));
	TrimLeftMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	TrimRightMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TrimRightMesh"));
	TrimRightMesh->SetupAttachment(SceneRoot);
	TrimRightMesh->SetRelativeLocation(FVector(14.5f, 24.5f, 0.0f));
	TrimRightMesh->SetRelativeScale3D(FVector(0.05f, 0.045f, 0.65f));
	TrimRightMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	AccentLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("AccentLight"));
	AccentLight->SetupAttachment(SceneRoot);
	AccentLight->SetRelativeLocation(FVector(36.0f, 0.0f, 0.0f));
	AccentLight->SetLightColor(FLinearColor(1.0f, 0.08f, 0.05f, 1.0f));
	AccentLight->SetIntensity(3500.0f);
	AccentLight->SetAttenuationRadius(550.0f);
	AccentLight->SetCastShadows(false);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMeshAsset(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (CubeMeshAsset.Succeeded())
	{
		BoxHousingMesh->SetStaticMesh(CubeMeshAsset.Object);
		GlassPanelMesh->SetStaticMesh(CubeMeshAsset.Object);
		TrimTopMesh->SetStaticMesh(CubeMeshAsset.Object);
		TrimBottomMesh->SetStaticMesh(CubeMeshAsset.Object);
		TrimLeftMesh->SetStaticMesh(CubeMeshAsset.Object);
		TrimRightMesh->SetStaticMesh(CubeMeshAsset.Object);
	}

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderMeshAsset(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (CylinderMeshAsset.Succeeded())
	{
		InnerFlareMesh->SetStaticMesh(CylinderMeshAsset.Object);
	}
}

void APSFlareBox::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	if (UMaterialInterface* MetalMat = UPSMaterialHelper::LoadMaterial(PSMaterialPaths::RustedMetal))
	{
		if (BoxHousingMesh)
		{
			BoxHousingMesh->SetMaterial(0, MetalMat);
		}
	}

	if (UMaterialInterface* GlassMat = UPSMaterialHelper::LoadMaterial(PSMaterialPaths::ContainmentGlass))
	{
		if (GlassPanelMesh)
		{
			GlassPanelMesh->SetMaterial(0, GlassMat);
		}
	}

	if (UMaterialInterface* EmissiveMat = UPSMaterialHelper::LoadMaterial(PSMaterialPaths::EmissiveBeacon))
	{
		if (InnerFlareMesh)
		{
			InnerFlareMesh->SetMaterial(0, EmissiveMat);
		}
		UStaticMeshComponent* TrimMeshes[] = { TrimTopMesh, TrimBottomMesh, TrimLeftMesh, TrimRightMesh };
		for (UStaticMeshComponent* TrimMesh : TrimMeshes)
		{
			if (TrimMesh)
			{
				TrimMesh->SetMaterial(0, EmissiveMat);
			}
		}
	}
}

void APSFlareBox::BeginPlay()
{
	Super::BeginPlay();

	if (BoxHousingMesh)
	{
		if (UMaterialInstanceDynamic* HousingMat = UPSMaterialHelper::CreateDynamicMaterial(this, PSMaterialPaths::RustedMetal, FLinearColor(0.58f, 0.10f, 0.08f, 1.0f)))
		{
			BoxHousingMesh->SetMaterial(0, HousingMat);
		}
	}
	if (GlassPanelMesh)
	{
		if (UMaterialInstanceDynamic* GlassMat = UPSMaterialHelper::CreateDynamicMaterial(this, PSMaterialPaths::ContainmentGlass, FLinearColor(0.55f, 0.78f, 0.85f, 1.0f)))
		{
			GlassPanelMesh->SetMaterial(0, GlassMat);
		}
	}
	if (InnerFlareMesh)
	{
		if (UMaterialInstanceDynamic* FlareMat = UPSMaterialHelper::CreateDynamicMaterial(this, PSMaterialPaths::EmissiveBeacon, FLinearColor(1.0f, 0.16f, 0.08f, 1.0f), 2.5f))
		{
			InnerFlareMesh->SetMaterial(0, FlareMat);
		}
	}

	TrimMaterials.Reset();
	UStaticMeshComponent* TrimMeshes[] = { TrimTopMesh, TrimBottomMesh, TrimLeftMesh, TrimRightMesh };
	for (UStaticMeshComponent* TrimMesh : TrimMeshes)
	{
		if (TrimMesh)
		{
			if (UMaterialInstanceDynamic* TrimMat = UPSMaterialHelper::CreateDynamicMaterial(this, PSMaterialPaths::EmissiveBeacon, FLinearColor(1.0f, 0.10f, 0.05f, 1.0f), 3.5f))
			{
				TrimMesh->SetMaterial(0, TrimMat);
				TrimMaterials.Add(TrimMat);
			}
		}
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

	const FLinearColor TrimColor = bIsBroken
		? FLinearColor(0.18f, 0.03f, 0.02f, 1.0f)
		: FLinearColor(1.0f, 0.10f, 0.05f, 1.0f);
	const float TrimEmissiveStrength = bIsBroken ? 0.15f : 3.5f;

	for (UMaterialInstanceDynamic* TrimMat : TrimMaterials)
	{
		if (TrimMat)
		{
			TrimMat->SetVectorParameterValue(TEXT("BaseTint"), TrimColor);
			TrimMat->SetScalarParameterValue(TEXT("EmissiveStrength"), TrimEmissiveStrength);
		}
	}

	if (AccentLight)
	{
		AccentLight->SetLightColor(FLinearColor(1.0f, 0.08f, 0.05f, 1.0f));
		AccentLight->SetIntensity(bIsBroken ? 150.0f : 3500.0f);
		AccentLight->SetAttenuationRadius(bIsBroken ? 180.0f : 550.0f);
	}
}
