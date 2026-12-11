#pragma once

#include "CoreMinimal.h"
#include "TraversalTypes.generated.h"

class UAnimMontage;

UENUM(BlueprintType)
enum class ETraversalAction : uint8
{
	Vault,
	Mantle
};

USTRUCT(BlueprintType)
struct FTraversalAnimation
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = Traversal)
	ETraversalAction Action = ETraversalAction::Mantle;

	UPROPERTY(EditAnywhere, Category = Traversal)
	float NominalHeight = 0.0f;

	UPROPERTY(EditAnywhere, Category = Traversal, meta = (ClampMin = "0.0", Units = "cm"))
	float HeightTolerance = 25.0f;

	UPROPERTY(EditAnywhere, Category = Traversal, meta = (EditCondition = "Action == ETraversalAction::Vault"))
	FVector2D SpeedRange = FVector2D::ZeroVector;

	UPROPERTY(EditAnywhere, Category = Traversal, meta = (Units = "cm"))
	FVector2D ApproachDistanceRange = FVector2D(0.0, 150.0);

	UPROPERTY(EditAnywhere, Category = Traversal, meta = (ClampMin = "0.0", Units = "cm"))
	float StartClearance = 10.0f;

	UPROPERTY(EditAnywhere, Category = Traversal, meta = (ClampMin = "0.0", Units = "s"))
	float StartPoseBlendTime = 0.4f;

	UPROPERTY(EditAnywhere, Category = Traversal, meta = (EditCondition = "Action == ETraversalAction::Mantle"))
	bool bAllowAirborne = false;

	UPROPERTY(EditAnywhere, Category = Traversal)
	TObjectPtr<UAnimMontage> Montage = nullptr;

	// Normalized montage time during which the authored pose is aligned to the obstacle top.
	UPROPERTY(EditAnywhere, Category = Traversal)
	FVector2D SupportPhase = FVector2D::ZeroVector;

	// Distance from the front edge to the character origin in the pose that grips it.
	UPROPERTY(EditAnywhere, Category = Traversal, meta = (Units = "cm"))
	float SupportDistance = 0.0f;

	// Normalized montage times for clearing the top, crossing it and reaching the floor.
	UPROPERTY(EditAnywhere, Category = Traversal)
	FVector CapsulePhaseEnds = FVector::ZeroVector;
};

struct FTraversalCandidate
{
	float Height = 0.0f;
	FVector Start = FVector::ZeroVector;
	FTransform StartPose = FTransform::Identity;
	float StartPoseBlendTime = 0.0f;
	FVector SupportEdge = FVector::ZeroVector;
	FVector AboveStart = FVector::ZeroVector;
	FVector AboveLanding = FVector::ZeroVector;
	FVector Landing = FVector::ZeroVector;
};
