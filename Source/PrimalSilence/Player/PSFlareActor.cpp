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
	CollisionSphere->SetNotifyRigidBodyCollision(true);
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

	if (CollisionSphere)
	{
		CollisionSphere->OnComponentHit.AddDynamic(this, &APSFlareActor::OnFlareHit);
	}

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

	// Dynamic expanding translucent smoke plume pool (200 cm -> 700 cm over 60s burn)
	SmokePuffMeshes.Reserve(NumSmokePuffs);
	SmokePuffMaterials.Reserve(NumSmokePuffs);
	SmokePuffPhases.Reserve(NumSmokePuffs);
	SmokePuffDriftDirs.Reserve(NumSmokePuffs);
	SmokePuffRadialFracs.Reserve(NumSmokePuffs);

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
		// Golden-angle spiral distribution for even radial smoke expansion
		const float Angle = static_cast<float>(i) * 2.399963f + FMath::FRandRange(-0.18f, 0.18f);
		SmokePuffDriftDirs.Add(FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)));
		// Mix inner plume puffs (0.20..0.45) and outer expanding halo puffs (0.50..1.00)
		const float RadialFrac = (i < 4)
			? FMath::Lerp(0.12f, 0.38f, static_cast<float>(i) / 3.0f)
			: FMath::Lerp(0.45f, 1.0f, static_cast<float>(i - 4) / static_cast<float>(FMath::Max(1, NumSmokePuffs - 5)));
		SmokePuffRadialFracs.Add(RadialFrac);
	}
}

float APSFlareActor::GetCurrentSmokeRadiusCm() const
{
	const float Elapsed = FMath::Clamp(BurnDuration - RemainingBurnTime, 0.0f, BurnDuration);
	return 200.0f + FMath::Clamp(Elapsed / 10.0f, 0.0f, 5.0f) * 100.0f;
}

void APSFlareActor::OnFlareHit(
	UPrimitiveComponent* HitComp,
	AActor* OtherActor,
	UPrimitiveComponent* OtherComp,
	FVector NormalImpulse,
	const FHitResult& Hit)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const float ImpulseMag = NormalImpulse.Size();
	if (ImpulseMag < 18.0f)
	{
		return;
	}

	const float Now = World->GetTimeSeconds();
	if ((Now - LastDropHitTime) < 0.35f)
	{
		return;
	}
	LastDropHitTime = Now;

	const FVector ImpactLoc = Hit.ImpactPoint.IsNearlyZero() ? GetActorLocation() : FVector(Hit.ImpactPoint);
	const float Volume = FMath::Clamp(0.70f + (ImpulseMag / 3000.0f) * 0.25f, 0.70f, 0.95f);
	const float Pitch = FMath::FRandRange(0.94f, 1.06f);

	UPSAudioHelper::PlayFlareDropSound(World, ImpactLoc, Volume, Pitch);

	// Both lit and unlit thrown flares attract the Indoraptor on ground/wall impact
	UAISense_Hearing::ReportNoiseEvent(
		World,
		ImpactLoc,
		0.85f,
		GetInstigator(),
		1800.0f,
		PSNoiseTags::FlareDrop
	);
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
	// Keep crimson-red flare illumination active for the full 60s, fading only in the last 3s
	const float Fade = FMath::Clamp(RemainingBurnTime / 3.0f, 0.0f, 1.0f);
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

	// Dynamic expanding atmospheric smoke zone:
	// Starts at 200 cm (2.0 m) radius at Elapsed=0s, expands +100 cm every 10s up to 700 cm at 50-60s,
	// while smoothly thinning opacity (0.42 -> 0.10) so it spreads realistically without blinding the screen.
	const float Elapsed = FMath::Clamp(BurnDuration - RemainingBurnTime, 0.0f, BurnDuration);
	const float ExpansionAlpha = FMath::Clamp(Elapsed / 50.0f, 0.0f, 1.0f);
	const float SmokeRadiusCm = GetCurrentSmokeRadiusCm();
	const float BaseOpacity = FMath::Lerp(0.42f, 0.10f, ExpansionAlpha);
	const float MaxRiseZ = FMath::Lerp(90.0f, 185.0f, ExpansionAlpha);

	const FVector TipWorldLoc = FlareTipAnchor ? FlareTipAnchor->GetComponentLocation() : GetActorLocation();
	for (int32 i = 0; i < SmokePuffMeshes.Num(); ++i)
	{
		UStaticMeshComponent* Puff = SmokePuffMeshes[i];
		if (!Puff)
		{
			continue;
		}

		// Slower drift as the cloud widens so it feels heavy and atmospheric
		const float PhaseRate = FMath::Lerp(0.55f, 0.28f, ExpansionAlpha);
		SmokePuffPhases[i] = FMath::Fmod(SmokePuffPhases[i] + DeltaTime * PhaseRate, 1.0f);
		const float T = SmokePuffPhases[i];

		const FVector2D Drift = SmokePuffDriftDirs[i];
		const float RadialFrac = SmokePuffRadialFracs.IsValidIndex(i) ? SmokePuffRadialFracs[i] : 0.65f;
		const float SpreadDist = SmokeRadiusCm * RadialFrac * FMath::Pow(T, 0.65f);
		const float RiseZ = T * MaxRiseZ * FMath::Lerp(0.65f, 1.0f, 1.0f - RadialFrac * 0.4f);
		const float Swirl = FMath::Sin(T * 4.2f + static_cast<float>(i) * 1.7f) * (10.0f + 16.0f * ExpansionAlpha) * T;

		const FVector PuffLoc = TipWorldLoc + FVector(
			Drift.X * SpreadDist + Swirl,
			Drift.Y * SpreadDist - Swirl * 0.6f,
			6.0f + RiseZ);
		Puff->SetWorldLocation(PuffLoc);

		// Sphere BasicShape has 100 cm diameter (radius 50 cm) at scale 1.0
		const float MinScale = FMath::Lerp(0.12f, 0.38f, ExpansionAlpha);
		const float MaxScale = FMath::Lerp(0.55f, 1.65f, ExpansionAlpha);
		const float ScaleVal = FMath::Lerp(MinScale, MaxScale, FMath::Pow(T, 0.7f));
		Puff->SetWorldScale3D(FVector(ScaleVal, ScaleVal, ScaleVal * 0.72f));

		if (UMaterialInstanceDynamic* PuffMat = SmokePuffMaterials[i])
		{
			// Fade in smoothly near tip, dissolve gently as it expands outward
			const float EnvAlpha = (T < 0.20f) ? (T / 0.20f) : FMath::Pow(1.0f - (T - 0.20f) / 0.80f, 1.25f);
			PuffMat->SetScalarParameterValue(TEXT("Opacity"), BaseOpacity * EnvAlpha * Fade);

			// Catch hot crimson flare light near center, cool to smoky dark crimson at outer rim
			const float ColorT = FMath::Clamp(T * 0.85f + RadialFrac * 0.35f, 0.0f, 1.0f);
			const FLinearColor SmokeTint = FLinearColor::LerpUsingHSV(
				FLinearColor(0.88f, 0.14f, 0.08f, 1.0f),
				FLinearColor(0.18f, 0.06f, 0.07f, 1.0f),
				ColorT);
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
