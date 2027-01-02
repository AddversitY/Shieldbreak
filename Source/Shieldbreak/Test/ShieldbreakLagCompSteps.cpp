// Self-test checks for server-side lag compensation (Game/ShieldbreakLagComp.h). Run only these with
// -SBSelfTest -SBTestFilter=LagComp. One process has no ping, so these feed the history made-up times; whether hits really
// come back under lag is measured by Tools/TestLagHits.ps1.

#include "Test/ShieldbreakSelfTest.h"

#include "Shieldbreak.h"
#include "CollisionQueryParams.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "Game/ShieldbreakLagComp.h"
#include "HAL/IConsoleManager.h"
#include "Player/ShieldbreakCharacter.h"
#include "Weapons/ShieldbreakDamageTypes.h"

namespace ShieldbreakLagCompStepsPrivate
{
	// Open floor on Crucible, 4 m apart: the same lane the other shooting checks use.
	const FVector ShooterSpot(1200.f, 1450.f, 100.f);
	const FVector TargetSpot(1600.f, 1450.f, 100.f);
	/** Sideways, so a shot at the old place misses the new one, and short enough not to count as a teleport. */
	const FVector SideStep(0.f, 200.f, 0.f);

	FShieldbreakHitboxes MakeBoxes(double Time, double X)
	{
		FShieldbreakHitboxes Boxes;
		Boxes.Time = Time;
		Boxes.Body = FVector(X, 0.0, 0.0);
		Boxes.BodyRadius = 40.0;
		Boxes.BodyHalfHeight = 92.0;
		Boxes.Head = Boxes.Body + FVector(0.0, 0.0, 72.0);
		Boxes.HeadRadius = 21.0;
		return Boxes;
	}

	/** Fires the same rays at the target's real collision and at its captured hitboxes, and describes every disagreement. */
	FString CompareWithLive(const AShieldbreakCharacter* Shooter, const AShieldbreakCharacter* Target, int32& OutHits, int32& OutHeads, int32& OutBarrier)
	{
		OutHits = OutHeads = OutBarrier = 0;
		const UWorld* World = Shooter->GetWorld();
		const FShieldbreakHitboxes Boxes = FShieldbreakHitboxes::Capture(*Target, World->GetRealTimeSeconds());
		const FVector Origin = Shooter->GetAimOrigin();
		constexpr float Range = 5000.f;
		FString Wrong;
		// Body, edges, head and clear misses, each a few cm away from any outline.
		for (const double Side : { -25.0, 0.0, 25.0, 45.0, 75.0 })
		{
			for (const double Up : { -40.0, 0.0, 72.0, 80.0, 125.0 })
			{
				const FVector Direction = (Target->GetActorLocation() + FVector(0.0, Side, Up) - Origin).GetSafeNormal();
				FHitResult Live;
				const FCollisionQueryParams Params(SCENE_QUERY_STAT(ShieldbreakLagCompParity), true, Shooter);
				const bool bLive = World->LineTraceSingleByChannel(Live, Origin, Origin + Direction * Range, ECC_Weapon, Params) && Live.GetActor() == Target;
				const bool bLiveBarrier = bLive && Live.GetComponent() == Target->GetAegisMesh();
				bool bLiveHead = bLive && Live.GetComponent() == Target->GetHeadMesh();
				if (bLive && !bLiveBarrier && !bLiveHead)
				{
					FHitResult HeadHit;
					bLiveHead = Target->GetHeadMesh()->LineTraceComponent(HeadHit, Origin, FVector(Live.ImpactPoint) + Direction * 120.0, Params);
				}

				FShieldbreakHitboxHit Hit;
				const bool bHit = ShieldbreakLagComp::TraceHitboxes(Boxes, Origin, Direction, Range, Hit);
				const bool bBarrier = bHit && Hit.Part == EShieldbreakHitbox::Aegis;
				const bool bHead = bHit && Hit.bHead;
				OutHits += bHit ? 1 : 0;
				OutHeads += bHead ? 1 : 0;
				OutBarrier += bBarrier ? 1 : 0;
				if (bHit != bLive || bBarrier != bLiveBarrier || bHead != bLiveHead || (bHit && FMath::Abs(Hit.Distance - Live.Distance) > 2.0))
				{
					Wrong += FString::Printf(TEXT("side %.0f up %.0f: live %d/%d/%d at %.1f, hitboxes %d/%d/%d at %.1f; "), Side, Up,
						bLive ? 1 : 0, bLiveHead ? 1 : 0, bLiveBarrier ? 1 : 0, Live.Distance, bHit ? 1 : 0, bHead ? 1 : 0, bBarrier ? 1 : 0, Hit.Distance);
				}
			}
		}
		return Wrong;
	}
}

void AShieldbreakSelfTest::BuildLagCompSteps()
{
	using namespace ShieldbreakLagCompStepsPrivate;

	Steps.Add({ TEXT("LagComp: how far a shot is rewound"), [this]()
	{
		IConsoleVariable* Enabled = IConsoleManager::Get().FindConsoleVariable(TEXT("sb.LagComp"));
		IConsoleVariable* MaxMs = IConsoleManager::Get().FindConsoleVariable(TEXT("sb.LagCompMaxMs"));
		IConsoleVariable* BiasMs = IConsoleManager::Get().FindConsoleVariable(TEXT("sb.LagCompBiasMs"));
		if (!Enabled || !MaxMs || !BiasMs)
		{
			Check(TEXT("The lag compensation settings exist"), false);
			return;
		}
		const float OldMax = MaxMs->GetFloat();
		const float OldBias = BiasMs->GetFloat();
		const auto MaxSource = static_cast<EConsoleVariableFlags>(MaxMs->GetFlags() & ECVF_SetByMask);
		const auto BiasSource = static_cast<EConsoleVariableFlags>(BiasMs->GetFlags() & ECVF_SetByMask);
		auto RewindMs = [MaxMs, MaxSource](float Cap, float Ping)
		{
			MaxMs->Set(Cap, MaxSource);
			return static_cast<float>(ShieldbreakLagComp::RewindSecondsForPing(Ping) * 1000.0);
		};
		BiasMs->Set(0.f, BiasSource);
		const float Whole = RewindMs(150.f, 80.f);
		const float Capped = RewindMs(120.f, 240.f);
		const float Huge = RewindMs(10000.f, 240.f);
		const float Negative = RewindMs(-50.f, 80.f);
		const float Unknown = RewindMs(150.f, 0.f);
		MaxMs->Set(OldMax, MaxSource);
		BiasMs->Set(OldBias, BiasSource);
		Check(TEXT("A shot is rewound by the whole ping"), FMath::IsNearlyEqual(Whole, 80.f, 0.01f), FString::Printf(TEXT("%.1f ms for 80"), Whole));
		Check(TEXT("...up to sb.LagCompMaxMs, and never past 150 ms"), FMath::IsNearlyEqual(Capped, 120.f, 0.01f) && FMath::IsNearlyEqual(Huge, 150.f, 0.01f),
			FString::Printf(TEXT("%.1f and %.1f ms"), Capped, Huge));
		Check(TEXT("...and not at all with no ping yet or a negative cap"), Unknown == 0.f && Negative == 0.f);
	}, nullptr, 5.f });

	Steps.Add({ TEXT("LagComp: hitbox history"), [this]()
	{
		const FShieldbreakHitboxes Live = MakeBoxes(1.2, 120.0);
		FShieldbreakHitboxes Out;
		FShieldbreakHitboxHistory Walk;
		Check(TEXT("An empty history has no answer"), !Walk.Sample(1.0, Live, Out));
		Walk.Add(MakeBoxes(1.0, 0.0));
		Walk.Add(MakeBoxes(1.1, 100.0));
		const bool bBetween = Walk.Sample(1.05, Live, Out);
		Check(TEXT("Between two samples the body is between them"), bBetween && FMath::IsNearlyEqual(Out.Body.X, 50.0, 0.01) && FMath::IsNearlyEqual(Out.Head.X, 50.0, 0.01),
			FString::Printf(TEXT("x %.2f"), Out.Body.X));
		const bool bRecent = Walk.Sample(1.15, Live, Out);
		Check(TEXT("After the last sample it blends toward the live body"), bRecent && FMath::IsNearlyEqual(Out.Body.X, 110.0, 0.01), FString::Printf(TEXT("x %.2f"), Out.Body.X));
		Check(TEXT("Before the first sample there is no answer"), !Walk.Sample(0.9, Live, Out));

		FShieldbreakHitboxHistory Jump;
		Jump.Add(MakeBoxes(1.0, 0.0));
		Jump.Add(MakeBoxes(1.1, 1000.0));
		const bool bBefore = Jump.Sample(1.04, Live, Out);
		const double BeforeX = Out.Body.X;
		const bool bAfter = Jump.Sample(1.06, Live, Out);
		Check(TEXT("Nobody is ever halfway along a teleport"), bBefore && bAfter && BeforeX == 0.0 && Out.Body.X == 1000.0, FString::Printf(TEXT("x %.0f then %.0f"), BeforeX, Out.Body.X));

		FShieldbreakHitboxes BeforeTurn = MakeBoxes(1.0, 0.0);
		BeforeTurn.bAegisRaised = true;
		const FVector BarrierOffset(55.0, 0.0, 15.0);
		BeforeTurn.Aegis = BarrierOffset;
		FShieldbreakHitboxes AfterTurn = BeforeTurn;
		AfterTurn.Time = 1.1;
		AfterTurn.AegisRotation = FRotator(0.0, 180.0, 0.0).Quaternion();
		AfterTurn.Aegis = AfterTurn.AegisRotation.RotateVector(BarrierOffset);
		const FShieldbreakHitboxes Turning = FShieldbreakHitboxes::Blend(BeforeTurn, AfterTurn, 1.05);
		Check(TEXT("A turning Aegis stays attached in front of the body"),
			Turning.AegisRotation.UnrotateVector(Turning.Aegis - Turning.Body).Equals(BarrierOffset, 0.01));

		FShieldbreakHitboxHit GrazingHit;
		const FVector GrazingDirection = FVector(-0.00005, 0.0, 1.0).GetSafeNormal();
		Check(TEXT("A nearly vertical ray hits the capsule side before the cap"),
			ShieldbreakLagComp::TraceHitboxes(MakeBoxes(1.0, 0.0), FVector(40.001, 0.0, -40.0), GrazingDirection, 50.0, GrazingHit)
			&& GrazingHit.Part == EShieldbreakHitbox::Body && FMath::IsNearlyEqual(GrazingHit.Distance, 20.0, 0.01));

		FShieldbreakHitboxHistory Long;
		double Time = 0.0;
		for (int32 Index = 0; Index < 100; ++Index)
		{
			Time += FShieldbreakHitboxHistory::MinInterval;
			Long.Add(MakeBoxes(Time, Time * 100.0));
		}
		const double Furthest = Time - ShieldbreakLagComp::HardMaxMs * 0.001;
		Check(TEXT("At the fastest sampling the ring still covers 150 ms, and no more than it holds"),
			Long.Num() == FShieldbreakHitboxHistory::Capacity && Long.Sample(Furthest, MakeBoxes(Time, Time * 100.0), Out)
			&& FMath::IsNearlyEqual(Out.Body.X, Furthest * 100.0, 0.01) && !Long.Sample(Time - 0.5, Live, Out),
			FString::Printf(TEXT("%d samples"), Long.Num()));
	}, nullptr, 5.f });

	Steps.Add({ TEXT("LagComp: hitboxes match the live ones"),
		[this]()
		{
			ClearDummies();
			A = SpawnDummy(ShooterSpot, 0.f, true);
			B = SpawnDummy(TargetSpot, 180.f, false);
		},
		[this](float Elapsed)
		{
			if (!A || !B) { Check(TEXT("The two fighters spawned"), false); return true; }
			int32 Hits = 0, Heads = 0, Barrier = 0;
			if (Phase == 0)
			{
				if (Elapsed < 0.5f) { return false; }
				const FString Wrong = CompareWithLive(A, B, Hits, Heads, Barrier);
				Check(TEXT("Standing: every ray agrees with the live trace"), Wrong.IsEmpty() && Hits > 0 && Heads > 0 && Barrier == 0,
					FString::Printf(TEXT("%d hits, %d head. %s"), Hits, Heads, *Wrong));
				B->GiveEquipment(EShieldbreakEquipment::Aegis);
				B->SetUsingEquipment(true);
				Mark = Now();
				Phase = 1;
				return false;
			}
			if (Phase == 1)
			{
				if (Now() - Mark < 0.2f) { return false; }
				const FString Wrong = CompareWithLive(A, B, Hits, Heads, Barrier);
				Check(TEXT("Aegis raised: every ray agrees with the live trace"), B->IsAegisRaised() && Wrong.IsEmpty() && Barrier > 0,
					FString::Printf(TEXT("%d hits, %d on the barrier. %s"), Hits, Barrier, *Wrong));
				B->SetUsingEquipment(false);
				B->Crouch();
				Mark = Now();
				Phase = 2;
				return false;
			}
			if (Now() - Mark < 0.4f) { return false; }
			const FString Wrong = CompareWithLive(A, B, Hits, Heads, Barrier);
			const float HalfHeight = B->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
			Check(TEXT("Crouched: every ray agrees with the live trace"), HalfHeight < 90.f && Wrong.IsEmpty() && Hits > 0 && Heads > 0 && Barrier == 0,
				FString::Printf(TEXT("half height %.0f, %d hits, %d head. %s"), HalfHeight, Hits, Heads, *Wrong));
			ClearDummies();
			return true;
		}, 6.f });

	Steps.Add({ TEXT("LagComp: rewound shots"),
		[this]()
		{
			ClearDummies();
			A = PossessLocalDummy(FTransform(ShooterSpot));
			B = SpawnDummy(TargetSpot, 180.f, false);
		},
		[this](float Elapsed)
		{
			if (Elapsed < 0.5f) { return false; }
			UWorld* World = GetWorld();
			UShieldbreakLagCompSubsystem* LagComp = World->GetSubsystem<UShieldbreakLagCompSubsystem>();
			IConsoleVariable* Enabled = IConsoleManager::Get().FindConsoleVariable(TEXT("sb.LagComp"));
			if (!A || !B || !LagComp || !Enabled) { Check(TEXT("The two fighters and the lag compensation exist"), false); return true; }

			const int32 OldEnabled = Enabled->GetInt();
			const auto EnabledSource = static_cast<EConsoleVariableFlags>(Enabled->GetFlags() & ECVF_SetByMask);
			Enabled->Set(1, EnabledSource);
			Check(TEXT("The host's own shots are never rewound"), UShieldbreakLagCompSubsystem::GetRewindSeconds(A) == 0.0);
			Enabled->Set(OldEnabled, EnabledSource);

			// The target stood still, then stepped 2 m aside between 100 and 20 ms ago.
			const double Time = World->GetRealTimeSeconds();
			const FVector Old = B->GetActorLocation();
			const FVector New = Old + SideStep;
			LagComp->Record(B, Time - 0.2);
			LagComp->Record(B, Time - 0.1);
			B->SetActorLocation(New, false, nullptr, ETeleportType::TeleportPhysics);
			LagComp->Record(B, Time - 0.02);

			const FVector Eye = A->GetAimOrigin();
			FHitResult Hit;
			bool bRewound = false, bHead = false;
			auto Shoot = [&](const FVector& Target, double Rewind)
			{
				const bool bHit = LagComp->TraceShot(A, nullptr, Eye, (Target - Eye).GetSafeNormal(), 5000.f, Rewind, Hit, bRewound, bHead);
				return bHit && Hit.GetActor() == B.Get();
			};
			const bool bOldPlace = Shoot(Old, 0.12);
			Check(TEXT("A shot rewound 120 ms hits where the target was"), bOldPlace && bRewound && !bHead && Hit.GetComponent() == B->GetCapsuleComponent());
			FHitResult Live;
			const FCollisionQueryParams Params(SCENE_QUERY_STAT(ShieldbreakLagCompLive), true, A.Get());
			const bool bLive = World->LineTraceSingleByChannel(Live, Eye, Eye + (Old - Eye).GetSafeNormal() * 5000.f, ECC_Weapon, Params) && Live.GetActor() == B.Get();
			Check(TEXT("...where a live trace misses"), !bLive);
			Check(TEXT("...and not where the target is now"), !Shoot(New, 0.12));
			Check(TEXT("The head is rewound with the body"), Shoot(Old + FVector(0.f, 0.f, 72.f), 0.12) && bRewound && bHead);
			Check(TEXT("Rewound 60 ms, the target is halfway"), Shoot((Old + New) * 0.5, 0.06) && bRewound && !Shoot(Old, 0.06));
			Check(TEXT("Further back than the history goes, the live target counts"), Shoot(New, 0.5) && !bRewound);

			const float EdgeRange = 360.f;
			const FVector EdgeOrigin = Old - FVector(EdgeRange + B->GetCapsuleComponent()->GetScaledCapsuleRadius(), 0.0, 0.0);
			const bool bEdge = LagComp->TraceShot(A, nullptr, EdgeOrigin, FVector::ForwardVector, EdgeRange, 0.12, Hit, bRewound, bHead);
			Check(TEXT("A rewound body at the exact range limit is hit"), bEdge && bRewound && Hit.GetActor() == B.Get()
				&& Hit.GetComponent() == B->GetCapsuleComponent() && Hit.Distance == EdgeRange);

			Damage(B, 1000.f, UDamageType_Ballistic::StaticClass());
			const bool bDead = !B->IsAlive();
			Shoot(Old, 0.12);
			Check(TEXT("Someone dead by now can't be hit in the past"), bDead && !bRewound);
			ClearDummies();
			return true;
		}, 5.f });

	Steps.Add({ TEXT("LagComp: cover stops a rewound shot"),
		[this]()
		{
			ClearDummies();
			A = SpawnDummy(ShooterSpot, 0.f, true);
			B = SpawnDummy(TargetSpot, 180.f, false);
			const FVector Middle = (ShooterSpot + TargetSpot) * 0.5f;
			Probe = SpawnTestBlock(FVector(Middle.X, Middle.Y, FloorZ(Middle)), FVector(20.f, 100.f, 300.f));
		},
		[this](float Elapsed)
		{
			if (Elapsed < 0.5f) { return false; }
			UShieldbreakLagCompSubsystem* LagComp = GetWorld()->GetSubsystem<UShieldbreakLagCompSubsystem>();
			if (!A || !B || !LagComp || !Probe.IsValid()) { Check(TEXT("The two fighters and the wall exist"), false); return true; }
			const double Time = GetWorld()->GetRealTimeSeconds();
			LagComp->Record(B, Time - 0.2);
			LagComp->Record(B, Time - 0.1);
			const FVector Eye = A->GetAimOrigin();
			FHitResult Hit;
			bool bRewound = false, bHead = false;
			const bool bHit = LagComp->TraceShot(A, nullptr, Eye, (B->GetActorLocation() - Eye).GetSafeNormal(), 5000.f, 0.12, Hit, bRewound, bHead);
			Check(TEXT("A wall in the way stops a rewound shot"), bHit && !bRewound && !bHead && Hit.GetActor() == Probe.Get(),
				Hit.GetActor() ? Hit.GetActor()->GetName() : FString(TEXT("nothing")));
			ClearDummies();
			return true;
		}, 5.f });
}
