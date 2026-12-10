#if WITH_DEV_AUTOMATION_TESTS

#include "AbilitySystemComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMeshActor.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "Tests/AutomationCommon.h"
#include "UnrealClient.h"
#include "../TraversalAbility.h"
#include "../TraversalCharacter.h"
#include "../TraversalComponent.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTraversalSmokeTest, "Traversal.Gameplay.Smoke",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

namespace
{
	struct FTraversalScenario
	{
		const TCHAR* Name;
		double LaneY;
		double ApproachSpeed;
		const TCHAR* Sequence;
		bool bCancel = false;
	};

	const FTraversalScenario Scenarios[] = {
		{ TEXT("Walk vault"), -640, 180, TEXT("GA_Guard_Vault_1m") },
		{ TEXT("Run vault"), -640, 500, TEXT("GA_Guard_Vault_Run_1m") },
		{ TEXT("Low mantle"), -320, 0, TEXT("GA_Guard_Mantle_1m_Up") },
		{ TEXT("High mantle"), 0, 0, TEXT("GA_Guard_Mantle_1_5m_Up") },
		{ TEXT("Mantle starts below floor"), -870, 0, TEXT("GA_Guard_Mantle_1m_Up") },
		{ TEXT("Unmarked"), 320, 0, nullptr },
		{ TEXT("Blocked landing"), 640, 0, nullptr },
		{ TEXT("Cancellation"), -320, 0, TEXT("GA_Guard_Mantle_1m_Up"), true }
	};

	class FRunTraversalScenarios : public IAutomationLatentCommand
	{
	public:
		explicit FRunTraversalScenarios(FAutomationTestBase& InTest)
			: Test(InTest)
		{
		}

		virtual bool Update() override
		{
			UWorld* World = AutomationCommon::GetAnyGameWorld();
			ATraversalCharacter* Character = Cast<ATraversalCharacter>(UGameplayStatics::GetPlayerPawn(World, 0));
			if (!Test.TestNotNull(TEXT("TraversalTestMap spawned the project character"), Character))
			{
				return true;
			}

			const FTraversalScenario& Scenario = Scenarios[Index];
			const FString Name(Scenario.Name);
			UCapsuleComponent* Capsule = Character->GetCapsuleComponent();
			UCharacterMovementComponent* Movement = Character->GetCharacterMovement();
			UAnimInstance* AnimInstance = Character->GetMesh()->GetAnimInstance();
			UAbilitySystemComponent* ASC = Character->GetAbilitySystemComponent();
			const double StartX = Name == TEXT("Low mantle") ? -55.0 : -86.0;
			const FVector Start(StartX, Scenario.LaneY, Capsule->GetScaledCapsuleHalfHeight() + 2.4);
			const bool bCapture = Name == TEXT("Low mantle")
				&& FParse::Param(FCommandLine::Get(), TEXT("TraversalCapture"));

			if (!bStarted)
			{
				if (Index == 0)
				{
					AStaticMeshActor* Platform = World->SpawnActor<AStaticMeshActor>(
						FVector(110, -870, 45), FRotator::ZeroRotator);
					UStaticMeshComponent* PlatformMesh = Platform->GetStaticMeshComponent();
					PlatformMesh->SetMobility(EComponentMobility::Movable);
					Platform->SetActorScale3D(FVector(2.4, 1.5, 0.9));
					PlatformMesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
					PlatformMesh->SetCollisionProfileName(TEXT("BlockAll"));
					PlatformMesh->SetMobility(EComponentMobility::Static);
					Platform->Tags.Add(UTraversalComponent::MantleAllowTag);
				}

				Character->SetActorLocationAndRotation(
					Start, FRotator(0, 75, 0), false, nullptr, ETeleportType::TeleportPhysics);
				Character->GetController()->SetControlRotation(FRotator::ZeroRotator);
				Movement->SetMovementMode(MOVE_Walking);
				Movement->Velocity = FVector(Scenario.ApproachSpeed, 0, 0);
				SavedCollision = Capsule->GetCollisionEnabled();
				SavedRootMotionMode = AnimInstance->RootMotionMode;
				bSavedPhysicsInteraction = Movement->bEnablePhysicsInteraction;
				FTraversalCandidate Candidate;
				Character->GetTraversalComponent().FindTraversalCandidate(Candidate);
				ExpectedStart = Candidate.StartPose.GetLocation();
				ExpectedRotation = Candidate.StartPose.GetRotation();
				ValidatedLanding = Candidate.Landing;
				ASC->TryActivateAbilityByClass(UTraversalAbility::StaticClass());
				const bool bActive = ASC->HasMatchingGameplayTag(TAG_State_Traversal);
				Test.TestEqual(Name + TEXT(": active state"), bActive, Scenario.Sequence != nullptr);
				if (!bActive)
				{
					Test.TestTrue(Name + TEXT(": no movement on rejection"), Character->GetActorLocation().Equals(Start, 0.1));
					return NextScenario();
				}

				Test.TestTrue(Name + TEXT(": montage starts at the checked position"),
					Character->GetActorLocation().Equals(ExpectedStart, 0.1));
				Test.TestTrue(Name + TEXT(": collision is off at the start pose"),
					Capsule->GetCollisionEnabled() == ECollisionEnabled::NoCollision);
				if (Name == TEXT("Mantle starts below floor"))
				{
					Test.TestTrue(Name + TEXT(": exact start is below the ground, without depenetration"),
						FMath::IsNearlyEqual(Capsule->GetComponentLocation().Z, Start.Z - 10.0, 0.5));
				}
				const bool bVault = FStringView(Scenario.Sequence).Contains(TEXT("Vault"));
				const double EdgeX = bVault ? -18.0 : -10.0;
				const double Gap = EdgeX - Character->GetActorLocation().X - Capsule->GetScaledCapsuleRadius();
				Test.TestTrue(Name + TEXT(": correct gap from the capsule to the wall"),
					FMath::IsNearlyEqual(Gap, bVault ? 0.0 : 50.0, 0.02));
				Test.TestTrue(Name + TEXT(": turned immediately"),
					Character->GetActorQuat().Equals(ExpectedRotation, 0.001));
				bStarted = true;
				Deadline = World->GetTimeSeconds() + 10.0;
				return false;
			}

			if (!Montage)
			{
				Montage = AnimInstance->GetCurrentActiveMontage();
				if (!Montage)
				{
					if (ASC->HasMatchingGameplayTag(TAG_State_Traversal) && World->GetTimeSeconds() < Deadline)
					{
						return false;
					}
					Test.AddError(Name + TEXT(": alignment never started the montage"));
					ASC->CancelAllAbilities();
					return NextScenario();
				}
				const UAnimSequenceBase* Sequence = Montage ? Montage->GetFirstAnimReference() : nullptr;
				Test.TestEqual(Name + TEXT(": selected sequence"), GetNameSafe(Sequence), FString(Scenario.Sequence));
				if (!Test.TestNotNull(Name + TEXT(": source sequence"), Sequence))
				{
					ASC->CancelAllAbilities();
					return NextScenario();
				}
				Test.TestTrue(Name + TEXT(": source sequence has Root Motion"), Sequence->HasRootMotion());
				const FVector RootDelta = Sequence->ExtractRootMotionFromRange(0, Montage->GetPlayLength()).GetTranslation();
				ExpectedEnd = ExpectedStart + Character->GetMesh()->GetComponentTransform().TransformVector(RootDelta);
				Test.TestTrue(Name + TEXT(": root travel aims across the obstacle"),
					(ExpectedEnd - ExpectedStart).GetSafeNormal2D().Equals(FVector::ForwardVector, 0.02));
				Test.TestTrue(
					Name + TEXT(": collision disabled"),
					Capsule->GetCollisionEnabled() == ECollisionEnabled::NoCollision);
				Test.TestFalse(Name + TEXT(": physics interaction disabled"), Movement->bEnablePhysicsInteraction);
				Test.TestTrue(
					Name + TEXT(": montage-only Root Motion"),
					AnimInstance->RootMotionMode == ERootMotionMode::RootMotionFromMontagesOnly);
				Test.TestFalse(
					Name + TEXT(": repeated input rejected"),
					ASC->TryActivateAbilityByClass(UTraversalAbility::StaticClass()));
				return false;
			}

			if (ASC->HasMatchingGameplayTag(TAG_State_Traversal))
			{
				const FAnimMontageInstance* RunningInstance = AnimInstance->GetInstanceForMontage(Montage);
				if (RunningInstance)
				{
					const FVector Root = Montage->ExtractRootMotionFromTrackRange(
						0.0f, RunningInstance->GetPosition()).GetTranslation();
					const FVector Expected = ExpectedStart
						+ Character->GetMesh()->GetComponentTransform().TransformVector(Root);
					const double Error = FVector::Dist(Character->GetActorLocation(), Expected);
					MaxRootDeviation = FMath::Max(MaxRootDeviation, Error);
				}
				Test.TestTrue(Name + TEXT(": collision stays disabled through the transition"),
					Capsule->GetCollisionEnabled() == ECollisionEnabled::NoCollision);
				const FAnimMontageInstance* Instance = AnimInstance->GetInstanceForMontage(Montage);
				if (Instance && Instance->GetDesiredWeight() == 0.0f && Instance->GetWeight() > 0.0f)
				{
					bSawBlendOut = true;
				}

				const float Progress = AnimInstance->Montage_GetPosition(Montage) / Montage->GetPlayLength();
				if (Progress > 0.15f && Scenario.bCancel)
				{
					const FVector BeforeCancel = Character->GetActorLocation();
					ASC->CancelAllAbilities();
					CheckRestored(Name, *Character);
					Test.TestTrue(Name + TEXT(": cancellation does not reposition XY"),
						FVector::Dist2D(BeforeCancel, Character->GetActorLocation()) <= 0.01);
					return NextScenario();
				}
				if (Progress > 0.45f && bCapture && !bCaptured)
				{
					FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(
						FPaths::ProjectSavedDir() / TEXT("TraversalRootMotion.png")), false, false);
					bCaptured = true;
				}
				if (World->GetTimeSeconds() < Deadline)
				{
					return false;
				}
				Test.AddError(Name + TEXT(": ability did not finish"));
				ASC->CancelAllAbilities();
				return NextScenario();
			}

			const FVector End = Character->GetActorLocation();
			Test.TestTrue(Name + TEXT(": follows the complete root trajectory"), MaxRootDeviation < 0.1);
			Test.AddInfo(FString::Printf(TEXT("%s: maximum Root Motion error %.4f cm"), *Name, MaxRootDeviation));
			Test.TestTrue(Name + TEXT(": observed blend-out before restoring collision"), bSawBlendOut);
			Test.TestFalse(Name + TEXT(": montage has fully ended"),
				AnimInstance->Montage_IsActive(Montage));
			Test.TestFalse(Name + TEXT(": cancellation scenario reached normal completion"), Scenario.bCancel);
			Test.TestTrue(Name + TEXT(": horizontal endpoint follows authored Root Motion"),
				FVector::Dist2D(End, ExpectedEnd) <= 1.0);
			Test.TestTrue(Name + TEXT(": landing height matches the validated capsule"),
				FMath::IsNearlyEqual(End.Z, ValidatedLanding.Z, 1.0));
			Test.AddInfo(FString::Printf(TEXT("%s: endpoint %s, expected %s"), *Name,
				*End.ToCompactString(), *ExpectedEnd.ToCompactString()));
			CheckRestored(Name, *Character);
			return NextScenario();
		}

	private:
		void CheckRestored(const FString& Name, const ATraversalCharacter& Character)
		{
			const UCapsuleComponent* Capsule = Character.GetCapsuleComponent();
			const UCharacterMovementComponent* Movement = Character.GetCharacterMovement();
			Test.TestTrue(Name + TEXT(": restored collision"), Capsule->GetCollisionEnabled() == SavedCollision);
			Test.TestEqual(
				Name + TEXT(": restored physics interaction"),
				static_cast<bool>(Movement->bEnablePhysicsInteraction), bSavedPhysicsInteraction);
			Test.TestTrue(
				Name + TEXT(": restored Root Motion mode"),
				Character.GetMesh()->GetAnimInstance()->RootMotionMode == SavedRootMotionMode);
			Test.TestTrue(
				Name + TEXT(": restored ground or air movement"),
				Movement->IsMovingOnGround() || Movement->IsFalling());

			const FCollisionQueryParams Query(SCENE_QUERY_STAT(TraversalSmoke), false, &Character);
			const FCollisionResponseParams Response(Capsule->GetCollisionResponseToChannels());
			Test.TestFalse(
				Name + TEXT(": capsule is clear after restoration"),
				Character.GetWorld()->OverlapBlockingTestByChannel(
					Capsule->GetComponentLocation(), Capsule->GetComponentQuat(),
					Capsule->GetCollisionObjectType(), Capsule->GetCollisionShape(), Query, Response));
		}

		bool NextScenario()
		{
			bStarted = false;
			bCaptured = false;
			bSawBlendOut = false;
			MaxRootDeviation = 0.0;
			Montage = nullptr;
			return ++Index == UE_ARRAY_COUNT(Scenarios);
		}

		FAutomationTestBase& Test;
		int32 Index = 0;
		bool bStarted = false;
		bool bCaptured = false;
		bool bSawBlendOut = false;
		double MaxRootDeviation = 0.0;
		bool bSavedPhysicsInteraction = false;
		const UAnimMontage* Montage = nullptr;
		ECollisionEnabled::Type SavedCollision = ECollisionEnabled::NoCollision;
		TEnumAsByte<ERootMotionMode::Type> SavedRootMotionMode = ERootMotionMode::NoRootMotionExtraction;
		FVector ExpectedEnd = FVector::ZeroVector;
		FVector ExpectedStart = FVector::ZeroVector;
		FQuat ExpectedRotation = FQuat::Identity;
		FVector ValidatedLanding = FVector::ZeroVector;
		double Deadline = 0.0;
	};
}

bool FTraversalSmokeTest::RunTest(const FString& Parameters)
{
	if (AutomationOpenMap(TEXT("/Game/ThirdPerson/Maps/TraversalTestMap")))
	{
		ADD_LATENT_AUTOMATION_COMMAND(FRunTraversalScenarios(*this));
		return true;
	}
	AddError(TEXT("Could not open TraversalTestMap"));
	return false;
}

#endif
