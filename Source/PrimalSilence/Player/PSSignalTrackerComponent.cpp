#include "Player/PSSignalTrackerComponent.h"
#include "Core/PSAudioHelper.h"
#include "Interactables/PSBreakerTerminal.h"
#include "Interactables/PSExtractionBulkhead.h"

#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"

UPSSignalTrackerComponent::UPSSignalTrackerComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

void UPSSignalTrackerComponent::OnRegister()
{
	Super::OnRegister();
	SetRelativeLocation(LoweredRelativeLocation);
}

void UPSSignalTrackerComponent::BeginPlay()
{
	Super::BeginPlay();

	SetupVisualComponents();
	SetRelativeLocation(LoweredRelativeLocation);
	SetVisibility(false, true);
}

void UPSSignalTrackerComponent::SetupVisualComponents()
{
	if (bVisualsInitialized || !GetOwner())
	{
		return;
	}

	bVisualsInitialized = true;
	AActor* OwnerActor = GetOwner();

	UStaticMesh* CubeMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UStaticMesh* SphereMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));

	// Handheld casing
	BodyMesh = NewObject<UStaticMeshComponent>(OwnerActor, TEXT("TrackerBodyMesh"));
	BodyMesh->SetupAttachment(this);
	BodyMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	BodyMesh->SetCastShadow(false);
	if (CubeMesh)
	{
		BodyMesh->SetStaticMesh(CubeMesh);
	}
	BodyMesh->SetRelativeLocation(FVector::ZeroVector);
	BodyMesh->SetRelativeRotation(FRotator(25.0f, -12.0f, 0.0f));
	BodyMesh->SetRelativeScale3D(FVector(0.11f, 0.075f, 0.025f));
	BodyMesh->RegisterComponent();

	if (UMaterialInstanceDynamic* BodyMat = BodyMesh->CreateAndSetMaterialInstanceDynamic(0))
	{
		BodyMat->SetVectorParameterValue(TEXT("BaseColor"), FLinearColor(0.08f, 0.09f, 0.11f, 1.0f));
		BodyMat->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.08f, 0.09f, 0.11f, 1.0f));
	}

	// Rotating needle pivot sitting on top of the handheld casing
	NeedlePivot = NewObject<USceneComponent>(OwnerActor, TEXT("TrackerNeedlePivot"));
	NeedlePivot->SetupAttachment(BodyMesh);
	NeedlePivot->SetRelativeLocation(FVector(0.0f, 0.0f, 55.0f));
	NeedlePivot->RegisterComponent();

	// Diegetic compass needle pointing along local +X
	NeedleMesh = NewObject<UStaticMeshComponent>(OwnerActor, TEXT("TrackerNeedleMesh"));
	NeedleMesh->SetupAttachment(NeedlePivot);
	NeedleMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	NeedleMesh->SetCastShadow(false);
	if (CubeMesh)
	{
		NeedleMesh->SetStaticMesh(CubeMesh);
	}
	NeedleMesh->SetRelativeLocation(FVector(16.0f, 0.0f, 6.0f));
	NeedleMesh->SetRelativeScale3D(FVector(0.38f, 0.07f, 0.14f));
	NeedleMesh->RegisterComponent();

	if (UMaterialInstanceDynamic* NeedleMat = NeedleMesh->CreateAndSetMaterialInstanceDynamic(0))
	{
		NeedleMat->SetVectorParameterValue(TEXT("BaseColor"), FLinearColor(0.1f, 0.95f, 0.85f, 1.0f));
		NeedleMat->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.1f, 0.95f, 0.85f, 1.0f));
	}

	// Status LED indicator
	StatusLEDMesh = NewObject<UStaticMeshComponent>(OwnerActor, TEXT("TrackerStatusLED"));
	StatusLEDMesh->SetupAttachment(BodyMesh);
	StatusLEDMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	StatusLEDMesh->SetCastShadow(false);
	if (SphereMesh)
	{
		StatusLEDMesh->SetStaticMesh(SphereMesh);
	}
	StatusLEDMesh->SetRelativeLocation(FVector(-32.0f, 25.0f, 55.0f));
	StatusLEDMesh->SetRelativeScale3D(FVector(0.16f, 0.22f, 0.6f));
	StatusLEDMesh->RegisterComponent();

	LEDMaterial = StatusLEDMesh->CreateAndSetMaterialInstanceDynamic(0);

	// Very subtle local screen glow (ignored by VisibilityComponent because owner == player)
	ScreenGlowLight = NewObject<UPointLightComponent>(OwnerActor, TEXT("TrackerScreenGlow"));
	ScreenGlowLight->SetupAttachment(BodyMesh);
	ScreenGlowLight->SetRelativeLocation(FVector(0.0f, 0.0f, 95.0f));
	ScreenGlowLight->SetLightColor(FLinearColor(0.15f, 0.85f, 0.75f));
	ScreenGlowLight->SetIntensity(18.0f);
	ScreenGlowLight->SetAttenuationRadius(45.0f);
	ScreenGlowLight->SetCastShadows(false);
	ScreenGlowLight->RegisterComponent();
}

void UPSSignalTrackerComponent::ToggleTracker()
{
	SetTrackerRaised(!bIsRaised);
}

void UPSSignalTrackerComponent::SetTrackerRaised(bool bRaised)
{
	const bool bWasRaised = bIsRaised;
	bIsRaised = bRaised;
	if (bIsRaised)
	{
		SetVisibility(true, true);
		RefreshTarget();
		if (!bWasRaised)
		{
			UPSAudioHelper::PlaySound2D(this, PSAudioPaths::SFX_Tracker_Beep, 0.5f, 1.15f);
		}
	}
}

void UPSSignalTrackerComponent::RefreshTarget()
{
	UWorld* World = GetWorld();
	const AActor* OwnerActor = GetOwner();
	if (!World || !OwnerActor)
	{
		return;
	}

	const FVector OwnerLoc = OwnerActor->GetActorLocation();
	AActor* BestBreaker = nullptr;
	float BestBreakerDistSq = MAX_flt;

	for (TActorIterator<APSBreakerTerminal> It(World); It; ++It)
	{
		APSBreakerTerminal* Breaker = *It;
		if (!Breaker || !Breaker->IsActiveThisRun() || Breaker->IsPowered())
		{
			continue;
		}

		const float DistSq = FVector::DistSquared(OwnerLoc, Breaker->GetActorLocation());
		if (DistSq < BestBreakerDistSq)
		{
			BestBreakerDistSq = DistSq;
			BestBreaker = Breaker;
		}
	}

	if (BestBreaker)
	{
		CurrentTargetActor = BestBreaker;
		CachedTargetDistance = FMath::Sqrt(BestBreakerDistSq);
		bTrackingExtraction = false;
		return;
	}

	// All active breakers powered -> point toward Extraction Bulkhead
	AActor* BestExtraction = nullptr;
	float BestExtractionDistSq = MAX_flt;
	for (TActorIterator<APSExtractionBulkhead> It(World); It; ++It)
	{
		APSExtractionBulkhead* Bulkhead = *It;
		if (!Bulkhead)
		{
			continue;
		}

		const float DistSq = FVector::DistSquared(OwnerLoc, Bulkhead->GetActorLocation());
		if (DistSq < BestExtractionDistSq)
		{
			BestExtractionDistSq = DistSq;
			BestExtraction = Bulkhead;
		}
	}

	CurrentTargetActor = BestExtraction;
	CachedTargetDistance = BestExtraction ? FMath::Sqrt(BestExtractionDistSq) : 0.0f;
	bTrackingExtraction = (BestExtraction != nullptr);
}

void UPSSignalTrackerComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	const float TargetAlpha = bIsRaised ? 1.0f : 0.0f;
	RaiseAlpha = FMath::FInterpTo(RaiseAlpha, TargetAlpha, DeltaTime, RaiseSpeed);

	const FVector NewRelLoc = FMath::Lerp(LoweredRelativeLocation, RaisedRelativeLocation, RaiseAlpha);
	SetRelativeLocation(NewRelLoc);

	if (!bIsRaised && RaiseAlpha < 0.02f)
	{
		SetVisibility(false, true);
		return;
	}

	SetVisibility(true, true);

	TargetRefreshTimer -= DeltaTime;
	if (TargetRefreshTimer <= 0.0f)
	{
		TargetRefreshTimer = TargetRefreshInterval;
		RefreshTarget();
	}

	if (CurrentTargetActor.IsValid() && GetOwner())
	{
		const FVector OwnerLoc = GetOwner()->GetActorLocation();
		const FVector TargetLoc = CurrentTargetActor->GetActorLocation();
		CachedTargetDistance = FVector::Dist(OwnerLoc, TargetLoc);

		// Compute horizontal direction relative to camera/component forward
		FVector Forward2D = GetComponentTransform().GetUnitAxis(EAxis::X);
		Forward2D.Z = 0.0f;
		Forward2D.Normalize();

		FVector ToTarget2D = TargetLoc - OwnerLoc;
		ToTarget2D.Z = 0.0f;
		ToTarget2D.Normalize();

		const float Dot = FMath::Clamp(FVector::DotProduct(Forward2D, ToTarget2D), -1.0f, 1.0f);
		const float CrossZ = FVector::CrossProduct(Forward2D, ToTarget2D).Z;
		const float TargetRelYaw = FMath::RadiansToDegrees(FMath::Atan2(CrossZ, Dot));

		if (NeedlePivot)
		{
			const FRotator CurrentRot = NeedlePivot->GetRelativeRotation();
			const FRotator DesiredRot(0.0f, TargetRelYaw, 0.0f);
			NeedlePivot->SetRelativeRotation(FMath::RInterpTo(CurrentRot, DesiredRot, DeltaTime, 10.0f));
		}

		// Pulse LED faster as distance decreases, with synchronized subtle proximity pulse beep
		const float PulseSpeed = FMath::GetMappedRangeValueClamped(FVector2D(300.0f, 3500.0f), FVector2D(14.0f, 2.5f), CachedTargetDistance);
		PulsePhase += DeltaTime * PulseSpeed;
		if (PulsePhase >= UE_TWO_PI)
		{
			PulsePhase = FMath::Fmod(PulsePhase, UE_TWO_PI);
			if (bIsRaised && RaiseAlpha > 0.5f)
			{
				const float BeepPitch = bTrackingExtraction
					? 1.18f
					: FMath::GetMappedRangeValueClamped(FVector2D(300.0f, 3500.0f), FVector2D(1.12f, 0.88f), CachedTargetDistance);
				UPSAudioHelper::PlaySound2D(this, PSAudioPaths::SFX_Tracker_Beep, 0.22f, BeepPitch);
			}
		}
		const float PulseBrightness = 0.35f + 0.65f * (0.5f + 0.5f * FMath::Sin(PulsePhase));

		const FLinearColor BaseLEDColor = bTrackingExtraction
			? FLinearColor(0.1f, 1.0f, 0.35f, 1.0f)
			: FLinearColor(1.0f, 0.55f, 0.1f, 1.0f);

		if (LEDMaterial)
		{
			const FLinearColor ScaledColor = BaseLEDColor * PulseBrightness;
			LEDMaterial->SetVectorParameterValue(TEXT("BaseColor"), ScaledColor);
			LEDMaterial->SetVectorParameterValue(TEXT("Color"), ScaledColor);
		}

		if (ScreenGlowLight)
		{
			ScreenGlowLight->SetLightColor(BaseLEDColor);
			ScreenGlowLight->SetIntensity(14.0f + 10.0f * PulseBrightness);
		}
	}
}
