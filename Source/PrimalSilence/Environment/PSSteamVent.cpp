#include "Environment/PSSteamVent.h"
#include "Core/PSAudioHelper.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/AudioComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundWave.h"
#include "UObject/ConstructorHelpers.h"

APSSteamVent::APSSteamVent()
{
	PrimaryActorTick.bCanEverTick = true;

	// Milestone 23: Industrial white-grey, +50% thicker pressurized hot-steam cloud (same 8-18s cadence)
	SteamColor = FLinearColor(0.66f, 0.70f, 0.74f, 1.0f);
	PeakOpacity = 0.94f;
	JetLengthCm = 340.0f;
	JetSpreadCm = 185.0f;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	RootComponent = SceneRoot;

	NozzleMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("NozzleMesh"));
	NozzleMesh->SetupAttachment(SceneRoot);
	NozzleMesh->SetRelativeLocation(FVector::ZeroVector);
	// Cylinder's default axis is Z; pitch -90 aligns nozzle cleanly along +X forward axis
	NozzleMesh->SetRelativeRotation(FRotator(-90.0f, 0.0f, 0.0f));
	NozzleMesh->SetRelativeScale3D(FVector(0.16f, 0.16f, 0.22f));
	NozzleMesh->SetCollisionProfileName(TEXT("NoCollision"));
	NozzleMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	NozzleMesh->SetCanEverAffectNavigation(false);
	NozzleMesh->SetCastShadow(false);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylFinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (CylFinder.Succeeded())
	{
		NozzleMesh->SetStaticMesh(CylFinder.Object);
	}
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> DarkSteelFinder(TEXT("/Game/Materials/M_PS_DarkLabWall.M_PS_DarkLabWall"));
	if (DarkSteelFinder.Succeeded())
	{
		NozzleMesh->SetMaterial(0, DarkSteelFinder.Object);
	}
}

void APSSteamVent::BeginPlay()
{
	Super::BeginPlay();

	const FVector Loc = GetActorLocation();
	const int32 Seed = static_cast<int32>(FMath::Abs(Loc.X * 13.0f + Loc.Y * 29.0f + Loc.Z * 7.0f)) + 2201;
	VentRng.Initialize(Seed);

	EnsurePuffsInitialized();
	StopSteamBurst();

	// Staggered initial cooldown so vents fire asynchronously across tunnels
	CooldownTimer = VentRng.FRandRange(2.0f, FMath::Max(MinInterval, MaxInterval));
}

void APSSteamVent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopSteamBurst();
	Super::EndPlay(EndPlayReason);
}

void APSSteamVent::EnsurePuffsInitialized()
{
	static constexpr int32 TargetSteamPuffs = 22;
	if (bPuffsInitialized && SteamPuffMeshes.Num() == TargetSteamPuffs)
	{
		return;
	}

	if (VentRng.GetInitialSeed() == 0)
	{
		const FVector Loc = GetActorLocation();
		VentRng.Initialize(static_cast<int32>(FMath::Abs(Loc.X * 17.0f + Loc.Y * 31.0f)) + 2209);
	}

	UStaticMesh* PlaneMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
	UMaterialInterface* SmokeMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_PS_SteamPuff.M_PS_SteamPuff"));
	if (!SmokeMat)
	{
		SmokeMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Assets/Tools/Flare/M_PS_FlareSmoke.M_PS_FlareSmoke"));
	}

	SteamPuffMeshes.Reset();
	SteamPuffMaterials.Reset();
	PuffPhases.Reset();
	PuffRates.Reset();
	PuffLateralDirs.Reset();
	PuffSizeScales.Reset();
	PuffSpinAngles.Reset();
	PuffSpinRates.Reset();

	SteamPuffMeshes.Reserve(TargetSteamPuffs);
	SteamPuffMaterials.Reserve(TargetSteamPuffs);
	PuffPhases.Reserve(TargetSteamPuffs);
	PuffRates.Reserve(TargetSteamPuffs);
	PuffLateralDirs.Reserve(TargetSteamPuffs);
	PuffSizeScales.Reserve(TargetSteamPuffs);
	PuffSpinAngles.Reserve(TargetSteamPuffs);
	PuffSpinRates.Reserve(TargetSteamPuffs);

	static const float RateTable[7] = { 0.82f, 0.96f, 1.08f, 1.22f, 0.88f, 1.14f, 1.02f };

	for (int32 i = 0; i < TargetSteamPuffs; ++i)
	{
		const FName CompName = *FString::Printf(TEXT("SteamPuff_%02d"), i);
		UStaticMeshComponent* PuffComp = NewObject<UStaticMeshComponent>(this, CompName);
		PuffComp->SetMobility(EComponentMobility::Movable);
		PuffComp->SetupAttachment(SceneRoot);
		PuffComp->SetUsingAbsoluteLocation(true);
		PuffComp->SetUsingAbsoluteRotation(true);
		PuffComp->SetUsingAbsoluteScale(true);
		PuffComp->SetCollisionProfileName(TEXT("NoCollision"));
		PuffComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		PuffComp->SetCanEverAffectNavigation(false);
		PuffComp->SetCastShadow(false);
		PuffComp->SetVisibility(false);

		if (PlaneMesh)
		{
			PuffComp->SetStaticMesh(PlaneMesh);
		}
		AddInstanceComponent(PuffComp);
		PuffComp->RegisterComponent();

		UMaterialInstanceDynamic* MID = nullptr;
		if (SmokeMat)
		{
			PuffComp->SetMaterial(0, SmokeMat);
			MID = PuffComp->CreateAndSetMaterialInstanceDynamic(0);
			if (MID)
			{
				MID->SetVectorParameterValue(TEXT("SmokeColor"), SteamColor);
				MID->SetScalarParameterValue(TEXT("SmokeOpacity"), 0.0f);
			}
		}

		// First 6 puffs form a dense obscuring pressurized core; remaining 16 billow outward
		const bool bIsCorePuff = (i < 6);
		const float Angle = (static_cast<float>(i) / static_cast<float>(TargetSteamPuffs)) * UE_TWO_PI
			+ VentRng.FRandRange(-0.22f, 0.22f);
		const float Radial = bIsCorePuff ? VentRng.FRandRange(0.08f, 0.42f) : VentRng.FRandRange(0.32f, 1.0f);

		SteamPuffMeshes.Add(PuffComp);
		SteamPuffMaterials.Add(MID);
		PuffPhases.Add(static_cast<float>(i) / static_cast<float>(TargetSteamPuffs));
		PuffRates.Add(RateTable[i % 7] * VentRng.FRandRange(0.92f, 1.08f));
		PuffLateralDirs.Add(FVector2D(FMath::Cos(Angle) * Radial, FMath::Sin(Angle) * Radial));
		PuffSizeScales.Add(bIsCorePuff ? VentRng.FRandRange(1.18f, 1.55f) : VentRng.FRandRange(0.95f, 1.42f));
		PuffSpinAngles.Add(VentRng.FRandRange(0.0f, UE_TWO_PI));
		PuffSpinRates.Add((i % 2 == 0 ? 1.0f : -1.0f) * VentRng.FRandRange(0.45f, 1.15f));
	}

	bPuffsInitialized = true;
}

void APSSteamVent::StartSteamBurst(bool bPlayAudio)
{
	EnsurePuffsInitialized();

	bIsBursting = true;
	BurstElapsed = 0.0f;
	CurrentBurstDuration = VentRng.FRandRange(MinBurstDuration, FMath::Max(MinBurstDuration, MaxBurstDuration));

	for (UStaticMeshComponent* Puff : SteamPuffMeshes)
	{
		if (Puff)
		{
			Puff->SetVisibility(true);
		}
	}

	if (bPlayAudio)
	{
		if (UWorld* World = GetWorld())
		{
			USoundWave* HissWave = LoadObject<USoundWave>(nullptr, PSAudioPaths::SFX_Flare_BurnLoop);
			if (!HissWave)
			{
				HissWave = LoadObject<USoundWave>(nullptr, PSAudioPaths::SFX_Flare_Strike);
			}
			if (HissWave)
			{
				USoundAttenuation* Atten = LoadObject<USoundAttenuation>(nullptr, PSAudioPaths::SA_Spatial3D);
				if (SteamAudioComp && SteamAudioComp->IsPlaying())
				{
					SteamAudioComp->Stop();
				}
				SteamAudioComp = UGameplayStatics::SpawnSoundAtLocation(
					World,
					HissWave,
					GetActorLocation(),
					GetActorRotation(),
					0.42f,
					1.48f,
					0.0f,
					Atten);
			}
		}
	}
}

void APSSteamVent::StopSteamBurst()
{
	bIsBursting = false;
	BurstElapsed = 0.0f;

	for (int32 i = 0; i < SteamPuffMeshes.Num(); ++i)
	{
		if (SteamPuffMeshes[i])
		{
			SteamPuffMeshes[i]->SetVisibility(false);
		}
		if (SteamPuffMaterials.IsValidIndex(i) && SteamPuffMaterials[i])
		{
			SteamPuffMaterials[i]->SetScalarParameterValue(TEXT("SmokeOpacity"), 0.0f);
		}
	}

	if (SteamAudioComp)
	{
		SteamAudioComp->FadeOut(0.25f, 0.0f);
		SteamAudioComp = nullptr;
	}
}

void APSSteamVent::ForceSteamBurstPreview()
{
	StartSteamBurst(false);
	CurrentBurstDuration = 3.5f;
	BurstElapsed = 1.25f;
	UpdateSteamPuffs(0.016f, true);
}

void APSSteamVent::UpdateSteamPuffs(float DeltaTime, bool bPreviewMode)
{
	if (!bPuffsInitialized)
	{
		return;
	}

	// Smooth burst envelope: crisp 0.25s pressurized onset, dense plateau, rapid 0.65s dissipation
	const float FadeIn = FMath::Clamp(BurstElapsed / 0.25f, 0.0f, 1.0f);
	const float TimeLeft = FMath::Max(0.0f, CurrentBurstDuration - BurstElapsed);
	const float FadeOut = FMath::Clamp(TimeLeft / 0.65f, 0.0f, 1.0f);
	const float BurstEnv = bPreviewMode ? 1.0f : (FadeIn * FadeOut);

	const FVector Origin = GetActorLocation();
	const FVector JetDir = GetActorForwardVector().GetSafeNormal();
	FVector JetRight, JetUp;
	JetDir.FindBestAxisVectors(JetRight, JetUp);

	// Resolve player camera if active in PIE; otherwise use multi-angle volumetric card orientations
	// so steam clouds read thickly from ANY camera angle (including headless SceneCapture2D!).
	bool bHasActiveCam = false;
	FVector CamLoc = Origin + FVector(0.0f, -200.0f, 60.0f);
	if (!bPreviewMode)
	{
		if (UWorld* World = GetWorld())
		{
			if (APlayerController* PC = World->GetFirstPlayerController())
			{
				if (PC->PlayerCameraManager)
				{
					CamLoc = PC->PlayerCameraManager->GetCameraLocation();
					bHasActiveCam = true;
				}
			}
		}
	}

	for (int32 i = 0; i < SteamPuffMeshes.Num(); ++i)
	{
		UStaticMeshComponent* Puff = SteamPuffMeshes[i];
		if (!Puff)
		{
			continue;
		}

		const float Rate = PuffRates.IsValidIndex(i) ? PuffRates[i] : 1.0f;
		if (!bPreviewMode)
		{
			PuffPhases[i] = FMath::Fmod(PuffPhases[i] + DeltaTime * 0.72f * Rate, 1.0f);
		}
		const float T = PuffPhases[i];

		const FVector2D Lat = PuffLateralDirs.IsValidIndex(i) ? PuffLateralDirs[i] : FVector2D::ZeroVector;
		const float ForwardDist = 18.0f + JetLengthCm * FMath::Pow(T, 0.76f);
		const float SpreadDist = JetSpreadCm * FMath::Pow(T, 0.68f);
		const float Swirl = FMath::Sin(T * 5.2f + static_cast<float>(i) * 1.37f) * 22.0f * T;

		const FVector PuffLoc = Origin
			+ JetDir * ForwardDist
			+ JetRight * (Lat.X * SpreadDist + Swirl)
			+ JetUp * (Lat.Y * SpreadDist - Swirl * 0.5f + 18.0f * T);

		Puff->SetWorldLocation(PuffLoc);

		if (PuffSpinAngles.IsValidIndex(i) && PuffSpinRates.IsValidIndex(i))
		{
			if (!bPreviewMode)
			{
				PuffSpinAngles[i] = FMath::Fmod(PuffSpinAngles[i] + PuffSpinRates[i] * DeltaTime, UE_TWO_PI);
			}
		}
		const float Spin = PuffSpinAngles.IsValidIndex(i) ? PuffSpinAngles[i] : 0.0f;

		if (bHasActiveCam)
		{
			const FVector ToCam = (CamLoc - PuffLoc).GetSafeNormal();
			const FQuat FaceQuat = FRotationMatrix::MakeFromZ(ToCam.IsNearlyZero() ? FVector::ForwardVector : ToCam).ToQuat();
			Puff->SetWorldRotation(FaceQuat * FQuat(FVector::UpVector, Spin));
		}
		else
		{
			// Paired opposite-facing volumetric crossed cards (-Y, +Y, -X, +X, and diagonals)
			// so single-sided smoke planes render thickly from ANY camera angle (including SceneCapture2D!).
			static const FVector CardNormals[8] = {
				FVector(0.0f, -1.0f, 0.12f),
				FVector(0.0f,  1.0f, 0.12f),
				FVector(-1.0f, 0.0f, 0.12f),
				FVector( 1.0f, 0.0f, 0.12f),
				FVector( 0.707f, -0.707f, 0.15f),
				FVector(-0.707f, -0.707f, 0.15f),
				FVector( 0.707f,  0.707f, 0.15f),
				FVector(-0.707f,  0.707f, 0.15f),
			};
			const FVector CardN = CardNormals[i % 8].GetSafeNormal();
			const FQuat CardQuat = FRotationMatrix::MakeFromZ(CardN).ToQuat();
			Puff->SetWorldRotation(CardQuat * FQuat(FVector::UpVector, Spin));
		}

		const float SizeJitter = PuffSizeScales.IsValidIndex(i) ? PuffSizeScales[i] : 1.0f;
		const float ScaleVal = FMath::Lerp(1.25f, 4.35f, FMath::Pow(T, 0.56f)) * SizeJitter;
		Puff->SetWorldScale3D(FVector(ScaleVal));
		Puff->MarkRenderStateDirty();

		if (SteamPuffMaterials.IsValidIndex(i) && SteamPuffMaterials[i])
		{
			const float LifeAlpha = (T < 0.14f) ? (T / 0.14f) : FMath::Pow(1.0f - (T - 0.14f) / 0.86f, 0.92f);
			SteamPuffMaterials[i]->SetScalarParameterValue(TEXT("SmokeOpacity"), FMath::Clamp(PeakOpacity * LifeAlpha * BurstEnv, 0.0f, 1.0f));
			SteamPuffMaterials[i]->SetVectorParameterValue(TEXT("SmokeColor"), SteamColor);
		}
	}
}

void APSSteamVent::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (!bIsBursting)
	{
		CooldownTimer -= DeltaTime;
		if (CooldownTimer <= 0.0f)
		{
			StartSteamBurst(true);
		}
		return;
	}

	BurstElapsed += DeltaTime;
	if (BurstElapsed >= CurrentBurstDuration)
	{
		StopSteamBurst();
		CooldownTimer = VentRng.FRandRange(MinInterval, FMath::Max(MinInterval, MaxInterval));
		return;
	}

	UpdateSteamPuffs(DeltaTime, false);
}
