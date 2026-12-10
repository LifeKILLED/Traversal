#include "TraversalMoveTask.h"

#include "Components/SkeletalMeshComponent.h"
#include "UObject/UnrealType.h"

void UTraversalMoveTask::DisableFootIK()
{
	Mesh->HandleExistingParallelEvaluationTask(true, true);

	for (TFieldIterator<FStructProperty> It(AnimInstance->GetClass()); It; ++It)
	{
		FStructProperty* NodeProperty = *It;
		UScriptStruct* NodeType = NodeProperty->Struct;
		if (NodeType->GetFName() != TEXT("AnimNode_ControlRig"))
		{
			continue;
		}

		void* Node = NodeProperty->ContainerPtrToValuePtr<void>(AnimInstance);
		const FClassProperty* RigClassProperty = FindFProperty<FClassProperty>(NodeType, TEXT("ControlRigClass"));
		const UClass* RigClass = Cast<UClass>(RigClassProperty->GetObjectPropertyValue_InContainer(Node));
		if (!RigClass || RigClass->GetFName() != TEXT("CR_Mannequin_BasicFootIK_C"))
		{
			continue;
		}

		// The engine exposes execution as a reflected property on the Control Rig node.
		// Disabling execution preserves its incoming montage pose.
		const FBoolProperty* Execute = FindFProperty<FBoolProperty>(NodeType, TEXT("bExecute"));
		SavedFootIKExecution.Add(NodeProperty->GetFName(), Execute->GetPropertyValue_InContainer(Node));
		Execute->SetPropertyValue_InContainer(Node, false);
	}
}

void UTraversalMoveTask::RestoreFootIK()
{
	if (!IsValid(Mesh) || !IsValid(AnimInstance))
	{
		return;
	}

	Mesh->HandleExistingParallelEvaluationTask(true, true);

	for (const TPair<FName, bool>& Saved : SavedFootIKExecution)
	{
		const FStructProperty* NodeProperty = FindFProperty<FStructProperty>(AnimInstance->GetClass(), Saved.Key);
		void* Node = NodeProperty->ContainerPtrToValuePtr<void>(AnimInstance);
		const FBoolProperty* Execute = FindFProperty<FBoolProperty>(NodeProperty->Struct, TEXT("bExecute"));
		Execute->SetPropertyValue_InContainer(Node, Saved.Value);
	}

	SavedFootIKExecution.Empty();
}
