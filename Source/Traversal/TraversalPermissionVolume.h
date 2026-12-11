#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TraversalTypes.h"
#include "TraversalPermissionVolume.generated.h"

class UBoxComponent;

UENUM(BlueprintType)
enum class ETraversalPermission : uint8
{
	UseSurface,
	Allow,
	Deny
};

UCLASS(Blueprintable)
class ATraversalPermissionVolume : public AActor
{
	GENERATED_BODY()

public:
	ATraversalPermissionVolume();

	bool ContainsPoint(const FVector& Point) const;
	ETraversalPermission GetPermission(ETraversalAction Action) const;
	int32 GetPriority() const { return Priority; }

private:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = Traversal, meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UBoxComponent> Bounds;

	UPROPERTY(EditAnywhere, Category = Traversal)
	ETraversalPermission Vault = ETraversalPermission::UseSurface;

	UPROPERTY(EditAnywhere, Category = Traversal)
	ETraversalPermission Mantle = ETraversalPermission::UseSurface;

	UPROPERTY(EditAnywhere, Category = Traversal)
	int32 Priority = 0;
};
