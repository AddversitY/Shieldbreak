// The Slayer control must run before the first BeginDrillSession. The D18-D20
// steps can also be filtered and staged independently on Keel.
#include "Test/ShieldbreakSelfTest.h"

#include "AI/ShieldbreakBotController.h"
#include "Camera/CameraActor.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/ShieldbreakArena.h"
#include "Game/ShieldbreakGameMode.h"
#include "Game/ShieldbreakGameState.h"
#include "Game/ShieldbreakObjectives.h"
#include "GameFramework/HUD.h"
#include "Kismet/GameplayStatics.h"
#include "Player/ShieldbreakCharacter.h"
#include "Player/ShieldbreakMovementComponent.h"
#include "Player/ShieldbreakPlayerController.h"
#include "Practice/ShieldbreakDrillCatalog.h"
#include "Practice/ShieldbreakDrillDirector.h"
#include "Practice/ShieldbreakDrillProgress.h"
#include "Shield/ShieldHealthComponent.h"
#include "UI/ShieldbreakHUD.h"
#include "Weapons/ShieldbreakDamageTypes.h"
#include "Weapons/ShieldbreakPowerup.h"
#include "Weapons/ShieldbreakWeaponClasses.h"

void AShieldbreakSelfTest::BuildDrillMatchControl()
{
	Steps.Add({ TEXT("Drills.Regression.MatchFlow"), [this]()
	{
		ClearDummies();
		AShieldbreakGameMode* Rules = GetWorld()->GetAuthGameMode<AShieldbreakGameMode>();
		AShieldbreakGameState* Scores = GetWorld()->GetGameState<AShieldbreakGameState>();
		if (!Rules || !Scores || Rules->IsDrillMode() || !Rules->IsTeamGame() || Rules->GetGameType() != EShieldbreakGameType::Slayer)
		{
			Check(TEXT("Drills.Regression.MatchFlow"), false, TEXT("requires the initial Team Slayer world before drill staging"));
			return;
		}
		FDrillAnchorSet Where;
		Rules->ResolveDrillAnchor(TEXT("D02.Start"), GetWorld()->GetFirstPlayerController(), Where);
		A = SpawnTeamDummy(Where.Location + FVector(0, 0, 97), 0.f, 0);
		B = SpawnTeamDummy(Where.Location + FVector(400, 0, 97), 180.f, 1);
		Scores->AddTeamScore(0, Scores->GetScoreLimit() - 1 - Scores->GetTeamScore(0));
		const bool bBefore = !Rules->IsMatchOver() && Scores->GetTeamScore(0) + 1 == Scores->GetScoreLimit();
		if (A && B)
		{
			UGameplayStatics::ApplyDamage(B, 999.f, A->GetController(), A->GetCurrentWeapon(), UDamageType_Ballistic::StaticClass());
		}
		Check(TEXT("Drills.Regression.MatchFlow"), bBefore && B && !B->IsAlive() && Rules->IsMatchOver() && Scores->IsMatchOver()
			&& Scores->GetTeamScore(0) == Scores->GetScoreLimit());
		ClearDummies();
	}, [this](float Elapsed)
	{
		const AShieldbreakGameMode* Rules = GetWorld()->GetAuthGameMode<AShieldbreakGameMode>();
		return !Rules || !Rules->IsMatchOver(); // let the real banner and match reset finish
	}, 15.f });
}

namespace ShieldbreakFinaleTestsPrivate
{
	struct FTrial
	{
		TWeakObjectPtr<AShieldbreakDrillDirector> Director;
		int32 Seen = 0;
		float Changed = 0.f;

		void Begin(UWorld* World, FName Id)
		{
			AShieldbreakGameMode* Rules = World->GetAuthGameMode<AShieldbreakGameMode>();
			if (Rules && Rules->BeginDrillSession(Id)) { Director = AShieldbreakDrillDirector::Find(World); }
		}

		AShieldbreakCharacter* Tick(float Elapsed)
		{
			AShieldbreakCharacter* Player = Director.IsValid() ? Director->GetTrainee() : nullptr;
			if (!Player) { return nullptr; }
			const FDrillHudState& Hud = Director->GetHudState();
			if (Hud.State == EDrillState::Briefing && Elapsed > 0.4f) { Player->AddMovementInput(Player->GetActorForwardVector()); }
			if (Hud.State != EDrillState::Running) { return nullptr; }
			if (Seen == Hud.StepIndex) { ++Seen; Changed = Elapsed; }
			return Player;
		}

		AShieldbreakBotController* FindBot() const
		{
			for (TActorIterator<AShieldbreakBotController> It(Director->GetWorld()); It; ++It)
			{
				if (It->GetPawn()) { return *It; }
			}
			return nullptr;
		}

		void Stand(AShieldbreakCharacter* Player, FName Anchor) const
		{
			FDrillAnchorSet Spot;
			if (Director->ResolveAnchor(Anchor, Spot))
			{
				Player->GetShieldbreakMovement()->StopMovementImmediately();
				Player->SetActorLocation(Spot.Location + FVector(0, 0, Player->GetSimpleCollisionHalfHeight() + 5.f),
					false, nullptr, ETeleportType::TeleportPhysics);
			}
		}

		bool Done(float Elapsed, float Timeout) const
		{
			return !Director.IsValid() || Director->GetHudState().IsShowingResults() || Elapsed > Timeout;
		}

		bool PassedAll(int32 Count) const { return Director.IsValid() && Director->GetState() == EDrillState::Passed && Seen == Count; }

		void End()
		{
			if (Director.IsValid()) { Director->AbandonDrill(); }
			ShieldbreakDrillProgress::Reset();
		}
	};

	struct FTrackerRun : FTrial
	{
		bool bGuard = false, bBlip = false, bReset = false, bQuiet = false;
		float StopUntil = 0.f;
	};

	struct FParts : FTrial
	{
		bool bFlag = false, bHill = false, bBall = false, bContested = false;
		bool bDropped = false, bRecovered = false;
		float ContestedAt = -1.f;
	};

	struct FDuelRun : FTrial
	{
		int32 Played = 0;
		bool bTip = false, bMap = false, bFull = true;
	};
}

void AShieldbreakSelfTest::BuildFinaleDrillSteps()
{
	using namespace ShieldbreakFinaleTestsPrivate;
	const TSharedRef<FTrackerRun> Tracker = MakeShared<FTrackerRun>();
	Steps.Add({ TEXT("Finale D18 tracker and sentry"), [this, Tracker]() { Tracker->Begin(GetWorld(), TEXT("D18")); },
		[this, Tracker](float Elapsed)
		{
			if (AShieldbreakCharacter* Player = Tracker->Tick(Elapsed))
			{
				AShieldbreakBotController* Guard = Tracker->FindBot();
				if (Tracker->Seen == 1)
				{
					Player->SetSprinting(true);
					Player->AddMovementInput(FVector(0, 1, 0));
					Tracker->bGuard |= Guard && Guard->GetDrillOrder() == EDrillBotOrder::Sentry && Guard->GetSkill() == 2 && Guard->GetDrillContactTime() >= 0.f;
				}
				else if (Tracker->Seen == 2)
				{
					Player->SetSprinting(false);
					if (!Tracker->bReset)
					{
						Tracker->Stand(Player, TEXT("D18.End"));
						Tracker->bReset = true;
					}
					if (!Tracker->bBlip && Tracker->Director->GetReasonCount(EDrillReason::TrackerBlip) > 0)
					{
						Tracker->bBlip = true;
						Tracker->Stand(Player, TEXT("D18.End"));
						Tracker->StopUntil = Elapsed + 0.5f;
						Player->StartCrouchOrSlide();
					}
					if (Elapsed >= Tracker->StopUntil) { Player->AddMovementInput(FVector(0, -1, 0)); }
					Tracker->bQuiet |= Tracker->bBlip && Player->bIsCrouched && Player->GetVelocity().Size2D() > 200.0;
				}
				else if (Tracker->Director->GetReasonCount(EDrillReason::DidntWatchTracker) == 1
					&& Guard && Guard->GetPawn() && Guard->GetPawn()->GetVelocity().Size2D() > 350.0)
				{
					UGameplayStatics::ApplyDamage(Guard->GetPawn(), 6.5f, Player->GetController(), Player->GetCurrentWeapon(), UDamageType_Ballistic::StaticClass());
				}
			}
			if (!Tracker->Done(Elapsed, 28.f)) { return false; }
			const AShieldbreakHUD* HUD = GetDefault<AShieldbreakHUD>();
			Check(TEXT("Drills.Bots.Sentry"), Tracker->bGuard && Tracker->bQuiet && !HUD->ShowsTrackerMotion(FVector(260, 0, 0))
				&& HUD->ShowsTrackerMotion(FVector(300, 0, 0)) && HUD->ShowsTrackerMotion(FVector(0, 0, 150)));
			Check(TEXT("Drills.Flow.D18"), Tracker->PassedAll(3) && Tracker->Director->GetTrainee()
				&& Tracker->Director->GetTrainee()->GetShieldHealth()->GetHealth() == Tracker->Director->GetTrainee()->GetShieldHealth()->GetMaxHealth());
			Check(TEXT("Drills.Scoring.TrackerBlip"), Tracker->bBlip && Tracker->Director.IsValid()
				&& Tracker->Director->GetReasonCount(EDrillReason::TrackerBlip) == 1);
			Check(TEXT("Drills.Scoring.DidntWatchTracker"), Tracker->PassedAll(3)
				&& Tracker->Director->GetReasonCount(EDrillReason::DidntWatchTracker) == 1);
			Tracker->End();
			return true;
		}, 30.f });

	const TSharedRef<FParts> Parts = MakeShared<FParts>();
	Steps.Add({ TEXT("Finale D19 flag, contested hill and ball"), [this, Parts]() { Parts->Begin(GetWorld(), TEXT("D19")); },
		[this, Parts](float Elapsed)
		{
			if (AShieldbreakCharacter* Player = Parts->Tick(Elapsed))
			{
				const AShieldbreakCarriable* Held = Player->GetCarriedObjective();
				if (Parts->Seen == 1) { Parts->Stand(Player, TEXT("D19.EnemyFlag")); }
				else if (Parts->Seen == 2)
				{
					Parts->bFlag |= Held && Held->GetKind() == EShieldbreakCarriableKind::Flag && Cast<AWeapon_Sidearm>(Player->GetCurrentWeapon());
					if (Held && !Parts->bDropped)
					{
						// Use the real death/drop path. The same flag must be recoverable after respawn.
						Damage(Player, 999.f, UDamageType_Ballistic::StaticClass());
						Parts->bDropped = Held->IsDropped();
					}
					else if (!Held) { Parts->Stand(Player, TEXT("D19.EnemyFlag")); }
					else
					{
						Parts->bRecovered = Parts->bDropped;
						Parts->Stand(Player, TEXT("D19.HomeFlag"));
					}
				}
				else if (Parts->Seen == 3)
				{
					for (TActorIterator<AShieldbreakHill> It(GetWorld()); It; ++It)
					{
						Parts->bHill = true;
						Parts->Stand(Player, TEXT("D19.Hill"));
						if (It->GetControllingTeam() == AShieldbreakHill::ContestedTeam && Parts->ContestedAt < 0.f) { Parts->ContestedAt = Elapsed; }
					}
					if (Parts->ContestedAt >= 0.f && Elapsed - Parts->ContestedAt > 0.6f)
					{
						if (AShieldbreakBotController* Bot = Parts->FindBot())
						{
							Parts->bContested = true;
							UGameplayStatics::ApplyDamage(Bot->GetPawn(), 999.f, Player->GetController(), Player->GetCurrentWeapon(), UDamageType_Ballistic::StaticClass());
						}
					}
				}
				else
				{
					if (AShieldbreakBotController* Bot = Parts->FindBot()) { Bot->SetDrillOrder(EDrillBotOrder::Hold, FDrillOrderParams()); }
					if (Parts->Seen == 4) { Parts->Stand(Player, TEXT("D19.Ball")); }
					else { Parts->bBall |= Held && Held->GetKind() == EShieldbreakCarriableKind::Ball && !Player->CanFireWhileCarrying(); }
				}
			}
			if (!Parts->Done(Elapsed, 48.f)) { return false; }
			Check(TEXT("Drills.Flow.D19"), Parts->PassedAll(5) && Parts->bFlag && Parts->bHill && Parts->bBall && Elapsed - Parts->Changed >= 14.9f);
			Check(TEXT("Drills.Objectives.FlagRecovery"), Parts->PassedAll(5) && Parts->bRecovered
				&& Parts->Director->GetHudState().ResultLines.ContainsByPredicate([](const FDrillResultLine& Row) { return Row.Value == TEXT("+75"); }));
			Check(TEXT("Drills.Scoring.HillContested"), Parts->bContested && Parts->Director.IsValid()
				&& Parts->Director->GetReasonCount(EDrillReason::HillContested) > 0);
			Parts->End();
			bool bClear = true;
			for (TActorIterator<AShieldbreakCarriable> It(GetWorld()); It; ++It) { bClear = false; }
			for (TActorIterator<AShieldbreakHill> It(GetWorld()); It; ++It) { bClear = false; }
			Check(TEXT("Drills.Objectives.Teardown"), bClear && Parts->Director.IsValid() && Parts->Director->GetTrainee()
				&& !Parts->Director->GetTrainee()->GetCarriedObjective());
			return true;
		}, 50.f });

	for (int32 Won : { 1, 2, 3 })
	{
		const TSharedRef<FDuelRun> Ladder = MakeShared<FDuelRun>();
		Steps.Add({ FString::Printf(TEXT("Finale D20 ladder %d wins"), Won), [this, Ladder]() { Ladder->Begin(GetWorld(), TEXT("D20")); },
			[this, Ladder, Won](float Elapsed)
			{
				if (AShieldbreakCharacter* Player = Ladder->Tick(Elapsed))
				{
					const FDrillHudState& Hud = Ladder->Director->GetHudState();
					if (Hud.StepIndex > 0 && !Hud.bDuelInProgress && !Hud.StepMessage.IsEmpty()) { Ladder->bTip = true; }
					AShieldbreakBotController* Bot = Ladder->FindBot();
					if (Bot && Hud.bDuelInProgress && Bot->GetSkill() == Ladder->Played && Bot->GetDrillOrder() == EDrillBotOrder::Duel)
					{
						for (TActorIterator<AShieldbreakPowerup> It(GetWorld()); It; ++It)
						{
							Ladder->bMap |= It->GetOwner() != Ladder->Director.Get() && It->GetActorEnableCollision();
						}
						Ladder->bFull &= Player->GetShieldHealth()->GetShield() == Player->GetShieldHealth()->GetMaxShield()
							&& Player->GetCurrentWeapon() && Player->GetCurrentWeapon()->GetAmmoInMagazine() == Player->GetCurrentWeapon()->GetStats().MagazineSize;
						AShieldbreakCharacter* Enemy = Cast<AShieldbreakCharacter>(Bot->GetPawn());
						if (Enemy && Enemy->IsAlive())
						{
							const bool bWin = ++Ladder->Played <= Won;
							AShieldbreakCharacter* Attacker = bWin ? Player : Enemy;
							if (bWin) { Player->GetShieldHealth()->GrantOvershield(20.f); }
							UGameplayStatics::ApplyDamage(bWin ? Enemy : Player, 999.f, Attacker->GetController(), Attacker->GetCurrentWeapon(), UDamageType_Ballistic::StaticClass());
						}
					}
				}
				if (!Ladder->Done(Elapsed, 26.f)) { return false; }
				const bool bPlayed = Ladder->Director.IsValid() && Ladder->Played == 3 && Ladder->bFull && Ladder->bMap && Ladder->bTip;
				const bool bOutcome = bPlayed && (Won == 1 ? Ladder->Director->GetState() == EDrillState::Failed : Ladder->PassedAll(3));
				if (Won == 1)
				{
					Check(TEXT("Drills.Flow.D20Failed"), bOutcome);
					Check(TEXT("Drills.Scoring.DuelTip"), bOutcome && Ladder->Director->GetReasonCount(EDrillReason::StoodStill) == 2
						&& !Ladder->Director->GetHudState().ReasonLine.IsEmpty());
				}
				if (Won == 2) { Check(TEXT("Drills.Flow.D20"), bOutcome && Ladder->Director->GetHudState().Stars == 2); }
				if (Won == 3) { Check(TEXT("Drills.Scoring.D20Sweep"), bOutcome && Ladder->Director->GetHudState().Stars == 3
					&& Ladder->Director->GetHudState().Score == 1000 && Ladder->Director->GetHudState().ResultLines.Num() >= 10); }
				Ladder->End();
				return true;
			}, 28.f });
	}
}

// -game -SBSelfTest -SBDrillShots -ResX=1280 -ResY=720 -SBShotTag=drills
// Keep resolution under launch control. Each request needs a rendered frame before changing the view.
void AShieldbreakSelfTest::BuildDrillShotSteps()
{
	using namespace ShieldbreakFinaleTestsPrivate;
	ModeTag = TEXT("DrillShots");
	Steps.Add({ TEXT("Prepare Keel views"), [this]()
	{
		ShieldbreakDrillProgress::Reset();
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ChaseCamera = GetWorld()->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), FTransform::Identity, Params);
		if (APlayerController* Viewer = GetWorld()->GetFirstPlayerController())
		{
			if (ChaseCamera) { Viewer->SetViewTarget(ChaseCamera); }
			if (AHUD* Overlay = Viewer->GetHUD()) { Overlay->bShowHUD = false; }
		}
	}, nullptr });

	TArray<FName> Names;
	ShieldbreakDrillCatalog::GetAnchorNames(Names);
	for (const FName Name : Names)
	{
		const FString Label = TEXT("anchor_") + Name.ToString().Replace(TEXT("."), TEXT("_"));
		Steps.Add({ Label, [this, Name]()
		{
			const AShieldbreakArena* Arena = AShieldbreakArena::Find(GetWorld());
			FDrillAnchorSet Anchor;
			Phase = 0;
			if (!ChaseCamera || !Arena || !ShieldbreakDrillCatalog::ResolveAnchor(Arena->GetLayout(), Name, false, Anchor)) { return; }
			// Prefer looking along the route. For wall and corner pins use the clearest alternate angle.
			const FVector Focus = Arena->GetActorTransform().TransformPosition(Anchor.Location) + FVector(0.f, 0.f, 65.f);
			FVector Eye = Focus;
			float Best = 0.f;
			for (float Offset : { 0.f, 90.f, -90.f, 180.f })
			{
				const FVector Arm = FVector(0.f, 0.f, 220.f) - FRotator(0.f, Arena->GetActorRotation().Yaw + Anchor.Yaw + Offset, 0.f).Vector() * 420.f;
				FHitResult Block;
				FCollisionQueryParams Params(SCENE_QUERY_STAT(ShieldbreakDrillView), false);
				const float Space = GetWorld()->LineTraceSingleByChannel(Block, Focus, Focus + Arm, ECC_Visibility, Params)
					? FMath::Max(0.f, Block.Time - 0.08f) : 1.f;
				if (Space > Best) { Best = Space; Eye = Focus + Arm * Space; }
				if (Best >= 1.f) { break; }
			}
			if (Best <= 0.f) { return; }
			ChaseCamera->SetActorLocationAndRotation(Eye, (Focus - Eye).Rotation());
			Phase = 1;
		}, [this, Label](float Elapsed)
		{
			if (Phase == 1 && Elapsed >= 0.35f) { TakeShot(Label, false); Phase = 2; }
			if (Phase == 0) { Lines.Add(TEXT("WARN  No camera for ") + Label); return true; }
			return Phase == 2 && Elapsed >= 0.6f;
		} });
	}

	BuildDrillPageShot();

	for (const FName Id : { FName(TEXT("D01")), FName(TEXT("D07")), FName(TEXT("D08")) })
	{
		const TSharedRef<FTrial> Trial = MakeShared<FTrial>();
		Steps.Add({ TEXT("Drill HUD ") + Id.ToString(), [this, Id, Trial]()
		{
			Phase = 0;
			Mark = -1.f;
			if (APlayerController* Viewer = GetWorld()->GetFirstPlayerController())
			{
				if (AHUD* Overlay = Viewer->GetHUD()) { Overlay->bShowHUD = true; }
			}
			Trial->Begin(GetWorld(), Id);
			if (Trial->Director.IsValid() && Trial->Director->GetTrainee())
			{
				Trial->Director->GetTraineeController()->SetViewTarget(Trial->Director->GetTrainee());
			}
		}, [this, Id, Trial](float Elapsed)
		{
			if (Mark >= 0.f) { return Elapsed - Mark > 0.5f; }
			AShieldbreakDrillDirector* Director = Trial->Director.Get();
			if (!Director || Director->GetHudState().DrillId != Id || !Director->GetTrainee()) { return false; }
			const FDrillHudState& Hud = Director->GetHudState();
			if (Hud.State == EDrillState::Briefing)
			{
				if (Elapsed >= 0.5f && Id == TEXT("D01") && Phase == 0)
				{
					TakeShot(TEXT("drill_briefing"), true);
					Phase = 1;
				}
				if (Elapsed > 1.f) { Director->GetTrainee()->AddMovementInput(Director->GetTrainee()->GetActorForwardVector()); }
			}
			else if (Hud.State == EDrillState::Passed && Id == TEXT("D01"))
			{
				if (Phase == 1) { Phase = 2; Value0 = Elapsed; }
				if (Phase == 2 && Elapsed - Value0 > 0.6f) { TakeShot(TEXT("drill_results"), true); Mark = Elapsed; }
			}
			else if (Hud.State == EDrillState::Running)
			{
				if (Id == TEXT("D01") && Hud.StepIndex >= 0 && Hud.StepIndex < 4)
				{
					Trial->Stand(Director->GetTrainee(), FName(*FString::Printf(TEXT("D01.Gate%d"), Hud.StepIndex + 1)));
				}
				const UShieldHealthComponent* Shield = Director->GetTrainee()->GetShieldHealth();
				if (Shield && Hud.StepIndex == 1 && Id == TEXT("D07") && Shield->GetVentMarkerPosition() >= 0.46f)
				{
					TakeShot(TEXT("drill_vent"), true);
					Mark = Elapsed;
				}
				if (Shield && Hud.StepIndex == 1 && Id == TEXT("D08") && Shield->GetLastShieldBreakLocalTime() >= 0.f)
				{
					TakeShot(TEXT("drill_pulse"), true);
					Mark = Elapsed;
				}
			}
			return false;
		}, 22.f });
	}
	Steps.Add({ TEXT("End drill shots"), [this]()
	{
		if (AShieldbreakDrillDirector* Director = AShieldbreakDrillDirector::Find(GetWorld())) { Director->AbandonDrill(); }
		ShieldbreakDrillProgress::Reset();
	}, nullptr });
}
