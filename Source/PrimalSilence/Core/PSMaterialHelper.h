#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "PSMaterialHelper.generated.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;

namespace PSMaterialPaths
{
	inline constexpr const TCHAR* WetConcrete = TEXT("/Game/Materials/M_PS_WetConcrete.M_PS_WetConcrete");
	inline constexpr const TCHAR* DarkLabWall = TEXT("/Game/Materials/M_PS_DarkLabWall.M_PS_DarkLabWall");
	inline constexpr const TCHAR* RustedMetal = TEXT("/Game/Materials/M_PS_RustedMetal.M_PS_RustedMetal");
	inline constexpr const TCHAR* ContainmentGlass = TEXT("/Game/Materials/M_PS_ContainmentGlass.M_PS_ContainmentGlass");
	inline constexpr const TCHAR* HazardStripe = TEXT("/Game/Materials/M_PS_HazardStripe.M_PS_HazardStripe");
	inline constexpr const TCHAR* EmissiveBeacon = TEXT("/Game/Materials/M_PS_EmissiveBeacon.M_PS_EmissiveBeacon");
}

UCLASS()
class PRIMALSILENCE_API UPSMaterialHelper : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	static UMaterialInterface* LoadMaterial(const TCHAR* AssetPath);

	static UMaterialInstanceDynamic* CreateDynamicMaterial(
		UObject* Outer,
		const TCHAR* AssetPath,
		const FLinearColor& TintColor = FLinearColor::White,
		float EmissiveStrength = 0.0f);
};
