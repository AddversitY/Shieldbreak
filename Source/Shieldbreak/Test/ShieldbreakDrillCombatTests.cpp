// -SBSelfTest -SBDrills. These isolate the step and score decisions. Synthetic
// hits use the equipped gun as causer, not a substitute damage or scoring path.
#include "Test/ShieldbreakSelfTest.h"

#include "AI/ShieldbreakBotController.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/ShieldbreakArena.h"
#include "Game/ShieldbreakGameMode.h"
#include "Kismet/GameplayStatics.h"
#include "Player/ShieldbreakCharacter.h"
#include "Player/ShieldbreakMovementComponent.h"
#include "Player/ShieldbreakPlayerController.h"
#include "Practice/ShieldbreakDrillCatalog.h"
#include "Practice/ShieldbreakDrillDirector.h"
#include "Practice/ShieldbreakDrillProgress.h"
#include "Shield/ShieldHealthComponent.h"
#include "Shieldbreak.h"
#include "Weapons/ShieldbreakDamageTypes.h"
#include "Weapons/ShieldbreakGrenade.h"
#include "Weapons/ShieldbreakWeaponClasses.h"
#include "Weapons/ShieldbreakWeaponPickup.h"

namespace ShieldbreakCombatTestsPrivate
{
	struct FExercise
	{
		TWeakObjectPtr<AShieldbreakDrillDirector> Director;
		int32 Seen = 0;
		int32 Action = 0;
		float Entered = 0.f;

		void Begin(UWorld* World, FName Id)
		{
			AShieldbreakGameMode* Rules = World->GetAuthGameMode<AShieldbreakGameMode>();
			if (Rules && Rules->BeginDrillSession(Id)) { Director = AShieldbreakDrillDirector::Find(World); }
		}

		AShieldbreakCharacter* Tick(float Seconds)
		{
			AShieldbreakCharacter* Player = Director.IsValid() ? Director->GetTrainee() : nullptr;
			if (!Player) { return nullptr; }
			const FDrillHudState& Hud = Director->GetHudState();
			if (Hud.State == EDrillState::Briefing && Seconds > 0.4f) { Player->AddMovementInput(Player->GetActorForwardVector()); }
			if (Hud.State != EDrillState::Running) { return nullptr; }
			if (Seen == Hud.StepIndex)
			{
				++Seen;
				Action = 0;
				Entered = Seconds;
			}
			return Player;
		}

		FVector Feet(FName Anchor) const
		{
			FDrillAnchorSet Where;
			Director->ResolveAnchor(Anchor, Where);
			return Where.Location;
		}

		void Stand(AShieldbreakCharacter* Player, FName Anchor) const
		{
			Player->GetShieldbreakMovement()->StopMovementImmediately();
			Player->SetActorLocation(Feet(Anchor) + FVector(0, 0, Player->GetSimpleCollisionHalfHeight() + 5.f),
				false, nullptr, ETeleportType::TeleportPhysics);
		}

		AShieldbreakCharacter* Enemy(FName Anchor = NAME_None) const
		{
			for (TActorIterator<AShieldbreakCharacter> It(Director->GetWorld()); It; ++It)
			{
				if (It->IsAlive() && Cast<AShieldbreakBotController>(It->GetController())
					&& (Anchor.IsNone() || (It->GetActorLocation() - Feet(Anchor)).Size2D() < 120.0)) { return *It; }
			}
			return nullptr;
		}

		void Hit(AShieldbreakCharacter* Player, AShieldbreakCharacter* Target, float Amount, bool bHead = false) const
		{
			if (!Target || !Player->GetCurrentWeapon()) { return; }
			Target->GetShieldHealth()->NoteHeadshot(bHead);
			UGameplayStatics::ApplyDamage(Target, Amount, Player->GetController(), Player->GetCurrentWeapon(), UDamageType_Ballistic::StaticClass());
		}

		bool Done(float Seconds, float Limit = 24.f) const
		{
			return !Director.IsValid() || Director->GetHudState().IsShowingResults() || Seconds > Limit;
		}

		bool Complete(int32 Count) const { return Director.IsValid() && Director->GetState() == EDrillState::Passed && Seen == Count; }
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

	struct FPrecision : FExercise
	{
		bool bDescoped = false, bPickup = false, bCycle = false;
	};

	struct FThrow : FExercise
	{
		TWeakObjectPtr<AShieldbreakGrenade> Current;
		int32 Count = 0;
		float Next = 0.f;
		bool bArmed = false, bWall = false, bEmpty = false, bHealed = false, bLift = false;
		bool bRefilled = false;
		float ThrownAt = 0.f;
		float BounceAt = -1.f;
		float ShortFuse = -1.f;

		// Isolate fuse, splash and exhaustion from the art of aiming the throw. Use a
		// real release and settle it with low net speed at a known test impact point.
		void ThrowAt(AShieldbreakCharacter* Player, float Time, const FVector& Point, bool bBank)
		{
			if (Time >= Next && Player->GetGrenadeCount() > 0)
			{
				const int32 Before = Player->GetGrenadeCount();
				Player->ThrowGrenade();
				if (Player->GetGrenadeCount() < Before)
				{
					++Count;
					bEmpty |= Before == 1;
					ThrownAt = Time;
					Next = Time + 2.3f;
				}
			}
			for (TActorIterator<AShieldbreakGrenade> It(Player->GetWorld()); It; ++It)
			{
				if (It->GetInstigator() != Player) { continue; }
				if (It->HasExploded())
				{
					if (Current.Get() == *It && BounceAt >= 0.f && ShortFuse < 0.f) { ShortFuse = Time - BounceAt; }
					continue;
				}
				if (Current.Get() != *It)
				{
					Current = *It;
					BounceAt = -1.f;
					const FVector Dir = bBank ? FVector(0, -1, 0) : FVector::DownVector;
					It->SetActorLocation(Point + FVector(0, bBank ? -185 : 0, 55));
					It->Launch(Dir, Dir * (350.f - AShieldbreakGrenade::GetLaunchSpeed()));
				}
				if (It->IsArmed() && BounceAt < 0.f) { BounceAt = Time; }
				bArmed |= It->IsArmed();
				bWall |= It->HasHitWall();
			}
		}
	};
}

void AShieldbreakSelfTest::BuildCombatDrillSteps()
{
	using namespace ShieldbreakCombatTestsPrivate;
	Steps.Add({ TEXT("Drills.Anchors.LongLane"), [this]()
	{
		const AShieldbreakArena* Arena = AShieldbreakArena::Find(GetWorld());
		bool bClear = Arena != nullptr;
		float Distance = 0.f;
		for (int32 Mirror = 0; Arena && Mirror < 2; ++Mirror)
		{
			FDrillAnchorSet Start, Far;
			if (!ShieldbreakDrillCatalog::ResolveAnchor(Arena->GetLayout(), TEXT("D11.Start"), Mirror != 0, Start)
				|| !ShieldbreakDrillCatalog::ResolveAnchor(Arena->GetLayout(), TEXT("D11.Far"), Mirror != 0, Far))
			{
				bClear = false;
				continue;
			}
			const FVector Eye = Arena->GetActorTransform().TransformPosition(Start.Location) + FVector(0, 0, 156);
			const FVector Head = Arena->GetActorTransform().TransformPosition(Far.Location) + FVector(0, 0, 156);
			Distance = static_cast<float>(FVector::Dist(Eye, Head));
			FCollisionQueryParams Params(SCENE_QUERY_STAT(ShieldbreakDrillSightline), false);
			FHitResult Hit;
			bClear &= Distance >= 6000.f && !GetWorld()->LineTraceSingleByChannel(Hit, Eye, Head, ECC_Visibility, Params)
				&& !GetWorld()->LineTraceSingleByChannel(Hit, Eye, Head, ECC_Weapon, Params);
		}
		Check(TEXT("Drills.Anchors.LongLane"), bClear, FString::Printf(TEXT("%.0f uu, visibility and weapon traces both directions"), Distance));
	}, nullptr, 5.f });

	const TSharedRef<FExercise> Duel = MakeShared<FExercise>();
	Steps.Add({ TEXT("Combat D02 accuracy"), [this, Duel]() { Duel->Begin(GetWorld(), TEXT("D02")); },
		[this, Duel](float Elapsed)
		{
			if (AShieldbreakCharacter* Player = Duel->Tick(Elapsed))
			{
				if (Duel->Seen == 1 && Duel->Action == 0)
				{
					Duel->Director->GetTraineeController()->SetControlRotation(FRotator(65, 0, 0));
					Player->StartFire();
					++Duel->Action;
				}
				else if (Duel->Seen == 1 && Duel->Action == 1 && Elapsed - Duel->Entered > 1.f)
				{
					Player->StopFire();
					Duel->Hit(Player, Duel->Enemy(), 70.f);
					++Duel->Action;
				}
				else if (Duel->Seen == 2) { Duel->Hit(Player, Duel->Enemy(), 45.f); }
			}
			if (!Duel->Done(Elapsed)) { return false; }
			const AShieldbreakCharacter* Player = Duel->Director.IsValid() ? Duel->Director->GetTrainee() : nullptr;
			Check(TEXT("Drills.Flow.D02"), Duel->Complete(2) && Player && !Player->GetHolsteredWeapon() && !Player->GetGrenadeCount());
			Check(TEXT("Drills.Scoring.LowAccuracy"), Duel->Complete(2) && Duel->Director->GetReasonCount(EDrillReason::LowAccuracy) > 0
				&& Duel->Director->GetHudState().Score < 900);
			Duel->End();
			return true;
		}, 26.f });

	const TSharedRef<FExercise> Melee = MakeShared<FExercise>();
	Steps.Add({ TEXT("Combat D09 melee"), [this, Melee]() { Melee->Begin(GetWorld(), TEXT("D09")); },
		[this, Melee](float Elapsed)
		{
			if (AShieldbreakCharacter* Player = Melee->Tick(Elapsed))
			{
				if (Melee->Seen == 1 && Melee->Action == 0)
				{
					AShieldbreakCharacter* Front = Melee->Enemy(TEXT("D09.DummyA"));
					Melee->Hit(Player, Front, 999.f);
					Check(TEXT("Drills.Damage.MeleeOnly"), Front && Front->IsAlive()
						&& Front->GetShieldHealth()->GetShield() == Front->GetShieldHealth()->GetMaxShield());
					Melee->Director->GetTraineeController()->SetControlRotation(FRotator(0, Melee->Director->GetCheckpoint().Yaw + 180.f, 0));
					Player->Melee();
					++Melee->Action;
				}
				else if (AShieldbreakCharacter* Target = Melee->Enemy(Melee->Seen == 3 ? TEXT("D09.DummyB") : TEXT("D09.DummyA")))
				{
					Melee->Director->GetTraineeController()->SetControlRotation((Target->GetActorLocation() - Player->GetActorLocation()).Rotation());
					if (Melee->Seen == 3 && Melee->Action == 0)
					{
						Player->SetActorLocation(Target->GetActorLocation() - Target->GetActorForwardVector() * 155.0);
						++Melee->Action;
					}
					Player->Melee();
				}
			}
			if (!Melee->Done(Elapsed)) { return false; }
			Check(TEXT("Drills.Flow.D09"), Melee->Complete(3) && Melee->Director->GetHudState().Score == 820);
			Check(TEXT("Drills.Scoring.MeleeWhiff"), Melee->Complete(3) && Melee->Director->GetReasonCount(EDrillReason::MeleeWhiff) == 1);
			Melee->End();
			return true;
		}, 26.f });

	const TSharedRef<FExercise> Swap = MakeShared<FExercise>();
	Steps.Add({ TEXT("Combat D10 swap and reload"), [this, Swap]() { Swap->Begin(GetWorld(), TEXT("D10")); },
		[this, Swap](float Elapsed)
		{
			if (AShieldbreakCharacter* Player = Swap->Tick(Elapsed))
			{
				const int32 Part = (Swap->Seen - 1) % 3;
				const float Age = Elapsed - Swap->Entered;
				if (Swap->Seen == 1 && Swap->Action == 0)
				{
					Swap->Director->GetTraineeController()->SetControlRotation(FRotator(65, 0, 0));
					Player->StartFire();
					++Swap->Action;
				}
				else if (Part == 0 && Swap->Action < 2 && Age > 0.35f)
				{
					Player->StopFire();
					if (Swap->Seen == 1) { Player->ReloadOrVent(); }
					Swap->Hit(Player, Swap->Enemy(), 70.f);
					Swap->Action = 2;
				}
				else if (Part == 1 && Age > (Swap->Seen == 2 ? 0.95f : 0.05f) && Swap->Action == 0)
				{
					Player->SwapWeapon();
					++Swap->Action;
				}
				else if (Part == 2) { Swap->Hit(Player, Swap->Enemy(), 60.f, true); }
			}
			if (!Swap->Done(Elapsed)) { return false; }
			Check(TEXT("Drills.Flow.D10"), Swap->Complete(9));
			Check(TEXT("Drills.Scoring.SwapReasons"), Swap->Complete(9) && Swap->Director->GetReasonCount(EDrillReason::SlowSwap) == 1
				&& Swap->Director->GetReasonCount(EDrillReason::ReloadedMidFight) == 1 && Swap->Director->GetHudState().Score == 937);
			Swap->End();
			return true;
		}, 26.f });

	const TSharedRef<FPrecision> Zoom = MakeShared<FPrecision>();
	Steps.Add({ TEXT("Combat D11 live pickup and zoom"), [this, Zoom]() { Zoom->Begin(GetWorld(), TEXT("D11")); },
		[this, Zoom](float Elapsed)
		{
			if (AShieldbreakCharacter* Player = Zoom->Tick(Elapsed))
			{
				switch (Zoom->Seen)
				{
				case 1:
					Player->SetZoomed(true);
					Zoom->Hit(Player, Zoom->Enemy(TEXT("D11.Near")), 115.f);
					break;
				case 2:
					if (!Player->bIsCrouched) { Player->StartCrouchOrSlide(); }
					else if (Zoom->Action == 0)
					{
						Player->SetZoomed(true);
						Zoom->Hit(Player, Zoom->Enemy(TEXT("D11.Mid")), 6.5f);
						++Zoom->Action;
					}
					break;
				case 3:
					if (Zoom->Action++ == 0) { Zoom->bDescoped = !Player->IsZoomed() && Player->GetShieldHealth()->GetShield() < Player->GetShieldHealth()->GetMaxShield(); }
					Player->SetZoomed(true);
					Zoom->Hit(Player, Zoom->Enemy(TEXT("D11.Mid")), 115.f);
					break;
				case 4:
					Zoom->Stand(Player, TEXT("D11.Pickup"));
					Player->Interact();
					Zoom->bPickup |= Cast<AWeapon_SniperRifle>(Player->GetCurrentWeapon()) != nullptr;
					break;
				case 5:
					if (Zoom->Action == 0)
					{
						bool bCycle = Player->GetZoomLevel() == 0;
						for (const int32 Level : { 1, 2, 0, 1, 2 })
						{
							Player->ToggleZoom();
							bCycle &= Player->GetZoomLevel() == Level;
						}
						Zoom->bCycle = bCycle;
						Zoom->Hit(Player, Zoom->Enemy(TEXT("D11.Far")), 60.f);
						++Zoom->Action;
					}
					else if (Elapsed - Zoom->Entered > 0.8f) { Zoom->Hit(Player, Zoom->Enemy(TEXT("D11.Far")), 180.f, true); }
					break;
				}
			}
			if (!Zoom->Done(Elapsed)) { return false; }
			Check(TEXT("Drills.Flow.D11"), Zoom->Complete(5) && Zoom->bPickup && Zoom->bCycle && Zoom->bDescoped);
			Check(TEXT("Drills.Scoring.SniperBody"), Zoom->Complete(5) && Zoom->Director->GetReasonCount(EDrillReason::SniperBody) == 1);
			Zoom->End();
			return true;
		}, 26.f });

	const TSharedRef<FThrow> Craft = MakeShared<FThrow>();
	Steps.Add({ TEXT("Combat D12 bounce and bank"), [this, Craft]() { Craft->Begin(GetWorld(), TEXT("D12")); },
		[this, Craft](float Elapsed)
		{
			if (AShieldbreakCharacter* Player = Craft->Tick(Elapsed))
			{
				const FVector Landing = (Craft->Count == 0 || (Craft->Count == 1 && Elapsed < Craft->Next)) ? Craft->Feet(TEXT("D12.Start")) + FVector(0, -1000, 0)
					: Craft->Seen == 1 ? Craft->Feet(TEXT("D12.Open"))
					: Craft->Seen == 2 ? (Craft->Feet(TEXT("D12.PairA")) + Craft->Feet(TEXT("D12.PairB"))) * 0.5
					: Craft->Feet(TEXT("D12.Bank"));
				Craft->ThrowAt(Player, Elapsed, Landing, Craft->Seen == 3);
			}
			if (!Craft->Done(Elapsed, 37.f)) { return false; }
			Check(TEXT("Drills.Flow.D12"), Craft->Complete(3) && Craft->bArmed && Craft->bWall && Craft->bEmpty && Craft->Count <= 12);
			Check(TEXT("Drills.Grenades.BounceFuse"), Craft->ShortFuse >= 1.f && Craft->ShortFuse < 1.25f,
				FString::Printf(TEXT("%.2f seconds after the first bounce"), Craft->ShortFuse));
			Check(TEXT("Drills.Scoring.FuseTooFar"), Craft->Complete(3) && Craft->Director->GetReasonCount(EDrillReason::FuseTooFar) >= 1);
			Craft->End();
			return true;
		}, 39.f });

	// Keep the test frag clear of every surface until its real maximum fuse expires.
	const TSharedRef<FThrow> Air = MakeShared<FThrow>();
	Steps.Add({ TEXT("Combat D12 maximum fuse"), [this, Air]() { Air->Begin(GetWorld(), TEXT("D12")); },
		[this, Air](float Elapsed)
		{
			if (AShieldbreakCharacter* Player = Air->Tick(Elapsed))
			{
				const FVector High = Air->Feet(TEXT("D12.Start")) + FVector(0, -1000, 650);
				Air->ThrowAt(Player, Elapsed, High, false);
				if (Air->Count > 0) { Air->Next = 30.f; }
				if (Air->Current.IsValid() && !Air->Current->HasExploded())
				{
					Air->Current->SetActorEnableCollision(false);
					Air->Current->SetActorLocation(High);
				}
			}
			const bool bTimedOut = Air->Done(Elapsed, 14.f);
			const bool bAirburst = Air->Director.IsValid() && Air->Director->GetReasonCount(EDrillReason::Airburst) == 1;
			if (!bAirburst && !bTimedOut) { return false; }
			const float Fuse = Elapsed - Air->ThrownAt - AShieldbreakGrenade::GetReleaseDelay();
			Check(TEXT("Drills.Scoring.Airburst"), bAirburst && !Air->bArmed && Air->Count == 1 && Fuse >= 3.9f && Fuse < 4.5f
				&& Air->Director->GetHudState().StepIndex == 0);
			Air->End();
			return true;
		}, 16.f });

	const TSharedRef<FThrow> Jump = MakeShared<FThrow>();
	Steps.Add({ TEXT("Combat D13 launch and ledge"), [this, Jump]() { Jump->Begin(GetWorld(), TEXT("D13")); },
		[this, Jump](float Elapsed)
		{
			if (AShieldbreakCharacter* Player = Jump->Tick(Elapsed))
			{
				const int32 Index = Jump->Director->GetHudState().StepIndex;
				if (Index == 0 && Jump->Count == 1)
				{
					Jump->bHealed = Player->GetShieldHealth()->GetShield() == Player->GetShieldHealth()->GetMaxShield() && Player->GetGrenadeCount() == 3;
				}
				if (Index < 2)
				{
					const bool bMiss = Jump->Count == 0 || (Jump->Count == 1 && Elapsed < Jump->Next);
					Jump->ThrowAt(Player, Elapsed, Jump->Feet(TEXT("D13.Start")) + FVector(bMiss ? 1200 : 25, 0, 0), false);
				}
				else
				{
					Jump->bLift |= Player->GetVelocity().Z > 0.0;
					// Check the landing gate independently of human air steering.
					if (Jump->Action++ == 0) { Jump->Stand(Player, TEXT("D13.Ledge")); }
				}
			}
			if (!Jump->Done(Elapsed)) { return false; }
			Check(TEXT("Drills.Flow.D13"), Jump->Complete(3) && Jump->bLift && Jump->bHealed && Jump->Count == 2);
			Check(TEXT("Drills.Scoring.NoLaunch"), Jump->Complete(3) && Jump->Director->GetReasonCount(EDrillReason::NoLaunch) == 1);
			Jump->End();
			return true;
		}, 26.f });

	const TSharedRef<FThrow> Empty = MakeShared<FThrow>();
	Steps.Add({ TEXT("Combat D13 two empty sets"), [this, Empty]() { Empty->Begin(GetWorld(), TEXT("D13")); },
		[this, Empty](float Elapsed)
		{
			if (AShieldbreakCharacter* Player = Empty->Tick(Elapsed))
			{
				Empty->bRefilled |= Empty->Count == 4 && Player->GetGrenadeCount() == 4;
				Empty->ThrowAt(Player, Elapsed, Empty->Feet(TEXT("D13.Start")) + FVector(1200, 0, 0), false);
			}
			if (!Empty->Done(Elapsed, 32.f)) { return false; }
			Check(TEXT("Drills.Flow.D13Exhausted"), Empty->Director.IsValid() && Empty->Director->GetState() == EDrillState::Failed
				&& Empty->bRefilled && Empty->Count == 8 && Empty->Director->GetReasonCount(EDrillReason::NoLaunch) == 8);
			Empty->End();
			return true;
		}, 34.f });
}
