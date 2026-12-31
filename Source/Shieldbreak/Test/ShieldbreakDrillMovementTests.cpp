// -SBSelfTest -SBDrills, movement part: the ramp and ledge measurements behind D04 and D05, the drill orders of the bots, and
// scripted runs of D03, D04 and D05. The runs drive the player's own pawn through the calls the input handlers make, so
// they pass only if a player could do the same on this map.

#include "Test/ShieldbreakSelfTest.h"

#include "AI/ShieldbreakBotController.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "Game/ShieldbreakArena.h"
#include "Game/ShieldbreakGameMode.h"
#include "Game/ShieldbreakMaps.h"
#include "GameFramework/Controller.h"
#include "Player/ShieldbreakCharacter.h"
#include "Player/ShieldbreakMovementComponent.h"
#include "Player/ShieldbreakPlayerController.h"
#include "Practice/ShieldbreakDrillCatalog.h"
#include "Practice/ShieldbreakDrillDirector.h"
#include "Practice/ShieldbreakDrillProgress.h"
#include "Weapons/ShieldbreakWeapon.h"

namespace ShieldbreakDrillMovementTestsPrivate
{
	FVector AheadOf(float Yaw)
	{
		return FRotator(0.f, Yaw, 0.f).Vector();
	}

	/** How far Point is past Origin, along Yaw. */
	double DistancePast(const FVector& Origin, float Yaw, const FVector& Point)
	{
		return FVector::DotProduct(Point - Origin, AheadOf(Yaw));
	}

	double FeetHeight(const AShieldbreakCharacter& Who)
	{
		return Who.GetActorLocation().Z - Who.GetSimpleCollisionHalfHeight();
	}

	bool IsOnGround(const AShieldbreakCharacter& Who)
	{
		const UShieldbreakMovementComponent* Movement = Who.GetShieldbreakMovement();
		return Movement && Movement->IsMovingOnGround();
	}

	bool IsSliding(const AShieldbreakCharacter& Who)
	{
		const UShieldbreakMovementComponent* Movement = Who.GetShieldbreakMovement();
		return Movement && Movement->IsSliding();
	}

	/** Stops, lets go of everything and stands on this spot. */
	void PutOn(AShieldbreakCharacter& Who, const FVector& Feet)
	{
		Who.StopCrouchOrSlide();
		Who.ReleaseJump();
		Who.SetSprinting(false);
		if (UShieldbreakMovementComponent* Movement = Who.GetShieldbreakMovement())
		{
			Movement->StopMovementImmediately();
		}
		// Measured standing: a pawn that is still crouched drops the last bit.
		const float HalfHeight = GetDefault<AShieldbreakCharacter>()->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
		Who.SetActorLocation(Feet + FVector(0.0, 0.0, HalfHeight + 5.0), false, nullptr, ETeleportType::TeleportPhysics);
	}

	/** One frame of holding the movement keys towards Direction, looking that way. */
	void Push(AShieldbreakCharacter& Who, const FVector& Direction, bool bSprint)
	{
		const FVector Flat = Direction.GetSafeNormal2D();
		if (AController* const Controller = Who.GetController())
		{
			Controller->SetControlRotation(Flat.Rotation());
		}
		Who.SetSprinting(bSprint);
		Who.AddMovementInput(Flat);
	}

	/** A scripted run of one drill. The step's Update owns the script; this is the bookkeeping. */
	struct FMoveRun
	{
		TWeakObjectPtr<AShieldbreakDrillDirector> Director;
		int32 Phase = 0;
		float PhaseSince = 0.f;
		float BriefingSince = -1.f;
		/** Steps seen in order, one by one. */
		int32 SeenSteps = 0;
		bool bSawHint = false;
		int32 Count = 0;

		void Start(UWorld* World, FName DrillId)
		{
			AShieldbreakGameMode* const Rules = World ? World->GetAuthGameMode<AShieldbreakGameMode>() : nullptr;
			if (Rules && Rules->BeginDrillSession(DrillId))
			{
				Director = AShieldbreakDrillDirector::Find(World);
			}
		}

		void Go(int32 NewPhase, float TimeNow)
		{
			Phase = NewPhase;
			PhaseSince = TimeNow;
		}

		/** The player's pawn while the attempt runs, else null. Gets the briefing over with. */
		AShieldbreakCharacter* Tick(float TimeNow)
		{
			AShieldbreakCharacter* const Trainee = Director.IsValid() ? Director->GetTrainee() : nullptr;
			if (!Trainee)
			{
				return nullptr;
			}
			const FDrillHudState& Hud = Director->GetHudState();
			if (Hud.State == EDrillState::Briefing)
			{
				BriefingSince = BriefingSince < 0.f ? TimeNow : BriefingSince;
				if (TimeNow - BriefingSince > 0.4f)
				{
					Trainee->AddMovementInput(Trainee->GetActorForwardVector());
				}
			}
			if (Hud.State != EDrillState::Running)
			{
				PhaseSince = TimeNow;
				return nullptr;
			}
			SeenSteps += Hud.StepIndex == SeenSteps ? 1 : 0;
			return Trainee;
		}

		bool IsOver(float Elapsed, float Limit) const
		{
			return !Director.IsValid() || Director->GetHudState().IsShowingResults() || Elapsed > Limit;
		}

		bool HasPassed() const
		{
			const FDrillDefinition* const Drill = Director.IsValid() ? Director->GetDrill() : nullptr;
			return Drill && Director->GetState() == EDrillState::Passed && SeenSteps == Drill->GetTotalSteps();
		}

		/** What the results panel shows for this objective or penalty line, or empty. */
		FString GetRow(FName LineId) const
		{
			const FDrillDefinition* const Drill = Director.IsValid() ? Director->GetDrill() : nullptr;
			if (!Drill)
			{
				return FString();
			}
			FString Label;
			for (const FDrillObjectiveLine& Line : Drill->Objectives)
			{
				Label = Line.Id == LineId ? Line.Label.ToString() : Label;
			}
			for (const FDrillPenaltyLine& Line : Drill->Penalties)
			{
				Label = Line.Id == LineId ? Line.Label.ToString() : Label;
			}
			for (const FDrillResultLine& Row : Director->GetHudState().ResultLines)
			{
				// A penalty row has its count after the label.
				if (!Label.IsEmpty() && Row.Label.StartsWith(Label))
				{
					return Row.Value;
				}
			}
			return FString();
		}

		FString Describe() const
		{
			if (!Director.IsValid())
			{
				return TEXT("the drill did not start");
			}
			const FDrillHudState& Hud = Director->GetHudState();
			FString Text = FString::Printf(TEXT("state %d, step %d, %d steps seen, script phase %d, %d points, %.1f s"), static_cast<int32>(Hud.State),
				Hud.StepIndex, SeenSteps, Phase, Hud.Score, Hud.TimeTaken);
			for (const FDrillResultLine& Row : Hud.ResultLines)
			{
				Text += FString::Printf(TEXT(", %s %s"), *Row.Label, *Row.Value);
			}
			return Text;
		}

		void CleanUp() const
		{
			if (Director.IsValid())
			{
				if (AShieldbreakCharacter* const Trainee = Director->GetTrainee())
				{
					Trainee->StopCrouchOrSlide();
					Trainee->ReleaseJump();
					Trainee->SetSprinting(false);
				}
				Director->AbandonDrill();
			}
			ShieldbreakDrillProgress::Reset();
		}
	};

	/** One jump at a ledge by a test pawn. */
	struct FLedgeTry
	{
		const TCHAR* Name;
		const TCHAR* StartAnchor;
		const TCHAR* LedgeAnchor;
		/** From the ledge anchor back to the edge. */
		double EdgeBehind;
		bool bTuck;
		bool bPower;
		bool bShouldReach;
	};
	const FLedgeTry LedgeTries[] =
	{
		{ TEXT("A, plain jump"), TEXT("D05.Start"), TEXT("D05.LedgeA"), 90.0, false, false, false },
		{ TEXT("A, crouch-jump"), TEXT("D05.Start"), TEXT("D05.LedgeA"), 90.0, true, false, true },
		{ TEXT("B, crouch-jump"), TEXT("D05.StartB"), TEXT("D05.LedgeB"), 130.0, true, false, false },
		{ TEXT("B, full Power Jump"), TEXT("D05.StartB"), TEXT("D05.LedgeB"), 130.0, false, true, true },
		// The D13 ledge must reject both approaches even before the grenade lesson goes live.
		{ TEXT("D13, crouch-jump"), TEXT("D13.Start"), TEXT("D13.Ledge"), 120.0, true, false, false },
		{ TEXT("D13, full Power Jump"), TEXT("D13.Start"), TEXT("D13.Ledge"), 120.0, false, true, false },
	};
	constexpr double RunUp = 420.0;
	constexpr double JumpFrom = 360.0;
	constexpr double PowerFrom = 150.0;

	struct FLedgeState
	{
		int32 Try = 0;
		FDrillAnchorSet Start;
		FDrillAnchorSet Ledge;
		double Highest = 0.0;
		bool bFullCharge = false;
		bool bAirTuck = false;
		bool bAllAsPlanned = true;
		FString Report;
	};
}

void AShieldbreakSelfTest::BuildMovementDrillSetupSteps()
{
	using namespace ShieldbreakDrillMovementTestsPrivate;

	// ---- The ramp: is it the longest one, and does going down it pay? ----
	// Keel's longest descent runs 800 uu. Keep the 1500 uu requirement separate from the flat comparison.
	const TSharedRef<float> RampEntrySpeed = MakeShared<float>(0.f);
	Steps.Add({ TEXT("Drill slide ramp - Drills.Anchors.SlideRamp"),
		[this]()
		{
			ClearDummies();
			FDrillAnchorSet Start;
			const AShieldbreakArena* Arena = AShieldbreakArena::Find(GetWorld());
			if (Arena && ShieldbreakDrillCatalog::ResolveAnchor(Arena->GetLayout(), TEXT("D04.Start"), false, Start))
			{
				A = SpawnDummy(Start.Location + FVector(0.0, 0.0, 100.0), Start.Yaw, true);
			}
		},
		[this, RampEntrySpeed](float Elapsed)
		{
			const AShieldbreakArena* Arena = AShieldbreakArena::Find(GetWorld());
			FDrillAnchorSet Start;
			FDrillAnchorSet Top;
			FDrillAnchorSet Foot;
			if (!A || !Arena || !ShieldbreakDrillCatalog::ResolveAnchor(Arena->GetLayout(), TEXT("D04.Start"), false, Start)
				|| !ShieldbreakDrillCatalog::ResolveAnchor(Arena->GetLayout(), TEXT("D04.RampTop"), false, Top)
				|| !ShieldbreakDrillCatalog::ResolveAnchor(Arena->GetLayout(), TEXT("D04.RampFoot"), false, Foot))
			{
				Check(TEXT("Drills.Anchors.SlideRamp"), false, TEXT("no pawn, or an anchor is missing"));
				return true;
			}
			if (Elapsed < 0.4f)
			{
				return false;
			}
			const FVector Down = (Foot.Location - Top.Location).GetSafeNormal2D();
			const float Yaw = static_cast<float>(Down.Rotation().Yaw);
			const double PastTop = DistancePast(Top.Location, Yaw, A->GetActorLocation());
			const float Speed = static_cast<float>(A->GetVelocity().Size()); // along the slope, not its shadow on the floor
			constexpr float MeasureAfter = 0.45f;
			switch (Phase)
			{
			case 0: // on the flat deck before the ramp
			case 2: // just past the top of the ramp
				Push(*A, Down, true);
				if (Speed > 950.f && PastTop > (Phase == 0 ? -900.0 : 20.0))
				{
					A->StartCrouchOrSlide();
					Mark = Now();
					++Phase;
				}
				return false;
			case 1:
				Push(*A, Down, true);
				if (Now() - Mark < MeasureAfter) { return false; }
				Value0 = IsSliding(*A) ? Speed : 0.f;
				PutOn(*A, Start.Location);
				Phase = 2;
				return false;
			default:
				Push(*A, Down, true);
				// Sample after the slide's entry boost so it cannot count as downhill acceleration.
				if (*RampEntrySpeed == 0.f && IsSliding(*A)) { *RampEntrySpeed = Speed; }
				if (Now() - Mark < MeasureAfter) { return false; }
				Value1 = IsSliding(*A) ? Speed : 0.f;
				break;
			}

			const double Run = FVector::Dist2D(Top.Location, Foot.Location);
			const double Drop = Top.Location.Z - Foot.Location.Z;
			double Longest = 0.0;
			for (const FShieldbreakMapRamp& Ramp : Arena->GetLayout().Ramps)
			{
				Longest = FMath::Max(Longest, FVector::Dist2D(Ramp.Start, Ramp.End));
			}
			Check(TEXT("Drills.Anchors.SlideRamp"), Run >= 1500.0 && Drop > 0.0 && *RampEntrySpeed > 0.f && Value1 > *RampEntrySpeed,
				FString::Printf(TEXT("need 1500 downhill and a speed gain, run %.0f (longest %.0f), speed %.0f to %.0f uu/s"), Run, Longest, *RampEntrySpeed, Value1));
			Lines.Add(FString::Printf(TEXT("INFO  drop %.0f, speed after %.2f s on ramp %.0f uu/s, flat %.0f uu/s, difference %.0f uu/s"),
				Drop, MeasureAfter, Value1, Value0, Value1 - Value0));
			ClearDummies();
			return true;
		}, 12.f });

	// ---- The ledges: each one needs the jump it teaches ----
	const TSharedRef<FLedgeState> Ledges = MakeShared<FLedgeState>();
	Steps.Add({ TEXT("Drill ledge heights - Drills.Anchors.LedgeHeights"),
		[this]()
		{
			ClearDummies();
			FDrillAnchorSet Start;
			const AShieldbreakArena* Arena = AShieldbreakArena::Find(GetWorld());
			if (Arena && ShieldbreakDrillCatalog::ResolveAnchor(Arena->GetLayout(), TEXT("D05.Start"), false, Start))
			{
				A = SpawnDummy(Start.Location + FVector(0.0, 0.0, 100.0), Start.Yaw, true);
			}
		},
		[this, Ledges](float Elapsed)
		{
			const AShieldbreakArena* Arena = AShieldbreakArena::Find(GetWorld());
			const UShieldbreakMovementComponent* Movement = A ? A->GetShieldbreakMovement() : nullptr;
			if (!Arena || !Movement)
			{
				Check(TEXT("Drills.Anchors.LedgeHeights"), false, TEXT("no pawn or no arena"));
				return true;
			}
			if (Ledges->Try >= static_cast<int32>(UE_ARRAY_COUNT(LedgeTries)))
			{
				Check(TEXT("Drills.Anchors.LedgeHeights"), Ledges->bAllAsPlanned, Ledges->Report);
				ClearDummies();
				return true;
			}

			const FLedgeTry& Try = LedgeTries[Ledges->Try];
			const FVector Ahead = AheadOf(Ledges->Ledge.Yaw);
			const double ToEdge = -DistancePast(Ledges->Ledge.Location, Ledges->Ledge.Yaw, A->GetActorLocation()) - Try.EdgeBehind;
			switch (Phase)
			{
			case 0:
			{
				if (!ShieldbreakDrillCatalog::ResolveAnchor(Arena->GetLayout(), Try.StartAnchor, false, Ledges->Start)
					|| !ShieldbreakDrillCatalog::ResolveAnchor(Arena->GetLayout(), Try.LedgeAnchor, false, Ledges->Ledge))
				{
					Check(TEXT("Drills.Anchors.LedgeHeights"), false, FString::Printf(TEXT("%s: an anchor is missing"), Try.Name));
					return true;
				}
				// The same distance from the edge every time, on the start anchor's floor.
				FVector Spot = Ledges->Ledge.Location - AheadOf(Ledges->Ledge.Yaw) * (Try.EdgeBehind + (Try.bPower ? PowerFrom : RunUp));
				Spot.Z = Ledges->Start.Location.Z;
				PutOn(*A, Spot);
				Ledges->Highest = 0.0;
				Ledges->bFullCharge = false;
				Ledges->bAirTuck = false;
				break;
			}
			case 1: // settle, then run up (or crouch and charge)
				if (Now() - Mark < 0.4f) { return false; }
				if (Try.bPower)
				{
					A->StartCrouchOrSlide();
					break;
				}
				Push(*A, Ahead, false);
				if (ToEdge > JumpFrom) { return false; }
				A->PressJump();
				Phase = 4;
				Mark = Now();
				return false;
			case 2:
				if (Now() - Mark < 0.3f) { return false; }
				A->PressJump();
				break;
			case 3:
				if (Now() - Mark < 0.7f) { return false; }
				Ledges->bFullCharge = Movement->GetPowerJumpCharge() >= 0.99f;
				A->ReleaseJump();
				break;
			default:
				Push(*A, Ahead, false);
				Ledges->Highest = FMath::Max(Ledges->Highest, FeetHeight(*A) - Ledges->Start.Location.Z);
				Ledges->bAirTuck |= Movement->IsFalling() && A->bIsCrouched;
				if (Now() - Mark > 0.1f && !Try.bPower) { A->ReleaseJump(); }
				if (Now() - Mark > 0.3f && Try.bTuck) { A->StartCrouchOrSlide(); }
				if (Now() - Mark < 0.5f || (!IsOnGround(*A) && Now() - Mark < 2.5f)) { return false; }
				{
					const bool bValidJump = IsOnGround(*A) && Ledges->Highest > 100.0
						&& (!Try.bPower || Ledges->bFullCharge) && (!Try.bTuck || Ledges->bAirTuck);
					const bool bReached = FeetHeight(*A) > Ledges->Ledge.Location.Z - 60.0;
					Ledges->bAllAsPlanned &= bValidJump && bReached == Try.bShouldReach;
					Ledges->Report += FString::Printf(TEXT("%s%s: %s (rise %.0f, feet got to %.0f)"), Ledges->Report.IsEmpty() ? TEXT("") : TEXT("; "), Try.Name,
						!bValidJump ? TEXT("incomplete jump") : bReached ? TEXT("up") : TEXT("not up"), Ledges->Ledge.Location.Z - Ledges->Start.Location.Z, Ledges->Highest);
				}
				++Ledges->Try;
				Phase = 0;
				return false;
			}
			++Phase;
			Mark = Now();
			return false;
		}, 32.f });

	// ---- Bots: no order means the normal bot ----
	Steps.Add({ TEXT("Bot without a drill order - Drills.Regression.BotBehaviour"),
		[this]()
		{
			ClearDummies();
			FDrillAnchorSet Where;
			const AShieldbreakArena* Arena = AShieldbreakArena::Find(GetWorld());
			if (Arena && ShieldbreakDrillCatalog::ResolveAnchor(Arena->GetLayout(), TEXT("D04.Start"), false, Where))
			{
				A = SpawnTeamDummy(Where.Location + FVector(0.0, 0.0, 100.0), Where.Yaw, 1);
			}
			const AShieldbreakBotController* Bot = A ? Cast<AShieldbreakBotController>(A->GetController()) : nullptr;
			// Read before it has ever ticked: this is how every bot in a match starts out.
			Check(TEXT("Drills.Regression.BotBehaviour"), Bot && Bot->GetDrillOrder() == EDrillBotOrder::Duel
				&& GetDefault<AShieldbreakBotController>()->GetDrillOrder() == EDrillBotOrder::Duel, Bot ? TEXT("no order") : TEXT("no bot"));
			if (A && A->GetController())
			{
				LastHand = A->GetActorLocation();
				A->GetController()->SetActorTickEnabled(true);
			}
		},
		[this](float Elapsed)
		{
			if (!A) { return true; }
			Value0 = FMath::Max(Value0, static_cast<float>(FVector::Dist2D(A->GetActorLocation(), LastHand)));
			if (Value0 < 300.f && Elapsed < 6.f) { return false; }
			Check(TEXT("Drills.Regression.BotBehaviour (it still goes about its match)"), Value0 >= 300.f, FString::Printf(TEXT("%.0f away after %.1f s"), Value0, Elapsed));
			ClearDummies();
			return true;
		}, 8.f });

	// ---- Bots: Hold and StrafeOnly, facing an enemy they would normally fight ----
	auto StageOrder = [this](EDrillBotOrder Order)
	{
		ClearDummies();
		FDrillAnchorSet Here;
		const AShieldbreakArena* Arena = AShieldbreakArena::Find(GetWorld());
		if (!Arena || !ShieldbreakDrillCatalog::ResolveAnchor(Arena->GetLayout(), TEXT("D03.Start"), false, Here))
		{
			return;
		}
		const FVector Up(0.0, 0.0, 100.0);
		A = SpawnTeamDummy(Here.Location + Up, Here.Yaw, 0);
		B = SpawnTeamDummy(Here.Location + AheadOf(Here.Yaw) * 900.0 + Up, Here.Yaw + 180.f, 1);
		if (AShieldbreakBotController* Bot = B ? Cast<AShieldbreakBotController>(B->GetController()) : nullptr)
		{
			Bot->SetControlRotation(FRotator(0.f, Here.Yaw + 180.f, 0.f));
			Bot->SetDrillOrder(Order, FDrillOrderParams());
			Bot->SetActorTickEnabled(true);
		}
	};

	Steps.Add({ TEXT("Bot drill order Hold - Drills.Bots.Orders"),
		[StageOrder]() { StageOrder(EDrillBotOrder::Hold); },
		[this](float Elapsed)
		{
			if (!A || !B || !B->GetCurrentWeapon())
			{
				if (Elapsed < 1.f) { return false; }
				Check(TEXT("Drills.Bots.Orders (Hold)"), false, TEXT("no bots"));
				ClearDummies();
				return true;
			}
			if (Elapsed < 0.5f) { return false; }
			if (Phase == 0)
			{
				LastHand = B->GetActorLocation();
				Value1 = static_cast<float>(B->GetCurrentWeapon()->GetAmmoInMagazine());
				Mark = Elapsed;
				Phase = 1;
			}
			Value0 = FMath::Max(Value0, static_cast<float>(FVector::Dist(B->GetActorLocation(), LastHand)));
			if (Elapsed - Mark < 5.f) { return false; }
			const int32 Shots = FMath::RoundToInt(Value1) - B->GetCurrentWeapon()->GetAmmoInMagazine();
			const AShieldbreakBotController* Bot = Cast<AShieldbreakBotController>(B->GetController());
			DrillOrderChecks.bHold = Bot && Bot->GetDrillOrder() == EDrillBotOrder::Hold && Value0 < 10.f && Shots == 0;
			Check(TEXT("Drills.Bots.Orders (Hold)"), DrillOrderChecks.bHold, FString::Printf(TEXT("moved %.1f, fired %d rounds in 5 s"), Value0, Shots));
			ClearDummies();
			return true;
		}, 8.f });

	const TSharedRef<int32> Turns = MakeShared<int32>(0);
	Steps.Add({ TEXT("Bot drill order StrafeOnly - Drills.Bots.Orders"),
		[StageOrder, Turns]()
		{
			*Turns = 0;
			StageOrder(EDrillBotOrder::StrafeOnly);
		},
		[this, Turns](float Elapsed)
		{
			AShieldbreakBotController* Bot = B ? Cast<AShieldbreakBotController>(B->GetController()) : nullptr;
			if (!A || !Bot || !B->GetCurrentWeapon())
			{
				if (Elapsed < 1.f) { return false; }
				Check(TEXT("Drills.Bots.Orders (StrafeOnly)"), false, TEXT("no bots"));
				ClearDummies();
				return true;
			}
			if (Elapsed < 0.5f) { return false; }
			const int32 Rounds = B->GetCurrentWeapon()->GetAmmoInMagazine();
			if (Phase == 0)
			{
				LastHand = B->GetActorLocation();
				Value1 = static_cast<float>(Rounds);
				Mark = Elapsed;
				Phase = 1;
			}
			if (Phase == 1)
			{
				// The two stand along X, so the strafe is along Y. Value0 is the way it last went.
				const float Sideways = static_cast<float>(B->GetVelocity().Y);
				if (FMath::Abs(Sideways) > 200.f && Sideways * Value0 <= 0.f)
				{
					*Turns += Value0 != 0.f ? 1 : 0;
					Value0 = Sideways > 0.f ? 1.f : -1.f;
				}
				if (Elapsed - Mark < 5.f) { return false; }
				const int32 Shots = FMath::RoundToInt(Value1) - Rounds;
				const double Fell = LastHand.Z - B->GetActorLocation().Z;
				DrillOrderChecks.bStrafe = Bot->GetDrillOrder() == EDrillBotOrder::StrafeOnly && *Turns >= 2 && Shots == 0 && FMath::Abs(Fell) < 60.0;
				Check(TEXT("Drills.Bots.Orders (StrafeOnly)"), DrillOrderChecks.bStrafe,
					FString::Printf(TEXT("turned %d times, fired %d rounds in 5 s, dropped %.0f"), *Turns, Shots, Fell));
				FDrillOrderParams Params;
				Params.bFire = true;
				Bot->SetDrillOrder(EDrillBotOrder::StrafeOnly, Params);
				Value1 = static_cast<float>(Rounds);
				Mark = Elapsed;
				Phase = 2;
				return false;
			}
			if (Rounds >= FMath::RoundToInt(Value1) && Elapsed < 10.f) { return false; }
			DrillOrderChecks.bStrafeFire = Rounds < FMath::RoundToInt(Value1);
			Check(TEXT("Drills.Bots.Orders (StrafeOnly with bFire shoots)"), DrillOrderChecks.bStrafeFire,
				FString::Printf(TEXT("%d rounds after %.1f s"), FMath::RoundToInt(Value1) - Rounds, Elapsed - Mark));
			ClearDummies();
			return true;
		}, 12.f });
}

void AShieldbreakSelfTest::BuildMovementDrillSteps()
{
	using namespace ShieldbreakDrillMovementTestsPrivate;

	// ---- D03: crouch too slowly twice, then one slide through all three gates and the finish ----
	const TSharedRef<FMoveRun> SlideRun = MakeShared<FMoveRun>();
	Steps.Add({ TEXT("Drill D03 Slide"),
		[this, SlideRun]() { ClearDummies(); SlideRun->Start(GetWorld(), TEXT("D03")); },
		[this, SlideRun](float Elapsed)
		{
			FMoveRun& Run = *SlideRun;
			const float Time = Now();
			FDrillAnchorSet First;
			FDrillAnchorSet Last;
			FDrillAnchorSet End;
			AShieldbreakCharacter* const Trainee = Run.Tick(Time);
			if (Trainee && Run.Director->ResolveAnchor(TEXT("D03.Gate1"), First) && Run.Director->ResolveAnchor(TEXT("D03.Gate3"), Last)
				&& Run.Director->ResolveAnchor(TEXT("D03.Finish"), End))
			{
				const FVector Here = Trainee->GetActorLocation();
				const float InPhase = Time - Run.PhaseSince;
				const FDrillHudState& Hud = Run.Director->GetHudState();
				const float Speed = static_cast<float>(Trainee->GetVelocity().Size2D());
				// A line through all three gates, a little inside the last one.
				const FVector Aim = Last.Location - FVector(0.0, 30.0, 0.0) - Here;
				switch (Run.Phase)
				{
				case 0: // sprint until the drill has seen it
					Push(*Trainee, AheadOf(First.Yaw), true);
					if (Hud.StepIndex >= 1) { Trainee->SetSprinting(false); Run.Go(1, Time); }
					break;
				case 1: // standing still: a crouch from here is not a slide
				case 3:
					if (Speed < 50.f && InPhase > 0.3f) { Trainee->StartCrouchOrSlide(); Run.Go(Run.Phase + 1, Time); }
					break;
				case 2:
				case 4:
					Run.bSawHint |= !Hud.HintLine.IsEmpty();
					if (InPhase > 0.3f) { Trainee->StopCrouchOrSlide(); Run.Go(Run.Phase + 1, Time); }
					break;
				case 5: // the real one, begun a little before the first gate
					if (InPhase < 0.3f) { break; }
					if (DistancePast(First.Location, First.Yaw, Here) < -250.0) { Push(*Trainee, First.Location - Here, true); break; }
					Push(*Trainee, Aim, true);
					Trainee->StartCrouchOrSlide();
					Run.Go(6, Time);
					break;
				case 6:
					Push(*Trainee, DistancePast(Last.Location, Last.Yaw, Here) < 0.0 ? Aim : AheadOf(End.Yaw), true);
					if (InPhase > 0.3f && !IsSliding(*Trainee)) { Trainee->StopCrouchOrSlide(); Run.Go(7, Time); }
					break;
				default:
					Push(*Trainee, End.Location - Here, false);
					break;
				}
			}
			if (!Run.IsOver(Elapsed, 35.f)) { return false; }
			Check(TEXT("Drills.Flow.D03"), Run.HasPassed() && Run.GetRow(TEXT("Gate1")) == TEXT("+100") && Run.GetRow(TEXT("Gate2")) == TEXT("+100")
				&& Run.GetRow(TEXT("Gate3")) == TEXT("+100") && Run.GetRow(TEXT("PeakSpeed")) == TEXT("+100"), Run.Describe());
			Check(TEXT("Drills.Reasons.SlideSlow"), Run.bSawHint && Run.GetRow(TEXT("SlideSlow")) == TEXT("-20"),
				FString::Printf(TEXT("hint after the second %d, penalty %s"), Run.bSawHint ? 1 : 0, *Run.GetRow(TEXT("SlideSlow"))));
			Run.CleanUp();
			return true;
		}, 40.f });

	// ---- D04: a plain jump, then slide, carry through both rings, land, slide, carry to the finish ----
	const TSharedRef<FMoveRun> CarryRun = MakeShared<FMoveRun>();
	Steps.Add({ TEXT("Drill D04 Momentum Carry"),
		[this, CarryRun]() { ClearDummies(); CarryRun->Start(GetWorld(), TEXT("D04")); },
		[this, CarryRun](float Elapsed)
		{
			FMoveRun& Run = *CarryRun;
			const float Time = Now();
			FDrillAnchorSet Start;
			FDrillAnchorSet Foot;
			FDrillAnchorSet End;
			AShieldbreakCharacter* const Trainee = Run.Tick(Time);
			if (Trainee && Run.Director->ResolveAnchor(TEXT("D04.Start"), Start) && Run.Director->ResolveAnchor(TEXT("D04.RampFoot"), Foot)
				&& Run.Director->ResolveAnchor(TEXT("D04.Finish"), End))
			{
				const FVector Here = Trainee->GetActorLocation();
				const FVector Lane = (Foot.Location - Start.Location).GetSafeNormal2D();
				const double PastFoot = FVector::DotProduct(Here - Foot.Location, Lane);
				const float InPhase = Time - Run.PhaseSince;
				switch (Run.Phase)
				{
				case 0: // no slide: must cost points and nothing more
					Push(*Trainee, Lane, false);
					if (Trainee->GetVelocity().Size2D() > 500.0 && InPhase > 0.2f) { Trainee->PressJump(); Run.Go(1, Time); }
					break;
				case 1:
					if (InPhase > 0.1f) { Trainee->ReleaseJump(); }
					if (InPhase > 0.4f && IsOnGround(*Trainee)) { PutOn(*Trainee, Start.Location); Run.Go(2, Time); }
					break;
				case 2:
					if (InPhase < 0.4f) { break; }
					Push(*Trainee, Lane, true);
					if (PastFoot > -850.0) { Trainee->StartCrouchOrSlide(); Run.Go(3, Time); }
					break;
				case 3:
					Push(*Trainee, Lane, true);
					if (IsSliding(*Trainee) && PastFoot > -400.0) { Trainee->PressJump(); Run.Go(4, Time); }
					break;
				case 4: // crouch stays held, so the landing goes straight into the next slide
					Push(*Trainee, Lane, true);
					if (InPhase > 0.1f) { Trainee->ReleaseJump(); }
					if (InPhase > 0.3f && IsSliding(*Trainee)) { Run.Go(5, Time); }
					break;
				case 5:
					Push(*Trainee, Lane, true);
					if (InPhase > 0.08f) { Trainee->PressJump(); Run.Go(6, Time); }
					break;
				default:
					Push(*Trainee, End.Location - Here, true);
					if (InPhase > 0.1f) { Trainee->ReleaseJump(); Trainee->StopCrouchOrSlide(); }
					break;
				}
			}
			if (!Run.IsOver(Elapsed, 35.f)) { return false; }
			Check(TEXT("Drills.Flow.D04"), Run.HasPassed() && Run.GetRow(TEXT("Ring1")) == TEXT("+100") && Run.GetRow(TEXT("Ring2")) == TEXT("+100")
				&& Run.GetRow(TEXT("Chain")) == TEXT("+150"), Run.Describe());
			Check(TEXT("Drills.Reasons.NoSlideBeforeJump"), Run.GetRow(TEXT("CarryLanded")) == TEXT("-10"),
				FString::Printf(TEXT("one plain jump cost %s"), *Run.GetRow(TEXT("CarryLanded"))));
			Run.CleanUp();
			return true;
		}, 40.f });

	// ---- D05: three plain jumps at A, a crouch-jump, a plain jump at B, a full Power Jump ----
	const TSharedRef<FMoveRun> LedgeRun = MakeShared<FMoveRun>();
	Steps.Add({ TEXT("Drill D05 High Ledges"),
		[this, LedgeRun]() { ClearDummies(); LedgeRun->Start(GetWorld(), TEXT("D05")); },
		[this, LedgeRun](float Elapsed)
		{
			FMoveRun& Run = *LedgeRun;
			const float Time = Now();
			FDrillAnchorSet StartA;
			FDrillAnchorSet LedgeA;
			FDrillAnchorSet StartB;
			FDrillAnchorSet LedgeB;
			AShieldbreakCharacter* const Trainee = Run.Tick(Time);
			if (Trainee && Run.Director->ResolveAnchor(TEXT("D05.Start"), StartA) && Run.Director->ResolveAnchor(TEXT("D05.LedgeA"), LedgeA)
				&& Run.Director->ResolveAnchor(TEXT("D05.StartB"), StartB) && Run.Director->ResolveAnchor(TEXT("D05.LedgeB"), LedgeB))
			{
				const FDrillHudState& Hud = Run.Director->GetHudState();
				const float InPhase = Time - Run.PhaseSince;
				const double ToEdge = -DistancePast(LedgeA.Location, LedgeA.Yaw, Trainee->GetActorLocation()) - 90.0;
				constexpr int32 PlainJumps = 3;
				switch (Run.Phase)
				{
				case 0:
					PutOn(*Trainee, StartA.Location);
					Run.Go(1, Time);
					break;
				case 1:
					if (InPhase < 0.4f) { break; }
					Push(*Trainee, AheadOf(LedgeA.Yaw), false);
					if (ToEdge <= JumpFrom) { Trainee->PressJump(); Run.Go(2, Time); }
					break;
				case 2:
					Push(*Trainee, AheadOf(LedgeA.Yaw), false);
					if (InPhase > 0.1f) { Trainee->ReleaseJump(); }
					if (InPhase > 0.3f && Run.Count >= PlainJumps) { Trainee->StartCrouchOrSlide(); }
					if (InPhase > 0.5f && IsOnGround(*Trainee)) { ++Run.Count; Run.Go(3, Time); }
					break;
				case 3: // the director looks ten times a second
					Run.bSawHint |= Hud.StepIndex == 1 && !Hud.HintLine.IsEmpty();
					if (InPhase > 0.3f)
					{
						if (Hud.StepIndex >= 2) { PutOn(*Trainee, StartB.Location); }
						Run.Go(Hud.StepIndex >= 2 ? 4 : 0, Time);
					}
					break;
				case 4:
					if (InPhase > 0.4f) { Trainee->PressJump(); Run.Go(5, Time); }
					break;
				case 5:
					if (InPhase > 0.1f) { Trainee->ReleaseJump(); }
					if (InPhase > 0.4f && IsOnGround(*Trainee)) { PutOn(*Trainee, StartB.Location); Run.Go(6, Time); }
					break;
				case 6:
					if (InPhase > 0.4f) { Trainee->StartCrouchOrSlide(); Run.Go(7, Time); }
					break;
				case 7:
					if (InPhase > 0.3f) { Trainee->PressJump(); Run.Go(8, Time); }
					break;
				case 8:
					if (InPhase > 0.8f) { Trainee->ReleaseJump(); Run.Go(9, Time); }
					break;
				default:
					Push(*Trainee, AheadOf(LedgeB.Yaw), false);
					break;
				}
			}
			if (!Run.IsOver(Elapsed, 45.f)) { return false; }
			// The first plain jump is free, so: three tries at A and two at B, one short of worth nothing.
			Check(TEXT("Drills.Flow.D05"), Run.HasPassed() && Run.Count == 4 && Run.GetRow(TEXT("PartA")) == TEXT("+0")
				&& Run.GetRow(TEXT("Charge")) == TEXT("+150") && Run.GetRow(TEXT("Attempts")) == TEXT("+25"), Run.Describe());
			Check(TEXT("Drills.Reasons.JumpedFlat"), Run.bSawHint, TEXT("hint after two plain jumps that count"));
			Run.CleanUp();
			return true;
		}, 50.f });
}
