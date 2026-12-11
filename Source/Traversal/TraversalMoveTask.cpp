#include "TraversalMoveTask.h"
#include "TraversalAnimInstance.h"
#include "CameraPivotOffsetComponent.h"
#include "TraversalCharacter.h"

#include "Components/CapsuleComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "TimerManager.h"

UTraversalMoveTask* UTraversalMoveTask::Create(
	UGameplayAbility* Ability,
	const FTraversalCandidate& Candidate,
	UAnimInstance* InAnimInstance)
{
	UTraversalMoveTask* Task = NewAbilityTask<UTraversalMoveTask>(Ability);

	Task->SupportEdge = Candidate.SupportEdge;
	Task->AnimInstance = InAnimInstance;

	Task->StartPose = Candidate.StartPose;
	Task->StartPoseBlendTime = Candidate.StartPoseBlendTime;

	return Task;
}

void UTraversalMoveTask::Activate()
{
	ACharacter* Character = CastChecked<ACharacter>(GetAvatarActor());
	Movement = Character->GetCharacterMovement();
	Mesh = Character->GetMesh();
	Capsule = Character->GetCapsuleComponent();

	SavedCollision = Capsule->GetCollisionEnabled();
	bSavedPhysicsInteraction = Movement->bEnablePhysicsInteraction;
	SavedRootMotionMode = AnimInstance->RootMotionMode;
	DisableFootIK();
	const FTransform PreviousMeshWorld = Mesh->GetComponentTransform();
	ATraversalCharacter* TraversalCharacter = CastChecked<ATraversalCharacter>(Character);
	const float PivotHeight = Capsule->GetScaledCapsuleHalfHeight();
	const float MinimumHeight = SupportEdge.Z + TraversalCharacter->GetCameraBoom()->ProbeSize;
	TraversalCharacter->GetCameraPivotOffset()->BeginOffset(FVector(0.0f, 0.0f, PivotHeight), true, MinimumHeight);
	const FVector LocalBoomLocation = Character->GetActorTransform().InverseTransformPosition(
		TraversalCharacter->GetCameraBoom()->GetComponentLocation());
	const FTransform NewCharacterTransform(StartPose.GetRotation(), StartPose.GetLocation(), Character->GetActorScale3D());
	TraversalCharacter->GetCameraPivotOffset()->PrepareForTeleport(
		NewCharacterTransform.TransformPosition(LocalBoomLocation));

	Character->StopJumping();
	Movement->ConsumeInputVector();
	Movement->StopMovementImmediately();
	Movement->DisableMovement();
	Movement->bEnablePhysicsInteraction = false;
	Capsule->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Character->SetActorLocationAndRotation(
		StartPose.GetLocation(), StartPose.GetRotation(), false, nullptr, ETeleportType::TeleportPhysics);

	CastChecked<UTraversalAnimInstance>(AnimInstance)->BeginStartPoseTransition(
		PreviousMeshWorld, Mesh->GetComponentTransform(), StartPoseBlendTime);

	Character->OnCharacterMovementUpdated.AddDynamic(this, &UTraversalMoveTask::OnMovementUpdated);
}

void UTraversalMoveTask::BeginRootMotion()
{
	AnimInstance->SetRootMotionMode(ERootMotionMode::RootMotionFromMontagesOnly);

	// Flying preserves the vertical component of the montage's root motion.
	Movement->SetMovementMode(MOVE_Flying);
}

void UTraversalMoveTask::FinishAfterMovementTick()
{
	// OnCompleted arrives after montage blend-out. Restore collision on the next
	// frame, after this frame's movement and final animation pose have completed.
	FinishTimer = GetWorld()->GetTimerManager().SetTimerForNextTick(
		this, &UTraversalMoveTask::FinishMovement);
}

void UTraversalMoveTask::OnMovementUpdated(float DeltaSeconds, FVector OldLocation, FVector OldVelocity)
{
	// Flying can keep last frame's velocity when the montage has no root delta.
	// Each traversal frame must start with zero carry-over velocity.
	Movement->Velocity = FVector::ZeroVector;
}

void UTraversalMoveTask::FinishMovement()
{
	ReportFinished(IsCapsuleClear(Capsule->GetComponentLocation()));
}

void UTraversalMoveTask::ReportFinished(bool bClear)
{
	if (ShouldBroadcastAbilityTaskDelegates())
	{
		OnFinished.Broadcast(bClear);
	}
}

bool UTraversalMoveTask::IsCapsuleClear(const FVector& Location) const
{
	const FCollisionQueryParams Query(SCENE_QUERY_STAT(TraversalRestoreCollision), false, GetAvatarActor());
	const FCollisionResponseParams Response(Capsule->GetCollisionResponseToChannels());
	const FCollisionShape Shape = Capsule->GetCollisionShape();

	return !GetWorld()->OverlapBlockingTestByChannel(
		Location, Capsule->GetComponentQuat(),
		Capsule->GetCollisionObjectType(), Shape, Query, Response);
}

void UTraversalMoveTask::OnDestroy(bool bAbilityEnded)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(FinishTimer);
	}

	if (ACharacter* Character = Cast<ACharacter>(GetAvatarActor()))
	{
		Character->OnCharacterMovementUpdated.RemoveDynamic(this, &UTraversalMoveTask::OnMovementUpdated);
		CastChecked<ATraversalCharacter>(Character)->GetCameraPivotOffset()->EndOffset();
	}

	if (IsValid(AnimInstance))
	{
		CastChecked<UTraversalAnimInstance>(AnimInstance)->EndStartPoseTransition();
	}

	RestoreFootIK();

	if (IsValid(AnimInstance))
	{
		AnimInstance->SetRootMotionMode(SavedRootMotionMode);
	}

	if (IsValid(Capsule))
	{
		Capsule->SetCollisionEnabled(SavedCollision);
	}

	if (IsValid(Movement))
	{
		Movement->bEnablePhysicsInteraction = bSavedPhysicsInteraction;
		if (Movement->MovementMode == MOVE_Flying || Movement->MovementMode == MOVE_None)
		{
			Movement->RootMotionParams.Clear();
			Movement->StopMovementImmediately();
			Movement->GetCharacterOwner()->StopJumping();

			FFindFloorResult Floor;
			if (GetWorld() && IsCapsuleClear(Capsule->GetComponentLocation()))
			{
				Movement->FindFloor(Capsule->GetComponentLocation(), Floor, false);
			}
			Movement->SetMovementMode(
				Floor.IsWalkableFloor() && Floor.GetDistanceToFloor() <= Movement->MAX_FLOOR_DIST
					? MOVE_Walking
					: MOVE_Falling);
		}
	}

	Super::OnDestroy(bAbilityEnded);
}
