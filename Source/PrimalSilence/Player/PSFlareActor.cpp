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

	// Compact 2.0 cm radius sphere with CCD so flare lies 100% flat on the floor and rolls smoothly without 45-deg propping
	CollisionSphere = CreateDefaultSubobject<USphereComponent>(TEXT("CollisionSphere"));
	CollisionSphere->InitSphereRadius(2.0f);
	CollisionSphere->SetSimulatePhysics(true);
	CollisionSphere->SetEnableGravity(true);
	CollisionSphere->SetLinearDamping(0.45f);
	CollisionSphere->SetAngularDamping(2.8f);
	CollisionSphere->BodyInstance.bUseCCD = true;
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

	// Short, thick, sparky chemical road-flare nozzle planes attached strictly along FlareTipAnchor's outward -Y axis
	FlamePlumePrimary = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FlamePlumePrimary"));
	FlamePlumePrimary->SetupAttachment(FlareTipAnchor);
	FlamePlumePrimary->SetRelativeLocation(FVector(0.0f, -1.4f, 0.0f));
	FlamePlumePrimary->SetRelativeRotation(FRotator(0.0f, 0.0f, 0.0f));
	FlamePlumePrimary->SetRelativeScale3D(FVector(0.074f, 0.048f, 0.074f));
	FlamePlumePrimary->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FlamePlumePrimary->SetCastShadow(false);
	if (PlaneMeshFinder.Succeeded())
	{
		FlamePlumePrimary->SetStaticMesh(PlaneMeshFinder.Object);
	}

	FlamePlumeSecondary = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FlamePlumeSecondary"));
	FlamePlumeSecondary->SetupAttachment(FlareTipAnchor);
	FlamePlumeSecondary->SetRelativeLocation(FVector(0.0f, -1.2f, 0.0f));
	FlamePlumeSecondary->SetRelativeRotation(FRotator(90.0f, 0.0f, 0.0f));
	FlamePlumeSecondary->SetRelativeScale3D(FVector(0.064f, 0.042f, 0.064f));
	FlamePlumeSecondary->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FlamePlumeSecondary->SetCastShadow(false);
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
		bHasLanded = true;
		bHasSettled = true;
		SmokeElapsedTime = 0.0f;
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
	StopRollAudio();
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
				FlamePrimaryMaterial->SetVectorParameterValue(TEXT("FlameColor"), FLinearColor(1.0f, 0.16f, 0.02f, 1.0f));
				FlamePrimaryMaterial->SetVectorParameterValue(TEXT("CoreColor"), FLinearColor(1.0f, 0.54f, 0.10f, 1.0f));
				FlamePrimaryMaterial->SetScalarParameterValue(TEXT("Intensity"), 6.0f);
				FlamePrimaryMaterial->SetScalarParameterValue(TEXT("FlickerSpeed"), 3.8f);
			}
		}
		if (FlamePlumeSecondary)
		{
			FlamePlumeSecondary->SetMaterial(0, FlameMat);
			FlameSecondaryMaterial = FlamePlumeSecondary->CreateAndSetMaterialInstanceDynamic(0);
			if (FlameSecondaryMaterial)
			{
				FlameSecondaryMaterial->SetVectorParameterValue(TEXT("FlameColor"), FLinearColor(1.0f, 0.13f, 0.015f, 1.0f));
				FlameSecondaryMaterial->SetVectorParameterValue(TEXT("CoreColor"), FLinearColor(1.0f, 0.44f, 0.08f, 1.0f));
				FlameSecondaryMaterial->SetScalarParameterValue(TEXT("Intensity"), 4.5f);
				FlameSecondaryMaterial->SetScalarParameterValue(TEXT("FlickerSpeed"), 5.0f);
			}
		}
	}

	// 5 tiny, delicate red-orange pinprick sparks shooting briefly straight out along flare stick axis
	const FVector InitTip = FlareTipAnchor ? FlareTipAnchor->GetComponentLocation() : GetActorLocation();
	const FVector InitAxis = FlareTipAnchor ? -FlareTipAnchor->GetComponentTransform().GetUnitAxis(EAxis::Y) : FVector::UpVector;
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
					FLinearColor(1.0f, 0.18f, 0.02f, 1.0f),
					FLinearColor(1.0f, 0.48f, 0.08f, 1.0f),
					ColorMix);
				SMat->SetVectorParameterValue(TEXT("SparkColor"), SparkCol);
				SMat->SetScalarParameterValue(TEXT("Intensity"), 7.5f);
			}
		}

		const float Life = FMath::FRandRange(0.14f, 0.30f);
		SparkMeshes.Add(SparkComp);
		SparkMaterials.Add(SMat);
		SparkPositions.Add(InitTip);
		SparkVelocities.Add(InitAxis * FMath::FRandRange(65.0f, 130.0f));
		SparkAges.Add(FMath::FRandRange(0.0f, Life));
		SparkLifetimes.Add(Life);
		SparkSizes.Add(FMath::FRandRange(0.005f, 0.010f));
	}

	// Dense expanding wispy smoke zone: starts ONLY after flare settles on the floor.
	// Height starts tall (300 cm) and lowers by 40 cm every 10s; radius starts 200 cm and expands +50 cm every 10s.
	SmokePuffMeshes.Reserve(NumSmokePuffs);
	SmokePuffMaterials.Reserve(NumSmokePuffs);
	SmokePuffPhases.Reserve(NumSmokePuffs);
	SmokePuffPhaseRates.Reserve(NumSmokePuffs);
	SmokePuffDriftDirs.Reserve(NumSmokePuffs);
	SmokePuffRadialFracs.Reserve(NumSmokePuffs);
	SmokePuffAngles.Reserve(NumSmokePuffs);
	SmokePuffSpinRates.Reserve(NumSmokePuffs);
	SmokePuffSizeScales.Reserve(NumSmokePuffs);

	// Staggered prime-ratio speed multipliers so puffs flow organically and never repeat in synchronized chunks
	static const float PrimeRates[8] = { 0.73f, 0.89f, 1.03f, 1.17f, 0.81f, 1.29f, 0.95f, 1.11f };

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
		PuffComp->SetVisibility(false);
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
		SmokePuffPhases.Add(FMath::FRandRange(0.0f, 1.0f));
		SmokePuffPhaseRates.Add(PrimeRates[i % 8] * FMath::FRandRange(0.94f, 1.06f));
		const float Angle = static_cast<float>(i) * 2.399963f + FMath::FRandRange(-0.26f, 0.26f);
		SmokePuffDriftDirs.Add(FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)));
		// Rich layered radial distribution: dense rising core + broad billowing outer fog
		const float RadialFrac = (i < 10)
			? FMath::Lerp(0.06f, 0.34f, static_cast<float>(i) / 9.0f)
			: FMath::Lerp(0.38f, 1.0f, static_cast<float>(i - 10) / static_cast<float>(FMath::Max(1, NumSmokePuffs - 11)));
		SmokePuffRadialFracs.Add(RadialFrac);
		SmokePuffAngles.Add(FMath::FRandRange(0.0f, UE_TWO_PI));
		const float SpinDir = (i % 2 == 0) ? 1.0f : -1.0f;
		SmokePuffSpinRates.Add(SpinDir * FMath::FRandRange(0.20f, 0.62f));
		SmokePuffSizeScales.Add(FMath::FRandRange(0.88f, 1.38f));
	}
}

float APSFlareActor::GetCurrentSmokeRadiusCm() const
{
	if (!bHasLanded)
	{
		return 0.0f;
	}
	// Initial radius 200 cm (2.0 m), expanding +50 cm (+0.5 m) every 10 seconds -> up to 500 cm
	return 200.0f + (SmokeElapsedTime / 10.0f) * 50.0f;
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

	const bool bFirstGroundContact = !bHasLanded;
	bHasLanded = true;

	// Start emitting billowing flare smoke IMMEDIATELY on first ground/surface contact (never wait for full settle)
	if (bFirstGroundContact && bIsLit)
	{
		SmokeElapsedTime = 0.0f;
		for (UStaticMeshComponent* Puff : SmokePuffMeshes)
		{
			if (Puff)
			{
				Puff->SetVisibility(true);
			}
		}
	}

	const float Now = World->GetTimeSeconds();
	const bool bIsFloorHit = Hit.ImpactNormal.Z > 0.55f;

	// Realistic first 1-2 floor bounces with slight randomized lateral/yaw deflection (+-10 to 22 deg)
	if (bIsFloorHit && CollisionSphere && !bBounceEnergySettled && (Now - LastBounceTime) >= 0.08f)
	{
		LastBounceTime = Now;
		GroundBounceCount++;

		if (GroundBounceCount <= 2)
		{
			const FVector Vel = CollisionSphere->GetPhysicsLinearVelocity();
			const FVector HorizVel(Vel.X, Vel.Y, 0.0f);
			const float HorizSpeed = HorizVel.Size();
			if (HorizSpeed > 35.0f)
			{
				const float DeflectSign = FMath::RandBool() ? 1.0f : -1.0f;
				const float DeflectDeg = DeflectSign * FMath::FRandRange(10.0f, 22.0f);
				const float HorizRetain = (GroundBounceCount == 1) ? 0.72f : 0.78f;
				const FVector DeflectedHoriz = HorizVel.RotateAngleAxis(DeflectDeg, FVector::UpVector) * HorizRetain;

				const float MinBounceZ = (GroundBounceCount == 1)
					? FMath::Clamp(HorizSpeed * 0.20f, 75.0f, 165.0f)
					: FMath::Clamp(HorizSpeed * 0.10f, 35.0f, 85.0f);
				const float NewZ = FMath::Max(FMath::Abs(Vel.Z) * 0.35f, MinBounceZ);
				CollisionSphere->SetPhysicsLinearVelocity(FVector(DeflectedHoriz.X, DeflectedHoriz.Y, NewZ));

				const FVector CurAng = CollisionSphere->GetPhysicsAngularVelocityInDegrees();
				CollisionSphere->SetPhysicsAngularVelocityInDegrees(FVector(
					CurAng.X * 0.55f,
					CurAng.Y * 0.55f,
					CurAng.Z * 0.65f + DeflectDeg * 5.5f));
			}
		}
	}

	const float ImpulseMag = NormalImpulse.Size();
	if (ImpulseMag < 10.0f)
	{
		return;
	}

	if ((Now - LastDropHitTime) < 0.28f)
	{
		return;
	}
	LastDropHitTime = Now;

	const FVector ImpactLoc = Hit.ImpactPoint.IsNearlyZero() ? GetActorLocation() : FVector(Hit.ImpactPoint);
	const float Volume = FMath::Clamp(0.82f + (ImpulseMag / 2400.0f) * 0.26f, 0.82f, 1.08f);
	const float Pitch = FMath::FRandRange(0.94f, 1.06f);

	UPSAudioHelper::PlayFlareDropSound(World, ImpactLoc, Volume, Pitch);

	// Only actively LIT thrown flares attract the Indoraptor (unlit / burned-out flares are ignored by AI)
	if (IsLit())
	{
		UAISense_Hearing::ReportNoiseEvent(
			World,
			ImpactLoc,
			0.85f,
			GetInstigator(),
			1800.0f,
			PSNoiseTags::FlareDrop
		);
	}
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
		TipMaterial->SetScalarParameterValue(TEXT("TipGlowIntensity"), bLit ? 6.0f : 0.0f);
	}
	for (UStaticMeshComponent* Spark : SparkMeshes)
	{
		if (Spark)
		{
			Spark->SetVisibility(bLit);
		}
	}
	const bool bShowSmoke = bLit && bHasLanded;
	for (UStaticMeshComponent* Puff : SmokePuffMeshes)
	{
		if (Puff)
		{
			Puff->SetVisibility(bShowSmoke);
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

void APSFlareActor::StopRollAudio()
{
	if (RollLoopAudioComp)
	{
		RollLoopAudioComp->Stop();
		RollLoopAudioComp->DestroyComponent();
		RollLoopAudioComp = nullptr;
	}
}

void APSFlareActor::UpdatePhysicsSettlingAndRollAudio(float DeltaTime)
{
	if (!CollisionSphere)
	{
		return;
	}

	TimeSinceLaunch += DeltaTime;

	if (bHasSettled)
	{
		StopRollAudio();
		return;
	}

	const FVector Vel = CollisionSphere->GetPhysicsLinearVelocity();
	const float Speed2D = Vel.Size2D();
	const float TotalSpeed = Vel.Size();

	// Allow full 3D end-over-end tumble in air and across the first 1-2 bounces;
	// once bounce energy settles, smoothly orient flat on the floor (Pitch ~ 0, Roll ~ 0) and roll to a stop.
	if (bHasLanded)
	{
		if (!bBounceEnergySettled)
		{
			const bool bVerticalSettled = (GroundBounceCount >= 1 && FMath::Abs(Vel.Z) < 45.0f);
			const bool bLowEnergy = (TotalSpeed < 65.0f && TimeSinceLaunch > 0.35f);
			if (bVerticalSettled || GroundBounceCount >= 3 || bLowEnergy)
			{
				bBounceEnergySettled = true;
				CollisionSphere->SetLinearDamping(0.65f);
				CollisionSphere->SetAngularDamping(2.8f);
			}
		}

		if (bBounceEnergySettled)
		{
			const FRotator CurrentRot = GetActorRotation();
			const FRotator FlatTarget(0.0f, CurrentRot.Yaw, 0.0f);
			const FRotator SmoothedRot = FMath::RInterpTo(CurrentRot, FlatTarget, DeltaTime, 12.0f);
			CollisionSphere->SetWorldRotation(SmoothedRot, false, nullptr, ETeleportType::None);

			// Damp residual pitch/roll angular velocity while preserving natural horizontal roll/spin
			const FVector AngVel = CollisionSphere->GetPhysicsAngularVelocityInDegrees();
			CollisionSphere->SetPhysicsAngularVelocityInDegrees(FVector(AngVel.X * 0.65f, AngVel.Y * 0.65f, AngVel.Z * 0.90f));

			// Play rolling loop while sliding/rolling across the floor
			if (Speed2D > 18.0f && FMath::Abs(Vel.Z) < 45.0f)
			{
				if (!RollLoopAudioComp)
				{
					RollLoopAudioComp = UPSAudioHelper::SpawnAttachedLoop(
						CollisionSphere,
						PSAudioPaths::Player_Flare_Roll,
						true,
						0.80f);
				}
				if (RollLoopAudioComp)
				{
					const float RollVol = FMath::Clamp(Speed2D / 220.0f, 0.18f, 0.95f);
					RollLoopAudioComp->SetVolumeMultiplier(RollVol);
					RollLoopAudioComp->SetPitchMultiplier(FMath::Clamp(0.88f + (Speed2D / 520.0f) * 0.25f, 0.88f, 1.15f));
				}
			}
			else
			{
				StopRollAudio();
			}

			// Detect rest/settling (works identically for BOTH lit and unlit flares)
			if (TotalSpeed < 18.0f)
			{
				SettleStillTime += DeltaTime;
			}
			else
			{
				SettleStillTime = 0.0f;
			}

			if (SettleStillTime >= 0.25f || TimeSinceLaunch >= 5.5f)
			{
				bHasSettled = true;
				StopRollAudio();

				// Lock flat horizontally on the floor with zero residual velocity
				CollisionSphere->SetPhysicsLinearVelocity(FVector::ZeroVector);
				CollisionSphere->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
				CollisionSphere->SetWorldRotation(FRotator(0.0f, CurrentRot.Yaw, 0.0f), false, nullptr, ETeleportType::TeleportPhysics);
				CollisionSphere->PutRigidBodyToSleep();

				if (bIsLit)
				{
					for (UStaticMeshComponent* Puff : SmokePuffMeshes)
					{
						if (Puff)
						{
							Puff->SetVisibility(true);
						}
					}
				}
			}
		}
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
	bHasLanded = false;
	bBounceEnergySettled = false;
	bHasSettled = false;
	GroundBounceCount = 0;
	LastBounceTime = -10.0f;
	TimeSinceLaunch = 0.0f;
	SettleStillTime = 0.0f;
	SmokeElapsedTime = 0.0f;
	StopRollAudio();

	if (CollisionSphere)
	{
		// Natural tilted release angle + low air damping so full 3D end-over-end tumble reads clearly in flight
		const FRotator TiltedRelease(
			FMath::FRandRange(-28.0f, -14.0f),
			GetActorRotation().Yaw + FMath::FRandRange(-12.0f, 12.0f),
			FMath::FRandRange(-24.0f, 24.0f));
		CollisionSphere->SetWorldRotation(TiltedRelease, false, nullptr, ETeleportType::TeleportPhysics);
		CollisionSphere->SetLinearDamping(0.18f);
		CollisionSphere->SetAngularDamping(0.20f);
		CollisionSphere->AddImpulse(Impulse, NAME_None, true);

		const FVector ThrowDir2D = Impulse.GetSafeNormal2D().IsNearlyZero() ? GetActorForwardVector() : Impulse.GetSafeNormal2D();
		const FVector ThrowRight = FVector::CrossProduct(FVector::UpVector, ThrowDir2D).GetSafeNormal();
		const float PitchTumbleDeg = FMath::FRandRange(360.0f, 540.0f);
		const float YawTumbleDeg = (FMath::RandBool() ? 1.0f : -1.0f) * FMath::FRandRange(120.0f, 240.0f);
		const float RollTumbleDeg = (FMath::RandBool() ? 1.0f : -1.0f) * FMath::FRandRange(150.0f, 270.0f);
		const FVector TumbleAngVel = ThrowRight * PitchTumbleDeg + FVector::UpVector * YawTumbleDeg + ThrowDir2D * RollTumbleDeg;
		CollisionSphere->SetPhysicsAngularVelocityInDegrees(TumbleAngVel, false);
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
	// Outward tip axis of SM_PS_Flare in world space (strictly along flare stick's local -Y axis)
	const FVector TipAxis = FlareTipAnchor
		? -FlareTipAnchor->GetComponentTransform().GetUnitAxis(EAxis::Y)
		: FVector::UpVector;
	FVector TipRight, TipUp;
	TipAxis.FindBestAxisVectors(TipRight, TipUp);

	// Resolve active player camera location for crisp billboard quad orientation (sparks & smoke)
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

	// Short, thick, low, sparky chemical road-flare nozzle flame strictly in FlareTipAnchor LOCAL space along -Y axis
	if (FlamePlumePrimary)
	{
		const float WScale = FMath::Clamp(0.068f + 0.014f * Sputter, 0.056f, 0.088f) * Fade;
		const float HScale = FMath::Clamp(0.044f + 0.011f * Sputter, 0.036f, 0.060f) * Fade;
		const float AxialTwistDeg = FMath::Sin(FlickerPhase * 0.72f) * 8.0f;
		FlamePlumePrimary->SetRelativeLocation(FVector(0.0f, -28.0f * HScale, 0.0f));
		FlamePlumePrimary->SetRelativeScale3D(FVector(WScale, HScale, WScale));
		FlamePlumePrimary->SetRelativeRotation(FRotator(AxialTwistDeg, 0.0f, 0.0f));
	}

	if (FlamePlumeSecondary)
	{
		const float WScale = FMath::Clamp(0.060f + 0.012f * Sputter, 0.048f, 0.078f) * Fade;
		const float HScale = FMath::Clamp(0.038f + 0.009f * Sputter, 0.030f, 0.052f) * Fade;
		const float AxialTwistDeg = 90.0f + FMath::Cos(FlickerPhase * 0.95f) * 10.0f;
		FlamePlumeSecondary->SetRelativeLocation(FVector(0.0f, -26.0f * HScale, 0.0f));
		FlamePlumeSecondary->SetRelativeScale3D(FVector(WScale, HScale, WScale));
		FlamePlumeSecondary->SetRelativeRotation(FRotator(AxialTwistDeg, 0.0f, 0.0f));
	}

	if (TipMaterial)
	{
		TipMaterial->SetScalarParameterValue(TEXT("TipGlowIntensity"), 6.5f * Sputter * Fade);
	}

	// Update 8 crisp chemical-flare pinprick sparks shooting briefly straight out along flare stick axis
	constexpr float SparkGravity = 180.0f;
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
			SparkLifetimes[i] = FMath::FRandRange(0.14f, 0.30f);
			const float Az = FMath::FRandRange(0.0f, UE_TWO_PI);
			const FVector RadialDir = TipRight * FMath::Cos(Az) + TipUp * FMath::Sin(Az);
			SparkPositions[i] = TipWorldLoc + TipAxis * FMath::FRandRange(0.5f, 2.0f) + RadialDir * FMath::FRandRange(0.0f, 0.8f);
			const float ForwardSpeed = FMath::FRandRange(65.0f, 135.0f);
			const float ConeSpread = FMath::FRandRange(6.0f, 22.0f);
			SparkVelocities[i] = TipAxis * ForwardSpeed + RadialDir * ConeSpread;
		}
		else
		{
			SparkVelocities[i].Z -= SparkGravity * DeltaTime;
			SparkPositions[i] += SparkVelocities[i] * DeltaTime;
		}

		const float LifeFrac = FMath::Clamp(SparkAges[i] / FMath::Max(0.05f, SparkLifetimes[i]), 0.0f, 1.0f);
		const float SparkAlpha = (1.0f - LifeFrac) * (1.0f - LifeFrac) * Fade;
		const float SSize = SparkSizes[i] * FMath::Lerp(1.05f, 0.45f, LifeFrac);

		Spark->SetWorldLocation(SparkPositions[i]);
		Spark->SetWorldRotation(MakeBillboardQuat(SparkPositions[i], LifeFrac * 1.8f + static_cast<float>(i)));
		Spark->SetWorldScale3D(FVector(SSize, SSize * 1.25f, SSize));

		if (UMaterialInstanceDynamic* SMat = SparkMaterials[i])
		{
			SMat->SetScalarParameterValue(TEXT("Intensity"), 7.5f * SparkAlpha);
		}
	}

	// Emit billowing smoke immediately upon first ground/surface contact (OnFlareHit)
	if (!bHasLanded)
	{
		return;
	}

	SmokeElapsedTime += DeltaTime;
	// Height starts tall (300 cm / 3.0 m) and lowers by 40 cm every 10s (300 -> 260 -> 220 -> 180 -> 140 -> 100 cm)
	const float MaxRiseZ = FMath::Clamp(300.0f - (SmokeElapsedTime / 10.0f) * 40.0f, 100.0f, 300.0f);
	// Radius starts at 200 cm (2.0 m) and expands +50 cm (+0.5 m) every 10s
	const float SmokeRadiusCm = GetCurrentSmokeRadiusCm();
	const float ThinAlpha = FMath::Clamp(SmokeElapsedTime / 60.0f, 0.0f, 1.0f);
	// Slightly thicker billowing fog (0.58 -> 0.14)
	const float BaseOpacity = FMath::Lerp(0.58f, 0.14f, FMath::Pow(ThinAlpha, 0.90f));
	const float BasePhaseRate = FMath::Lerp(0.36f, 0.22f, ThinAlpha);

	for (int32 i = 0; i < SmokePuffMeshes.Num(); ++i)
	{
		UStaticMeshComponent* Puff = SmokePuffMeshes[i];
		if (!Puff)
		{
			continue;
		}

		const float PuffRateMult = SmokePuffPhaseRates.IsValidIndex(i) ? SmokePuffPhaseRates[i] : 1.0f;
		SmokePuffPhases[i] = FMath::Fmod(SmokePuffPhases[i] + DeltaTime * BasePhaseRate * PuffRateMult, 1.0f);
		const float T = SmokePuffPhases[i];

		const FVector2D Drift = SmokePuffDriftDirs[i];
		const float RadialFrac = SmokePuffRadialFracs.IsValidIndex(i) ? SmokePuffRadialFracs[i] : 0.65f;
		const float SpreadDist = SmokeRadiusCm * RadialFrac * FMath::Pow(T, 0.62f);
		const float RiseZ = T * MaxRiseZ * FMath::Lerp(0.66f, 1.0f, 1.0f - RadialFrac * 0.30f);
		const float Swirl = FMath::Sin(T * 4.2f + static_cast<float>(i) * 1.7f) * (14.0f + 22.0f * ThinAlpha) * T;
		const float JetPush = 6.0f + 14.0f * FMath::Min(T * 2.5f, 1.0f);

		const FVector PuffLoc = TipWorldLoc
			+ TipAxis * JetPush
			+ FVector(
				Drift.X * SpreadDist + Swirl,
				Drift.Y * SpreadDist - Swirl * 0.6f,
				6.0f + RiseZ);
		Puff->SetWorldLocation(PuffLoc);

		if (SmokePuffAngles.IsValidIndex(i) && SmokePuffSpinRates.IsValidIndex(i))
		{
			SmokePuffAngles[i] = FMath::Fmod(SmokePuffAngles[i] + SmokePuffSpinRates[i] * DeltaTime, UE_TWO_PI);
			Puff->SetWorldRotation(MakeBillboardQuat(PuffLoc, SmokePuffAngles[i]));
		}

		const float SizeJitter = SmokePuffSizeScales.IsValidIndex(i) ? SmokePuffSizeScales[i] : 1.0f;
		const float MinScale = FMath::Lerp(0.82f, 1.35f, ThinAlpha);
		const float MaxScale = FMath::Lerp(2.45f, 3.85f, ThinAlpha);
		const float ScaleVal = FMath::Lerp(MinScale, MaxScale, FMath::Pow(T, 0.66f)) * SizeJitter;
		Puff->SetWorldScale3D(FVector(ScaleVal));

		if (UMaterialInstanceDynamic* PuffMat = SmokePuffMaterials[i])
		{
			const float EnvAlpha = (T < 0.18f) ? (T / 0.18f) : FMath::Pow(1.0f - (T - 0.18f) / 0.82f, 1.18f);
			PuffMat->SetScalarParameterValue(TEXT("SmokeOpacity"), BaseOpacity * EnvAlpha * Fade);

			// Rich red-orange / crimson-smoke right out of flame tip -> smoky reddish-grey haze as it expands
			const float ColorT = FMath::Clamp(T * 0.80f + RadialFrac * 0.30f, 0.0f, 1.0f);
			const FLinearColor SmokeTint = FLinearColor::LerpUsingHSV(
				FLinearColor(0.95f, 0.24f, 0.06f, 1.0f),
				FLinearColor(0.24f, 0.12f, 0.11f, 1.0f),
				ColorT);
			PuffMat->SetVectorParameterValue(TEXT("SmokeColor"), SmokeTint);
		}
	}
}

void APSFlareActor::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	// Always run flat-settling physics & roll audio for BOTH lit and unlit thrown flares
	UpdatePhysicsSettlingAndRollAudio(DeltaTime);

	if (!bIsLit)
	{
		return;
	}

	RemainingBurnTime -= DeltaTime;
	if (RemainingBurnTime <= 0.0f)
	{
		// Spent flare remains permanently flat on the floor (unlit, zero VFX/light/audio)
		RemainingBurnTime = 0.0f;
		bIsLit = false;
		SetLitVisualState(false);
		StopBurnAudio();
		StopRollAudio();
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
