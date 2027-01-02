#include "Test/ShieldbreakNetworkTest.h"

#if !UE_BUILD_SHIPPING

#include "Shieldbreak.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/ShieldbreakGameMode.h"
#include "Game/ShieldbreakTeams.h"
#include "HAL/IConsoleManager.h"
#include "Player/ShieldbreakCharacter.h"
#include "Player/ShieldbreakPlayerController.h"
#include "Shield/ShieldHealthComponent.h"
#include "TimerManager.h"
#include "Weapons/ShieldbreakWeaponClasses.h"

namespace ShieldbreakLagCompNetworkTestPrivate
{
	// The open lane on the south side of Crucible, clear of pickups and ramps.
	const FVector ShooterMark(-2400.0, -1440.0, 100.0);
	const FVector TargetMark(-1300.0, -1440.0, 100.0);
	constexpr double StrafeHalfWidth = 160.0;
	constexpr int32 ShotCount = 30;
	constexpr int32 MissEvery = 5;
	constexpr double WarmupSeconds = 5.0;
	constexpr double ShotInterval = 0.53;
	constexpr double MaxFixtureSeconds = 75.0;

	void StartHost(AShieldbreakPlayerController* Host, UWorld* World)
	{
		const TWeakObjectPtr<AShieldbreakPlayerController> WeakHost(Host);
		const TSharedRef<FTimerHandle> Timer = MakeShared<FTimerHandle>();
		World->GetTimerManager().SetTimer(*Timer, FTimerDelegate::CreateLambda(
			[WeakHost, Timer, TargetPawn = TWeakObjectPtr<AShieldbreakCharacter>(),
			ShooterPawn = TWeakObjectPtr<AShieldbreakCharacter>(), bPlaced = false, StrafeSign = 1.f, NextShield = 0.0]() mutable
		{
			AShieldbreakPlayerController* PC = WeakHost.Get();
			if (!PC) { return; }
			UWorld* HostWorld = PC->GetWorld();
			auto* Target = Cast<AShieldbreakCharacter>(PC->GetPawn());
			if (!bPlaced)
			{
				AShieldbreakCharacter* Shooter = nullptr;
				for (FConstPlayerControllerIterator It = HostWorld->GetPlayerControllerIterator(); It; ++It)
				{
					const APlayerController* Other = It->Get();
					if (Other && Other != PC) { Shooter = Cast<AShieldbreakCharacter>(Other->GetPawn()); }
				}
				if (!Target || !Shooter || !Shooter->GetCurrentWeapon()) { return; }

				IConsoleManager& Console = IConsoleManager::Get();
				const IConsoleVariable* Enabled = Console.FindConsoleVariable(TEXT("sb.LagComp"));
				const IConsoleVariable* Cap = Console.FindConsoleVariable(TEXT("sb.LagCompMaxMs"));
				const IConsoleVariable* Bias = Console.FindConsoleVariable(TEXT("sb.LagCompBiasMs"));
				if (!Enabled || !Cap || !Bias || !Target->GetShieldHealth() || ShieldbreakTeams::AreTeammates(Target, Shooter)
					|| !Shooter->GetCurrentWeapon()->IsA<AWeapon_BattleRifle>()
					|| !Target->TeleportTo(TargetMark, FRotator(0.0, 180.0, 0.0))
					|| !Shooter->TeleportTo(ShooterMark, FRotator::ZeroRotator))
				{
					UE_LOG(LogShieldbreak, Error, TEXT("LagCompSim FAIL: host could not set up the two-player fixture."));
					HostWorld->GetTimerManager().ClearTimer(*Timer);
					return;
				}
				TargetPawn = Target;
				ShooterPawn = Shooter;
				bPlaced = true;
				UE_LOG(LogShieldbreak, Log, TEXT("LagCompSim server placed mode=%d cap=%.0f bias=%.0f"),
					Enabled->GetInt(), Cap->GetFloat(), Bias->GetFloat());
			}

			if (!Target || Target != TargetPawn.Get() || !Target->IsAlive() || !ShooterPawn.IsValid() || !ShooterPawn->IsAlive())
			{
				UE_LOG(LogShieldbreak, Error, TEXT("LagCompSim FAIL: a fixture pawn died or was replaced."));
				HostWorld->GetTimerManager().ClearTimer(*Timer);
				return;
			}
			const double Side = Target->GetActorLocation().Y - TargetMark.Y;
			if (Side > StrafeHalfWidth) { StrafeSign = -1.f; }
			else if (Side < -StrafeHalfWidth) { StrafeSign = 1.f; }
			Target->AddMovementInput(FVector::RightVector, StrafeSign);

			const double Now = HostWorld->GetTimeSeconds();
			if (Now >= NextShield)
			{
				// Keep one live target for the entire run. Actual hits still deplete its overshield.
				UShieldHealthComponent* Shield = Target->GetShieldHealth();
				Shield->GrantOvershield(Shield->GetMaxOvershield());
				NextShield = Now + 0.1;
			}
		}), 0.01f, true);
	}
}

void FShieldbreakNetworkTest::StartLagCompProbe(AShieldbreakPlayerController* TestController)
{
	using namespace ShieldbreakLagCompNetworkTestPrivate;

	UWorld* World = TestController->GetWorld();
	if (World->GetNetMode() == NM_ListenServer)
	{
		const AShieldbreakGameMode* Rules = World->GetAuthGameMode<AShieldbreakGameMode>();
		if (Rules && Rules->GetMapId() == FName(TEXT("Crucible")) && Rules->GetBotCount() == 0)
		{
			StartHost(TestController, World);
			UE_LOG(LogShieldbreak, Log, TEXT("LagCompSim server ready"));
		}
		else
		{
			UE_LOG(LogShieldbreak, Error, TEXT("LagCompSim FAIL: use a Crucible listen match with zero bots."));
		}
		return;
	}
	if (World->GetNetMode() != NM_Client) { return; }

	const TWeakObjectPtr<AShieldbreakPlayerController> WeakController(TestController);
	const TSharedRef<FTimerHandle> Timer = MakeShared<FTimerHandle>();
	World->GetTimerManager().SetTimer(*Timer, FTimerDelegate::CreateLambda(
		[WeakController, Timer, Deadline = World->GetTimeSeconds() + MaxFixtureSeconds,
		TargetPawn = TWeakObjectPtr<AShieldbreakCharacter>(), ProbeWeapon = TWeakObjectPtr<AShieldbreakWeapon>(),
		NextShot = 0.0, Shots = 0]() mutable
	{
		AShieldbreakPlayerController* PC = WeakController.Get();
		if (!PC) { return; }
		UWorld* ClientWorld = PC->GetWorld();
		const double Now = ClientWorld->GetTimeSeconds();
		if (Now > Deadline)
		{
			UE_LOG(LogShieldbreak, Error, TEXT("LagCompSim FAIL: client timed out after %d shots."), Shots);
			ClientWorld->GetTimerManager().ClearTimer(*Timer);
			return;
		}
		const auto* Shooter = Cast<AShieldbreakCharacter>(PC->GetPawn());
		AShieldbreakWeapon* Weapon = Shooter ? Shooter->GetCurrentWeapon() : nullptr;
		if (NextShot == 0.0)
		{
			if (!Weapon || !Weapon->IsA<AWeapon_BattleRifle>() || Weapon->GetAmmoInMagazine() < ShotCount
				|| FVector::Dist2D(Shooter->GetActorLocation(), ShooterMark) > 50.0) { return; }
			for (TActorIterator<AShieldbreakCharacter> It(ClientWorld); It; ++It)
			{
				if (*It != Shooter && It->IsAlive() && FVector::Dist2D(It->GetActorLocation(), TargetMark) < 300.0)
				{
					TargetPawn = *It;
					break;
				}
			}
			if (!TargetPawn.IsValid()) { return; }
			ProbeWeapon = Weapon;
			NextShot = Now + WarmupSeconds;
		}
		const AShieldbreakCharacter* Target = TargetPawn.Get();
		if (!Weapon || Weapon != ProbeWeapon.Get() || !Shooter->IsAlive() || !Target || !Target->IsAlive())
		{
			UE_LOG(LogShieldbreak, Error, TEXT("LagCompSim FAIL: client lost a fixture pawn or the probe weapon."));
			ClientWorld->GetTimerManager().ClearTimer(*Timer);
			return;
		}

		// Track the replicated capsule. Every fifth shot aims above it as a known miss.
		const bool bIntentionalMiss = (Shots + 1) % MissEvery == 0;
		const FVector AimPoint = Target->GetActorLocation() + FVector(0.0, 0.0, bIntentionalMiss ? 185.0 : 20.0);
		PC->SetControlRotation((AimPoint - Shooter->GetAimOrigin()).Rotation());
		if (Now < NextShot || FMath::Abs(Target->GetVelocity().Y) < 450.0 || !Weapon->CanFireShotLocal()) { return; }

		// One round at a time gives both processes the same reliable RPC order. Use the normal prediction and shot RPC.
		Weapon->FireShotLocal();
		NextShot = Now + ShotInterval;
		if (++Shots == ShotCount)
		{
			UE_LOG(LogShieldbreak, Log, TEXT("LagCompSim client done shots=%d"), Shots);
			ClientWorld->GetTimerManager().ClearTimer(*Timer);
		}
	}), 0.01f, true);
}

#endif
