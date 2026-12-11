#include "CameraPivotOffsetComponent.h"

#include "GameFramework/SpringArmComponent.h"

UCameraPivotOffsetComponent::UCameraPivotOffsetComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

void UCameraPivotOffsetComponent::Initialize(USpringArmComponent* InCameraBoom, UActorComponent* UpdateAfter)
{
	CameraBoom = InCameraBoom;
	AddTickPrerequisiteComponent(UpdateAfter);
	CameraBoom->AddTickPrerequisiteComponent(this);
}

void UCameraPivotOffsetComponent::BeginOffset(FVector WorldOffset, bool bLimitHeight, float MinimumWorldHeight)
{
	if (!bOffsetActive && !bReturning)
	{
		SavedTargetOffset = CameraBoom->TargetOffset;
	}
	SmoothedOrigin = CameraBoom->GetComponentLocation() + CameraBoom->TargetOffset;

	DesiredOffset = WorldOffset;
	bLimitOriginHeight = bLimitHeight;
	MinimumOriginHeight = MinimumWorldHeight;
	bOffsetActive = true;
	bReturning = false;
}

void UCameraPivotOffsetComponent::EndOffset()
{
	bOffsetActive = false;
	bReturning = true;
}

void UCameraPivotOffsetComponent::PrepareForTeleport(const FVector& NewBoomLocation)
{
	CameraBoom->TargetOffset = SmoothedOrigin - NewBoomLocation;
}

void UCameraPivotOffsetComponent::TickComponent(float DeltaTime, ELevelTick TickType,
	FActorComponentTickFunction* ThisTickFunction)
{
	if (bOffsetActive)
	{
		FVector DesiredOrigin = CameraBoom->GetComponentLocation() + SavedTargetOffset + DesiredOffset;
		if (bLimitOriginHeight)
		{
			DesiredOrigin.Z = FMath::Max(DesiredOrigin.Z, MinimumOriginHeight);
		}
		SmoothedOrigin = FMath::VInterpTo(SmoothedOrigin, DesiredOrigin, DeltaTime, InterpolationSpeed);
		CameraBoom->TargetOffset = SmoothedOrigin - CameraBoom->GetComponentLocation();
	}
	else if (bReturning)
	{
		CameraBoom->TargetOffset = FMath::VInterpTo(
			CameraBoom->TargetOffset, SavedTargetOffset, DeltaTime, InterpolationSpeed);
		SmoothedOrigin = CameraBoom->GetComponentLocation() + CameraBoom->TargetOffset;
		if (CameraBoom->TargetOffset.Equals(SavedTargetOffset, 0.1f))
		{
			CameraBoom->TargetOffset = SavedTargetOffset;
			bReturning = false;
		}
	}

	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
}
