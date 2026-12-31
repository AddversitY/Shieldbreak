#include "Practice/ShieldbreakDrillLogicSandbox.h"

#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/ShieldbreakTeams.h"
#include "Player/ShieldbreakCharacter.h"
#include "Player/ShieldbreakMovementComponent.h"
#include "Player/ShieldbreakPlayerController.h"
#include "Player/ShieldbreakPlayerState.h"
#include "Practice/ShieldbreakDrillDirector.h"
#include "Practice/ShieldbreakDrillTarget.h"
#include "Shield/ShieldHealthComponent.h"
#include "TimerManager.h"
#include "Weapons/ShieldbreakDamageTypes.h"
#include "Weapons/ShieldbreakGrenade.h"
#include "Weapons/ShieldbreakPowerup.h"
#include "Weapons/ShieldbreakRocket.h"
#include "Weapons/ShieldbreakWeapon.h"
#include "Weapons/ShieldbreakWeaponClasses.h"
#include "Weapons/ShieldbreakWeaponPickup.h"

#define LOCTEXT_NAMESPACE "ShieldbreakDrills"

bool IsShieldbreakSandboxDrill(FName DrillId)
{
	return DrillId == TEXT("D14") || DrillId == TEXT("D15") || DrillId == TEXT("D16") || DrillId == TEXT("D17");
}

namespace ShieldbreakSandboxPrivate
{
	void StandAt(AShieldbreakCharacter& Soldier, const FDrillAnchorSet& Spot);
}

// Keep the actual Keel actors (including the Rail on the high catwalk) and their clocks intact.
// Never re-enable overlaps between attempts. D20 gets the original map set back.
void AShieldbreakDrillDirector::SetArenaPickupsAside(bool bSetAside)
{
	if (!bSetAside)
	{
		// Restoring an overlap on top of a player would silently consume a real orb. On exit,
		// step clear before enabling collision. A different drill already placed its player.
		AShieldbreakCharacter* Leaving = Drill ? GetTrainee() : nullptr;
		for (const TWeakObjectPtr<AActor>& Item : SuspendedPickups)
		{
			if (Item.IsValid())
			{
				if (Leaving && FVector::Dist(Leaving->GetActorLocation(), Item->GetActorLocation())
					<= Leaving->GetSimpleCollisionHalfHeight() + 120.f) // largest pickup trigger
				{
					FDrillAnchorSet SafeStart;
					if (ResolveAnchor(Drill->StartAnchor, SafeStart)) { ShieldbreakSandboxPrivate::StandAt(*Leaving, SafeStart); }
					Leaving = nullptr;
				}
				Item->SetActorHiddenInGame(false);
				Item->SetActorEnableCollision(true);
			}
		}
		SuspendedPickups.Reset();
		return;
	}
	if (SuspendedPickups.Num() > 0) { return; }
	ClearSandboxLoadout(); // discard equipment carried in from a different lesson

	auto Suspend = [this](AActor* Item)
	{
		if (Item->GetOwner() != this && !Item->IsHidden() && Item->GetActorEnableCollision())
		{
			SuspendedPickups.Add(Item);
			Item->SetActorEnableCollision(false);
			Item->SetActorHiddenInGame(true);
		}
	};
	for (TActorIterator<AShieldbreakWeaponPickup> It(GetWorld()); It; ++It) { Suspend(*It); }
	for (TActorIterator<AShieldbreakPowerup> It(GetWorld()); It; ++It) { Suspend(*It); }
}

namespace ShieldbreakSandboxPrivate
{
	// Drills are single player. Clear only the rounds belonging to the two participants.
	void RetireRounds(UWorld* World, const AShieldbreakCharacter* Shooter)
	{
		if (!World || !Shooter) { return; }
		for (TActorIterator<AShieldbreakRocket> It(World); It; ++It)
		{
			if (It->GetInstigator() == Shooter) { It->Destroy(); }
		}
		for (TActorIterator<AShieldbreakGrenade> It(World); It; ++It)
		{
			if (It->GetInstigator() == Shooter) { It->Destroy(); }
		}
	}
}

void AShieldbreakDrillDirector::ClearSandboxLoadout()
{
	if (AShieldbreakCharacter* Player = GetTrainee())
	{
		ShieldbreakSandboxPrivate::RetireRounds(GetWorld(), Player);
		Player->GetWorldTimerManager().ClearTimer(Player->GrenadeReleaseTimer);
		if (AShieldbreakWeapon* Weapon = Player->GetCurrentWeapon(); Weapon && Weapon->IsCharging())
		{
			Weapon->CancelCharge();
		}
		Player->SetAegisRaisedInternal(false);
		Player->Equipment = EShieldbreakEquipment::None;
		Player->AegisHealth = Player->AegisUptime = 0.f;
		Player->CamoEndServerTime = -1.f;
	}
}

// ---- Bot orders. The regular controller's tick and its default order stay untouched. ----

void AShieldbreakDrillSandboxBot::StageOrder(EDrillBotOrder NewOrder, const FVector& Goal, bool bWalkIn)
{
	// A new stage clears combat memory even when it repeats the same order.
	if (GetDrillOrder() == NewOrder) { ResetState(); }
	FDrillOrderParams Params;
	Params.Target = Goal;
	SetDrillOrder(NewOrder, Params);
	LastAttacker.Reset();
	LastAttackedTime = -100.f;
	PerceiveTimer = 0.f;
	bClosing = bWalkIn;
	const FVector Forward = FRotator(0.f, GetControlRotation().Yaw, 0.f).Vector();
	Across = FVector(-Forward.Y, Forward.X, 0.f);
	StrafeTimer = 0.f;
	if (AShieldbreakCharacter* Soldier = GetBot())
	{
		Soldier->StopFire();
		Soldier->SetSprinting(false);
		Soldier->StopCrouchOrSlide();
	}
	SetActorTickEnabled(NewOrder != EDrillBotOrder::Hold || bClosing);
}

bool AShieldbreakDrillSandboxBot::Spots(const AShieldbreakCharacter* Trainee)
{
	// Perceive owns the camo speed/range, facing, attacker memory and LOS checks. A remembered
	// target alone is not a sighting. The director samples a stationary lookout only in D17.3.
	Perceive();
	return bTargetVisible && Target.Get() == Trainee;
}

void AShieldbreakDrillSandboxBot::Tick(float DeltaSeconds)
{
	const EDrillBotOrder Order = GetDrillOrder();
	if (Order == EDrillBotOrder::Duel)
	{
		Super::Tick(DeltaSeconds);
		return;
	}
	AAIController::Tick(DeltaSeconds);
	AShieldbreakCharacter* Soldier = GetBot();
	if (!Soldier || !Soldier->IsAlive()) { return; }

	if (Order == EDrillBotOrder::StrafeOnly)
	{
		// The lane is 500 wide. Reverse before the lip with room for braking.
		const double Offset = FVector::DotProduct(Soldier->GetActorLocation() - GetDrillOrderParams().Target, Across);
		StrafeTimer -= DeltaSeconds;
		if (StrafeTimer <= 0.f || Offset * StrafeDir > 112.0)
		{
			StrafeDir = -StrafeDir;
			StrafeTimer = FMath::FRandRange(0.4f, 1.4f);
		}
		Soldier->AddMovementInput(Across * StrafeDir, 0.55f);
	}
	else if (Order == EDrillBotOrder::ContestPowerup)
	{
		// The two starts have straight paths to the orb under the bridge. Keep the objective
		// movement even on sight, otherwise normal combat strafing can prevent the contest.
		PerceiveTimer -= DeltaSeconds;
		if (PerceiveTimer <= 0.f)
		{
			PerceiveTimer = 0.15f;
			Perceive();
		}
		MoveToward(GetDrillOrderParams().Target);
		UpdateAim(DeltaSeconds);
		UpdateCombat(DeltaSeconds);
		UpdateMastery();
	}
	else if (bClosing)
	{
		APlayerController* PC = GetWorld()->GetFirstPlayerController();
		AShieldbreakCharacter* Player = PC ? Cast<AShieldbreakCharacter>(PC->GetPawn()) : nullptr;
		if (Player && Player->IsAlive())
		{
			const FVector Delta = Player->GetActorLocation() - Soldier->GetActorLocation();
			SetControlRotation(Delta.Rotation());
			if (Delta.Size2D() > 160.f) { MoveToward(Player->GetActorLocation(), 0.45f); }
			else { Soldier->Melee(); }
		}
	}
}

// ---- Input, hit and kill observations ----

void UShieldbreakDrillSandboxEvents::Attach(AShieldbreakDrillDirector& InDirector, AShieldbreakCharacter& Player)
{
	Director = &InDirector;
	Trainee = &Player;
	Player.DrillSandboxEvents = this;
	Player.OnTakeAnyDamage.AddUniqueDynamic(this, &UShieldbreakDrillSandboxEvents::TraineeHit);
	if (InDirector.GetHudState().DrillId == TEXT("D17"))
	{
		Player.GetShieldHealth()->OnOvershieldChanged.AddUniqueDynamic(this, &UShieldbreakDrillSandboxEvents::OvershieldChanged);
		Player.GetShieldHealth()->OnShieldImpact.AddUniqueDynamic(this, &UShieldbreakDrillSandboxEvents::ShieldImpact);
	}
}

void UShieldbreakDrillSandboxEvents::OvershieldChanged(float NewValue, float MaxValue)
{
	if (NewValue >= MaxValue)
	{
		bTookOvershield = true;
		bSpentInCombat = false;
	}
}

void UShieldbreakDrillSandboxEvents::ShieldImpact(float AbsorbedDamage, bool bBroken, bool bOvershield)
{
	if (bOvershield && Trainee.IsValid() && Trainee->GetShieldHealth()->GetOvershield() <= 0.f) { bSpentInCombat = true; }
}

void UShieldbreakDrillSandboxEvents::Watch(AShieldbreakCharacter* Opponent)
{
	if (AShieldbreakCharacter* Old = Watched.Get())
	{
		Old->OnTakeAnyDamage.RemoveDynamic(this, &UShieldbreakDrillSandboxEvents::OpponentHit);
		Old->GetShieldHealth()->OnDeath.RemoveDynamic(this, &UShieldbreakDrillSandboxEvents::OpponentDied);
	}
	Watched = Opponent;
	bPlayerKill = bKillWithOvershield = bRocketHit = bFullBolt = bMelee = bAssassination = false;
	if (Opponent)
	{
		Opponent->OnTakeAnyDamage.AddUniqueDynamic(this, &UShieldbreakDrillSandboxEvents::OpponentHit);
		Opponent->GetShieldHealth()->OnDeath.AddUniqueDynamic(this, &UShieldbreakDrillSandboxEvents::OpponentDied);
	}
}

void UShieldbreakDrillSandboxEvents::Detach()
{
	Watch(nullptr);
	if (AShieldbreakCharacter* Player = Trainee.Get())
	{
		// On death GetTrainee() has already gone null, but this is still the old instigator.
		if (!Player->IsAlive()) { ShieldbreakSandboxPrivate::RetireRounds(Player->GetWorld(), Player); }
		Player->OnTakeAnyDamage.RemoveDynamic(this, &UShieldbreakDrillSandboxEvents::TraineeHit);
		Player->GetShieldHealth()->OnOvershieldChanged.RemoveDynamic(this, &UShieldbreakDrillSandboxEvents::OvershieldChanged);
		Player->GetShieldHealth()->OnShieldImpact.RemoveDynamic(this, &UShieldbreakDrillSandboxEvents::ShieldImpact);
		Player->DrillSandboxEvents = nullptr;
	}
	Trainee.Reset();
	Director.Reset();
}

void UShieldbreakDrillSandboxEvents::FireWhileRaised()
{
	if (Director.IsValid() && Director->GetState() == EDrillState::Running)
	{
		Director->AddPenalty(TEXT("FiredRaised"));
	}
}

void UShieldbreakDrillSandboxEvents::TraineeHit(AActor* DamagedActor, float Damage, const UDamageType* DamageType,
	AController* InstigatedBy, AActor* DamageCauser)
{
	const AShieldbreakRocket* Rocket = Cast<AShieldbreakRocket>(DamageCauser);
	if (!Rocket || Damage <= 0.f || !Director.IsValid() || !Trainee.IsValid()) { return; }
	const FDrillHudState& Hud = Director->GetHudState();
	if (Hud.DrillId == TEXT("D14") && Rocket->GetInstigator() == Trainee.Get())
	{
		Director->ReportMiss(EDrillReason::RocketSelfHit);
		if (Hud.StepIndex != 2 || ++CloseSelfHits > 1) { Director->AddPenalty(TEXT("SelfDamage")); }
	}
	if (Hud.DrillId == TEXT("D16") && Hud.StepIndex == 2 && (Trainee->IsAegisRaised() || bRaisedAtDeath))
	{
		bTankedRocket = true;
		Director->ReportMiss(EDrillReason::TankedRocket);
	}
}

void UShieldbreakDrillSandboxEvents::OpponentHit(AActor* DamagedActor, float Damage, const UDamageType* DamageType,
	AController* InstigatedBy, AActor* DamageCauser)
{
	if (!Director.IsValid() || !Trainee.IsValid() || InstigatedBy != Director->GetTraineeController()) { return; }
	// Both grenades and rockets are Explosive. All the rifles are Ballistic. The causer identifies
	// the weapon even if the player swapped before impact. Check actual server damage for full charge.
	const AWeapon_RailLance* Rail = Cast<AWeapon_RailLance>(DamageCauser);
	bRocketHit = Cast<AShieldbreakRocket>(DamageCauser) != nullptr;
	bFullBolt = Rail && Damage >= Rail->GetStats().Damage;
	bMelee = DamageCauser == Trainee.Get() && DamageType && DamageType->IsA<UDamageType_Melee>();
	bAssassination = bMelee && Damage >= Trainee->AssassinationDamage;
}

void UShieldbreakDrillSandboxEvents::OpponentDied(AController* Killer)
{
	bPlayerKill = Director.IsValid() && Killer && Killer == Director->GetTraineeController();
	bKillWithOvershield = bPlayerKill && Trainee.IsValid() && Trainee->GetShieldHealth()->GetOvershield() > 0.f;
}

namespace ShieldbreakSandboxPrivate
{
	FVector Above(const FVector& Feet, double Height)
	{
		return Feet + FVector(0.0, 0.0, Height);
	}

	void StandAt(AShieldbreakCharacter& Soldier, const FDrillAnchorSet& Spot)
	{
		Soldier.GetShieldbreakMovement()->StopMovementImmediately();
		Soldier.SetActorLocation(Above(Spot.Location, Soldier.GetSimpleCollisionHalfHeight() + 5.0), false, nullptr, ETeleportType::TeleportPhysics);
		const FRotator Facing(0.f, Spot.Yaw, 0.f);
		Soldier.SetActorRotation(Facing);
		if (AController* Controller = Soldier.GetController()) { Controller->SetControlRotation(Facing); }
	}

	template<typename T>
	T* SpawnItem(AShieldbreakDrillDirector& Director, const FVector& Feet)
	{
		FActorSpawnParameters Params;
		Params.Owner = &Director;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		// Configure type before entering any capsule. A newly spawned power-up defaults to Overshield.
		T* Item = Director.GetWorld()->SpawnActor<T>(T::StaticClass(), Above(Feet, 500.0), FRotator::ZeroRotator, Params);
		if (Item)
		{
			Director.OwnActor(Item);
			Item->RespawnTime = 0.f; // single-use instance, no respawn timer
			Director.SetMarker(Above(Feet, 150.0));
		}
		return Item;
	}

	/** One pooled opponent slot across all phases. Only ragdolls need replacing. */
	class FSandboxLesson : public FShieldbreakDrillLogic
	{
	public:
		virtual ~FSandboxLesson() override
		{
			// A retry or abandon can skip Score while the opponent has a live projectile.
			if (Events.IsValid()) { Stop(); }
		}

		virtual bool Build(AShieldbreakDrillDirector& Director) override
		{
			Start = Director.GetCheckpoint();
			Director.SetMarker(Above(Start.Location, 150.0));
			return true;
		}

		virtual void BeginStep(const FDrillContext& C) override
		{
			if (!C.Trainee) { return; }
			if (C.StepIndex == 0)
			{
				// A player can walk during the briefing. Start everyone together at GO.
				StandAt(*C.Trainee, Start);
				C.Trainee->GetShieldHealth()->ResetForDrill();
				Observe(C);
			}
			Stage(C);
		}

		virtual bool CheckStep(const FDrillContext& C) override
		{
			if (!Events.IsValid())
			{
				Observe(C);
				Stage(C); // a fresh body at this step's checkpoint
			}
			return !bFailed && Advance(C);
		}

		virtual bool HasFailed(const FDrillContext& C) override { return bFailed; }

		virtual bool OnTraineeDied(AShieldbreakDrillDirector& Director) override
		{
			Director.AddPenalty(TEXT("Death"));
			Stop();
			return ++Deaths >= 2;
		}

	protected:
		FDrillAnchorSet Start;
		TWeakObjectPtr<AShieldbreakCharacter> Target;
		TWeakObjectPtr<AShieldbreakDrillSandboxBot> Brain;
		TWeakObjectPtr<UShieldbreakDrillSandboxEvents> Events;
		TWeakObjectPtr<AShieldbreakPowerup> Power;
		bool bFailed = false;
		int32 Deaths = 0;

		virtual void Stage(const FDrillContext& C) = 0;
		virtual bool Advance(const FDrillContext& C) = 0;

		void Observe(const FDrillContext& C)
		{
			Events = NewObject<UShieldbreakDrillSandboxEvents>(C.Trainee);
			Events->Attach(C.Director, *C.Trainee);
		}

		void Stop()
		{
			if (Events.IsValid()) { Events->Detach(); }
			Events.Reset();
			if (Brain.IsValid()) { Brain->SetActorTickEnabled(false); }
			if (Target.IsValid())
			{
				Target->StopFire();
				RetireRounds(Target->GetWorld(), Target.Get());
			}
		}

		void OfferPower(const FDrillContext& C, EShieldbreakPowerupType Kind, const FVector& Feet)
		{
			if (Power.IsValid()) { Power->Destroy(); }
			Power = SpawnItem<AShieldbreakPowerup>(C.Director, Feet);
			if (!Power.IsValid()) { bFailed = true; return; }
			Power->SetType(Kind);
			Power->SetActorLocation(Above(Feet, 70.0));
		}

		bool Ready() const { return Target.IsValid() && Target->IsAlive() && Brain.IsValid(); }

		bool PositionBot(const FDrillContext& C, const FDrillAnchorSet& Station, EDrillBotOrder Order = EDrillBotOrder::Hold)
		{
			Events->Watch(nullptr);
			if (!Ready())
			{
				if (Target.IsValid())
				{
					RetireRounds(C.Director.GetWorld(), Target.Get());
					Target->Destroy();
				}
				if (Brain.IsValid()) { Brain->Destroy(); }
				const float Height = GetDefault<AShieldbreakCharacter>()->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
				FActorSpawnParameters Params;
				Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
				Target = C.Director.GetWorld()->SpawnActor<AShieldbreakCharacter>(AShieldbreakCharacter::StaticClass(),
					Above(Station.Location, Height + 5.f), FRotator(0.f, Station.Yaw, 0.f), Params);
				if (!Target.IsValid()) { bFailed = true; return false; }
				C.Director.OwnActor(Target.Get());
				Target->AIControllerClass = AShieldbreakDrillSandboxBot::StaticClass();
				Target->SpawnDefaultController();
				Brain = Cast<AShieldbreakDrillSandboxBot>(Target->GetController());
				if (!Brain.IsValid()) { bFailed = true; return false; }
				C.Director.OwnActor(Brain.Get());
				Brain->SetSkill(1);
				AShieldbreakPlayerState* State = Brain->GetPlayerState<AShieldbreakPlayerState>();
				if (!State) { bFailed = true; return false; }
				const uint8 Team = ShieldbreakTeams::GetTeam(C.Director.GetTraineeController()) == 1 ? 0 : 1;
				State->SetTeamId(Team);
				State->SetPlayerColor(ShieldbreakTeams::GetTeamColor(Team), Team);
			}
			StandAt(*Target.Get(), Station);
			Target->GetShieldHealth()->ResetForDrill();
			Brain->StageOrder(Order, Station.Location);
			Events->Watch(Target.Get());
			return true;
		}
	};

	/** D14 and D15 issue a real weapon and observe total rounds across both slots, including reloads. */
	class FWeaponLesson : public FSandboxLesson
	{
	protected:
		TWeakObjectPtr<AShieldbreakWeaponPickup> Pickup;
		FDrillAnchorSet First, Mover, Close;
		int32 Remaining = 0;
		int32 Shots = 0;
		bool bTaken = false;

		void Offer(const FDrillContext& C, TSubclassOf<AShieldbreakWeapon> Kind)
		{
			if (Pickup.IsValid()) { Pickup->Destroy(); }
			Pickup = SpawnItem<AShieldbreakWeaponPickup>(C.Director, Start.Location);
			if (!Pickup.IsValid()) { bFailed = true; return; }
			Pickup->SetWeaponClass(Kind);
			Pickup->SetActorLocation(Above(Start.Location, 70.0));
			const FShieldbreakWeaponStats& Stats = Kind->GetDefaultObject<AShieldbreakWeapon>()->GetStats();
			Remaining = Stats.MagazineSize + Stats.MaxReserveAmmo;
			bTaken = false;
		}

		AShieldbreakWeapon* Sample(const FDrillContext& C, const FDrillAnchorSet& Station)
		{
			if (!Pickup.IsValid() || Pickup->IsAvailable()) { return nullptr; }
			for (AShieldbreakWeapon* Carried : { C.Trainee->GetCurrentWeapon(), C.Trainee->GetHolsteredWeapon() })
			{
				if (!Carried || Carried->GetClass() != Pickup->GetWeaponClass().Get()) { continue; }
				if (!bTaken)
				{
					bTaken = true;
					C.Director.SetMarker(Above(Station.Location, 225.0));
				}
				const int32 Total = Carried->GetAmmoInMagazine() + Carried->GetReserveAmmo();
				Shots += FMath::Max(0, Remaining - Total);
				Remaining = Total;
				return Carried;
			}
			return nullptr;
		}

		void AimHere(const FDrillContext& C, const FDrillAnchorSet& Station, bool bMoving)
		{
			PositionBot(C, Station, bMoving ? EDrillBotOrder::StrafeOnly : EDrillBotOrder::Hold);
			if (bTaken) { C.Director.SetMarker(Above(Station.Location, 225.0)); }
		}
	};

	class FRockets final : public FWeaponLesson
	{
		int32 FarPoints = 0, MoverPoints = 0, ClosePoints = 0;
		TArray<TWeakObjectPtr<AShieldbreakRocket>> InFlight;
		bool bReminded = false;

		virtual bool Build(AShieldbreakDrillDirector& Director) override
		{
			return FSandboxLesson::Build(Director) && Director.ResolveAnchor(TEXT("D14.Far"), First)
				&& Director.ResolveAnchor(TEXT("D14.Mover"), Mover) && Director.ResolveAnchor(TEXT("D14.Close"), Close);
		}

		virtual void Stage(const FDrillContext& C) override
		{
			Shots = 0;
			if (C.StepIndex == 0) { Offer(C, AWeapon_RocketLauncher::StaticClass()); }
			// Stage in sequence: a stray splash must not kill the next target early.
			AimHere(C, C.StepIndex == 0 ? First : C.StepIndex == 1 ? Mover : Close, C.StepIndex == 1);
		}

		virtual bool Advance(const FDrillContext& C) override
		{
			const FDrillAnchorSet& Station = C.StepIndex == 0 ? First : C.StepIndex == 1 ? Mover : Close;
			const int32 Before = Shots;
			Sample(C, Station);
			if (bTaken && Events->bPlayerKill && Events->bRocketHit)
			{
				if (C.StepIndex == 0) { FarPoints = 100; }
				if (C.StepIndex == 1) { MoverPoints = Shots <= 2 ? 150 : Shots == 3 ? 75 : 0; }
				if (C.StepIndex == 2) { ClosePoints = Events->CloseSelfHits == 0 ? 150 : 50; }
				return true;
			}
			// Look up projectiles only when a round leaves the launcher. Retain up to six weak
			// references so neither the hint nor the failure can beat a live round to the target.
			if (Before != Shots)
			{
				for (TActorIterator<AShieldbreakRocket> It(C.Director.GetWorld()); It; ++It)
				{
					if (It->GetInstigator() == C.Trainee) { InFlight.AddUnique(*It); }
				}
			}
			bool bFlying = false;
			for (const TWeakObjectPtr<AShieldbreakRocket>& Rocket : InFlight)
			{
				bFlying |= Rocket.IsValid() && Rocket->GetActorEnableCollision();
			}
			if (bTaken && Remaining == 0 && !bFlying)
			{
				bFailed = true;
				return false;
			}
			if (!Ready() || Target->GetActorLocation().Z < Station.Location.Z)
			{
				AimHere(C, Station, C.StepIndex == 1);
			}
			if (C.StepIndex == 1 && !bReminded && Shots >= 2 && !bFlying)
			{
				// There is no direct-hit flag for rockets. Remind the player about leading without
				// attributing a missed splash to a body hit.
				bReminded = true;
				if (const FText* Hint = C.Drill.FindFeedback(EDrillReason::DirectHitHabit)) { C.Director.SetStepMessage(*Hint); }
			}
			return false;
		}

		virtual bool OnTraineeDied(AShieldbreakDrillDirector& Director) override { return true; }

		virtual void Score(FDrillScoreSheet& Sheet) override
		{
			Sheet.Award(TEXT("Far"), FarPoints);
			Sheet.Award(TEXT("Mover"), MoverPoints);
			Sheet.Award(TEXT("Close"), ClosePoints);
			Stop();
		}
	};

	class FRailLance final : public FWeaponLesson
	{
		int32 FirstPoints = 0, MoverPoints = 0;
		bool bOfferedRefill = false;
		bool bRefilled = false;
		bool bFirstKill = false;
		bool bTapped = false;
		bool bRespawning = false;
		float FinishBy = 0.f;

		virtual bool Build(AShieldbreakDrillDirector& Director) override
		{
			return FSandboxLesson::Build(Director) && Director.ResolveAnchor(TEXT("D15.First"), First)
				&& Director.ResolveAnchor(TEXT("D15.Mover"), Mover);
		}

		virtual void Stage(const FDrillContext& C) override
		{
			if (bRespawning)
			{
				bRespawning = false;
				// Death destroys inventory. An untaken pickup remains available, while a lost
				// carried gun leaves no usable bolts and costs the same single refill.
				if (Pickup.IsValid() && !Pickup->IsAvailable() && !bTapped) { Refill(C, nullptr); }
				AimHere(C, C.StepIndex == 2 ? Mover : First, C.StepIndex == 2);
				return;
			}
			if (C.StepIndex == 0)
			{
				Offer(C, AWeapon_RailLance::StaticClass());
				AimHere(C, First, false);
			}
			// Charge and release belong to one shot, even if both happened between samples.
			if (C.StepIndex >= 2)
			{
				Shots = 0;
				AimHere(C, C.StepIndex == 2 ? Mover : First, C.StepIndex == 2);
			}
		}

		void Refill(const FDrillContext& C, AShieldbreakWeapon* Empty)
		{
			if (bOfferedRefill) { bFailed = true; return; }
			// Rail has no reserve. Both overlap and TryGiveTo reject duplicates, even empty ones.
			// Replace just the spent slot, including when the player holstered it on release.
			if (Empty)
			{
				C.Trainee->EquipWeapon(Empty);
				AShieldbreakWeapon* Other = C.Trainee->GetHolsteredWeapon();
				C.Trainee->GiveWeapon(Other && Other->IsA<AWeapon_BattleRifle>() ? AWeapon_Sidearm::StaticClass() : AWeapon_BattleRifle::StaticClass());
			}
			bOfferedRefill = true;
			Offer(C, AWeapon_RailLance::StaticClass());
			C.Director.SetStepMessage(LOCTEXT("D15RefillReady", "Out of charges. Pick up the last Rail Lance at the start."), true);
		}

		virtual bool Advance(const FDrillContext& C) override
		{
			if (bTapped) { return !Ready() || C.RunElapsed >= FinishBy; }
			if (C.StepIndex == 1 && bFirstKill) { return true; }

			const bool bMover = C.StepIndex == 2;
			const bool bExperiment = C.StepIndex == 3;
			const FDrillAnchorSet& Station = bMover ? Mover : First;
			const int32 Before = Shots;
			AShieldbreakWeapon* Rail = Sample(C, Station);
			if (Rail && bOfferedRefill && !bRefilled)
			{
				bRefilled = true;
				C.Director.AddPenalty(TEXT("Refill"));
				C.Director.SetStepMessage(FText::GetEmpty(), true);
			}
			const bool bFired = Shots > Before;
			const bool bFullKill = Events->bPlayerKill && Events->bFullBolt;
			const float Fraction = Events->ReleaseFraction;
			// Match ServerFireShot's timing allowance on misses. A hit uses the actual damage.
			if (bFired && Fraction >= 0.f && Fraction + 0.1f < 1.f && !bFullKill)
			{
				if (bExperiment)
				{
					// The tap itself is required. A finish, if we still have a bolt, is optional.
					bTapped = true;
					// Leave time to see the surviving target even on the final charge.
					FinishBy = C.RunElapsed + (Remaining > 0 ? 3.f : 1.5f);
					C.Director.SetStepMessage(Remaining > 0
						? LOCTEXT("D15Finish", "That's the difference. Try a full charge to finish it.")
						: LOCTEXT("D15LastTap", "A tap does just a third of the damage. A full charge takes 0.8 seconds."));
					return false;
				}
				C.Director.AddPenalty(TEXT("EarlyRelease"));
				C.Director.ReportMiss(EDrillReason::EarlyRelease, FText::AsNumber(FMath::RoundToInt(Fraction * 100.f)));
			}
			if (Rail && bFullKill && !bExperiment)
			{
				if (bMover) { MoverPoints = Shots == 1 ? 200 : Shots == 2 ? 100 : 0; }
				else
				{
					bFirstKill = true;
					FirstPoints = Shots == 1 ? 150 : 0;
				}
				return true;
			}
			if (!Ready() || Target->GetActorLocation().Z < Station.Location.Z) { AimHere(C, Station, bMover); }
			if (!Rail) { return false; }
			if (Remaining == 0)
			{
				Refill(C, Rail);
				return false;
			}
			return C.StepIndex == 0 && Rail->GetChargeFraction() >= 1.f;
		}

		virtual bool OnTraineeDied(AShieldbreakDrillDirector& Director) override
		{
			Director.AddPenalty(TEXT("Death"));
			Stop();
			bRespawning = true;
			return false;
		}

		virtual void Score(FDrillScoreSheet& Sheet) override
		{
			Sheet.Award(TEXT("First"), FirstPoints);
			Sheet.Award(TEXT("Mover"), MoverPoints);
			Sheet.Award(TEXT("NoRefill"), bTapped && !bRefilled ? 50 : 0);
			if (bFailed && !bTapped) { Sheet.Notes.Add(FDrillResultLine(TEXT("Out of charges"), TEXT("Save one for the tap"))); }
			Stop();
		}
	};

	class FAegis final : public FSandboxLesson
	{
		FDrillAnchorSet Shooter, Zone;
		TWeakObjectPtr<AShieldbreakDrillGate> Gate;
		float NextAttack = 0.f;
		bool bRaised = false;
		bool bTanked = false;
		int32 Bullets = 0, Rockets = 0, Melee = 0;

		virtual bool Build(AShieldbreakDrillDirector& Director) override
		{
			if (!FSandboxLesson::Build(Director) || !Director.ResolveAnchor(TEXT("D16.Zone"), Zone)
				|| !Director.ResolveAnchor(TEXT("D16.Shooter"), Shooter)) { return false; }
			Gate = Director.PlaceGate(Zone);
			return Gate.IsValid();
		}

		void OfferBarrier(const FDrillContext& C)
		{
			const FVector PickupFeet = Start.Location + FRotator(0.f, Start.Yaw, 0.f).Vector() * 225.f;
			OfferPower(C, EShieldbreakPowerupType::Aegis, PickupFeet);
			Gate->SetGateState(EDrillGateState::Upcoming);
			bRaised = false;
		}

		void StartRun(const FDrillContext& C)
		{
			if (!PositionBot(C, Shooter)) { return; }
			Target->GiveWeapon(C.StepIndex == 1 ? AWeapon_BattleRifle::StaticClass() : AWeapon_RocketLauncher::StaticClass());
			Gate->SetGateState(EDrillGateState::Active);
			C.Director.SetMarker(Gate->GetMarkerLocation());
			NextAttack = C.RunElapsed + 0.45f;
		}

		virtual void Stage(const FDrillContext& C) override
		{
			if (C.StepIndex == 0 || (C.StepIndex == 1 && C.Trainee->GetEquipment() != EShieldbreakEquipment::Aegis))
			{
				OfferBarrier(C);
				if (C.StepIndex == 1) { C.Director.SetStepMessage(LOCTEXT("D16Recover", "Walk over the fresh Aegis and try again.")); }
				return;
			}
			if (C.StepIndex == 3)
			{
				Gate->SetGateState(EDrillGateState::Hidden);
				C.Director.ClearMarker();
				C.Director.SetCheckpoint(Zone);
				if (Ready()) { RetireRounds(C.Director.GetWorld(), Target.Get()); }
				if (PositionBot(C, Shooter))
				{
					Brain->StageOrder(EDrillBotOrder::Hold, Shooter.Location, true);
				}
				return;
			}
			if (C.StepIndex == 2)
			{
				// Same zone, a fresh run from the start. Keep any remaining barrier for the contrast.
				StandAt(*C.Trainee, Start);
				C.Trainee->GetShieldHealth()->ResetForDrill();
			}
			StartRun(C);
		}

		void Pressure(const FDrillContext& C)
		{
			if (!Ready()) { StartRun(C); return; }
			Target->StopFire(); // commits just one burst or semi-auto round
			AShieldbreakWeapon* Weapon = Target->GetCurrentWeapon();
			if (!Weapon || Weapon->IsReloading()) { return; }
			if (!Weapon->HasAmmo())
			{
				if (Weapon->CanReload()) { Weapon->StartReload(); }
				else { StartRun(C); }
				return;
			}
			if (C.RunElapsed < NextAttack) { return; }
			FVector AimPoint = C.Trainee->GetActorLocation();
			if (C.StepIndex == 2)
			{
				// Shoot at the floor to one side. Moving out of the splash is safe. No damage scale,
				// no projectile interception by the barrier, and no tracking after launch.
				const FVector Forward = FRotator(0.f, Start.Yaw, 0.f).Vector();
				// Keep the aim point on the floor strip between the two rows of cover.
				// The rocket's 10 uu collision sphere hits before the projected ground point.
				AimPoint += FVector(Forward.Y, -Forward.X, 0.f) * 110.f - Forward * 530.f;
				AimPoint.Z -= C.Trainee->GetSimpleCollisionHalfHeight();
			}
			Brain->SetControlRotation((AimPoint - Target->GetAimOrigin()).Rotation());
			Target->StartFire();
			const float BurstDelay = C.Trainee->GetShieldHealth()->GetShield() > 0.f ? 1.9f : 2.4f;
			NextAttack = C.RunElapsed + (C.StepIndex == 2 ? 3.f : BurstDelay);
		}

		virtual bool Advance(const FDrillContext& C) override
		{
			const bool bEquipped = C.Trainee->GetEquipment() == EShieldbreakEquipment::Aegis
				&& C.Trainee->GetAegisHealthFraction() > 0.f && C.Trainee->GetAegisUptimeFraction() > 0.f;
			if (C.StepIndex == 0) { return bEquipped && Power.IsValid() && !Power->IsAvailable(); }
			if (C.StepIndex == 3)
			{
				if (Events->bPlayerKill) { Melee = 100; return true; }
				if (!Ready()) { Stage(C); }
				return false;
			}
			if (C.StepIndex == 1)
			{
				if (Gate->GetGateState() != EDrillGateState::Active)
				{
					if (bEquipped)
					{
						C.Director.SetStepMessage(FText::GetEmpty(), true);
						StartRun(C);
					}
					return false;
				}
				if (!bEquipped)
				{
					C.Director.ReportMiss(EDrillReason::BarrierDrained);
					C.Director.SetStepMessage(LOCTEXT("D16Fresh", "Barrier spent. Walk over a fresh Aegis and try the run again."));
					if (Ready()) { Target->StopFire(); }
					StandAt(*C.Trainee, Start);
					OfferBarrier(C);
					return false;
				}
				bRaised |= C.Trainee->IsAegisRaised() || C.Trainee->GetAegisUptimeFraction() < 1.f;
				if (Gate->HasEntered(C.Trainee))
				{
					if (bRaised && C.Trainee->GetShieldHealth()->GetShield() > 0.f)
					{
						Bullets = C.Trainee->GetAegisHealthFraction() >= 0.5f ? 150 : 75;
						return true;
					}
					Gate->SetGateState(EDrillGateState::Active); // a stale entry cannot qualify later
				}
			}
			else if (Gate->HasEntered(C.Trainee))
			{
				Rockets = bTanked || Events->bTankedRocket ? 0 : 150;
				return true;
			}
			Pressure(C);
			return false;
		}

		virtual bool OnTraineeDied(AShieldbreakDrillDirector& Director) override
		{
			bTanked |= Events.IsValid() && Events->bTankedRocket;
			return FSandboxLesson::OnTraineeDied(Director);
		}

		virtual void Score(FDrillScoreSheet& Sheet) override
		{
			Sheet.Award(TEXT("Bullets"), Bullets);
			Sheet.Award(TEXT("Rockets"), Rockets);
			Sheet.Award(TEXT("Melee"), Melee);
			Stop();
		}
	};

	class FPowerControl final : public FSandboxLesson
	{
		FDrillAnchorSet ContestStart, Orb, Camo, Guard, Behind;
		TWeakObjectPtr<AShieldbreakDrillGate> Gate;
		float RematchAt = -1.f;
		bool bLostRace = false;
		bool bSpotted = false;
		bool bSeeking = false;
		bool bDepleted = false;
		int32 Contest = 0, Push = 0, Unseen = 0, Assassination = 0;

		virtual bool Build(AShieldbreakDrillDirector& Director) override
		{
			if (!FSandboxLesson::Build(Director) || !Director.ResolveAnchor(TEXT("D17.Bot"), ContestStart)
				|| !Director.ResolveAnchor(TEXT("D17.Overshield"), Orb) || !Director.ResolveAnchor(TEXT("D17.Camo"), Camo)
				|| !Director.ResolveAnchor(TEXT("D17.Guard"), Guard) || !Director.ResolveAnchor(TEXT("D17.Behind"), Behind)) { return false; }
			Director.SetMarker(Above(Orb.Location, 150.0));
			return true;
		}

		void Race(const FDrillContext& C)
		{
			RematchAt = -1.f;
			StandAt(*C.Trainee, Start);
			C.Trainee->GetShieldHealth()->ResetForDrill();
			if (!PositionBot(C, ContestStart)) { return; }
			Events->bTookOvershield = false;
			OfferPower(C, EShieldbreakPowerupType::Overshield, Orb.Location);
			Brain->StageOrder(EDrillBotOrder::ContestPowerup, Orb.Location);
		}

		void HideAndSeek(const FDrillContext& C)
		{
			bSeeking = false;
			C.Director.SetCheckpoint(Camo);
			if (!PositionBot(C, Guard)) { return; }
			Gate->SetGateState(EDrillGateState::Hidden);
			OfferPower(C, EShieldbreakPowerupType::ActiveCamo, Camo.Location);
		}

		virtual void Stage(const FDrillContext& C) override
		{
			switch (C.StepIndex)
			{
			case 0:
				Race(C);
				break;
			case 1:
				C.Director.ClearMarker();
				// Start the duel fresh even if the racing bot survived right beside the orb.
				PositionBot(C, ContestStart, EDrillBotOrder::Duel);
				break;
			case 2:
				if (!Gate.IsValid()) { Gate = C.Director.PlaceGate(Behind); }
				if (!Gate.IsValid()) { bFailed = true; return; }
				HideAndSeek(C);
				break;
			case 3:
				// Inside 400 the normal bot can see in every direction. The unseen check ended
				// outside that radius. Hold its facing for the actual D09 assassination.
				Gate->SetGateState(EDrillGateState::Hidden);
				C.Director.SetCheckpoint(Behind);
				C.Director.SetMarker(Above(Guard.Location, 225.0));
				PositionBot(C, Guard);
				break;
			}
		}

		bool ContestPowerup(const FDrillContext& C)
		{
			if (RematchAt >= 0.f)
			{
				if (C.RunElapsed >= RematchAt)
				{
					C.Director.SetStepMessage(FText::GetEmpty());
					Race(C);
				}
				return false;
			}
			if (Power.IsValid() && !Power->IsAvailable())
			{
				// A missing orb is not evidence that the player took it. A Vent is not a pickup.
				if (Events->bTookOvershield)
				{
					Contest = bLostRace ? 0 : 100;
					return true;
				}
				bLostRace = true;
				if (Ready()) { Brain->StageOrder(EDrillBotOrder::Hold, Orb.Location); }
				C.Director.SetStepMessage(LOCTEXT("D17Rematch", "The bot got there first. Sprint straight to the orb on the restart."));
				RematchAt = C.RunElapsed + 1.8f;
			}
			else if (!Ready() && PositionBot(C, ContestStart))
			{
				Brain->StageOrder(EDrillBotOrder::ContestPowerup, Orb.Location);
			}
			return false;
		}

		bool Sneak(const FDrillContext& C)
		{
			// A pulse or a grenade can shove even a stationary bot away from its post.
			if (!Ready() || (Target->GetActorLocation() - Guard.Location).Size2D() > 75.f)
			{
				PositionBot(C, Guard);
				return false;
			}
			if (!C.Trainee->IsCamouflaged())
			{
				if (bSeeking)
				{
					C.Director.SetStepMessage(LOCTEXT("D17Expired", "Camo ran out. Take the fresh one and try again."));
					HideAndSeek(C);
				}
				return false;
			}
			if (!bSeeking)
			{
				if (!Power.IsValid() || Power->IsAvailable()) { return false; }
				bSeeking = true;
				Gate->SetGateState(EDrillGateState::Active);
				C.Director.SetMarker(Gate->GetMarkerLocation());
				C.Director.SetStepMessage(LOCTEXT("D17GoBehind", "Reach the amber gate behind the bot. Stay out of its sight."));
			}
			if (Brain->Spots(C.Trainee))
			{
				if (!bSpotted)
				{
					bSpotted = true;
					C.Director.ReportMiss(EDrillReason::CamoSpotted);
					C.Director.SetStepMessage(LOCTEXT("D17SpottedAgain", "Spotted. Take Camo again and circle behind it. Freeze to vanish at a distance."));
					C.Trainee->GrantCamo(0.f);
					HideAndSeek(C);
				}
				else
				{
					// Only the first sighting sends them back. Let them break sight and recover.
					Gate->SetGateState(EDrillGateState::Active);
				}
				return false;
			}
			if (!Gate->HasEntered(C.Trainee)) { return false; }
			Unseen = bSpotted ? 50 : 150;
			return true;
		}

		virtual bool Advance(const FDrillContext& C) override
		{
			switch (C.StepIndex)
			{
			case 0: return ContestPowerup(C);
			case 1:
				if (Events->bPlayerKill)
				{
					// Use the shield at the kill, even if the last sliver decays before this tick.
					Push = Events->bKillWithOvershield && !bDepleted ? 100 : 0;
					return true;
				}
				if (!bDepleted && C.Trainee->GetShieldHealth()->GetOvershield() <= 0.f)
				{
					bDepleted = true;
					if (Events->bTookOvershield && !Events->bSpentInCombat)
					{
						C.Director.NoteReason(EDrillReason::OvershieldWasted);
					}
				}
				if (!Ready()) { Stage(C); }
				break;
			case 2: return Sneak(C);
			case 3:
				if (Events->bPlayerKill && Events->bAssassination)
				{
					Assassination = 50;
					return true;
				}
				if (!Ready() || Events->bMelee)
				{
					PositionBot(C, Guard);
					C.Director.SetStepMessage(LOCTEXT("D17BehindOnly", "Line up behind its back. One melee from there."));
				}
				break;
			}
			return false;
		}

		virtual void Score(FDrillScoreSheet& Sheet) override
		{
			Sheet.Award(TEXT("Contest"), Contest);
			Sheet.Award(TEXT("Push"), Push);
			Sheet.Award(TEXT("Unseen"), Unseen);
			Sheet.Award(TEXT("Assassination"), Assassination);
			Stop();
		}
	};
}

TUniquePtr<FShieldbreakDrillLogic> MakeShieldbreakSandboxDrillLogic(FName DrillId)
{
	using namespace ShieldbreakSandboxPrivate;
	if (DrillId == TEXT("D14")) { return MakeUnique<FRockets>(); }
	if (DrillId == TEXT("D15")) { return MakeUnique<FRailLance>(); }
	if (DrillId == TEXT("D16")) { return MakeUnique<FAegis>(); }
	if (DrillId == TEXT("D17")) { return MakeUnique<FPowerControl>(); }
	return nullptr;
}

#undef LOCTEXT_NAMESPACE
