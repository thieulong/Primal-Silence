#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PSBrokenGlassTrap.generated.h"

class APSPlayerCharacter;
class UBoxComponent;
class UInstancedStaticMeshComponent;
class UPrimitiveComponent;

/**
 * Environmental sound trap: shattered containment glass cluster on the floor.
 * - Visible jagged glass shards (ContainmentGlass, NoCollision) so attentive players can spot & avoid or creep across.
 * - If a player moves through the zone faster than SpeedThreshold (95 cm/s), plays a sharp glass-crunch 3D sound
 *   and reports a medium-radius AI hearing event (Loudness 0.65, MaxRange 1800 cm) that draws the Indoraptor.
 */
UCLASS()
class PRIMALSILENCE_API APSBrokenGlassTrap : public AActor
{
	GENERATED_BODY()

public:
	APSBrokenGlassTrap();

	virtual void Tick(float DeltaTime) override;

	UFUNCTION(BlueprintCallable, Category = "GlassTrap")
	void ConfigureTrapExtent(const FVector& NewHalfExtent, int32 NewShardCount = 16);

	/** Horizontal player speed (cm/s) above which stepping on glass triggers a crunch. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GlassTrap")
	float SpeedThreshold = 95.0f;

	/** Minimum seconds between glass crunch audio & AI noise triggers. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GlassTrap")
	float CrunchCooldown = 0.65f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GlassTrap|Noise")
	float NoiseLoudness = 0.65f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GlassTrap|Noise")
	float NoiseMaxRange = 1800.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GlassTrap|Audio")
	float CrunchAudioVolume = 0.45f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GlassTrap|Visuals")
	int32 ShardCount = 16;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GlassTrap|Visuals")
	FVector TrapHalfExtent = FVector(170.0f, 170.0f, 90.0f);

protected:
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;

	UFUNCTION()
	void HandleTriggerBeginOverlap(
		UPrimitiveComponent* OverlappedComponent,
		AActor* OtherActor,
		UPrimitiveComponent* OtherComp,
		int32 OtherBodyIndex,
		bool bFromSweep,
		const FHitResult& SweepResult);

	UFUNCTION()
	void HandleTriggerEndOverlap(
		UPrimitiveComponent* OverlappedComponent,
		AActor* OtherActor,
		UPrimitiveComponent* OtherComp,
		int32 OtherBodyIndex);

	void RebuildShardCluster();
	void ApplyGlassMaterial();
	void TryTriggerGlassCrunch(APSPlayerCharacter* PlayerChar);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USceneComponent> SceneRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UBoxComponent> GlassTriggerBox;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UInstancedStaticMeshComponent> GlassShardISM;

private:
	TWeakObjectPtr<APSPlayerCharacter> OverlappingPlayer;
	float LastCrunchTime = -10.0f;
};
