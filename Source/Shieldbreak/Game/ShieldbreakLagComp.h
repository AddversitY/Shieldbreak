// Server-side lag compensation for hitscan shots (docs/LAG_COMPENSATION.md).
//
// The server keeps a short history of every living character's hitboxes. A remote player's hitscan shot is then checked
// against where its targets were one ping ago (sb.LagCompMaxMs at most), which is about what that player saw.
// The live characters are never moved: the history is tested with plain ray maths, and one ordinary world trace finds
// cover. Shields and health are never rewound. Off by default (sb.LagComp), and while off nothing is recorded.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "ShieldbreakLagComp.generated.h"

class AActor;
class AShieldbreakCharacter;
struct FHitResult;

/** The three things a weapon trace can hit on a character, at one moment. */
struct FShieldbreakHitboxes
{
	/** Real time in seconds since the world started. */
	double Time = 0.0;
	/** The upright body capsule. */
	FVector Body = FVector::ZeroVector;
	double BodyRadius = 0.0;
	double BodyHalfHeight = 0.0;
	/** The headshot sphere. */
	FVector Head = FVector::ZeroVector;
	double HeadRadius = 0.0;
	/** The Aegis barrier, which only counts while raised. */
	FVector Aegis = FVector::ZeroVector;
	FQuat AegisRotation = FQuat::Identity;
	FVector AegisExtent = FVector::ZeroVector;
	bool bAegisRaised = false;

	static FShieldbreakHitboxes Capture(const AShieldbreakCharacter& Character, double Time);
	/** Between two moments. Across a teleport it takes the nearer one, so nobody can be hit halfway along. */
	static FShieldbreakHitboxes Blend(const FShieldbreakHitboxes& Older, const FShieldbreakHitboxes& Newer, double Time);
};

enum class EShieldbreakHitbox : uint8
{
	Body,
	Head,
	Aegis,
};

/** Where a ray met a set of hitboxes. */
struct FShieldbreakHitboxHit
{
	/** What it met first. */
	EShieldbreakHitbox Part = EShieldbreakHitbox::Body;
	/** Whether it counts as a head hit. The head sits inside the body capsule, so the body is usually met first. */
	bool bHead = false;
	double Distance = 0.0;
	FVector Normal = FVector::ZeroVector;
};

/** One character's recent hitboxes, oldest to newest, in a fixed ring. */
class FShieldbreakHitboxHistory
{
public:
	void Add(const FShieldbreakHitboxes& Boxes);
	/** The hitboxes at Time. Live is the character now, used when Time is newer than the last sample. False when the
	 *  history doesn't reach back that far (a fresh spawn, or lag compensation only just switched on). */
	bool Sample(double Time, const FShieldbreakHitboxes& Live, FShieldbreakHitboxes& Out) const;
	int32 Num() const { return Count; }
	double NewestTime() const { return Count > 0 ? At(Count - 1).Time : -1.0; }

	/** Samples are at least this far apart, whatever the host's frame rate, so the ring always covers the longest rewind. */
	static constexpr double MinInterval = 0.01;
	static constexpr int32 Capacity = 24;

private:
	/** 0 is the oldest. */
	const FShieldbreakHitboxes& At(int32 Index) const { return Samples[(Next - Count + Index + Capacity) % Capacity]; }

	FShieldbreakHitboxes Samples[Capacity];
	int32 Next = 0;
	int32 Count = 0;
};

namespace ShieldbreakLagComp
{
	/** No setting can rewind a shot further than this. */
	constexpr float HardMaxMs = 150.f;

	/** How far to rewind for a shooter with this ping (ms), in seconds. 0 when the ping isn't known yet. */
	double RewindSecondsForPing(float PingMs);
	/** What a ray meets first on these hitboxes, by the same rules as a live weapon trace. Direction must be a unit vector. */
	bool TraceHitboxes(const FShieldbreakHitboxes& Boxes, const FVector& Origin, const FVector& Direction, double Range, FShieldbreakHitboxHit& Out);
}

UCLASS()
class SHIELDBREAK_API UShieldbreakLagCompSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	/** How far to rewind this player's shot, in seconds. 0 (use the live trace) for the host, bots, and when turned off. */
	static double GetRewindSeconds(const AShieldbreakCharacter* Shooter);

	/** Server: the hitscan trace, with the other characters where they were RewindSeconds ago. The world stays live, so
	 *  cover always stops the shot. OutHit is filled in like a live trace's. bOutRewound: it hit a rewound character, and
	 *  then bOutHead says whether that is a head hit. A character whose history is too short is traced live. */
	bool TraceShot(const AShieldbreakCharacter* Shooter, const AActor* Weapon, const FVector& Origin, const FVector& Direction, float Range,
		double RewindSeconds, FHitResult& OutHit, bool& bOutRewound, bool& bOutHead) const;

	/** Adds one sample. Tick does this on a server; the self-test calls it with made-up times. */
	void Record(const AShieldbreakCharacter* Character, double Time);

	// UTickableWorldSubsystem
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual bool IsTickable() const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

private:
	TMap<TWeakObjectPtr<const AShieldbreakCharacter>, FShieldbreakHitboxHistory> Histories;
};
