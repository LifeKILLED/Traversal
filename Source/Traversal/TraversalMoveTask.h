#pragma once

#include "Abilities/Tasks/AbilityTask.h"
#include "Animation/AnimInstance.h"
#include "TraversalTypes.h"
#include "TraversalMoveTask.generated.h"

class UCapsuleComponent;
class UCharacterMovementComponent;

DECLARE_MULTICAST_DELEGATE_OneParam(FTraversalMovementFinished, bool);

UCLASS()
class UTraversalMoveTask : public UAbilityTask
{
	GENERATED_BODY()

public:
	UTraversalMoveTask() = default;

	static UTraversalMoveTask* Create(
		UGameplayAbility* Ability,
		const FTraversalCandidate& Candidate,
		const FTraversalAnimation& Animation,
		UAnimInstance* AnimInstance);

	FTraversalMovementFinished OnFinished;

	virtual void Activate() override;
	void FinishAfterMovementTick();
	void BeginRootMotion(int32 InstanceId);

protected:
	virtual void OnDestroy(bool bAbilityEnded) override;

private:
	bool IsCapsuleClear(const FVector& Location) const;
	void FinishMovement();

	UFUNCTION()
	void OnMovementUpdated(float DeltaSeconds, FVector OldLocation, FVector OldVelocity);
	void ReportFinished(bool bClear);
	void StartPoseDump();
	void SamplePose();
	void FinishPoseDump();
	void MeasureRootMotion();
	void DisableFootIK();
	void RestoreFootIK();

	TMap<FName, bool> SavedFootIKExecution;

	FTransform StartPose = FTransform::Identity;
	float StartPoseBlendTime = 0.0f;
	FTransform RootMotionBasis = FTransform::Identity;
	FTransform InitialMeshRelative = FTransform::Identity;
	FVector ExpectedCapsule = FVector::ZeroVector;
	FVector CapsuleDeviation = FVector::ZeroVector;
	float MeasuredClipTime = 0.0f;
	float LastClipTime = 0.0f;
	float LastMontageWeight = 0.0f;

	UPROPERTY()
	TObjectPtr<UAnimMontage> Montage;

	FVector SupportEdge = FVector::ZeroVector;
	FVector2D SupportPhase = FVector2D::ZeroVector;
	FTimerHandle FinishTimer;
	int32 MontageInstanceId = INDEX_NONE;
	float MontageLength = 0.0f;
	ECollisionEnabled::Type SavedCollision = ECollisionEnabled::NoCollision;
	TEnumAsByte<ERootMotionMode::Type> SavedRootMotionMode = ERootMotionMode::NoRootMotionExtraction;
	bool bSavedPhysicsInteraction = false;
	bool bReachedLanding = false;

	FDelegateHandle PoseDumpHandle;
	FString PoseDumpMontage;
	FString PoseDump;

	UPROPERTY()
	TObjectPtr<UAnimInstance> AnimInstance;

	UPROPERTY()
	TObjectPtr<USkeletalMeshComponent> Mesh;

	UPROPERTY()
	TObjectPtr<UCapsuleComponent> Capsule;

	UPROPERTY()
	TObjectPtr<UCharacterMovementComponent> Movement;
};
