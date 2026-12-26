#include "Player/PSSignalTrackerComponent.h"
#include "AI/PSRaptorCharacter.h"
#include "Core/PSAudioHelper.h"
#include "Interactables/PSBreakerTerminal.h"
#include "Interactables/PSExtractionBulkhead.h"

#include "CanvasItem.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Canvas.h"
#include "Engine/CanvasRenderTarget2D.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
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

	UStaticMesh* TabletMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Assets/Tools/SciFiTablet/SM_PS_SciFiTablet.SM_PS_SciFiTablet"));
	UStaticMesh* FallbackCube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));

	// SM_PS_SciFiTablet measured bounds: Size=(3.70, 0.40, 2.00), screen face on local -Y
	// Scale 6.4 -> ~23.7 cm wide x 12.8 cm tall x 2.56 cm thick; Yaw=-90 faces screen toward camera, Roll=+18 tilts screen up
	BodyMesh = NewObject<UStaticMeshComponent>(OwnerActor, TEXT("TrackerTabletMesh"));
	BodyMesh->SetupAttachment(this);
	BodyMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	BodyMesh->SetCastShadow(false);
	if (TabletMesh)
	{
		BodyMesh->SetStaticMesh(TabletMesh);
		BodyMesh->SetRelativeLocation(FVector::ZeroVector);
		BodyMesh->SetRelativeRotation(FRotator(0.0f, -90.0f, 18.0f));
		BodyMesh->SetRelativeScale3D(FVector(6.4f, 6.4f, 6.4f));
	}
	else if (FallbackCube)
	{
		BodyMesh->SetStaticMesh(FallbackCube);
		BodyMesh->SetRelativeLocation(FVector::ZeroVector);
		BodyMesh->SetRelativeRotation(FRotator(25.0f, -12.0f, 0.0f));
		BodyMesh->SetRelativeScale3D(FVector(0.11f, 0.18f, 0.02f));
	}
	BodyMesh->RegisterComponent();

	// Create 512x512 CanvasRenderTarget2D for live tactical radar display
	if (UWorld* World = GetWorld())
	{
		RadarRenderTarget = UCanvasRenderTarget2D::CreateCanvasRenderTarget2D(
			World,
			UCanvasRenderTarget2D::StaticClass(),
			512,
			512);

		if (RadarRenderTarget)
		{
			RadarRenderTarget->ClearColor = FLinearColor(0.01f, 0.03f, 0.04f, 1.0f);
			RadarRenderTarget->OnCanvasRenderTargetUpdate.AddDynamic(this, &UPSSignalTrackerComponent::DrawRadarCanvas);

			// Bind ScreenTexture parameter on the 'screen' slot of SM_PS_SciFiTablet
			int32 ScreenSlotIndex = 1;
			const TArray<FName> SlotNames = BodyMesh->GetMaterialSlotNames();
			for (int32 i = 0; i < SlotNames.Num(); ++i)
			{
				if (SlotNames[i].ToString().Contains(TEXT("screen"), ESearchCase::IgnoreCase))
				{
					ScreenSlotIndex = i;
					break;
				}
			}

			if (ScreenSlotIndex < BodyMesh->GetNumMaterials())
			{
				ScreenMaterial = BodyMesh->CreateAndSetMaterialInstanceDynamic(ScreenSlotIndex);
				if (ScreenMaterial)
				{
					ScreenMaterial->SetTextureParameterValue(TEXT("ScreenTexture"), RadarRenderTarget);
					ScreenMaterial->SetScalarParameterValue(TEXT("EmissiveBoost"), 1.45f);
				}
			}

			RadarRenderTarget->UpdateResource();
		}
	}

	// Subtle local screen glow in front of tablet glass (-Y in tablet local space)
	ScreenGlowLight = NewObject<UPointLightComponent>(OwnerActor, TEXT("TrackerScreenGlow"));
	ScreenGlowLight->SetupAttachment(BodyMesh);
	ScreenGlowLight->SetRelativeLocation(FVector(0.0f, -1.6f, 0.0f));
	ScreenGlowLight->SetLightColor(FLinearColor(0.12f, 0.90f, 0.82f));
	ScreenGlowLight->SetIntensity(22.0f);
	ScreenGlowLight->SetAttenuationRadius(52.0f);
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
		if (RadarRenderTarget)
		{
			RadarRenderTarget->UpdateResource();
		}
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

	if (!CachedRaptor.IsValid())
	{
		if (TActorIterator<APSRaptorCharacter> It(World); It)
		{
			CachedRaptor = *It;
		}
	}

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

void UPSSignalTrackerComponent::DrawRadarCanvas(UCanvas* Canvas, int32 Width, int32 Height)
{
	if (!Canvas)
	{
		return;
	}

	const float W = static_cast<float>(Width);
	const float H = static_cast<float>(Height);

	// Base tactical color: cyan/teal for breakers, emerald/amber-green for extraction
	FLinearColor PrimaryColor = bTrackingExtraction
		? FLinearColor(0.22f, 0.98f, 0.48f, 1.0f)
		: FLinearColor(0.14f, 0.92f, 0.86f, 1.0f);

	// Subtle red static interference shift when Indoraptor is within 1400 cm
	const bool bStaticFlicker = bRaptorInterferenceActive && (FMath::FRand() < (0.30f + 0.45f * InterferenceIntensity));
	if (bStaticFlicker)
	{
		PrimaryColor = FLinearColor::LerpUsingHSV(PrimaryColor, FLinearColor(1.0f, 0.16f, 0.12f, 1.0f), 0.75f);
	}

	const FLinearColor DimColor = PrimaryColor * FLinearColor(0.35f, 0.35f, 0.35f, 0.55f);
	const FLinearColor GridColor = PrimaryColor * FLinearColor(0.22f, 0.22f, 0.22f, 0.35f);

	// 1. Dark tactical background
	Canvas->K2_DrawBox(FVector2D(0.0f, 0.0f), FVector2D(W, H), 1.0f, FLinearColor(0.01f, 0.025f, 0.035f, 1.0f));
	{
		FCanvasTileItem BgTile(FVector2D(0.0f, 0.0f), FVector2D(W, H), FLinearColor(0.012f, 0.028f, 0.038f, 1.0f));
		BgTile.BlendMode = SE_BLEND_Opaque;
		Canvas->DrawItem(BgTile);
	}

	// Subtle horizontal CRT scanlines
	for (float Y = 0.0f; Y < H; Y += 8.0f)
	{
		Canvas->K2_DrawLine(FVector2D(0.0f, Y), FVector2D(W, Y), 1.0f, FLinearColor(0.0f, 0.0f, 0.0f, 0.28f));
	}

	// 2. Radar disc geometry (left-center so right side holds crisp telemetry readout)
	const FVector2D Center(W * 0.36f, H * 0.54f);
	const float MaxRadius = H * 0.37f;

	// Concentric range rings (3 rings)
	constexpr int32 RingSegments = 48;
	const float RingFractions[3] = { 0.33f, 0.66f, 1.0f };
	for (int32 r = 0; r < 3; ++r)
	{
		const float Rad = MaxRadius * RingFractions[r];
		const float Thickness = (r == 2) ? 2.5f : 1.5f;
		const FLinearColor RingCol = (r == 2) ? PrimaryColor * 0.72f : DimColor;

		for (int32 s = 0; s < RingSegments; ++s)
		{
			const float A0 = (static_cast<float>(s) / RingSegments) * UE_TWO_PI;
			const float A1 = (static_cast<float>(s + 1) / RingSegments) * UE_TWO_PI;
			const FVector2D P0(Center.X + FMath::Cos(A0) * Rad, Center.Y + FMath::Sin(A0) * Rad);
			const FVector2D P1(Center.X + FMath::Cos(A1) * Rad, Center.Y + FMath::Sin(A1) * Rad);
			Canvas->K2_DrawLine(P0, P1, Thickness, RingCol);
		}
	}

	// Crosshair axes
	Canvas->K2_DrawLine(FVector2D(Center.X - MaxRadius, Center.Y), FVector2D(Center.X + MaxRadius, Center.Y), 1.2f, GridColor);
	Canvas->K2_DrawLine(FVector2D(Center.X, Center.Y - MaxRadius), FVector2D(Center.X, Center.Y + MaxRadius), 1.2f, GridColor);

	// Player forward cone tick at top of radar (0 deg = up)
	Canvas->K2_DrawLine(FVector2D(Center.X, Center.Y - MaxRadius - 8.0f), FVector2D(Center.X, Center.Y - MaxRadius + 6.0f), 3.0f, PrimaryColor);

	// 3. Rotating radar sweep line + fading trail lines
	for (int32 t = 0; t < 6; ++t)
	{
		const float TrailAngle = RadarSweepAngle - static_cast<float>(t) * 0.085f;
		const float TrailAlpha = FMath::Lerp(0.85f, 0.08f, static_cast<float>(t) / 5.0f);
		const FVector2D EndPt(
			Center.X + FMath::Sin(TrailAngle) * MaxRadius,
			Center.Y - FMath::Cos(TrailAngle) * MaxRadius);
		Canvas->K2_DrawLine(Center, EndPt, (t == 0) ? 2.8f : 1.5f, FLinearColor(PrimaryColor.R, PrimaryColor.G, PrimaryColor.B, TrailAlpha));
	}

	// Center player dot
	{
		FCanvasTileItem CenterDot(FVector2D(Center.X - 4.0f, Center.Y - 4.0f), FVector2D(8.0f, 8.0f), PrimaryColor);
		CenterDot.BlendMode = SE_BLEND_Translucent;
		Canvas->DrawItem(CenterDot);
	}

	// 4. Directional bearing blip pointing toward active objective
	if (CurrentTargetActor.IsValid())
	{
		const float BearingRad = FMath::DegreesToRadians(SmoothedRelYawDeg);
		const float NormDist = FMath::Clamp(CachedTargetDistance / 4500.0f, 0.16f, 0.94f);
		const FVector2D BlipPos(
			Center.X + FMath::Sin(BearingRad) * (MaxRadius * NormDist),
			Center.Y - FMath::Cos(BearingRad) * (MaxRadius * NormDist));

		// Bearing vector line from center to blip
		Canvas->K2_DrawLine(Center, BlipPos, 2.0f, FLinearColor(PrimaryColor.R, PrimaryColor.G, PrimaryColor.B, 0.45f));

		// Pulsing outer ring around blip
		const float PulseR = 10.0f + 7.0f * (0.5f + 0.5f * FMath::Sin(PulsePhase));
		for (int32 s = 0; s < 16; ++s)
		{
			const float A0 = (static_cast<float>(s) / 16.0f) * UE_TWO_PI;
			const float A1 = (static_cast<float>(s + 1) / 16.0f) * UE_TWO_PI;
			Canvas->K2_DrawLine(
				BlipPos + FVector2D(FMath::Cos(A0) * PulseR, FMath::Sin(A0) * PulseR),
				BlipPos + FVector2D(FMath::Cos(A1) * PulseR, FMath::Sin(A1) * PulseR),
				2.0f, PrimaryColor);
		}

		// Bright core blip square
		const FLinearColor BlipCore = bTrackingExtraction
			? FLinearColor(0.65f, 1.0f, 0.72f, 1.0f)
			: FLinearColor(1.0f, 0.82f, 0.25f, 1.0f);
		FCanvasTileItem BlipTile(BlipPos - FVector2D(5.0f, 5.0f), FVector2D(10.0f, 10.0f), BlipCore);
		BlipTile.BlendMode = SE_BLEND_Translucent;
		Canvas->DrawItem(BlipTile);
	}

	// 5. Right-side telemetry panel & crisp distance readout in meters
	UFont* LargeFont = GEngine ? GEngine->GetLargeFont() : nullptr;
	UFont* MedFont = GEngine ? GEngine->GetMediumFont() : nullptr;

	const float PanelX = W * 0.67f;
	Canvas->K2_DrawLine(FVector2D(PanelX - 12.0f, 24.0f), FVector2D(PanelX - 12.0f, H - 24.0f), 1.5f, DimColor);

	if (MedFont)
	{
		const FString ModeLabel = bTrackingExtraction
			? TEXT("EXTRACT")
			: (CurrentTargetActor.IsValid() ? TEXT("BREAKER") : TEXT("NO LOCK"));

		FCanvasTextItem HeaderText(FVector2D(PanelX, 46.0f), FText::FromString(TEXT("SIGNAL")), MedFont, DimColor);
		HeaderText.Scale = FVector2D(1.35f, 1.35f);
		Canvas->DrawItem(HeaderText);

		FCanvasTextItem ModeText(FVector2D(PanelX, 82.0f), FText::FromString(ModeLabel), MedFont, PrimaryColor);
		ModeText.Scale = FVector2D(1.55f, 1.55f);
		Canvas->DrawItem(ModeText);

		FCanvasTextItem DistLabel(FVector2D(PanelX, 175.0f), FText::FromString(TEXT("RANGE")), MedFont, DimColor);
		DistLabel.Scale = FVector2D(1.3f, 1.3f);
		Canvas->DrawItem(DistLabel);
	}

	if (LargeFont)
	{
		const FString DistStr = CurrentTargetActor.IsValid()
			? FString::Printf(TEXT("%.1fm"), CachedTargetDistance / 100.0f)
			: TEXT("---");
		FCanvasTextItem DistVal(FVector2D(PanelX, 212.0f), FText::FromString(DistStr), LargeFont, PrimaryColor);
		DistVal.Scale = FVector2D(2.1f, 2.1f);
		Canvas->DrawItem(DistVal);
	}

	// Interference warning indicator when Indoraptor is within 14m
	if (bRaptorInterferenceActive && MedFont)
	{
		const FLinearColor WarnCol(1.0f, 0.18f, 0.14f, bStaticFlicker ? 1.0f : 0.65f);
		FCanvasTextItem WarnText(FVector2D(PanelX, 340.0f), FText::FromString(TEXT("! STATIC !")), MedFont, WarnCol);
		WarnText.Scale = FVector2D(1.35f, 1.35f);
		Canvas->DrawItem(WarnText);

		// Horizontal glitch bars across screen
		const int32 NumGlitchBars = FMath::Clamp(FMath::RoundToInt(4.0f + 8.0f * InterferenceIntensity), 3, 12);
		for (int32 g = 0; g < NumGlitchBars; ++g)
		{
			const float GY = FMath::FRandRange(10.0f, H - 10.0f);
			const float GX = FMath::FRandRange(0.0f, W * 0.45f);
			const float GW = FMath::FRandRange(W * 0.25f, W * 0.65f);
			const float GH = FMath::FRandRange(1.5f, 4.5f);
			FCanvasTileItem GlitchBar(FVector2D(GX, GY), FVector2D(GW, GH), FLinearColor(1.0f, 0.14f, 0.10f, 0.28f * InterferenceIntensity));
			GlitchBar.BlendMode = SE_BLEND_Translucent;
			Canvas->DrawItem(GlitchBar);
		}
	}

	// Outer tactical bezel border
	Canvas->K2_DrawBox(FVector2D(8.0f, 8.0f), FVector2D(W - 16.0f, H - 16.0f), 2.0f, DimColor);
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

	// Rotate radar sweep smoothly
	RadarSweepAngle = FMath::Fmod(RadarSweepAngle + DeltaTime * 2.4f, UE_TWO_PI);

	// Check Indoraptor proximity interference (< 1400 cm)
	bRaptorInterferenceActive = false;
	InterferenceIntensity = 0.0f;
	if (CachedRaptor.IsValid() && GetOwner())
	{
		const float RaptorDist = FVector::Dist(GetOwner()->GetActorLocation(), CachedRaptor->GetActorLocation());
		if (RaptorDist <= RaptorInterferenceRange)
		{
			bRaptorInterferenceActive = true;
			InterferenceIntensity = FMath::Clamp(1.0f - (RaptorDist / RaptorInterferenceRange), 0.15f, 1.0f);
		}
	}

	if (CurrentTargetActor.IsValid() && GetOwner())
	{
		const FVector OwnerLoc = GetOwner()->GetActorLocation();
		const FVector TargetLoc = CurrentTargetActor->GetActorLocation();
		CachedTargetDistance = FVector::Dist(OwnerLoc, TargetLoc);

		// Compute horizontal bearing relative to player forward
		FVector Forward2D = GetComponentTransform().GetUnitAxis(EAxis::X);
		Forward2D.Z = 0.0f;
		Forward2D.Normalize();

		FVector ToTarget2D = TargetLoc - OwnerLoc;
		ToTarget2D.Z = 0.0f;
		ToTarget2D.Normalize();

		const float Dot = FMath::Clamp(FVector::DotProduct(Forward2D, ToTarget2D), -1.0f, 1.0f);
		const float CrossZ = FVector::CrossProduct(Forward2D, ToTarget2D).Z;
		const float TargetRelYaw = FMath::RadiansToDegrees(FMath::Atan2(CrossZ, Dot));
		SmoothedRelYawDeg = FMath::FInterpTo(SmoothedRelYawDeg, TargetRelYaw, DeltaTime, 10.0f);

		// Proximity pulse beep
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

		if (ScreenGlowLight)
		{
			const float PulseBrightness = 0.55f + 0.45f * (0.5f + 0.5f * FMath::Sin(PulsePhase));
			const FLinearColor GlowCol = bRaptorInterferenceActive
				? FLinearColor(0.95f, 0.18f, 0.14f)
				: (bTrackingExtraction ? FLinearColor(0.18f, 0.96f, 0.45f) : FLinearColor(0.14f, 0.90f, 0.85f));
			ScreenGlowLight->SetLightColor(GlowCol);
			ScreenGlowLight->SetIntensity(16.0f + 12.0f * PulseBrightness);
		}
	}

	// Redraw CanvasRenderTarget2D at ~24 Hz while raised
	CanvasUpdateTimer -= DeltaTime;
	if (CanvasUpdateTimer <= 0.0f && RadarRenderTarget)
	{
		CanvasUpdateTimer = 0.042f;
		RadarRenderTarget->UpdateResource();
	}
}
