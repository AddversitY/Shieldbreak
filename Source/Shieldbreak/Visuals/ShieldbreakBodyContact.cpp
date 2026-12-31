#include "Visuals/ShieldbreakBodyContact.h"

#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Components/CapsuleComponent.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/IConsoleManager.h"

namespace ShieldbreakBodyContactPrivate
{
	TAutoConsoleVariable<int32> CVarBodyContact(TEXT("sb.BodyContact"), 1,
		TEXT("1: bodies react to walls, railings and low cover (lean, shoulder turn, lowered gun, impact jolt). 0: no sweeps and no reaction. Cosmetic; movement, camera and aim are the same either way."));
	TAutoConsoleVariable<float> CVarBodyContactScale(TEXT("sb.BodyContactScale"), 1.f,
		TEXT("Strength of the body contact reaction (0-1.5)."));
	TAutoConsoleVariable<float> CVarBodyContactRange(TEXT("sb.BodyContactRange"), 3500.f,
		TEXT("Other players' bodies further than this (cm) from the camera skip the body contact sweeps."));

	// ---- Sensor ----
	constexpr float SenseInterval = 0.1f;
	/** A body standing still. Just over a second, so any one second holds at most one refresh (three sweeps). */
	constexpr float StillInterval = 1.1f;
	/** A sudden stop between two refreshes looks again at once, but never more often than this. */
	constexpr float ForcedInterval = 0.03f;
	constexpr float StillDistance = 5.f;
	constexpr float SweepRadius = 8.f;
	constexpr float LowHalfHeight = 32.f;
	/** Heights above the feet, as a share of the capsule's full height: hips, and chest (where the gun is held). */
	constexpr float LowShare = 0.45f;
	constexpr float HighShare = 0.75f;
	/** Something this much nearer at the hips than at the chest is cover in front of a wall, not the wall (cm). */
	constexpr float CoverDepth = 15.f;

	// ---- Contact and impact ----
	/** Touching up to this gap, fading to nothing at the second (cm). */
	constexpr float TouchGap = 6.f;
	constexpr float FadeGap = 16.f;
	constexpr float ProbeGap = 10.f;
	/** Further past the face than this, the body has stepped up onto it or gone over it (cm). */
	constexpr float PassedGap = -15.f;
	constexpr float HistoryTime = 0.15f;
	constexpr float ImpactMinSpeed = 250.f;
	constexpr float ImpactFullSpeed = 1020.f;
	constexpr float ImpactStopShare = 0.35f;
	constexpr float RearmTime = 0.25f;
	constexpr float TeleportDistance = 200.f;
	constexpr float ScrapeSpeed = 150.f;

	// ---- Pose (degrees) ----
	constexpr float MaxLean = 8.f;
	constexpr float MaxTwist = 12.f;
	constexpr float MaxTuck = 60.f;
	constexpr float SpringFrequency = 5.f;
	constexpr float SpringDamping = 0.6f;
	/** Air left between the muzzle and the wall (cm). */
	constexpr float GunClearance = 4.f;

	float Scale()
	{
		return FMath::Clamp(CVarBodyContactScale.GetValueOnGameThread(), 0.f, 1.5f);
	}

	/** Damped spring toward Target that never leaves Limit; sub-stepped so it behaves the same at 15 and 240 FPS. */
	void StepCappedSpring(FVector& Value, FVector& Velocity, const FVector& Target, float Limit, float DeltaSeconds)
	{
		constexpr float Omega = 2.f * UE_PI * SpringFrequency;
		const int32 Steps = FMath::Clamp(FMath::CeilToInt(DeltaSeconds * 240.f), 1, 16);
		const float Step = DeltaSeconds / Steps;
		for (int32 Index = 0; Index < Steps; ++Index)
		{
			Velocity += (-(Omega * Omega) * (Value - Target) - 2.f * SpringDamping * Omega * Velocity) * Step;
			Value += Velocity * Step;
			if (Value.SizeSquared() > FMath::Square(Limit))
			{
				// At the cap: stop pushing outward, so it comes straight back instead of hanging there.
				const FVector Out = Value.GetSafeNormal();
				Value = Out * Limit;
				Velocity -= Out * FMath::Max(0.0, FVector::DotProduct(Velocity, Out));
			}
		}
		if (Target.IsZero() && Value.IsNearlyZero(0.01) && Velocity.IsNearlyZero(0.1))
		{
			Value = FVector::ZeroVector;
			Velocity = FVector::ZeroVector;
		}
	}

	float Follow(float Value, float Target, float Rate, float DeltaSeconds)
	{
		const float Next = FMath::Lerp(Value, Target, 1.f - FMath::Exp(-Rate * DeltaSeconds));
		return Target == 0.f && Next < 0.001f ? 0.f : Next;
	}

	FVector Flat(const FVector& Vector)
	{
		return FVector(Vector.X, Vector.Y, 0.0);
	}

	float FeetHeight(const ACharacter& Character)
	{
		return static_cast<float>(Character.GetActorLocation().Z) - Character.GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	}
}

bool FShieldbreakBodyContact::IsEnabled()
{
	return ShieldbreakBodyContactPrivate::CVarBodyContact.GetValueOnGameThread() != 0;
}

float FShieldbreakBodyContact::GetRange()
{
	return FMath::Max(0.f, ShieldbreakBodyContactPrivate::CVarBodyContactRange.GetValueOnGameThread());
}

void FShieldbreakBodyContact::Reset()
{
	// A fresh sensor, keeping only the running counts.
	const int32 Impacts = ImpactCount;
	const int32 Sweeps = SweepCount;
	*this = FShieldbreakBodyContact();
	ImpactCount = Impacts;
	SweepCount = Sweeps;
}

bool FShieldbreakBodyContact::ConsumeImpact(FVector& OutInto, float& OutStrength)
{
	if (!bImpactPending)
	{
		return false;
	}
	bImpactPending = false;
	OutInto = PendingInto;
	OutStrength = PendingStrength;
	return true;
}

float FShieldbreakBodyContact::GapTo(const FObstacle& Face, const ACharacter& Character)
{
	// The capsule's nearest point to a face that leans in or out is on one of its end caps, not at its waist.
	const UCapsuleComponent* Capsule = Character.GetCapsuleComponent();
	const double Radius = Capsule->GetScaledCapsuleRadius();
	const double Straight = FMath::Max(0.0, Capsule->GetScaledCapsuleHalfHeight() - Radius);
	const double Gap = FVector::DotProduct(Character.GetActorLocation() - Face.Point, Face.Normal) - Radius - Straight * FMath::Abs(Face.Normal.Z);
	return static_cast<float>(Gap / FMath::Max(0.2, Face.Normal.Size2D()));
}

bool FShieldbreakBodyContact::Sweep(const ACharacter& Character, float Height, const FVector& Direction, float Length, float CapsuleHalfHeight,
	EShieldbreakContactKind HitKind, FObstacle& OutFace)
{
	using namespace ShieldbreakBodyContactPrivate;
	const UWorld* World = Character.GetWorld();
	const UCharacterMovementComponent* Movement = Character.GetCharacterMovement();
	if (!World || !Movement)
	{
		return false;
	}
	// What blocks the capsule, except other players and ragdolls.
	FCollisionResponseParams Response(ECR_Block);
	Response.CollisionResponse.SetResponse(ECC_Pawn, ECR_Ignore);
	Response.CollisionResponse.SetResponse(ECC_PhysicsBody, ECR_Ignore);
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(ShieldbreakBodyContact), false, &Character);
	const FCollisionShape Shape = CapsuleHalfHeight > SweepRadius
		? FCollisionShape::MakeCapsule(SweepRadius, CapsuleHalfHeight) : FCollisionShape::MakeSphere(SweepRadius);
	const FVector Location = Character.GetActorLocation();
	const FVector Start(Location.X, Location.Y, FeetHeight(Character) + Height);
	FHitResult Hit;
	++SweepCount;
	// Ground the character can walk up is not an obstacle.
	if (!World->SweepSingleByChannel(Hit, Start, Start + Direction * Length, FQuat::Identity, ECC_Pawn, Shape, Params, Response)
		|| Hit.bStartPenetrating || Movement->IsWalkable(Hit))
	{
		return false;
	}
	FVector Normal = Hit.ImpactNormal;
	if (FVector::DotProduct(Normal.GetSafeNormal2D(), Direction) > -0.05)
	{
		// An edge or a top face: take the contact's own direction, or failing that straight back along the sweep.
		Normal = FVector(Hit.Normal).GetSafeNormal2D();
		if (FVector::DotProduct(Normal, Direction) > -0.05) { Normal = -Direction; }
	}
	OutFace.Point = Hit.ImpactPoint;
	OutFace.Normal = Normal;
	OutFace.Heading = Normal.GetSafeNormal2D();
	OutFace.Kind = HitKind;
	return true;
}

void FShieldbreakBodyContact::Sense(const ACharacter& Character, const FShieldbreakBodyContactInput& Input, const FVector& AimHeading,
	const FVector& Velocity, bool bForced, bool bBodySweeps)
{
	using namespace ShieldbreakBodyContactPrivate;
	const float FullHeight = 2.f * Character.GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const float HighHeight = HighShare * FullHeight;
	// The low sweep stays above anything the character simply steps over (matters when crouched).
	const float LowHeight = FMath::Max(LowShare * FullHeight, Character.GetCharacterMovement()->MaxStepHeight + LowHalfHeight + 2.f);
	const float Speed = static_cast<float>(Velocity.Size());
	const float GunLength = Input.GunReach > 0.f ? Input.GunReach + 10.f : 0.f;
	bool bGunCovered = GunLength <= 0.f;
	GunObstacle = FObstacle();

	if (bBodySweeps)
	{
		// Along the recent movement. A body sliding along a wall moves parallel to it and would lose it, so while
		// touching something every other look goes straight into that face (every look, when it isn't moving).
		const bool bTouching = Obstacle.IsValid() && GapTo(Obstacle, Character) <= ProbeGap;
		const bool bIntoFace = bTouching && !bForced && (Speed < 100.f || !bLastSenseWasContact);
		bLastSenseWasContact = bIntoFace;
		const FVector Direction = bIntoFace ? -Obstacle.Heading : (MoveHeading.IsNearlyZero() ? AimHeading : MoveHeading);
		const float Length = 40.f + 20.f + Speed * 0.1f;
		const bool bShared = GunLength > 0.f && FVector::DotProduct(Direction, AimHeading) > FMath::Cos(FMath::DegreesToRadians(20.f));

		FObstacle High, Low;
		const bool bHigh = Sweep(Character, HighHeight, Direction, bShared ? FMath::Max(Length, GunLength) : Length, SweepRadius, EShieldbreakContactKind::Wall, High);
		if (bShared)
		{
			GunObstacle = High;
			bGunCovered = true;
		}
		// A wall already against the chest needs no second look.
		const float HighGap = bHigh ? GapTo(High, Character) : 0.f;
		const bool bLow = !(bHigh && HighGap <= TouchGap) && Sweep(Character, LowHeight, Direction, Length, LowHalfHeight, EShieldbreakContactKind::Low, Low);
		const FObstacle& Found = bHigh && !(bLow && GapTo(Low, Character) + CoverDepth < HighGap) ? High : Low;
		// A look ahead while touching a face only takes over once the new one is touched as well (a corner).
		if (bIntoFace || !bTouching || (Found.IsValid() && GapTo(Found, Character) <= ProbeGap))
		{
			Obstacle = Found;
		}
	}
	if (!bGunCovered)
	{
		Sweep(Character, HighHeight, AimHeading, GunLength, SweepRadius, EShieldbreakContactKind::Wall, GunObstacle);
	}

	// The first look starts a random part of the way into the interval, so bodies take their turns on different frames.
	SinceSense = bSensed ? 0.f : FMath::FRand() * SenseInterval;
	SenseLocation = Character.GetActorLocation();
	SenseAim = AimHeading;
	bSensed = true;
}

float FShieldbreakBodyContact::ComputeTuck(const ACharacter& Character, const FShieldbreakBodyContactInput& Input, const FVector& AimHeading) const
{
	using namespace ShieldbreakBodyContactPrivate;
	if (!Input.bAllowTuck || !GunObstacle.IsValid() || Input.GunReach <= 0.f)
	{
		return 0.f;
	}
	const double Facing = -FVector::DotProduct(AimHeading, GunObstacle.Normal);
	if (Facing < 0.15)
	{
		return 0.f; // aimed along the wall
	}
	const FVector Location = Character.GetActorLocation();
	const FVector Gun(Location.X, Location.Y,
		FeetHeight(Character) + HighShare * 2.f * Character.GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	const float Free = static_cast<float>(FVector::DotProduct(Gun - GunObstacle.Point, GunObstacle.Normal) / Facing) - GunClearance;
	const float Overlap = Input.GunReach * FMath::Cos(FMath::DegreesToRadians(Input.AimPitch)) - Free;
	if (Overlap <= 0.f)
	{
		return 0.f; // it already clears the wall at this pitch
	}
	const float Theta = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Free / Input.GunReach, 0.f, 1.f)));
	const float Needed = FMath::Clamp(Theta + Input.AimPitch, 0.f, MaxTuck);
	// Aimed up, the gun has to come all the way over to point down, so that starts gently instead of flipping.
	return Input.AimPitch > 0.f ? Needed * FMath::Clamp(Overlap / 6.f, 0.f, 1.f) : Needed;
}

void FShieldbreakBodyContact::Update(const ACharacter& Character, const FShieldbreakBodyContactInput& Input, float DeltaSeconds)
{
	using namespace ShieldbreakBodyContactPrivate;
	if (!IsEnabled())
	{
		Reset();
		return;
	}
	if (DeltaSeconds <= 0.f || !Character.GetCapsuleComponent() || !Character.GetCharacterMovement())
	{
		return;
	}
	const FVector Location = Character.GetActorLocation();
	if (bHasLastLocation && FVector::DistSquared(Location, LastLocation) > FMath::Square(TeleportDistance))
	{
		Reset(); // a respawn or teleport
	}
	LastLocation = Location;
	bHasLastLocation = true;

	const float Dt = FMath::Min(DeltaSeconds, 0.05f);
	const float Strength = Scale();
	const FVector Velocity = Flat(Character.GetVelocity());
	FVector AimHeading = Input.AimDirection.GetSafeNormal2D();
	if (AimHeading.IsNearlyZero()) { AimHeading = Character.GetActorForwardVector().GetSafeNormal2D(); }

	// ---- Recent movement: the fastest moment of the last 0.15 s, so a body that was just stopped still knows where
	//      it was going. ----
	const FVector Before = History.Num() > 0 ? History.Last().Velocity : Velocity;
	for (FVelocitySample& Sample : History) { Sample.Age += DeltaSeconds; }
	History.RemoveAll([](const FVelocitySample& Sample) { return Sample.Age > HistoryTime; });
	History.Add({ Velocity, 0.f });
	FVector Fastest = Velocity;
	for (const FVelocitySample& Sample : History)
	{
		if (Sample.Velocity.SizeSquared() > Fastest.SizeSquared()) { Fastest = Sample.Velocity; }
	}
	if (Fastest.SizeSquared() > FMath::Square(25.f)) { MoveHeading = Fastest.GetSafeNormal2D(); }

	// ---- Look for obstacles ----
	SinceSense += DeltaSeconds;
	if (!Input.bAllowSweeps)
	{
		Obstacle = FObstacle();
		GunObstacle = FObstacle();
		bSensed = false;
		bStopPending = false;
	}
	else
	{
		const bool bStill = bSensed && FVector::DistSquared(Location, SenseLocation) < FMath::Square(StillDistance)
			&& FVector::DotProduct(AimHeading, SenseAim) > FMath::Cos(FMath::DegreesToRadians(5.f));
		bStopPending |= (Before - Velocity).Size() > FMath::Max(150.0, 0.35 * Before.Size());
		const bool bForced = bStopPending && SinceSense >= ForcedInterval;
		if (!bSensed || bForced || SinceSense >= (bStill ? StillInterval : SenseInterval))
		{
			// Standing still in the open, only the gun's way needs another look.
			const bool bBodySweeps = !bStill || bForced || Obstacle.IsValid();
			Sense(Character, Input, AimHeading, Velocity, bForced, bBodySweeps);
			bStopPending = false;
		}
	}

	// ---- Contact, every frame, against the remembered face ----
	float RawWeight = 0.f;
	bool bTouching = false;
	FVector LeanTarget = FVector::ZeroVector;
	FVector TwistTarget = FVector::ZeroVector;
	if (Obstacle.IsValid() && GapTo(Obstacle, Character) < PassedGap)
	{
		Obstacle = FObstacle();
	}
	if (Obstacle.IsValid())
	{
		const FVector Into = -Obstacle.Heading;
		const float Gap = GapTo(Obstacle, Character);
		const float IntoSpeed = static_cast<float>(FVector::DotProduct(Velocity, Into));
		bTouching = Gap <= TouchGap;
		// Pressed against it, not still running up to it (or up stairs, whose risers look like walls) or leaving it.
		RawWeight = FMath::GetMappedRangeValueClamped(FVector2f(TouchGap, FadeGap), FVector2f(1.f, 0.f), Gap)
			* (IntoSpeed >= 0.f ? FMath::GetMappedRangeValueClamped(FVector2f(60.f, 200.f), FVector2f(1.f, 0.f), IntoSpeed)
				: FMath::GetMappedRangeValueClamped(FVector2f(30.f, 150.f), FVector2f(1.f, 0.f), -IntoSpeed));
		if (RawWeight > 0.f || bTouching) { LastHeading = Obstacle.Heading; }

		// Into a wall the chest is held off it; a railing stops the hips and the chest carries over. Scraping along
		// either, the body leans off it and the near shoulder turns back.
		const float Along = static_cast<float>((Velocity - Into * IntoSpeed).Size());
		const float Scrape = FMath::GetMappedRangeValueClamped(FVector2f(ScrapeSpeed, 2.f * ScrapeSpeed), FVector2f(0.f, 1.f), Along);
		const float Toward = FMath::Lerp(Obstacle.Kind == EShieldbreakContactKind::Wall ? -2.f : 4.f, -3.f, Scrape);
		LeanTarget = Into * (Toward * RawWeight * Strength);
		// The obstacle on the right (+) turns the body right, which takes the right shoulder back.
		const float Side = static_cast<float>(FVector::DotProduct(Character.GetActorRightVector(), Into));
		TwistTarget.X = FMath::Clamp(MaxTwist * Side * Scrape * RawWeight * Strength, -MaxTwist, MaxTwist);

		// ---- Impact: fast into it a moment ago, stopped now ----
		float PeakSpeed = 0.f;
		for (const FVelocitySample& Sample : History)
		{
			PeakSpeed = FMath::Max(PeakSpeed, static_cast<float>(FVector::DotProduct(Sample.Velocity, Into)));
		}
		if (bImpactArmed && bTouching && PeakSpeed >= ImpactMinSpeed && IntoSpeed < ImpactStopShare * PeakSpeed)
		{
			bImpactArmed = false;
			++ImpactCount;
			const FVector2f SpeedRange(ImpactMinSpeed, ImpactFullSpeed);
			const float Peak = FMath::GetMappedRangeValueClamped(SpeedRange, FVector2f(3.f, MaxLean), PeakSpeed) * Strength;
			// With this spring an initial speed of 2 x omega x peak reaches about peak.
			LeanVelocity += Into * ((Obstacle.Kind == EShieldbreakContactKind::Wall ? -1.f : 1.f) * 2.f * 2.f * UE_PI * SpringFrequency * Peak);
			bImpactPending = Strength > 0.f;
			PendingInto = Into;
			// 0.4 for the lightest impact, so the knees (5 cm x this) always give at least 2 cm.
			PendingStrength = FMath::Min(1.f, FMath::GetMappedRangeValueClamped(SpeedRange, FVector2f(0.4f, 1.f), PeakSpeed) * Strength);
		}
	}
	ClearTime = bTouching ? 0.f : ClearTime + DeltaSeconds;
	if (ClearTime >= RearmTime) { bImpactArmed = true; }

	Kind = RawWeight > 0.25f ? Obstacle.Kind : EShieldbreakContactKind::None;
	ContactWeight = Follow(ContactWeight, RawWeight, 12.f, Dt);

	// ---- Pose ----
	StepCappedSpring(Lean, LeanVelocity, LeanTarget, MaxLean, Dt);
	StepCappedSpring(Twist, TwistVelocity, TwistTarget, MaxTwist, Dt);
	const float TuckTarget = FMath::Min(MaxTuck, ComputeTuck(Character, Input, AimHeading) * Strength);
	// Quick down, slower up; but straight back up for a shot or a reload.
	Tuck = Follow(Tuck, TuckTarget, TuckTarget > Tuck || !Input.bAllowTuck ? 14.f : 7.f, Dt);

	LeanToward = static_cast<float>(-FVector::DotProduct(Lean, LastHeading));
	// Up x direction tips the top of the torso that way (the same convention as SetBodyLean).
	Pose.TorsoLean = FVector::CrossProduct(FVector::UpVector, Input.MeshToWorld.InverseTransformVectorNoScale(Lean)) * FMath::DegreesToRadians(1.f);
	Pose.ShoulderTwist = static_cast<float>(Twist.X);
	Pose.GunTuck = Tuck;
}
