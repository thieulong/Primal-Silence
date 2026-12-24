#include "Core/PSMaterialHelper.h"

#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/Package.h"

UMaterialInterface* UPSMaterialHelper::LoadMaterial(const TCHAR* AssetPath)
{
	if (!AssetPath || AssetPath[0] == TEXT('\0'))
	{
		return nullptr;
	}

	if (UMaterialInterface* Existing = FindObject<UMaterialInterface>(nullptr, AssetPath))
	{
		return Existing;
	}

	return LoadObject<UMaterialInterface>(nullptr, AssetPath, nullptr, LOAD_Quiet | LOAD_NoWarn);
}

UMaterialInstanceDynamic* UPSMaterialHelper::CreateDynamicMaterial(
	UObject* Outer,
	const TCHAR* AssetPath,
	const FLinearColor& TintColor,
	float EmissiveStrength)
{
	UMaterialInterface* BaseMaterial = LoadMaterial(AssetPath);
	if (!BaseMaterial)
	{
		return nullptr;
	}

	UObject* EffectiveOuter = Outer ? Outer : static_cast<UObject*>(GetTransientPackage());
	UMaterialInstanceDynamic* DynMat = UMaterialInstanceDynamic::Create(BaseMaterial, EffectiveOuter);
	if (!DynMat)
	{
		return nullptr;
	}

	static const FName BaseTintParam(TEXT("BaseTint"));
	static const FName EmissiveStrengthParam(TEXT("EmissiveStrength"));

	DynMat->SetVectorParameterValue(BaseTintParam, TintColor);
	DynMat->SetScalarParameterValue(EmissiveStrengthParam, EmissiveStrength);

	return DynMat;
}
