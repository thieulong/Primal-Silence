#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "Perception/AIPerceptionTypes.h"
#include "Core/PSTypes.h"
#include "PSRaptorAIController.generated.h"

class UAIPerceptionComponent;
class UAISenseConfig_Sight;
class UAISenseConfig_Hearing;
class APSPatrolWaypoint;
class APSRaptorCharacter;
class APSHidingSpot;
class APSLabDoor;
class APSMouseDragDoor;
class APSSlamDoor;
class APSSlidingGlassDoor;
class APSFlareActor;

UCLASS()
class PRIMALSILENCE_API APSRaptorAIController : public AAIController
{
	GENERATED_BODY()

public:
	APSRaptorAIController();

	virtual void OnPossess(APawn* InPawn) override;
	virtual void Tick(float DeltaTime) override;

	UFUNCTION(BlueprintPure, Category = "Raptor|AI")
	EPSRaptorState GetCurrentState() const { return CurrentState; }

	UFUNCTION(BlueprintPure, Category = "Raptor|AI")
	bool HasVisualOnPlayer() const { return bCurrentlySeesPlayer; }

	UFUNCTION(BlueprintPure, Category = "Raptor|AI")
	AActor* GetTargetPlayer() const { return TrackedPlayer.Get(); }

	UFUNCTION(BlueprintPure, Category = "Raptor|AI")
	bool IsChaseTelegraphing() const { return ChaseTelegraphTimer > 0.f; }

	UFUNCTION(BlueprintPure, Category = "Raptor|AI")
	bool IsInspectingFlare() const { return bIsInspectingFlare; }

	/** Returns a concise live AI sub-status / timer string for the Tab debug overlay. */
	UFUNCTION(BlueprintPure, Category = "Raptor|AI")
	FString GetAIDebugSubStatus() const;

	/** Returns a concise uppercase status/sub-state string for the [H] Dino Status HUD. */
	UFUNCTION(BlueprintPure, Category = "Raptor|AI")
	FString GetDinoStatusSubState() const;

	UFUNCTION(BlueprintPure, Category = "Raptor|AI")
	bool IsBentDownCamping() const { return bIsBentDownCamping; }

	UFUNCTION(BlueprintPure, Category = "Raptor|AI")
	bool IsStaringDownPlayer() const { return bIsStaringDownPlayer; }

	UFUNCTION(BlueprintPure, Category = "Raptor|AI")
	float GetCampOrStareRemainingTime() const;

	UFUNCTION(BlueprintPure, Category = "Raptor|AI")
	bool HeardPlayerRecently(FString& OutTag, float& OutAgeSeconds) const;

	UFUNCTION(BlueprintPure, Category = "Raptor|AI")
	bool IsChasingPlayer() const { return CurrentState == EPSRaptorState::Chase; }

	UFUNCTION(BlueprintPure, Category = "Raptor|AI")
	FVector GetCurrentTargetOrLastKnownLocation() const;

	/** Pauses/resumes the Sector B AI loop so L_DinoGym_Showcase can drive the Indoraptor directly. */
	UFUNCTION(BlueprintCallable, Category = "Raptor|AI")
	void SetShowcasePaused(bool bPaused);

	UFUNCTION(BlueprintPure, Category = "Raptor|AI")
	bool IsShowcasePaused() const { return bShowcasePaused; }

	/** Returns true if sight between Start and End passes through at most 1 glass layer and 0 solid walls. */
	bool HasSightThroughMaxOneGlassLayer(const FVector& Start, const FVector& End, const AActor* IgnoreA = nullptr, const AActor* IgnoreB = nullptr) const;

	/** True when player is looking directly at the charging raptor during Chase (+50% gaze-boosted speed). */
	bool bIsGazeBoostedChase = false;

	/** Returns true when the raptor is inside the player's camera cone (dot >= 0.64) with unobstructed ECC_Visibility LOS. */
	bool IsPlayerLookingDirectlyAtRaptor(const APSRaptorCharacter* Raptor, const AActor* PlayerActor) const;
	void NotifyFlareFlinch(const FVector& FlareLocation);

	/** Forces a state transition with cleanup and entry logic. */
	void TransitionToState(EPSRaptorState NewState);

protected:
	UFUNCTION()
	void HandleTargetPerceptionUpdated(AActor* Actor, FAIStimulus Stimulus);

	void HandleSightStimulus(AActor* Actor, const FAIStimulus& Stimulus);
	void HandleHearingStimulus(AActor* Actor, const FAIStimulus& Stimulus);

	void CachePatrolWaypoints();
	void RelocateToRandomSafeSpawn();
	bool IsWaypointInZone1OrAirlock(const APSPatrolWaypoint* Waypoint) const;
	APSPatrolWaypoint* PickNextPatrolWaypoint();
	APSPatrolWaypoint* PickDistantZonePatrolWaypoint(const FVector& AvoidLocation, float MinDist2D = 2500.f, bool bPreferOppositeFromPlayer = false);
	void LeaveToDistantZonePatrol(const FVector& AvoidLocation, float MinDist2D = 2500.f, float OverrideSpeed = -1.f, bool bPreferOppositeFromPlayer = false);
	void AdvancePatrolWaypoint(bool bKeepCurrentBurstSpeed = false);
	void ApplyOrganicPatrolSpeed(bool bForceTrotBurst = false);
	void StartPatrolLookAroundPause();
	void StartPatrolCornerCamp(APSRaptorCharacter* Raptor);
	void TickStareDown(float DeltaTime, APSRaptorCharacter* Raptor);
	void RecordVisitedWaypoint(int32 WaypointIdx);
	bool IsZone1AntiCampActive() const;
	bool IsWaypointRestrictedByAntiCamp(const APSPatrolWaypoint* Waypoint) const;

	void TickPatrol(float DeltaTime);
	void TickInvestigate(float DeltaTime);
	void TickSuspiciousLockOn(float DeltaTime);
	void TickStalkAmbush(float DeltaTime);
	void TickChase(float DeltaTime);
	void TickSearch(float DeltaTime);
	void TickSneakAttack(float DeltaTime);

	void OnPlayerSpotted(AActor* Player, const FPSPlayerStealthSnapshot& Snapshot, float Dist, AActor* BlockingGlassActor, const FVector& GlassHitLocation);
	bool IsPlayerLookingAtRaptor(const AActor* PlayerActor, float HalfConeDeg = 40.f) const;
	bool IsGlassBarrierHit(const FHitResult& Hit) const;
	bool HasSightThroughMaxOneGlassLayerInternal(
		const FVector& Start,
		const FVector& End,
		const AActor* IgnoreA,
		const AActor* IgnoreB,
		AActor*& OutFirstGlassActor,
		FVector& OutFirstGlassHitLoc) const;

	bool QueryPlayerStealth(AActor* PlayerActor, FPSPlayerStealthSnapshot& OutSnapshot) const;
	bool EvaluateSightDetection(
		AActor* PlayerActor,
		const FPSPlayerStealthSnapshot& Snapshot,
		float& OutDistance,
		AActor*& OutBlockingGlassActor,
		FVector& OutGlassHitLocation) const;
	void CheckNearbyFlares();
	bool TryDistractByFlare(APSFlareActor* Flare, const FVector& FallbackLocation = FVector::ZeroVector);
	void BeginFlareDistraction(APSFlareActor* Flare, const FVector& FallbackLocation = FVector::ZeroVector);
	void TickFlareDistraction(float DeltaTime, APSRaptorCharacter* Raptor);
	bool IsLocationFromIgnoredFlare(const FVector& Location, float Tolerance = 260.f) const;
	void CheckAndPushNearbyDoors(float DeltaTime);
	void UpdateAmbientHorrorCues(float DeltaTime, APSRaptorCharacter* Raptor);
	bool CheckBlockingSlamDoor(float DeltaTime);
	bool TickGlassBarrierReroute(APSRaptorCharacter* Raptor, AActor* Player, float DeltaTime);
	void BeginGlassBarrierTest(APSRaptorCharacter* Raptor, AActor* Player, AActor* InGlassActor, const FVector& InGlassHitLoc);
	void ResetGlassBarrierState();
	APSHidingSpot* FindNearbyHidingSpot(const FVector& Center, float Radius) const;
	APSHidingSpot* FindPlayerCurrentHidingSpot(const AActor* PlayerActor) const;
	void FaceLocationSmooth(const FVector& TargetLocation, float DeltaTime, float InterpSpeed = 6.f);
	EPathFollowingRequestResult::Type MoveToLocationSafe(const FVector& DestLocation, float AcceptanceRadius = 65.f);
	EPathFollowingRequestResult::Type MoveToActorSafe(AActor* GoalActor, float AcceptanceRadius = 65.f);
	bool ShouldEnterSuspiciousLockOn(const FPSPlayerStealthSnapshot& Snapshot, float Distance) const;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Raptor|Perception")
	TObjectPtr<UAIPerceptionComponent> RaptorPerception;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Raptor|Perception")
	TObjectPtr<UAISenseConfig_Sight> SightConfig;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Raptor|Perception")
	TObjectPtr<UAISenseConfig_Hearing> HearingConfig;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Raptor|State")
	EPSRaptorState CurrentState = EPSRaptorState::Patrol;

	UPROPERTY()
	TArray<TObjectPtr<APSPatrolWaypoint>> PatrolWaypoints;

	int32 CurrentWaypointIndex = INDEX_NONE;
	TArray<int32> RecentWaypointIndices;
	bool bHasAppliedRandomSafeSpawn = false;

	// Organic Patrol state tracking
	bool bIsPatrolPausing = false;
	float PatrolPauseTimer = 0.f;
	float PatrolPauseDuration = 0.f;
	float PatrolHeadScanFreq = 2.0f;
	float PatrolHeadScanAmp = 36.f;
	float PatrolHeadScanDir = 1.f;
	float PatrolHeadTiltDeg = 0.f;
	float PatrolIdleRetryTimer = 0.f;
	float PatrolStuckTimer = 0.f;
	bool bPatrolCrouchStalking = false;
	float PatrolCurrentSpeed = 182.f;
	float PatrolTrotBurstRemaining = 0.f;
	float PatrolNextBurstCheckTimer = 5.f;
	float PatrolStandUpScanTimer = 18.f;
	bool bPatrolStandingUpScan = false;
	int32 ForcedPatrolWaypointIndex = INDEX_NONE;
	float ForcedPatrolOverrideSpeed = -1.f;
	bool bLeavingToDistantZone = false;
	float PatrolAmbientRoarTimer = 28.f;
	float DoorTraversalCheckTimer = 0.f;

	TWeakObjectPtr<AActor> TrackedPlayer;
	FVector LastKnownPlayerLocation = FVector::ZeroVector;
	FVector LastKnownPlayerVelocity = FVector::ZeroVector;
	FVector LastNoiseLocation = FVector::ZeroVector;
	FName LastNoiseTag = NAME_None;
	float LastPlayerHeardTime = -100.f;
	FString LastPlayerHeardTag;

	bool bCurrentlySeesPlayer = false;
	bool bSawPlayerEnterHide = false;
	TWeakObjectPtr<APSHidingSpot> KnownPlayerHidingSpot;

	float StateElapsedTime = 0.f;

	// Investigate state tracking
	bool bReachedInvestigatePoint = false;
	bool bDidDoubleBack = false;
	bool bInvestigateFastSprint = false;
	float InvestigateScanTimer = 0.f;
	float InvestigateScanDuration = 2.5f;
	FVector InvestigateOriginLocation = FVector::ZeroVector;

	// SuspiciousLockOn (Darkness Curious) state tracking
	float LockOnTimer = 0.f;
	int32 LockOnStepsTaken = 0;
	FVector LockOnPlayerAnchorPos = FVector::ZeroVector;
	float SuspiciousDismissCooldown = 0.f;
	bool bCuriousApproachPhase = false;
	float CuriousApproachLostSightTimer = 0.f;
	float CuriousApproachRepathTimer = 0.f;

	// Flare distraction state (70% chance on any thrown flare within 1400 cm or FlareDrop/FlareActive noise: 5-10s Curious inspection completely ignoring player)
	TSet<TWeakObjectPtr<APSFlareActor>> IgnoredFlares;
	TWeakObjectPtr<APSFlareActor> ActiveDistractionFlare;
	bool bIsInspectingFlare = false;
	bool bReachedDistractionFlare = false;
	float FlareDistractionTimer = 0.f;
	float FlareDistractionDuration = 7.5f;
	float FlareMoveTimeout = 0.f;
	float FlareCircleStepTimer = 0.f;
	bool bFlareDisappointedShakeTriggered = false;
	FVector ActiveFlareLocation = FVector::ZeroVector;
	bool bUseFlareSearchCenter = false;
	float FlarePostSearchRadius = 1000.f;

	// StalkAmbush / Bent-Down Silent Camp state tracking
	FVector AmbushLocation = FVector::ZeroVector;
	bool bReachedAmbushSpot = false;
	bool bIsBentDownCamping = false;
	bool bPendingBentDownCamp = false;
	bool bPostSearchBendDownCamp = false;
	bool bPendingPostSearchCamp = false;
	bool bUnseenPatrolAmbushCamp = false;
	bool bPendingUnseenAmbushCamp = false;
	bool bNearbyHidingAmbushCamp = false;
	bool bPendingNearbyHidingCamp = false;
	float NearbyHidingAmbushCooldown = 0.f;
	float AmbushCampDuration = 25.0f;
	float AmbushCampElapsed = 0.f;
	float AmbushLostSightTimer = 0.f;

	// Patrol 60% corner/entrance bent-down camping (10s hold, 18-25s cooldown)
	bool bPatrolCornerCamp = false;
	float PatrolCornerCampTimer = 0.f;
	float PatrolCornerCampCooldown = 0.f;
	FVector PatrolCornerCampLookTarget = FVector::ZeroVector;

	// 3-5s terrifying Stare-Down sub-state when spotting player while bent-down camping
	bool bIsStaringDownPlayer = false;
	float StareDownTimer = 0.f;
	float StareDownDuration = 0.f;
	float StareDownGrowlCooldown = 0.f;

	// Search state tracking (20-40s slow local patrol investigation)
	TArray<FVector> SearchSweepPoints;
	int32 CurrentSearchPointIdx = 0;
	float SearchPointPauseTimer = 0.f;
	float SearchDuration = 30.f;
	bool bCheckingHidingSpot = false;
	bool bSearchStandingUpScan = false;

	// Chase state tracking
	float ChaseTelegraphTimer = 0.f;
	bool bSkipNextChaseTelegraph = false;
	float LostSightTimer = 0.f;
	int32 ChaseLostSightCount = 0;
	float ChaseContinuousSightTime = 0.f;
	bool bPrevChaseSawPlayer = false;
	float ChaseRepathTimer = 0.f;
	bool bChaseMoveFailed = false;
	TWeakObjectPtr<APSSlamDoor> ActiveBlockingDoor;
	float DoorRamElapsed = 0.f;

	// Glass-door / observation-glass barrier test & smart flank reroute
	enum class EGlassBarrierPhase : uint8
	{
		None,
		ApproachingGlass,
		TestingGlass,
		ReroutingAround
	};
	EGlassBarrierPhase GlassBarrierPhase = EGlassBarrierPhase::None;
	TWeakObjectPtr<AActor> GlassBarrierActor;
	FVector GlassApproachPoint = FVector::ZeroVector;
	FVector GlassImpactPoint = FVector::ZeroVector;
	FVector GlassWindUpPoint = FVector::ZeroVector;
	FVector GlassImpactStopPoint = FVector::ZeroVector;
	FVector GlassRecoilPoint = FVector::ZeroVector;
	FVector RememberedFlankLocation = FVector::ZeroVector;
	float GlassTestTimer = 0.f;
	float GlassTestDuration = 1.80f;
	bool bGlassChargeImpactPlayed = false;
	bool bGlassDisappointedShakeTriggered = false;
	float GlassRerouteElapsed = 0.f;
	float GlassRerouteRepathTimer = 0.f;
	float GlassBarrierCooldownTimer = 0.f;

	// SneakAttack state tracking
	float SneakRepathTimer = 0.f;
	float SneakLostSightTimer = 0.f;

	// Sensitive behind-hearing proximity check
	float BehindMovementCheckTimer = 0.f;

	// Showcase Gym pause flag
	bool bShowcasePaused = false;

	// Run / anti-spawn-camp tracking
	float RunElapsedTime = 0.f;
	bool bZone1GraceBroken = false;

	// Tuning parameters
	UPROPERTY(EditDefaultsOnly, Category = "Raptor|Tuning")
	float SightMaxRange = 6500.f;

	UPROPERTY(EditDefaultsOnly, Category = "Raptor|Tuning")
	float SightHalfAngleDeg = 110.f; // 220 deg total FOV (front, left, right — NOT directly behind)

	UPROPERTY(EditDefaultsOnly, Category = "Raptor|Tuning")
	float ChaseTelegraphDuration = 0.35f;

	UPROPERTY(EditDefaultsOnly, Category = "Raptor|Tuning")
	float SensitiveBehindHearingRange = 1000.f;

	UPROPERTY(EditDefaultsOnly, Category = "Raptor|Tuning")
	float LoudNoiseHearingRange = 2000.f;

	UPROPERTY(EditDefaultsOnly, Category = "Raptor|Tuning")
	float CrouchSilentLoudnessThreshold = 0.22f;

	UPROPERTY(EditDefaultsOnly, Category = "Raptor|Tuning")
	float ImmediateChaseRange = 1400.f;

	UPROPERTY(EditDefaultsOnly, Category = "Raptor|Tuning")
	float AmbushMaxRange = 2400.f;

	UPROPERTY(EditDefaultsOnly, Category = "Raptor|Tuning")
	float SneakAttackMinRange = 1000.f;

	UPROPERTY(EditDefaultsOnly, Category = "Raptor|Tuning")
	float SneakAttackMaxRange = 2400.f;

	UPROPERTY(EditDefaultsOnly, Category = "Raptor|Tuning")
	float SneakAttackSpeed = 315.f;

	UPROPERTY(EditDefaultsOnly, Category = "Raptor|Tuning")
	float AmbushLockOnDuration = 2.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Raptor|Tuning")
	float PointBlankChaseRange = 450.f;

	UPROPERTY(EditDefaultsOnly, Category = "Raptor|Tuning")
	float SneakAmbushTriggerRange = 280.f;

	UPROPERTY(EditDefaultsOnly, Category = "Raptor|Tuning")
	float SneakCaughtLookingRange = 550.f;

	UPROPERTY(EditDefaultsOnly, Category = "Raptor|Tuning")
	float PlayerViewHalfConeDeg = 62.f;

	UPROPERTY(EditDefaultsOnly, Category = "Raptor|Tuning")
	float DoorPushCheckRadius = 240.f;

	UPROPERTY(EditDefaultsOnly, Category = "Raptor|Tuning")
	float DoorPushCheckInterval = 0.2f;

	UPROPERTY(EditDefaultsOnly, Category = "Raptor|Tuning")
	float Zone1GraceDuration = 15.f;

	UPROPERTY(EditDefaultsOnly, Category = "Raptor|Tuning")
	float Zone1MaxX = 1800.f;

	UPROPERTY(EditDefaultsOnly, Category = "Raptor|Tuning")
	float HearingMaxRange = 4000.f;

	UPROPERTY(EditDefaultsOnly, Category = "Raptor|Tuning")
	float SurfaceTapHearingRange = 4000.f;

	UPROPERTY(EditDefaultsOnly, Category = "Raptor|Tuning")
	float NearbyDoorHearingRange = 2000.f;

	UPROPERTY(EditDefaultsOnly, Category = "Raptor|Tuning")
	float LockOnDoorEscalateRange = 900.f;

	UPROPERTY(EditDefaultsOnly, Category = "Raptor|Tuning")
	float DarkIlluminationThreshold = 0.45f;

	UPROPERTY(EditDefaultsOnly, Category = "Raptor|Tuning")
	float DeepShadowIlluminationThreshold = 0.25f;

	UPROPERTY(EditDefaultsOnly, Category = "Raptor|Tuning")
	float LockOnMinDistance = 500.f;

	UPROPERTY(EditDefaultsOnly, Category = "Raptor|Tuning")
	float LockOnDuration = 10.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Raptor|Tuning")
	float CuriousDismissCooldownDuration = 8.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Raptor|Tuning")
	float PeekingMaxDetectRange = 1000.f;

	UPROPERTY(EditDefaultsOnly, Category = "Raptor|Tuning")
	float SurfaceTapSprintSpeed = 506.f;

	UPROPERTY(EditDefaultsOnly, Category = "Raptor|Tuning")
	float FlareDistractDetectRange = 1400.f;

	UPROPERTY(EditDefaultsOnly, Category = "Raptor|Tuning")
	float FlareDistractChance = 0.70f;

	UPROPERTY(EditDefaultsOnly, Category = "Raptor|Tuning")
	float FlareInspectMinDuration = 5.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Raptor|Tuning")
	float FlareInspectMaxDuration = 10.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Raptor|Tuning")
	float NearbyHidingAmbushRange = 750.f;

	UPROPERTY(EditDefaultsOnly, Category = "Raptor|Tuning")
	float StillnessMaxMoveSpeed = 25.f;

	UPROPERTY(EditDefaultsOnly, Category = "Raptor|Tuning")
	float LostSightDuration = 7.5f;

	UPROPERTY(EditDefaultsOnly, Category = "Raptor|Tuning")
	float ChaseUnreachableTimeout = 18.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Raptor|Tuning")
	float StillnessMaxMouseDelta = 1.5f;

	UPROPERTY(EditDefaultsOnly, Category = "Raptor|Tuning")
	float FlareFlinchRange = 600.f;

	UPROPERTY(EditDefaultsOnly, Category = "Raptor|Tuning")
	float SearchHidingSpotRadius = 900.f;

	UPROPERTY(EditDefaultsOnly, Category = "Raptor|Tuning")
	float SafeSpawnMinDistFromPlayer = 7000.f;

	UPROPERTY(EditDefaultsOnly, Category = "Raptor|Tuning")
	float PatrolMoveRetryInterval = 0.25f;

	UPROPERTY(EditDefaultsOnly, Category = "Raptor|Tuning")
	float PatrolPauseChance = 0.35f;

	UPROPERTY(EditDefaultsOnly, Category = "Raptor|Tuning")
	float PatrolCornerCampChance = 0.60f;

	UPROPERTY(EditDefaultsOnly, Category = "Raptor|Tuning")
	float PatrolCornerCampDuration = 10.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Raptor|Tuning")
	float StareDownPointBlankRange = 280.f;

	UPROPERTY(EditDefaultsOnly, Category = "Raptor|Tuning")
	float PatrolMinSpeed = 182.f;

	UPROPERTY(EditDefaultsOnly, Category = "Raptor|Tuning")
	float PatrolMaxSpeed = 557.f;

	UPROPERTY(EditDefaultsOnly, Category = "Raptor|Tuning")
	float PatrolCrouchStalkChance = 0.25f;

	UPROPERTY(EditDefaultsOnly, Category = "Raptor|Tuning")
	float PatrolStuckSpeedThreshold = 15.f;

	UPROPERTY(EditDefaultsOnly, Category = "Raptor|Tuning")
	float PatrolStuckTimeout = 1.5f;

	UPROPERTY(EditDefaultsOnly, Category = "Raptor|Tuning")
	float ChaseRepathInterval = 0.4f;
};
