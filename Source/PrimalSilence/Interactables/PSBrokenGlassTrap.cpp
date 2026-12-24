#include "Interactables/PSBrokenGlassTrap.h"

#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Core/PSAudioHelper.h"
#include "Core/PSMaterialHelper.h"
#include "Core/PSTypes.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Perception/AISense_Hearing.h"
#include "Player/PSPlayerCharacter.h"
#include "UObject/ConstructorHelpers.h"

APSBrokenGlassTrap::APSBrokenGlassTrap()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);

	GlassTriggerBox = CreateDefaultSubobject<UBoxComponent>(TEXT("GlassTriggerBox"));
	GlassTriggerBox->SetupAttachment(SceneRoot);
	GlassTriggerBox->SetRelativeLocation(FVector(0.0f, 0.0f, TrapHalfExtent.Z));
	GlassTriggerBox->SetBoxExtent(TrapHalfExtent);
	GlassTriggerBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	GlassTriggerBox->SetCollisionObjectType(ECC_WorldDynamic);
	GlassTriggerBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	GlassTriggerBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	GlassTriggerBox->SetGenerateOverlapEvents(true);
	GlassTriggerBox->SetCanEverAffectNavigation(false);

	GlassShardISM = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("GlassShardISM"));
	GlassShardISM->SetupAttachment(SceneRoot);
	GlassShardISM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GlassShardISM->SetCastShadow(false);
	GlassShardISM->SetCanEverAffectNavigation(false);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMeshAsset(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (CubeMeshAsset.Succeeded())
	{
		GlassShardISM->SetStaticMesh(CubeMeshAsset.Object);
	}
}

void APSBrokenGlassTrap::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	if (GlassTriggerBox)
	{
		GlassTriggerBox->SetRelativeLocation(FVector(0.0f, 0.0f, TrapHalfExtent.Z));
		GlassTriggerBox->SetBoxExtent(TrapHalfExtent);
	}

	RebuildShardCluster();
	ApplyGlassMaterial();
}

void APSBrokenGlassTrap::BeginPlay()
{
	Super::BeginPlay();

	if (GlassTriggerBox)
	{
		GlassTriggerBox->OnComponentBeginOverlap.AddDynamic(this, &APSBrokenGlassTrap::HandleTriggerBeginOverlap);
		GlassTriggerBox->OnComponentEndOverlap.AddDynamic(this, &APSBrokenGlassTrap::HandleTriggerEndOverlap);
	}

	if (GlassShardISM && GlassShardISM->GetInstanceCount() == 0)
	{
		RebuildShardCluster();
	}
	ApplyGlassMaterial();
}

void APSBrokenGlassTrap::ConfigureTrapExtent(const FVector& NewHalfExtent, int32 NewShardCount)
{
	TrapHalfExtent = NewHalfExtent;
	ShardCount = FMath::Max(6, NewShardCount);

	if (GlassTriggerBox)
	{
		GlassTriggerBox->SetRelativeLocation(FVector(0.0f, 0.0f, TrapHalfExtent.Z));
		GlassTriggerBox->SetBoxExtent(TrapHalfExtent);
	}

	RebuildShardCluster();
	ApplyGlassMaterial();
}

void APSBrokenGlassTrap::ApplyGlassMaterial()
{
	if (!GlassShardISM)
	{
		return;
	}

	if (UMaterialInstanceDynamic* ShardMat = UPSMaterialHelper::CreateDynamicMaterial(this, PSMaterialPaths::ContainmentGlass, FLinearColor(0.11f, 0.13f, 0.15f, 1.0f), 0.0f))
	{
		GlassShardISM->SetMaterial(0, ShardMat);
	}
}

void APSBrokenGlassTrap::RebuildShardCluster()
{
	if (!GlassShardISM)
	{
		return;
	}

	GlassShardISM->ClearInstances();

	const FVector Loc = GetActorLocation();
	const int32 Seed = HashCombine(GetTypeHash(FMath::RoundToInt(Loc.X)), GetTypeHash(FMath::RoundToInt(Loc.Y))) ^ 0x51A7D9;
	FRandomStream Rng(Seed);

	const float SpreadX = FMath::Max(40.0f, TrapHalfExtent.X * 0.85f);
	const float SpreadY = FMath::Max(40.0f, TrapHalfExtent.Y * 0.85f);

	for (int32 i = 0; i < ShardCount; ++i)
	{
		const float PosX = Rng.FRandRange(-SpreadX, SpreadX);
		const float PosY = Rng.FRandRange(-SpreadY, SpreadY);
		const float LenX = Rng.FRandRange(18.0f, 54.0f);
		const float WidY = Rng.FRandRange(8.0f, 26.0f);
		const float ThickZ = Rng.FRandRange(2.0f, 4.5f);
		const float Yaw = Rng.FRandRange(0.0f, 360.0f);
		const float Pitch = Rng.FRandRange(-5.0f, 5.0f);
		const float Roll = Rng.FRandRange(-5.0f, 5.0f);

		const FTransform ShardTransform(
			FRotator(Pitch, Yaw, Roll),
			FVector(PosX, PosY, 1.6f + (ThickZ * 0.5f)),
			FVector(LenX / 100.0f, WidY / 100.0f, ThickZ / 100.0f));
		GlassShardISM->AddInstance(ShardTransform);
	}
}

void APSBrokenGlassTrap::HandleTriggerBeginOverlap(
	UPrimitiveComponent* OverlappedComponent,
	AActor* OtherActor,
	UPrimitiveComponent* OtherComp,
	int32 OtherBodyIndex,
	bool bFromSweep,
	const FHitResult& SweepResult)
{
	if (APSPlayerCharacter* PlayerChar = Cast<APSPlayerCharacter>(OtherActor))
	{
		OverlappingPlayer = PlayerChar;
		SetActorTickEnabled(true);
		TryTriggerGlassCrunch(PlayerChar);
	}
}

void APSBrokenGlassTrap::HandleTriggerEndOverlap(
	UPrimitiveComponent* OverlappedComponent,
	AActor* OtherActor,
	UPrimitiveComponent* OtherComp,
	int32 OtherBodyIndex)
{
	if (OtherActor == OverlappingPlayer.Get())
	{
		OverlappingPlayer.Reset();
		SetActorTickEnabled(false);
	}
}

void APSBrokenGlassTrap::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	APSPlayerCharacter* PlayerChar = OverlappingPlayer.Get();
	if (!PlayerChar)
	{
		SetActorTickEnabled(false);
		return;
	}

	TryTriggerGlassCrunch(PlayerChar);
}

void APSBrokenGlassTrap::TryTriggerGlassCrunch(APSPlayerCharacter* PlayerChar)
{
	if (!PlayerChar)
	{
		return;
	}

	const float HorizontalSpeed = PlayerChar->GetVelocity().Size2D();
	if (HorizontalSpeed <= SpeedThreshold)
	{
		return;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const float Now = World->GetTimeSeconds();
	if (Now - LastCrunchTime < CrunchCooldown)
	{
		return;
	}

	LastCrunchTime = Now;

	const FVector CrunchLocation = PlayerChar->GetActorLocation() - FVector(0.0f, 0.0f, 75.0f);

	// Sharp glass-crunch 3D sound (high pitch jitter 1.50-1.75)
	UPSAudioHelper::PlaySpatialSound(
		World,
		PSAudioPaths::SFX_Glass_Shatter,
		CrunchLocation,
		CrunchAudioVolume,
		FMath::RandRange(1.50f, 1.75f));

	// Medium-radius AI hearing alert that draws the Indoraptor
	UAISense_Hearing::ReportNoiseEvent(
		World,
		CrunchLocation,
		NoiseLoudness,
		PlayerChar,
		NoiseMaxRange,
		PSNoiseTags::FlareBoxBreak);

	PlayerChar->RecordNoiseDebugPing(CrunchLocation, PSNoiseTags::FlareBoxBreak, NoiseLoudness);
}
