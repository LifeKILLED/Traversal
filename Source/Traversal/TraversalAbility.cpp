#include "TraversalAbility.h"

#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "TraversalCharacter.h"
#include "TraversalComponent.h"
#include "TraversalMoveTask.h"

UE_DEFINE_GAMEPLAY_TAG(TAG_State_Traversal, "State.Traversal");

UTraversalAbility::UTraversalAbility()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::ServerOnly;
	ActivationOwnedTags.AddTag(TAG_State_Traversal);
	ActivationBlockedTags.AddTag(TAG_State_Traversal);
}

void UTraversalAbility::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	ATraversalCharacter* Character = CastChecked<ATraversalCharacter>(ActorInfo->AvatarActor.Get());
	FTraversalCandidate Candidate;
	const FTraversalAnimation* Animation = nullptr;

	if (Character->GetCharacterMovement()->IsMovingOnGround())
	{
		Animation = Character->GetTraversalComponent().FindTraversalCandidate(Candidate);
	}

	if (!Animation || !CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, false, false);
		return;
	}

	TraversalMontage = Animation->Montage;
	MovementTask = UTraversalMoveTask::Create(
		this, Candidate, *Animation, ActorInfo->GetAnimInstance());
	MovementTask->OnAligned.AddUObject(this, &UTraversalAbility::StartMontage);
	MovementTask->OnFinished.AddUObject(this, &UTraversalAbility::OnTraversalFinished);

	MovementTask->ReadyForActivation();
}

void UTraversalAbility::StartMontage()
{
	UAbilityTask_PlayMontageAndWait* MontageTask =
		UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(
			this, NAME_None, TraversalMontage, 1.0f, NAME_None, true, 1.0f, 0.0f, true);

	MontageTask->OnCompleted.AddDynamic(this, &UTraversalAbility::OnMontageCompleted);
	MontageTask->OnInterrupted.AddDynamic(this, &UTraversalAbility::OnTraversalInterrupted);
	MontageTask->OnCancelled.AddDynamic(this, &UTraversalAbility::OnTraversalInterrupted);
	MontageTask->ReadyForActivation();

	if (!IsActive())
	{
		return;
	}

	UAnimInstance* AnimInstance = CurrentActorInfo->GetAnimInstance();
	FAnimMontageInstance* Instance = AnimInstance->GetActiveInstanceForMontage(TraversalMontage);

	if (!Instance)
	{
		OnTraversalInterrupted();
		return;
	}

	MovementTask->BeginRootMotion(Instance->GetInstanceID());
}

void UTraversalAbility::OnMontageCompleted()
{
	MovementTask->FinishAfterMovementTick();
}

void UTraversalAbility::OnTraversalFinished(bool bClear)
{
	MovementTask = nullptr;
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, false, !bClear);
}

void UTraversalAbility::OnTraversalInterrupted()
{
	MovementTask = nullptr;
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, false, true);
}
