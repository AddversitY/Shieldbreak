#include "Game/ShieldbreakLagComp.h"

#include "Shieldbreak.h"
#include "CollisionQueryParams.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerState.h"
#include "HAL/IConsoleManager.h"
#include "Player/ShieldbreakCharacter.h"
#include "Stats/Stats.h"

namespace ShieldbreakLagCompPrivate
{
	TAutoConsoleVariable<int32> CVarLagComp(TEXT("sb.LagComp"), 0,
		TEXT("Server: 1 checks a remote player's hitscan shots against where the targets were on that player's screen. 0: where they are now."));
	TAutoConsoleVariable<float> CVarLagCompMaxMs(TEXT("sb.LagCompMaxMs"), ShieldbreakLagComp::HardMaxMs,
		TEXT("Server: the furthest a shot is rewound, in ms (0 to 150)."));
	TAutoConsoleVariable<float> CVarLagCompBiasMs(TEXT("sb.LagCompBiasMs"), 0.f,
		TEXT("Server: added to the measured ping before the cap, in ms, for tuning (-50 to 50)."));

	/** Half the size of the engine's basic cube and sphere, which the Aegis and head hitboxes are scaled from. */
	constexpr double BasicShapeHalfSize = 50.0;
	/** How far past the body's surface a shot still finds the head. AShieldbreakWeapon's live head check uses the same. */
	constexpr double HeadReach = 120.0;
	/** A longer step than this between two samples is a teleport, not movement. */
	constexpr double TeleportDistance = 300.0;

	bool RaySphere(const FVector& Origin, const FVector& Direction, double Range, const FVector& Center, double Radius, double& OutDistance, FVector& OutNormal)
	{
		const FVector Offset = Origin - Center;
		const double C = Offset.SizeSquared() - FMath::Square(Radius);
		if (C <= 0.0)
		{
			// Starting inside is a hit at once, as it is for a live trace.
			OutDistance = 0.0;
			OutNormal = -Direction;
			return true;
		}
		const double B = FVector::DotProduct(Offset, Direction);
		const double Discriminant = B * B - C;
		if (B >= 0.0 || Discriminant < 0.0)
		{
			return false;
		}
		const double Distance = -B - FMath::Sqrt(Discriminant);
		if (Distance > Range)
		{
			return false;
		}
		OutDistance = Distance;
		OutNormal = (Offset + Direction * Distance) / Radius;
		return true;
	}

	bool RayUprightCapsule(const FVector& Origin, const FVector& Direction, double Range, const FVector& Center, double Radius, double HalfHeight,
		double& OutDistance, FVector& OutNormal)
	{
		const double HalfLine = FMath::Max(0.0, HalfHeight - Radius);
		const FVector Offset = Origin - Center;
		const FVector FromLine(Offset.X, Offset.Y, Offset.Z - FMath::Clamp(Offset.Z, -HalfLine, HalfLine));
		if (FromLine.SizeSquared() <= FMath::Square(Radius))
		{
			OutDistance = 0.0;
			OutNormal = -Direction;
			return true;
		}

		// The straight side first: an endless upright cylinder, kept only where the ray enters between the two caps.
		const double A = FMath::Square(Direction.X) + FMath::Square(Direction.Y);
		if (A > 0.0)
		{
			const double B = Offset.X * Direction.X + Offset.Y * Direction.Y;
			const double C = FMath::Square(Offset.X) + FMath::Square(Offset.Y) - FMath::Square(Radius);
			const double Discriminant = B * B - A * C;
			if (Discriminant < 0.0)
			{
				return false; // the caps are inside that cylinder too
			}
			const double Distance = (-B - FMath::Sqrt(Discriminant)) / A;
			if (Distance >= 0.0 && FMath::Abs(Offset.Z + Direction.Z * Distance) <= HalfLine)
			{
				if (Distance > Range)
				{
					return false;
				}
				OutDistance = Distance;
				OutNormal = FVector(Offset.X + Direction.X * Distance, Offset.Y + Direction.Y * Distance, 0.0) / Radius;
				return true;
			}
		}

		// Otherwise it can only come in through a cap.
		bool bHit = false;
		for (const double Side : { -1.0, 1.0 })
		{
			double Distance = 0.0;
			FVector Normal = FVector::ZeroVector;
			if (RaySphere(Origin, Direction, Range, Center + FVector(0.0, 0.0, Side * HalfLine), Radius, Distance, Normal)
				&& (!bHit || Distance < OutDistance))
			{
				bHit = true;
				OutDistance = Distance;
				OutNormal = Normal;
			}
		}
		return bHit;
	}

	bool RayBox(const FVector& Origin, const FVector& Direction, double Range, const FVector& Center, const FQuat& Rotation, const FVector& Extent,
		double& OutDistance, FVector& OutNormal)
	{
		const FVector Start = Rotation.UnrotateVector(Origin - Center);
		const FVector Along = Rotation.UnrotateVector(Direction);
		double Enter = 0.0;
		double Exit = Range;
		FVector Normal = -Along;
		for (int32 Axis = 0; Axis < 3; ++Axis)
		{
			if (FMath::Abs(Along[Axis]) < UE_DOUBLE_SMALL_NUMBER)
			{
				if (FMath::Abs(Start[Axis]) > Extent[Axis])
				{
					return false;
				}
				continue;
			}
			const double Sign = Along[Axis] > 0.0 ? 1.0 : -1.0;
			const double Near = (-Sign * Extent[Axis] - Start[Axis]) / Along[Axis];
			const double Far = (Sign * Extent[Axis] - Start[Axis]) / Along[Axis];
			if (Near > Enter)
			{
				Enter = Near;
				Normal = FVector::ZeroVector;
				Normal[Axis] = -Sign;
			}
			Exit = FMath::Min(Exit, Far);
			if (Enter > Exit)
			{
				return false;
			}
		}
		OutDistance = Enter;
		OutNormal = Rotation.RotateVector(Normal);
		return true;
	}
}

// ---- Hitboxes ----

FShieldbreakHitboxes FShieldbreakHitboxes::Capture(const AShieldbreakCharacter& Character, double Time)
{
	using namespace ShieldbreakLagCompPrivate;
	FShieldbreakHitboxes Boxes;
	Boxes.Time = Time;
	if (const UCapsuleComponent* Capsule = Character.GetCapsuleComponent())
	{
		Boxes.Body = Capsule->GetComponentLocation();
		Boxes.BodyRadius = Capsule->GetScaledCapsuleRadius();
		Boxes.BodyHalfHeight = Capsule->GetScaledCapsuleHalfHeight();
	}
	if (const UStaticMeshComponent* Head = Character.GetHeadMesh())
	{
		Boxes.Head = Head->GetComponentLocation();
		Boxes.HeadRadius = Head->GetComponentScale().X * BasicShapeHalfSize;
	}
	if (const UStaticMeshComponent* Aegis = Character.GetAegisMesh())
	{
		Boxes.Aegis = Aegis->GetComponentLocation();
		Boxes.AegisRotation = Aegis->GetComponentQuat();
		Boxes.AegisExtent = Aegis->GetComponentScale() * BasicShapeHalfSize;
		Boxes.bAegisRaised = Character.IsAegisRaised();
	}
	return Boxes;
}

FShieldbreakHitboxes FShieldbreakHitboxes::Blend(const FShieldbreakHitboxes& Older, const FShieldbreakHitboxes& Newer, double Time)
{
	const double Span = Newer.Time - Older.Time;
	const double Alpha = Span > 0.0 ? FMath::Clamp((Time - Older.Time) / Span, 0.0, 1.0) : 1.0;
	FShieldbreakHitboxes Out = Alpha < 0.5 ? Older : Newer; // also settles whether the barrier was up
	if (FVector::DistSquared(Older.Body, Newer.Body) > FMath::Square(ShieldbreakLagCompPrivate::TeleportDistance))
	{
		return Out;
	}
	Out.Time = Time;
	Out.Body = FMath::Lerp(Older.Body, Newer.Body, Alpha);
	Out.BodyHalfHeight = FMath::Lerp(Older.BodyHalfHeight, Newer.BodyHalfHeight, Alpha);
	Out.Head = FMath::Lerp(Older.Head, Newer.Head, Alpha);
	if (Out.bAegisRaised)
	{
		// Keep the barrier attached to the interpolated facing even when the owner turns in place.
		Out.AegisRotation = FQuat::Slerp(Older.AegisRotation, Newer.AegisRotation, Alpha);
		const FVector OlderOffset = Older.AegisRotation.UnrotateVector(Older.Aegis - Older.Body);
		const FVector NewerOffset = Newer.AegisRotation.UnrotateVector(Newer.Aegis - Newer.Body);
		Out.Aegis = Out.Body + Out.AegisRotation.RotateVector(FMath::Lerp(OlderOffset, NewerOffset, Alpha));
	}
	return Out;
}

void FShieldbreakHitboxHistory::Add(const FShieldbreakHitboxes& Boxes)
{
	Samples[Next] = Boxes;
	Next = (Next + 1) % Capacity;
	Count = FMath::Min(Count + 1, Capacity);
}

bool FShieldbreakHitboxHistory::Sample(double Time, const FShieldbreakHitboxes& Live, FShieldbreakHitboxes& Out) const
{
	const FShieldbreakHitboxes* Newer = &Live;
	for (int32 Index = Count - 1; Index >= 0; --Index)
	{
		const FShieldbreakHitboxes& Older = At(Index);
		if (Older.Time <= Time)
		{
			Out = FShieldbreakHitboxes::Blend(Older, *Newer, Time);
			return true;
		}
		Newer = &Older;
	}
	return false;
}

// ---- Rules ----

double ShieldbreakLagComp::RewindSecondsForPing(float PingMs)
{
	using namespace ShieldbreakLagCompPrivate;
	if (!FMath::IsFinite(PingMs) || PingMs <= 0.f)
	{
		return 0.0;
	}
	// The whole ping, not half: the target's position took one trip to reach the shooter and the shot took another back.
	const float MaxMs = FMath::Clamp(CVarLagCompMaxMs.GetValueOnGameThread(), 0.f, HardMaxMs);
	const float BiasMs = FMath::Clamp(CVarLagCompBiasMs.GetValueOnGameThread(), -50.f, 50.f);
	return FMath::Clamp(PingMs + BiasMs, 0.f, MaxMs) * 0.001;
}

bool ShieldbreakLagComp::TraceHitboxes(const FShieldbreakHitboxes& Boxes, const FVector& Origin, const FVector& Direction, double Range, FShieldbreakHitboxHit& Out)
{
	using namespace ShieldbreakLagCompPrivate;
	double BodyDistance = 0.0, HeadDistance = 0.0, AegisDistance = 0.0;
	FVector BodyNormal = FVector::ZeroVector, HeadNormal = FVector::ZeroVector, AegisNormal = FVector::ZeroVector;
	const bool bBody = Boxes.BodyRadius > 0.0
		&& RayUprightCapsule(Origin, Direction, Range, Boxes.Body, Boxes.BodyRadius, Boxes.BodyHalfHeight, BodyDistance, BodyNormal);
	// The head may lie a little past a wall or the range, as long as the body was reached first.
	const bool bHead = Boxes.HeadRadius > 0.0
		&& RaySphere(Origin, Direction, Range + HeadReach, Boxes.Head, Boxes.HeadRadius, HeadDistance, HeadNormal);
	const bool bHeadFirst = bHead && HeadDistance <= Range && (!bBody || HeadDistance < BodyDistance);
	const bool bAegis = Boxes.bAegisRaised
		&& RayBox(Origin, Direction, Range, Boxes.Aegis, Boxes.AegisRotation, Boxes.AegisExtent, AegisDistance, AegisNormal);

	if (bAegis && (!bBody || AegisDistance <= BodyDistance) && (!bHeadFirst || AegisDistance <= HeadDistance))
	{
		Out = { EShieldbreakHitbox::Aegis, false, AegisDistance, AegisNormal };
		return true;
	}
	if (bHeadFirst)
	{
		Out = { EShieldbreakHitbox::Head, true, HeadDistance, HeadNormal };
		return true;
	}
	if (bBody)
	{
		Out = { EShieldbreakHitbox::Body, bHead && HeadDistance <= BodyDistance + HeadReach, BodyDistance, BodyNormal };
		return true;
	}
	return false;
}

// ---- Subsystem ----

bool UShieldbreakLagCompSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE) && Super::ShouldCreateSubsystem(Outer);
}

TStatId UShieldbreakLagCompSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UShieldbreakLagCompSubsystem, STATGROUP_Tickables);
}

bool UShieldbreakLagCompSubsystem::IsTickable() const
{
	// Tick once to clear existing history after disabling. Stay idle while disabled and empty.
	return Histories.Num() > 0 || ShieldbreakLagCompPrivate::CVarLagComp.GetValueOnGameThread() != 0;
}

void UShieldbreakLagCompSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	UWorld* World = GetWorld();
	const ENetMode NetMode = World ? World->GetNetMode() : NM_Client;
	if (ShieldbreakLagCompPrivate::CVarLagComp.GetValueOnGameThread() == 0 || (NetMode != NM_ListenServer && NetMode != NM_DedicatedServer))
	{
		// Old samples must not survive being switched off and on again.
		if (Histories.Num() > 0)
		{
			Histories.Reset();
		}
		return;
	}

	for (auto It = Histories.CreateIterator(); It; ++It)
	{
		const AShieldbreakCharacter* Character = It.Key().Get();
		if (!Character || !Character->IsAlive())
		{
			It.RemoveCurrent();
		}
	}
	const double Now = World->GetRealTimeSeconds();
	for (TActorIterator<AShieldbreakCharacter> It(World); It; ++It)
	{
		if (!It->IsAlive())
		{
			continue;
		}
		const FShieldbreakHitboxHistory* History = Histories.Find(*It);
		if (!History || Now - History->NewestTime() >= FShieldbreakHitboxHistory::MinInterval)
		{
			Record(*It, Now);
		}
	}
}

void UShieldbreakLagCompSubsystem::Record(const AShieldbreakCharacter* Character, double Time)
{
	if (Character)
	{
		Histories.FindOrAdd(Character).Add(FShieldbreakHitboxes::Capture(*Character, Time));
	}
}

double UShieldbreakLagCompSubsystem::GetRewindSeconds(const AShieldbreakCharacter* Shooter)
{
	// The host and the bots see the live world.
	if (ShieldbreakLagCompPrivate::CVarLagComp.GetValueOnGameThread() == 0
		|| !Shooter || !Shooter->IsPlayerControlled() || Shooter->IsLocallyControlled())
	{
		return 0.0;
	}
	// The server's own measurement. A time sent by the client could be forged to shoot further into the past.
	const APlayerState* PlayerState = Shooter->GetPlayerState();
	return ShieldbreakLagComp::RewindSecondsForPing(PlayerState ? PlayerState->GetPingInMilliseconds() : 0.f);
}

bool UShieldbreakLagCompSubsystem::TraceShot(const AShieldbreakCharacter* Shooter, const AActor* Weapon, const FVector& Origin, const FVector& Direction,
	float Range, double RewindSeconds, FHitResult& OutHit, bool& bOutRewound, bool& bOutHead) const
{
	bOutRewound = false;
	bOutHead = false;
	UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}

	struct FTarget
	{
		AShieldbreakCharacter* Character = nullptr;
		FShieldbreakHitboxes Boxes;
	};
	TArray<FTarget, TInlineAllocator<8>> Targets;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(ShieldbreakRewoundShot), true, Shooter);
	Params.AddIgnoredActor(Weapon);
	const double Now = World->GetRealTimeSeconds();
	for (TActorIterator<AShieldbreakCharacter> It(World); It; ++It)
	{
		AShieldbreakCharacter* Character = *It;
		// The dead are left to the world trace. Teammates are included: they stop bullets in a live trace too.
		if (Character == Shooter || !Character->IsAlive())
		{
			continue;
		}
		const FShieldbreakHitboxHistory* History = Histories.Find(Character);
		FTarget Target;
		if (History && History->Sample(Now - RewindSeconds, FShieldbreakHitboxes::Capture(*Character, Now), Target.Boxes))
		{
			Target.Character = Character;
			Targets.Add(Target);
			Params.AddIgnoredActor(Character);
		}
	}

	const FVector End = Origin + Direction * Range;
	const bool bWorldHit = World->LineTraceSingleByChannel(OutHit, Origin, End, ECC_Weapon, Params);

	// Anything behind what the world trace hit is out of reach.
	double Nearest = bWorldHit ? static_cast<double>(OutHit.Distance) : static_cast<double>(Range);
	AShieldbreakCharacter* Victim = nullptr;
	FShieldbreakHitboxHit Best;
	for (const FTarget& Target : Targets)
	{
		FShieldbreakHitboxHit Hit;
		if (ShieldbreakLagComp::TraceHitboxes(Target.Boxes, Origin, Direction, Nearest, Hit)
			&& (Hit.Distance < Nearest || (!bWorldHit && !Victim)))
		{
			Nearest = Hit.Distance;
			Victim = Target.Character;
			Best = Hit;
		}
	}
	if (!Victim)
	{
		return bWorldHit;
	}

	UPrimitiveComponent* Component = Victim->GetCapsuleComponent();
	if (Best.Part == EShieldbreakHitbox::Head)
	{
		Component = Victim->GetHeadMesh();
	}
	else if (Best.Part == EShieldbreakHitbox::Aegis)
	{
		Component = Victim->GetAegisMesh();
	}
	OutHit = FHitResult(Victim, Component, Origin + Direction * Best.Distance, Best.Normal);
	OutHit.bBlockingHit = true;
	OutHit.Distance = static_cast<float>(Best.Distance);
	OutHit.Time = Range > 0.f ? static_cast<float>(Best.Distance / Range) : 0.f;
	OutHit.TraceStart = Origin;
	OutHit.TraceEnd = End;
	bOutRewound = true;
	bOutHead = Best.bHead;
	return true;
}
