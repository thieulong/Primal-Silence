#pragma once

#include "CoreMinimal.h"
#include "PSTypes.generated.h"

namespace PSNoiseTags
{
	inline const FName Footstep(TEXT("Footstep"));
	inline const FName FlareStrike(TEXT("FlareStrike"));
	inline const FName FlareActive(TEXT("FlareActive"));
	inline const FName FlareBoxBreak(TEXT("FlareBoxBreak"));
	inline const FName DoorDrag(TEXT("DoorDrag"));
	inline const FName DoorSlam(TEXT("DoorSlam"));
	inline const FName BreakerReset(TEXT("BreakerReset"));
	inline const FName ExtractionGrind(TEXT("ExtractionGrind"));
	inline const FName SurfaceTap(TEXT("SurfaceTap"));
	inline const FName FlareDrop(TEXT("FlareDrop"));
}

UENUM(BlueprintType)
enum class EPSMissionStage : uint8
{
	ReachEscapeDoor			UMETA(DisplayName = "Reach Escape Door"),
	FindAccessCard			UMETA(DisplayName = "Find Access Card"),
	ReturnWithAccessCard	UMETA(DisplayName = "Return With Access Card"),
	Escaped					UMETA(DisplayName = "Escaped")
};

UENUM(BlueprintType)
enum class EPSRaptorState : uint8
{
	Patrol				UMETA(DisplayName = "Patrol"),
	Investigate			UMETA(DisplayName = "Investigate"),
	SuspiciousLockOn	UMETA(DisplayName = "Suspicious Lock-On"),
	StalkAmbush			UMETA(DisplayName = "Stalk Ambush"),
	Chase				UMETA(DisplayName = "Chase"),
	Search				UMETA(DisplayName = "Search"),
	SneakAttack			UMETA(DisplayName = "Sneak Attack")
};

UENUM(BlueprintType)
enum class EPSMatchState : uint8
{
	Playing		UMETA(DisplayName = "Playing"),
	Captured	UMETA(DisplayName = "Captured"),
	Extracted	UMETA(DisplayName = "Extracted")
};

USTRUCT(BlueprintType)
struct PRIMALSILENCE_API FPSNoiseDebugPing
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Noise")
	FVector Location = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Noise")
	FName Tag = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Noise")
	float Loudness = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Noise")
	float Timestamp = 0.0f;
};

USTRUCT(BlueprintType)
struct PRIMALSILENCE_API FPSPlayerStealthSnapshot
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stealth")
	float IlluminationScore = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stealth")
	bool bIsCrouched = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stealth")
	bool bIsHidden = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stealth")
	bool bEnteredHideUnseen = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stealth")
	float RecentMouseDelta = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stealth")
	float MoveSpeed = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stealth")
	bool bIsPeeking = false;
};
