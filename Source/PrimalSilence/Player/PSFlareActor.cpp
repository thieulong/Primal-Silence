#include "Player/PSFlareActor.h"
#include "AI/PSRaptorCharacter.h"
#include "Core/PSAudioHelper.h"
#include "Core/PSTypes.h"

#include "Components/AudioComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Perception/AIPerceptionStimuliSourceComponent.h"
#include "Perception/AISense_Hearing.h"
#include "Perception/AISense_Sight.h"
#include "UObject/ConstructorHelpers.h"

APSFlareActor::APSFlareActor()
{
	PrimaryActorTick.bCanEverTick = true;

	CollisionSphere = CreateDefaultSubobject<USphereComponent>(TEXT("CollisionSphere"));
	CollisionSphere->InitSphereRadius(10.0f);
	CollisionSphere->SetSimulatePhysics(true);
	CollisionSphere->SetEnableGravity(true);
	CollisionSphere->SetLinearDamping(0.6f);
	CollisionSphere->SetAngularDamping(1.2f);
	CollisionSphere->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	CollisionSphere->SetCollisionObjectType(ECC_PhysicsBody);
	CollisionSphere->SetCollisionResponseToAllChannels(ECR_Block);
	CollisionSphere->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	CollisionSphere->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	RootComponent = CollisionSphere;

	FlareMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FlareMesh"));
	FlareMesh->SetupAttachment(CollisionSphere);
	FlareMesh->SetRelativeRotation(FRotator(90.0f, 0.0f, 0.0f));
	FlareMesh->SetRelativeScale3D(FVector(0.04f, 0.04f, 0.22f));
	FlareMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderMeshFinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (CylinderMeshFinder.Succeeded())
	{
		FlareMesh->SetStaticMesh(CylinderMeshFinder.Object);
	}

	FlareLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("FlareLight"));
	FlareLight->SetupAttachment(CollisionSphere);
	FlareLight->SetRelativeLocation(FVector(0.0f, 0.0f, 12.0f));
	FlareLight->SetLightColor(FLinearColor(1.0f, 0.14f, 0.06f));
	FlareLight->SetIntensity(BaseLightIntensity);
	FlareLight->SetAttenuationRadius(1200.0f);
	FlareLight->SetCastShadows(true);

	StimuliSource = CreateDefaultSubobject<UAIPerceptionStimuliSourceComponent>(TEXT("StimuliSource"));
	StimuliSource->bAutoRegister = true;
	StimuliSource->RegisterForSense(UAISense_Sight::StaticClass());
	StimuliSource->RegisterForSense(UAISense_Hearing::StaticClass());
}

void APSFlareActor::BeginPlay()
{
	Super::BeginPlay();

	RemainingBurnTime = BurnDuration;
	bIsLit = true;
	NoiseTimer = 0.25f;
	FlinchCheckTimer = 0.0f;

	if (FlareMesh && FlareMesh->GetStaticMesh())
	{
		if (UMaterialInstanceDynamic* DynMat = FlareMesh->CreateAndSetMaterialInstanceDynamic(0))
		{
			DynMat->SetVectorParameterValue(TEXT("BaseColor"), FLinearColor(0.95f, 0.15f, 0.08f, 1.0f));
			DynMat->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.95f, 0.15f, 0.08f, 1.0f));
		}
	}

	BurnLoopAudioComp = UPSAudioHelper::SpawnAttachedLoop(CollisionSphere, PSAudioPaths::SFX_Flare_BurnLoop, true, 0.75f);

	TriggerNearbyRaptorFlinch();
}

void APSFlareActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopBurnAudio();
	Super::EndPlay(EndPlayReason);
}

void APSFlareActor::StopBurnAudio()
{
	if (BurnLoopAudioComp)
	{
		BurnLoopAudioComp->Stop();
		BurnLoopAudioComp->DestroyComponent();
		BurnLoopAudioComp = nullptr;
	}
}

void APSFlareActor::LaunchFlare(const FVector& Impulse, APawn* InInstigator, float InRemainingBurnTime)
{
	if (InInstigator)
	{
		SetInstigator(InInstigator);
	}

	RemainingBurnTime = FMath::Clamp(InRemainingBurnTime, 0.0f, BurnDuration);
	if (RemainingBurnTime <= 0.0f)
	{
		bIsLit = false;
		if (FlareLight)
		{
			FlareLight->SetVisibility(false);
		}
		StopBurnAudio();
		SetLifeSpan(5.0f);
		return;
	}

	if (CollisionSphere)
	{
		CollisionSphere->AddImpulse(Impulse, NAME_None, true);
		CollisionSphere->AddAngularImpulseInDegrees(FVector(180.0f, 90.0f, 120.0f), NAME_None, true);
	}

	TriggerNearbyRaptorFlinch();
}

void APSFlareActor::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (!bIsLit)
	{
		return;
	}

	RemainingBurnTime -= DeltaTime;
	if (RemainingBurnTime <= 0.0f)
	{
		RemainingBurnTime = 0.0f;
		bIsLit = false;
		if (FlareLight)
		{
			FlareLight->SetVisibility(false);
		}
		StopBurnAudio();
		SetLifeSpan(5.0f);
		return;
	}

	// Flicker light smoothly and fade during final 5s
	FlickerPhase += DeltaTime * 26.0f;
	if (FlareLight)
	{
		const float Flicker = 1.0f + 0.20f * FMath::Sin(FlickerPhase) + 0.12f * FMath::Sin(FlickerPhase * 2.3f);
		const float Fade = FMath::Clamp(RemainingBurnTime / 5.0f, 0.0f, 1.0f);
		FlareLight->SetIntensity(BaseLightIntensity * Flicker * Fade);
	}

	// Periodic active flare noise stimulus
	NoiseTimer -= DeltaTime;
	if (NoiseTimer <= 0.0f)
	{
		NoiseTimer = NoiseEmitInterval;
		if (UWorld* World = GetWorld())
		{
			UAISense_Hearing::ReportNoiseEvent(
				World,
				GetActorLocation(),
				0.7f,
				GetInstigator(),
				2500.0f,
				PSNoiseTags::FlareActive
			);
		}
	}

	// Close-range raptor flinch check
	FlinchCheckTimer -= DeltaTime;
	if (FlinchCheckTimer <= 0.0f)
	{
		FlinchCheckTimer = FlinchCheckInterval;
		TriggerNearbyRaptorFlinch();
	}
}

void APSFlareActor::TriggerNearbyRaptorFlinch()
{
	UWorld* World = GetWorld();
	if (!World || !bIsLit)
	{
		return;
	}

	const FVector FlareLoc = GetActorLocation();
	const float FlinchRadiusSq = FlinchRadius * FlinchRadius;

	for (TActorIterator<APSRaptorCharacter> It(World); It; ++It)
	{
		APSRaptorCharacter* Raptor = *It;
		if (!Raptor)
		{
			continue;
		}

		if (FVector::DistSquared(FlareLoc, Raptor->GetActorLocation()) <= FlinchRadiusSq)
		{
			Raptor->TriggerFlareFlinch(FlareLoc);
		}
	}
}
