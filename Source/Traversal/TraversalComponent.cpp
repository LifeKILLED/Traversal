#include "TraversalComponent.h"

#include "TraversalAnimationSet.h"
#include "TraversalPermissionVolume.h"
#include "Animation/AnimMontage.h"
#include "Components/CapsuleComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/IConsoleManager.h"

const FName UTraversalComponent::VaultAllowTag(TEXT("Traversal.Vault.Allow"));
const FName UTraversalComponent::MantleAllowTag(TEXT("Traversal.Mantle.Allow"));

namespace
{
	TAutoConsoleVariable<int32> TraversalDebug(TEXT("Traversal.Debug"), 0,
		TEXT("Draw traversal probes and planned capsule path."));

	bool IsStaticSurface(const FHitResult& Hit)
	{
		const UPrimitiveComponent* Surface = Hit.GetComponent();
		return Surface && Surface->Mobility == EComponentMobility::Static;
	}

	bool AllowsTraversal(const UWorld* World, const FHitResult& Hit, ETraversalAction Action, FName Tag)
	{
		ETraversalPermission Override = ETraversalPermission::UseSurface;
		int32 HighestPriority = TNumericLimits<int32>::Lowest();
		for (TActorIterator<ATraversalPermissionVolume> It(World); It; ++It)
		{
			const ETraversalPermission Permission = It->GetPermission(Action);
			if (Permission == ETraversalPermission::UseSurface || !It->ContainsPoint(Hit.ImpactPoint))
			{
				continue;
			}
			if (Override == ETraversalPermission::UseSurface || It->GetPriority() > HighestPriority
				|| (It->GetPriority() == HighestPriority && Permission == ETraversalPermission::Deny))
			{
				HighestPriority = It->GetPriority();
				Override = Permission;
			}
		}
		if (Override != ETraversalPermission::UseSurface)
		{
			return Override == ETraversalPermission::Allow;
		}
		return Hit.GetComponent()->ComponentHasTag(Tag) || Hit.GetActor()->ActorHasTag(Tag);
	}

	const FTraversalAnimation* SelectAnimation(
		const TArray<FTraversalAnimation>& Animations,
		ETraversalAction Action,
		float Height,
		float ApproachSpeed,
		float Distance)
	{
		const FTraversalAnimation* Best = nullptr;
		for (const FTraversalAnimation& Entry : Animations)
		{
			if (Entry.Action != Action
				|| FMath::Abs(Height - Entry.NominalHeight) > Entry.HeightTolerance)
			{
				continue;
			}
			if (Action == ETraversalAction::Vault
				&& (ApproachSpeed < Entry.SpeedRange.X || ApproachSpeed >= Entry.SpeedRange.Y
					|| Distance < Entry.ApproachDistanceRange.X || Distance > Entry.ApproachDistanceRange.Y))
			{
				continue;
			}
			if (!Best || FMath::Abs(Height - Entry.NominalHeight) < FMath::Abs(Height - Best->NominalHeight))
			{
				Best = &Entry;
			}
		}
		return Best;
	}
}

const FTraversalAnimation* UTraversalComponent::FindTraversalCandidate(FTraversalCandidate& Candidate,
	FVector Direction)
{
	VaultRootMotionDistance = 0.0f;

	const TArray<FTraversalAnimation>& Animations = AnimationSet->Animations;
	const ACharacter* Character = CastChecked<ACharacter>(GetOwner());
	const UCharacterMovementComponent* Movement = Character->GetCharacterMovement();
	if (!Movement->IsMovingOnGround())
	{
		return nullptr;
	}
	const UCapsuleComponent* Capsule = Character->GetCapsuleComponent();
	const UWorld* World = GetWorld();
	const bool bDebug = TraversalDebug.GetValueOnGameThread() != 0;

	const FVector Start = Capsule->GetComponentLocation();
	const float Radius = Capsule->GetScaledCapsuleRadius();
	const float HalfHeight = Capsule->GetScaledCapsuleHalfHeight();
	const double FeetZ = Start.Z - HalfHeight;
	const double StartFloorZ = FeetZ - Movement->CurrentFloor.GetDistanceToFloor();

	const float ApproachSpeed = Movement->Velocity.Size2D();
	const FVector Forward = Direction.IsNearlyZero() ? FRotator(0, Character->GetControlRotation().Yaw, 0).Vector() : Direction.GetSafeNormal2D();

	const ECollisionChannel Channel = Capsule->GetCollisionObjectType();
	const FCollisionQueryParams Query(SCENE_QUERY_STAT(Traversal), false, Character);
	const FCollisionResponseParams Response(Capsule->GetCollisionResponseToChannels());
	const FCollisionShape FullCapsule = FCollisionShape::MakeCapsule(Radius, HalfHeight);

	double MinHeight = TNumericLimits<double>::Max();
	double MaxHeight = 0.0;
	for (const FTraversalAnimation& Entry : Animations)
	{
		MinHeight = FMath::Min(MinHeight, static_cast<double>(Entry.NominalHeight - Entry.HeightTolerance));
		MaxHeight = FMath::Max(MaxHeight, static_cast<double>(Entry.NominalHeight + Entry.HeightTolerance));
	}
	const float ProbeRadius = Radius * 0.65f;
	const FCollisionShape Probe = FCollisionShape::MakeCapsule(
		ProbeRadius, FMath::Max(ProbeRadius, HalfHeight * 0.5f));
	const FVector ProbeStart(
		Start.X, Start.Y, StartFloorZ + MinHeight + Probe.GetCapsuleHalfHeight());
	float SearchReach = Reach;
	for (const FTraversalAnimation& Entry : Animations)
	{
		if (Entry.Action == ETraversalAction::Vault && ApproachSpeed >= Entry.SpeedRange.X
			&& ApproachSpeed < Entry.SpeedRange.Y)
		{
			SearchReach = FMath::Max(SearchReach, static_cast<float>(Entry.ApproachDistanceRange.Y));
		}
	}
	const FVector ProbeEnd = ProbeStart + Forward * (SearchReach + Radius);

	const auto Sweep = [&](FHitResult& Hit, const FVector& From, const FVector& To, const FCollisionShape& Shape)
	{
		const bool bHit = World->SweepSingleByChannel(
			Hit, From, To, FQuat::Identity, Channel, Shape, Query, Response);

		if (bDebug)
		{
			const FColor Color = bHit ? FColor::Red : FColor::Green;
			DrawDebugLine(World, From, To, Color, false, 3.0f);
			DrawDebugCapsule(World, bHit ? Hit.Location : To, Shape.GetCapsuleHalfHeight(),
				Shape.GetCapsuleRadius(), FQuat::Identity, Color, false, 3.0f);
		}
		return bHit;
	};
	const auto TraceDown = [&](const FVector& XY, double HighZ, double LowZ, FHitResult& Hit)
	{
		const FVector From(XY.X, XY.Y, HighZ);
		const FVector To(XY.X, XY.Y, LowZ);
		const bool bHit = World->LineTraceSingleByChannel(
			Hit, From, To, Channel, Query, Response);

		if (bDebug)
		{
			DrawDebugLine(World, From, bHit ? Hit.ImpactPoint : To, FColor::Cyan, false, 3.0f);
		}
		return bHit && !Hit.bStartPenetrating && Movement->IsWalkable(Hit);
	};

	FHitResult Wall;
	if (!Sweep(Wall, ProbeStart, ProbeEnd, Probe)
		|| Wall.bStartPenetrating
		|| !IsStaticSurface(Wall)
		|| FMath::Abs(Wall.ImpactNormal.Z) > 0.3)
	{
		return nullptr;
	}
	const FVector IntoWall = -Wall.ImpactNormal.GetSafeNormal2D();
	if (FVector::DotProduct(IntoWall, Forward) < FMath::Cos(FMath::DegreesToRadians(MaxApproachAngle)))
	{
		return nullptr;
	}

	FHitResult Top;
	const FVector Front = Wall.ImpactPoint;
	const double TopProbeZ = FeetZ + MaxHeight + 5.0;
	if (!TraceDown(Front + IntoWall * 6.0, TopProbeZ, StartFloorZ + MinHeight - 1.0, Top)
		|| !IsStaticSurface(Top))
	{
		return nullptr;
	}
	const double TopZ = Top.ImpactPoint.Z;
	const float Height = TopZ - StartFloorZ;
	const float Distance = FMath::Max(0.0, FVector::DotProduct(Front - Start, IntoWall) - Radius);

	const auto FindMontageStart = [&](float Clearance)
	{
		const double Distance = FVector::DotProduct(Front - Start, IntoWall);
		const double StandOff = Radius + Clearance;
		return Start + IntoWall * (Distance - StandOff);
	};
	const auto RootEndpoint = [&](const FTraversalAnimation& Animation, const FVector& MontageStart, FQuat& Facing)
	{
		const FVector RootDelta = Animation.Montage->ExtractRootMotionFromTrackRange(
			0.0f, Animation.Montage->GetPlayLength()).GetTranslation();
		const FVector ActorTravel = Character->GetMesh()->GetRelativeTransform().TransformVector(RootDelta)
			* Character->GetActorScale3D();

		// Aim the authored travel at the landing, including any lateral motion in the clip.
		Facing = FRotator(0, IntoWall.Rotation().Yaw - ActorTravel.Rotation().Yaw, 0).Quaternion();
		return MontageStart + Facing.RotateVector(ActorTravel);
	};
	const float FloorGap = (Movement->MIN_FLOOR_DIST + Movement->MAX_FLOOR_DIST) * 0.5f;
	const auto BuildPath = [&](const FVector& Landing, const FVector& MontageStart,
		const FVector& Endpoint, const FQuat& Facing, const FTraversalAnimation& Animation)
	{
		Candidate.Height = Height;
		Candidate.Start = Start;
		Candidate.SupportEdge = FVector(Front.X, Front.Y, TopZ);

		Candidate.Landing = Landing;
		const FVector StartOffset(0, 0, Candidate.Landing.Z - Endpoint.Z);
		Candidate.StartPose = FTransform(Facing, MontageStart + StartOffset);
		Candidate.StartPoseBlendTime = Animation.StartPoseBlendTime;

		const double ClearanceZ = FMath::Max(TopZ + HalfHeight + 6.0, Candidate.Landing.Z + 4.0);
		Candidate.AboveStart = FVector(MontageStart.X, MontageStart.Y, ClearanceZ);
		Candidate.AboveLanding = FVector(Candidate.Landing.X, Candidate.Landing.Y, ClearanceZ);

		FHitResult Block;
		return !World->OverlapBlockingTestByChannel(
				Candidate.Landing, FQuat::Identity, Channel, FullCapsule, Query, Response)
			&& !Sweep(Block, Candidate.AboveStart, Candidate.AboveLanding, FullCapsule)
			&& !Sweep(Block, Candidate.AboveLanding, Candidate.Landing, FullCapsule);
	};

	const FTraversalAnimation* Vault = SelectAnimation(
		Animations, ETraversalAction::Vault, Height, ApproachSpeed, Distance);

	if (Vault && AllowsTraversal(World, Wall, ETraversalAction::Vault, VaultAllowTag))
	{
		FQuat Facing;
		const FVector MontageStart = FindMontageStart(Vault->StartClearance);
		const FVector Endpoint = RootEndpoint(*Vault, MontageStart, Facing);
		VaultRootMotionDistance = FVector::Dist2D(MontageStart, Endpoint);

		const int32 SampleCount = FMath::CeilToInt(MaxVaultDepth / EdgeSampleStep);
		float LastTopDepth = 0.0f;
		for (int32 Index = 1; Index <= SampleCount; ++Index)
		{
			const float Depth = FMath::Min(Index * EdgeSampleStep, MaxVaultDepth);
			const FVector Sample = Front + IntoWall * Depth;
			FHitResult Surface;
			if (TraceDown(Sample, TopZ + 10.0, TopZ - 15.0, Surface))
			{
				LastTopDepth = Depth;
				continue;
			}

			float BeyondEdge = Depth;
			while (BeyondEdge - LastTopDepth > 0.5f)
			{
				const float Middle = (LastTopDepth + BeyondEdge) * 0.5f;
				if (TraceDown(Front + IntoWall * Middle, TopZ + 10.0, TopZ - 15.0, Surface))
				{
					LastTopDepth = Middle;
				}
				else
				{
					BeyondEdge = Middle;
				}
			}
			if (FVector::DotProduct(Endpoint - Front, IntoWall) - BeyondEdge < Radius + LandingEdgeMargin)
			{
				break;
			}

			const auto CanLandFrom = [&](const FVector& StartPosition, const FVector& EndPosition)
			{
				FVector Landing = EndPosition;
				FHitResult LandingFloor;
				const double ExpectedFloorZ = EndPosition.Z - HalfHeight - FloorGap;
				if (ExpectedFloorZ < TopZ + 10.0
					&& TraceDown(EndPosition, TopZ + 10.0, ExpectedFloorZ, LandingFloor))
				{
					Landing.Z = FMath::Max(Landing.Z, LandingFloor.ImpactPoint.Z + HalfHeight + FloorGap);
				}
				return BuildPath(Landing, StartPosition, EndPosition, Facing, *Vault);
			};

			const double AvailableRetreat = FVector::DotProduct(Endpoint - Front, IntoWall)
				- BeyondEdge - Radius - LandingEdgeMargin;
			const double Retreat = FMath::Clamp(AvailableRetreat - UE_KINDA_SMALL_NUMBER,
				0.0, static_cast<double>(AdditionalVaultClearance));
			if (CanLandFrom(MontageStart - IntoWall * Retreat, Endpoint - IntoWall * Retreat)
				|| (Retreat > 0.0 && CanLandFrom(MontageStart, Endpoint)))
			{
				return Vault;
			}
			break;
		}
	}

	const FTraversalAnimation* Mantle = SelectAnimation(
		Animations, ETraversalAction::Mantle, Height, ApproachSpeed, Distance);
	if (Mantle && Distance <= Reach)
	{
		FQuat Facing;
		FVector MontageStart = FindMontageStart(Mantle->StartClearance);
		FVector Endpoint = RootEndpoint(*Mantle, MontageStart, Facing);
		const double DistanceBeyondEdge = FVector::DotProduct(Endpoint - Front, IntoWall);
		const double StartAdjustment = FMath::Max(0.0, LandingEdgeMargin - DistanceBeyondEdge);
		MontageStart += IntoWall * StartAdjustment;
		Endpoint += IntoWall * StartAdjustment;
		FHitResult MantleFloor;
		if (FVector::DotProduct(Endpoint - Front, IntoWall) > 0.0
			&& TraceDown(Endpoint, TopZ + 10.0, TopZ - 12.0, MantleFloor)
			&& IsStaticSurface(MantleFloor)
			&& AllowsTraversal(World, MantleFloor, ETraversalAction::Mantle, MantleAllowTag)
			&& BuildPath(MantleFloor.ImpactPoint + FVector(0, 0, HalfHeight + FloorGap),
				MontageStart, Endpoint, Facing, *Mantle))
		{
			return Mantle;
		}
	}

	return nullptr;
}
