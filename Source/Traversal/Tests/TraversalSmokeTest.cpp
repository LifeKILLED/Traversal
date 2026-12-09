#if WITH_DEV_AUTOMATION_TESTS

#include "AbilitySystemComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/CapsuleComponent.h"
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
				ExpectedStart = Candidate.MontageStart;
				ValidatedLanding = Candidate.Landing;
				if (Name == TEXT("Low mantle"))
				{
					Test.TestTrue(Name + TEXT(": backs off before the montage"), ExpectedStart.X < Start.X);
				}
				ASC->TryActivateAbilityByClass(UTraversalAbility::StaticClass());
				const bool bActive = ASC->HasMatchingGameplayTag(TAG_State_Traversal);
				Test.TestEqual(Name + TEXT(": active state"), bActive, Scenario.Sequence != nullptr);
				if (!bActive)
				{
					Test.TestTrue(Name + TEXT(": no movement on rejection"), Character->GetActorLocation().Equals(Start, 0.1));
					return NextScenario();
				}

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
				Test.TestTrue(Name + TEXT(": aligned across the obstacle regardless of initial mesh yaw"),
					Character->GetActorForwardVector().Equals(FVector::ForwardVector, 0.02));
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
				const float Progress = AnimInstance->Montage_GetPosition(Montage) / Montage->GetPlayLength();
				if (Progress > 0.45f && Scenario.bCancel)
				{
					ASC->CancelAllAbilities();
					CheckRestored(Name, *Character);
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
			Test.TestFalse(Name + TEXT(": cancellation scenario reached normal completion"), Scenario.bCancel);
			if (FStringView(Scenario.Sequence).Contains(TEXT("Vault")))
			{
				Test.TestTrue(Name + TEXT(": reached the validated landing capsule"), End.Equals(ValidatedLanding, 1.0));
			}
			else
			{
				Test.TestTrue(Name + TEXT(": endpoint follows the authored Root Motion"), End.Equals(ExpectedEnd, 5.0));
			}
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
			Montage = nullptr;
			return ++Index == UE_ARRAY_COUNT(Scenarios);
		}

		FAutomationTestBase& Test;
		int32 Index = 0;
		bool bStarted = false;
		bool bCaptured = false;
		bool bSavedPhysicsInteraction = false;
		const UAnimMontage* Montage = nullptr;
		ECollisionEnabled::Type SavedCollision = ECollisionEnabled::NoCollision;
		TEnumAsByte<ERootMotionMode::Type> SavedRootMotionMode = ERootMotionMode::NoRootMotionExtraction;
		FVector ExpectedEnd = FVector::ZeroVector;
		FVector ExpectedStart = FVector::ZeroVector;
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
