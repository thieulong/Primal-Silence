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

	FlamePlumePrimary = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FlamePlumePrimary"));
	FlamePlumePrimary->SetupAttachment(FlareTipAnchor);
	FlamePlumePrimary->SetUsingAbsoluteLocation(true);
	FlamePlumePrimary->SetUsingAbsoluteRotation(true);
	FlamePlumePrimary->SetUsingAbsoluteScale(true);
	FlamePlumePrimary->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FlamePlumePrimary->SetCastShadow(false);
	FlamePlumePrimary->SetWorldScale3D(FVector(0.18f, 0.26f, 0.18f));
	if (PlaneMeshFinder.Succeeded())
	{
		FlamePlumePrimary->SetStaticMesh(PlaneMeshFinder.Object);
	}

	FlamePlumeSecondary = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FlamePlumeSecondary"));
	FlamePlumeSecondary->SetupAttachment(FlareTipAnchor);
	FlamePlumeSecondary->SetUsingAbsoluteLocation(true);
	FlamePlumeSecondary->SetUsingAbsoluteRotation(true);
	FlamePlumeSecondary->SetUsingAbsoluteScale(true);
	FlamePlumeSecondary->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FlamePlumeSecondary->SetCastShadow(false);
	FlamePlumeSecondary->SetWorldScale3D(FVector(0.14f, 0.20f, 0.14f));
	if (PlaneMeshFinder.Succeeded())
	{
		FlamePlumeSecondary->SetStaticMesh(PlaneMeshFinder.Object);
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
	UMaterialInterface* SparkMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Assets/Tools/Flare/M_PS_FlareSpark.M_PS_FlareSpark"));
	UMaterialInterface* SmokeMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Assets/Tools/Flare/M_PS_FlareSmoke.M_PS_FlareSmoke"));
	UStaticMesh* PlaneMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));

	if (FlareMesh && FlareMesh->GetNumMaterials() > 1)
	{
		TipMaterial = FlareMesh->CreateAndSetMaterialInstanceDynamic(1);
	}

	if (FlameMat)
	{
		if (FlamePlumePrimary)
		{
			FlamePlumePrimary->SetMaterial(0, FlameMat);
			FlamePrimaryMaterial = FlamePlumePrimary->CreateAndSetMaterialInstanceDynamic(0);
			if (FlamePrimaryMaterial)
			{
				FlamePrimaryMaterial->SetVectorParameterValue(TEXT("FlameColor"), FLinearColor(1.0f, 0.10f, 0.02f, 1.0f));
				FlamePrimaryMaterial->SetVectorParameterValue(TEXT("CoreColor"), FLinearColor(1.0f, 0.62f, 0.16f, 1.0f));
				FlamePrimaryMaterial->SetScalarParameterValue(TEXT("Intensity"), 15.0f);
				FlamePrimaryMaterial->SetScalarParameterValue(TEXT("FlickerSpeed"), 3.4f);
			}
		}
		if (FlamePlumeSecondary)
		{
			FlamePlumeSecondary->SetMaterial(0, FlameMat);
			FlameSecondaryMaterial = FlamePlumeSecondary->CreateAndSetMaterialInstanceDynamic(0);
			if (FlameSecondaryMaterial)
			{
				FlameSecondaryMaterial->SetVectorParameterValue(TEXT("FlameColor"), FLinearColor(1.0f, 0.08f, 0.02f, 1.0f));
				FlameSecondaryMaterial->SetVectorParameterValue(TEXT("CoreColor"), FLinearColor(1.0f, 0.44f, 0.10f, 1.0f));
				FlameSecondaryMaterial->SetScalarParameterValue(TEXT("Intensity"), 10.5f);
				FlameSecondaryMaterial->SetScalarParameterValue(TEXT("FlickerSpeed"), 4.6f);
			}
		}
	}

	// 14 glowing red/orange arcing spark particles shooting from flare tip
	const FVector InitTip = FlareTipAnchor ? FlareTipAnchor->GetComponentLocation() : GetActorLocation();
	SparkMeshes.Reserve(NumSparks);
	SparkMaterials.Reserve(NumSparks);
	SparkPositions.Reserve(NumSparks);
	SparkVelocities.Reserve(NumSparks);
	SparkAges.Reserve(NumSparks);
	SparkLifetimes.Reserve(NumSparks);
	SparkSizes.Reserve(NumSparks);

	for (int32 i = 0; i < NumSparks; ++i)
	{
		const FName SparkName = *FString::Printf(TEXT("FlareSpark_%d"), i);
		UStaticMeshComponent* SparkComp = NewObject<UStaticMeshComponent>(this, SparkName);
		SparkComp->SetupAttachment(RootComponent);
		SparkComp->SetUsingAbsoluteLocation(true);
		SparkComp->SetUsingAbsoluteRotation(true);
		SparkComp->SetUsingAbsoluteScale(true);
		SparkComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		SparkComp->SetCastShadow(false);
		if (PlaneMesh)
		{
			SparkComp->SetStaticMesh(PlaneMesh);
		}
		SparkComp->RegisterComponent();

		UMaterialInstanceDynamic* SMat = nullptr;
		if (SparkMat)
		{
			SparkComp->SetMaterial(0, SparkMat);
			SMat = SparkComp->CreateAndSetMaterialInstanceDynamic(0);
			if (SMat)
			{
				const float ColorMix = FMath::FRand();
				const FLinearColor SparkCol = FMath::Lerp(
					FLinearColor(1.0f, 0.16f, 0.03f, 1.0f),
					FLinearColor(1.0f, 0.64f, 0.14f, 1.0f),
					ColorMix);
				SMat->SetVectorParameterValue(TEXT("SparkColor"), SparkCol);
				SMat->SetScalarParameterValue(TEXT("Intensity"), 18.0f);
			}
		}

		const float Life = FMath::FRandRange(0.28f, 0.62f);
		SparkMeshes.Add(SparkComp);
		SparkMaterials.Add(SMat);
		SparkPositions.Add(InitTip);
		SparkVelocities.Add(FVector(FMath::FRandRange(-75.0f, 75.0f), FMath::FRandRange(-75.0f, 75.0f), FMath::FRandRange(80.0f, 165.0f)));
		SparkAges.Add(FMath::FRandRange(0.0f, Life));
		SparkLifetimes.Add(Life);
		SparkSizes.Add(FMath::FRandRange(0.018f, 0.038f));
	}

	// Dense expanding wispy smoke zone: 500 cm (0-10s) then +100 cm/s (10-60s) while thinning toward 0.04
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
		const float Angle = static_cast<float>(i) * 2.399963f + FMath::FRandRange(-0.22f, 0.22f);
		SmokePuffDriftDirs.Add(FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)));
		// Rich layered radial distribution: dense inner plume + broad atmospheric outer cloud
		const float RadialFrac = (i < 8)
			? FMath::Lerp(0.08f, 0.36f, static_cast<float>(i) / 7.0f)
			: FMath::Lerp(0.40f, 1.0f, static_cast<float>(i - 8) / static_cast<float>(FMath::Max(1, NumSmokePuffs - 9)));
		SmokePuffRadialFracs.Add(RadialFrac);
		SmokePuffAngles.Add(FMath::FRandRange(0.0f, UE_TWO_PI));
		const float SpinDir = (i % 2 == 0) ? 1.0f : -1.0f;
		SmokePuffSpinRates.Add(SpinDir * FMath::FRandRange(0.22f, 0.65f));
		SmokePuffSizeScales.Add(FMath::FRandRange(0.85f, 1.32f));
	}
}

float APSFlareActor::GetCurrentSmokeRadiusCm() const
{
	const float Elapsed = FMath::Clamp(BurnDuration - RemainingBurnTime, 0.0f, BurnDuration);
	return 500.0f + FMath::Max(0.0f, Elapsed - 10.0f) * 100.0f;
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
	if (FlamePlumePrimary)
	{
		FlamePlumePrimary->SetVisibility(bLit);
	}
	if (FlamePlumeSecondary)
	{
		FlamePlumeSecondary->SetVisibility(bLit);
	}
	if (FlareLight)
	{
		FlareLight->SetVisibility(bLit);
	}
	if (TipMaterial)
	{
		TipMaterial->SetScalarParameterValue(TEXT("TipGlowIntensity"), bLit ? 14.0f : 0.0f);
	}
	for (UStaticMeshComponent* Spark : SparkMeshes)
	{
		if (Spark)
		{
			Spark->SetVisibility(bLit);
		}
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

	auto MakeUprightFlameQuat = [&CamLoc](const FVector& QuadLoc, const FVector& FlameUp, float TiltRad) -> FQuat
	{
		FVector ToCam = CamLoc - QuadLoc;
		ToCam -= FlameUp * FVector::DotProduct(ToCam, FlameUp);
		if (!ToCam.Normalize())
		{
			ToCam = FVector::ForwardVector;
		}
		// Plane local +Z faces camera, local -Y (UV V=0 flame tips) points along +FlameUp
		const FQuat BaseQuat = FRotationMatrix::MakeFromZY(ToCam, -FlameUp).ToQuat();
		return BaseQuat * FQuat(FVector::UpVector, TiltRad);
	};

	if (FlareLight)
	{
		FlareLight->SetIntensity(BaseLightIntensity * Sputter * Fade);
	}

	const FVector FlameUp = FVector::UpVector;
	if (FlamePlumePrimary)
	{
		const float WScale = FMath::Clamp(0.16f + 0.035f * Sputter, 0.12f, 0.24f) * Fade;
		const float HScale = FMath::Clamp(0.22f + 0.065f * Sputter, 0.16f, 0.34f) * Fade;
		const float SwayTilt = FMath::Sin(FlickerPhase * 0.72f) * 0.11f;
		FlamePlumePrimary->SetWorldLocation(TipWorldLoc + FlameUp * (HScale * 42.0f));
		FlamePlumePrimary->SetWorldScale3D(FVector(WScale, HScale, WScale));
		FlamePlumePrimary->SetWorldRotation(MakeUprightFlameQuat(TipWorldLoc, FlameUp, SwayTilt));
	}

	if (FlamePlumeSecondary)
	{
		const float WScale = FMath::Clamp(0.13f + 0.030f * Sputter, 0.10f, 0.20f) * Fade;
		const float HScale = FMath::Clamp(0.17f + 0.055f * Sputter, 0.12f, 0.28f) * Fade;
		const float SwayTilt = FMath::Cos(FlickerPhase * 0.95f) * 0.18f;
		FlamePlumeSecondary->SetWorldLocation(TipWorldLoc + FlameUp * (HScale * 38.0f) + FVector(1.2f, -1.2f, 0.0f));
		FlamePlumeSecondary->SetWorldScale3D(FVector(WScale, HScale, WScale));
		FlamePlumeSecondary->SetWorldRotation(MakeUprightFlameQuat(TipWorldLoc, FlameUp, SwayTilt));
	}

	if (TipMaterial)
	{
		TipMaterial->SetScalarParameterValue(TEXT("TipGlowIntensity"), 14.0f * Sputter * Fade);
	}

	// Update 14 glowing red/orange arcing spark particles shooting out from flare tip
	constexpr float SparkGravity = 340.0f;
	for (int32 i = 0; i < SparkMeshes.Num(); ++i)
	{
		UStaticMeshComponent* Spark = SparkMeshes[i];
		if (!Spark)
		{
			continue;
		}

		SparkAges[i] += DeltaTime;
		if (SparkAges[i] >= SparkLifetimes[i])
		{
			SparkAges[i] = 0.0f;
			SparkLifetimes[i] = FMath::FRandRange(0.28f, 0.62f);
			SparkPositions[i] = TipWorldLoc + FVector(FMath::FRandRange(-1.5f, 1.5f), FMath::FRandRange(-1.5f, 1.5f), FMath::FRandRange(0.0f, 3.0f));
			const float Az = FMath::FRandRange(0.0f, UE_TWO_PI);
			const float HorzSpeed = FMath::FRandRange(28.0f, 95.0f);
			const float UpSpeed = FMath::FRandRange(85.0f, 175.0f);
			SparkVelocities[i] = FVector(FMath::Cos(Az) * HorzSpeed, FMath::Sin(Az) * HorzSpeed, UpSpeed);
		}
		else
		{
			SparkVelocities[i].Z -= SparkGravity * DeltaTime;
			SparkPositions[i] += SparkVelocities[i] * DeltaTime;
		}

		const float LifeFrac = FMath::Clamp(SparkAges[i] / FMath::Max(0.05f, SparkLifetimes[i]), 0.0f, 1.0f);
		const float SparkAlpha = (1.0f - LifeFrac) * (1.0f - LifeFrac) * Fade;
		const float SSize = SparkSizes[i] * FMath::Lerp(1.15f, 0.45f, LifeFrac);

		Spark->SetWorldLocation(SparkPositions[i]);
		Spark->SetWorldRotation(MakeBillboardQuat(SparkPositions[i], LifeFrac * 2.5f + static_cast<float>(i)));
		Spark->SetWorldScale3D(FVector(SSize, SSize * 1.65f, SSize));

		if (UMaterialInstanceDynamic* SMat = SparkMaterials[i])
		{
			SMat->SetScalarParameterValue(TEXT("Intensity"), 22.0f * SparkAlpha);
		}
	}

	// Thicker expanding wispy smoke zone (60s burn):
	// 0-10s: dense atmospheric cloud within 500 cm (5.0 m) radius, rich smoky opacity ~0.52.
	// 10-60s: expands +100 cm (+1.0 m) every 1 second continuously while smoothly thinning down toward 0.04.
	const float Elapsed = FMath::Clamp(BurnDuration - RemainingBurnTime, 0.0f, BurnDuration);
	const float ThinAlpha = FMath::Clamp((Elapsed - 10.0f) / 50.0f, 0.0f, 1.0f);
	const float SmokeRadiusCm = GetCurrentSmokeRadiusCm();
	const float BaseOpacity = FMath::Lerp(0.52f, 0.04f, FMath::Pow(ThinAlpha, 0.85f));
	const float MaxRiseZ = FMath::Lerp(135.0f, 260.0f, ThinAlpha);

	for (int32 i = 0; i < SmokePuffMeshes.Num(); ++i)
	{
		UStaticMeshComponent* Puff = SmokePuffMeshes[i];
		if (!Puff)
		{
			continue;
		}

		const float PhaseRate = FMath::Lerp(0.42f, 0.20f, ThinAlpha);
		SmokePuffPhases[i] = FMath::Fmod(SmokePuffPhases[i] + DeltaTime * PhaseRate, 1.0f);
		const float T = SmokePuffPhases[i];

		const FVector2D Drift = SmokePuffDriftDirs[i];
		const float RadialFrac = SmokePuffRadialFracs.IsValidIndex(i) ? SmokePuffRadialFracs[i] : 0.65f;
		const float SpreadDist = SmokeRadiusCm * RadialFrac * FMath::Pow(T, 0.62f);
		const float RiseZ = T * MaxRiseZ * FMath::Lerp(0.62f, 1.0f, 1.0f - RadialFrac * 0.35f);
		const float Swirl = FMath::Sin(T * 4.2f + static_cast<float>(i) * 1.7f) * (16.0f + 26.0f * ThinAlpha) * T;

		const FVector PuffLoc = TipWorldLoc + FVector(
			Drift.X * SpreadDist + Swirl,
			Drift.Y * SpreadDist - Swirl * 0.6f,
			10.0f + RiseZ);
		Puff->SetWorldLocation(PuffLoc);

		if (SmokePuffAngles.IsValidIndex(i) && SmokePuffSpinRates.IsValidIndex(i))
		{
			SmokePuffAngles[i] = FMath::Fmod(SmokePuffAngles[i] + SmokePuffSpinRates[i] * DeltaTime, UE_TWO_PI);
			Puff->SetWorldRotation(MakeBillboardQuat(PuffLoc, SmokePuffAngles[i]));
		}

		// Plane BasicShape is 100x100 cm at scale 1.0 — broad soft wispy clouds filling the expanding radius
		const float SizeJitter = SmokePuffSizeScales.IsValidIndex(i) ? SmokePuffSizeScales[i] : 1.0f;
		const float MinScale = FMath::Lerp(0.75f, 1.45f, ThinAlpha);
		const float MaxScale = FMath::Lerp(2.35f, 4.40f, ThinAlpha);
		const float ScaleVal = FMath::Lerp(MinScale, MaxScale, FMath::Pow(T, 0.66f)) * SizeJitter;
		Puff->SetWorldScale3D(FVector(ScaleVal));

		if (UMaterialInstanceDynamic* PuffMat = SmokePuffMaterials[i])
		{
			const float EnvAlpha = (T < 0.18f) ? (T / 0.18f) : FMath::Pow(1.0f - (T - 0.18f) / 0.82f, 1.20f);
			PuffMat->SetScalarParameterValue(TEXT("SmokeOpacity"), BaseOpacity * EnvAlpha * Fade);

			const float ColorT = FMath::Clamp(T * 0.85f + RadialFrac * 0.35f, 0.0f, 1.0f);
			const FLinearColor SmokeTint = FLinearColor::LerpUsingHSV(
				FLinearColor(0.92f, 0.16f, 0.08f, 1.0f),
				FLinearColor(0.22f, 0.08f, 0.09f, 1.0f),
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
		// Spent flare remains permanently on the floor (unlit, zero VFX/light/audio, no SetLifeSpan delete)
		RemainingBurnTime = 0.0f;
		bIsLit = false;
		SetLitVisualState(false);
		StopBurnAudio();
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
