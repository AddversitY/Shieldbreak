#include "Test/ShieldbreakNetworkTest.h"

#include "Shieldbreak.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/ShieldbreakGameMode.h"
#include "Game/ShieldbreakGameState.h"
#include "Game/ShieldbreakTeams.h"
#include "GameFramework/GameSession.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Player/ShieldbreakPlayerController.h"
#include "Player/ShieldbreakPlayerState.h"
#include "Player/ShieldbreakCharacter.h"
#include "Shield/ShieldHealthComponent.h"
#include "Weapons/ShieldbreakDamageTypes.h"
#include "Weapons/ShieldbreakWeapon.h"
#include "TimerManager.h"
#include "UObject/StrongObjectPtrTemplates.h"

// ---- -SBLagHitsTest (Tools/TestLagHits.ps1): what a lagged client sees hit, against what the server accepts ----

namespace ShieldbreakLagHitsPrivate
{
	// Crucible's clear lane on the -Y side: the client shoots along it at the host, who strafes across it.
	const FVector ShooterMark(-2400.f, -1440.f, 100.f);
	const FVector TargetMark(-1300.f, -1440.f, 100.f);
	constexpr float StrafeHalfWidth = 160.f;
	/** Shorter than a frame at the test's 60 FPS cap, so movement input and aim are refreshed every frame. */
	constexpr float DriveInterval = 0.005f;
	constexpr double PhaseSeconds = 12.0;
	constexpr double FlickSeconds = 1.0;
	constexpr double FlickDegrees = 60.0;
	const TCHAR* const PhaseNames[] = { TEXT("track"), TEXT("strafe"), TEXT("flick") };

	struct FServerState
	{
		TWeakObjectPtr<AShieldbreakCharacter> Shooter;
		TWeakObjectPtr<AShieldbreakCharacter> Target;
		double NextUpkeep = 0.0;
		float StrafeSign = 1.f;
	};

	struct FClientState
	{
		double FirstTick = -1.0;
		double ReadySince = -1.0;
		double PhaseStart = 0.0;
		int32 Phase = INDEX_NONE;
		float StrafeSign = 1.f;
		double PingSum = 0.0;
		int32 PingSamples = 0;
	};

	/** Walks back and forth across the lane. */
	void Strafe(AShieldbreakCharacter* Pawn, float& Sign)
	{
		const double Offset = Pawn->GetActorLocation().Y - ShooterMark.Y;
		if (Offset > StrafeHalfWidth) { Sign = -1.f; }
		else if (Offset < -StrafeHalfWidth) { Sign = 1.f; }
		Pawn->AddMovementInput(FVector::RightVector, Sign);
	}

	void DriveServer(AShieldbreakPlayerController* HostPC, FServerState& State, UShieldbreakLagHitRecorder* Recorder)
	{
		UWorld* World = HostPC->GetWorld();
		AShieldbreakCharacter* Target = Cast<AShieldbreakCharacter>(HostPC->GetPawn());
		AShieldbreakCharacter* Shooter = nullptr;
		for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
		{
			const APlayerController* Other = It->Get();
			if (Other && !Other->IsLocalController()) { Shooter = Cast<AShieldbreakCharacter>(Other->GetPawn()); }
		}
		if (!Target || !Shooter || !Target->IsAlive() || !Shooter->IsAlive()) { return; }

		if (State.Target.Get() != Target)
		{
			State.Target = Target;
			Target->OnTakeAnyDamage.AddDynamic(Recorder, &UShieldbreakLagHitRecorder::HandleDamage);
			const bool bPlaced = Target->TeleportTo(TargetMark, FRotator(0.f, 180.f, 0.f));
			UE_LOG(LogShieldbreak, Log, TEXT("LagHits server placed target=%s ok=%d"), *Target->GetName(), bPlaced ? 1 : 0);
		}
		if (State.Shooter.Get() != Shooter)
		{
			State.Shooter = Shooter;
			const IConsoleVariable* LagComp = IConsoleManager::Get().FindConsoleVariable(TEXT("sb.LagComp"));
			const IConsoleVariable* LagCompCap = IConsoleManager::Get().FindConsoleVariable(TEXT("sb.LagCompMaxMs"));
			UE_LOG(LogShieldbreak, Log, TEXT("LagHits server lag comp enabled=%d cap=%.0f"),
				LagComp ? LagComp->GetInt() : -1, LagCompCap ? LagCompCap->GetFloat() : -1.f);
			const bool bPlaced = Shooter->TeleportTo(ShooterMark, FRotator::ZeroRotator);
			UE_LOG(LogShieldbreak, Log, TEXT("LagHits server placed shooter=%s ok=%d"), *Shooter->GetName(), bPlaced ? 1 : 0);
		}
		Strafe(Target, State.StrafeSign);

		const double Now = World->GetTimeSeconds();
		if (Now < State.NextUpkeep) { return; }
		State.NextUpkeep = Now + 0.25;
		// The target never dies and the shooter never runs dry, so one gun's shot numbers cover the whole run.
		if (UShieldHealthComponent* Shield = Target->GetShieldHealth()) { Shield->GrantOvershield(Shield->GetMaxOvershield()); }
		if (AShieldbreakWeapon* Weapon = Shooter->GetCurrentWeapon()) { Weapon->AddReserveAmmo(36); }
	}

	/** Returns true once the run is over. */
	bool DriveClient(AShieldbreakPlayerController* PC, FClientState& State)
	{
		UWorld* World = PC->GetWorld();
		const double Now = World->GetTimeSeconds();
		if (State.FirstTick < 0.0) { State.FirstTick = Now; }

		AShieldbreakCharacter* Shooter = Cast<AShieldbreakCharacter>(PC->GetPawn());
		const AShieldbreakCharacter* Target = nullptr;
		for (TActorIterator<AShieldbreakCharacter> It(World); It; ++It)
		{
			if (*It != Shooter && It->IsAlive() && !ShieldbreakTeams::AreTeammates(Shooter, *It)) { Target = *It; }
		}
		const bool bReady = Shooter && Shooter->IsAlive() && Shooter->GetCurrentWeapon() && Target
			&& FVector::Dist2D(Shooter->GetActorLocation(), ShooterMark) < 500.0
			&& FVector::Dist2D(Target->GetActorLocation(), TargetMark) < 500.0;
		if (!bReady)
		{
			if (State.Phase != INDEX_NONE)
			{
				UE_LOG(LogShieldbreak, Error, TEXT("LagHits client failed: lost the shooter or the target mid-run."));
				return true;
			}
			State.ReadySince = -1.0;
			if (Now - State.FirstTick > 90.0)
			{
				UE_LOG(LogShieldbreak, Error, TEXT("LagHits client failed: the two players were never in place."));
				return true;
			}
			return false;
		}

		if (State.Phase == INDEX_NONE)
		{
			if (State.ReadySince < 0.0) { State.ReadySince = Now; }
			if (Now - State.ReadySince < 3.0) { return false; } // let the corrections from the teleport settle
		}
		if (State.Phase == INDEX_NONE || Now - State.PhaseStart >= PhaseSeconds)
		{
			Shooter->StopFire();
			++State.Phase;
			State.PhaseStart = Now;
			if (State.Phase >= static_cast<int32>(UE_ARRAY_COUNT(PhaseNames)))
			{
				UE_LOG(LogShieldbreak, Log, TEXT("LagHits client done ping=%.0f"), State.PingSamples > 0 ? State.PingSum / State.PingSamples : 0.0);
				return true;
			}
			UE_LOG(LogShieldbreak, Log, TEXT("LagHits client phase=%s"), PhaseNames[State.Phase]);
		}
		if (const AShieldbreakPlayerState* PlayerState = PC->GetPlayerState<AShieldbreakPlayerState>())
		{
			State.PingSum += PlayerState->GetPingInMilliseconds();
			++State.PingSamples;
		}

		// Aim where this machine draws the target. How stale that is under lag is what the test measures.
		FRotator Aim = (Target->GetActorLocation() + FVector(0.f, 0.f, 25.f) - Shooter->GetAimOrigin()).Rotation();
		bool bFire = true;
		if (State.Phase == 1)
		{
			Strafe(Shooter, State.StrafeSign);
		}
		else if (State.Phase == 2)
		{
			// Look well away, snap onto the target and fire at once: the server's view of the aim is still behind.
			const double InPhase = Now - State.PhaseStart;
			const double InFlick = FMath::Fmod(InPhase, FlickSeconds);
			bFire = InFlick >= 0.5 && InFlick < 0.7;
			if (InFlick < 0.5)
			{
				Aim.Yaw += static_cast<int32>(InPhase / FlickSeconds) % 2 == 0 ? FlickDegrees : -FlickDegrees;
			}
		}
		PC->SetControlRotation(Aim);
		const bool bFiring = Shooter->GetCurrentWeapon()->IsFiring();
		if (bFire && !bFiring) { Shooter->StartFire(); }
		else if (!bFire && bFiring) { Shooter->StopFire(); }
		return false;
	}

	void StartProbe(AShieldbreakPlayerController* TestController, UWorld* TestWorld)
	{
		const ENetMode NetMode = TestWorld->GetNetMode();
		if (NetMode != NM_Client && NetMode != NM_ListenServer) { return; } // the client's own world before it joins
		// NetEmulation.* are console commands, not variables, and shipping builds leave them out.
		UE_LOG(LogShieldbreak, Log, TEXT("LagHits NetEmulation.PktLag registered=%d"),
			IConsoleManager::Get().IsNameRegistered(TEXT("NetEmulation.PktLag")) ? 1 : 0);

		const TWeakObjectPtr<AShieldbreakPlayerController> WeakController(TestController);
		const TSharedRef<FTimerHandle> DriveTimer = MakeShared<FTimerHandle>();
		if (NetMode == NM_Client)
		{
			TestWorld->GetTimerManager().SetTimer(*DriveTimer, FTimerDelegate::CreateLambda([WeakController, DriveTimer, State = FClientState()]() mutable
			{
				AShieldbreakPlayerController* PC = WeakController.Get();
				UWorld* World = PC ? PC->GetWorld() : nullptr;
				if (World && DriveClient(PC, State)) { World->GetTimerManager().ClearTimer(*DriveTimer); }
			}), DriveInterval, true);
			return;
		}
		const TStrongObjectPtr<UShieldbreakLagHitRecorder> Recorder(NewObject<UShieldbreakLagHitRecorder>());
		TestWorld->GetTimerManager().SetTimer(*DriveTimer, FTimerDelegate::CreateLambda([WeakController, Recorder, State = FServerState()]() mutable
		{
			AShieldbreakPlayerController* HostPC = WeakController.Get();
			if (HostPC && HostPC->GetWorld()) { DriveServer(HostPC, State, Recorder.Get()); }
		}), DriveInterval, true);
		UE_LOG(LogShieldbreak, Log, TEXT("LagHits server ready"));
	}
}

void UShieldbreakLagHitRecorder::HandleDamage(AActor* DamagedActor, float Damage, const UDamageType* DamageType, AController* InstigatedBy, AActor* DamageCauser)
{
	const AShieldbreakWeapon* Weapon = Cast<AShieldbreakWeapon>(DamageCauser);
	if (Weapon && InstigatedBy && !InstigatedBy->IsLocalController())
	{
		UE_LOG(LogShieldbreak, Log, TEXT("LagHits server landed weapon=%s damage=%.1f"), *Weapon->GetClass()->GetName(), Damage);
	}
}

// ---- Entry point ----

void FShieldbreakNetworkTest::Start(AShieldbreakPlayerController* TestController)
{
	if (!TestController || !TestController->IsLocalController()) { return; }
	UWorld* TestWorld = TestController->GetWorld();
	if (!TestWorld) { return; }
	const TWeakObjectPtr<AShieldbreakPlayerController> WeakController(TestController);
	if (FParse::Param(FCommandLine::Get(), TEXT("SBShieldFeedbackTest")))
	{
		if (TestWorld->GetNetMode() == NM_Client)
		{
			UE_LOG(LogShieldbreak, Log, TEXT("ShieldFeedback: client ready."));
			return;
		}
		const TSharedRef<FTimerHandle> ImpactTimer = MakeShared<FTimerHandle>();
		TestWorld->GetTimerManager().SetTimer(*ImpactTimer, FTimerDelegate::CreateLambda([WeakController, ImpactTimer, Stage = -4]() mutable
		{
			AShieldbreakPlayerController* Host = WeakController.Get();
			UWorld* World = Host ? Host->GetWorld() : nullptr;
			const auto* State = World ? World->GetGameState<AShieldbreakGameState>() : nullptr;
			auto* Pawn = Host ? Cast<AShieldbreakCharacter>(Host->GetPawn()) : nullptr;
			if (!State || State->PlayerArray.Num() < 2 || !Pawn || !Pawn->GetShieldHealth()) { return; }
			UShieldHealthComponent* Shield = Pawn->GetShieldHealth();
			// Wait two seconds after the human joins, so the cosmetic receiver exists.
			if (Stage == 0 || Stage == 1 || Stage == 2 || Stage == 3 || Stage == 8)
			{
				const float Damage = Stage < 2 ? 20.f : Stage == 2 ? 40.f : 1.f;
				Shield->ApplyShieldbreakDamage(Damage, GetDefault<UDamageType_Ballistic>(), nullptr, Pawn);
				Pawn->ForceNetUpdate();
			}
			if (Stage == 4) { Shield->GrantOvershield(10.f); }
			if (++Stage > 8)
			{
				UE_LOG(LogShieldbreak, Log, TEXT("ShieldFeedback: probe completed (four impacts, one break; no health-only/decay impact)."));
				World->GetTimerManager().ClearTimer(*ImpactTimer);
			}
		}), 0.5f, true);
		return;
	}
	if (FParse::Param(FCommandLine::Get(), TEXT("SBLagHitsTest")))
	{
		ShieldbreakLagHitsPrivate::StartProbe(TestController, TestWorld);
		return;
	}
	if (!FParse::Param(FCommandLine::Get(), TEXT("SBNetworkTest"))) { return; }
	FTimerHandle ProbeTimer;
	if (TestWorld->GetNetMode() == NM_Client)
	{
		TestWorld->GetTimerManager().SetTimer(ProbeTimer, FTimerDelegate::CreateLambda([WeakController]()
		{
			if (AShieldbreakPlayerController* Probe = WeakController.Get())
			{
				UE_LOG(LogShieldbreak, Log, TEXT("NetTest: sending remote match-control probes."));
				Probe->SB_Bots(0);
				Probe->SB_Skill(3);
				Probe->SB_Map(TEXT("Spire"), TEXT("CTF"));
			}
		}), 3.f, false);
		return;
	}
	// Positive control: the actual listen host can change settings, but 16 requested bots
	// still cannot exceed the eight-player roster. The client must not change these values.
	TestWorld->GetTimerManager().SetTimer(ProbeTimer, FTimerDelegate::CreateLambda([WeakController]()
	{
		if (AShieldbreakPlayerController* Probe = WeakController.Get())
		{
			Probe->SB_Bots(16);
			Probe->SB_Skill(2);
		}
	}), 1.f, false);
	const TWeakObjectPtr<UWorld> WeakWorld(TestWorld);
	const TSharedRef<FTimerHandle> SnapshotTimer = MakeShared<FTimerHandle>();
	TestWorld->GetTimerManager().SetTimer(*SnapshotTimer, FTimerDelegate::CreateLambda([WeakWorld, SnapshotTimer, Samples = 0]() mutable
	{
		UWorld* SnapshotWorld = WeakWorld.Get();
		if (!SnapshotWorld) { return; }
		const AShieldbreakGameState* State = SnapshotWorld->GetGameState<AShieldbreakGameState>();
		const AShieldbreakGameMode* Rules = SnapshotWorld->GetAuthGameMode<AShieldbreakGameMode>();
		if (State && Rules)
		{
			int32 Humans = 0, Bots = 0, Red = 0, Blue = 0;
			for (const APlayerState* Entry : State->PlayerArray)
			{
				const AShieldbreakPlayerState* Player = Cast<AShieldbreakPlayerState>(Entry);
				if (!IsValid(Player) || Player->IsActorBeingDestroyed() || Player->IsOnlyASpectator()) { continue; }
				if (Player->IsABot()) { ++Bots; } else { ++Humans; }
				if (Player->GetTeamId() == ShieldbreakTeams::Red) { ++Red; }
				if (Player->GetTeamId() == ShieldbreakTeams::Blue) { ++Blue; }
			}
			UE_LOG(LogShieldbreak, Log, TEXT("NetTest roster humans=%d bots=%d red=%d blue=%d total=%d limit=%d requested=%d skill=%d map=%s mode=%d"),
				Humans, Bots, Red, Blue, Humans + Bots, Rules->GameSession ? Rules->GameSession->MaxPlayers : 0,
				Rules->GetBotCount(), Rules->GetBotSkill(), *Rules->GetMapId().ToString(), static_cast<int32>(Rules->GetGameType()));
		}
		if (++Samples >= 120) { SnapshotWorld->GetTimerManager().ClearTimer(*SnapshotTimer); }
	}), 2.f, true);
}
