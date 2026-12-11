#pragma once

#include "Animation/AnimInstance.h"
#include "TraversalAnimInstance.generated.h"

UCLASS(Transient, Blueprintable)
class UTraversalAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	void BeginStartPoseTransition(
		const FTransform& PreviousMeshWorld,
		const FTransform& CurrentMeshWorld,
		float Duration);

	void EndStartPoseTransition();
	FTransform GetStartPoseCorrection() const;

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
	virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy) override;

private:
	FTransform InitialCorrection = FTransform::Identity;
	double TransitionStartTime = 0.0;
	float TransitionDuration = 0.0f;
};
