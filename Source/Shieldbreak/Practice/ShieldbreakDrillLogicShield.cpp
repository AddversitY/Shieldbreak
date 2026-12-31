#include "Practice/ShieldbreakDrillLogicShield.h"

#include "AI/ShieldbreakBotController.h"
#include "Audio/ShieldbreakSFX.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "Game/ShieldbreakTeams.h"
#include "Player/ShieldbreakCharacter.h"
#include "Player/ShieldbreakMovementComponent.h"
#include "Player/ShieldbreakPlayerController.h"
#include "Player/ShieldbreakPlayerState.h"
#include "Practice/ShieldbreakDrillDirector.h"
#include "Shield/ShieldHealthComponent.h"
#include "Shield/ShieldTuningData.h"
#include "Visuals/ShieldbreakImpactFX.h"
#include "Weapons/ShieldbreakDamageTypes.h"
#include "Weapons/ShieldbreakWeapon.h"
#include "Weapons/ShieldbreakWeaponClasses.h"

#define LOCTEXT_NAMESPACE "ShieldbreakDrills"

namespace ShieldbreakDrillShieldPrivate
{
	constexpr float LatePressLimit = 0.6f;
	constexpr float FeedbackSeconds = 1.6f;

	FText OneDecimal(float Value)
	{
		static const FNumberFormattingOptions Format = FNumberFormattingOptions().SetMinimumFractionalDigits(1).SetMaximumFractionalDigits(1);
		return FText::AsNumber(Value, &Format);
	}

	FText Percent(float Fraction)
	{
		return FText::AsNumber(FMath::RoundToInt(Fraction * 100.f));
	}
}

// ---- Input and damage observations. Only subscribe to the signals this lesson needs. ----

void UShieldbreakDrillShieldEvents::Attach(AShieldbreakDrillDirector& InDirector, AShieldbreakCharacter& InTrainee)
{
	Director = &InDirector;
	Trainee = &InTrainee;
	InTrainee.DrillShieldEvents = this;
	UShieldHealthComponent* Shield = InTrainee.GetShieldHealth();
	const FName Id = InDirector.GetHudState().DrillId;
	if (Id == TEXT("D07"))
	{
		Shield->OnRechargeStarted.AddUniqueDynamic(this, &UShieldbreakDrillShieldEvents::RechargeBegan);
		Shield->OnVentResult.AddUniqueDynamic(this, &UShieldbreakDrillShieldEvents::VentResult);
		return;
	}
	Shield->OnShieldBroken.AddUniqueDynamic(this, &UShieldbreakDrillShieldEvents::ShieldBroke);
	if (Id == TEXT("D06"))
	{
		Shield->OnShieldChanged.AddUniqueDynamic(this, &UShieldbreakDrillShieldEvents::ShieldChanged);
		InTrainee.OnTakeAnyDamage.AddUniqueDynamic(this, &UShieldbreakDrillShieldEvents::TraineeDamaged);
	}
	else
	{
		Shield->OnBreakPulse.AddUniqueDynamic(this, &UShieldbreakDrillShieldEvents::PulseFired);
	}
}

void UShieldbreakDrillShieldEvents::WatchPartner(AShieldbreakCharacter* NewPartner)
{
	if (AShieldbreakCharacter* Old = Partner.Get())
	{
		Old->GetShieldHealth()->OnDeath.RemoveDynamic(this, &UShieldbreakDrillShieldEvents::PartnerDied);
		Old->GetShieldHealth()->OnShieldImpact.RemoveDynamic(this, &UShieldbreakDrillShieldEvents::PartnerImpact);
		Old->OnTakeAnyDamage.RemoveDynamic(this, &UShieldbreakDrillShieldEvents::PartnerDamaged);
	}
	Partner = NewPartner;
	if (NewPartner && Director.IsValid())
	{
		if (Director->GetHudState().DrillId == TEXT("D06"))
		{
			NewPartner->GetShieldHealth()->OnDeath.AddUniqueDynamic(this, &UShieldbreakDrillShieldEvents::PartnerDied);
		}
		else
		{
			NewPartner->GetShieldHealth()->OnShieldImpact.AddUniqueDynamic(this, &UShieldbreakDrillShieldEvents::PartnerImpact);
			NewPartner->OnTakeAnyDamage.AddUniqueDynamic(this, &UShieldbreakDrillShieldEvents::PartnerDamaged);
		}
	}
}

void UShieldbreakDrillShieldEvents::Detach()
{
	WatchPartner(nullptr);
	if (AShieldbreakCharacter* Pawn = Trainee.Get())
	{
		UShieldHealthComponent* Shield = Pawn->GetShieldHealth();
		Shield->OnShieldBroken.RemoveDynamic(this, &UShieldbreakDrillShieldEvents::ShieldBroke);
		Shield->OnShieldChanged.RemoveDynamic(this, &UShieldbreakDrillShieldEvents::ShieldChanged);
		Shield->OnRechargeStarted.RemoveDynamic(this, &UShieldbreakDrillShieldEvents::RechargeBegan);
		Shield->OnVentResult.RemoveDynamic(this, &UShieldbreakDrillShieldEvents::VentResult);
		Shield->OnBreakPulse.RemoveDynamic(this, &UShieldbreakDrillShieldEvents::PulseFired);
		Pawn->OnTakeAnyDamage.RemoveDynamic(this, &UShieldbreakDrillShieldEvents::TraineeDamaged);
		Pawn->DrillShieldEvents = nullptr;
	}
	Trainee.Reset();
	Director.Reset();
}

float UShieldbreakDrillShieldEvents::Now() const
{
	return Trainee.IsValid() ? static_cast<float>(Trainee->GetWorld()->GetTimeSeconds()) : -1.f;
}

void UShieldbreakDrillShieldEvents::ShieldBroke()
{
	if (BreakAt < 0.f)
	{
		BreakAt = Now();
		bPartnerImpact = false;
		if (Partner.IsValid())
		{
			Partner->StopFire();
			AShieldbreakBotController* Bot = Cast<AShieldbreakBotController>(Partner->GetController());
			if (Bot && Bot->GetDrillOrder() == EDrillBotOrder::ScriptedPressure)
			{
				Bot->SetDrillOrder(EDrillBotOrder::Hold, FDrillOrderParams());
			}
		}
	}
}

void UShieldbreakDrillShieldEvents::ShieldChanged(float NewValue, float MaxValue)
{
	if (BreakAt >= 0.f && FullAt < 0.f && NewValue >= MaxValue)
	{
		FullAt = Now();
	}
}

void UShieldbreakDrillShieldEvents::TraineeDamaged(AActor* DamagedActor, float Damage, const UDamageType* DamageType,
	AController* InstigatedBy, AActor* DamageCauser)
{
	// A single hit may reduce both bars. Count it just once. The shot that broke the shield was in step one.
	if (Director.IsValid() && Director->GetHudState().StepIndex > 0 && BreakAt >= 0.f && FullAt < 0.f && Damage > 0.f && Trainee.IsValid())
	{
		ExposedDamage += Damage;
		Director->AddPenalty(TEXT("Peek"));
		Director->ReportMiss(EDrillReason::PeekedEarly, ShieldbreakDrillShieldPrivate::OneDecimal(Now() - BreakAt),
			ShieldbreakDrillShieldPrivate::OneDecimal(Trainee->GetShieldHealth()->GetTuningData()->RechargeDelay));
	}
}

void UShieldbreakDrillShieldEvents::PartnerDied(AController* Killer)
{
	if (Director.IsValid() && Trainee.IsValid() && Killer == Director->GetTraineeController() && Director->GetHudState().StepIndex == 3)
	{
		const UShieldHealthComponent* Shield = Trainee->GetShieldHealth();
		KillAt = Now();
		bFullShieldKill = Shield->GetShield() >= Shield->GetMaxShield();
	}
}

void UShieldbreakDrillShieldEvents::RechargeBegan()
{
	bSweepStarted = true;
}

void UShieldbreakDrillShieldEvents::OnVentPress(float Marker)
{
	if (Director.IsValid() && Director->GetHudState().DrillId == TEXT("D07"))
	{
		if (Marker < 0.f)
		{
			Director->ReportMiss(EDrillReason::VentWrongTime);
		}
		else
		{
			VentMarker = Marker;
		}
	}
}

void UShieldbreakDrillShieldEvents::VentResult(bool bSuccess)
{
	bVentResolved = true;
	bVented = bSuccess;
}

void UShieldbreakDrillShieldEvents::OnMeleePress()
{
	if (!Trainee.IsValid() || !Director.IsValid() || Director->GetHudState().DrillId != TEXT("D08") || PulseDelay >= 0.f)
	{
		return;
	}
	PressAt = Now();
	bPartnerImpact = false;
	const float Delay = PressAt - BreakAt;
	if (BreakAt >= 0.f && LateDelay < 0.f && Delay > Trainee->GetShieldHealth()->GetTuningData()->BreakPulseWindow
		&& Delay <= ShieldbreakDrillShieldPrivate::LatePressLimit)
	{
		LateDelay = Delay;
	}
}

void UShieldbreakDrillShieldEvents::PartnerImpact(float AbsorbedDamage, bool bBroken, bool bOvershield)
{
	bPartnerImpact = AbsorbedDamage > 0.f;
}

void UShieldbreakDrillShieldEvents::PulseFired()
{
	// DoBreakPulse applies shield-only damage synchronously BEFORE OnBreakPulse, and ordinary melee follows
	// it. A buffered press uses the same sequence starting at ShieldBroke. Neither earlier nor later hits count.
	if (BreakAt >= 0.f && PressAt >= 0.f && PulseDelay < 0.f)
	{
		PulseDelay = FMath::Abs(PressAt - BreakAt);
		bPulseHit = bPartnerImpact;
		bOutOfReach = Trainee.IsValid() && Partner.IsValid() && FVector::Dist(Trainee->GetActorLocation(), Partner->GetActorLocation())
			> Trainee->GetShieldHealth()->GetTuningData()->BreakPulseRadius;
	}
}

void UShieldbreakDrillShieldEvents::PartnerDamaged(AActor* DamagedActor, float Damage, const UDamageType* DamageType,
	AController* InstigatedBy, AActor* DamageCauser)
{
	if (BreakAt >= 0.f && PulseDelay < 0.f && Now() > BreakAt && Damage > 0.f && DamageType && DamageType->IsA<UDamageType_Melee>()
		&& Director.IsValid() && InstigatedBy == Director->GetTraineeController())
	{
		bLateMeleeHit = true;
	}
}

namespace ShieldbreakDrillShieldPrivate
{
	/** One slot per lesson. Keep a living partner across all repetitions. Death detaches the controller,
	 *  destroys the inventory and ragdolls the pawn, so only a dead partner needs replacing. */
	struct FPartner
	{
		FDrillAnchorSet Station;
		TWeakObjectPtr<AShieldbreakCharacter> Pawn;
		TWeakObjectPtr<AShieldbreakBotController> Bot;

		bool IsReady() const { return Pawn.IsValid() && Pawn->IsAlive() && Bot.IsValid(); }

		void Place(const FVector& Feet) const
		{
			Pawn->GetShieldbreakMovement()->StopMovementImmediately();
			Pawn->SetActorLocation(Feet + FVector(0.0, 0.0, Pawn->GetSimpleCollisionHalfHeight() + 5.0), false, nullptr, ETeleportType::TeleportPhysics);
		}

		bool Stage(AShieldbreakDrillDirector& Director, EDrillBotOrder Order = EDrillBotOrder::Hold)
		{
			if (!IsReady())
			{
				if (Pawn.IsValid()) { Pawn->Destroy(); }
				if (Bot.IsValid()) { Bot->Destroy(); }
				const float HalfHeight = GetDefault<AShieldbreakCharacter>()->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
				FActorSpawnParameters Params;
				Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
				Pawn = Director.GetWorld()->SpawnActor<AShieldbreakCharacter>(AShieldbreakCharacter::StaticClass(),
					Station.Location + FVector(0.0, 0.0, HalfHeight + 5.0), FRotator(0.f, Station.Yaw, 0.f), Params);
				if (!Pawn.IsValid()) { return false; }
				Director.OwnActor(Pawn.Get());
				Pawn->AIControllerClass = AShieldbreakBotController::StaticClass();
				Pawn->SpawnDefaultController();
				Bot = Cast<AShieldbreakBotController>(Pawn->GetController());
				if (!Bot.IsValid()) { return false; }
				Director.OwnActor(Bot.Get());
				// Same frozen AI as SpawnTeamDummy. The director alone commands aim and fire, never chase or mastery.
				Bot->SetActorTickEnabled(false);
				Bot->SetSkill(1);
				Pawn->EquipWeapon(Pawn->GetHolsteredWeapon());
			}
			AShieldbreakPlayerState* State = Bot->GetPlayerState<AShieldbreakPlayerState>();
			if (!State || !Pawn->GetCurrentWeapon() || !Pawn->GetCurrentWeapon()->IsA<AWeapon_Sidearm>()) { return false; }
			const uint8 Team = ShieldbreakTeams::GetTeam(Director.GetTraineeController()) == 1 ? 0 : 1;
			State->SetTeamId(Team);
			State->SetPlayerColor(ShieldbreakTeams::GetTeamColor(Team), Team);
			Bot->SetDrillOrder(Order, FDrillOrderParams());
			Pawn->StopFire();
			Pawn->GetShieldHealth()->ResetForDrill();
			Place(Station.Location);
			return true;
		}

		/** Match the production bot's two visibility rays. Prefer a body shot for controlled pressure. */
		bool AimAt(AShieldbreakCharacter* Trainee) const
		{
			const FVector Eye = Pawn->GetAimOrigin();
			const FVector Body = Trainee->GetActorLocation() + FVector(0.f, 0.f, 20.f);
			const FVector Head = Trainee->GetHeadMesh() ? Trainee->GetHeadMesh()->GetComponentLocation() : Trainee->GetAimOrigin();
			FCollisionQueryParams Params(SCENE_QUERY_STAT(ShieldbreakDrillPressureSight), false, Pawn.Get());
			Params.AddIgnoredActor(Trainee);
			FHitResult Hit;
			for (const FVector& Point : { Body, Head })
			{
				if (!Pawn->GetWorld()->LineTraceSingleByChannel(Hit, Eye, Point, ECC_Visibility, Params))
				{
					const FRotator Aim = (Point - Eye).Rotation();
					Bot->SetControlRotation(Aim);
					Pawn->SetActorRotation(FRotator(0.f, Aim.Yaw, 0.f));
					return true;
				}
			}
			return false;
		}
	};

	class FShieldLesson : public FShieldbreakDrillLogic
	{
	public:
		virtual ~FShieldLesson() override { StopWatching(); }

	protected:
		FPartner Partner;
		TWeakObjectPtr<UShieldbreakDrillShieldEvents> Events;

		void Watch(const FDrillContext& Context)
		{
			if (!Events.IsValid())
			{
				Events = NewObject<UShieldbreakDrillShieldEvents>(Context.Trainee);
				Events->Attach(Context.Director, *Context.Trainee);
				Events->WatchPartner(Partner.Pawn.Get());
			}
		}

		void StopWatching()
		{
			if (Partner.IsReady()) { Partner.Pawn->StopFire(); }
			if (Events.IsValid()) { Events->Detach(); }
			Events.Reset();
		}
	};

	/** D06 ScriptedPressure. A semi-auto shot can stop at the pop, unlike a committed rifle burst. */
	class FRechargeLesson final : public FShieldLesson
	{
	public:
		virtual bool Build(AShieldbreakDrillDirector& Director) override
		{
			return Director.ResolveAnchor(TEXT("D06.Bot"), Partner.Station)
				&& Director.ResolveAnchor(TEXT("D06.CoverNorth"), North)
				&& Director.ResolveAnchor(TEXT("D06.CoverSouth"), South)
				&& Partner.Stage(Director);
		}

		virtual void BeginStep(const FDrillContext& Context) override
		{
			if (Context.StepIndex == 0)
			{
				Partner.Stage(Context.Director, EDrillBotOrder::ScriptedPressure);
				if (Context.Trainee)
				{
					Context.Trainee->GetShieldHealth()->ResetForDrill();
					Watch(Context);
				}
			}
			else if (Context.StepIndex == 1 && Context.Trainee)
			{
				const FVector Here = Context.Trainee->GetActorLocation();
				const FVector Cover = FVector::DistSquared(Here, North.Location) <= FVector::DistSquared(Here, South.Location) ? North.Location : South.Location;
				Context.Director.SetMarker(Cover + FVector(0.f, 0.f, 80.f));
			}
			else if (Context.StepIndex == 2)
			{
				Context.Director.ClearMarker();
			}
			else if (Context.StepIndex == 3)
			{
				FinishAt = static_cast<float>(Context.Director.GetWorld()->GetTimeSeconds());
				Context.Director.SetMarker(Partner.Station.Location + FVector(0.f, 0.f, 220.f));
			}
		}

		virtual bool CheckStep(const FDrillContext& Context) override
		{
			Watch(Context);
			if (Events->KillAt >= 0.f)
			{
				return Events->KillAt - FinishAt <= FinishSeconds;
			}
			// Early kills must neither satisfy the final step nor leave an empty firing lane.
			if (!Partner.IsReady())
			{
				const EDrillBotOrder Order = Events->BreakAt < 0.f ? EDrillBotOrder::ScriptedPressure : EDrillBotOrder::Hold;
				if (!Partner.Stage(Context.Director, Order)) { return false; }
				Events->WatchPartner(Partner.Pawn.Get());
			}

			const bool bVisible = Partner.AimAt(Context.Trainee);
			if (Context.StepIndex == 0)
			{
				MaxHealth = Context.Trainee->GetShieldHealth()->GetMaxHealth();
				if (Events->BreakAt >= 0.f) { return true; }
				AShieldbreakWeapon* Gun = Partner.Pawn->GetCurrentWeapon();
				if (!bVisible || Partner.Bot->GetDrillOrder() != EDrillBotOrder::ScriptedPressure)
				{
					Partner.Pawn->StopFire();
				}
				else if (Context.RunElapsed >= NextShot)
				{
					if (Gun->GetAmmoInMagazine() == 0 && Gun->GetReserveAmmo() == 0)
					{
						Partner.Pawn->GiveWeapon(AWeapon_Sidearm::StaticClass());
					}
					Partner.Pawn->StartFire();
					NextShot = Context.RunElapsed + 0.4f;
				}
				return false;
			}

			if (Context.StepIndex < 3)
			{
				if (Events->FullAt >= 0.f && !bCheckedCover)
				{
					bCheckedCover = true;
					if (bVisible) { Context.Director.NoteReason(EDrillReason::StoodInOpen); }
				}
				// Staying exposed earns the warning, but the stated pass condition is survival, recharge and a kill.
				return Context.StepIndex == 1 ? !bVisible || Events->FullAt >= 0.f : Events->FullAt >= 0.f;
			}
			return false;
		}

		virtual bool HasFailed(const FDrillContext& Context) override
		{
			return Context.StepIndex == 3 && (Context.StepElapsed >= FinishSeconds || Events->KillAt >= 0.f);
		}

		virtual bool OnTraineeDied(AShieldbreakDrillDirector& Director) override { return true; }

		virtual void Score(FDrillScoreSheet& Sheet) override
		{
			if (Events.IsValid() && Events->FullAt >= 0.f)
			{
				const float Recovery = Events->FullAt - Events->BreakAt;
				Sheet.Award(TEXT("LowDamage"), FMath::RoundToInt(200.f * FMath::Clamp(1.f - Events->ExposedDamage / MaxHealth, 0.f, 1.f)));
				Sheet.Award(TEXT("FastRecharge"), Recovery <= 8.f ? 100 : 0);
				Sheet.Award(TEXT("FullShieldKill"), Events->bFullShieldKill && Events->KillAt - FinishAt <= FinishSeconds ? 100 : 0);
				Sheet.Notes.Add(FDrillResultLine(TEXT("Break to full"), FString::Printf(TEXT("%.1f s"), Recovery)));
			}
			StopWatching();
		}

	private:
		static constexpr float FinishSeconds = 60.f;
		FDrillAnchorSet North;
		FDrillAnchorSet South;
		float MaxHealth = 1.f;
		float NextShot = 0.4f;
		float FinishAt = -1.f;
		bool bCheckedCover = false;
	};

	/** Both timing lessons have a preparation step followed by an input step. Only a success advances
	 *  to the next pair. A miss replays preparation on the same step, preserving its miss counts. */
	class FTimingLesson : public FShieldLesson
	{
	public:
		virtual void BeginStep(const FDrillContext& Context) override
		{
			if (Context.StepIndex % 2 == 0)
			{
				bStartCycle = true;
			}
			else if (Cycle > 1)
			{
				Context.Director.SetStepMessage(FText::GetEmpty());
			}
		}

		virtual bool CheckStep(const FDrillContext& Context) override
		{
			if (OutcomeAt >= 0.f)
			{
				if (Context.RunElapsed - OutcomeAt < FeedbackSeconds || !CanRepeat(Context)) { return false; }
				OutcomeAt = -1.f;
				if (bSuccess) { return true; }
				bStartCycle = true;
			}

			if (bStartCycle)
			{
				if (Cycle >= Context.Drill.MaxCycles) { return false; }
				++Cycle;
				Watch(Context);
				bStartCycle = false;
				bPrepared = false;
				if (Context.StepIndex % 2 != 0)
				{
					// The preparation prompt is identical on both devices.
					Context.Director.SetStepMessage(Context.Drill.Steps[0].Prompt.Kbm);
				}
				StartCycle(Context);
			}

			if (!bPrepared)
			{
				if (!Prepare(Context)) { return false; }
				bPrepared = true;
				if (Context.StepIndex % 2 == 0) { return true; }
				Context.Director.SetStepMessage(FText::GetEmpty());
			}
			return Resolve(Context);
		}

		virtual bool HasFailed(const FDrillContext& Context) override
		{
			return bStartCycle && Cycle >= Context.Drill.MaxCycles;
		}

		virtual bool OnTraineeDied(AShieldbreakDrillDirector& Director) override
		{
			StopWatching();
			bStartCycle = true;
			return false;
		}

	protected:
		int32 Cycle = 0;
		int32 Successes = 0;

		virtual void StartCycle(const FDrillContext& Context) = 0;
		virtual bool Prepare(const FDrillContext& Context) = 0;
		virtual bool Resolve(const FDrillContext& Context) = 0;
		virtual bool CanRepeat(const FDrillContext& Context) const { return true; }

		bool ShowOutcome(const FDrillContext& Context, bool bLanded, const FText& Message)
		{
			bSuccess = bLanded;
			if (bSuccess) { ++Successes; }
			OutcomeAt = Context.RunElapsed;
			Context.Director.SetStepMessage(Message, bLanded);
			return false;
		}

		void FinishTiming(FDrillScoreSheet& Sheet)
		{
			Sheet.Notes.Add(FDrillResultLine(TEXT("Successful cycles"), FString::Printf(TEXT("%d / %d"), Successes, Cycle)));
			StopWatching();
		}

	private:
		float OutcomeAt = -1.f;
		bool bStartCycle = true;
		bool bPrepared = false;
		bool bSuccess = false;
	};

	class FVentLesson final : public FTimingLesson
	{
	public:
		virtual bool Build(AShieldbreakDrillDirector& Director) override
		{
			Required = Director.GetDrill()->Cycles;
			return true;
		}

		virtual void StartCycle(const FDrillContext& Context) override
		{
			UShieldHealthComponent* Shield = Context.Trainee->GetShieldHealth();
			if (Cycle == 1) { Shield->ResetForDrill(); }
			Events->bSweepStarted = false;
			Events->bVentResolved = false;
			Events->bVented = false;
			Events->VentMarker = -1.f;
			if (Context.Director.GetReasonCount(EDrillReason::VentEarly, true) >= 4
				|| Context.Director.GetReasonCount(EDrillReason::VentLate, true) >= 4
				|| Context.Director.GetReasonCount(EDrillReason::VentWrongTime, true) >= 4)
			{
				// Only the local pawn's sweep is visible. Explain its real marker instead of simulating a bot's vent.
				const UShieldTuningData* Tuning = Shield->GetTuningData();
				Context.Director.SetStepMessage(FText::Format(LOCTEXT("D07Demo", "Watch your bar. Tap Vent when the white line reaches [{0}% - {1}%]."),
					Percent(Tuning->VentSweetSpotStart), Percent(Tuning->VentSweetSpotStart + Tuning->VentSweetSpotWidth)), true);
			}
			// After a success the previous vent's overshield is still decaying. Strip exactly both layers.
			Shield->ApplyShieldbreakDamage(Shield->GetShield() + Shield->GetOvershield(), nullptr, nullptr, &Context.Director);
		}

		virtual bool Prepare(const FDrillContext& Context) override { return Events->bSweepStarted; }

		virtual bool Resolve(const FDrillContext& Context) override
		{
			const UShieldHealthComponent* Shield = Context.Trainee->GetShieldHealth();
			if (!Events->bVentResolved)
			{
				// Letting the whole sweep pass consumes a cycle but is not a botched vent.
				if (Shield->GetShield() < Shield->GetMaxShield()) { return false; }
				return ShowOutcome(Context, false, LOCTEXT("D07NoPress", "Sweep finished. Try the next one."));
			}

			const UShieldTuningData* Tuning = Shield->GetTuningData();
			const float Start = Tuning->VentSweetSpotStart;
			const float Third = Tuning->VentSweetSpotWidth / 3.f;
			const float Marker = Events->VentMarker;
			if (Events->bVented)
			{
				if (Marker >= Start + Third && Marker <= Start + 2.f * Third) { ++Central; }
				return ShowOutcome(Context, true, LOCTEXT("D07Landed", "VENT! Full shield plus overshield."));
			}

			Context.Director.AddPenalty(TEXT("VentMiss"));
			const bool bEarly = Marker < Start;
			const EDrillReason Reason = bEarly ? EDrillReason::VentEarly : EDrillReason::VentLate;
			Context.Director.ReportMiss(Reason, Percent(Marker), Percent(bEarly ? Start : Start + Tuning->VentSweetSpotWidth));
			return ShowOutcome(Context, false, LOCTEXT("D07Restart", "VENT FAILED - recharge restarted. Wait for the next sweep."));
		}

		virtual bool CanRepeat(const FDrillContext& Context) const override
		{
			// A miss restarts the refill from empty without a second OnRechargeStarted.
			const UShieldHealthComponent* Shield = Context.Trainee->GetShieldHealth();
			return Shield->GetShield() >= Shield->GetMaxShield();
		}

		virtual void Score(FDrillScoreSheet& Sheet) override
		{
			Sheet.Award(TEXT("Vents"), 100 * Successes);
			Sheet.Award(TEXT("Centre"), FMath::RoundToInt(100.f * Central / Required));
			FinishTiming(Sheet);
		}

	private:
		int32 Required = 1;
		int32 Central = 0;
	};

	class FPulseLesson final : public FTimingLesson
	{
	public:
		virtual bool Build(AShieldbreakDrillDirector& Director) override
		{
			return Director.ResolveAnchor(TEXT("D08.Start"), Start)
				&& Director.ResolveAnchor(TEXT("D08.Partner"), Partner.Station)
				&& Partner.Stage(Director);
		}

		virtual void StartCycle(const FDrillContext& Context) override
		{
			// An ordinary melee can lunge the player into the partner. Restore the two starting marks
			// between repetitions, without rotating the player's view or scripting their actions.
			AShieldbreakCharacter* Trainee = Context.Trainee;
			Trainee->GetShieldbreakMovement()->StopMovementImmediately();
			Trainee->SetActorLocation(Start.Location + FVector(0.0, 0.0, Trainee->GetSimpleCollisionHalfHeight() + 5.0), false, nullptr, ETeleportType::TeleportPhysics);
			Trainee->GetShieldHealth()->ResetForDrill();
			Events->BreakAt = -1.f;
			Events->PressAt = -1.f;
			Events->PulseDelay = -1.f;
			Events->LateDelay = -1.f;
			Events->bPulseHit = false;
			Events->bOutOfReach = false;
			Events->bLateMeleeHit = false;
			HitsLeft = 4;
			const bool bDemo = Context.Director.GetReasonCount(EDrillReason::PulseLate, true) >= 4
				|| Context.Director.GetReasonCount(EDrillReason::PulseNoMelee, true) >= 4;
			HitInterval = bDemo ? 1.f : 0.5f;
			if (bDemo)
			{
				Context.Director.SetStepMessage(LOCTEXT("D08Demo", "Four slower shots. Melee on the fourth, as your shield pops."), true);
			}
			NextHit = Context.RunElapsed + HitInterval;
			StagePartner(Context);
		}

		virtual bool Prepare(const FDrillContext& Context) override
		{
			if (Events->BreakAt >= 0.f) { return true; }
			if (!Partner.IsReady() && !StagePartner(Context)) { return false; }
			if (Partner.Bot->GetDrillOrder() != EDrillBotOrder::PulsePartner || Context.RunElapsed < NextHit) { return false; }

			UShieldHealthComponent* Shield = Context.Trainee->GetShieldHealth();
			if (HitsLeft == 1)
			{
				// A melee buffered just before the break can already have removed the dummy's shield.
				// Give the pulse something real to hit. The fourth repetition demonstrates a miss at range.
				Partner.Pawn->GetShieldHealth()->ResetForDrill();
				if (Cycle == 4)
				{
					const FVector Axis = (Partner.Station.Location - Start.Location).GetSafeNormal2D();
					Partner.Place(Start.Location + Axis * (Shield->GetTuningData()->BreakPulseRadius + 150.f));
				}
			}
			const bool bInSight = Partner.AimAt(Context.Trainee);
			// Spec 10.4 fallback. A burst cannot be cancelled mid-salvo and shots can spill into health.
			// Use real shield-only hits from the partner on a fixed beat, with the existing Sidearm cue.
			AShieldbreakWeapon* Gun = Partner.Pawn->GetCurrentWeapon();
			UStaticMeshComponent* Mesh = Gun->GetWeaponMesh();
			if (bInSight && Mesh && Mesh->DoesSocketExist(TEXT("Muzzle")))
			{
				if (UShieldbreakImpactFXSubsystem* FX = UShieldbreakImpactFXSubsystem::Get(Gun))
				{
					FX->MuzzleFlash(Mesh, Mesh->GetSocketLocation(TEXT("Muzzle")), Partner.Pawn->GetAimRotation().Vector(),
						Gun->GetStats().TracerColor, UShieldbreakImpactFXSubsystem::StrengthForDamage(Gun->GetStats().Damage));
				}
			}
			FShieldbreakSFX::PlayAt(Partner.Pawn.Get(), EShieldbreakSound::SidearmShot, Partner.Pawn->GetActorLocation());
			const float Damage = HitsLeft > 1 ? (Shield->GetShield() + Shield->GetOvershield()) / HitsLeft
				: Shield->GetMaxShield() + Shield->GetMaxOvershield();
			Shield->ApplyShieldOnlyDamage(Damage, Partner.Bot.Get());
			--HitsLeft;
			NextHit = Context.RunElapsed + HitInterval;
			return Events->BreakAt >= 0.f;
		}

		virtual bool Resolve(const FDrillContext& Context) override
		{
			const float SinceBreak = static_cast<float>(Context.Director.GetWorld()->GetTimeSeconds()) - Events->BreakAt;
			const UShieldTuningData* Tuning = Context.Trainee->GetShieldHealth()->GetTuningData();
			if (Events->bPulseHit)
			{
				Points[Successes] = Events->PulseDelay <= 0.08f ? 200 : 140;
				return ShowOutcome(Context, true, LOCTEXT("D08Landed", "PULSE! Knockback and shield damage. Your recharge starts 2 seconds later."));
			}

			// Stay available for an ordinary melee for a full second, including after the feedback window.
			if (SinceBreak < 1.f) { return false; }
			if (Events->bLateMeleeHit) { Context.Director.AddPenalty(TEXT("LateMelee")); }
			if (Events->PulseDelay >= 0.f)
			{
				if (!Events->bOutOfReach)
				{
					return ShowOutcome(Context, false, LOCTEXT("D08NoShield", "No shield damage. Let the bot keep its shield until the pulse."));
				}
				const FText Range = OneDecimal(Tuning->BreakPulseRadius / 100.f);
				Context.Director.ReportMiss(EDrillReason::PulseOutOfRange, Range);
				return ShowOutcome(Context, false, FText::Format(LOCTEXT("D08TooFar", "Pulse missed. The bot was outside the {0} m radius."), Range));
			}
			if (Events->LateDelay >= 0.f)
			{
				Context.Director.ReportMiss(EDrillReason::PulseLate, FText::AsNumber(FMath::RoundToInt(Events->LateDelay * 1000.f)),
					FText::AsNumber(FMath::RoundToInt(Tuning->BreakPulseWindow * 1000.f)));
				return ShowOutcome(Context, false, Events->bLateMeleeHit ? LOCTEXT("D08NormalHit", "Normal melee hit. Press sooner to pulse.")
					: LOCTEXT("D08LatePress", "Too late. Melee as your shield pops."));
			}
			Context.Director.ReportMiss(EDrillReason::PulseNoMelee);
			return ShowOutcome(Context, false, LOCTEXT("D08TimedOut", "Pulse window missed. Listen for the pop."));
		}

		virtual void Score(FDrillScoreSheet& Sheet) override
		{
			Sheet.Award(TEXT("Pulse1"), Points[0]);
			Sheet.Award(TEXT("Pulse2"), Points[1]);
			FinishTiming(Sheet);
		}

	private:
		bool StagePartner(const FDrillContext& Context)
		{
			if (!Partner.Stage(Context.Director, EDrillBotOrder::PulsePartner)) { return false; }
			Events->WatchPartner(Partner.Pawn.Get());
			return true;
		}

		float HitInterval = 0.5f;
		FDrillAnchorSet Start;
		int32 HitsLeft = 0;
		float NextHit = 0.f;
		int32 Points[2] = {};
	};
}

TUniquePtr<FShieldbreakDrillLogic> MakeShieldbreakShieldDrillLogic(FName DrillId)
{
	using namespace ShieldbreakDrillShieldPrivate;
	if (DrillId == TEXT("D06")) { return MakeUnique<FRechargeLesson>(); }
	if (DrillId == TEXT("D07")) { return MakeUnique<FVentLesson>(); }
	if (DrillId == TEXT("D08")) { return MakeUnique<FPulseLesson>(); }
	return nullptr;
}

#undef LOCTEXT_NAMESPACE
