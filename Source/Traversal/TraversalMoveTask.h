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
		UAnimInstance* AnimInstance);

	FTraversalMovementFinished OnFinished;

	virtual void Activate() override;
	void FinishAfterMovementTick();
	void BeginRootMotion();

protected:
	virtual void OnDestroy(bool bAbilityEnded) override;

private:
	bool IsCapsuleClear(const FVector& Location) const;
	void FinishMovement();

	UFUNCTION()
	void OnMovementUpdated(float DeltaSeconds, FVector OldLocation, FVector OldVelocity);
	void ReportFinished(bool bClear);
	void DisableFootIK();
	void RestoreFootIK();

	TMap<FName, bool> SavedFootIKExecution;

	FTransform StartPose = FTransform::Identity;
	float StartPoseBlendTime = 0.0f;
	FVector SupportEdge = FVector::ZeroVector;
	FTimerHandle FinishTimer;
	ECollisionEnabled::Type SavedCollision = ECollisionEnabled::NoCollision;
	TEnumAsByte<ERootMotionMode::Type> SavedRootMotionMode = ERootMotionMode::NoRootMotionExtraction;
	bool bSavedPhysicsInteraction = false;

	UPROPERTY()
	TObjectPtr<UAnimInstance> AnimInstance;

	UPROPERTY()
	TObjectPtr<USkeletalMeshComponent> Mesh;

	UPROPERTY()
	TObjectPtr<UCapsuleComponent> Capsule;

	UPROPERTY()
	TObjectPtr<UCharacterMovementComponent> Movement;
};
