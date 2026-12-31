// -SBSelfTest -SBDrills. Exercise the local pawn's real input handlers at frame resolution, not the 10 Hz
// director clock. Each step can also be selected on its own with -SBTestFilter=D06, D07 or D08.
#include "Test/ShieldbreakSelfTest.h"

#include "AI/ShieldbreakBotController.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/ShieldbreakGameMode.h"
#include "Game/ShieldbreakTeams.h"
#include "Player/ShieldbreakCharacter.h"
#include "Player/ShieldbreakMovementComponent.h"
#include "Player/ShieldbreakPlayerController.h"
#include "Practice/ShieldbreakDrillDirector.h"
#include "Practice/ShieldbreakDrillProgress.h"
#include "Shield/ShieldHealthComponent.h"
#include "Weapons/ShieldbreakDamageTypes.h"
#include "Weapons/ShieldbreakWeapon.h"
#include "Weapons/ShieldbreakWeaponClasses.h"

namespace ShieldbreakDrillShieldTestsPrivate
{
	struct FRun
	{
		TWeakObjectPtr<AShieldbreakDrillDirector> Director;
		TWeakObjectPtr<AShieldbreakCharacter> Partner;
		int32 SeenSteps = 0;
		int32 Pops = 0;
		float LastPop = -1.f;
		bool bPressed = false;

		void Start(UWorld* World, FName Id)
		{
			AShieldbreakGameMode* Rules = World->GetAuthGameMode<AShieldbreakGameMode>();
			if (!Rules || !Rules->BeginDrillSession(Id)) { return; }
			Director = AShieldbreakDrillDirector::Find(World);
			for (TActorIterator<AShieldbreakCharacter> It(World); It; ++It)
			{
				if (It->IsAlive() && Cast<AShieldbreakBotController>(It->GetController()))
				{
					Partner = *It;
					break;
				}
			}
		}

		void StandAt(AShieldbreakCharacter* Trainee, FName Name) const
		{
			FDrillAnchorSet Anchor;
			if (Director->ResolveAnchor(Name, Anchor))
			{
				Trainee->GetShieldbreakMovement()->StopMovementImmediately();
				Trainee->SetActorLocation(Anchor.Location + FVector(0.0, 0.0, Trainee->GetSimpleCollisionHalfHeight() + 5.0),
					false, nullptr, ETeleportType::TeleportPhysics);
			}
		}

		AShieldbreakCharacter* Tick(float Elapsed)
		{
			AShieldbreakCharacter* Trainee = Director.IsValid() ? Director->GetTrainee() : nullptr;
			if (!Trainee) { return nullptr; }
			const FDrillHudState& Hud = Director->GetHudState();
			if (Hud.State == EDrillState::Briefing && Elapsed > 0.4f)
			{
				Trainee->AddMovementInput(Trainee->GetActorForwardVector());
			}
			if (Hud.State == EDrillState::Countdown)
			{
				StandAt(Trainee, Director->GetDrill()->StartAnchor);
			}
			if (Hud.State != EDrillState::Running) { return nullptr; }
			if (Hud.StepIndex == SeenSteps) { ++SeenSteps; }
			const float Pop = Trainee->GetShieldHealth()->GetLastShieldBreakLocalTime();
			if (Pop >= 0.f && Pop > LastPop)
			{
				LastPop = Pop;
				++Pops;
				bPressed = false;
			}
			return Trainee;
		}

		bool Done(float Elapsed, float Limit) const
		{
			return !Director.IsValid() || Director->GetHudState().IsShowingResults() || Elapsed > Limit;
		}

		bool PassedAll(int32 Steps) const
		{
			return Director.IsValid() && Director->GetState() == EDrillState::Passed && SeenSteps == Steps;
		}

		FString Describe() const
		{
			return FString::Printf(TEXT("%d steps, %d pops, %d points"), SeenSteps, Pops, Director.IsValid() ? Director->GetHudState().Score : -1);
		}

		void CleanUp() const
		{
			if (Director.IsValid())
			{
				if (AShieldbreakCharacter* Trainee = Director->GetTrainee()) { Trainee->StopFire(); }
				Director->AbandonDrill();
			}
			ShieldbreakDrillProgress::Reset();
		}
	};

	struct FRechargeRun : FRun
	{
		bool bSawPressure = false;
		bool bCovered = false;
		bool bTookHit = false;
		bool bFired = false;
		bool bHeld = true;
		int32 Magazine = -1;
		FVector Station = FVector::ZeroVector;
	};

	struct FVentRun : FRun
	{
		bool bWrongTime = false;
		bool bNoWeapons = true;
		bool bSamples = true;
		int32 Successes = 0;
		FString Markers;
	};

	struct FPulseRun : FRun
	{
		bool bHealthy = true;
		bool bRestored = false;
		bool bSamePartner = true;
		bool bFirstPulse = false;
		bool bLateSwing = false;
		FString Times;
	};
}

void AShieldbreakSelfTest::BuildShieldDrillSteps()
{
	using namespace ShieldbreakDrillShieldTestsPrivate;
	const TSharedRef<FRechargeRun> Recharge = MakeShared<FRechargeRun>();
	Steps.Add({ TEXT("Shield drills D06 - ScriptedPressure, cover and finish - Drills.Bots.Orders"),
		[this, Recharge]() { Recharge->Start(GetWorld(), TEXT("D06")); },
		[this, Recharge](float Elapsed)
		{
			AShieldbreakDrillDirector* Director = Recharge->Director.Get();
			AShieldbreakCharacter* Partner = Recharge->Partner.Get();
			AShieldbreakCharacter* Trainee = Recharge->Tick(Elapsed);
			if (Trainee && Partner && Partner->IsAlive() && Partner->GetCurrentWeapon())
			{
				const int32 Step = Director->GetHudState().StepIndex;
				const AShieldbreakBotController* Bot = Cast<AShieldbreakBotController>(Partner->GetController());
				if (Step == 0 && Bot && Bot->GetDrillOrder() == EDrillBotOrder::ScriptedPressure)
				{
					const AShieldbreakWeapon* Gun = Partner->GetCurrentWeapon();
					Recharge->bSawPressure |= Gun->IsA<AWeapon_Sidearm>() && Gun->GetAmmoInMagazine() < Gun->GetStats().MagazineSize;
				}
				if (Step == 1 && !Recharge->bCovered)
				{
					Recharge->bCovered = true;
					Recharge->Magazine = Partner->GetCurrentWeapon()->GetAmmoInMagazine();
					Recharge->Station = Partner->GetActorLocation();
					Recharge->StandAt(Trainee, TEXT("D06.CoverNorth"));
				}
				if (Step >= 1)
				{
					Recharge->bHeld &= Bot && Bot->GetDrillOrder() == EDrillBotOrder::Hold
						&& Partner->GetCurrentWeapon()->GetAmmoInMagazine() == Recharge->Magazine
						&& !Partner->GetCurrentWeapon()->IsFiring() && FVector::Dist(Partner->GetActorLocation(), Recharge->Station) < 10.0;
				}
				if (Step == 2 && !Recharge->bTookHit)
				{
					// Cover must have broken sight BEFORE recharge. A real extra hit should restart its delay.
					Recharge->bTookHit = Trainee->GetShieldHealth()->GetShield() == 0.f;
					if (Recharge->bTookHit) { Damage(Trainee, 3.f, UDamageType_Ballistic::StaticClass()); }
				}
				if (Step == 3 && !Recharge->bFired)
				{
					Recharge->bFired = true;
					Recharge->StandAt(Trainee, TEXT("D06.Start"));
					Director->GetTraineeController()->SetControlRotation((Partner->GetActorLocation() - Trainee->GetAimOrigin()).Rotation());
					Trainee->StartFire();
				}
			}
			if (!Recharge->Done(Elapsed, 35.f)) { return false; }
			DrillOrderChecks.bPressure = Recharge->bSawPressure && Recharge->Pops == 1 && Recharge->bCovered && Recharge->bHeld && Recharge->bFired;
			Check(TEXT("Drills.Bots.Orders (ScriptedPressure)"), DrillOrderChecks.bPressure,
				TEXT("Sidearm pressure through one break, then Hold through recharge. ") + Recharge->Describe());
			Check(TEXT("Drills.Flow.D06"), Recharge->PassedAll(4) && Recharge->Pops == 1 && Recharge->bTookHit && Recharge->bFired
				&& Recharge->bHeld && Director->GetReasonCount(EDrillReason::PeekedEarly) == 1
				&& Director->GetReasonCount(EDrillReason::StoodInOpen) == 0 && Director->GetHudState().Score == 962, Recharge->Describe());
			Recharge->CleanUp();
			return true;
		}, 40.f });

	const TSharedRef<FVentRun> Vent = MakeShared<FVentRun>();
	Steps.Add({ TEXT("Shield drills D07 - Drills.Scoring.VentReasons"),
		[this, Vent]() { Vent->Start(GetWorld(), TEXT("D07")); },
		[this, Vent](float Elapsed)
		{
			AShieldbreakDrillDirector* Director = Vent->Director.Get();
			if (AShieldbreakCharacter* Trainee = Vent->Tick(Elapsed))
			{
				UShieldHealthComponent* Shield = Trainee->GetShieldHealth();
				Vent->bNoWeapons &= !Trainee->GetCurrentWeapon() && !Trainee->GetHolsteredWeapon() && Trainee->GetGrenadeCount() == 0;
				if (Vent->Pops == 1 && !Vent->bWrongTime && !Shield->IsRecharging())
				{
					Trainee->StartFire();
					Trainee->ReloadOrVent();
					Vent->bWrongTime = true;
				}
				// One untouched sweep (fourth) must use up a cycle too. The last chance is a valid success.
				const float Wanted = Vent->Pops == 1 ? 0.30f : Vent->Pops == 2 ? 0.90f : 0.60f;
				const float Marker = Shield->GetVentMarkerPosition();
				if (Vent->Pops != 4 && Marker >= Wanted && !Vent->bPressed)
				{
					Vent->bPressed = true;
					Trainee->ReloadOrVent();
					const bool bLanded = Shield->GetShield() == Shield->GetMaxShield() && Shield->GetOvershield() > 0.f;
					Vent->bSamples &= Marker < Wanted + 0.03f && bLanded == (Vent->Pops > 2) && Shield->GetVentMarkerPosition() < 0.f;
					Vent->Successes += bLanded ? 1 : 0;
					Vent->Markers += FString::Printf(TEXT(" %.3f"), Marker);
				}
			}
			if (!Vent->Done(Elapsed, 70.f)) { return false; }
			Check(TEXT("Drills.Scoring.VentReasons"), Director && Vent->bSamples && Vent->Successes == 3
				&& Director->GetReasonCount(EDrillReason::VentEarly) == 1 && Director->GetReasonCount(EDrillReason::VentLate) == 1
				&& Director->GetReasonCount(EDrillReason::VentWrongTime) == 1, TEXT("markers") + Vent->Markers);
			Check(TEXT("Drills.Flow.D07"), Vent->PassedAll(6) && Vent->Pops == 6 && Vent->bNoWeapons && Director->GetHudState().Score == 920, Vent->Describe());
			Vent->CleanUp();
			return true;
		}, 75.f });

	const TSharedRef<FPulseRun> Pulse = MakeShared<FPulseRun>();
	Steps.Add({ TEXT("Shield drills D08 - Drills.Scoring.PulseReasons and Drills.Bots.Orders"),
		[this, Pulse]() { Pulse->Start(GetWorld(), TEXT("D08")); },
		[this, Pulse](float Elapsed)
		{
			AShieldbreakDrillDirector* Director = Pulse->Director.Get();
			AShieldbreakCharacter* Partner = Pulse->Partner.Get();
			if (AShieldbreakCharacter* Trainee = Pulse->Tick(Elapsed))
			{
				const UShieldHealthComponent* Shield = Trainee->GetShieldHealth();
				Pulse->bHealthy &= Shield->GetHealth() == Shield->GetMaxHealth();
				const AShieldbreakBotController* Bot = Partner ? Cast<AShieldbreakBotController>(Partner->GetController()) : nullptr;
				Pulse->bSamePartner &= Bot && Partner->IsAlive() && !ShieldbreakTeams::AreTeammates(Partner, Trainee)
					&& (Pulse->Pops == 0 || Bot->GetDrillOrder() == EDrillBotOrder::PulsePartner);
				if (Pulse->Pops == 0)
				{
					Pulse->bRestored = Trainee->GetCurrentWeapon() && Trainee->GetCurrentWeapon()->IsA<AWeapon_BattleRifle>()
						&& Trainee->GetHolsteredWeapon() && Trainee->GetHolsteredWeapon()->IsA<AWeapon_Sidearm>();
				}
				const float Delay = Now() - Pulse->LastPop;
				const float Wanted = Pulse->Pops == 1 ? 0.10f : Pulse->Pops == 2 ? 0.30f : 0.02f;
				// No press on #3. #4 is deliberately outside pulse range. #5 is a fast second success.
				if (Partner && Pulse->Pops > 0 && Pulse->Pops != 3 && !Pulse->bPressed && Delay >= Wanted)
				{
					Director->GetTraineeController()->SetControlRotation((Partner->GetActorLocation() - Trainee->GetAimOrigin()).Rotation());
					Trainee->Melee();
					Pulse->bPressed = true;
					Pulse->Times += FString::Printf(TEXT(" %.3f"), Delay);
					const UShieldHealthComponent* Target = Partner->GetShieldHealth();
					if (Pulse->Pops == 1)
					{
						// Pulse followed by a real melee reaches health. The late melee alone strips only the shield.
						Pulse->bFirstPulse = Delay < 0.15f && Target->GetHealth() < Target->GetMaxHealth();
					}
					else if (Pulse->Pops == 2)
					{
						Pulse->bLateSwing = Delay < 0.35f && Target->GetShield() == 0.f && Target->GetHealth() == Target->GetMaxHealth();
					}
				}
			}
			if (!Pulse->Done(Elapsed, 40.f)) { return false; }
			Check(TEXT("Drills.Scoring.PulseReasons"), Director && Pulse->bFirstPulse && Pulse->bLateSwing
				&& Director->GetReasonCount(EDrillReason::PulseLate) == 1 && Director->GetReasonCount(EDrillReason::PulseNoMelee) == 1
				&& Director->GetReasonCount(EDrillReason::PulseOutOfRange) == 1, TEXT("press delays") + Pulse->Times);
			DrillOrderChecks.bPulse = Pulse->Pops == 5 && Pulse->bHealthy && Pulse->bSamePartner;
			Check(TEXT("Drills.Bots.Orders (PulsePartner)"), DrillOrderChecks.bPulse,
				TEXT("PulsePartner, shield only, same pawn. ") + Pulse->Describe());
			Check(TEXT("Drills.Flow.D08"), Pulse->PassedAll(4) && Pulse->bRestored && Director->GetHudState().Score == 920, Pulse->Describe());
			Pulse->CleanUp();
			return true;
		}, 45.f });

	// Stay in sight for the whole recharge, then die instead of finishing the target.
	const TSharedRef<FRun> Exposed = MakeShared<FRun>();
	Steps.Add({ TEXT("Shield drills D06 - exposed recharge and death"),
		[this, Exposed]() { Exposed->Start(GetWorld(), TEXT("D06")); },
		[this, Exposed](float Elapsed)
		{
			AShieldbreakDrillDirector* Director = Exposed->Director.Get();
			AShieldbreakCharacter* Trainee = Exposed->Tick(Elapsed);
			if (Trainee && Director->GetHudState().StepIndex == 3 && !Exposed->bPressed)
			{
				Exposed->bPressed = true;
				Damage(Trainee, 1000.f, UDamageType_Ballistic::StaticClass());
			}
			if (!Exposed->Done(Elapsed, 25.f)) { return false; }
			Check(TEXT("Drills.Flow.D06Death"), Director && Exposed->bPressed && Director->GetState() == EDrillState::Failed
				&& Director->GetHudState().Stars == 0 && Director->GetReasonCount(EDrillReason::StoodInOpen) == 1, Exposed->Describe());
			Exposed->CleanUp();
			return true;
		}, 30.f });

	// Six early presses or five untouched pop windows. Repeated misses should show a hint on the same
	// input step, finish with zero stars and leave a clean briefing on retry.
	for (const bool bVent : { true, false })
	{
		const TSharedRef<FRun> Miss = MakeShared<FRun>();
		const FName Id = bVent ? FName(TEXT("D07")) : FName(TEXT("D08"));
		Steps.Add({ FString::Printf(TEXT("Shield drills %s - cycle limit and retry"), *Id.ToString()),
			[this, Miss, Id]() { Miss->Start(GetWorld(), Id); },
			[this, Miss, bVent, bHint = false](float Elapsed) mutable
			{
				AShieldbreakDrillDirector* Director = Miss->Director.Get();
				if (AShieldbreakCharacter* Trainee = Miss->Tick(Elapsed))
				{
					if (bVent && !Miss->bPressed && Trainee->GetShieldHealth()->GetVentMarkerPosition() >= 0.30f)
					{
						Miss->bPressed = true;
						Trainee->ReloadOrVent();
					}
					bHint |= Miss->Pops == 2 && !Director->GetHudState().HintLine.IsEmpty();
				}
				if (!Miss->Done(Elapsed, bVent ? 65.f : 40.f)) { return false; }
				const EDrillReason Reason = bVent ? EDrillReason::VentEarly : EDrillReason::PulseNoMelee;
				const bool bExhausted = Director && Director->GetState() == EDrillState::Failed && Director->GetHudState().Stars == 0
					&& Miss->SeenSteps == 2 && Miss->Pops == (bVent ? 6 : 5) && Director->GetReasonCount(Reason) == Miss->Pops;
				const FString Detail = Miss->Describe();
				if (Director) { Director->RetryDrill(); }
				const bool bReset = Director && Director->GetState() == EDrillState::Briefing && Director->GetHudState().StepIndex == 0
					&& Director->GetReasonCount(Reason) == 0 && Director->GetHudState().HintLine.IsEmpty()
					&& Director->GetTrainee() && Director->GetTrainee()->GetShieldHealth()->GetLastShieldBreakLocalTime() < 0.f;
				Check(bVent ? TEXT("Drills.Flow.D07Exhausted") : TEXT("Drills.Flow.D08Exhausted"), bExhausted && bHint && bReset, Detail);
				Miss->CleanUp();
				return true;
			}, 70.f });
	}
}
