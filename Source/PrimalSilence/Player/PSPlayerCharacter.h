#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "Core/PSTypes.h"
#include "PSPlayerCharacter.generated.h"

class UCameraComponent;
class USceneComponent;
class UStaticMeshComponent;
class UPointLightComponent;
class UAudioComponent;
class UMaterialInstanceDynamic;
class UPSVisibilityComponent;
class UPSSignalTrackerComponent;
class UAIPerceptionStimuliSourceComponent;
class UInputMappingContext;
class UInputAction;
class APSRaptorCharacter;
class APSFlareActor;
class APSAccessCardPickup;
struct FInputActionValue;

UCLASS()
class PRIMALSILENCE_API APSPlayerCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	APSPlayerCharacter();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaTime) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
	virtual void Landed(const FHitResult& Hit) override;

	UFUNCTION(BlueprintCallable, Category = "Stealth")
	void ReportNoiseEvent(FName NoiseTag, float Loudness, float MaxRange = 2500.0f);

	UFUNCTION(BlueprintCallable, Category = "Stealth")
	void RecordNoiseDebugPing(const FVector& Location, FName Tag, float Loudness);

	UFUNCTION(BlueprintCallable, Category = "Camera")
	void TriggerCameraShake(float Intensity, float Duration);

	UFUNCTION(BlueprintCallable, Category = "Camera")
	void TriggerCaptureJumpScare(AActor* CaptorActor);

	UFUNCTION(BlueprintCallable, Category = "Flares")
	int32 RefillFlaresToMax();

	UFUNCTION(BlueprintPure, Category = "Stealth")
	UPSVisibilityComponent* GetVisibilityComponent() const { return VisibilityComponent; }

	UFUNCTION(BlueprintPure, Category = "Tools")
	UPSSignalTrackerComponent* GetSignalTrackerComponent() const { return SignalTrackerComponent; }

	UFUNCTION(BlueprintPure, Category = "Camera")
	UCameraComponent* GetFirstPersonCamera() const { return FirstPersonCamera; }

	UFUNCTION(BlueprintPure, Category = "Flares")
	UPointLightComponent* GetHeldFlareLight() const { return HeldFlareLight; }

	UFUNCTION(BlueprintPure, Category = "Flares")
	bool IsFlareEquipped() const { return bIsFlareEquipped; }

	UFUNCTION(BlueprintPure, Category = "Flares")
	bool IsHoldingLitFlare() const { return bIsHoldingLitFlare; }

	UFUNCTION(BlueprintPure, Category = "Flares")
	bool IsIgnitingFlare() const { return bIsIgnitingFlare; }

	UFUNCTION(BlueprintPure, Category = "Flares")
	float GetFlareIgniteProgress() const;

	UFUNCTION(BlueprintPure, Category = "Flares")
	float GetHeldFlareRemainingTime() const { return bIsHoldingLitFlare ? HeldFlareRemainingTime : 0.0f; }

	UFUNCTION(BlueprintPure, Category = "Flares")
	int32 GetFlareCount() const { return FlareCount; }

	UFUNCTION(BlueprintPure, Category = "Flares")
	int32 GetMaxFlares() const { return MaxFlares; }

	UFUNCTION(BlueprintPure, Category = "Flares")
	bool HasNearbyDroppedFlare() const { return FocusedDroppedFlare.IsValid(); }

	UFUNCTION(BlueprintPure, Category = "Flares")
	FText GetDroppedFlarePrompt() const;

	UFUNCTION(BlueprintPure, Category = "Interaction")
	FText GetPickupPrompt() const;

	UFUNCTION(BlueprintPure, Category = "Tools")
	bool HasAccessCard() const { return bHasAccessCard; }

	UFUNCTION(BlueprintCallable, Category = "Tools")
	void GrantAccessCard();

	UFUNCTION(BlueprintPure, Category = "Tools")
	bool IsAccessCardEquipped() const { return bIsAccessCardEquipped; }

	UFUNCTION(BlueprintCallable, Category = "HUD")
	void ShowHudNotice(const FString& Message, float Duration = 3.0f);

	UFUNCTION(BlueprintPure, Category = "HUD")
	FString GetActiveHudNoticeText() const { return (HudNoticeTimeRemaining > 0.0f) ? HudNoticeText : FString(); }

	UFUNCTION(BlueprintPure, Category = "HUD")
	float GetHudNoticeAlpha() const { return FMath::Clamp(HudNoticeTimeRemaining / 0.5f, 0.0f, 1.0f); }

	UFUNCTION(BlueprintPure, Category = "Camera")
	bool IsPeeking() const { return FMath::Abs(CurrentPeekAlpha) > 0.25f; }

	UFUNCTION(BlueprintPure, Category = "Camera")
	float GetCurrentPeekAlpha() const { return CurrentPeekAlpha; }

	UFUNCTION(BlueprintPure, Category = "Camera")
	float GetHeadYawOffset() const { return 0.0f; }

	UFUNCTION(BlueprintPure, Category = "Movement")
	float GetStamina() const { return CurrentStamina; }

	UFUNCTION(BlueprintPure, Category = "Movement")
	float GetMaxStamina() const { return MaxStamina; }

	UFUNCTION(BlueprintPure, Category = "Movement")
	bool IsSprinting() const { return bIsSprinting; }

	UFUNCTION(BlueprintCallable, Category = "Tools")
	void HandleTapSurface();

	UFUNCTION(BlueprintPure, Category = "Tools")
	FString GetActiveTapCueText() const { return (TapCueTimeRemaining > 0.0f) ? TapCueText : FString(); }

	UFUNCTION(BlueprintPure, Category = "Tools")
	float GetTapCueAlpha() const { return FMath::Clamp(TapCueTimeRemaining / 0.45f, 0.0f, 1.0f); }

	UFUNCTION(BlueprintPure, Category = "Tools")
	int32 GetTapChainCount() const { return TapChainCount; }

	UFUNCTION(BlueprintPure, Category = "Interaction")
	FText GetCurrentInteractPrompt() const { return CurrentInteractPrompt; }

	UFUNCTION(BlueprintPure, Category = "Interaction")
	bool IsDraggingInteractable() const { return bIsDraggingInteractable; }

	const TArray<FPSNoiseDebugPing>& GetRecentNoisePings() const { return RecentNoisePings; }

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input")
	float MouseLookSensitivity = 0.37125f;

	/** Playtest Ghost Mode (toggled via X): when true, the Indoraptor ignores the player for sight, hearing, and capture. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug")
	bool bGhostModeInvisible = false;

	UFUNCTION(BlueprintPure, Category = "Debug")
	bool IsGhostModeInvisible() const { return bGhostModeInvisible; }

	UFUNCTION(BlueprintCallable, Category = "Debug")
	void ToggleGhostMode() { bGhostModeInvisible = !bGhostModeInvisible; }

protected:
	enum class EPSEquippedTool : uint8
	{
		None,
		Flare,
		Tablet,
		AccessCard
	};

	void BuildInputMappings();
	void RegisterInputMappingContext();
	void SetupHeldFlareVFX();
	void SetupAccessCardVisual();
	void RequestEquipTool(EPSEquippedTool TargetTool);
	void SetFlareEquipped(bool bEquip);
	void SetAccessCardEquipped(bool bEquip);
	void UpdateHeldFlareVisibility();
	void UpdateItemEquipAnimations(float DeltaTime);

	// Input handlers
	void HandleMove(const FInputActionValue& Value);
	void HandleLook(const FInputActionValue& Value);
	void HandlePeekLeftStart();
	void HandlePeekLeftStop();
	void HandlePeekRightStart();
	void HandlePeekRightStop();
	void HandleSprintStart();
	void HandleSprintStop();
	void HandleCrouchToggle();
	void HandleJumpStart();
	void HandleJumpStop();
	void HandleInteractStart();
	void HandleInteractRelease();
	void HandleEquipFlare();
	void HandleEquipTablet();
	void HandleEquipAccessCard();
	void HandleIgniteFlare();
	void HandlePrimaryActionStart();
	void HandleThrowFlareStart();
	void HandleThrowFlareRelease();
	void ExecuteFlareThrow(float LaunchSpeed, float UpwardBoost);
	void ResetFlareThrowState();
	void HandlePickupFlare();

	// Tick helpers
	void UpdateMovementAndStamina(float DeltaTime);
	void UpdateFootstepNoise(float DeltaTime);
	bool IsInMetalCrawlspaceZone() const;
	bool IsInBrokenGlassZone() const;
	bool IsInWetFloorZone() const;
	bool IsInWideHallZone() const;
	void PlaySurfaceAwareFootstep(const FVector& FeetLoc, bool bSprintStep, bool bCrouchStep, float Volume, float Pitch);
	void UpdateFlareState(float DeltaTime);
	void UpdateHeldFlareVFX(float DeltaTime);
	void UpdateFlareTapState(float DeltaTime);
	void UpdateHudNotice(float DeltaTime);
	void UpdateInteractFocus();
	void UpdateDroppedFlareFocus();
	void UpdateCameraFeedback(float DeltaTime);
	void UpdateHeartbeatAudio(float DeltaTime);
	void StopHeldFlareAudio();
	void PruneOldNoisePings();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UCameraComponent> FirstPersonCamera;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UPSVisibilityComponent> VisibilityComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UPSSignalTrackerComponent> SignalTrackerComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USceneComponent> HeldFlarePivot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> HeldFlareMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USceneComponent> HeldFlareTipAnchor;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> HeldFlamePlumePrimary;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> HeldFlamePlumeSecondary;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UPointLightComponent> HeldFlareLight;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USceneComponent> HeldAccessCardPivot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> HeldAccessCardMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UAIPerceptionStimuliSourceComponent> StimuliSource;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> HeldFlareTipMaterial;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> HeldSparkMeshes;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> HeldSparkMaterials;

	static constexpr int32 NumHeldSparks = 5;
	TArray<FVector> HeldSparkPositions;
	TArray<FVector> HeldSparkVelocities;
	TArray<float> HeldSparkAges;
	TArray<float> HeldSparkLifetimes;
	TArray<float> HeldSparkSizes;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> HeldSmokePuffMeshes;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> HeldSmokePuffMaterials;

	static constexpr int32 NumHeldSmokePuffs = 12;
	TArray<float> HeldSmokePuffPhases;
	TArray<FVector2D> HeldSmokePuffDriftDirs;
	TArray<float> HeldSmokePuffAngles;
	TArray<float> HeldSmokePuffSpinRates;
	TArray<float> HeldSmokePuffSizeScales;

	// Programmatically constructed Enhanced Input assets (zero .uasset required)
	UPROPERTY(Transient)
	TObjectPtr<UInputMappingContext> PlayerMappingContext;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> MoveAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> LookAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> SprintAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> CrouchAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> JumpAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> InteractAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> EquipFlareAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> EquipTabletAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> EquipAccessCardAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> PeekLeftAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> PeekRightAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> IgniteFlareAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> PrimaryAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> ThrowFlareAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> PickupFlareAction;

	// Movement tuning
	UPROPERTY(EditDefaultsOnly, Category = "Movement")
	float WalkSpeed = 320.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Movement")
	float SprintSpeed = 600.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Movement")
	float CrouchSpeed = 160.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Movement")
	float StandingCameraHeight = 69.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Movement")
	float CrouchedCameraHeight = 32.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Movement")
	float MaxStamina = 144.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Movement")
	float StaminaDrainRate = 16.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Movement")
	float StaminaRegenRate = 20.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Movement")
	float StaminaRegenDelay = 1.5f;

	// Interaction tuning
	UPROPERTY(EditDefaultsOnly, Category = "Interaction")
	float InteractRange = 250.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Flares")
	float FlarePickupRange = 220.0f;

	// Flare tuning
	UPROPERTY(EditDefaultsOnly, Category = "Flares")
	int32 MaxFlares = 3;

	UPROPERTY(EditDefaultsOnly, Category = "Flares")
	int32 FlareCount = 3;

	UPROPERTY(EditDefaultsOnly, Category = "Flares")
	float FlareIgniteDuration = 0.9f;

	UPROPERTY(EditDefaultsOnly, Category = "Flares")
	float HeldFlareBurnDuration = 60.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Flares")
	float FlareThrowImpulse = 900.0f;

	// Runtime state
	float CurrentStamina = 144.0f;
	float StaminaRegenDelayTimer = 0.0f;
	bool bWantsSprint = false;
	bool bIsSprinting = false;
	bool bStaminaExhausted = false;

	float FootstepTimer = 0.0f;

	bool bIsFlareEquipped = false;
	bool bIsIgnitingFlare = false;
	bool bIsHoldingLitFlare = false;
	float FlareIgniteTimer = 0.0f;
	float HeldFlareRemainingTime = 0.0f;
	float HeldFlareNoiseTimer = 0.0f;
	float HeldFlareFlickerPhase = 0.0f;

	TWeakObjectPtr<AActor> FocusedInteractableActor;
	TWeakObjectPtr<AActor> ActiveDragInteractableActor;
	TWeakObjectPtr<APSFlareActor> FocusedDroppedFlare;
	TWeakObjectPtr<APSAccessCardPickup> FocusedAccessCard;
	bool bIsDraggingInteractable = false;
	FText CurrentInteractPrompt;

	// Access card slot 3 state & unified 0.22s pull-out / put-away tool animations
	bool bHasAccessCard = false;
	bool bIsAccessCardEquipped = false;
	bool bAccessCardMeshLoaded = false;
	float FlareEquipAlpha = 0.0f;
	float AccessCardEquipAlpha = 0.0f;
	EPSEquippedTool PendingEquipTool = EPSEquippedTool::None;

	// HUD notice banner state
	FString HudNoticeText;
	float HudNoticeTimeRemaining = 0.0f;

	// Corner peeking state (Hold Q = Left, Hold E = Right)
	bool bHoldingPeekLeft = false;
	bool bHoldingPeekRight = false;
	float CurrentPeekAlpha = 0.0f;
	float CurrentPeekRoll = 0.0f;
	float CurrentShakeRoll = 0.0f;

	// Audio runtime components
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> HeldFlareAudioComp;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> HeartbeatAudioComp;

	TWeakObjectPtr<APSRaptorCharacter> CachedRaptor;
	float RaptorSearchTimer = 0.0f;
	float CurrentHeartbeatIntensity = 0.0f;

	// Camera feedback & capture jump-scare state
	float CurrentCameraEyeZ = 69.0f;
	float HeadBobPhase = 0.0f;
	FVector CurrentHeadBobOffset = FVector::ZeroVector;

	float CameraShakeIntensity = 0.0f;
	float CameraShakeDuration = 0.0f;
	float CameraShakeTimeRemaining = 0.0f;
	float CameraShakeSeed = 0.0f;
	float LastAppliedCameraRoll = 0.0f;

	bool bIsCapturedJumpScare = false;
	float DefaultCameraFOV = 90.0f;
	float JumpScareCameraFOV = 62.0f;
	TWeakObjectPtr<AActor> CaptureTargetActor;

	// Flare surface-tap runtime state
	UPROPERTY(EditDefaultsOnly, Category = "Tools|FlareTap")
	float FlareTapTraceRange = 180.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Tools|FlareTap")
	float FlareTapSwingDuration = 0.28f;

	UPROPERTY(EditDefaultsOnly, Category = "Tools|FlareTap")
	float TapChainResetDuration = 4.5f;

	UPROPERTY(EditDefaultsOnly, Category = "Tools|FlareTap")
	float TapCueDisplayDuration = 2.0f;

	float FlareTapSwingTimeRemaining = 0.0f;
	int32 TapChainCount = 0;
	float TapChainResetTimer = 0.0f;
	float TapCueTimeRemaining = 0.0f;
	FString TapCueText;

	// Flare throw wind-up, hold-charge, and forward release swing state
	bool bIsChargingFlareThrow = false;
	float FlareThrowHoldTime = 0.0f;
	float FlareThrowSwingTimer = 0.0f;
	float FlareThrowSwingDuration = 0.22f;
	bool bPendingFlareThrowRelease = false;
	float PendingFlareThrowSpeed = 625.0f;
	float PendingFlareThrowUpBoost = 155.0f;
	FVector FlareThrowStartLoc = FVector::ZeroVector;
	FRotator FlareThrowStartRot = FRotator::ZeroRotator;

	TArray<FPSNoiseDebugPing> RecentNoisePings;
};
