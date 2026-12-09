#pragma once

#include "Abilities/Tasks/AbilityTask.h"
#include "Animation/AnimInstance.h"
#include "TraversalTypes.h"
#include "TraversalMoveTask.generated.h"

class UCapsuleComponent;
class UCharacterMovementComponent;

DECLARE_MULTICAST_DELEGATE_OneParam(FTraversalMovementFinished, bool);
DECLARE_MULTICAST_DELEGATE(FTraversalAligned);

UCLASS()
class UTraversalMoveTask : public UAbilityTask
{
	GENERATED_BODY()

public:
	UTraversalMoveTask();

	static UTraversalMoveTask* Create(
		UGameplayAbility* Ability,
		const FTraversalCandidate& Candidate,
		const FTraversalAnimation& Animation,
		UAnimInstance* AnimInstance);

	FTraversalAligned OnAligned;
	FTraversalMovementFinished OnFinished;


	virtual void Activate() override;
	virtual void TickTask(float DeltaTime) override;
	void FinishAfterMovementTick();
	void BeginRootMotion(int32 InstanceId);

protected:
	virtual void OnDestroy(bool bAbilityEnded) override;

private:
	bool IsCapsuleClear(const FVector& Location) const;
	bool CanReachLanding(const FVector& From, const FVector& To) const;
	void FinishMovement();
	void ReportFinished(bool bClear);
	void StartPoseDump();
	void SamplePose();
	void FinishPoseDump();

	FVector StartLocation = FVector::ZeroVector;
	FVector LastClearLocation = FVector::ZeroVector;
	FVector MontageStart = FVector::ZeroVector;
	FVector Landing = FVector::ZeroVector;
	FVector LandingCorrectionStart = FVector::ZeroVector;
	FQuat StartingRotation = FQuat::Identity;
	FQuat MontageRotation = FQuat::Identity;

	float AlignDuration = 0.0f;
	float AlignElapsed = 0.0f;
	float LandingCorrectionDuration = 0.0f;
	float LandingCorrectionElapsed = 0.0f;
	bool bCorrectVaultLanding = false;
	bool bCorrectingLanding = false;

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
