// -SBSelfTest -SBDrills. Each step can also start from the normal Keel suite world on its own.
#include "Test/ShieldbreakSelfTest.h"

#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/ShieldbreakGameMode.h"
#include "Kismet/GameplayStatics.h"
#include "Player/ShieldbreakCharacter.h"
#include "Player/ShieldbreakMovementComponent.h"
#include "Player/ShieldbreakPlayerController.h"
#include "Practice/ShieldbreakDrillDirector.h"
#include "Practice/ShieldbreakDrillLogicSandbox.h"
#include "Practice/ShieldbreakDrillProgress.h"
#include "Shield/ShieldHealthComponent.h"
#include "Weapons/ShieldbreakDamageTypes.h"
#include "Weapons/ShieldbreakPowerup.h"
#include "Weapons/ShieldbreakRocket.h"
#include "Weapons/ShieldbreakWeapon.h"
#include "Weapons/ShieldbreakWeaponClasses.h"
#include "Weapons/ShieldbreakWeaponPickup.h"

namespace ShieldbreakSandboxTestsPrivate
{
	struct FScenario
	{
		TWeakObjectPtr<AShieldbreakDrillDirector> Director;
		int32 Seen = 0;
		float Since = 0.f;

		void Begin(UWorld* World, FName Id)
		{
			AShieldbreakGameMode* Rules = World->GetAuthGameMode<AShieldbreakGameMode>();
			if (Rules && Rules->BeginDrillSession(Id)) { Director = AShieldbreakDrillDirector::Find(World); }
		}

		void MoveTo(AShieldbreakCharacter* Player, const FVector& Position) const
		{
			Player->GetShieldbreakMovement()->StopMovementImmediately();
			Player->SetActorLocation(Position, false, nullptr, ETeleportType::TeleportPhysics);
		}

		FVector At(FName Name) const
		{
			FDrillAnchorSet Spot;
			Director->ResolveAnchor(Name, Spot);
			return Spot.Location;
		}

		void Stand(AShieldbreakCharacter* Player, FName Name) const
		{
			MoveTo(Player, At(Name) + FVector(0.f, 0.f, Player->GetSimpleCollisionHalfHeight() + 5.f));
		}

		AShieldbreakCharacter* Opponent() const
		{
			for (TActorIterator<AShieldbreakCharacter> It(Director->GetWorld()); It; ++It)
			{
				if (It->IsAlive() && Cast<AShieldbreakDrillSandboxBot>(It->GetController())) { return *It; }
			}
			return nullptr;
		}

		template<typename T>
		T* Item() const
		{
			for (TActorIterator<T> It(Director->GetWorld()); It; ++It)
			{
				if (It->GetOwner() == Director.Get()) { return *It; }
			}
			return nullptr;
		}

		AShieldbreakCharacter* Tick(float Elapsed)
		{
			AShieldbreakCharacter* Player = Director.IsValid() ? Director->GetTrainee() : nullptr;
			if (!Player) { return nullptr; }
			const FDrillHudState& Hud = Director->GetHudState();
			if (Hud.State == EDrillState::Briefing && Elapsed > 0.4f) { Player->AddMovementInput(Player->GetActorForwardVector()); }
			if (Hud.State == EDrillState::Countdown) { Stand(Player, Director->GetDrill()->StartAnchor); }
			if (Hud.State != EDrillState::Running) { return nullptr; }
			if (Hud.StepIndex == Seen)
			{
				++Seen;
				Since = Elapsed;
			}
			return Player;
		}

		bool Done(float Elapsed) const
		{
			return !Director.IsValid() || Director->GetHudState().IsShowingResults() || Elapsed > 24.f;
		}

		bool PassedAll(int32 Count) const
		{
			return Director.IsValid() && Director->GetState() == EDrillState::Passed && Seen == Count;
		}

		FString Summary() const
		{
			return FString::Printf(TEXT("%d steps seen, score %d"), Seen, Director.IsValid() ? Director->GetHudState().Score : -1);
		}

		void End() const
		{
			if (Director.IsValid())
			{
				if (AShieldbreakCharacter* Player = Director->GetTrainee()) { Player->StopFire(); }
				Director->AbandonDrill();
			}
			ShieldbreakDrillProgress::Reset();
		}
	};

	struct FLauncher : FScenario
	{
		TWeakObjectPtr<AShieldbreakWeaponPickup> Issued;
		int32 LastShotStep = -1;
		int32 BeforeShot = 0;
		int32 Launched = 0;
		bool bHadSix = false;
		bool bReloaded = false;
		bool bWaiting = false;
	};

	struct FRail : FScenario
	{
		TWeakObjectPtr<AShieldbreakWeaponPickup> Original;
		int32 Taps = 0;
		bool bRefill = false;
		bool bExperiment = false;
		bool bSwapped = false;
		float NextPress = 0.f;
	};

	struct FBarrier : FScenario
	{
		TWeakObjectPtr<AShieldbreakPowerup> Disc;
		bool bRaised = false;
		bool bBlocked = false;
		bool bRocket = false;
	};

	struct FRace : FScenario
	{
		TWeakObjectPtr<AShieldbreakPowerup> MapCamo;
		bool bBotWon = false;
		bool bTookOrb = false;
		bool bSpotted = false;
		bool bReturned = false;
	};

	struct FIsolation : FScenario
	{
		TWeakObjectPtr<AShieldbreakWeaponPickup> Control;
		TWeakObjectPtr<AShieldbreakWeaponPickup> ArenaRail;
		TWeakObjectPtr<AShieldbreakPowerup> ArenaCamo;
		TWeakObjectPtr<AShieldbreakWeaponPickup> Issued;
		bool bCooling = false;
		bool bSuspended = false;
		bool bRemoved = false;
	};
}

void AShieldbreakSelfTest::BuildSandboxDrillSteps()
{
	using namespace ShieldbreakSandboxTestsPrivate;

	const TSharedRef<FIsolation> Isolation = MakeShared<FIsolation>();
	Steps.Add({ TEXT("Sandbox D14 pickup isolation and respawn"),
		[this, Isolation]()
		{
			ClearDummies();
			for (TActorIterator<AShieldbreakWeaponPickup> It(GetWorld()); It; ++It)
			{
				if (It->GetWeaponClass().Get() == AWeapon_RailLance::StaticClass()) { Isolation->ArenaRail = *It; }
			}
			for (TActorIterator<AShieldbreakPowerup> It(GetWorld()); It; ++It)
			{
				if (It->Type == EShieldbreakPowerupType::ActiveCamo) { Isolation->ArenaCamo = *It; }
			}
			// A separate, ordinary pickup has a short, observable cooldown. The real map entries
			// keep their real durations and availability. No test writes to those timers.
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			const FVector Location(0.f, 0.f, 1100.f);
			AShieldbreakWeaponPickup* Control = GetWorld()->SpawnActor<AShieldbreakWeaponPickup>(
				AShieldbreakWeaponPickup::StaticClass(), Location, FRotator::ZeroRotator, Params);
			if (Control)
			{
				Isolation->Control = Control;
				Spawned.Add(Control);
				Control->SetWeaponClass(AWeapon_RailLance::StaticClass());
				Control->RespawnTime = 1.f;
				AShieldbreakCharacter* Recipient = SpawnDummy(Location, 0.f, false);
				Isolation->bCooling = Control->TryGiveTo(Recipient) && !Control->IsAvailable();
				if (Recipient) { Recipient->Destroy(); }
			}
			Isolation->Begin(GetWorld(), TEXT("D14"));
			Isolation->bSuspended = Isolation->ArenaRail.IsValid() && Isolation->ArenaCamo.IsValid()
				&& !Isolation->ArenaRail->GetActorEnableCollision() && !Isolation->ArenaCamo->GetActorEnableCollision();
		},
		[this, Isolation](float Elapsed)
		{
			if (AShieldbreakCharacter* Player = Isolation->Tick(Elapsed))
			{
				Isolation->Issued = Isolation->Item<AShieldbreakWeaponPickup>();
				Player->Interact();
				if (Isolation->Issued.IsValid() && !Isolation->Issued->IsAvailable())
				{
					Isolation->Director->RetryDrill();
					Isolation->bRemoved = !Isolation->Issued.IsValid() && !Isolation->Item<AShieldbreakWeaponPickup>();
				}
			}
			if (!Isolation->bRemoved && !Isolation->Done(Elapsed)) { return false; }
			Isolation->End();
			const bool bNormal = Isolation->ArenaRail.IsValid() && Isolation->ArenaCamo.IsValid()
				&& Isolation->ArenaRail->GetActorEnableCollision() && Isolation->ArenaCamo->GetActorEnableCollision()
				&& Isolation->ArenaRail->RespawnTime == 60.f && Isolation->ArenaCamo->RespawnTime == 90.f
				&& Isolation->Control.IsValid() && Isolation->Control->RespawnTime == 1.f && Isolation->Control->IsAvailable();
			Check(TEXT("Drills.Pickups.Isolation"), Isolation->bCooling && Isolation->bSuspended && Isolation->bRemoved && bNormal,
				FString::Printf(TEXT("cooling %d, suspended %d, removed %d, restored %d"),
					Isolation->bCooling, Isolation->bSuspended, Isolation->bRemoved, bNormal));
			ClearDummies();
			return true;
		}, 26.f });

	const TSharedRef<FLauncher> Launcher = MakeShared<FLauncher>();
	Steps.Add({ TEXT("Sandbox D14 six rounds, moving splash, reload and close splash"),
		[this, Launcher]() { Launcher->Begin(GetWorld(), TEXT("D14")); },
		[this, Launcher](float Elapsed)
		{
			if (AShieldbreakCharacter* Player = Launcher->Tick(Elapsed))
			{
				const int32 Index = Launcher->Director->GetHudState().StepIndex;
				if (!Launcher->Issued.IsValid())
				{
					Launcher->Issued = Launcher->Item<AShieldbreakWeaponPickup>();
					Player->Interact();
				}
				AShieldbreakWeapon* Gun = Player->GetCurrentWeapon();
				if (Gun && Gun->IsA<AWeapon_RocketLauncher>())
				{
					Launcher->bHadSix |= Gun->GetAmmoInMagazine() == 2 && Gun->GetReserveAmmo() == 4;
					Launcher->bReloaded |= Gun->IsReloading();
					if (Launcher->bWaiting && Gun->GetAmmoInMagazine() < Launcher->BeforeShot)
					{
						Player->StopFire();
						Launcher->bWaiting = false;
						++Launcher->Launched;
					}
					if (!Gun->HasAmmo() && Gun->CanReload()) { Gun->StartReload(); }
					if (!Launcher->bWaiting && Index != Launcher->LastShotStep && Gun->HasAmmo() && !Gun->IsReloading())
					{
						const FName Spot = Index == 0 ? TEXT("D14.Far") : Index == 1 ? TEXT("D14.Mover") : TEXT("D14.Close");
						// Burn three rounds into the empty stretch. The close kill must still count
						// when the director sees an empty launcher while shot six is in flight.
						const bool bMiss = Launcher->Launched < 3;
						const FVector Aim = bMiss ? (Launcher->At(TEXT("D14.Start")) + Launcher->At(Spot)) * 0.5 : Launcher->At(Spot);
						Launcher->Director->GetTraineeController()->SetControlRotation((Aim - Player->GetAimOrigin()).Rotation());
						Launcher->BeforeShot = Gun->GetAmmoInMagazine();
						Player->StartFire();
						Launcher->bWaiting = true;
						if (!bMiss) { Launcher->LastShotStep = Index; }
					}
				}
			}
			if (!Launcher->Done(Elapsed)) { return false; }
			Check(TEXT("Drills.Flow.D14"), Launcher->PassedAll(3) && Launcher->bHadSix && Launcher->bReloaded && Launcher->Launched == 6
				&& Launcher->Director->GetReasonCount(EDrillReason::RocketSelfHit) == 1
				&& Launcher->Director->GetHudState().Score == 900, Launcher->Summary());
			Launcher->End();
			return true;
		}, 26.f });

	const TSharedRef<FRail> Rail = MakeShared<FRail>();
	Steps.Add({ TEXT("Sandbox D15 empty holstered Rail, two full bolts and a tap"),
		[this, Rail]() { Rail->Begin(GetWorld(), TEXT("D15")); },
		[this, Rail](float Elapsed)
		{
			if (AShieldbreakCharacter* Player = Rail->Tick(Elapsed))
			{
				const int32 Index = Rail->Director->GetHudState().StepIndex;
				AShieldbreakWeaponPickup* Pickup = Rail->Item<AShieldbreakWeaponPickup>();
				if (Pickup && Pickup->IsAvailable())
				{
					if (Rail->Taps == 0) { Rail->Original = Pickup; }
					Player->Interact();
					Rail->bRefill |= Rail->Taps == 3 && !Rail->Original.IsValid() && !Pickup->IsAvailable();
				}
				AShieldbreakWeapon* Gun = Player->GetCurrentWeapon();
				AShieldbreakCharacter* Dummy = Rail->Opponent();
				if (Gun && Gun->IsA<AWeapon_RailLance>() && Gun->HasAmmo() && Dummy && Elapsed >= Rail->NextPress)
				{
					const bool bWaste = Rail->Taps < 3;
					const FRotator Aim = bWaste ? FRotator(65.f, 0.f, 0.f) : (Dummy->GetActorLocation() - Player->GetAimOrigin()).Rotation();
					Rail->Director->GetTraineeController()->SetControlRotation(Aim);
					if (!Gun->IsCharging()) { Player->StartFire(); }
					if (Gun->IsCharging() && (bWaste || Index == 3 || (Index > 0 && Gun->GetChargeFraction() >= 1.f)))
					{
						Player->StopFire();
						Rail->NextPress = Elapsed + 0.75f;
						if (bWaste && ++Rail->Taps == 3)
						{
							Player->SwapWeapon();
							Rail->bSwapped = Player->GetHolsteredWeapon() == Gun && !Gun->HasAmmo();
						}
						if (Index == 3)
						{
							Rail->bExperiment = Dummy->IsAlive() && FMath::IsNearlyEqual(Dummy->GetShieldHealth()->GetShield(), 4.f, 0.5f);
						}
					}
				}
			}
			if (!Rail->Done(Elapsed)) { return false; }
			Check(TEXT("Drills.Flow.D15"), Rail->PassedAll(4) && Rail->bExperiment, Rail->Summary());
			Check(TEXT("Drills.Scoring.D15Refill"), Rail->bSwapped && Rail->bRefill && Rail->PassedAll(4)
				&& Rail->Director->GetReasonCount(EDrillReason::EarlyRelease) == 3 && Rail->Director->GetHudState().Score == 660, Rail->Summary());
			Rail->End();
			return true;
		}, 26.f });

	const TSharedRef<FRail> Empty = MakeShared<FRail>();
	Steps.Add({ TEXT("Sandbox D15 no third pickup"),
		[this, Empty]() { Empty->Begin(GetWorld(), TEXT("D15")); },
		[this, Empty](float Elapsed)
		{
			if (AShieldbreakCharacter* Player = Empty->Tick(Elapsed))
			{
				if (AShieldbreakWeaponPickup* Pickup = Empty->Item<AShieldbreakWeaponPickup>(); Pickup && Pickup->IsAvailable())
				{
					Player->Interact();
				}
				AShieldbreakWeapon* Gun = Player->GetCurrentWeapon();
				if (Gun && Gun->IsA<AWeapon_RailLance>() && Gun->HasAmmo() && Elapsed >= Empty->NextPress)
				{
					Empty->Director->GetTraineeController()->SetControlRotation(FRotator(65.f, 0.f, 0.f));
					Player->StartFire();
					if (Gun->IsCharging())
					{
						Player->StopFire();
						++Empty->Taps;
						Empty->NextPress = Elapsed + 0.75f;
					}
				}
			}
			if (!Empty->Done(Elapsed)) { return false; }
			Check(TEXT("Drills.Flow.D15Exhausted"), Empty->Director.IsValid() && Empty->Director->GetState() == EDrillState::Failed
				&& Empty->Taps == 6 && Empty->Seen == 1 && Empty->Director->GetReasonCount(EDrillReason::EarlyRelease) == 6, Empty->Summary());
			Empty->End();
			return true;
		}, 26.f });

	const TSharedRef<FBarrier> Barrier = MakeShared<FBarrier>();
	Steps.Add({ TEXT("Sandbox D16 barrier, dodge and melee"),
		[this, Barrier]() { Barrier->Begin(GetWorld(), TEXT("D16")); },
		[this, Barrier](float Elapsed)
		{
			if (AShieldbreakCharacter* Player = Barrier->Tick(Elapsed))
			{
				const int32 Index = Barrier->Director->GetHudState().StepIndex;
				if (Index == 0 && !Barrier->Disc.IsValid())
				{
					Barrier->Disc = Barrier->Item<AShieldbreakPowerup>();
					if (Barrier->Disc.IsValid())
					{
						Barrier->MoveTo(Player, Barrier->Disc->GetActorLocation() + FVector(0.f, 0.f, 27.f));
					}
				}
				if (Index == 1)
				{
					if (!Barrier->bRaised)
					{
						Player->SetUsingEquipment(true);
						Barrier->bRaised = Player->IsAegisRaised();
						for (int32 Press = 0; Press < 6; ++Press) { Player->StartFire(); }
					}
					if (Player->GetAegisHealthFraction() < 1.f && Elapsed - Barrier->Since > 0.9f)
					{
						Barrier->bBlocked = Player->GetAegisHealthFraction() > 0.5f;
						Barrier->Stand(Player, TEXT("D16.Zone"));
					}
				}
				if (Index == 2)
				{
					if (Player->IsAegisRaised()) { Player->SetUsingEquipment(false); }
					for (TActorIterator<AShieldbreakRocket> It(GetWorld()); It; ++It)
					{
						if (It->GetInstigator() == Barrier->Opponent() && It->GetActorEnableCollision()) { Barrier->bRocket = true; }
					}
					if (Barrier->bRocket) { Barrier->Stand(Player, TEXT("D16.Zone")); }
				}
				if (Index == 3)
				{
					if (AShieldbreakCharacter* Dummy = Barrier->Opponent())
					{
						Barrier->Director->GetTraineeController()->SetControlRotation((Dummy->GetActorLocation() - Player->GetActorLocation()).Rotation());
						Player->Melee();
					}
				}
			}
			if (!Barrier->Done(Elapsed)) { return false; }
			Check(TEXT("Drills.Flow.D16"), Barrier->PassedAll(4) && Barrier->bRaised && Barrier->bBlocked && Barrier->bRocket
				&& Barrier->Director->GetHudState().Score == 975, Barrier->Summary());
			const bool bConsumed = Barrier->Disc.IsValid() && !Barrier->Disc->IsAvailable();
			Barrier->End();
			AShieldbreakCharacter* After = Barrier->Director.IsValid() ? Barrier->Director->GetTrainee() : nullptr;
			Check(TEXT("Drills.Pickups.AegisTeardown"), bConsumed && !Barrier->Disc.IsValid() && After
				&& After->GetEquipment() == EShieldbreakEquipment::None && !After->IsAegisRaised());
			return true;
		}, 26.f });

	const TSharedRef<FRace> Race = MakeShared<FRace>();
	Steps.Add({ TEXT("Sandbox D17 lose and retake, spotted once, then assassinate"),
		[this, Race]()
		{
			for (TActorIterator<AShieldbreakPowerup> It(GetWorld()); It; ++It)
			{
				if (It->Type == EShieldbreakPowerupType::ActiveCamo && It->IsAvailable()) { Race->MapCamo = *It; }
			}
			Race->Begin(GetWorld(), TEXT("D17"));
		},
		[this, Race](float Elapsed)
		{
			if (AShieldbreakCharacter* Player = Race->Tick(Elapsed))
			{
				const int32 Index = Race->Director->GetHudState().StepIndex;
				AShieldbreakCharacter* Enemy = Race->Opponent();
				AShieldbreakPowerup* Power = Race->Item<AShieldbreakPowerup>();
				if (Index == 0 && Enemy && Power)
				{
					Race->bBotWon |= Enemy->GetShieldHealth()->GetOvershield() > 0.f && !Power->IsAvailable();
					if (Race->bBotWon && Power->IsAvailable())
					{
						Race->Stand(Player, TEXT("D17.Overshield"));
						Race->bTookOrb = Player->GetShieldHealth()->GetOvershield() > 0.f;
					}
				}
				if (Index == 1 && Enemy)
				{
					// Isolate the timing bonus from bot accuracy. The assassination below uses a real swing.
					UGameplayStatics::ApplyDamage(Enemy, 999.f, Player->GetController(), Player->GetCurrentWeapon(), UDamageType_Ballistic::StaticClass());
				}
				if (Index == 2 && Enemy && Power)
				{
					Race->bSpotted |= Race->Director->GetReasonCount(EDrillReason::CamoSpotted) == 1;
					if (Power->IsAvailable())
					{
						Race->Stand(Player, TEXT("D17.Camo"));
						Race->bReturned |= Race->bSpotted && Player->IsCamouflaged();
					}
					else if (Player->IsCamouflaged())
					{
						if (!Race->bSpotted)
						{
							// Even a stationary cloaked player is visible this close.
							Race->MoveTo(Player, Enemy->GetActorLocation() + Enemy->GetActorForwardVector() * 300.f);
						}
						else { Race->Stand(Player, TEXT("D17.Behind")); }
					}
				}
				if (Index == 3 && Enemy)
				{
					Race->MoveTo(Player, Enemy->GetActorLocation() - Enemy->GetActorForwardVector() * 160.f);
					Race->Director->GetTraineeController()->SetControlRotation(Enemy->GetActorRotation());
					Player->Melee();
				}
			}
			if (!Race->Done(Elapsed)) { return false; }
			Check(TEXT("Drills.Bots.ContestPowerup"), Race->bBotWon && Race->bTookOrb && Race->Seen >= 2, Race->Summary());
			Check(TEXT("Drills.Flow.D17"), Race->PassedAll(4) && Race->bSpotted && Race->bReturned
				&& Race->Director->GetHudState().Score == 800, Race->Summary());
			AShieldbreakCharacter* Leaving = Race->Director.IsValid() ? Race->Director->GetTrainee() : nullptr;
			if (Leaving) { Race->Stand(Leaving, TEXT("D17.Camo")); }
			const bool bOnCamo = Leaving && Race->MapCamo.IsValid() && !Race->MapCamo->GetActorEnableCollision()
				&& FVector::Dist(Leaving->GetActorLocation(), Race->MapCamo->GetActorLocation()) < 110.f;
			Race->End();
			Check(TEXT("Drills.Pickups.CamoTeardown"), bOnCamo && Race->MapCamo.IsValid()
				&& Race->MapCamo->GetActorEnableCollision() && Race->MapCamo->IsAvailable() && !Leaving->IsCamouflaged()
				&& !Race->Item<AShieldbreakPowerup>());
			return true;
		}, 26.f });
}
