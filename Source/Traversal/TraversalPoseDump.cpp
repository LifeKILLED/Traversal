#include "TraversalMoveTask.h"
#include "TraversalAnimInstance.h"

#if !UE_BUILD_SHIPPING
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace
{
	TAutoConsoleVariable<int32> TraversalDump(TEXT("Traversal.Dump"), 1,
		TEXT("Write a CSV of the evaluated model pose for each traversal in Saved/TraversalDumps."));

	void AppendPosition(FString& Row, const FVector& Position)
	{
		Row += FString::Printf(TEXT(",%.3f,%.3f,%.3f"), Position.X, Position.Y, Position.Z);
	}

	void AppendBone(FString& Row, const USkeletalMeshComponent& Mesh, FName Bone)
	{
		if (Mesh.GetBoneIndex(Bone) == INDEX_NONE)
		{
			Row += TEXT(",,,,,,");
			return;
		}
		const FVector World = Mesh.GetSocketLocation(Bone);
		AppendPosition(Row, World);
		AppendPosition(Row, Mesh.GetComponentTransform().InverseTransformPosition(World));
	}
}
#endif

void UTraversalMoveTask::StartPoseDump()
{
#if !UE_BUILD_SHIPPING
	if (!TraversalDump.GetValueOnGameThread())
	{
		return;
	}
	const FAnimMontageInstance* Instance = AnimInstance->GetMontageInstanceForID(MontageInstanceId);
	PoseDumpMontage = Instance->Montage->GetName();
	PoseDump = TEXT("frame,time_s,montage,clip_s,progress,montage_weight,target_weight,visual_phase,collision_enabled,")
		TEXT("mesh_x,mesh_y,mesh_z,mesh_yaw_deg,capsule_x,capsule_y,capsule_z,ledge_x,ledge_y,ledge_z,")
		TEXT("movement_clip_s,expected_capsule_x,expected_capsule_y,expected_capsule_z,")
		TEXT("capsule_error_x,capsule_error_y,capsule_error_z,")
		TEXT("mesh_relative_error_x,mesh_relative_error_y,mesh_relative_error_z,")
		TEXT("visual_correction_x,visual_correction_y,visual_correction_z,visual_correction_yaw,")
		TEXT("pose_root_x,pose_root_y,pose_root_z,pose_root_local_x,pose_root_local_y,pose_root_local_z,")
		TEXT("pelvis_x,pelvis_y,pelvis_z,pelvis_local_x,pelvis_local_y,pelvis_local_z,")
		TEXT("movement_mode,root_motion_mode,")
		TEXT("hand_l_x,hand_l_y,hand_l_z,hand_l_local_x,hand_l_local_y,hand_l_local_z,")
		TEXT("hand_r_x,hand_r_y,hand_r_z,hand_r_local_x,hand_r_local_y,hand_r_local_z,")
		TEXT("foot_l_x,foot_l_y,foot_l_z,foot_l_local_x,foot_l_local_y,foot_l_local_z,")
		TEXT("foot_r_x,foot_r_y,foot_r_z,foot_r_local_x,foot_r_local_y,foot_r_local_z\n");
	PoseDumpHandle = Mesh->RegisterOnBoneTransformsFinalizedDelegate(
		FOnBoneTransformsFinalizedMultiCast::FDelegate::CreateUObject(this, &UTraversalMoveTask::SamplePose));
#endif
}

void UTraversalMoveTask::SamplePose()
{
#if !UE_BUILD_SHIPPING
	const FAnimMontageInstance* Instance = AnimInstance->GetMontageInstanceForID(MontageInstanceId);
	if (Instance)
	{
		LastClipTime = Instance->GetPosition();
		LastMontageWeight = Instance->GetWeight();
	}
	const double Time = LastClipTime;
	const double Progress = Time / MontageLength;
	const TCHAR* VisualPhase = TEXT("approach");
	if (Progress >= SupportPhase.X)
	{
		VisualPhase = TEXT("support");
	}
	if (Progress > SupportPhase.Y)
	{
		VisualPhase = TEXT("after_support");
	}
	if (!Instance)
	{
		VisualPhase = TEXT("idle");
	}
	else if (Instance->GetDesiredWeight() == 0.0f)
	{
		VisualPhase = TEXT("blend_out");
	}

	PoseDump += FString::Printf(
		TEXT("%llu,%.6f,%s,%.6f,%.6f,%.6f,%.6f,%s,%d"),
		GFrameCounter, GetWorld()->GetTimeSeconds(), *PoseDumpMontage,
		Time, Progress, LastMontageWeight, Instance ? Instance->GetDesiredWeight() : 0.0f, VisualPhase,
		static_cast<int32>(Capsule->GetCollisionEnabled()));
	AppendPosition(PoseDump, Mesh->GetComponentLocation());
	PoseDump += FString::Printf(TEXT(",%.3f"), Mesh->GetComponentRotation().Yaw);
	AppendPosition(PoseDump, GetAvatarActor()->GetActorLocation());
	AppendPosition(PoseDump, SupportEdge);

	PoseDump += FString::Printf(TEXT(",%.6f"), MeasuredClipTime);
	AppendPosition(PoseDump, ExpectedCapsule);
	AppendPosition(PoseDump, CapsuleDeviation);
	AppendPosition(PoseDump, Mesh->GetRelativeLocation() - InitialMeshRelative.GetLocation());
	const FTransform Correction = CastChecked<UTraversalAnimInstance>(AnimInstance)->GetStartPoseCorrection();
	AppendPosition(PoseDump, Correction.GetTranslation());
	PoseDump += FString::Printf(TEXT(",%.3f"), Correction.GetRotation().Rotator().Yaw);
	AppendBone(PoseDump, *Mesh, TEXT("root"));
	AppendBone(PoseDump, *Mesh, TEXT("pelvis"));
	PoseDump += FString::Printf(TEXT(",%d,%d"),
		static_cast<int32>(Movement->MovementMode), static_cast<int32>(AnimInstance->RootMotionMode.GetValue()));

	static const FName Bones[] = { TEXT("hand_l"), TEXT("hand_r"), TEXT("foot_l"), TEXT("foot_r") };
	for (const FName Bone : Bones)
	{
		AppendBone(PoseDump, *Mesh, Bone);
	}
	PoseDump += TEXT("\n");
#endif
}

void UTraversalMoveTask::FinishPoseDump()
{
#if !UE_BUILD_SHIPPING
	if (!PoseDumpHandle.IsValid())
	{
		return;
	}
	if (IsValid(Mesh))
	{
		Mesh->UnregisterOnBoneTransformsFinalizedDelegate(PoseDumpHandle);
	}
	const FString Directory = FPaths::ProjectSavedDir() / TEXT("TraversalDumps");
	IFileManager::Get().MakeDirectory(*Directory, true);
	const FString Filename = FString::Printf(
		TEXT("%s_%s_%s_%s.csv"),
		*FDateTime::Now().ToString(TEXT("%Y%m%d_%H%M%S")),
		*PoseDumpMontage,
		bReachedLanding ? TEXT("completed") : TEXT("interrupted"),
		*FGuid::NewGuid().ToString(EGuidFormats::Short));
	const FString Pathname = FPaths::ConvertRelativePathToFull(Directory / Filename);
	if (FFileHelper::SaveStringToFile(PoseDump, *Pathname, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
	{
		UE_LOG(LogTemp, Display, TEXT("Traversal pose dump: %s"), *Pathname);
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("Could not save traversal pose dump: %s"), *Pathname);
	}
#endif
}
