#include "Player/ShieldbreakMovementComponent.h"

#include "Components/CapsuleComponent.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "HAL/IConsoleManager.h"
#include "Player/ShieldbreakCharacter.h"

namespace ShieldbreakMovementPrivate
{
	TAutoConsoleVariable<float> CVarCoyoteTime(TEXT("sb.CoyoteTime"), -1.f,
		TEXT("Seconds after leaving a ledge that a jump still works (-1 = the movement default, 0 = off)."));
	TAutoConsoleVariable<int32> CVarSlideStepDown(TEXT("sb.SlideStepDown"), 1,
		TEXT("1: a slide drops onto a lower floor within its reach at once, like walking off a curb. 0: the old behaviour (it hovered down at the 120 uu/s glue speed)."));

	TAutoConsoleVariable<int32> CVarSlideKeepsStepDown(TEXT("sb.SlideKeepsStepDown"), 1,
		TEXT("1: a slide keeps any floor the walk would step down to (MaxStepHeight), so one crouch is one slide over a curb. ")
		TEXT("0: the old 30 cm reach (a 30-45 cm curb dropped the slide into a fall; the landing started a second slide with a second boost and scrape, or, braked below the entry speed, none)."));

	/** The old reach of FindSlideSurface's trace below the capsule (sb.SlideKeepsStepDown 0). */
	constexpr float SlideFloorReach = 30.f;
}

// ---- Network prediction: carry the sprint intent in the saved move ----

class FSavedMove_Shieldbreak : public FSavedMove_Character
{
public:
	typedef FSavedMove_Character Super;

	uint8 Saved_bWantsToSprint : 1;
	uint8 Saved_bWantsPowerJump : 1;
	float Saved_JumpCharge = 0.f;
	float Saved_CoyoteTimeLeft = 0.f;

	FSavedMove_Shieldbreak()
		: Saved_bWantsToSprint(0)
		, Saved_bWantsPowerJump(0)
	{
	}

	virtual void Clear() override
	{
		Super::Clear();
		Saved_bWantsToSprint = 0;
		Saved_bWantsPowerJump = 0;
		Saved_JumpCharge = 0.f;
		Saved_CoyoteTimeLeft = 0.f;
	}

	virtual uint8 GetCompressedFlags() const override
	{
		uint8 Result = Super::GetCompressedFlags();
		if (Saved_bWantsToSprint)
		{
			Result |= FLAG_Custom_0;
		}
		if (Saved_bWantsPowerJump)
		{
			Result |= FLAG_Custom_1;
		}
		return Result;
	}

	virtual bool CanCombineWith(const FSavedMovePtr& NewMove, ACharacter* InCharacter, float MaxDelta) const override
	{
		const FSavedMove_Shieldbreak* Other = static_cast<const FSavedMove_Shieldbreak*>(NewMove.Get());
		if (Other && (Saved_bWantsToSprint != Other->Saved_bWantsToSprint || Saved_bWantsPowerJump != Other->Saved_bWantsPowerJump))
		{
			return false;
		}
		return Super::CanCombineWith(NewMove, InCharacter, MaxDelta);
	}

	virtual void SetMoveFor(ACharacter* C, float InDeltaTime, FVector const& NewAccel, FNetworkPredictionData_Client_Character& ClientData) override
	{
		Super::SetMoveFor(C, InDeltaTime, NewAccel, ClientData);
		if (const UShieldbreakMovementComponent* Movement = C ? Cast<UShieldbreakMovementComponent>(C->GetCharacterMovement()) : nullptr)
		{
			Saved_bWantsToSprint = Movement->Safe_bWantsToSprint;
			Saved_bWantsPowerJump = Movement->Safe_bWantsPowerJump;
			Saved_JumpCharge = Movement->JumpCharge;
			Saved_CoyoteTimeLeft = Movement->CoyoteTimeLeft;
		}
	}

	virtual void PrepMoveFor(ACharacter* C) override
	{
		Super::PrepMoveFor(C);
		if (UShieldbreakMovementComponent* Movement = C ? Cast<UShieldbreakMovementComponent>(C->GetCharacterMovement()) : nullptr)
		{
			Movement->Safe_bWantsToSprint = Saved_bWantsToSprint;
			Movement->Safe_bWantsPowerJump = Saved_bWantsPowerJump;
			Movement->JumpCharge = Saved_JumpCharge;
			Movement->CoyoteTimeLeft = Saved_CoyoteTimeLeft;
		}
	}
};

class FNetworkPredictionData_Client_Shieldbreak : public FNetworkPredictionData_Client_Character
{
public:
	typedef FNetworkPredictionData_Client_Character Super;

	explicit FNetworkPredictionData_Client_Shieldbreak(const UCharacterMovementComponent& ClientMovement)
		: Super(ClientMovement)
	{
	}

	virtual FSavedMovePtr AllocateNewMove() override
	{
		return FSavedMovePtr(new FSavedMove_Shieldbreak());
	}
};

// ---- Component ----

UShieldbreakMovementComponent::UShieldbreakMovementComponent()
{
	// ~10% faster than Halo 2 with near-instant direction changes, so strafing dodges shots.
	MaxWalkSpeed = 660.f;
	MaxWalkSpeedCrouched = 260.f;
	// Snappier than Halo 2: ~2.6 m apex but only ~1.15 s of airtime (h = v^2 / 2g, t = 2v / g with g = 980 * scale).
	JumpZVelocity = 900.f;
	GravityScale = 1.6f;
	AirControl = 0.45f;
	MaxAcceleration = 6000.f;
	BrakingDecelerationWalking = 3200.f;
	GroundFriction = 8.f;
	BrakingDecelerationFalling = 0.f;
	FallingLateralFriction = 0.f;
	SetCrouchedHalfHeight(58.f);
	bCanWalkOffLedgesWhenCrouching = true;
	NetworkSmoothingMode = ENetworkSmoothingMode::Exponential;
	NetworkSimulatedSmoothLocationTime = 0.1f;
	NetworkSimulatedSmoothRotationTime = 0.05f;
	NavAgentProps.bCanCrouch = true;
	NavAgentProps.bCanJump = true;
}

FNetworkPredictionData_Client* UShieldbreakMovementComponent::GetPredictionData_Client() const
{
	if (ClientPredictionData == nullptr)
	{
		UShieldbreakMovementComponent* MutableThis = const_cast<UShieldbreakMovementComponent*>(this);
		MutableThis->ClientPredictionData = new FNetworkPredictionData_Client_Shieldbreak(*this);
		// At sprint speed a normal delayed update can exceed 1.4 m. The old
		// thresholds snapped those corrections; retain a bounded visual offset.
		MutableThis->ClientPredictionData->MaxSmoothNetUpdateDist = 256.f;
		MutableThis->ClientPredictionData->NoSmoothNetUpdateDist = 384.f;
	}
	return ClientPredictionData;
}

void UShieldbreakMovementComponent::UpdateFromCompressedFlags(uint8 Flags)
{
	Super::UpdateFromCompressedFlags(Flags);
	Safe_bWantsToSprint = (Flags & FSavedMove_Character::FLAG_Custom_0) != 0;
	Safe_bWantsPowerJump = (Flags & FSavedMove_Character::FLAG_Custom_1) != 0;
}

void UShieldbreakMovementComponent::SetSprinting(bool bSprint)
{
	Safe_bWantsToSprint = bSprint;
}

void UShieldbreakMovementComponent::SetChargingPowerJump(bool bCharge)
{
	Safe_bWantsPowerJump = bCharge;
}

void UShieldbreakMovementComponent::LaunchPowerJump()
{
	const float Fraction = GetPowerJumpCharge();
	JumpCharge = 0.f;
	// Height scales with velocity squared, so scale the launch by the square root of the height multiplier.
	Velocity.Z = JumpZVelocity * FMath::Sqrt(FMath::Lerp(1.f, PowerJumpMaxHeightScale, FMath::Clamp(Fraction, 0.f, 1.f)));
	SetMovementMode(MOVE_Falling);
}

bool UShieldbreakMovementComponent::IsSliding() const
{
	return MovementMode == MOVE_Custom && CustomMovementMode == CMOVE_Slide;
}

bool UShieldbreakMovementComponent::IsSprinting() const
{
	if (!Safe_bWantsToSprint || MovementMode != MOVE_Walking || IsCrouching() || !UpdatedComponent)
	{
		return false;
	}

	// Sprint only counts while heading roughly forward.
	FVector Direction = Velocity.GetSafeNormal2D();
	if (Direction.IsNearlyZero())
	{
		Direction = GetCurrentAcceleration().GetSafeNormal2D();
	}
	const FVector Forward = UpdatedComponent->GetForwardVector().GetSafeNormal2D();
	return FVector::DotProduct(Direction, Forward) > 0.5f;
}

float UShieldbreakMovementComponent::GetMaxSpeed() const
{
	if (IsSliding())
	{
		return SlideMaxSpeed;
	}
	if (IsChargingPowerJump() && MovementMode == MOVE_Walking)
	{
		return PowerJumpChargeSpeed;
	}
	// Objective carriers (flag / ball) move at 85%, predicted from the replicated carry state.
	const AShieldbreakCharacter* ShieldbreakOwner = Cast<AShieldbreakCharacter>(CharacterOwner);
	const float CarryScale = ShieldbreakOwner && ShieldbreakOwner->GetCarriedObjective() ? 0.85f : 1.f;
	if (IsSprinting())
	{
		return SprintSpeed * CarryScale;
	}
	return Super::GetMaxSpeed() * CarryScale;
}

bool UShieldbreakMovementComponent::IsMovingOnGround() const
{
	return Super::IsMovingOnGround() || IsSliding();
}

bool UShieldbreakMovementComponent::CanAttemptJump() const
{
	// The engine refuses jumps while bWantsToCrouch is set, which made jumping out of a slide
	// (Momentum Carry) and Halo-style crouch-jumps impossible.
	return IsJumpAllowed() && (IsMovingOnGround() || IsFalling());
}

void UShieldbreakMovementComponent::UpdateCharacterStateBeforeMovement(float DeltaSeconds)
{
	if (IsFalling())
	{
		CoyoteTimeLeft = FMath::Max(0.f, CoyoteTimeLeft - DeltaSeconds);
	}
	else
	{
		CoyoteTimeLeft = 0.f;
	}

	if (CharacterOwner)
	{
		// Crouched entry is allowed so landing from a slide-jump with crouch held chains straight into another slide.
		if (MovementMode == MOVE_Walking && !IsSliding()
			&& bWantsToCrouch && Safe_bWantsToSprint && Velocity.Size2D() >= SlideMinEntrySpeed)
		{
			EnterSlide();
		}
		else if (IsSliding() && !bWantsToCrouch)
		{
			ExitSlide(MOVE_Walking);
		}

		// Power Jump: charges while crouched on solid ground with jump held; launches on release.
		const bool bCanCharge = MovementMode == MOVE_Walking && !IsSliding() && IsCrouching();
		if (Safe_bWantsPowerJump && bCanCharge)
		{
			JumpCharge = FMath::Min(JumpCharge + DeltaSeconds, PowerJumpChargeTime);
		}
		else if (JumpCharge > 0.f)
		{
			if (!Safe_bWantsPowerJump && bCanCharge)
			{
				LaunchPowerJump();
			}
			JumpCharge = 0.f;
		}
	}

	Super::UpdateCharacterStateBeforeMovement(DeltaSeconds);
}

void UShieldbreakMovementComponent::EnterSlide()
{
	const FVector Direction = Velocity.GetSafeNormal2D();
	FVector NewVelocity = Velocity + Direction * SlideEntryBoost;
	if (NewVelocity.Size2D() > SlideMaxSpeed)
	{
		const float Z = NewVelocity.Z;
		NewVelocity = NewVelocity.GetSafeNormal2D() * SlideMaxSpeed;
		NewVelocity.Z = Z;
	}
	Velocity = NewVelocity;
	++SlideEntryCount;
	SetMovementMode(MOVE_Custom, CMOVE_Slide);
}

void UShieldbreakMovementComponent::ExitSlide(EMovementMode NewMode)
{
	SetMovementMode(NewMode);
}

void UShieldbreakMovementComponent::PhysCustom(float deltaTime, int32 Iterations)
{
	Super::PhysCustom(deltaTime, Iterations);

	if (CustomMovementMode == CMOVE_Slide)
	{
		PhysSlide(deltaTime, Iterations);
	}
}

float UShieldbreakMovementComponent::GetSlideFloorReach() const
{
	// A walk steps down anything within MaxStepHeight (FindFloor sweeps MaxStepHeight + MAX_FLOOR_DIST). With only 30 cm a
	// slide off a 30-45 cm curb lost its floor while the walk would have kept it: it fell, landed, and the held crouch
	// started a second slide. Server and owning client read the same value, so prediction is unchanged.
	return ShieldbreakMovementPrivate::CVarSlideKeepsStepDown.GetValueOnGameThread() != 0
		? FMath::Max(ShieldbreakMovementPrivate::SlideFloorReach, MaxStepHeight + MAX_FLOOR_DIST)
		: ShieldbreakMovementPrivate::SlideFloorReach;
}

bool UShieldbreakMovementComponent::FindSlideSurface(FHitResult& OutHit) const
{
	if (!CharacterOwner || !UpdatedComponent)
	{
		return false;
	}

	const UCapsuleComponent* Capsule = CharacterOwner->GetCapsuleComponent();
	const float HalfHeight = Capsule ? Capsule->GetScaledCapsuleHalfHeight() : 58.f;
	const FVector Start = UpdatedComponent->GetComponentLocation();
	const FVector End = Start - FVector(0.f, 0.f, HalfHeight + GetSlideFloorReach());

	FCollisionQueryParams Params(SCENE_QUERY_STAT(ShieldbreakSlideSurface), false, CharacterOwner);
	const bool bHit = GetWorld()->LineTraceSingleByChannel(OutHit, Start, End, ECC_Visibility, Params);
	return bHit && OutHit.ImpactNormal.Z >= GetWalkableFloorZ();
}

void UShieldbreakMovementComponent::PhysSlide(float deltaTime, int32 Iterations)
{
	if (deltaTime < MIN_TICK_TIME)
	{
		return;
	}

	FHitResult Surface;
	if (!FindSlideSurface(Surface))
	{
		ExitSlide(MOVE_Falling);
		StartNewPhysics(deltaTime, Iterations);
		return;
	}

	const FVector Normal = Surface.ImpactNormal;

	// Gravity pulls along the slope: downhill slides speed up, uphill slides bleed speed.
	Velocity += FVector::VectorPlaneProject(FVector(0.f, 0.f, GetGravityZ()), Normal) * deltaTime;

	// Lateral steering only.
	const FVector Dir2D = Velocity.GetSafeNormal2D();
	if (!Dir2D.IsNearlyZero())
	{
		const FVector Right(-Dir2D.Y, Dir2D.X, 0.f);
		const float Steer = FVector::DotProduct(GetCurrentAcceleration().GetSafeNormal2D(), Right);
		Velocity += Right * Steer * SlideSteerAcceleration * deltaTime;
	}

	// Low friction plus constant braking.
	const float Speed = Velocity.Size();
	if (Speed > KINDA_SMALL_NUMBER)
	{
		const float Decel = (SlideFriction * Speed + SlideBraking) * deltaTime;
		const float NewSpeed = FMath::Clamp(Speed - Decel, 0.f, SlideMaxSpeed);
		Velocity *= NewSpeed / Speed;
	}

	Velocity = FVector::VectorPlaneProject(Velocity, Normal);

	// Move, gluing to the floor with a small downward bias.
	Iterations++;
	bJustTeleported = false;
	const FVector OldLocation = UpdatedComponent->GetComponentLocation();
	const FQuat Rotation = UpdatedComponent->GetComponentQuat();
	const FVector Delta = (Velocity + FVector(0.f, 0.f, -120.f)) * deltaTime;

	// The glue bias usually stops the sweep on the floor itself at once. That hit is walkable, so the rest of the move
	// follows the floor and sweeps again, and a curb or stair riser is then met head on. Like walking, a slide rides
	// up anything the walk could step up, keeping its speed (it used to stop dead against the riser). Anything else
	// is slid along.
	bool bSteppedUp = false;
	FVector Remaining = Delta;
	for (int32 Pass = 0; Pass < 3 && !Remaining.IsNearlyZero(); ++Pass)
	{
		FHitResult Hit(1.f);
		SafeMoveUpdatedComponent(Remaining, Rotation, true, Hit);
		if (Hit.Time >= 1.f)
		{
			break;
		}
		HandleImpact(Hit, deltaTime, Remaining);
		const FVector Left = Remaining * (1.f - Hit.Time);
		const FVector LeftFlat(Left.X, Left.Y, 0.f);
		const bool bWalkable = IsWalkable(Hit);
		bool bStep = bSlideStepUp && !bWalkable && CanStepUp(Hit) && !LeftFlat.IsNearlyZero();
		if (bStep)
		{
			// StepUp measures the rise from CurrentFloor, which the slide doesn't otherwise keep up to date.
			FindFloor(UpdatedComponent->GetComponentLocation(), CurrentFloor, false);
			bStep = StepUp(FVector(0.f, 0.f, -1.f), LeftFlat, Hit);
		}
		if (bStep)
		{
			bSteppedUp = true;
			break;
		}
		if (bWalkable && Pass < 2)
		{
			Remaining = ComputeSlideVector(Left, 1.f, Hit.Normal, Hit);
			continue;
		}
		SlideAlongSurface(Left, 1.f, Hit.Normal, Hit, true);
		break;
	}

	if (!bJustTeleported)
	{
		const FVector Moved = (UpdatedComponent->GetComponentLocation() - OldLocation) / deltaTime;
		// Keep the planar result but never let the glue bias accumulate as vertical speed. A step-up's lift isn't
		// speed either (it would count against the slide's top speed and brake it).
		Velocity = FVector(Moved.X, Moved.Y, bSteppedUp ? FMath::Min(0.f, static_cast<float>(Velocity.Z)) : FMath::Max(Moved.Z, Velocity.Z));
	}

	// Off a curb or a small ledge the slide used to hover: the floor below was in reach, so it kept sliding, but the
	// only thing pulling it down was the 120 uu/s glue bias (a flat floor's normal cancels gravity), so a 20 cm drop
	// took ~0.15 s and ~2 m of travel at slide speed. Walking snaps straight down onto the lower floor; the slide now
	// does the same, after the velocity is taken, so the drop adds no speed. The capsule sweep (not the centre line)
	// finds the floor, so the snap never pulls the capsule into a ledge it still overhangs. Same code on the server and
	// the owning client, so prediction is unchanged; the first-person eye eases the drop (step smoothing).
	if (!bSteppedUp && !bJustTeleported && ShieldbreakMovementPrivate::CVarSlideStepDown.GetValueOnGameThread() != 0)
	{
		FindFloor(UpdatedComponent->GetComponentLocation(), CurrentFloor, false);
		if (CurrentFloor.IsWalkableFloor() && CurrentFloor.FloorDist > MAX_FLOOR_DIST
			&& CurrentFloor.FloorDist <= GetSlideFloorReach())
		{
			AdjustFloorHeight();
		}
	}

	FHitResult NewSurface;
	if (!FindSlideSurface(NewSurface))
	{
		ExitSlide(MOVE_Falling);
	}
	else if (Velocity.Size2D() < SlideExitSpeed)
	{
		ExitSlide(MOVE_Walking);
	}
}

void UShieldbreakMovementComponent::OnMovementModeChanged(EMovementMode PreviousMovementMode, uint8 PreviousCustomMode)
{
	Super::OnMovementModeChanged(PreviousMovementMode, PreviousCustomMode);

	// Super clears this for every non-walking mode; without it the crouch that follows slide entry shrinks the
	// capsule about its center, lifting the feet off the floor so the slide immediately falls.
	if (IsSliding())
	{
		bCrouchMaintainsBaseLocation = true;
	}

	const bool bWasSliding = PreviousMovementMode == MOVE_Custom && PreviousCustomMode == CMOVE_Slide;

	// Walking or sliding off a ledge (not a jump or Power Jump, which leave with upward speed) opens a short window in
	// which the jump still takes off. Every take-off clears it (AShieldbreakCharacter::OnJumped_Implementation).
	if ((PreviousMovementMode == MOVE_Walking || bWasSliding) && MovementMode == MOVE_Falling && Velocity.Z <= 1.f)
	{
		const float Override = ShieldbreakMovementPrivate::CVarCoyoteTime.GetValueOnGameThread();
		CoyoteTimeLeft = Override >= 0.f ? Override : CoyoteTime;
	}
	else if (MovementMode != MOVE_Falling)
	{
		CoyoteTimeLeft = 0.f;
	}
	if (bWasSliding && MovementMode == MOVE_Falling)
	{
		bMomentumCarry = true;
	}
	else if (MovementMode == MOVE_Walking || MovementMode == MOVE_None || IsSliding())
	{
		bMomentumCarry = false;
	}
}
