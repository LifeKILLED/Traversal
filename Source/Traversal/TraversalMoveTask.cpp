#include "TraversalMoveTask.h"

#include "Animation/AnimMontage.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "TimerManager.h"

UTraversalMoveTask::UTraversalMoveTask()
{
	bTickingTask = true;
}

UTraversalMoveTask* UTraversalMoveTask::Create(
	UGameplayAbility* Ability,
	const FTraversalCandidate& Candidate,
	const FTraversalAnimation& Animation,
	UAnimInstance* InAnimInstance)
{
	UTraversalMoveTask* Task = NewAbilityTask<UTraversalMoveTask>(Ability);

	Task->SupportEdge = Candidate.SupportEdge;
	Task->SupportPhase = Animation.SupportPhase;
	Task->AnimInstance = InAnimInstance;

	Task->MontageStart = Candidate.MontageStart;
	Task->Landing = Candidate.Landing;
	Task->MontageRotation = Candidate.Rotation;

	Task->AlignDuration = Animation.Montage->GetDefaultBlendInTime();
	Task->LandingCorrectionDuration = Animation.Montage->GetDefaultBlendOutTime();
	Task->bCorrectVaultLanding = Animation.Action == ETraversalAction::Vault;
	Task->MontageLength = Animation.Montage->GetPlayLength();

	return Task;
}

void UTraversalMoveTask::Activate()
{
	ACharacter* Character = CastChecked<ACharacter>(GetAvatarActor());
	Movement = Character->GetCharacterMovement();
	Mesh = Character->GetMesh();
	Capsule = Character->GetCapsuleComponent();

	StartLocation = Capsule->GetComponentLocation();
	StartingRotation = Capsule->GetComponentQuat();
	LastClearLocation = StartLocation;

	SavedCollision = Capsule->GetCollisionEnabled();
	bSavedPhysicsInteraction = Movement->bEnablePhysicsInteraction;
	SavedRootMotionMode = AnimInstance->RootMotionMode;

	Character->StopJumping();
	Movement->ConsumeInputVector();
	Movement->StopMovementImmediately();
	Movement->DisableMovement();
}

void UTraversalMoveTask::BeginRootMotion(int32 InstanceId)
{
	MontageInstanceId = InstanceId;
	Movement->bEnablePhysicsInteraction = false;
	Capsule->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	AnimInstance->SetRootMotionMode(ERootMotionMode::RootMotionFromMontagesOnly);

	// Flying preserves the vertical component of the montage's root motion.
	Movement->SetMovementMode(MOVE_Flying);

	StartPoseDump();
}

void UTraversalMoveTask::TickTask(float DeltaTime)
{
	Super::TickTask(DeltaTime);

	if (bCorrectingLanding)
	{
		LandingCorrectionElapsed += DeltaTime;
		const float Alpha = FMath::SmoothStep(
			0.0f, LandingCorrectionDuration, LandingCorrectionElapsed);
		const FVector Position = FMath::Lerp(LandingCorrectionStart, Landing, Alpha);

		if (!CanReachLanding(Capsule->GetComponentLocation(), Position))
		{
			ReportFinished(false);
			return;
		}

		Movement->MoveUpdatedComponent(
			Position - Capsule->GetComponentLocation(), MontageRotation, false);
		LastClearLocation = Position;

		if (LandingCorrectionElapsed >= LandingCorrectionDuration)
		{
			ReportFinished(true);
		}
		return;
	}

	if (MontageInstanceId == INDEX_NONE)
	{
		AlignElapsed += DeltaTime;
		const float Alpha = FMath::SmoothStep(0.0f, AlignDuration, AlignElapsed);
		const FVector Position = FMath::Lerp(StartLocation, MontageStart, Alpha);
		const FQuat Rotation = FQuat::Slerp(StartingRotation, MontageRotation, Alpha);

		FHitResult Hit;
		Movement->MoveUpdatedComponent(
			Position - Capsule->GetComponentLocation(), Rotation, true, &Hit);

		if (Hit.bBlockingHit)
		{
			OnFinished.Broadcast(false);
		}
		else if (AlignElapsed >= AlignDuration)
		{
			OnAligned.Broadcast();
		}
		return;
	}

	const FVector Location = Capsule->GetComponentLocation();
	if (IsCapsuleClear(Location))
	{
		LastClearLocation = Location;
	}
}

void UTraversalMoveTask::FinishAfterMovementTick()
{
	// Montage completion can fire while CharacterMovement is extracting this frame's root motion.
	FinishTimer = GetWorld()->GetTimerManager().SetTimerForNextTick(
		this, &UTraversalMoveTask::FinishMovement);
}

void UTraversalMoveTask::FinishMovement()
{
	const FVector Location = Capsule->GetComponentLocation();

	if (bCorrectVaultLanding
		&& !Location.Equals(Landing, UE_KINDA_SMALL_NUMBER)
		&& CanReachLanding(Location, Landing))
	{
		LandingCorrectionStart = Location;
		bCorrectingLanding = true;
		Movement->StopMovementImmediately();
		Movement->DisableMovement();
		return;
	}

	ReportFinished(IsCapsuleClear(Location));
}

void UTraversalMoveTask::ReportFinished(bool bClear)
{
	bReachedLanding = bClear;
	if (ShouldBroadcastAbilityTaskDelegates())
	{
		OnFinished.Broadcast(bClear);
	}
}

bool UTraversalMoveTask::CanReachLanding(const FVector& From, const FVector& To) const
{
	const FCollisionQueryParams Query(SCENE_QUERY_STAT(TraversalLandingCorrection), false, GetAvatarActor());
	const FCollisionResponseParams Response(Capsule->GetCollisionResponseToChannels());

	FHitResult Block;
	return !GetWorld()->SweepSingleByChannel(
		Block, From, To, Capsule->GetComponentQuat(),
		Capsule->GetCollisionObjectType(), Capsule->GetCollisionShape(), Query, Response)
		&& IsCapsuleClear(To);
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

	FinishPoseDump();

	if (IsValid(AnimInstance))
	{
		AnimInstance->SetRootMotionMode(SavedRootMotionMode);
	}

	if (IsValid(Capsule))
	{
		if (!IsCapsuleClear(Capsule->GetComponentLocation()))
		{
			const FVector Fallback = IsCapsuleClear(LastClearLocation) ? LastClearLocation : StartLocation;
			if (IsCapsuleClear(Fallback))
			{
				Capsule->SetWorldLocation(Fallback, false, nullptr, ETeleportType::TeleportPhysics);
			}
		}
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
			Movement->FindFloor(Capsule->GetComponentLocation(), Floor, false);
			Movement->SetMovementMode(
				Floor.IsWalkableFloor() && Floor.GetDistanceToFloor() <= Movement->MAX_FLOOR_DIST
					? MOVE_Walking
					: MOVE_Falling);
		}
	}

	Super::OnDestroy(bAbilityEnded);
}
