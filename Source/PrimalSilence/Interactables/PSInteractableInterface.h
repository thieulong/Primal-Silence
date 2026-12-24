#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "PSInteractableInterface.generated.h"

UINTERFACE(MinimalAPI, BlueprintType)
class UPSInteractableInterface : public UInterface
{
	GENERATED_BODY()
};

class PRIMALSILENCE_API IPSInteractableInterface
{
	GENERATED_BODY()

public:
	virtual void OnInteract(AActor* Interactor) {}
	virtual void OnInteractRelease(AActor* Interactor) {}
	virtual void OnMouseDragDelta(AActor* Interactor, float DeltaX, float DeltaY) {}
	virtual bool SupportsMouseDrag() const { return false; }
	virtual FText GetInteractPrompt() const { return FText::GetEmpty(); }
};
