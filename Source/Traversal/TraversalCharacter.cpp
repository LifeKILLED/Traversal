// Copyright Epic Games, Inc. All Rights Reserved.

#include "TraversalCharacter.h"
#include "AbilitySystemComponent.h"
#include "TraversalAbility.h"
#include "TraversalComponent.h"
#include "CameraPivotOffsetComponent.h"
#include "Engine/LocalPlayer.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "GameFramework/Controller.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputActionValue.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY(LogTemplateCharacter);

//////////////////////////////////////////////////////////////////////////
// ATraversalCharacter

ATraversalCharacter::ATraversalCharacter()
{
	AbilitySystemComponent = CreateDefaultSubobject<UAbilitySystemComponent>(TEXT("AbilitySystemComponent"));
	TraversalComponent = CreateDefaultSubobject<UTraversalComponent>(TEXT("TraversalComponent"));
	CameraPivotOffset = CreateDefaultSubobject<UCameraPivotOffsetComponent>(TEXT("CameraPivotOffset"));
	TraversalAbilityClass = UTraversalAbility::StaticClass();

	// Set size for collision capsule
	GetCapsuleComponent()->InitCapsuleSize(42.f, 96.0f);
		
	// Don't rotate when the controller rotates. Let that just affect the camera.
	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;

	// Configure character movement
	GetCharacterMovement()->bOrientRotationToMovement = true; // Character moves in the direction of input...	
	GetCharacterMovement()->RotationRate = FRotator(0.0f, 500.0f, 0.0f); // ...at this rotation rate

	// Note: For faster iteration times these variables, and many more, can be tweaked in the Character Blueprint
	// instead of recompiling to adjust them
	GetCharacterMovement()->JumpZVelocity = 700.f;
	GetCharacterMovement()->AirControl = 0.35f;
	GetCharacterMovement()->MaxWalkSpeed = 500.f;
	GetCharacterMovement()->MinAnalogWalkSpeed = 20.f;
	GetCharacterMovement()->BrakingDecelerationWalking = 2000.f;
	GetCharacterMovement()->BrakingDecelerationFalling = 1500.0f;

	// Create a camera boom (pulls in towards the player if there is a collision)
	CameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
	CameraBoom->SetupAttachment(RootComponent);
	CameraBoom->TargetArmLength = 400.0f; // The camera follows at this distance behind the character	
	CameraBoom->bUsePawnControlRotation = true; // Rotate the arm based on the controller

	// Create a follow camera
	FollowCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FollowCamera"));
	FollowCamera->SetupAttachment(CameraBoom, USpringArmComponent::SocketName); // Attach the camera to the end of the boom and let the boom adjust to match the controller orientation
	FollowCamera->bUsePawnControlRotation = false; // Camera does not rotate relative to arm

	// Note: The skeletal mesh and anim blueprint references on the Mesh component (inherited from Character) 
	// are set in the derived blueprint asset named ThirdPersonCharacter (to avoid direct content references in C++)
}

//////////////////////////////////////////////////////////////////////////
// Input

UAbilitySystemComponent* ATraversalCharacter::GetAbilitySystemComponent() const
{
	return AbilitySystemComponent;
}

UTraversalComponent& ATraversalCharacter::GetTraversalComponent()
{
	return *TraversalComponent;
}

void ATraversalCharacter::BeginPlay()
{
	Super::BeginPlay();
	GetCapsuleComponent()->OnComponentHit.AddDynamic(this, &ATraversalCharacter::OnTraversalHit);
	CameraPivotOffset->Initialize(CameraBoom, GetCharacterMovement());
	NormalWalkSpeed = GetCharacterMovement()->MaxWalkSpeed;
	AbilitySystemComponent->InitAbilityActorInfo(this, this);
	if (HasAuthority())
	{
		AbilitySystemComponent->GiveAbility(FGameplayAbilitySpec(TraversalAbilityClass));
	}
}

void ATraversalCharacter::NotifyControllerChanged()
{
	Super::NotifyControllerChanged();

	// Add Input Mapping Context
	if (APlayerController* PlayerController = Cast<APlayerController>(Controller))
	{
		if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PlayerController->GetLocalPlayer()))
		{
			Subsystem->AddMappingContext(DefaultMappingContext, 0);
		}
	}
}

void ATraversalCharacter::UnPossessed()
{
	if (APlayerController* PlayerController = Cast<APlayerController>(Controller))
	{
		if (UEnhancedInputLocalPlayerSubsystem* Subsystem =
			ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PlayerController->GetLocalPlayer()))
		{
			Subsystem->RemoveMappingContext(DefaultMappingContext);
		}
	}
	StopSlowWalk();
	AbilitySystemComponent->CancelAllAbilities();
	Super::UnPossessed();
}

void ATraversalCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	if (UEnhancedInputComponent* EnhancedInputComponent = Cast<UEnhancedInputComponent>(PlayerInputComponent))
	{
		EnhancedInputComponent->BindAction(JumpAction, ETriggerEvent::Started, this, &ATraversalCharacter::TryJumpOrTraversal);
		EnhancedInputComponent->BindAction(JumpAction, ETriggerEvent::Completed, this, &ACharacter::StopJumping);
		EnhancedInputComponent->BindAction(MoveAction, ETriggerEvent::Triggered, this, &ATraversalCharacter::Move);
		EnhancedInputComponent->BindActionValue(MoveAction);
		EnhancedInputComponent->BindAction(LookAction, ETriggerEvent::Triggered, this, &ATraversalCharacter::Look);

		EnhancedInputComponent->BindAction(WalkAction, ETriggerEvent::Started, this, &ATraversalCharacter::StartSlowWalk);
		EnhancedInputComponent->BindAction(WalkAction, ETriggerEvent::Completed, this, &ATraversalCharacter::StopSlowWalk);
		EnhancedInputComponent->BindAction(WalkAction, ETriggerEvent::Canceled, this, &ATraversalCharacter::StopSlowWalk);
	}
	else
	{
		UE_LOG(LogTemplateCharacter, Error, TEXT("'%s' Failed to find an Enhanced Input component! This template is built to use the Enhanced Input system. If you intend to use the legacy system, then you will need to update this C++ file."), *GetNameSafe(this));
	}
}

void ATraversalCharacter::TryJumpOrTraversal()
{
	const FVector2D Input = CastChecked<UEnhancedInputComponent>(InputComponent)->GetBoundActionValue(MoveAction).Get<FVector2D>();
	const FRotator Yaw(0.0, GetControlRotation().Yaw, 0.0);
	FVector Direction = FRotationMatrix(Yaw).GetUnitAxis(EAxis::X) * Input.Y
		+ FRotationMatrix(Yaw).GetUnitAxis(EAxis::Y) * Input.X;
	if (Direction.IsNearlyZero())
	{
		Direction = Yaw.Vector();
	}
	if (GetCharacterMovement()->IsMovingOnGround() && TryTraversal(Direction.GetSafeNormal()))
	{
		return;
	}
	if (CanJump())
	{
		bJumpedFromGround = true;
	}
	Jump();
}

bool ATraversalCharacter::TryTraversal(const FVector& Direction, const FHitResult* Contact)
{
	TraversalComponent->PreparedAnimation = TraversalComponent->FindTraversalCandidate(
		TraversalComponent->PreparedCandidate, Direction, Contact);
	return TraversalComponent->PreparedAnimation
		&& AbilitySystemComponent->TryActivateAbilityByClass(TraversalAbilityClass);
}

void ATraversalCharacter::OnTraversalHit(UPrimitiveComponent* HitComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComponent, FVector NormalImpulse, const FHitResult& Hit)
{
	if (bJumpedFromGround && !bTraversalContactPending && GetCharacterMovement()->IsFalling()
		&& FMath::Abs(Hit.ImpactNormal.Z) < 0.3f)
	{
		bTraversalContactPending = true;
		GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this, Hit]()
		{
			bTraversalContactPending = false;
			if (bJumpedFromGround && GetCharacterMovement()->IsFalling()
				&& TryTraversal(-Hit.ImpactNormal.GetSafeNormal2D(), &Hit))
			{
				bJumpedFromGround = false;
			}
		}));
	}
}

void ATraversalCharacter::Landed(const FHitResult& Hit)
{
	bJumpedFromGround = false;
	Super::Landed(Hit);
}

void ATraversalCharacter::StartSlowWalk()
{
	GetCharacterMovement()->MaxWalkSpeed = SlowWalkSpeed;
}

void ATraversalCharacter::StopSlowWalk()
{
	GetCharacterMovement()->MaxWalkSpeed = NormalWalkSpeed;
}

void ATraversalCharacter::Move(const FInputActionValue& Value)
{
	if (AbilitySystemComponent->HasMatchingGameplayTag(TAG_State_Traversal))
	{
		return;
	}
	// input is a Vector2D
	FVector2D MovementVector = Value.Get<FVector2D>();

	if (Controller != nullptr)
	{
		// find out which way is forward
		const FRotator Rotation = Controller->GetControlRotation();
		const FRotator YawRotation(0, Rotation.Yaw, 0);

		// get forward vector
		const FVector ForwardDirection = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::X);
	
		// get right vector 
		const FVector RightDirection = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::Y);

		// add movement 
		AddMovementInput(ForwardDirection, MovementVector.Y);
		AddMovementInput(RightDirection, MovementVector.X);
	}
}

void ATraversalCharacter::Look(const FInputActionValue& Value)
{
	// input is a Vector2D
	FVector2D LookAxisVector = Value.Get<FVector2D>();

	if (Controller != nullptr)
	{
		// add yaw and pitch input to controller
		AddControllerYawInput(LookAxisVector.X);
		AddControllerPitchInput(LookAxisVector.Y);
	}
}
