#include "Practice/ShieldbreakDrillLogicCombat.h"

#include "AI/ShieldbreakBotController.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "Game/ShieldbreakTeams.h"
#include "Player/ShieldbreakCharacter.h"
#include "Player/ShieldbreakMovementComponent.h"
#include "Player/ShieldbreakPlayerController.h"
#include "Player/ShieldbreakPlayerState.h"
#include "Practice/ShieldbreakDrillDirector.h"
#include "Practice/ShieldbreakDrillTarget.h"
#include "Shield/ShieldHealthComponent.h"
#include "UI/ShieldbreakHUD.h"
#include "Weapons/ShieldbreakDamageTypes.h"
#include "Weapons/ShieldbreakGrenade.h"
#include "Weapons/ShieldbreakRocket.h"
#include "Weapons/ShieldbreakWeapon.h"
#include "Weapons/ShieldbreakWeaponClasses.h"
#include "Weapons/ShieldbreakWeaponPickup.h"

#define LOCTEXT_NAMESPACE "ShieldbreakDrills"

namespace ShieldbreakCombatPrivate
{
	int32 Ammo(const AShieldbreakWeapon* Gun)
	{
		return Gun ? Gun->GetAmmoInMagazine() + Gun->GetReserveAmmo() : 0;
	}

	template<typename T>
	T* FindGun(AShieldbreakCharacter& Soldier)
	{
		if (T* Gun = Cast<T>(Soldier.GetCurrentWeapon())) { return Gun; }
		return Cast<T>(Soldier.GetHolsteredWeapon());
	}

	float Now(const AActor& Actor) { return Actor.GetWorld()->GetTimeSeconds(); }
}

UShieldbreakDrillCombatEvents* UShieldbreakDrillCombatEvents::Watch(AShieldbreakCharacter& Body, AShieldbreakDrillDirector& Director)
{
	if (Body.DrillCombatEvents) { Body.DrillCombatEvents->Detach(); }
	UShieldbreakDrillCombatEvents* Events = NewObject<UShieldbreakDrillCombatEvents>(&Body);
	Body.DrillCombatEvents = Events;
	Events->Stage = &Director;
	Events->Watched = &Body;
	Events->bTrainee = &Body == Director.GetTrainee();
	Body.OnTakeAnyDamage.AddUniqueDynamic(Events, &UShieldbreakDrillCombatEvents::Damaged);
	Body.GetShieldHealth()->OnDeath.AddUniqueDynamic(Events, &UShieldbreakDrillCombatEvents::Killed);
	Body.GetShieldHealth()->OnShieldBroken.AddUniqueDynamic(Events, &UShieldbreakDrillCombatEvents::Popped);
	return Events;
}

void UShieldbreakDrillCombatEvents::Detach()
{
	if (AShieldbreakCharacter* Body = Watched.Get())
	{
		Body->OnTakeAnyDamage.RemoveDynamic(this, &UShieldbreakDrillCombatEvents::Damaged);
		Body->GetShieldHealth()->OnDeath.RemoveDynamic(this, &UShieldbreakDrillCombatEvents::Killed);
		Body->GetShieldHealth()->OnShieldBroken.RemoveDynamic(this, &UShieldbreakDrillCombatEvents::Popped);
		if (Body->DrillCombatEvents == this) { Body->DrillCombatEvents = nullptr; }
	}
	Watched.Reset();
	Stage.Reset();
}

// Only the staged dummies have restricted exercises. Never scale a damage amount.
bool UShieldbreakDrillCombatEvents::BeginHit(AActor* Causer)
{
	if (!Stage.IsValid() || !Watched.IsValid()) { return true; }
	if (bTrainee)
	{
		// The health component handles damage before our listener. By then recharge, scope,
		// movement and even the weapon may already be gone. Count only confirmed hits below.
		bWasStill = Watched->GetVelocity().Size2D() < 100.0;
		bWasReloading = Watched->GetCurrentWeapon() && Watched->GetCurrentWeapon()->IsReloading();
		bWasRecharging = Watched->GetShieldHealth()->IsRecharging();
		bWasZoomed = Watched->IsZoomed();
		return true;
	}
	const FDrillHudState& Hud = Stage->GetHudState();
	if (Hud.DrillId == TEXT("D02")) { return Cast<AWeapon_BattleRifle>(Causer) != nullptr; }
	if (Hud.DrillId == TEXT("D09")) { return Causer && Causer == Stage->GetTrainee(); }
	if (Hud.DrillId == TEXT("D10")) { return Cast<AWeapon_BattleRifle>(Causer) || Cast<AWeapon_Sidearm>(Causer); }
	if (Hud.DrillId == TEXT("D11"))
	{
		return Hud.StepIndex < 3 ? Cast<AWeapon_BattleRifle>(Causer) != nullptr : Cast<AWeapon_SniperRifle>(Causer) != nullptr;
	}
	if (Hud.DrillId == TEXT("D12"))
	{
		const AShieldbreakGrenade* Frag = Cast<AShieldbreakGrenade>(Causer);
		return Frag && (Hud.StepIndex != 2 || Frag->HasHitWall());
	}
	if (Hud.DrillId == TEXT("D13")) { return false; }
	if (Hud.DrillId == TEXT("D18")) { return Hud.StepIndex == 2 && Cast<AShieldbreakWeapon>(Causer); }
	return true;
}

void UShieldbreakDrillCombatEvents::Swapped()
{
	bReloadObserved = false;
	if (Watched.IsValid() && Cast<AWeapon_Sidearm>(Watched->GetCurrentWeapon()))
	{
		SidearmAt = ShieldbreakCombatPrivate::Now(*Watched.Get());
	}
}

void UShieldbreakDrillCombatEvents::ObserveReload()
{
	const AShieldbreakWeapon* Gun = Watched.IsValid() ? Watched->GetCurrentWeapon() : nullptr;
	const bool bActive = Gun && Gun->IsReloading();
	if (bActive && !bReloadObserved) { ++Reloads; }
	bReloadObserved = bActive;
}

void UShieldbreakDrillCombatEvents::Released(AShieldbreakGrenade* Frag)
{
	if (Stage.IsValid())
	{
		Stage->OwnActor(Frag);
		Frags.Add(Frag);
	}
}

void UShieldbreakDrillCombatEvents::Popped()
{
	if (Watched.IsValid())
	{
		LastPop = ShieldbreakCombatPrivate::Now(*Watched.Get());
		const AShieldbreakCharacter* Shooter = Stage.IsValid() ? Stage->GetTrainee() : nullptr;
		bRiflePop = Shooter && Cast<AWeapon_BattleRifle>(Shooter->GetCurrentWeapon());
	}
}

void UShieldbreakDrillCombatEvents::Killed(AController* Killer)
{
	bPlayerKill = Killer && Stage.IsValid() && Killer == Stage->GetTraineeController();
	if (!bTrainee && Stage.IsValid())
	{
		if (const AShieldbreakCharacter* Player = Stage->GetTrainee())
		{
			const UShieldHealthComponent* Health = Player->GetShieldHealth();
			bOvershieldKill = Health->GetOvershield() > 0.f;
			ShieldAtKill = Health->GetShield() / Health->GetMaxShield();
			VitalsAtKill = (Health->GetHealth() + Health->GetShield()) / (Health->GetMaxHealth() + Health->GetMaxShield());
		}
	}
}

void UShieldbreakDrillCombatEvents::Damaged(AActor* DamagedActor, float Damage, const UDamageType* DamageType,
	AController* InstigatedBy, AActor* DamageCauser)
{
	using namespace ShieldbreakCombatPrivate;
	if (!Stage.IsValid() || !Watched.IsValid() || Damage <= 0.f || Stage->GetState() != EDrillState::Running) { return; }
	if (!bTrainee && InstigatedBy != Stage->GetTraineeController() && Stage->GetHudState().DrillId != TEXT("D20")) { return; }

	++Hits;
	LastHit = Now(*DamagedActor);
	if (FirstHit < 0.f) { FirstHit = LastHit; }
	const AShieldbreakWeapon* Gun = Cast<AShieldbreakWeapon>(DamageCauser);
	AmmoAtHit = Ammo(Gun);
	Last = EDrillHit::Other;
	if (Cast<AWeapon_BattleRifle>(DamageCauser)) { Last = EDrillHit::Rifle; }
	else if (Cast<AWeapon_Sidearm>(DamageCauser)) { Last = EDrillHit::Sidearm; }
	else if (Cast<AWeapon_SniperRifle>(DamageCauser)) { Last = EDrillHit::Sniper; }
	else if (Cast<AWeapon_RailLance>(DamageCauser)) { Last = EDrillHit::Rail; }
	else if (Cast<AShieldbreakRocket>(DamageCauser)) { Last = EDrillHit::Rocket; }
	else if (AShieldbreakGrenade* Frag = Cast<AShieldbreakGrenade>(DamageCauser))
	{
		Last = EDrillHit::Frag;
		FragHits.Add(Frag);
	}
	else if (DamageType && DamageType->IsA<UDamageType_Melee>())
	{
		Last = Damage >= Watched->AssassinationDamage ? EDrillHit::Assassination : EDrillHit::Melee;
	}

	if (bTrainee)
	{
		StationaryHits += bWasStill ? 1 : 0;
		ReloadHits += bWasReloading ? 1 : 0;
		RechargeHits += bWasRecharging ? 1 : 0;
		if (bWasZoomed && Last == EDrillHit::Sidearm) { LastScopedHit = LastHit; }
	}
	else if (const AShieldbreakCharacter* Shooter = Stage->GetTrainee())
	{
		LastZoom = Shooter->GetZoomLevel();
		ZoomedHits += LastZoom > 0 ? 1 : 0;
		bCrouchedHit |= LastZoom > 0 && Shooter->bIsCrouched && Last == EDrillHit::Rifle;
		if (bCheckZone && Gun && (Shooter->GetActorLocation() - Zone).Size2D() <= 200.0
			&& FMath::Abs(Shooter->GetActorLocation().Z - Zone.Z) < 200.0)
		{
			const AShieldbreakHUD* Tracker = GetDefault<AShieldbreakHUD>();
			bInZoneHit |= (Watched->GetActorLocation() - Shooter->GetActorLocation()).Size2D() <= Tracker->MotionTrackerRange
				&& Tracker->ShowsTrackerMotion(Watched->GetVelocity());
		}
	}
}

bool FShieldbreakDrillOpponent::Alive() const
{
	return Body.IsValid() && Body->IsAlive() && Brain.IsValid();
}

void FShieldbreakDrillOpponent::Order(EDrillBotOrder NewOrder, const FDrillOrderParams& Params)
{
	if (Alive()) { Brain->SetDrillOrder(NewOrder, Params); }
}

void FShieldbreakDrillOpponent::Retire()
{
	if (Events.IsValid())
	{
		for (const auto& Frag : Events->Frags)
		{
			if (Frag.IsValid() && !Frag->HasExploded()) { Frag->Destroy(); }
		}
		Events->Detach();
	}
	if (Brain.IsValid()) { Brain->Destroy(); }
	if (Body.IsValid()) { Body->Destroy(); }
	Brain.Reset();
	Body.Reset();
	Events.Reset();
}

bool FShieldbreakDrillOpponent::Place(AShieldbreakDrillDirector& Director, const FDrillAnchorSet& Spot, int32 Skill)
{
	const float Half = GetDefault<AShieldbreakCharacter>()->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
	const FVector Center = Spot.Location + FVector(0, 0, Half + 5.f);
	const FRotator Facing(0.f, Spot.Yaw, 0.f);
	if (!Alive())
	{
		Retire();
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Body = Director.GetWorld()->SpawnActor<AShieldbreakCharacter>(AShieldbreakCharacter::StaticClass(), Center, Facing, Params);
		if (!Body.IsValid()) { return false; }
		Director.OwnActor(Body.Get());
		Body->AIControllerClass = AShieldbreakBotController::StaticClass();
		Body->SpawnDefaultController();
		Brain = Cast<AShieldbreakBotController>(Body->GetController());
		if (!Brain.IsValid()) { return false; }
		Director.OwnActor(Brain.Get());
		AShieldbreakPlayerState* PS = Brain->GetPlayerState<AShieldbreakPlayerState>();
		if (!PS) { return false; }
		const uint8 Team = ShieldbreakTeams::GetTeam(Director.GetTraineeController()) == 1 ? 0 : 1;
		PS->SetTeamId(Team);
		PS->SetPlayerColor(ShieldbreakTeams::GetTeamColor(Team), Team);
	}
	Brain->SetSkill(Skill);
	FDrillOrderParams Hold;
	Hold.bFacePlayer = false;
	Hold.FacingYaw = Spot.Yaw;
	Order(EDrillBotOrder::Hold, Hold);
	Body->GetShieldbreakMovement()->StopMovementImmediately();
	Body->SetActorLocation(Center, false, nullptr, ETeleportType::TeleportPhysics);
	Body->SetActorRotation(Facing);
	Brain->SetControlRotation(Facing);
	Body->GetShieldHealth()->ResetForDrill();
	Events = UShieldbreakDrillCombatEvents::Watch(*Body.Get(), Director);
	return true;
}

namespace ShieldbreakCombatPrivate
{
	class FLesson : public FShieldbreakDrillLogic
	{
	public:
		virtual ~FLesson() override { Stop(); }
		virtual bool Build(AShieldbreakDrillDirector& Director) override
		{
			return Resolve(Director);
		}
		virtual void BeginStep(const FDrillContext& C) override
		{
			if (C.Trainee && !bStarted)
			{
				C.Director.ResetDrillPlayer();
				Player = UShieldbreakDrillCombatEvents::Watch(*C.Trainee, C.Director);
				bStarted = true;
			}
			if (C.Trainee) { Stage(C); }
		}
		virtual bool CheckStep(const FDrillContext& C) override
		{
			if (!bStarted) { BeginStep(C); }
			if (!Player.IsValid() || Player->Watched.Get() != C.Trainee)
			{
				if (Player.IsValid()) { Player->Detach(); }
				Player = UShieldbreakDrillCombatEvents::Watch(*C.Trainee, C.Director);
				Respawn(C);
				return false; // a respawn can select a different step
			}
			return !bFailed && Advance(C);
		}
		virtual bool HasFailed(const FDrillContext& C) override { return bFailed; }
		virtual bool OnTraineeDied(AShieldbreakDrillDirector& Director) override
		{
			Director.AddPenalty(TEXT("Death"));
			return false;
		}

	protected:
		FShieldbreakDrillOpponent Targets[3];
		TWeakObjectPtr<UShieldbreakDrillCombatEvents> Player;
		bool bFailed = false;
		bool bStarted = false;
		virtual bool Resolve(AShieldbreakDrillDirector& Director) = 0;
		virtual void Stage(const FDrillContext& C) = 0;
		virtual void Respawn(const FDrillContext& C) {}
		virtual bool Advance(const FDrillContext& C) = 0;

		bool Place(const FDrillContext& C, const FDrillAnchorSet& Spot, int32 Slot = 0)
		{
			if (!Targets[Slot].Place(C.Director, Spot)) { bFailed = true; return false; }
			return true;
		}
		void Stop()
		{
			if (Player.IsValid()) { Player->Detach(); }
			Player.Reset();
			for (FShieldbreakDrillOpponent& Slot : Targets) { Slot.Retire(); }
		}
	};

	class FStrafeDuel final : public FLesson
	{
		FDrillAnchorSet Opposite;
		int32 InitialRounds = 0, PriorShots = 0, Deaths = 0, Standing = 0;
		int32 Accuracy = 0, Speed = 0, Shield = 0;
		float StillSince = -1.f, LastPenalty = -1.f;
		bool bWarned = false;

		virtual bool Resolve(AShieldbreakDrillDirector& Director) override
		{
			return Director.ResolveAnchor(TEXT("D02.Target"), Opposite);
		}

		virtual void Stage(const FDrillContext& C) override
		{
			if (C.StepIndex != 0 || !Place(C, Opposite)) { return; }
			LastRounds = InitialRounds = Ammo(C.Trainee->GetCurrentWeapon());
			AShieldbreakCharacter* Opponent = Targets[0].Body.Get();
			Opponent->EquipWeapon(FindGun<AWeapon_Sidearm>(*Opponent));
			FDrillOrderParams Params;
			Params.bFire = true;
			Params.FireIntervalScale = 4.f;
			Targets[0].Order(EDrillBotOrder::StrafeOnly, Params);
		}

		virtual bool OnTraineeDied(AShieldbreakDrillDirector& Director) override
		{
			PriorShots += InitialRounds - LastRounds;
			Director.AddPenalty(TEXT("Death"));
			return ++Deaths >= 2;
		}

		int32 LastRounds = 0;
		virtual void Respawn(const FDrillContext& C) override
		{
			LastRounds = InitialRounds = Ammo(C.Trainee->GetCurrentWeapon());
			StillSince = -1.f;
		}

		virtual bool Advance(const FDrillContext& C) override
		{
			const UShieldbreakDrillCombatEvents* Hit = Targets[0].Events.Get();
			if (!Hit) { bFailed = true; return false; }
			const bool bKilled = Hit->bPlayerKill && Hit->Last == EDrillHit::Rifle;
			LastRounds = bKilled ? Hit->AmmoAtHit : Ammo(C.Trainee->GetCurrentWeapon());
			const int32 Fired = PriorShots + InitialRounds - LastRounds;
			Accuracy = Fired > 0 ? FMath::Min(200, FMath::RoundToInt(200.f * Hit->Hits / Fired)) : 0;
			if (C.Trainee->GetVelocity().Size2D() >= 100.0)
			{
				StillSince = -1.f;
				if (bWarned) { C.Director.SetStepMessage(FText::GetEmpty()); bWarned = false; }
			}
			else
			{
				const float Time = Now(*C.Trainee);
				if (StillSince < 0.f) { StillSince = Time; }
				if (Player->LastHit > StillSince + 1.f && Player->LastHit > LastPenalty)
				{
					LastPenalty = Player->LastHit;
					++Standing;
					C.Director.AddPenalty(TEXT("StoodStill"));
					C.Director.ReportMiss(EDrillReason::StoodStill);
				}
				if (!bWarned && Time - StillSince >= 3.f && Player->LastHit > StillSince)
				{
					bWarned = true;
					C.Director.SetStepMessage(C.Trainee->IsUsingGamepadLook()
						? LOCTEXT("D02StrafeNowP", "Strafe! Move [Left Stick] from side to side while you fire.")
						: LOCTEXT("D02StrafeNowK", "Strafe! Tap [{MoveLeft}] and [{MoveRight}] to change direction while you fire."));
				}
			}
			if (C.StepIndex == 0)
			{
				const AShieldbreakPlayerController* PC = C.Director.GetTraineeController();
				return Hit->LastPop >= 0.f && PC && PC->GetLastShieldBreakConfirmTime() >= Hit->LastPop - 0.01f;
			}
			if (!bKilled) { return false; }
			Shield = FMath::RoundToInt(100.f * Hit->ShieldAtKill);
			Speed = FMath::RoundToInt(100.f * FMath::Clamp((12.f - (Hit->LastHit - Hit->FirstHit)) / 9.f, 0.f, 1.f));
			if (Accuracy < 200) { C.Director.NoteReason(EDrillReason::LowAccuracy); }
			return true;
		}

		virtual void Score(FDrillScoreSheet& Sheet) override
		{
			if (Targets[0].Events.IsValid() && Targets[0].Events->bPlayerKill)
			{
				if (200 - Accuracy > FMath::Min(50, Standing * 10)) { Sheet.PrimaryReason = EDrillReason::LowAccuracy; }
				else if (Standing > 0) { Sheet.PrimaryReason = EDrillReason::StoodStill; }
			}
			Sheet.Award(TEXT("Accuracy"), Accuracy);
			Sheet.Award(TEXT("KillSpeed"), Speed);
			Sheet.Award(TEXT("ShieldLeft"), Shield);
			Stop();
		}
	};

	class FMeleeLesson final : public FLesson
	{
		FDrillAnchorSet Front, Back;
		int32 Clean = 0, Behind = 0;
		bool bWasted = false, bWrongSide = false;

		virtual bool Resolve(AShieldbreakDrillDirector& Director) override
		{
			return Director.ResolveAnchor(TEXT("D09.DummyA"), Front) && Director.ResolveAnchor(TEXT("D09.DummyB"), Back);
		}

		virtual void Stage(const FDrillContext& C) override
		{
			if (C.StepIndex == 0)
			{
				if (Place(C, Front)) { Targets[0].Order(EDrillBotOrder::Hold); }
				if (Place(C, Back, 1)) { Targets[1].Body->SetCanBeDamaged(false); }
			}
			if (C.StepIndex == 2)
			{
				Targets[0].Retire();
				if (Targets[1].Alive()) { Targets[1].Body->SetCanBeDamaged(true); }
				C.Director.SetMarker(Back.Location + FVector(0, 0, 215));
			}
		}

		virtual bool Advance(const FDrillContext& C) override
		{
			if (Player->Whiffs > 0)
			{
				bWasted = true;
				C.Director.AddPenalty(TEXT("Whiff"), Player->Whiffs);
				C.Director.ReportMiss(EDrillReason::MeleeWhiff);
				Player->Whiffs = 0;
			}
			FShieldbreakDrillOpponent& Slot = Targets[C.StepIndex == 2 ? 1 : 0];
			const UShieldbreakDrillCombatEvents* Hit = Slot.Events.Get();
			if (!Hit) { bFailed = true; return false; }
			if (C.StepIndex < 2)
			{
				if (C.StepIndex == 0 && Hit->LastPop >= 0.f && Hit->Last == EDrillHit::Melee) { return true; }
				if (C.StepIndex == 1 && Hit->bPlayerKill && Hit->Last == EDrillHit::Melee && Hit->Hits == 2)
				{
					Clean = bWasted ? 0 : 170;
					bWasted = false;
					return true;
				}
				if (!Slot.Alive() || (C.StepIndex == 1 && Slot.Body->GetShieldHealth()->GetShield() > 0.f))
				{
					bWasted = true;
					C.Director.RepeatFrom(0);
				}
				return false;
			}
			if (Hit->Last == EDrillHit::Melee && !bWrongSide)
			{
				bWrongSide = true;
				C.Director.ReportMiss(EDrillReason::NotBehind);
				C.Director.SetStepMessage(LOCTEXT("D09Circle", "That was the front. Circle around and finish with melee."));
			}
			if (!Hit->bPlayerKill || (Hit->Last != EDrillHit::Assassination && !bWrongSide)) { return false; }
			Behind = bWrongSide || bWasted ? 60 : 230;
			return true;
		}

		virtual void Score(FDrillScoreSheet& Sheet) override
		{
			Sheet.Award(TEXT("CleanKill"), Clean);
			Sheet.Award(TEXT("Assassination"), Behind);
			Stop();
		}
	};

	class FSwapLesson final : public FLesson
	{
		FDrillAnchorSet Station;
		int32 Headshots = 0, Bodies = 0, Fast = 0;
		bool bReloaded = false, bQuick = false;
		float Pop = -1.f;

		virtual bool Resolve(AShieldbreakDrillDirector& Director) override
		{
			return Director.ResolveAnchor(TEXT("D10.Target"), Station);
		}

		virtual void Stage(const FDrillContext& C) override
		{
			if (C.StepIndex % 3 != 0 || !Place(C, Station)) { return; }
			FDrillOrderParams Params;
			Params.StrafeScale = 0.35f;
			Targets[0].Order(EDrillBotOrder::StrafeOnly, Params);
			Pop = Player->SidearmAt = -1.f;
			bQuick = false;
		}

		virtual bool Advance(const FDrillContext& C) override
		{
			const int32 Step = C.StepIndex % 3;
			const AWeapon_BattleRifle* Rifle = FindGun<AWeapon_BattleRifle>(*C.Trainee);
			const AWeapon_Sidearm* Sidearm = FindGun<AWeapon_Sidearm>(*C.Trainee);
			const UShieldbreakDrillCombatEvents* Hit = Targets[0].Events.Get();
			if (!Hit || !Rifle || !Sidearm) { bFailed = true; return false; }

			// Combine held automatic reloads with manual and before-swap observations.
			Player->ObserveReload();
			if (Player->Reloads > 0)
			{
				C.Director.AddPenalty(TEXT("Reload"), Player->Reloads);
				C.Director.ReportMiss(EDrillReason::ReloadedMidFight);
				bReloaded = true;
				Player->Reloads = 0;
			}
			const bool bFinished = Hit->bPlayerKill && Hit->Last == EDrillHit::Sidearm;
			if (Step == 2 && bFinished)
			{
				if (Targets[0].Body.IsValid() && Targets[0].Body->GetShieldHealth()->WasKilledByHeadshot()) { ++Headshots; }
				else { ++Bodies; }
				if (bQuick && !bReloaded) { ++Fast; }
				bReloaded = false;
				if (C.StepIndex + 1 < C.Drill.GetTotalSteps()) { C.Director.ReissueDrillLoadout(); }
				return true;
			}
			if (!Targets[0].Alive() && !bFinished)
			{
				// Wrong finisher. Repeat this kill with exactly the ammunition left.
				C.Director.RepeatFrom(C.StepIndex - Step);
				return false;
			}
			if (Step == 0)
			{
				// A burst can pop the shield just before a between-ticks swap and lethal shot.
				if (Hit->LastPop >= 0.f && Hit->bRiflePop)
				{
					Pop = Hit->LastPop;
					return true;
				}
				if (Hit->LastPop >= 0.f || !Targets[0].Alive())
				{
					C.Director.RepeatFrom(C.StepIndex);
					return false;
				}
			}
			else if (Step == 1 && Player->SidearmAt >= Pop)
			{
				const float Seconds = Player->SidearmAt - Pop;
				bQuick = Seconds <= 0.8f;
				if (!bQuick)
				{
					C.Director.ReportMiss(EDrillReason::SlowSwap, FText::FromString(FString::Printf(TEXT("%.2f"), Seconds)));
				}
				return true;
			}
			bFailed = !bFinished && (Ammo(Sidearm) == 0 || (Step == 0 && Ammo(Rifle) == 0));
			return false;
		}

		virtual void Score(FDrillScoreSheet& Sheet) override
		{
			Sheet.Award(TEXT("Finish"), Headshots * 100 + FMath::RoundToInt(Bodies * 70.f * 100.f / 120.f));
			Sheet.Award(TEXT("SwapSpeed"), FMath::RoundToInt(Fast * 100.f / 3.f));
			Stop();
		}
	};

	class FPrecisionLesson final : public FLesson
	{
		FDrillAnchorSet Lane[3], PickupSpot;
		TWeakObjectPtr<AShieldbreakWeaponPickup> Pickup;
		int32 ZoomPoints[2] = {};
		int32 FarPoints = 0, SniperHits = 0, Spent = 0;
		float ShotAt = -1.f;
		bool bDescope = false;

		virtual bool Resolve(AShieldbreakDrillDirector& Director) override
		{
			return Director.ResolveAnchor(TEXT("D11.Near"), Lane[0]) && Director.ResolveAnchor(TEXT("D11.Mid"), Lane[1])
				&& Director.ResolveAnchor(TEXT("D11.Far"), Lane[2]) && Director.ResolveAnchor(TEXT("D11.Pickup"), PickupSpot);
		}

		void Offer(const FDrillContext& C)
		{
			if (Pickup.IsValid()) { Pickup->Destroy(); }
			FActorSpawnParameters Params;
			Params.Owner = &C.Director;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			Pickup = C.Director.GetWorld()->SpawnActor<AShieldbreakWeaponPickup>(AShieldbreakWeaponPickup::StaticClass(),
				PickupSpot.Location + FVector(0, 0, 500), FRotator::ZeroRotator, Params);
			if (!Pickup.IsValid()) { bFailed = true; return; }
			C.Director.OwnActor(Pickup.Get());
			Pickup->RespawnTime = 0.f;
			Pickup->SetWeaponClass(AWeapon_SniperRifle::StaticClass());
			Pickup->SetActorLocation(PickupSpot.Location + FVector(0, 0, 70));
			C.Director.SetMarker(PickupSpot.Location + FVector(0, 0, 150));
		}

		virtual void Stage(const FDrillContext& C) override
		{
			if (C.StepIndex == 0)
			{
				for (int32 I = 0; I < 3; ++I)
				{
					if (!Place(C, Lane[I], I)) { return; }
					Targets[I].Body->SetCanBeDamaged(I == 0);
				}
			}
			if (C.StepIndex == 1)
			{
				Targets[0].Retire();
				Targets[1].Body->SetCanBeDamaged(true);
			}
			if (C.StepIndex == 3)
			{
				Targets[1].Retire();
				Offer(C);
				return;
			}
			if (C.StepIndex == 4) { Targets[2].Body->SetCanBeDamaged(true); }
			const int32 Index = C.StepIndex == 0 ? 0 : C.StepIndex == 4 ? 2 : 1;
			C.Director.SetMarker(Lane[Index].Location + FVector(0, 0, 230));
		}

		virtual void Respawn(const FDrillContext& C) override
		{
			if (C.StepIndex >= 3) { C.Director.RepeatFrom(3); }
		}

		bool RifleTarget(const FDrillContext& C, int32 Index)
		{
			FShieldbreakDrillOpponent& Slot = Targets[Index];
			const UShieldbreakDrillCombatEvents* Hit = Slot.Events.Get();
			if (!Hit) { bFailed = true; return false; }
			if (Hit->bPlayerKill && Hit->Last == EDrillHit::Rifle && Hit->Hits > 0
				&& (Index == 0 || (bDescope && Hit->LastZoom > 0)))
			{
				if (Hit->ZoomedHits * 5 >= Hit->Hits * 4) { ZoomPoints[Index] = 100; }
				else { C.Director.NoteReason(EDrillReason::UnzoomedHits); }
				return true;
			}
			if (!Slot.Alive())
			{
				C.Director.ReportMiss(EDrillReason::UnzoomedHits);
				Place(C, Lane[Index], Index);
			}
			return false;
		}

		bool TeachDescope(const FDrillContext& C)
		{
			FShieldbreakDrillOpponent& Mid = Targets[1];
			if (ShotAt >= 0.f && Player->LastScopedHit >= ShotAt)
			{
				bDescope = true;
				if (Mid.Alive()) { Mid.Body->StopFire(); }
				if (!Mid.Alive()) { Place(C, Lane[1], 1); }
				return true;
			}
			if (!Mid.Alive()) { Place(C, Lane[1], 1); return false; }
			if (!Mid.Events->bCrouchedHit || !C.Trainee->IsZoomed()) { Mid.Body->StopFire(); return false; }
			// One real Sidearm hit while aiming. Let the semi-auto latch fire once, then
			// release and retry only if spread or movement caused a miss.
			const float Time = Now(*C.Trainee);
			if (ShotAt >= 0.f && Time - ShotAt < 0.5f) { Mid.Body->StopFire(); return false; }
			Mid.Brain->SetActorTickEnabled(false);
			Mid.Body->EquipWeapon(FindGun<AWeapon_Sidearm>(*Mid.Body.Get()));
			Mid.Brain->SetControlRotation((C.Trainee->GetActorLocation() - Mid.Body->GetAimOrigin()).Rotation());
			ShotAt = Time;
			Mid.Body->StartFire();
			return false;
		}

		virtual bool Advance(const FDrillContext& C) override
		{
			if (C.StepIndex < 3)
			{
				if (AWeapon_BattleRifle* Gun = FindGun<AWeapon_BattleRifle>(*C.Trainee); Gun && Ammo(Gun) == 0)
				{
					Gun->AddReserveAmmo(Gun->GetStats().MagazineSize);
				}
				if (C.StepIndex == 1) { return TeachDescope(C); }
				return RifleTarget(C, C.StepIndex == 0 ? 0 : 1);
			}
			AWeapon_SniperRifle* Sniper = FindGun<AWeapon_SniperRifle>(*C.Trainee);
			if (C.StepIndex == 3) { return Sniper && Pickup.IsValid() && !Pickup->IsAvailable(); }
			FShieldbreakDrillOpponent& Far = Targets[2];
			const UShieldbreakDrillCombatEvents* Hit = Far.Events.Get();
			if (!Hit || !Sniper) { bFailed = true; return false; }
			if (Hit->Hits > SniperHits && Hit->Last == EDrillHit::Sniper)
			{
				SniperHits = Hit->Hits;
				if (Hit->bPlayerKill && Far.Body.IsValid() && Far.Body->GetShieldHealth()->WasKilledByHeadshot())
				{
					// The prompt teaches both zoom presses. The pass condition is a Sniper headshot.
					const int32 Used = Spent + Sniper->GetStats().MagazineSize + Sniper->GetStats().MaxReserveAmmo - Hit->AmmoAtHit;
					FarPoints = Used == 1 ? 200 : Used == 2 ? 100 : 0;
					return true;
				}
				else
				{
					C.Director.AddPenalty(TEXT("SniperBody"));
					C.Director.ReportMiss(EDrillReason::SniperBody);
				}
			}
			if (!Far.Alive()) { Place(C, Lane[2], 2); SniperHits = 0; }
			if (Ammo(Sniper) == 0)
			{
				Spent += Sniper->GetStats().MagazineSize;
				Sniper->AddReserveAmmo(Sniper->GetStats().MagazineSize);
			}
			return false;
		}

		virtual void Score(FDrillScoreSheet& Sheet) override
		{
			if (Pickup.IsValid()) { Pickup->Destroy(); }
			Sheet.Award(TEXT("NearZoomed"), ZoomPoints[0]);
			Sheet.Award(TEXT("MidZoomed"), ZoomPoints[1]);
			Sheet.Award(TEXT("FarHeadshot"), FarPoints);
			Stop();
		}
	};

	// Throw expenditure is recorded at the press. Keep the last round open through
	// wind-up, fuse and (for D13) landing. Respawning cannot manufacture extra throws.
	class FFragLesson : public FLesson
	{
	protected:
		int32 PreviousLives = 0;
		int32 Round = 1;
		int32 Processed = 0;
		int32 Thrown() const { return PreviousLives + Player->Throws; }

		virtual bool OnTraineeDied(AShieldbreakDrillDirector& Director) override
		{
			if (Player.IsValid())
			{
				PreviousLives += Player->Throws;
				for (const auto& Frag : Player->Frags)
				{
					if (Frag.IsValid() && !Frag->HasExploded()) { Frag->Destroy(); }
				}
			}
			Processed = 0;
			return FLesson::OnTraineeDied(Director);
		}

		virtual void Respawn(const FDrillContext& C) override
		{
			C.Trainee->AddGrenades(Round * C.Drill.Grenades - Thrown() - C.Trainee->GetGrenadeCount());
		}

		// An out-of-world projectile can disappear without exploding. Count the
		// expenditure, but never classify a disappearance as an airburst or a kill.
		bool LostThrow(const FDrillContext& C)
		{
			int32 Ended = C.Trainee->IsThrowingGrenade() ? Player->Frags.Num() : Player->Throws;
			for (const auto& Frag : Player->Frags) { Ended -= Frag.IsValid() ? 1 : 0; }
			if (Ended <= Processed) { return false; }
			Processed = Ended;
			return true;
		}

		void CheckSupply(const FDrillContext& C)
		{
			if (Thrown() < Round * C.Drill.Grenades || Processed < Player->Throws) { return; }
			if (Round >= C.Drill.MaxCycles) { bFailed = true; return; }
			++Round;
			C.Trainee->AddGrenades(C.Drill.Grenades);
		}

		static bool DamagedBy(const UShieldbreakDrillCombatEvents& Events, const AShieldbreakGrenade* Frag)
		{
			for (const auto& Source : Events.FragHits)
			{
				if (Source.Get() == Frag) { return true; }
			}
			return false;
		}
	};

	class FCraftLesson final : public FFragLesson
	{
		FDrillAnchorSet Stations[4];
		int32 Points = 0, Remaining = 0;
		bool bDown[2] = {};
		int32 First = 0;

		virtual bool Resolve(AShieldbreakDrillDirector& Director) override
		{
			return Director.ResolveAnchor(TEXT("D12.Open"), Stations[0])
				&& Director.ResolveAnchor(TEXT("D12.PairA"), Stations[1])
				&& Director.ResolveAnchor(TEXT("D12.PairB"), Stations[2])
				&& Director.ResolveAnchor(TEXT("D12.Bank"), Stations[3]);
		}

		void Position(const FDrillContext& C, int32 I)
		{
			if (!Place(C, Stations[First + I], I)) { return; }
			// Keep the pair below the low cover and the bank target inside the lane
			// after knockback. No movement or fire from these dummies.
			Targets[I].Brain->SetActorTickEnabled(false);
			if (C.StepIndex == 1) { Targets[I].Body->StartCrouchOrSlide(); }
		}

		virtual void Stage(const FDrillContext& C) override
		{
			First = C.StepIndex == 2 ? 3 : C.StepIndex;
			Remaining = C.StepIndex == 1 ? 2 : 1;
			bDown[0] = bDown[1] = false;
			for (int32 I = 0; I < Remaining; ++I) { Position(C, I); }
			const FDrillAnchorSet& Goal = Stations[First];
			C.Director.SetMarker(Goal.Location + FVector(0, 0, 200));
			if (C.StepIndex == 2)
			{
				if (AShieldbreakDrillGate* Bank = C.Director.PlaceGate(Goal))
				{
					Bank->PlacePad(Goal.Location, FRotator(0, Goal.Yaw, 0), 550.f, 350.f);
					Bank->SetGateState(EDrillGateState::Active);
				}
			}
		}

		void Detonation(const FDrillContext& C, AShieldbreakGrenade& Frag)
		{
			bool bAny = false, bNear = false;
			int32 Kills = 0;
			for (int32 I = 0; I < (C.StepIndex == 1 ? 2 : 1); ++I)
			{
				FShieldbreakDrillOpponent& Slot = Targets[I];
				if (bDown[I] || !Slot.Events.IsValid() || !Slot.Body.IsValid()) { continue; }
				bNear |= FVector::Dist(Frag.GetActorLocation(), Slot.Body->GetActorLocation()) <= Frag.GetBlastRadius();
				if (!DamagedBy(*Slot.Events.Get(), &Frag)) { continue; }
				bAny = true;
				if (Slot.Alive() || !Slot.Events->bPlayerKill || Slot.Events->FragHits.Last().Get() != &Frag) { continue; }
				const bool bBounce = C.StepIndex == 0 || Frag.IsArmed();
				Points += bBounce ? 100 : 0;
				++Kills;
				bDown[I] = true;
				--Remaining;
				Slot.Retire();
			}
			if (Kills == 2) { Points += 100; }
			if (!bAny) { C.Director.AddPenalty(TEXT("Wasted")); }
			if (!Frag.IsArmed()) { C.Director.ReportMiss(EDrillReason::Airburst); }
			else if (!bAny && !bNear) { C.Director.ReportMiss(EDrillReason::FuseTooFar); }
		}

		virtual bool Advance(const FDrillContext& C) override
		{
			if (LostThrow(C)) { C.Director.AddPenalty(TEXT("Wasted")); }
			// A later throw can arm before an earlier lob. Process each explosion exactly once.
			for (auto& Weak : Player->Frags)
			{
				AShieldbreakGrenade* Frag = Weak.Get();
				if (!Frag || !Frag->HasExploded()) { continue; }
				Detonation(C, *Frag);
				Weak.Reset();
				++Processed;
			}
			for (int32 I = 0; I < (C.StepIndex == 1 ? 2 : 1); ++I)
			{
				if (bDown[I]) { continue; }
				FShieldbreakDrillOpponent& Slot = Targets[I];
				if (!Slot.Alive()) { Position(C, I); continue; }
				const FVector Feet = Stations[First + I].Location;
				const FVector Offset = Slot.Body->GetActorLocation() - Feet;
				if (Offset.Size2D() > 65.0 || FMath::Abs(Offset.Z - Slot.Body->GetSimpleCollisionHalfHeight()) > 65.0)
				{
					Slot.Body->GetShieldbreakMovement()->StopMovementImmediately();
					Slot.Body->SetActorLocation(Feet + FVector(0, 0, Slot.Body->GetSimpleCollisionHalfHeight() + 5.f));
				}
			}
			if (Remaining == 0 && Processed == Player->Throws)
			{
				if (C.StepIndex < 2) { CheckSupply(C); }
				return !bFailed;
			}
			CheckSupply(C);
			return false;
		}

		virtual void Score(FDrillScoreSheet& Sheet) override { Sheet.Award(TEXT("Targets"), Points); Stop(); }
	};

	class FJumpLesson final : public FFragLesson
	{
		FDrillAnchorSet Ledge, Witness;
		int32 Few = 0, Vitals = 0;
		bool bBlast = false, bLift = false, bSelfHit = false;
		float BlastAt = -1.f;
		TWeakObjectPtr<AShieldbreakDrillGate> Pad;

		virtual bool Resolve(AShieldbreakDrillDirector& Director) override
		{
			if (!Director.ResolveAnchor(TEXT("D13.Ledge"), Ledge) || !Director.ResolveAnchor(TEXT("D13.Witness"), Witness)) { return false; }
			Pad = Director.PlaceGate(Ledge);
			if (!Pad.IsValid()) { return false; }
			Pad->PlacePad(Ledge.Location, FRotator(0, Ledge.Yaw, 0), 240.f, 490.f);
			Pad->SetGateState(EDrillGateState::Active);
			Director.SetMarker(Pad->GetMarkerLocation());
			return true;
		}

		virtual void Stage(const FDrillContext& C) override
		{
			if (C.StepIndex == 0)
			{
				if (!Targets[0].Alive()) { Place(C, Witness); }
				Pad->SetGateState(EDrillGateState::Active); // forget any contact on an earlier jump
				bBlast = bLift = bSelfHit = false;
			}
		}

		virtual void Respawn(const FDrillContext& C) override
		{
			FFragLesson::Respawn(C);
			C.Director.RepeatFrom(0);
		}

		virtual bool Advance(const FDrillContext& C) override
		{
			if (C.StepIndex == 0)
			{
				if (Player->Throws > Processed) { return true; }
				CheckSupply(C);
				return false;
			}
			if (LostThrow(C)) { bBlast = true; BlastAt = C.RunElapsed; bSelfHit = false; }
			for (auto& Weak : Player->Frags)
			{
				AShieldbreakGrenade* Frag = Weak.Get();
				if (!Frag || !Frag->HasExploded()) { continue; }
				++Processed;
				bBlast = true;
				BlastAt = C.RunElapsed;
				bSelfHit = Frag->LiftedThrower() && DamagedBy(*Player.Get(), Frag);
				Weak.Reset();
			}
			if (!bBlast) { return false; }
			const bool bGrounded = C.Trainee->GetShieldbreakMovement()->IsMovingOnGround();
			if (bSelfHit && !bGrounded && C.RunElapsed - BlastAt < 0.2f && C.Trainee->GetVelocity().Z > 0.0)
			{
				bLift = true;
			}
			if (C.StepIndex == 1 && bLift) { return true; }
			if (Processed < Player->Throws || C.RunElapsed - BlastAt < 0.25f || !bGrounded) { return false; }
			const FVector Center = C.Trainee->GetActorLocation();
			const double Height = Center.Z - C.Trainee->GetSimpleCollisionHalfHeight();
			if (bLift && FMath::Abs(Height - Ledge.Location.Z) < 35.0 && Pad.IsValid() && Pad->HasEntered(C.Trainee))
			{
				Few = Thrown() == 1 ? 300 : Thrown() == 2 ? 200 : Thrown() <= 4 ? 100 : 0;
				const UShieldHealthComponent* Health = C.Trainee->GetShieldHealth();
				Vitals = FMath::RoundToInt(100.f * (Health->GetHealth() + Health->GetShield()) / (Health->GetMaxHealth() + Health->GetMaxShield()));
				return true;
			}
			if (!bLift) { C.Director.AddPenalty(TEXT("NoLaunch")); }
			const EDrillReason Reason = bLift ? EDrillReason::JumpMistimed : EDrillReason::NoLaunch;
			CheckSupply(C);
			if (!bFailed)
			{
				const int32 Left = C.Trainee->GetGrenadeCount();
				C.Director.ResetDrillPlayer();
				C.Trainee->AddGrenades(Left - C.Trainee->GetGrenadeCount());
				C.Director.RepeatFrom(0);
			}
			C.Director.ReportMiss(Reason);
			if (C.Director.GetReasonCount(Reason) >= 2)
			{
				if (const FText* Hint = C.Drill.FindFeedback(Reason)) { C.Director.SetStepMessage(*Hint); }
			}
			return false;
		}

		virtual void Score(FDrillScoreSheet& Sheet) override
		{
			Sheet.Award(TEXT("FewGrenades"), Few);
			Sheet.Award(TEXT("Vitals"), Vitals);
			Stop();
		}
	};
}

TUniquePtr<FShieldbreakDrillLogic> MakeShieldbreakCombatDrillLogic(FName DrillId)
{
	using namespace ShieldbreakCombatPrivate;
	if (DrillId == TEXT("D02")) { return MakeUnique<FStrafeDuel>(); }
	if (DrillId == TEXT("D09")) { return MakeUnique<FMeleeLesson>(); }
	if (DrillId == TEXT("D10")) { return MakeUnique<FSwapLesson>(); }
	if (DrillId == TEXT("D11")) { return MakeUnique<FPrecisionLesson>(); }
	if (DrillId == TEXT("D12")) { return MakeUnique<FCraftLesson>(); }
	if (DrillId == TEXT("D13")) { return MakeUnique<FJumpLesson>(); }
	return nullptr;
}

#undef LOCTEXT_NAMESPACE
