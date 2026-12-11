#pragma once

#include "Components/ActorComponent.h"
#include "CameraPivotOffsetComponent.generated.h"

class USpringArmComponent;

UCLASS(ClassGroup = Camera, meta = (BlueprintSpawnableComponent))
class UCameraPivotOffsetComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UCameraPivotOffsetComponent();

	UFUNCTION(BlueprintCallable, Category = Camera)
	void Initialize(USpringArmComponent* InCameraBoom, UActorComponent* UpdateAfter);

	UFUNCTION(BlueprintCallable, Category = Camera)
	void BeginOffset(FVector WorldOffset, bool bLimitHeight, float MinimumWorldHeight);

	void PrepareForTeleport(const FVector& NewBoomLocation);

	UFUNCTION(BlueprintCallable, Category = Camera)
	void EndOffset();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType,
		FActorComponentTickFunction* ThisTickFunction) override;

private:
	UPROPERTY(EditAnywhere, Category = Camera, meta = (ClampMin = "0.01"))
	float InterpolationSpeed = 6.0f;

	UPROPERTY(Transient)
	TObjectPtr<USpringArmComponent> CameraBoom;

	FVector SavedTargetOffset = FVector::ZeroVector;
	FVector SmoothedOrigin = FVector::ZeroVector;
	FVector DesiredOffset = FVector::ZeroVector;
	float MinimumOriginHeight = 0.0f;
	bool bOffsetActive = false;
	bool bLimitOriginHeight = false;
	bool bReturning = false;
};
