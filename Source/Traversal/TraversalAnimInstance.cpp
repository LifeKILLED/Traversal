#include "TraversalAnimInstance.h"

#include "Animation/AnimInstanceProxy.h"
#include "Components/SkeletalMeshComponent.h"

namespace
{
	struct FTraversalAnimInstanceProxy : FAnimInstanceProxy
	{
		explicit FTraversalAnimInstanceProxy(UAnimInstance* Instance)
			: FAnimInstanceProxy(Instance)
		{
		}

		virtual void PreUpdate(UAnimInstance* Instance, float DeltaSeconds) override
		{
			FAnimInstanceProxy::PreUpdate(Instance, DeltaSeconds);
			Correction = CastChecked<UTraversalAnimInstance>(Instance)->GetStartPoseCorrection();
		}

		virtual bool Evaluate_WithRoot(FPoseContext& Output, FAnimNode_Base* InRootNode) override
		{
			EvaluateAnimationNode_WithRoot(Output, InRootNode);

			// This is the rendered pose, after montage Root Motion extraction.
			// Every evaluation starts with a fresh graph pose.
			if (InRootNode == GetRootNode() && !Correction.Equals(FTransform::Identity))
			{
				FTransform& Root = Output.Pose[FCompactPoseBoneIndex(0)];
				Root = Root * Correction;
				Root.NormalizeRotation();
			}

			return true;
		}

		FTransform Correction = FTransform::Identity;
	};
}

void UTraversalAnimInstance::BeginStartPoseTransition(
	const FTransform& PreviousMeshWorld,
	const FTransform& CurrentMeshWorld,
	float Duration)
{
	GetSkelMeshComponent()->HandleExistingParallelEvaluationTask(true, true);

	InitialCorrection = PreviousMeshWorld.GetRelativeTransform(CurrentMeshWorld);
	TransitionStartTime = GetWorld()->GetTimeSeconds();
	TransitionDuration = Duration;
}

void UTraversalAnimInstance::EndStartPoseTransition()
{
	GetSkelMeshComponent()->HandleExistingParallelEvaluationTask(true, true);
	TransitionDuration = 0.0f;
	InitialCorrection = FTransform::Identity;
}

FTransform UTraversalAnimInstance::GetStartPoseCorrection() const
{
	if (TransitionDuration <= 0.0f)
	{
		return FTransform::Identity;
	}

	const double Time = GetWorld()->GetTimeSeconds() - TransitionStartTime;
	const double Alpha = FMath::SmoothStep(0.0, static_cast<double>(TransitionDuration), Time);

	return FTransform(
		FQuat::Slerp(InitialCorrection.GetRotation(), FQuat::Identity, Alpha),
		FMath::Lerp(InitialCorrection.GetTranslation(), FVector::ZeroVector, Alpha));
}

FAnimInstanceProxy* UTraversalAnimInstance::CreateAnimInstanceProxy()
{
	return new FTraversalAnimInstanceProxy(this);
}

void UTraversalAnimInstance::DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy)
{
	delete static_cast<FTraversalAnimInstanceProxy*>(InProxy);
}
