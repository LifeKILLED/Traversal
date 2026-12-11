#pragma once

#include "Engine/DataAsset.h"
#include "TraversalTypes.h"
#include "TraversalAnimationSet.generated.h"

UCLASS()
class UTraversalAnimationSet : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = Traversal)
	TArray<FTraversalAnimation> Animations;
};
