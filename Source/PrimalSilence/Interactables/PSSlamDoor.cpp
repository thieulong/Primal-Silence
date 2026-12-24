#include "Interactables/PSSlamDoor.h"
#include "Core/PSAudioHelper.h"
#include "Core/PSMaterialHelper.h"
#include "Core/PSTypes.h"
#include "Player/PSPlayerCharacter.h"
#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NavAreas/NavArea_Default.h"
#include "NavAreas/NavArea_Null.h"
#include "NavigationSystem.h"
#include "NavModifierComponent.h"
#include "Perception/AISense_Hearing.h"
#include "UObject/ConstructorHelpers.h"

APSSlamDoor::APSSlamDoor()
{
	PrimaryActorTick.bCanEverTick = false;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);

	FrameTopMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FrameTopMesh"));
	FrameTopMesh->SetupAttachment(SceneRoot);
	FrameTopMesh->SetRelativeLocation(FVector(0.0f, 0.0f, 295.0f));
	FrameTopMesh->SetRelativeScale3D(FVector(0.45f, 2.4f, 0.30f));

	ControlJambPostMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ControlJambPostMesh"));
	ControlJambPostMesh->SetupAttachment(SceneRoot);
	ControlJambPostMesh->SetRelativeLocation(FVector(0.0f, -118.0f, 147.5f));
	ControlJambPostMesh->SetRelativeScale3D(FVector(0.46f, 0.22f, 2.95f));
	ControlJambPostMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	FrontControlPanelMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FrontControlPanelMesh"));
	FrontControlPanelMesh->SetupAttachment(SceneRoot);
	FrontControlPanelMesh->SetRelativeLocation(FVector(26.0f, -118.0f, 135.0f));
	FrontControlPanelMesh->SetRelativeScale3D(FVector(0.08f, 0.26f, 0.42f));
	FrontControlPanelMesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	FrontControlPanelMesh->SetCollisionResponseToAllChannels(ECR_Ignore);
	FrontControlPanelMesh->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);

	BackControlPanelMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BackControlPanelMesh"));
	BackControlPanelMesh->SetupAttachment(SceneRoot);
	BackControlPanelMesh->SetRelativeLocation(FVector(-26.0f, -118.0f, 135.0f));
	BackControlPanelMesh->SetRelativeScale3D(FVector(0.08f, 0.26f, 0.42f));
	BackControlPanelMesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	BackControlPanelMesh->SetCollisionResponseToAllChannels(ECR_Ignore);
	BackControlPanelMesh->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);

	FrontIndicatorLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("FrontIndicatorLight"));
	FrontIndicatorLight->SetupAttachment(SceneRoot);
	FrontIndicatorLight->SetRelativeLocation(FVector(48.0f, -118.0f, 145.0f));
	FrontIndicatorLight->SetIntensity(1800.0f);
	FrontIndicatorLight->SetAttenuationRadius(320.0f);
	FrontIndicatorLight->SetCastShadows(false);

	BackIndicatorLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("BackIndicatorLight"));
	BackIndicatorLight->SetupAttachment(SceneRoot);
	BackIndicatorLight->SetRelativeLocation(FVector(-48.0f, -118.0f, 145.0f));
	BackIndicatorLight->SetIntensity(1800.0f);
	BackIndicatorLight->SetAttenuationRadius(320.0f);
	BackIndicatorLight->SetCastShadows(false);

	constexpr int32 NumHazardStripes = 5;
	for (int32 Index = 0; Index < NumHazardStripes; ++Index)
	{
		const FName StripeName = *FString::Printf(TEXT("HazardStripe_%d"), Index);
		UStaticMeshComponent* StripeMesh = CreateDefaultSubobject<UStaticMeshComponent>(StripeName);
		StripeMesh->SetupAttachment(SceneRoot);
		const float OffsetY = -96.0f + (Index * 48.0f);
		StripeMesh->SetRelativeLocation(FVector(0.0f, OffsetY, 295.0f));
		StripeMesh->SetRelativeScale3D(FVector(0.48f, 0.24f, 0.22f));
		StripeMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		HazardStripeMeshes.Add(StripeMesh);
	}

	DoorPanelMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("DoorPanelMesh"));
	DoorPanelMesh->SetupAttachment(SceneRoot);
	DoorPanelMesh->SetRelativeLocation(OpenPanelRelativeLocation);
	DoorPanelMesh->SetRelativeScale3D(FVector(0.28f, 2.1f, 2.90f));
	DoorPanelMesh->SetCollisionProfileName(TEXT("BlockAll"));

	NavBlockVolume = CreateDefaultSubobject<UBoxComponent>(TEXT("NavBlockVolume"));
	NavBlockVolume->SetupAttachment(SceneRoot);
	NavBlockVolume->SetRelativeLocation(FVector(0.0f, 0.0f, 145.0f));
	NavBlockVolume->SetBoxExtent(FVector(40.0f, 110.0f, 145.0f));
	NavBlockVolume->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	NavBlockVolume->SetCanEverAffectNavigation(true);

	NavModifier = CreateDefaultSubobject<UNavModifierComponent>(TEXT("NavModifier"));
	NavModifier->FailsafeExtent = FVector(45.0f, 115.0f, 148.0f);
	NavModifier->SetAreaClass(UNavArea_Default::StaticClass());

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMeshAsset(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (CubeMeshAsset.Succeeded())
	{
		FrameTopMesh->SetStaticMesh(CubeMeshAsset.Object);
		ControlJambPostMesh->SetStaticMesh(CubeMeshAsset.Object);
		FrontControlPanelMesh->SetStaticMesh(CubeMeshAsset.Object);
		BackControlPanelMesh->SetStaticMesh(CubeMeshAsset.Object);
		DoorPanelMesh->SetStaticMesh(CubeMeshAsset.Object);
		for (UStaticMeshComponent* StripeMesh : HazardStripeMeshes)
		{
			if (StripeMesh)
			{
				StripeMesh->SetStaticMesh(CubeMeshAsset.Object);
			}
		}
	}
}

void APSSlamDoor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	if (UMaterialInterface* MetalMat = UPSMaterialHelper::LoadMaterial(PSMaterialPaths::RustedMetal))
	{
		if (DoorPanelMesh)
		{
			DoorPanelMesh->SetMaterial(0, MetalMat);
		}
		if (FrameTopMesh)
		{
			FrameTopMesh->SetMaterial(0, MetalMat);
		}
		if (ControlJambPostMesh)
		{
			ControlJambPostMesh->SetMaterial(0, MetalMat);
		}
	}

	if (UMaterialInterface* HazardMat = UPSMaterialHelper::LoadMaterial(PSMaterialPaths::HazardStripe))
	{
		for (UStaticMeshComponent* StripeMesh : HazardStripeMeshes)
		{
			if (StripeMesh)
			{
				StripeMesh->SetMaterial(0, HazardMat);
			}
		}
	}

	if (UMaterialInterface* EmissiveMat = UPSMaterialHelper::LoadMaterial(PSMaterialPaths::EmissiveBeacon))
	{
		if (FrontControlPanelMesh)
		{
			FrontControlPanelMesh->SetMaterial(0, EmissiveMat);
		}
		if (BackControlPanelMesh)
		{
			BackControlPanelMesh->SetMaterial(0, EmissiveMat);
		}
	}
}

void APSSlamDoor::BeginPlay()
{
	Super::BeginPlay();

	if (DoorPanelMesh)
	{
		if (UMaterialInstanceDynamic* PanelMat = UPSMaterialHelper::CreateDynamicMaterial(this, PSMaterialPaths::RustedMetal, FLinearColor(0.22f, 0.27f, 0.32f, 1.0f)))
		{
			DoorPanelMesh->SetMaterial(0, PanelMat);
		}
	}
	if (FrameTopMesh)
	{
		if (UMaterialInstanceDynamic* FrameMat = UPSMaterialHelper::CreateDynamicMaterial(this, PSMaterialPaths::RustedMetal, FLinearColor(0.12f, 0.13f, 0.15f, 1.0f)))
		{
			FrameTopMesh->SetMaterial(0, FrameMat);
		}
	}
	if (ControlJambPostMesh)
	{
		if (UMaterialInstanceDynamic* JambMat = UPSMaterialHelper::CreateDynamicMaterial(this, PSMaterialPaths::RustedMetal, FLinearColor(0.16f, 0.17f, 0.20f, 1.0f)))
		{
			ControlJambPostMesh->SetMaterial(0, JambMat);
		}
	}

	const FLinearColor HazardYellow(1.0f, 0.85f, 0.15f, 1.0f);
	for (UStaticMeshComponent* StripeMesh : HazardStripeMeshes)
	{
		if (StripeMesh)
		{
			if (UMaterialInstanceDynamic* StripeMat = UPSMaterialHelper::CreateDynamicMaterial(this, PSMaterialPaths::HazardStripe, HazardYellow, 0.15f))
			{
				StripeMesh->SetMaterial(0, StripeMat);
			}
		}
	}

	FrontPanelMaterial = UPSMaterialHelper::CreateDynamicMaterial(this, PSMaterialPaths::EmissiveBeacon, FLinearColor(0.08f, 1.0f, 0.22f, 1.0f), 3.2f);
	if (FrontControlPanelMesh && FrontPanelMaterial)
	{
		FrontControlPanelMesh->SetMaterial(0, FrontPanelMaterial);
	}

	BackPanelMaterial = UPSMaterialHelper::CreateDynamicMaterial(this, PSMaterialPaths::EmissiveBeacon, FLinearColor(0.08f, 1.0f, 0.22f, 1.0f), 3.2f);
	if (BackControlPanelMesh && BackPanelMaterial)
	{
		BackControlPanelMesh->SetMaterial(0, BackPanelMaterial);
	}

	ApplyDoorState();
}

void APSSlamDoor::OnInteract(AActor* Interactor)
{
	if (!bIsSlammedClosed)
	{
		SlamClosed(Interactor);
	}
	else
	{
		ForceOpen();
	}
}

FText APSSlamDoor::GetInteractPrompt() const
{
	return bIsSlammedClosed
		? FText::FromString(TEXT("[E] Unlatch Heavy Bulkhead Door"))
		: FText::FromString(TEXT("[E] Slam Heavy Bulkhead Door"));
}

void APSSlamDoor::SlamClosed(AActor* InstigatorActor)
{
	if (bIsSlammedClosed)
	{
		return;
	}

	bIsSlammedClosed = true;
	RaptorRamAccumulatedTime = 0.0f;
	ApplyDoorState();

	if (UWorld* World = GetWorld())
	{
		UPSAudioHelper::PlaySpatialSound(
			World,
			PSAudioPaths::SFX_SlamDoor_Bang,
			GetActorLocation(),
			1.0f,
			FMath::RandRange(0.95f, 1.05f));

		UAISense_Hearing::ReportNoiseEvent(
			World,
			GetActorLocation(),
			SlamNoiseLoudness,
			InstigatorActor ? InstigatorActor : this,
			SlamNoiseMaxRange,
			PSNoiseTags::DoorSlam);

		APSPlayerCharacter* PlayerChar = Cast<APSPlayerCharacter>(InstigatorActor);
		if (!PlayerChar)
		{
			PlayerChar = Cast<APSPlayerCharacter>(UGameplayStatics::GetPlayerCharacter(World, 0));
		}
		if (PlayerChar)
		{
			PlayerChar->RecordNoiseDebugPing(GetActorLocation(), PSNoiseTags::DoorSlam, SlamNoiseLoudness);

			const float DistSq = FVector::DistSquared(PlayerChar->GetActorLocation(), GetActorLocation());
			if (DistSq <= FMath::Square(SlamCameraShakeRadius))
			{
				PlayerChar->TriggerCameraShake(1.0f, 0.35f);
			}
		}
	}
}

void APSSlamDoor::ForceOpen()
{
	if (!bIsSlammedClosed)
	{
		return;
	}

	bIsSlammedClosed = false;
	RaptorRamAccumulatedTime = 0.0f;
	ApplyDoorState();
}

void APSSlamDoor::NotifyRaptorRam(float DeltaTime)
{
	if (!bIsSlammedClosed || DeltaTime <= 0.0f)
	{
		return;
	}

	RaptorRamAccumulatedTime += DeltaTime;

	// Visual rattle feedback while Velociraptor rams the slammed door.
	if (DoorPanelMesh)
	{
		const float ShakeOffset = FMath::Sin(RaptorRamAccumulatedTime * 45.0f) * 4.0f;
		DoorPanelMesh->SetRelativeLocation(ClosedPanelRelativeLocation + FVector(ShakeOffset, 0.0f, 0.0f));
	}

	if (UWorld* World = GetWorld())
	{
		const float Now = World->GetTimeSeconds();
		if (Now - LastRamNoiseTime >= 1.1f)
		{
			LastRamNoiseTime = Now;
			UAISense_Hearing::ReportNoiseEvent(World, GetActorLocation(), 0.85f, this, 2600.0f, PSNoiseTags::DoorSlam);

			if (APSPlayerCharacter* PlayerChar = Cast<APSPlayerCharacter>(UGameplayStatics::GetPlayerCharacter(World, 0)))
			{
				PlayerChar->RecordNoiseDebugPing(GetActorLocation(), PSNoiseTags::DoorSlam, 0.85f);
			}
		}
	}

	if (RaptorRamAccumulatedTime >= RaptorBlockDuration)
	{
		ForceOpen();
		if (UWorld* World = GetWorld())
		{
			UPSAudioHelper::PlaySpatialSound(
				World,
				PSAudioPaths::SFX_SlamDoor_Bang,
				GetActorLocation(),
				1.0f,
				0.88f);

			UAISense_Hearing::ReportNoiseEvent(World, GetActorLocation(), 1.0f, this, 3200.0f, PSNoiseTags::DoorSlam);

			if (APSPlayerCharacter* PlayerChar = Cast<APSPlayerCharacter>(UGameplayStatics::GetPlayerCharacter(World, 0)))
			{
				PlayerChar->RecordNoiseDebugPing(GetActorLocation(), PSNoiseTags::DoorSlam, 1.0f);

				const float DistSq = FVector::DistSquared(PlayerChar->GetActorLocation(), GetActorLocation());
				if (DistSq <= FMath::Square(SlamCameraShakeRadius))
				{
					PlayerChar->TriggerCameraShake(1.0f, 0.35f);
				}
			}
		}
	}
}

void APSSlamDoor::ApplyDoorState()
{
	if (DoorPanelMesh)
	{
		DoorPanelMesh->SetRelativeLocation(bIsSlammedClosed ? ClosedPanelRelativeLocation : OpenPanelRelativeLocation);
		DoorPanelMesh->SetCollisionEnabled(bIsSlammedClosed ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::QueryOnly);
	}

	if (NavBlockVolume)
	{
		NavBlockVolume->SetCollisionEnabled(bIsSlammedClosed ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
		NavBlockVolume->SetCollisionResponseToAllChannels(bIsSlammedClosed ? ECR_Block : ECR_Ignore);
	}

	if (NavModifier)
	{
		NavModifier->SetAreaClass(bIsSlammedClosed ? UNavArea_Null::StaticClass() : UNavArea_Default::StaticClass());
		FNavigationSystem::UpdateComponentData(*NavModifier);
	}

	const FLinearColor LightColor = bIsSlammedClosed
		? FLinearColor(1.0f, 0.08f, 0.05f, 1.0f)
		: FLinearColor(0.08f, 1.0f, 0.22f, 1.0f);
	const float PanelEmissiveStrength = bIsSlammedClosed ? 3.5f : 3.2f;

	if (FrontIndicatorLight)
	{
		FrontIndicatorLight->SetLightColor(LightColor);
		FrontIndicatorLight->SetIntensity(1800.0f);
	}
	if (BackIndicatorLight)
	{
		BackIndicatorLight->SetLightColor(LightColor);
		BackIndicatorLight->SetIntensity(1800.0f);
	}
	if (FrontPanelMaterial)
	{
		FrontPanelMaterial->SetVectorParameterValue(TEXT("BaseTint"), LightColor);
		FrontPanelMaterial->SetScalarParameterValue(TEXT("EmissiveStrength"), PanelEmissiveStrength);
	}
	if (BackPanelMaterial)
	{
		BackPanelMaterial->SetVectorParameterValue(TEXT("BaseTint"), LightColor);
		BackPanelMaterial->SetScalarParameterValue(TEXT("EmissiveStrength"), PanelEmissiveStrength);
	}
}
