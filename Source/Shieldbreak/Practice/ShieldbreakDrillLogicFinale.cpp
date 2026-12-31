#include "Practice/ShieldbreakDrillLogicFinale.h"

#include "AI/ShieldbreakBotController.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/ShieldbreakObjectives.h"
#include "Game/ShieldbreakTeams.h"
#include "Player/ShieldbreakCharacter.h"
#include "Player/ShieldbreakMovementComponent.h"
#include "Player/ShieldbreakPlayerController.h"
#include "Player/ShieldbreakPlayerState.h"
#include "Player/ShieldbreakSettings.h"
#include "Practice/ShieldbreakDrillDirector.h"
#include "Practice/ShieldbreakDrillLogicCombat.h"
#include "Practice/ShieldbreakDrillTarget.h"
#include "Shield/ShieldHealthComponent.h"
#include "UI/ShieldbreakHUD.h"
#include "Weapons/ShieldbreakGrenade.h"
#include "Weapons/ShieldbreakRocket.h"
#include "Weapons/ShieldbreakWeaponClasses.h"

#define LOCTEXT_NAMESPACE "ShieldbreakDrills"

namespace ShieldbreakFinalePrivate
{
	FVector Above(const FDrillAnchorSet& Spot, double Height)
	{
		return Spot.Location + FVector(0, 0, Height);
	}

	bool Inside(const AShieldbreakCharacter* Player, const FDrillAnchorSet& Spot, double Radius)
	{
		const FVector Delta = Player->GetActorLocation() - Spot.Location;
		return Delta.Size2D() <= Radius && FMath::Abs(Delta.Z - Player->GetSimpleCollisionHalfHeight()) < 65.0;
	}

	void WalkLeg(FShieldbreakDrillOpponent& Slot, const FVector& Goal)
	{
		FDrillOrderParams Leg;
		Leg.Target = Goal;
		Leg.bWalkToTarget = true;
		Slot.Order(EDrillBotOrder::StrafeOnly, Leg);
	}

	class FTracker final : public FShieldbreakDrillLogic
	{
		FDrillAnchorSet Start, End, Sentry, From, To;
		FShieldbreakDrillOpponent Bot;
		TWeakObjectPtr<AShieldbreakDrillGate> Pad;
		bool bFailed = false, bCrossing = false, bSprint = false, bReturning = false;
		int32 Spotted = 0, Crossings = 0, Unseen = 0, Called = 0;
		float LastSample = 0.f, LoudTime = 0.f, LastContact = -1.f, ShowAt = 0.f, VisibleFor = 0.f;

		virtual bool Build(AShieldbreakDrillDirector& Director) override
		{
			Start = Director.GetCheckpoint();
			if (!Director.ResolveAnchor(TEXT("D18.End"), End) || !Director.ResolveAnchor(TEXT("D18.Sentry"), Sentry)
				|| !Director.ResolveAnchor(TEXT("D18.From"), From) || !Director.ResolveAnchor(TEXT("D18.To"), To)) { return false; }
			Pad = Director.PlaceGate(End);
			return Pad.IsValid();
		}

		void Mark(const FDrillContext& C, const FDrillAnchorSet& Spot)
		{
			Pad->PlacePad(Spot.Location, FRotator(0, Spot.Yaw, 0), 360.f, 360.f);
			Pad->SetGateState(EDrillGateState::Active);
			C.Director.SetMarker(Pad->GetMarkerLocation());
		}

		void Guard(const FDrillContext& C)
		{
			if (!Bot.Place(C.Director, Sentry, 2)) { bFailed = true; return; }
			if (!Cast<AWeapon_Sidearm>(Bot.Body->GetCurrentWeapon())) { Bot.Body->SwapWeapon(); }
			FDrillOrderParams Look;
			Look.bFire = true;
			Look.FacingYaw = Sentry.Yaw;
			Bot.Order(EDrillBotOrder::Sentry, Look);
		}

		virtual void BeginStep(const FDrillContext& C) override
		{
			LastSample = C.RunElapsed;
			if (C.StepIndex == 0)
			{
				C.Director.ResetDrillPlayer();
				Guard(C);
				Mark(C, End);
			}
			else if (C.StepIndex == 1)
			{
				C.Director.SetCheckpoint(End);
				Mark(C, Start);
				LastContact = Bot.Brain->GetDrillContactTime();
			}
			else
			{
				C.Director.SetCheckpoint(Start);
				C.Director.ReissueDrillLoadout();
				Bot.Retire();
				ShowAt = C.RunElapsed + 1.5f;
			}
		}

		bool Watch(const FDrillContext& C, float Delta)
		{
			if (C.RunElapsed < ShowAt) { return false; }
			if (ShowAt >= 0.f)
			{
				if (!Inside(C.Trainee, Start, 200.0)) { return false; }
				if (!Bot.Place(C.Director, From)) { bFailed = true; return false; }
				Bot.Events->bCheckZone = true;
				Bot.Events->Zone = Start.Location;
				WalkLeg(Bot, To.Location);
				ShowAt = -1.f;
				VisibleFor = 0.f;
			}
			if (Bot.Events.IsValid() && Bot.Events->bInZoneHit)
			{
				Called = Crossings == 0 ? 200 : 100;
				return true;
			}
			if (Bot.Alive() && !Inside(Bot.Body.Get(), To, 100.0))
			{
				const AShieldbreakHUD* Tracker = GetDefault<AShieldbreakHUD>();
				if ((Bot.Body->GetActorLocation() - C.Trainee->GetActorLocation()).Size2D() <= Tracker->MotionTrackerRange
					&& Tracker->ShowsTrackerMotion(Bot.Body->GetVelocity())) { VisibleFor += Delta; }
				return false;
			}
			Bot.Retire();
			C.Director.ReportMiss(EDrillReason::DidntWatchTracker, FText::FromString(FString::Printf(TEXT("%.1f"), VisibleFor)));
			bFailed = ++Crossings >= 2;
			if (!bFailed)
			{
				C.Director.SetStepMessage(LOCTEXT("D18Again", "One crossing left. Stay on the pad and shoot the moving bot."));
				C.Director.ReissueDrillLoadout();
				ShowAt = C.RunElapsed + 2.f;
			}
			return false;
		}

		virtual bool CheckStep(const FDrillContext& C) override
		{
			const float Delta = C.RunElapsed - LastSample;
			LastSample = C.RunElapsed;
			if (C.StepIndex == 2) { return Watch(C, Delta); }
			if (!Bot.Alive()) { Guard(C); return false; }
			const FVector Lane = End.Location - Start.Location;
			const FVector Offset = C.Trainee->GetActorLocation() - Start.Location;
			const double Along = FVector::DotProduct(Offset, Lane.GetSafeNormal2D());
			const bool bLane = Along > 185.0 && Along < Lane.Size2D() - 185.0;
			const bool bContact = Bot.Brain->GetDrillContactTime() > LastContact;
			LastContact = Bot.Brain->GetDrillContactTime();
			if (C.StepIndex == 0)
			{
				bSprint |= bLane && bContact && C.Trainee->GetShieldbreakMovement()->IsSprinting();
				if (bSprint && Inside(C.Trainee, End, 180.0)) { return true; }
				return false;
			}

			if (bLane && C.Trainee->GetVelocity().Size2D() > 300.0 && LoudTime < 4.f)
			{
				const int32 Before = FMath::CeilToInt(LoudTime);
				LoudTime += Delta;
				if (FMath::CeilToInt(LoudTime) > Before) { C.Director.AddPenalty(TEXT("Loud")); }
			}
			if (bReturning)
			{
				bCrossing = false;
				if (Inside(C.Trainee, End, 180.0))
				{
					bReturning = false;
					Mark(C, Start);
					C.Director.SetStepMessage(FText::GetEmpty());
				}
				return false;
			}
			if (bLane && bContact)
			{
				C.Director.ReportMiss(EDrillReason::TrackerBlip, FText::FromString(FString::Printf(TEXT("%.0f"), Bot.Brain->GetDrillContactSpeed())));
				bFailed = ++Spotted >= 3;
				bReturning = true;
				Mark(C, End);
				C.Director.SetStepMessage(LOCTEXT("D18Return", "Spotted. Return to the lit pad and crouch before crossing."));
				return false;
			}
			// Leaving the guarded strip cannot count as a silent crossing.
			if (bLane && (FMath::Abs(Offset.X) > 275.0 || !C.Trainee->bIsCrouched))
			{
				bReturning = true;
				Mark(C, End);
				C.Director.SetStepMessage(LOCTEXT("D18Stay", "Return to the lit pad. Stay crouched all the way across the lane."));
				return false;
			}
			if (!bLane && Inside(C.Trainee, Start, 180.0) && bCrossing)
			{
				Unseen = Spotted == 0 ? 200 : Spotted == 1 ? 100 : 0;
				return true;
			}
			if (bLane) { bCrossing = true; }
			return false;
		}

		virtual bool OnTraineeDied(AShieldbreakDrillDirector& Director) override
		{
			Director.AddPenalty(TEXT("Death"));
			bCrossing = bSprint = false;
			return false;
		}
		virtual bool HasFailed(const FDrillContext& C) override { return bFailed; }
		virtual void Score(FDrillScoreSheet& Sheet) override
		{
			Sheet.Award(TEXT("Unseen"), Unseen);
			Sheet.Award(TEXT("Called"), Called);
			Bot.Retire();
		}
	};

	class FObjectives final : public FShieldbreakDrillLogic
	{
		FDrillAnchorSet Home, Enemy, HillSpot, BallSpot, HillStart, HillBot, BallStart, BallBot;
		TWeakObjectPtr<AShieldbreakCarriable> Item;
		TWeakObjectPtr<AShieldbreakHill> Hill;
		FShieldbreakDrillOpponent Bot;
		uint8 Team = ShieldbreakTeams::NoTeam;
		float LastSample = 0.f, HillSeconds = 0.f, BallSeconds = 0.f, HeldSince = 0.f;
		int32 FlagPoints = 0, HillPoints = 0, BallPoints = 0;
		bool bFailed = false, bFlagDrop = false, bBallDrop = false, bLongRoute = false;
		bool bEntering = false, bEntered = false, bContested = false, bExclusive = false, bHeld = false;
		bool bStaged = false;
		int32 Displayed = -1;

	public:
		virtual ~FObjectives() override { ClearPart(); }

	private:
		virtual bool Build(AShieldbreakDrillDirector& Director) override
		{
			return Director.ResolveAnchor(TEXT("D19.HomeFlag"), Home) && Director.ResolveAnchor(TEXT("D19.EnemyFlag"), Enemy)
				&& Director.ResolveAnchor(TEXT("D19.Hill"), HillSpot) && Director.ResolveAnchor(TEXT("D19.Ball"), BallSpot)
				&& Director.ResolveAnchor(TEXT("D19.HillStart"), HillStart) && Director.ResolveAnchor(TEXT("D19.HillBot"), HillBot)
				&& Director.ResolveAnchor(TEXT("D19.BallStart"), BallStart) && Director.ResolveAnchor(TEXT("D19.BallBot"), BallBot);
		}

		void ClearPart()
		{
			if (Item.IsValid()) { Item->ReturnHome(); Item->Destroy(); }
			if (Hill.IsValid()) { Hill->Destroy(); }
			Item.Reset();
			Hill.Reset();
			Bot.Retire();
		}

		template<typename T>
		T* Spawn(const FDrillContext& C, const FVector& Where)
		{
			FActorSpawnParameters Params;
			Params.Owner = &C.Director;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			T* Object = C.Director.GetWorld()->SpawnActor<T>(T::StaticClass(), Where, FRotator::ZeroRotator, Params);
			if (!Object) { bFailed = true; return nullptr; }
			C.Director.OwnActor(Object);
			return Object;
		}

		void PlaceItem(const FDrillContext& C, bool bBall)
		{
			const FDrillAnchorSet& Spot = bBall ? BallSpot : Enemy;
			const FVector Center = Above(Spot, 90.0);
			Item = Spawn<AShieldbreakCarriable>(C, Center);
			if (!Item.IsValid()) { return; }
			Item->Setup(bBall ? EShieldbreakCarriableKind::Ball : EShieldbreakCarriableKind::Flag,
				bBall ? ShieldbreakTeams::NoTeam : (Team == 0 ? 1 : 0), Center);
			C.Director.SetMarker(Above(Spot, 200.0));
		}

		virtual void BeginStep(const FDrillContext& C) override
		{
			LastSample = C.RunElapsed;
			Displayed = -1;
			if (C.StepIndex == 0)
			{
				C.Director.ResetDrillPlayer();
				Team = ShieldbreakTeams::GetTeam(C.Director.GetTraineeController());
				PlaceItem(C, false);
			}
			else if (C.StepIndex == 1)
			{
				HeldSince = C.RunElapsed;
				bHeld = true;
				C.Director.SetMarker(Above(Home, 160.0));
			}
			else if (C.StepIndex == 4)
			{
				bHeld = true;
				C.Director.ClearMarker();
			}
			else
			{
				ClearPart();
				bStaged = false;
				C.Director.ClearMarker();
				C.Director.SetCheckpoint(C.StepIndex == 2 ? HillStart : BallStart);
				C.Director.SetStepMessage(C.StepIndex == 2 ? LOCTEXT("D19HillNext", "Flag delivered. Next up, King of the Hill.")
					: LOCTEXT("D19BallNext", "Hill secured. Next up, Oddball."));
			}
		}

		void StagePart(const FDrillContext& C)
		{
			bStaged = true;
			C.Director.ResetDrillPlayer();
			C.Director.SetStepMessage(FText::GetEmpty());
			if (C.StepIndex == 2)
			{
				Hill = Spawn<AShieldbreakHill>(C, Above(HillSpot, 220.0));
				C.Director.SetMarker(Above(HillSpot, 120.0));
			}
			else
			{
				PlaceItem(C, true);
				if (!Bot.Place(C.Director, BallBot)) { bFailed = true; return; }
				Bot.Order(EDrillBotOrder::Duel);
			}
		}

		bool HoldHill(const FDrillContext& C, float Delta)
		{
			if (!Hill.IsValid()) { bFailed = true; return false; }
			if (!bEntering && C.StepElapsed >= 12.f) // two-second reset, then ten seconds
			{
				bEntering = true;
				if (!Bot.Place(C.Director, HillBot)) { bFailed = true; return false; }
				WalkLeg(Bot, HillSpot.Location);
			}
			const uint8 Control = Hill->EvaluateControl();
			const bool bNowContested = Control == AShieldbreakHill::ContestedTeam;
			if (bEntering && !bEntered && Bot.Alive() && (bNowContested || Control == (Team == 0 ? 1 : 0)))
			{
				bEntered = true;
				Bot.Order(EDrillBotOrder::Hold);
				Bot.Body->SwapWeapon();
			}
			if (bNowContested && !bContested)
			{
				C.Director.ReportMiss(EDrillReason::HillContested);
				C.Director.SetStepMessage(LOCTEXT("D19Clear", "Contested. Knock the bot out or kill it to resume scoring."));
			}
			if (bEntered && Bot.Alive() && bNowContested)
			{
				FDrillOrderParams Fire;
				Fire.bFire = true;
				Fire.FireIntervalScale = 3.f;
				Fire.StrafeScale = 0.f;
				Bot.Order(EDrillBotOrder::StrafeOnly, Fire);
			}
			else if (bEntered && Bot.Alive() && bContested) { Bot.Order(EDrillBotOrder::Hold); }
			bContested = bNowContested;
			if (bExclusive && Control == Team) { HillSeconds += Delta; }
			bExclusive = Control == Team;
			const int32 Seconds = FMath::Max(0, FMath::CeilToInt(10.f - HillSeconds));
			if (!bContested && Displayed != Seconds)
			{
				Displayed = Seconds;
				C.Director.SetStepMessage(Seconds == 0 ? LOCTEXT("D19Defend", "Defend the hill. The bot is coming in.")
					: FText::Format(LOCTEXT("D19HillTime", "Hold the hill alone for {0} more seconds. A match hill moves every 60 seconds."), FText::AsNumber(Seconds)));
			}
			if (bContested) { Displayed = -1; }
			if (HillSeconds < 10.f || !bExclusive || !bEntering || (!bEntered && Bot.Alive())) { return false; }
			HillPoints = Bot.Alive() ? 150 : 100;
			return true;
		}

		virtual bool CheckStep(const FDrillContext& C) override
		{
			const float Delta = C.RunElapsed - LastSample;
			LastSample = C.RunElapsed;
			if (bFailed) { return false; }
			if ((C.StepIndex == 2 || C.StepIndex == 3) && !bStaged)
			{
				if (C.StepElapsed >= 2.f) { StagePart(C); }
				return false;
			}
			if (C.StepIndex == 2) { return HoldHill(C, Delta); }
			if (!Item.IsValid()) { bFailed = true; return false; }
			const bool bCarrying = Item->GetCarrier() == C.Trainee;
			if (!bCarrying)
			{
				if (C.StepIndex == 1)
				{
					if (!bFlagDrop || bHeld)
					{
						C.Director.SetStepMessage(LOCTEXT("D19FlagRecover", "Recover the flag. A defender can return it, or it resets in 15 seconds."));
					}
					bHeld = false;
					bFlagDrop = true;
					const FVector Where = Item->GetActorLocation() + FVector(0, 0, 125);
					if (FVector::Dist(Where, C.Director.GetHudState().MarkerLocation) > 35.0) { C.Director.SetMarker(Where); }
				}
				else
				{
					if (C.StepIndex == 4)
					{
						if (bHeld) { C.Director.SetStepMessage(LOCTEXT("D19Recover", "Recover the ball. A dropped ball returns after 30 seconds.")); }
						bBallDrop = true;
						bHeld = false;
					}
					const FVector Where = Item->GetActorLocation() + FVector(0, 0, 125);
					if (!C.Director.GetHudState().bShowMarker || FVector::Dist(Where, C.Director.GetHudState().MarkerLocation) > 70.0)
					{
						C.Director.SetMarker(Where);
					}
				}
				return false;
			}
			if (C.StepIndex == 0 || C.StepIndex == 3) { return true; }
			if (C.StepIndex == 1)
			{
				if (!bHeld)
				{
					bHeld = true;
					C.Director.SetMarker(Above(Home, 160.0));
					C.Director.SetStepMessage(FText::GetEmpty());
				}
				if (!bLongRoute && C.RunElapsed - HeldSince > 45.f)
				{
					bLongRoute = true;
					C.Director.ReportMiss(EDrillReason::FlagRoute);
				}
				if (!Inside(C.Trainee, Home, 130.0)) { return false; }
				FlagPoints = bFlagDrop ? 75 : 150;
				return true;
			}
			if (bHeld) { BallSeconds += Delta; }
			else { C.Director.ClearMarker(); Displayed = -1; }
			bHeld = true;
			const int32 Seconds = FMath::CeilToInt(15.f - BallSeconds);
			if (Displayed != Seconds && C.StepElapsed >= 2.f)
			{
				Displayed = Seconds;
				C.Director.SetStepMessage(FText::Format(LOCTEXT("D19HoldTime", "Hold the ball for {0} more seconds. Run or melee. Everyone sees your marker."),
					FText::AsNumber(FMath::Max(0, Seconds))));
			}
			if (BallSeconds < 15.f) { return false; }
			BallPoints = bBallDrop ? 0 : 100;
			return true;
		}

		virtual bool OnTraineeDied(AShieldbreakDrillDirector& Director) override
		{
			Director.AddPenalty(TEXT("Death"));
			bExclusive = false;
			if (Director.GetHudState().StepIndex == 1) { bFlagDrop = true; }
			if (Director.GetHudState().StepIndex == 4)
			{
				bBallDrop = true;
				bHeld = false;
				Director.SetStepMessage(LOCTEXT("D19Recover", "Recover the ball. A dropped ball returns after 30 seconds."));
			}
			return false;
		}
		virtual bool HasFailed(const FDrillContext& C) override { return bFailed; }
		virtual void Score(FDrillScoreSheet& Sheet) override
		{
			ClearPart();
			Sheet.Award(TEXT("Flag"), FlagPoints);
			Sheet.Award(TEXT("Hill"), HillPoints);
			Sheet.Award(TEXT("Ball"), BallPoints);
		}
	};

	const TCHAR* Blow(EDrillHit Hit)
	{
		switch (Hit)
		{
		case EDrillHit::Rifle: return TEXT("Battle Rifle");
		case EDrillHit::Sidearm: return TEXT("Sidearm");
		case EDrillHit::Sniper: return TEXT("Sniper");
		case EDrillHit::Rail: return TEXT("Rail Lance");
		case EDrillHit::Rocket: return TEXT("Rocket");
		case EDrillHit::Frag: return TEXT("Grenade");
		case EDrillHit::Melee: return TEXT("Melee");
		case EDrillHit::Assassination: return TEXT("Assassination");
		default: return TEXT("Other");
		}
	}

	class FLadder final : public FShieldbreakDrillLogic
	{
		FDrillAnchorSet Spawn;
		FShieldbreakDrillOpponent Rival;
		TWeakObjectPtr<UShieldbreakDrillCombatEvents> Player;
		TArray<FDrillResultLine> Results;
		FText Tip;
		float Began = 0.f, Vitals = 0.f;
		int32 Wins = 0;
		bool bWon[3] = {};
		bool bUsedMap = false, bFighting = false, bLost = false, bFailed = false;

	public:
		virtual ~FLadder() override { Stop(); }

	private:
		virtual bool Build(AShieldbreakDrillDirector& Director) override
		{
			return Director.ResolveAnchor(TEXT("D20.Bot"), Spawn);
		}

		void Stop()
		{
			// A pending projectile from either side must not win the next duel.
			const AShieldbreakCharacter* Human = Player.IsValid() ? Player->Watched.Get() : nullptr;
			const AShieldbreakCharacter* Opponent = Rival.Body.Get();
			UWorld* World = Human ? Human->GetWorld() : Opponent ? Opponent->GetWorld() : nullptr;
			if (World)
			{
				for (TActorIterator<AShieldbreakRocket> It(World); It; ++It)
				{
					if (It->GetInstigator() && (It->GetInstigator() == Human || It->GetInstigator() == Opponent)) { It->Destroy(); }
				}
				for (TActorIterator<AShieldbreakGrenade> It(World); It; ++It)
				{
					if (It->GetInstigator() && (It->GetInstigator() == Human || It->GetInstigator() == Opponent)) { It->Destroy(); }
				}
			}
			if (Player.IsValid()) { Player->Detach(); }
			Player.Reset();
			Rival.Retire();
			bFighting = false;
		}

		void Fight(const FDrillContext& C)
		{
			C.Director.ResetDrillPlayer();
			if (!Rival.Place(C.Director, Spawn, C.StepIndex)) { bFailed = true; return; }
			Player = UShieldbreakDrillCombatEvents::Watch(*C.Trainee, C.Director);
			Rival.Order(EDrillBotOrder::Duel);
			Began = C.Director.GetWorld()->GetTimeSeconds();
			bFighting = true;
			C.Director.SetDuelInProgress(true);
		}

		virtual void BeginStep(const FDrillContext& C) override
		{
			if (C.StepIndex == 0) { return; }
			const FText Next = C.StepIndex == 1 ? LOCTEXT("D20NextNormal", "Next up, Normal.") : LOCTEXT("D20NextHeroic", "Next up, Heroic.");
			C.Director.SetStepMessage(ShieldbreakSettings::GetShowTips() ? FText::Format(LOCTEXT("D20NextTip", "{0} {1}"), Next, Tip) : Next);
		}

		void Record(AShieldbreakDrillDirector& Director, bool bVictory)
		{
			const int32 Index = Director.GetHudState().StepIndex;
			const UShieldbreakDrillCombatEvents* Victim = bVictory ? Rival.Events.Get() : Player.Get();
			const EDrillHit Hit = Victim ? Victim->Last : EDrillHit::Other;
			const float Duration = Director.GetWorld()->GetTimeSeconds() - Began;
			Results.Add(FDrillResultLine(FString::Printf(TEXT("%s  %s"), Index == 0 ? TEXT("Easy") : Index == 1 ? TEXT("Normal") : TEXT("Heroic"),
				bVictory ? TEXT("WON") : TEXT("LOST")), FString::Printf(TEXT("%.1f s   %s"), Duration, Blow(Hit))));
			if (bVictory)
			{
				++Wins;
				bWon[Index] = true;
				if (Victim) { Vitals += Victim->VitalsAtKill; }
				bUsedMap |= Victim && Victim->bPlayerKill && (Victim->bOvershieldKill || Hit == EDrillHit::Rail || Hit == EDrillHit::Rocket);
			}
			EDrillReason Reason = EDrillReason::None;
			if (Player.IsValid())
			{
				const int32 Stationary = Player->StationaryHits;
				const int32 Reload = Player->ReloadHits;
				const int32 Recharge = Player->RechargeHits;
				if (Recharge > 0 && Recharge >= FMath::Max(Stationary, Reload)) { Reason = EDrillReason::DiedRecharging; }
				else if (Reload > 0 && Reload >= Stationary) { Reason = EDrillReason::ReloadedMidFight; }
				else if (Stationary > 0) { Reason = EDrillReason::StoodStill; }
			}
			if (const FText* Feedback = Director.GetDrill()->FindFeedback(Reason))
			{
				Tip = *Feedback;
				Director.NoteReason(Reason);
			}
			else
			{
				Tip = bVictory ? LOCTEXT("D20Pressure", "Keep moving and contest the power weapons.")
					: LOCTEXT("D20Cover", "Break sight when your shield pops. Let it come back before you push.");
			}
			Stop();
			Director.SetDuelInProgress(false);
		}

		virtual bool OnTraineeDied(AShieldbreakDrillDirector& Director) override
		{
			if (bFighting)
			{
				Record(Director, false);
				bLost = true;
			}
			return false; // the respawn finishes this round, never restart the ladder here
		}

		virtual bool CheckStep(const FDrillContext& C) override
		{
			if (bLost) { bLost = false; }
			else if (!bFighting)
			{
				if (C.StepElapsed >= (C.StepIndex == 0 ? 1.f : 3.f)) { Fight(C); }
				return false;
			}
			else if (Rival.Alive()) { return false; }
			else { Record(C.Director, true); }
			bFailed = C.StepIndex == 2 && Wins < 2;
			return !bFailed;
		}

		virtual bool HasFailed(const FDrillContext& C) override { return bFailed; }
		virtual bool MeetsThreeStarRule() const override { return Wins == 3; }
		virtual void Score(FDrillScoreSheet& Sheet) override
		{
			Sheet.Award(TEXT("WinEasy"), bWon[0] ? 40 : 0);
			Sheet.Award(TEXT("WinNormal"), bWon[1] ? 60 : 0);
			Sheet.Award(TEXT("WinHeroic"), bWon[2] ? 100 : 0);
			Sheet.Award(TEXT("Vitals"), FMath::RoundToInt(100.f * Vitals / 3.f));
			Sheet.Award(TEXT("UsedMap"), bUsedMap ? 100 : 0);
			Sheet.Notes.Append(Results);
		}
	};
}

TUniquePtr<FShieldbreakDrillLogic> MakeShieldbreakFinaleDrillLogic(FName DrillId)
{
	using namespace ShieldbreakFinalePrivate;
	if (DrillId == TEXT("D18")) { return MakeUnique<FTracker>(); }
	if (DrillId == TEXT("D19")) { return MakeUnique<FObjectives>(); }
	if (DrillId == TEXT("D20")) { return MakeUnique<FLadder>(); }
	return nullptr;
}

#undef LOCTEXT_NAMESPACE
