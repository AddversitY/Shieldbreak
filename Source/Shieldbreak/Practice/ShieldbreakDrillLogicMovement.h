// Movement drills D03 Slide, D04 Momentum Carry and D05 High Ledges: the factory for their rules, and the small actor that
// lets those rules see every movement frame. The director checks steps 10 times a second, but a takeoff, a ring crossed at
// 1400 uu/s or the charge a Power Jump left the ground with only exist for one frame.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Practice/ShieldbreakDrillDirector.h"
#include "ShieldbreakDrillLogicMovement.generated.h"

class AShieldbreakCharacter;

/** What the player's body did in one movement update. "Was" values are from the update before it. */
struct FDrillMotionFrame
{
	const AShieldbreakCharacter* Who = nullptr;
	float DeltaSeconds = 0.f;
	/** Feet, world space. Both are the same right after a teleport or a respawn. */
	FVector LastFeet = FVector::ZeroVector;
	FVector Feet = FVector::ZeroVector;
	FVector Velocity = FVector::ZeroVector;
	bool bBelowSlideEntrySpeed = false;
	bool bWasSliding = false;
	bool bSliding = false;
	bool bWasFalling = false;
	bool bFalling = false;
	bool bWasCarrying = false;
	bool bCarrying = false;
	bool bWasCrouched = false;
	bool bCrouched = false;
	/** 0-1. On the frame a Power Jump takes off, LastPowerCharge is the charge it was released with. */
	float LastPowerCharge = 0.f;
	float PowerCharge = 0.f;

	float GetSpeed() const { return static_cast<float>(Velocity.Size2D()); }
	bool HasStartedSlide() const { return bSliding && !bWasSliding; }
	bool HasEndedSlide() const { return bWasSliding && !bSliding; }
	/** Left the ground by jumping, not by running off an edge. */
	bool HasTakenOff() const { return bFalling && !bWasFalling && Velocity.Z > 400.0; }
	bool HasLanded() const { return bWasFalling && !bFalling; }
};

/**
 * Reports the watched character's movement frames to one listener. Only listens: it never moves anything. Spawned and owned
 * by a drill attempt (AShieldbreakDrillDirector::OwnActor); server only, like the rest of the drill logic.
 */
UCLASS(NotPlaceable, Transient)
class SHIELDBREAK_API AShieldbreakDrillMotionProbe : public AActor
{
	GENERATED_BODY()

public:
	AShieldbreakDrillMotionProbe();

	void SetListener(TFunction<void(const FDrillMotionFrame&)> NewListener) { Listener = MoveTemp(NewListener); }
	/** Switches to this character (a respawn is a new one). Does nothing if it is watched already. */
	void Watch(AShieldbreakCharacter* Character);
	/** Forgets the character and the listener. */
	void Stop();

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UFUNCTION() void HandleMoved(float DeltaSeconds, FVector OldLocation, FVector OldVelocity);

	/** Fills the current values of Frame from the watched character. */
	void Sample(const AShieldbreakCharacter& Character);

	TFunction<void(const FDrillMotionFrame&)> Listener;
	TWeakObjectPtr<AShieldbreakCharacter> Watched;
	FDrillMotionFrame Frame;
	/** Actor location at the end of the last frame, to notice teleports. */
	FVector LastLocation = FVector::ZeroVector;
};

/** The rules for D03, D04 or D05, or null for any other drill. */
TUniquePtr<FShieldbreakDrillLogic> MakeShieldbreakMovementDrillLogic(FName DrillId);
