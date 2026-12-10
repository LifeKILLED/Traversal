#pragma once

#include "Components/ActorComponent.h"
#include "TraversalTypes.h"
#include "TraversalComponent.generated.h"

class UTraversalAnimationSet;

UCLASS(ClassGroup = Traversal)
class UTraversalComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	const FTraversalAnimation* FindTraversalCandidate(FTraversalCandidate& Candidate);

	static const FName VaultAllowTag;
	static const FName MantleAllowTag;

private:
	UPROPERTY(EditDefaultsOnly, Category = Traversal)
	TObjectPtr<UTraversalAnimationSet> AnimationSet;

	UPROPERTY(EditAnywhere, Category = Detection, meta = (ClampMin = "1.0", Units = "cm"))
	float Reach = 0.0f;

	UPROPERTY(EditAnywhere, Category = Detection, meta = (ClampMin = "0.0", ClampMax = "90.0", Units = "deg"))
	float MaxApproachAngle = 0.0f;

	UPROPERTY(EditAnywhere, Category = Traversal, meta = (ClampMin = "0.0", Units = "cm"))
	float VaultStartClearance = 10.0f;

	UPROPERTY(EditAnywhere, Category = Traversal, meta = (ClampMin = "0.0", Units = "cm"))
	float MantleStartClearance = 50.0f;

	UPROPERTY(EditAnywhere, Category = Traversal, meta = (ClampMin = "0.0", Units = "s"))
	float StartPoseBlendTime = 0.3f;

	UPROPERTY(VisibleInstanceOnly, Category = Traversal, meta = (Units = "cm"))
	float VaultRootMotionDistance = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Landing Search", meta = (ClampMin = "1.0", Units = "cm"))
	float MaxVaultDepth = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Landing Search", meta = (ClampMin = "1.0", Units = "cm"))
	float EdgeSampleStep = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Landing Search", meta = (ClampMin = "0.0", Units = "cm"))
	float LandingEdgeMargin = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Landing Search", meta = (Units = "cm"))
	FVector2D VaultLandingHeightRange = FVector2D::ZeroVector;
};
