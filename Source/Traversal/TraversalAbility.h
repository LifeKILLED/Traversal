#pragma once

#include "Abilities/GameplayAbility.h"
#include "NativeGameplayTags.h"
#include "TraversalTypes.h"
#include "TraversalAbility.generated.h"

class UTraversalMoveTask;

UE_DECLARE_GAMEPLAY_TAG_EXTERN(TAG_State_Traversal);

UCLASS(Blueprintable)
class UTraversalAbility : public UGameplayAbility
{
	GENERATED_BODY()

public:
	UTraversalAbility();

	virtual void ActivateAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		const FGameplayEventData* TriggerEventData) override;

private:
	UFUNCTION()
	void OnMontageCompleted();

	UFUNCTION()
	void OnTraversalInterrupted();

	void OnTraversalFinished(bool bClear);
	void StartMontage();

	UPROPERTY()
	TObjectPtr<UAnimMontage> TraversalMontage;

	UPROPERTY()
	TObjectPtr<UTraversalMoveTask> MovementTask;
};
