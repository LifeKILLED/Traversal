#include "TraversalPermissionVolume.h"

#include "Components/BoxComponent.h"

ATraversalPermissionVolume::ATraversalPermissionVolume()
{
	Bounds = CreateDefaultSubobject<UBoxComponent>(TEXT("Bounds"));
	SetRootComponent(Bounds);
	Bounds->SetBoxExtent(FVector(100.0f));
	Bounds->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Bounds->SetHiddenInGame(true);
}

bool ATraversalPermissionVolume::ContainsPoint(const FVector& Point) const
{
	const FVector LocalPoint = Bounds->GetComponentTransform().InverseTransformPosition(Point);
	return FBox(-Bounds->GetUnscaledBoxExtent(), Bounds->GetUnscaledBoxExtent()).IsInsideOrOn(LocalPoint);
}

ETraversalPermission ATraversalPermissionVolume::GetPermission(ETraversalAction Action) const
{
	return Action == ETraversalAction::Vault ? Vault : Mantle;
}
