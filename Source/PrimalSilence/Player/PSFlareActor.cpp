#include "Player/PSFlareActor.h"
#include "AI/PSRaptorCharacter.h"
#include "Core/PSAudioHelper.h"
#include "Core/PSTypes.h"

#include "Components/AudioComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Perception/AIPerceptionStimuliSourceComponent.h"
#include "Perception/AISense_Hearing.h"
#include "Perception/AISense_Sight.h"
#include "UObject/ConstructorHelpers.h"

APSFlareActor::APSFlareActor()
{
	PrimaryActorTick.bCanEverTick = true;

	CollisionSphere = CreateDefaultSubobject<USphereComponent>(TEXT("CollisionSphere"));
	CollisionSphere->InitSphereRadius(9.0f);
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

	// SM_PS_Flare measured local bounds: Size=(1.96, 17.51, 1.96), Tip at Y=-8.84
	// Scale 1.26 -> ~22.1 cm realistic road flare length, 2.47 cm diameter
	FlareMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FlareMesh"));
	FlareMesh->SetupAttachment(CollisionSphere);
	FlareMesh->SetRelativeLocation(FVector::ZeroVector);
	FlareMesh->SetRelativeRotation(FRotator::ZeroRotator);
	FlareMesh->SetRelativeScale3D(FVector(1.26f, 1.26f, 1.26f));
	FlareMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> FlareMeshFinder(TEXT("/Game/Assets/Tools/Flare/SM_PS_Flare.SM_PS_Flare"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderMeshFinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (FlareMeshFinder.Succeeded())
	{
		FlareMesh->SetStaticMesh(FlareMeshFinder.Object);
	}
	else if (CylinderMeshFinder.Succeeded())
	{
		FlareMesh->SetStaticMesh(CylinderMeshFinder.Object);
		FlareMesh->SetRelativeRotation(FRotator(90.0f, 0.0f, 0.0f));
		FlareMesh->SetRelativeScale3D(FVector(0.03f, 0.03f, 0.22f));
	}

	// Tip anchor glued to exact tip of SM_PS_Flare (local Y = -9.1)
	FlareTipAnchor = CreateDefaultSubobject<USceneComponent>(TEXT("FlareTipAnchor"));
	FlareTipAnchor->SetupAttachment(FlareMesh);
	FlareTipAnchor->SetRelativeLocation(FVector(0.0f, -9.1f, 0.0f));

	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereMeshFinder(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> ConeMeshFinder(TEXT("/Engine/BasicShapes/Cone.Cone"));

	FlameCoreMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FlameCoreMesh"));
	FlameCoreMesh->SetupAttachment(FlareTipAnchor);
	FlameCoreMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FlameCoreMesh->SetCastShadow(false);
	FlameCoreMesh->SetRelativeScale3D(FVector(0.038f, 0.055f, 0.038f));
	if (SphereMeshFinder.Succeeded())
	{
		FlameCoreMesh->SetStaticMesh(SphereMeshFinder.Object);
	}

	FlameConeMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FlameConeMesh"));
	FlameConeMesh->SetupAttachment(FlareTipAnchor);
	FlameConeMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FlameConeMesh->SetCastShadow(false);
	FlameConeMesh->SetRelativeLocation(FVector(0.0f, -2.0f, 0.0f));
	FlameConeMesh->SetRelativeRotation(FRotator(0.0f, 0.0f, -90.0f));
	FlameConeMesh->SetRelativeScale3D(FVector(0.048f, 0.048f, 0.095f));
	if (ConeMeshFinder.Succeeded())
	{
		FlameConeMesh->SetStaticMesh(ConeMeshFinder.Object);
	}

	FlameHaloMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FlameHaloMesh"));
	FlameHaloMesh->SetupAttachment(FlareTipAnchor);
	FlameHaloMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FlameHaloMesh->SetCastShadow(false);
	FlameHaloMesh->SetRelativeScale3D(FVector(0.11f, 0.11f, 0.11f));
	if (SphereMeshFinder.Succeeded())
	{
		FlameHaloMesh->SetStaticMesh(SphereMeshFinder.Object);
	}

	FlareLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("FlareLight"));
	FlareLight->SetupAttachment(FlareTipAnchor);
	FlareLight->SetRelativeLocation(FVector(0.0f, -2.5f, 4.0f));
	FlareLight->SetLightColor(FLinearColor(1.0f, 0.10f, 0.04f));
	FlareLight->SetIntensity(BaseLightIntensity);
	FlareLight->SetAttenuationRadius(1250.0f);
	FlareLight->SetCastShadows(true);

	StimuliSource = CreateDefaultSubobject<UAIPerceptionStimuliSourceComponent>(TEXT("StimuliSource"));
	StimuliSource->bAutoRegister = true;
	StimuliSource->RegisterForSense(UAISense_Sight::StaticClass());
	StimuliSource->RegisterForSense(UAISense_Hearing::StaticClass());
}

void APSFlareActor::BeginPlay()
{
	Super::BeginPlay();

	SetupFlameAndSmokeVisuals();

	if (!bLaunchedExplicitly)
	{
		RemainingBurnTime = BurnDuration;
		bIsLit = true;
		NoiseTimer = 0.25f;
		FlinchCheckTimer = 0.0f;
		SetLitVisualState(true);
		BurnLoopAudioComp = UPSAudioHelper::SpawnAttachedLoop(CollisionSphere, PSAudioPaths::SFX_Flare_BurnLoop, true, 0.78f);
		TriggerNearbyRaptorFlinch();
	}
}

void APSFlareActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopBurnAudio();
	Super::EndPlay(EndPlayReason);
}

void APSFlareActor::SetupFlameAndSmokeVisuals()
{
	UMaterialInterface* FlameMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Assets/Tools/Flare/M_PS_FlareFlame.M_PS_FlareFlame"));
	UMaterialInterface* SmokeMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Assets/Tools/Flare/M_PS_FlareSmoke.M_PS_FlareSmoke"));
	UStaticMesh* SphereMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));

	if (FlareMesh && FlareMesh->GetNumMaterials() > 1)
	{
		TipMaterial = FlareMesh->CreateAndSetMaterialInstanceDynamic(1);
	}

	if (FlameMat)
	{
		if (FlameCoreMesh)
		{
			FlameCoreMesh->SetMaterial(0, FlameMat);
			FlameCoreMaterial = FlameCoreMesh->CreateAndSetMaterialInstanceDynamic(0);
			if (FlameCoreMaterial)
			{
				FlameCoreMaterial->SetVectorParameterValue(TEXT("FlameColor"), FLinearColor(1.0f, 0.68f, 0.38f, 1.0f));
				FlameCoreMaterial->SetScalarParameterValue(TEXT("Intensity"), 24.0f);
			}
		}
		if (FlameConeMesh)
		{
			FlameConeMesh->SetMaterial(0, FlameMat);
			FlameConeMaterial = FlameConeMesh->CreateAndSetMaterialInstanceDynamic(0);
			if (FlameConeMaterial)
			{
				FlameConeMaterial->SetVectorParameterValue(TEXT("FlameColor"), FLinearColor(1.0f, 0.14f, 0.03f, 1.0f));
				FlameConeMaterial->SetScalarParameterValue(TEXT("Intensity"), 16.0f);
			}
		}
		if (FlameHaloMesh)
		{
			FlameHaloMesh->SetMaterial(0, FlameMat);
			FlameHaloMaterial = FlameHaloMesh->CreateAndSetMaterialInstanceDynamic(0);
			if (FlameHaloMaterial)
			{
				FlameHaloMaterial->SetVectorParameterValue(TEXT("FlameColor"), FLinearColor(1.0f, 0.04f, 0.02f, 1.0f));
				FlameHaloMaterial->SetScalarParameterValue(TEXT("Intensity"), 7.0f);
			}
		}
	}

	// Rising translucent smoke plume pool (world-up drifting puffs catching crimson glow)
	SmokePuffMeshes.Reserve(NumSmokePuffs);
	SmokePuffMaterials.Reserve(NumSmokePuffs);
	SmokePuffPhases.Reserve(NumSmokePuffs);
	SmokePuffDriftDirs.Reserve(NumSmokePuffs);

	for (int32 i = 0; i < NumSmokePuffs; ++i)
	{
		const FName PuffName = *FString::Printf(TEXT("FlareSmokePuff_%d"), i);
		UStaticMeshComponent* PuffComp = NewObject<UStaticMeshComponent>(this, PuffName);
		PuffComp->SetupAttachment(RootComponent);
		PuffComp->SetUsingAbsoluteLocation(true);
		PuffComp->SetUsingAbsoluteRotation(true);
		PuffComp->SetUsingAbsoluteScale(true);
		PuffComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		PuffComp->SetCastShadow(false);
		if (SphereMesh)
		{
			PuffComp->SetStaticMesh(SphereMesh);
		}
		PuffComp->RegisterComponent();

		UMaterialInstanceDynamic* PuffMat = nullptr;
		if (SmokeMat)
		{
			PuffComp->SetMaterial(0, SmokeMat);
			PuffMat = PuffComp->CreateAndSetMaterialInstanceDynamic(0);
		}

		SmokePuffMeshes.Add(PuffComp);
		SmokePuffMaterials.Add(PuffMat);
		SmokePuffPhases.Add(static_cast<float>(i) / static_cast<float>(NumSmokePuffs));
		const float Angle = static_cast<float>(i) * 1.15f + FMath::FRandRange(-0.25f, 0.25f);
		SmokePuffDriftDirs.Add(FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)));
	}
}

void APSFlareActor::SetLitVisualState(bool bLit)
{
	if (FlameCoreMesh)
	{
		FlameCoreMesh->SetVisibility(bLit);
	}
	if (FlameConeMesh)
	{
		FlameConeMesh->SetVisibility(bLit);
	}
	if (FlameHaloMesh)
	{
		FlameHaloMesh->SetVisibility(bLit);
	}
	if (FlareLight)
	{
		FlareLight->SetVisibility(bLit);
	}
	if (TipMaterial)
	{
		TipMaterial->SetScalarParameterValue(TEXT("TipGlowIntensity"), bLit ? 14.0f : 0.0f);
	}
	for (UStaticMeshComponent* Puff : SmokePuffMeshes)
	{
		if (Puff)
		{
			Puff->SetVisibility(bLit);
		}
	}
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

void APSFlareActor::LaunchFlare(const FVector& Impulse, APawn* InInstigator, float InRemainingBurnTime, bool bInStartLit)
{
	bLaunchedExplicitly = true;

	if (InInstigator)
	{
		SetInstigator(InInstigator);
	}

	RemainingBurnTime = FMath::Clamp(InRemainingBurnTime, 0.0f, BurnDuration);

	if (CollisionSphere)
	{
		CollisionSphere->AddImpulse(Impulse, NAME_None, true);
		CollisionSphere->AddAngularImpulseInDegrees(FVector(160.0f, 85.0f, 110.0f), NAME_None, true);
	}

	// Unlit thrown flare: NO flame, NO smoke, NO light, NO burn countdown — waits on ground to be picked up with [Q]
	if (!bInStartLit)
	{
		bIsLit = false;
		SetLitVisualState(false);
		StopBurnAudio();
		return;
	}

	if (RemainingBurnTime <= 0.0f)
	{
		bIsLit = false;
		SetLitVisualState(false);
		StopBurnAudio();
		SetLifeSpan(5.0f);
		return;
	}

	bIsLit = true;
	NoiseTimer = 0.25f;
	FlinchCheckTimer = 0.0f;
	SetLitVisualState(true);

	StopBurnAudio();
	BurnLoopAudioComp = UPSAudioHelper::SpawnAttachedLoop(CollisionSphere, PSAudioPaths::SFX_Flare_BurnLoop, true, 0.78f);

	TriggerNearbyRaptorFlinch();
}

void APSFlareActor::UpdateFlameAndSmokeVFX(float DeltaTime)
{
	const float Fade = FMath::Clamp(RemainingBurnTime / 5.0f, 0.0f, 1.0f);
	const float Sputter = 1.0f
		+ 0.22f * FMath::Sin(FlickerPhase)
		+ 0.14f * FMath::Sin(FlickerPhase * 2.37f)
		+ 0.08f * FMath::Sin(FlickerPhase * 5.9f);

	if (FlareLight)
	{
		FlareLight->SetIntensity(BaseLightIntensity * Sputter * Fade);
	}

	if (FlameCoreMesh)
	{
		const float CoreScale = FMath::Clamp(0.85f + 0.22f * Sputter, 0.7f, 1.35f) * Fade;
		FlameCoreMesh->SetRelativeScale3D(FVector(0.036f, 0.052f, 0.036f) * CoreScale);
	}

	if (FlameConeMesh)
	{
		const float ConeHeight = FMath::Clamp(0.8f + 0.35f * Sputter, 0.65f, 1.45f) * Fade;
		FlameConeMesh->SetRelativeScale3D(FVector(0.048f * Fade, 0.048f * Fade, 0.10f * ConeHeight));
		const float Sway = 6.0f * FMath::Sin(FlickerPhase * 1.4f);
		FlameConeMesh->SetRelativeRotation(FRotator(Sway, 0.0f, -90.0f + Sway * 0.5f));
	}

	if (FlameHaloMesh)
	{
		const float HaloScale = (0.10f + 0.025f * Sputter) * Fade;
		FlameHaloMesh->SetRelativeScale3D(FVector(HaloScale));
	}

	if (TipMaterial)
	{
		TipMaterial->SetScalarParameterValue(TEXT("TipGlowIntensity"), 14.0f * Sputter * Fade);
	}

	// Animate rising world-up smoke plume from the flare tip
	const FVector TipWorldLoc = FlareTipAnchor ? FlareTipAnchor->GetComponentLocation() : GetActorLocation();
	for (int32 i = 0; i < SmokePuffMeshes.Num(); ++i)
	{
		UStaticMeshComponent* Puff = SmokePuffMeshes[i];
		if (!Puff)
		{
			continue;
		}

		SmokePuffPhases[i] = FMath::Fmod(SmokePuffPhases[i] + DeltaTime * 0.62f, 1.0f);
		const float T = SmokePuffPhases[i];

		const FVector2D Drift = SmokePuffDriftDirs[i];
		const float RiseZ = T * 82.0f;
		const float Swirl = FMath::Sin(T * 5.0f + static_cast<float>(i) * 1.7f) * 6.5f * T;
		const FVector PuffLoc = TipWorldLoc + FVector(
			Drift.X * (16.0f * T) + Swirl,
			Drift.Y * (16.0f * T) - Swirl * 0.6f,
			3.0f + RiseZ);
		Puff->SetWorldLocation(PuffLoc);

		const float ScaleCm = FMath::Lerp(0.045f, 0.24f, FMath::Pow(T, 0.75f));
		Puff->SetWorldScale3D(FVector(ScaleCm, ScaleCm, ScaleCm * 1.15f));

		if (UMaterialInstanceDynamic* PuffMat = SmokePuffMaterials[i])
		{
			// Fade in quickly near tip, dissolve smoothly as it rises
			const float EnvAlpha = (T < 0.18f) ? (T / 0.18f) : FMath::Pow(1.0f - (T - 0.18f) / 0.82f, 1.35f);
			PuffMat->SetScalarParameterValue(TEXT("Opacity"), 0.36f * EnvAlpha * Fade);

			// Catch hot crimson flare light near base, cool to smoky dark crimson higher up
			const FLinearColor SmokeTint = FLinearColor::LerpUsingHSV(
				FLinearColor(0.85f, 0.13f, 0.07f, 1.0f),
				FLinearColor(0.16f, 0.06f, 0.06f, 1.0f),
				FMath::Clamp(T * 1.25f, 0.0f, 1.0f));
			PuffMat->SetVectorParameterValue(TEXT("SmokeColor"), SmokeTint);
		}
	}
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
		SetLitVisualState(false);
		StopBurnAudio();
		SetLifeSpan(5.0f);
		return;
	}

	FlickerPhase += DeltaTime * 26.0f;
	UpdateFlameAndSmokeVFX(DeltaTime);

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
