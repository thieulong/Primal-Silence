#include "Player/PSSignalTrackerComponent.h"
#include "AI/PSRaptorCharacter.h"
#include "Core/PSAudioHelper.h"
#include "Core/PSGameMode.h"
#include "Core/PSMaterialHelper.h"
#include "Interactables/PSBreakerTerminal.h"
#include "Interactables/PSEscapeDoor.h"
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
	UStaticMesh* CylinderMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));

	// SM_PS_SciFiTablet measured bounds: Size=(3.70, 0.40, 2.00), screen face on local -Y.
	// Hardware bezel labels (DATA TRANSFER, CONFIRM, CANCEL) read along local +X with UP along local -Z.
	// Rotation (0, +90, 162) orients local +X right (+Y), local -Z up (+Z tilted 18 deg), local -Y toward camera (-X).
	BodyMesh = NewObject<UStaticMeshComponent>(OwnerActor, TEXT("TrackerTabletMesh"));
	BodyMesh->SetupAttachment(this);
	BodyMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	BodyMesh->SetCastShadow(false);
	if (TabletMesh)
	{
		BodyMesh->SetStaticMesh(TabletMesh);
		BodyMesh->SetRelativeLocation(FVector::ZeroVector);
		BodyMesh->SetRelativeRotation(FRotator(0.0f, 90.0f, 162.0f));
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

	// Weathered dark gunmetal / anodized titanium material for chassis, recessed bezel, grip rails & corner bolts
	UMaterialInstanceDynamic* GunmetalMat = UPSMaterialHelper::CreateDynamicMaterial(
		this, PSMaterialPaths::DarkLabWall, FLinearColor(0.055f, 0.062f, 0.072f), 0.0f);
	if (GunmetalMat)
	{
		GunmetalMat->SetScalarParameterValue(TEXT("Metallic"), 0.72f);
		GunmetalMat->SetScalarParameterValue(TEXT("Roughness"), 0.38f);
	}

	UMaterialInstanceDynamic* BezelMetalMat = UPSMaterialHelper::CreateDynamicMaterial(
		this, PSMaterialPaths::DarkLabWall, FLinearColor(0.028f, 0.032f, 0.038f), 0.0f);
	if (BezelMetalMat)
	{
		BezelMetalMat->SetScalarParameterValue(TEXT("Metallic"), 0.76f);
		BezelMetalMat->SetScalarParameterValue(TEXT("Roughness"), 0.34f);
	}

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
			RadarRenderTarget->ClearColor = FLinearColor(0.005f, 0.024f, 0.020f, 1.0f);
			RadarRenderTarget->OnCanvasRenderTargetUpdate.AddDynamic(this, &UPSSignalTrackerComponent::DrawRadarCanvas);

			// Bind ScreenTexture parameter on the 'screen' slot and tune non-screen chassis/bezel slots to dark gunmetal titanium
			int32 ScreenSlotIndex = 1;
			const TArray<FName> SlotNames = BodyMesh->GetMaterialSlotNames();
			for (int32 i = 0; i < SlotNames.Num(); ++i)
			{
				const FString SlotStr = SlotNames[i].ToString();
				if (SlotStr.Contains(TEXT("screen"), ESearchCase::IgnoreCase))
				{
					ScreenSlotIndex = i;
				}
				else if (i < BodyMesh->GetNumMaterials())
				{
					if (UMaterialInstanceDynamic* ChassisSlotMID = BodyMesh->CreateAndSetMaterialInstanceDynamic(i))
					{
						const bool bIsBezel = SlotStr.Contains(TEXT("bezel"), ESearchCase::IgnoreCase) || SlotStr.Contains(TEXT("frame"), ESearchCase::IgnoreCase);
						const FLinearColor Tint = bIsBezel
							? FLinearColor(0.032f, 0.036f, 0.044f)
							: FLinearColor(0.060f, 0.068f, 0.080f);
						ChassisSlotMID->SetVectorParameterValue(TEXT("BaseTint"), Tint);
						ChassisSlotMID->SetVectorParameterValue(TEXT("BaseColor"), Tint);
						ChassisSlotMID->SetScalarParameterValue(TEXT("Metallic"), 0.72f);
						ChassisSlotMID->SetScalarParameterValue(TEXT("Roughness"), 0.38f);
					}
				}
			}

			if (ScreenSlotIndex < BodyMesh->GetNumMaterials())
			{
				ScreenMaterial = BodyMesh->CreateAndSetMaterialInstanceDynamic(ScreenSlotIndex);
				if (ScreenMaterial)
				{
					ScreenMaterial->SetTextureParameterValue(TEXT("ScreenTexture"), RadarRenderTarget);
					ScreenMaterial->SetScalarParameterValue(TEXT("EmissiveBoost"), 1.55f);
				}
			}

			RadarRenderTarget->UpdateResource();
		}
	}

	// Procedural dark titanium side grip rails, 4 recessed corner bolts, and pulsing red/amber power LED
	// Attached cleanly outside the screen face on SM_PS_SciFiTablet (local bounds X=[-1.85..+1.85], Y=[-0.20..+0.20], Z=[-1.00..+1.00])
	if (TabletMesh && FallbackCube)
	{
		auto CreateChassisPart = [&](const TCHAR* PartName, UStaticMesh* PartMesh, const FVector& RelLoc, const FRotator& RelRot, const FVector& RelScale, UMaterialInterface* Mat) -> UStaticMeshComponent*
		{
			UStaticMeshComponent* Comp = NewObject<UStaticMeshComponent>(OwnerActor, PartName);
			Comp->SetupAttachment(BodyMesh);
			Comp->SetStaticMesh(PartMesh);
			Comp->SetRelativeLocation(RelLoc);
			Comp->SetRelativeRotation(RelRot);
			Comp->SetRelativeScale3D(RelScale);
			Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Comp->SetCastShadow(false);
			if (Mat)
			{
				Comp->SetMaterial(0, Mat);
			}
			Comp->RegisterComponent();
			return Comp;
		};

		// Side anodized titanium grip rails (left & right edges)
		LeftGripRailMesh = CreateChassisPart(
			TEXT("TrackerLeftGripRail"), FallbackCube,
			FVector(-1.89f, 0.0f, 0.0f), FRotator::ZeroRotator, FVector(0.0014f, 0.0046f, 0.0175f), GunmetalMat);
		RightGripRailMesh = CreateChassisPart(
			TEXT("TrackerRightGripRail"), FallbackCube,
			FVector(1.89f, 0.0f, 0.0f), FRotator::ZeroRotator, FVector(0.0014f, 0.0046f, 0.0175f), GunmetalMat);

		// 4 subtle corner hex bolts on front bezel perimeter (well clear of screen & top-right header)
		UStaticMesh* BoltMesh = CylinderMesh ? CylinderMesh : FallbackCube;
		const FVector BoltOffsets[4] = {
			FVector(-1.76f, -0.205f, -0.90f),
			FVector( 1.76f, -0.205f, -0.90f),
			FVector(-1.76f, -0.205f,  0.90f),
			FVector( 1.76f, -0.205f,  0.90f)
		};
		const TCHAR* BoltNames[4] = {
			TEXT("TrackerBoltTL"), TEXT("TrackerBoltTR"), TEXT("TrackerBoltBL"), TEXT("TrackerBoltBR")
		};
		CornerBoltMeshes.Reset();
		for (int32 b = 0; b < 4; ++b)
		{
			UStaticMeshComponent* Bolt = CreateChassisPart(
				BoltNames[b], BoltMesh,
				BoltOffsets[b], FRotator(0.0f, 0.0f, 90.0f), FVector(0.00055f, 0.00055f, 0.00035f), BezelMetalMat);
			CornerBoltMeshes.Add(Bolt);
		}

		// Subtle pulsing red/amber power LED on lower-right front bezel (Z=+0.89 is bottom edge since -Z is up)
		PowerLEDMaterial = UPSMaterialHelper::CreateDynamicMaterial(
			this, PSMaterialPaths::EmissiveBeacon, FLinearColor(1.0f, 0.26f, 0.06f), 5.5f);
		PowerLEDMesh = CreateChassisPart(
			TEXT("TrackerPowerLED"), FallbackCube,
			FVector(1.56f, -0.212f, 0.89f), FRotator::ZeroRotator, FVector(0.0012f, 0.00035f, 0.00045f), PowerLEDMaterial);
	}

	// Subtle bezel spill light in front of tablet glass (-Y in tablet local space), reduced 70% for zero glare
	ScreenGlowLight = NewObject<UPointLightComponent>(OwnerActor, TEXT("TrackerScreenGlow"));
	ScreenGlowLight->SetupAttachment(BodyMesh);
	ScreenGlowLight->SetRelativeLocation(FVector(0.0f, -1.6f, 0.0f));
	ScreenGlowLight->SetLightColor(FLinearColor(0.14f, 0.96f, 0.56f));
	ScreenGlowLight->SetIntensity(6.2f);
	ScreenGlowLight->SetAttenuationRadius(42.0f);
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

	if (!CachedEscapeDoor.IsValid())
	{
		if (TActorIterator<APSEscapeDoor> It(World); It)
		{
			CachedEscapeDoor = *It;
		}
	}

	// Primary: 3-Stage Sci-Fi Mission Director via APSGameMode
	if (const APSGameMode* GM = Cast<APSGameMode>(World->GetAuthGameMode()))
	{
		CurrentMissionStage = GM->GetMissionStage();
		if (AActor* MissionTarget = GM->GetActiveMissionTargetActor())
		{
			bUsingMissionStageTarget = true;
			CurrentTargetActor = MissionTarget;
			CachedTargetDistance = FVector::Dist(OwnerLoc, MissionTarget->GetActorLocation());
			bTrackingExtraction = (CurrentMissionStage == EPSMissionStage::ReturnWithAccessCard ||
				CurrentMissionStage == EPSMissionStage::ReachEscapeDoor);
			return;
		}
	}

	bUsingMissionStageTarget = false;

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

	// Crisp dark sci-fi CRT phosphor green-cyan tactical theme across ALL mission stages
	FLinearColor PrimaryColor = FLinearColor(0.14f, 0.96f, 0.56f, 1.0f);
	FString StageHeader = TEXT("Navigate to Exit Gate");
	if (bUsingMissionStageTarget)
	{
		switch (CurrentMissionStage)
		{
		case EPSMissionStage::ReachEscapeDoor:
			StageHeader = TEXT("Navigate to Exit Gate");
			break;
		case EPSMissionStage::FindAccessCard:
			StageHeader = TEXT("Locate Access Card");
			break;
		case EPSMissionStage::ReturnWithAccessCard:
			StageHeader = TEXT("Return to Exit Gate");
			break;
		case EPSMissionStage::Escaped:
			StageHeader = TEXT("Exit Reached");
			break;
		}
	}
	else
	{
		StageHeader = bTrackingExtraction
			? TEXT("Navigate to Exit Gate")
			: (CurrentTargetActor.IsValid() ? TEXT("Locate Breaker") : TEXT("No Signal"));
	}

	// Subtle red static interference shift when Indoraptor is within 1400 cm
	const bool bStaticFlicker = bRaptorInterferenceActive && (FMath::FRand() < (0.30f + 0.45f * InterferenceIntensity));
	if (bStaticFlicker)
	{
		PrimaryColor = FLinearColor::LerpUsingHSV(PrimaryColor, FLinearColor(1.0f, 0.16f, 0.12f, 1.0f), 0.75f);
	}

	const bool bRedBlinkOn = bEscapeDoorProximityActive && (FMath::Sin(EscapeDoorBlinkPhase) >= 0.0f);
	const FLinearColor AlertRed(1.0f, 0.14f, 0.10f, 1.0f);
	const FLinearColor AlertRedDim(0.58f, 0.08f, 0.06f, 0.80f);

	const FLinearColor DimColor = PrimaryColor * FLinearColor(0.35f, 0.35f, 0.35f, 0.55f);
	const FLinearColor GridColor = PrimaryColor * FLinearColor(0.22f, 0.22f, 0.22f, 0.38f);

	// 1. Crisp dark CRT phosphor-green-cyan tactical background
	{
		FCanvasTileItem BgTile(FVector2D(0.0f, 0.0f), FVector2D(W, H), FLinearColor(0.005f, 0.024f, 0.020f, 1.0f));
		BgTile.BlendMode = SE_BLEND_Opaque;
		Canvas->DrawItem(BgTile);
	}

	// Subtle horizontal CRT scanlines
	for (float Y = 0.0f; Y < H; Y += 6.0f)
	{
		Canvas->K2_DrawLine(FVector2D(0.0f, Y), FVector2D(W, Y), 1.0f, FLinearColor(0.0f, 0.0f, 0.0f, 0.30f));
	}

	UFont* LargeFont = GEngine ? GEngine->GetLargeFont() : nullptr;
	UFont* MedFont = GEngine ? GEngine->GetMediumFont() : nullptr;

	// Top-Right Stage Header: NO box or border — clean, larger, crisp text safely inside the top-right usable screen area
	// (clear of the top-left physical metal bezel plate/notch AND padded well inside the right screen edge)
	const float HeaderLeftX = W * 0.44f;
	const float HeaderRightX = W - 26.0f;
	const float HeaderWidth = HeaderRightX - HeaderLeftX;
	const float HeaderTopY = H * 0.042f;
	const float HeaderHeight = H * 0.105f;
	const float HeaderBottomY = HeaderTopY + HeaderHeight;
	if (MedFont)
	{
		float TextW = 0.0f, TextH = 0.0f;
		Canvas->TextSize(MedFont, StageHeader, TextW, TextH);
		const float MaxTextW = HeaderWidth - 8.0f;
		const float FitScale = (TextW > KINDA_SMALL_NUMBER) ? FMath::Clamp(MaxTextW / TextW, 1.00f, 1.48f) : 1.32f;
		const float DrawW = TextW * FitScale;
		const float DrawH = TextH * FitScale;
		const float DrawX = FMath::Max(HeaderLeftX, HeaderRightX - DrawW);
		const float DrawY = HeaderTopY + FMath::Max(2.0f, (HeaderHeight - DrawH) * 0.5f);

		// Subtle crisp drop shadow for clean readability against scanlines (zero box/border)
		FCanvasTextItem ShadowItem(FVector2D(DrawX + 1.5f, DrawY + 1.5f), FText::FromString(StageHeader), MedFont, FLinearColor(0.0f, 0.0f, 0.0f, 0.72f));
		ShadowItem.Scale = FVector2D(FitScale, FitScale);
		Canvas->DrawItem(ShadowItem);

		FCanvasTextItem HeaderItem(FVector2D(DrawX, DrawY), FText::FromString(StageHeader), MedFont, PrimaryColor);
		HeaderItem.Scale = FVector2D(FitScale, FitScale);
		Canvas->DrawItem(HeaderItem);
	}

	// 2. Expanded Centered Tactical Green Compass Dial cleanly in the large central area (between Y=15% and Bottom DIST/SIGNAL Bar Y=81%)
	const FVector2D Center(W * 0.50f, H * 0.485f);
	const float MaxRadius = H * 0.285f;

	// Concentric range rings (3 rings)
	constexpr int32 RingSegments = 56;
	const float RingFractions[3] = { 0.34f, 0.67f, 1.0f };
	for (int32 r = 0; r < 3; ++r)
	{
		const float Rad = MaxRadius * RingFractions[r];
		const float Thickness = (r == 2) ? 2.5f : 1.4f;
		const FLinearColor RingCol = (r == 2) ? PrimaryColor * 0.78f : DimColor;

		for (int32 s = 0; s < RingSegments; ++s)
		{
			const float A0 = (static_cast<float>(s) / RingSegments) * UE_TWO_PI;
			const float A1 = (static_cast<float>(s + 1) / RingSegments) * UE_TWO_PI;
			const FVector2D P0(Center.X + FMath::Cos(A0) * Rad, Center.Y + FMath::Sin(A0) * Rad);
			const FVector2D P1(Center.X + FMath::Cos(A1) * Rad, Center.Y + FMath::Sin(A1) * Rad);
			Canvas->K2_DrawLine(P0, P1, Thickness, RingCol);
		}
	}

	// Outer compass heading ticks (24 ticks = every 15 deg; major ticks every 45 deg; bold forward tick at top)
	constexpr int32 NumHeadingTicks = 24;
	for (int32 t = 0; t < NumHeadingTicks; ++t)
	{
		const float Angle = (static_cast<float>(t) / static_cast<float>(NumHeadingTicks)) * UE_TWO_PI;
		const FVector2D Dir(FMath::Sin(Angle), -FMath::Cos(Angle));
		const bool bForwardTick = (t == 0);
		const bool bMajorTick = (t % 3 == 0);
		const float InnerR = MaxRadius - (bForwardTick ? 11.0f : (bMajorTick ? 8.0f : 4.5f));
		const float OuterR = MaxRadius + (bForwardTick ? 7.0f : (bMajorTick ? 4.0f : 2.0f));
		const float TickThick = bForwardTick ? 3.2f : (bMajorTick ? 2.0f : 1.2f);
		const FLinearColor TickCol = bForwardTick ? PrimaryColor : (bMajorTick ? PrimaryColor * 0.80f : DimColor);
		Canvas->K2_DrawLine(Center + Dir * InnerR, Center + Dir * OuterR, TickThick, TickCol);
	}

	// Crosshair axes
	Canvas->K2_DrawLine(FVector2D(Center.X - MaxRadius, Center.Y), FVector2D(Center.X + MaxRadius, Center.Y), 1.2f, GridColor);
	Canvas->K2_DrawLine(FVector2D(Center.X, Center.Y - MaxRadius), FVector2D(Center.X, Center.Y + MaxRadius), 1.2f, GridColor);

	// 3. Rotating sweeping radar beam + smooth fading phosphor trail lines
	for (int32 t = 0; t < 10; ++t)
	{
		const float TrailAngle = RadarSweepAngle - static_cast<float>(t) * 0.055f;
		const float TrailAlpha = FMath::Lerp(0.78f, 0.05f, static_cast<float>(t) / 9.0f);
		const FVector2D EndPt(
			Center.X + FMath::Sin(TrailAngle) * MaxRadius,
			Center.Y - FMath::Cos(TrailAngle) * MaxRadius);
		Canvas->K2_DrawLine(Center, EndPt, (t == 0) ? 2.6f : 1.3f, FLinearColor(PrimaryColor.R, PrimaryColor.G, PrimaryColor.B, TrailAlpha));
	}

	// Center player dot
	{
		FCanvasTileItem CenterDot(FVector2D(Center.X - 4.0f, Center.Y - 4.0f), FVector2D(8.0f, 8.0f), PrimaryColor);
		CenterDot.BlendMode = SE_BLEND_Translucent;
		Canvas->DrawItem(CenterDot);
	}

	// 4. Clean Pulsing Target Blip on the Compass Ring (NO arrow line / NO arrowhead)
	// Blinks crisp red at ~2.5 Hz when within 12m of APSEscapeDoor
	if (CurrentTargetActor.IsValid())
	{
		const float BearingRad = FMath::DegreesToRadians(SmoothedRelYawDeg);
		const FVector2D DirVec(FMath::Sin(BearingRad), -FMath::Cos(BearingRad));

		const FLinearColor BlipColor = bEscapeDoorProximityActive
			? (bRedBlinkOn ? AlertRed : AlertRedDim)
			: PrimaryColor;
		const FVector2D BlipPos = Center + DirVec * (MaxRadius * 0.96f);
		const float PulseR = 8.5f + 6.5f * (0.5f + 0.5f * FMath::Sin(PulsePhase));
		for (int32 s = 0; s < 18; ++s)
		{
			const float A0 = (static_cast<float>(s) / 18.0f) * UE_TWO_PI;
			const float A1 = (static_cast<float>(s + 1) / 18.0f) * UE_TWO_PI;
			Canvas->K2_DrawLine(
				BlipPos + FVector2D(FMath::Cos(A0) * PulseR, FMath::Sin(A0) * PulseR),
				BlipPos + FVector2D(FMath::Cos(A1) * PulseR, FMath::Sin(A1) * PulseR),
				bEscapeDoorProximityActive ? 3.0f : 2.2f,
				BlipColor);
		}
		FCanvasTileItem BlipCore(FVector2D(BlipPos.X - 5.0f, BlipPos.Y - 5.0f), FVector2D(10.0f, 10.0f), BlipColor);
		BlipCore.BlendMode = SE_BLEND_Translucent;
		Canvas->DrawItem(BlipCore);
	}

	// 5. Bottom DIST / SIGNAL Telemetry Bar (Y = 81%..95.5% across full width)
	const float BarTopY = H * 0.81f;
	const float BarHeight = H * 0.145f;
	const float SignalStrength = CurrentTargetActor.IsValid()
		? FMath::Clamp(FMath::GetMappedRangeValueClamped(FVector2D(200.0f, 5500.0f), FVector2D(1.0f, 0.05f), CachedTargetDistance), 0.0f, 1.0f)
		: 0.0f;
	const int32 SignalPct = FMath::RoundToInt(SignalStrength * 100.0f);
	const int32 ActiveBars = CurrentTargetActor.IsValid()
		? FMath::Clamp(FMath::CeilToInt(SignalStrength * 5.0f), 1, 5)
		: 0;

	{
		const FLinearColor BarBgCol = (bEscapeDoorProximityActive && bRedBlinkOn)
			? FLinearColor(0.20f, 0.02f, 0.02f, 0.90f)
			: FLinearColor(0.010f, 0.048f, 0.020f, 0.92f);
		FCanvasTileItem BottomBg(FVector2D(16.0f, BarTopY), FVector2D(W - 32.0f, BarHeight), BarBgCol);
		BottomBg.BlendMode = SE_BLEND_Translucent;
		Canvas->DrawItem(BottomBg);
		const FLinearColor BarTopLineCol = bEscapeDoorProximityActive ? (bRedBlinkOn ? AlertRed : AlertRedDim) : PrimaryColor;
		Canvas->K2_DrawLine(FVector2D(16.0f, BarTopY), FVector2D(W - 16.0f, BarTopY), 2.0f, BarTopLineCol);
		Canvas->K2_DrawLine(FVector2D(16.0f, BarTopY + BarHeight), FVector2D(W - 16.0f, BarTopY + BarHeight), 1.2f, DimColor);

		// Vertical divider at EXACT screen center (X = 50%), aligned straight down with the radar's center vertical crosshair
		const float MidX = W * 0.50f;
		Canvas->K2_DrawLine(FVector2D(MidX, BarTopY + 6.0f), FVector2D(MidX, BarTopY + BarHeight - 6.0f), 1.8f, DimColor);

		// Left side (X < 50%): DIST + distance readout
		if (MedFont)
		{
			const FLinearColor DistLabelCol = bEscapeDoorProximityActive ? (bRedBlinkOn ? AlertRed : AlertRedDim) : DimColor;
			FCanvasTextItem DistLabel(FVector2D(28.0f, BarTopY + 7.0f), FText::FromString(bEscapeDoorProximityActive ? TEXT("EXIT PROXIMITY") : TEXT("DIST")), MedFont, DistLabelCol);
			DistLabel.Scale = FVector2D(1.08f, 1.08f);
			Canvas->DrawItem(DistLabel);
		}
		if (LargeFont)
		{
			const FString DistStr = CurrentTargetActor.IsValid()
				? FString::Printf(TEXT("%.1fm"), CachedTargetDistance / 100.0f)
				: TEXT("---");
			const FLinearColor DistValCol = bEscapeDoorProximityActive ? (bRedBlinkOn ? AlertRed : AlertRedDim) : PrimaryColor;
			FCanvasTextItem DistVal(FVector2D(28.0f, BarTopY + 30.0f), FText::FromString(DistStr), LargeFont, DistValCol);
			DistVal.Scale = FVector2D(1.80f, 1.80f);
			Canvas->DrawItem(DistVal);
		}

		// Right side (X > 50%): SIGNAL + percentage + 5 ascending tactical signal bars with balanced padding
		const float SigX = MidX + 14.0f;
		if (MedFont)
		{
			FCanvasTextItem SigLabel(FVector2D(SigX, BarTopY + 7.0f), FText::FromString(TEXT("SIGNAL")), MedFont, DimColor);
			SigLabel.Scale = FVector2D(1.08f, 1.08f);
			Canvas->DrawItem(SigLabel);

			const FString PctStr = FString::Printf(TEXT("%d%%"), SignalPct);
			FCanvasTextItem PctText(FVector2D(SigX, BarTopY + 32.0f), FText::FromString(PctStr), MedFont, PrimaryColor);
			PctText.Scale = FVector2D(1.55f, 1.55f);
			Canvas->DrawItem(PctText);
		}

		const float BarsStartX = MidX + 106.0f;
		const float BarsBaseY = BarTopY + BarHeight - 10.0f;
		const float BarWidth = 17.0f;
		const float BarGap = 6.0f;
		for (int32 b = 0; b < 5; ++b)
		{
			const float BarH = 14.0f + static_cast<float>(b) * 9.5f;
			const float BX = BarsStartX + static_cast<float>(b) * (BarWidth + BarGap);
			const float BY = BarsBaseY - BarH;
			const bool bLit = (b < ActiveBars);
			const FLinearColor BarCol = bLit
				? PrimaryColor
				: FLinearColor(PrimaryColor.R * 0.22f, PrimaryColor.G * 0.22f, PrimaryColor.B * 0.22f, 0.45f);

			FCanvasTileItem BarTile(FVector2D(BX, BY), FVector2D(BarWidth, BarH), BarCol);
			BarTile.BlendMode = SE_BLEND_Translucent;
			Canvas->DrawItem(BarTile);
		}
	}

	// Interference warning indicator when Indoraptor is within 14m
	if (bRaptorInterferenceActive && MedFont)
	{
		const FLinearColor WarnCol(1.0f, 0.18f, 0.14f, bStaticFlicker ? 1.0f : 0.65f);
		FCanvasTextItem WarnText(FVector2D(W - 146.0f, HeaderBottomY + 8.0f), FText::FromString(TEXT("! STATIC !")), MedFont, WarnCol);
		WarnText.Scale = FVector2D(1.15f, 1.15f);
		Canvas->DrawItem(WarnText);

		// Horizontal glitch bars across screen
		const int32 NumGlitchBars = FMath::Clamp(FMath::RoundToInt(4.0f + 8.0f * InterferenceIntensity), 3, 12);
		for (int32 g = 0; g < NumGlitchBars; ++g)
		{
			const float GY = FMath::FRandRange(HeaderTopY, H - 10.0f);
			const float GX = FMath::FRandRange(0.0f, W * 0.45f);
			const float GW = FMath::FRandRange(W * 0.25f, W * 0.65f);
			const float GH = FMath::FRandRange(1.5f, 4.5f);
			FCanvasTileItem GlitchBar(FVector2D(GX, GY), FVector2D(GW, GH), FLinearColor(1.0f, 0.14f, 0.10f, 0.28f * InterferenceIntensity));
			GlitchBar.BlendMode = SE_BLEND_Translucent;
			Canvas->DrawItem(GlitchBar);
		}
	}

	// Outer tactical bezel border (pulses crisp red at ~2.5 Hz when within 12m of Escape Door)
	const FLinearColor BorderColor = bEscapeDoorProximityActive
		? (bRedBlinkOn ? AlertRed : AlertRedDim)
		: DimColor;
	const float BorderThickness = (bEscapeDoorProximityActive && bRedBlinkOn) ? 4.5f : 2.0f;
	Canvas->K2_DrawBox(FVector2D(8.0f, HeaderTopY - 6.0f), FVector2D(W - 16.0f, H - HeaderTopY - 6.0f), BorderThickness, BorderColor);
}

void UPSSignalTrackerComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	// Crisp 0.22s pull-out raise and exact reverse put-away lower (zero opacity fade; hides only once fully lowered)
	const float AnimStep = (EquipAnimDuration > KINDA_SMALL_NUMBER) ? (DeltaTime / EquipAnimDuration) : 1.0f;
	RaiseAlpha = bIsRaised
		? FMath::Min(1.0f, RaiseAlpha + AnimStep)
		: FMath::Max(0.0f, RaiseAlpha - AnimStep);

	const float EasedAlpha = FMath::SmoothStep(0.0f, 1.0f, RaiseAlpha);
	const FVector NewRelLoc = FMath::Lerp(LoweredRelativeLocation, RaisedRelativeLocation, EasedAlpha);
	SetRelativeLocation(NewRelLoc);

	if (!bIsRaised && RaiseAlpha <= KINDA_SMALL_NUMBER)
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

	// Rotate radar sweep smoothly, pulse power LED, & advance Escape Door 2.5 Hz red proximity blink
	RadarSweepAngle = FMath::Fmod(RadarSweepAngle + DeltaTime * 2.4f, UE_TWO_PI);
	EscapeDoorBlinkPhase = FMath::Fmod(EscapeDoorBlinkPhase + DeltaTime * 2.5f * UE_TWO_PI, UE_TWO_PI);
	PowerLEDPulsePhase = FMath::Fmod(PowerLEDPulsePhase + DeltaTime * 2.8f, UE_TWO_PI);

	if (PowerLEDMaterial)
	{
		const float LedWave = 0.5f + 0.5f * FMath::Sin(PowerLEDPulsePhase);
		const FLinearColor LedColor = bRaptorInterferenceActive
			? FLinearColor(1.0f, 0.08f, 0.04f)
			: FLinearColor::LerpUsingHSV(FLinearColor(0.95f, 0.18f, 0.04f), FLinearColor(1.0f, 0.42f, 0.08f), LedWave);
		const float LedStrength = bRaptorInterferenceActive
			? FMath::Lerp(4.0f, 12.0f, LedWave)
			: FMath::Lerp(2.4f, 6.8f, LedWave);
		PowerLEDMaterial->SetVectorParameterValue(TEXT("BaseTint"), LedColor);
		PowerLEDMaterial->SetVectorParameterValue(TEXT("EmissiveColor"), LedColor);
		PowerLEDMaterial->SetScalarParameterValue(TEXT("EmissiveStrength"), LedStrength);
	}

	// Check Escape Door proximity (<= 1200 cm / 12m directly to APSEscapeDoor)
	bEscapeDoorProximityActive = false;
	CachedEscapeDoorDistance = MAX_flt;
	if (CachedEscapeDoor.IsValid() && GetOwner())
	{
		CachedEscapeDoorDistance = FVector::Dist(GetOwner()->GetActorLocation(), CachedEscapeDoor->GetActorLocation());
		bEscapeDoorProximityActive = (CachedEscapeDoorDistance <= EscapeDoorProximityRange);
	}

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
			const bool bRedBlinkOn = bEscapeDoorProximityActive && (FMath::Sin(EscapeDoorBlinkPhase) >= 0.0f);
			const FLinearColor TacticalPhosphor(0.14f, 0.96f, 0.56f);
			const FLinearColor GlowCol = (bRaptorInterferenceActive || bRedBlinkOn)
				? FLinearColor(0.98f, 0.16f, 0.12f)
				: TacticalPhosphor;
			ScreenGlowLight->SetLightColor(GlowCol);
			ScreenGlowLight->SetIntensity(4.6f + 3.4f * PulseBrightness);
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
