// Body contact: what the soldier's body does when the capsule meets a wall, a railing or low cover.
// The capsule already collides correctly on every map; this only gives the animation a signal for it. A cheap sensor
// (a few pawn-channel sweeps, ten times a second at most) finds the obstacle and remembers its plane, plain math times
// the impact against that plane every frame, and springs turn it into a small pose: a torso lean, a shoulder turn and
// a lowered gun. Cosmetic only: nothing here moves the character, the camera or the aim, and nothing is replicated.
// UShieldbreakBodyAnimator owns one per soldier; UShieldbreakBodyAnimInstance applies the pose.

#pragma once

#include "CoreMinimal.h"

class ACharacter;

enum class EShieldbreakContactKind : uint8 { None, Low, Wall };

/** Sprung and capped on the game thread; plain data the anim proxy copies. */
struct FShieldbreakBodyContactPose
{
	/** Rotation vector, radians, mesh component space. */
	FVector TorsoLean = FVector::ZeroVector;
	/** Degrees about component up; positive turns +X toward +Y, as in SetTurnInPlace. */
	float ShoulderTwist = 0.f;
	/** Degrees both upper arms pitch the muzzle down (0-60). */
	float GunTuck = 0.f;

	bool IsIdentity() const
	{
		return TorsoLean.IsNearlyZero(1e-4) && FMath::Abs(ShoulderTwist) < 0.05f && GunTuck < 0.05f;
	}
};

struct FShieldbreakBodyContactInput
{
	FTransform MeshToWorld = FTransform::Identity;
	/** Where the gun points; only its heading is used. */
	FVector AimDirection = FVector::ForwardVector;
	/** The pitch the body is bent to (degrees, up positive), as passed to SetAim. */
	float AimPitch = 0.f;
	/** How far the muzzle reaches from the body's centre with the gun level (cm); 0 without a gun. */
	float GunReach = 0.f;
	/** False for a body nobody can see: no sweeps, and the pose eases back to nothing. */
	bool bAllowSweeps = false;
	/** False during actions, slides and just after a shot: the gun comes back up. */
	bool bAllowTuck = false;
};

class SHIELDBREAK_API FShieldbreakBodyContact
{
public:
	/** sb.BodyContact. */
	static bool IsEnabled();
	/** sb.BodyContactRange (cm). */
	static float GetRange();
	/** Drops the contact and the pose at once. The impact and sweep counts keep counting. */
	void Reset();
	/** Call once per frame after the character has moved. */
	void Update(const ACharacter& Character, const FShieldbreakBodyContactInput& Input, float DeltaSeconds);

	const FShieldbreakBodyContactPose& GetPose() const { return Pose; }
	EShieldbreakContactKind GetKind() const { return Kind; }
	/** 0-1: how firmly the body is against the obstacle. */
	float GetContactWeight() const { return ContactWeight; }
	/** Contact lean in degrees: positive = toward the obstacle, negative = away. */
	float GetLeanToward() const { return LeanToward; }
	int32 GetImpactCount() const { return ImpactCount; }
	int32 GetSweepCount() const { return SweepCount; }
	/** True once per impact: world direction into the obstacle, and strength 0-1. */
	bool ConsumeImpact(FVector& OutInto, float& OutStrength);

private:
	/** The face a sweep found. */
	struct FObstacle
	{
		FVector Point = FVector::ZeroVector;
		/** The face's own normal, and its horizontal heading (both unit length, pointing at the body). */
		FVector Normal = FVector::ZeroVector;
		FVector Heading = FVector::ZeroVector;
		EShieldbreakContactKind Kind = EShieldbreakContactKind::None;

		bool IsValid() const { return Kind != EShieldbreakContactKind::None; }
	};
	struct FVelocitySample
	{
		FVector Velocity = FVector::ZeroVector;
		float Age = 0.f;
	};

	/** Horizontal gap (cm) between the capsule's surface and the obstacle's face. */
	static float GapTo(const FObstacle& Face, const ACharacter& Character);
	/** One pawn-channel sweep from the body's centre line at Height above the feet; false for no hit or walkable ground. */
	bool Sweep(const ACharacter& Character, float Height, const FVector& Direction, float Length, float CapsuleHalfHeight,
		EShieldbreakContactKind HitKind, FObstacle& OutFace);
	/** Refreshes the obstacle and the face in front of the gun. */
	void Sense(const ACharacter& Character, const FShieldbreakBodyContactInput& Input, const FVector& AimHeading, const FVector& Velocity,
		bool bForced, bool bBodySweeps);
	/** Degrees the gun has to drop to clear the face in front of it. */
	float ComputeTuck(const ACharacter& Character, const FShieldbreakBodyContactInput& Input, const FVector& AimHeading) const;

	FShieldbreakBodyContactPose Pose;
	EShieldbreakContactKind Kind = EShieldbreakContactKind::None;
	float ContactWeight = 0.f;
	float LeanToward = 0.f;
	int32 ImpactCount = 0;
	int32 SweepCount = 0;

	FObstacle Obstacle;
	FObstacle GunObstacle;
	/** Heading of the last obstacle touched, so the lean keeps its sign while it springs back after contact ends. */
	FVector LastHeading = FVector::ZeroVector;

	/** The last moments of movement: how fast the body was going just before something stopped it. */
	TArray<FVelocitySample, TInlineAllocator<40>> History;
	FVector MoveHeading = FVector::ZeroVector;
	FVector LastLocation = FVector::ZeroVector;
	bool bHasLastLocation = false;

	/** When and where the sweeps last ran. */
	float SinceSense = 0.f;
	FVector SenseLocation = FVector::ZeroVector;
	FVector SenseAim = FVector::ForwardVector;
	bool bSensed = false;
	bool bLastSenseWasContact = false;
	/** Something just took most of the speed: look again as soon as allowed. */
	bool bStopPending = false;

	/** One impact per contact: re-armed after a moment clear of everything. */
	bool bImpactArmed = true;
	float ClearTime = 0.f;
	bool bImpactPending = false;
	FVector PendingInto = FVector::ZeroVector;
	float PendingStrength = 0.f;

	/** Springs. Lean: the way the top of the torso goes (world, horizontal, degrees). Twist: X only (degrees). */
	FVector Lean = FVector::ZeroVector;
	FVector LeanVelocity = FVector::ZeroVector;
	FVector Twist = FVector::ZeroVector;
	FVector TwistVelocity = FVector::ZeroVector;
	float Tuck = 0.f;
};
