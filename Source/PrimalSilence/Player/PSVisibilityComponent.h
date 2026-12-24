#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Core/PSTypes.h"
#include "PSVisibilityComponent.generated.h"

UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent))
class PRIMALSILENCE_API UPSVisibilityComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UPSVisibilityComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadWrite, Category = "Stealth")
	bool bIsHidden = false;

	UPROPERTY(VisibleAnywhere, BlueprintReadWrite, Category = "Stealth")
	bool bEnteredHideUnseen = false;

	UFUNCTION(BlueprintCallable, Category = "Stealth")
	void SetHiddenState(bool bInIsHidden, bool bInEnteredUnseen);

	UFUNCTION(BlueprintCallable, Category = "Stealth")
	void SetIsHidden(bool bInIsHidden);

	UFUNCTION(BlueprintCallable, Category = "Stealth")
	void SetEnteredHideUnseen(bool bInEnteredUnseen);

	UFUNCTION(BlueprintPure, Category = "Stealth")
	bool IsHidden() const { return bIsHidden; }

	UFUNCTION(BlueprintPure, Category = "Stealth")
	bool EnteredHideUnseen() const { return bEnteredHideUnseen; }

	UFUNCTION(BlueprintPure, Category = "Stealth")
	float GetIlluminationScore() const { return CachedIlluminationScore; }

	UFUNCTION(BlueprintPure, Category = "Stealth")
	float GetRecentMouseDelta() const { return RecentMouseDelta; }

	UFUNCTION(BlueprintPure, Category = "Stealth")
	FPSPlayerStealthSnapshot GetStealthSnapshot() const;

	void NotifyMouseLookInput(float DeltaX, float DeltaY);

protected:
	float ComputeEnvironmentLightContribution() const;
	void UpdateIlluminationScore();

	UPROPERTY(EditDefaultsOnly, Category = "Stealth")
	float BaseAmbientIllumination = 0.15f;

	UPROPERTY(EditDefaultsOnly, Category = "Stealth")
	float HeldFlareIlluminationBonus = 0.85f;

	UPROPERTY(EditDefaultsOnly, Category = "Stealth")
	float CrouchIlluminationPenalty = 0.20f;

	UPROPERTY(EditDefaultsOnly, Category = "Stealth")
	float HiddenIlluminationPenalty = 0.40f;

	UPROPERTY(EditDefaultsOnly, Category = "Stealth")
	float LightScanInterval = 0.15f;

	UPROPERTY(EditDefaultsOnly, Category = "Stealth")
	float MouseDeltaDecaySpeed = 8.0f;

	float CachedIlluminationScore = 0.15f;
	float CachedEnvLightScore = 0.0f;
	float LightScanTimer = 0.0f;
	float RecentMouseDelta = 0.0f;
};
