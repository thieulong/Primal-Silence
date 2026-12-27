#include "Player/PSFlareActor.h"
#include "AI/PSRaptorCharacter.h"
#include "Core/PSAudioHelper.h"
#include "Core/PSTypes.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/AudioComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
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

	static ConstructorHelpers::FObjectFinder<UStaticMesh> PlaneMeshFinder(TEXT("/Engine/BasicShapes/Plane.Plane"));

	FlameCoreQuad = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FlameCoreQuad"));
	FlameCoreQuad->SetupAttachment(FlareTipAnchor);
	FlameCoreQuad->SetUsingAbsoluteRotation(true);
	FlameCoreQuad->SetUsingAbsoluteScale(true);
	FlameCoreQuad->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FlameCoreQuad->SetCastShadow(false);
	FlameCoreQuad->SetWorldScale3D(FVector(0.14f));
	if (PlaneMeshFinder.Succeeded())
	{
		FlameCoreQuad->SetStaticMesh(PlaneMeshFinder.Object);
	}

	FlameHaloQuad = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FlameHaloQuad"));
	FlameHaloQuad->SetupAttachment(FlareTipAnchor);
	FlameHaloQuad->SetUsingAbsoluteRotation(true);
	FlameHaloQuad->SetUsingAbsoluteScale(true);
	FlameHaloQuad->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FlameHaloQuad->SetCastShadow(false);
	FlameHaloQuad->SetWorldScale3D(FVector(0.38f));
	if (PlaneMeshFinder.Succeeded())
	{
		FlameHaloQuad->SetStaticMesh(PlaneMeshFinder.Object);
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
	UStaticMesh* PlaneMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));

	if (FlareMesh && FlareMesh->GetNumMaterials() > 1)
	{
		TipMaterial = FlareMesh->CreateAndSetMaterialInstanceDynamic(1);
	}

	if (FlameMat)
	{
		if (FlameCoreQuad)
		{
			FlameCoreQuad->SetMaterial(0, FlameMat);
			FlameCoreMaterial = FlameCoreQuad->CreateAndSetMaterialInstanceDynamic(0);
			if (FlameCoreMaterial)
			{
				FlameCoreMaterial->SetVectorParameterValue(TEXT("FlameColor"), FLinearColor(1.0f, 0.78f, 0.45f, 1.0f));
				FlameCoreMaterial->SetScalarParameterValue(TEXT("Intensity"), 20.0f);
			}
		}
		if (FlameHaloQuad)
		{
			FlameHaloQuad->SetMaterial(0, FlameMat);
			FlameHaloMaterial = FlameHaloQuad->CreateAndSetMaterialInstanceDynamic(0);
			if (FlameHaloMaterial)
			{
				FlameHaloMaterial->SetVectorParameterValue(TEXT("FlameColor"), FLinearColor(1.0f, 0.10f, 0.03f, 1.0f));
				FlameHaloMaterial->SetScalarParameterValue(TEXT("Intensity"), 7.0f);
			}
		}
	}

	// Dynamic expanding camera-facing wispy billboard smoke quads (200 cm -> 700 cm over 60s burn)
	SmokePuffMeshes.Reserve(NumSmokePuffs);
	SmokePuffMaterials.Reserve(NumSmokePuffs);
	SmokePuffPhases.Reserve(NumSmokePuffs);
	SmokePuffDriftDirs.Reserve(NumSmokePuffs);
	SmokePuffRadialFracs.Reserve(NumSmokePuffs);
	SmokePuffAngles.Reserve(NumSmokePuffs);
	SmokePuffSpinRates.Reserve(NumSmokePuffs);
	SmokePuffSizeScales.Reserve(NumSmokePuffs);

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
		if (PlaneMesh)
		{
			PuffComp->SetStaticMesh(PlaneMesh);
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
		const float Angle = static_cast<float>(i) * 2.399963f + FMath::FRandRange(-0.22f, 0.22f);
		SmokePuffDriftDirs.Add(FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)));
		// Mix inner plume puffs (0.12..0.40) and outer expanding halo puffs (0.45..1.00)
		const float RadialFrac = (i < 5)
			? FMath::Lerp(0.10f, 0.38f, static_cast<float>(i) / 4.0f)
			: FMath::Lerp(0.44f, 1.0f, static_cast<float>(i - 5) / static_cast<float>(FMath::Max(1, NumSmokePuffs - 6)));
		SmokePuffRadialFracs.Add(RadialFrac);
		SmokePuffAngles.Add(FMath::FRandRange(0.0f, UE_TWO_PI));
		const float SpinDir = (i % 2 == 0) ? 1.0f : -1.0f;
		SmokePuffSpinRates.Add(SpinDir * FMath::FRandRange(0.22f, 0.65f));
		SmokePuffSizeScales.Add(FMath::FRandRange(0.82f, 1.28f));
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
	if (FlameCoreQuad)
	{
		FlameCoreQuad->SetVisibility(bLit);
	}
	if (FlameHaloQuad)
	{
		FlameHaloQuad->SetVisibility(bLit);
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

	const FVector TipWorldLoc = FlareTipAnchor ? FlareTipAnchor->GetComponentLocation() : GetActorLocation();

	// Resolve active player camera location for crisp billboard quad orientation
	FVector CamLoc = TipWorldLoc + FVector(120.0f, 0.0f, 90.0f);
	if (UWorld* World = GetWorld())
	{
		if (APlayerController* PC = World->GetFirstPlayerController())
		{
			if (PC->PlayerCameraManager)
			{
				CamLoc = PC->PlayerCameraManager->GetCameraLocation();
			}
			else if (const APawn* PlayerPawn = PC->GetPawn())
			{
				CamLoc = PlayerPawn->GetActorLocation() + FVector(0.0f, 0.0f, 64.0f);
			}
		}
	}

	auto MakeBillboardQuat = [&CamLoc](const FVector& QuadLoc, float SpinRad) -> FQuat
	{
		const FVector ToCam = (CamLoc - QuadLoc).GetSafeNormal();
		const FQuat FaceQuat = FRotationMatrix::MakeFromZ(ToCam.IsNearlyZero() ? FVector::ForwardVector : ToCam).ToQuat();
		return FaceQuat * FQuat(FVector::UpVector, SpinRad);
	};

	if (FlareLight)
	{
		FlareLight->SetIntensity(BaseLightIntensity * Sputter * Fade);
	}

	if (FlameCoreQuad)
	{
		const float CoreScale = FMath::Clamp(0.11f + 0.032f * Sputter, 0.08f, 0.18f) * Fade;
		FlameCoreQuad->SetWorldScale3D(FVector(CoreScale, CoreScale * 1.22f, CoreScale));
		FlameCoreQuad->SetWorldRotation(MakeBillboardQuat(TipWorldLoc, FlickerPhase * 0.20f));
	}

	if (FlameHaloQuad)
	{
		const float HaloScale = (0.34f + 0.075f * Sputter) * Fade;
		FlameHaloQuad->SetWorldScale3D(FVector(HaloScale));
		FlameHaloQuad->SetWorldRotation(MakeBillboardQuat(TipWorldLoc, -FlickerPhase * 0.11f));
	}

	if (TipMaterial)
	{
		TipMaterial->SetScalarParameterValue(TEXT("TipGlowIntensity"), 14.0f * Sputter * Fade);
	}

	// Dynamic expanding wispy smoke zone:
	// Starts at 200 cm (2.0 m) radius at Elapsed=0s, expands +100 cm every 10s up to 700 cm at 50-60s,
	// while smoothly thinning opacity (0.38 -> 0.08) so puffs blend naturally via DepthFade.
	const float Elapsed = FMath::Clamp(BurnDuration - RemainingBurnTime, 0.0f, BurnDuration);
	const float ExpansionAlpha = FMath::Clamp(Elapsed / 50.0f, 0.0f, 1.0f);
	const float SmokeRadiusCm = GetCurrentSmokeRadiusCm();
	const float BaseOpacity = FMath::Lerp(0.38f, 0.08f, ExpansionAlpha);
	const float MaxRiseZ = FMath::Lerp(95.0f, 195.0f, ExpansionAlpha);

	for (int32 i = 0; i < SmokePuffMeshes.Num(); ++i)
	{
		UStaticMeshComponent* Puff = SmokePuffMeshes[i];
		if (!Puff)
		{
			continue;
		}

		// Slower drift as the cloud widens so it feels heavy and atmospheric
		const float PhaseRate = FMath::Lerp(0.48f, 0.24f, ExpansionAlpha);
		SmokePuffPhases[i] = FMath::Fmod(SmokePuffPhases[i] + DeltaTime * PhaseRate, 1.0f);
		const float T = SmokePuffPhases[i];

		const FVector2D Drift = SmokePuffDriftDirs[i];
		const float RadialFrac = SmokePuffRadialFracs.IsValidIndex(i) ? SmokePuffRadialFracs[i] : 0.65f;
		const float SpreadDist = SmokeRadiusCm * RadialFrac * FMath::Pow(T, 0.65f);
		const float RiseZ = T * MaxRiseZ * FMath::Lerp(0.65f, 1.0f, 1.0f - RadialFrac * 0.35f);
		const float Swirl = FMath::Sin(T * 4.2f + static_cast<float>(i) * 1.7f) * (12.0f + 18.0f * ExpansionAlpha) * T;

		const FVector PuffLoc = TipWorldLoc + FVector(
			Drift.X * SpreadDist + Swirl,
			Drift.Y * SpreadDist - Swirl * 0.6f,
			8.0f + RiseZ);
		Puff->SetWorldLocation(PuffLoc);

		if (SmokePuffAngles.IsValidIndex(i) && SmokePuffSpinRates.IsValidIndex(i))
		{
			SmokePuffAngles[i] = FMath::Fmod(SmokePuffAngles[i] + SmokePuffSpinRates[i] * DeltaTime, UE_TWO_PI);
			Puff->SetWorldRotation(MakeBillboardQuat(PuffLoc, SmokePuffAngles[i]));
		}

		// Plane BasicShape is 100x100 cm at scale 1.0
		const float SizeJitter = SmokePuffSizeScales.IsValidIndex(i) ? SmokePuffSizeScales[i] : 1.0f;
		const float MinScale = FMath::Lerp(0.45f, 0.90f, ExpansionAlpha);
		const float MaxScale = FMath::Lerp(1.35f, 2.75f, ExpansionAlpha);
		const float ScaleVal = FMath::Lerp(MinScale, MaxScale, FMath::Pow(T, 0.68f)) * SizeJitter;
		Puff->SetWorldScale3D(FVector(ScaleVal));

		if (UMaterialInstanceDynamic* PuffMat = SmokePuffMaterials[i])
		{
			// Fade in smoothly near tip, dissolve gently as it expands outward
			const float EnvAlpha = (T < 0.20f) ? (T / 0.20f) : FMath::Pow(1.0f - (T - 0.20f) / 0.80f, 1.25f);
			PuffMat->SetScalarParameterValue(TEXT("SmokeOpacity"), BaseOpacity * EnvAlpha * Fade);

			// Catch warm crimson flare light near center, cool to smoky dark crimson-charcoal at outer rim
			const float ColorT = FMath::Clamp(T * 0.85f + RadialFrac * 0.35f, 0.0f, 1.0f);
			const FLinearColor SmokeTint = FLinearColor::LerpUsingHSV(
				FLinearColor(0.92f, 0.16f, 0.08f, 1.0f),
				FLinearColor(0.20f, 0.07f, 0.08f, 1.0f),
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
