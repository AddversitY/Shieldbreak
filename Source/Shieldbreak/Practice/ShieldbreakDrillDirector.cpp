#include "Practice/ShieldbreakDrillDirector.h"

#include "Shieldbreak.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/ShieldbreakGameMode.h"
#include "GameFramework/GameStateBase.h"
#include "Net/UnrealNetwork.h"
#include "Player/ShieldbreakCharacter.h"
#include "Player/ShieldbreakMovementComponent.h"
#include "Player/ShieldbreakPlayerController.h"
#include "Practice/ShieldbreakDrillCatalog.h"
#include "Practice/ShieldbreakDrillLogicCombat.h"
#include "Practice/ShieldbreakDrillLogicFinale.h"
#include "Practice/ShieldbreakDrillLogicMovement.h"
#include "Practice/ShieldbreakDrillLogicShield.h"
#include "Practice/ShieldbreakDrillLogicSandbox.h"
#include "Practice/ShieldbreakDrillTarget.h"
#include "Shield/ShieldHealthComponent.h"
#include "TimerManager.h"
#include "Weapons/ShieldbreakGrenade.h"
#include "Weapons/ShieldbreakWeaponClasses.h"

namespace ShieldbreakDrillDirectorPrivate
{
	constexpr float TickSeconds = 0.1f;
	constexpr float BriefingTimeout = 10.f;
	/** A movement key held since before the briefing starts the drill only after this long. */
	constexpr float BriefingHeldKeyDelay = 1.f;
	constexpr int32 CountdownSeconds = 3;
	/** Misses with one reason, in one step, before its hint shows. */
	constexpr int32 MissesBeforeHint = 2;

	/** D01 First Steps: four gates in order. */
	class FFirstStepsLogic final : public FShieldbreakDrillLogic
	{
	public:
		virtual bool Build(AShieldbreakDrillDirector& Director) override
		{
			for (const TCHAR* GateName : { TEXT("D01.Gate1"), TEXT("D01.Gate2"), TEXT("D01.Gate3"), TEXT("D01.Gate4") })
			{
				FDrillAnchorSet Anchor;
				AShieldbreakDrillGate* Gate = Director.ResolveAnchor(FName(GateName), Anchor) ? Director.PlaceGate(Anchor) : nullptr;
				if (!Gate)
				{
					return false;
				}
				Anchors.Add(Anchor);
				Gates.Add(Gate);
			}
			// Lit during the briefing, so the first thing to do is visible while reading. BeginStep arms it properly.
			Gates[0]->SetGateState(EDrillGateState::Active);
			Director.SetMarker(Gates[0]->GetMarkerLocation());
			return true;
		}

		virtual void BeginStep(const FDrillContext& Context) override
		{
			for (int32 Index = 0; Index < Gates.Num(); ++Index)
			{
				if (AShieldbreakDrillGate* Gate = Gates[Index].Get())
				{
					Gate->SetGateState(Index < Context.StepIndex ? EDrillGateState::Hidden
						: Index == Context.StepIndex ? EDrillGateState::Active : EDrillGateState::Upcoming);
				}
			}
			if (AShieldbreakDrillGate* Current = GetGate(Context.StepIndex))
			{
				Context.Director.SetMarker(Current->GetMarkerLocation());
			}
			if (Context.StepIndex > 0 && Anchors.IsValidIndex(Context.StepIndex))
			{
				// Die from here on and you come back at the gate you last passed, facing the next one.
				FDrillAnchorSet Back = Anchors[Context.StepIndex - 1];
				Back.Yaw = static_cast<float>((Anchors[Context.StepIndex].Location - Back.Location).Rotation().Yaw);
				Context.Director.SetCheckpoint(Back);
			}
		}

		virtual bool CheckStep(const FDrillContext& Context) override
		{
			const bool bSprintStep = Context.Step.StepId == FName(TEXT("Sprint"));
			const UShieldbreakMovementComponent* Movement = Context.Trainee->GetShieldbreakMovement();
			bSprinted |= bSprintStep && Movement && Movement->IsSprinting();

			const AShieldbreakDrillGate* Gate = GetGate(Context.StepIndex);
			if (!Gate || !Gate->HasEntered(Context.Trainee))
			{
				return false;
			}
			Splits.Add({ Context.Step.StepId, Context.StepElapsed, Context.Step.SplitPar });
			if (bSprintStep && !bSprinted)
			{
				Context.Director.NoteReason(EDrillReason::SprintNotUsed);
			}
			return true;
		}

		virtual bool OnTraineeDied(AShieldbreakDrillDirector& Director) override
		{
			Director.AddPenalty(TEXT("Respawn"));
			return false;
		}

		virtual void Score(FDrillScoreSheet& Sheet) override
		{
			int32 Slowest = INDEX_NONE;
			for (int32 Index = 0; Index < Splits.Num(); ++Index)
			{
				Sheet.Award(Splits[Index].StepId, Splits[Index].Seconds < Splits[Index].Par ? 100 : 0);
				if (Slowest == INDEX_NONE || Splits[Index].Seconds > Splits[Slowest].Seconds)
				{
					Slowest = Index;
				}
			}
			if (Slowest != INDEX_NONE)
			{
				Sheet.Notes.Add(FDrillResultLine(TEXT("Slowest gate"), FString::Printf(TEXT("Gate %d, %.1f s"), Slowest + 1, Splits[Slowest].Seconds)));
			}
		}

	private:
		struct FSplit
		{
			FName StepId;
			float Seconds = 0.f;
			float Par = 0.f;
		};

		AShieldbreakDrillGate* GetGate(int32 Index) const { return Gates.IsValidIndex(Index) ? Gates[Index].Get() : nullptr; }

		TArray<FDrillAnchorSet> Anchors;
		TArray<TWeakObjectPtr<AShieldbreakDrillGate>> Gates;
		TArray<FSplit> Splits;
		bool bSprinted = false;
	};
}

/** The runtime rules for a drill, or null while they are not written. Later phases add their drills here. */
static TUniquePtr<FShieldbreakDrillLogic> MakeShieldbreakDrillLogic(FName DrillId)
{
	if (DrillId == FName(TEXT("D01")))
	{
		return MakeUnique<ShieldbreakDrillDirectorPrivate::FFirstStepsLogic>();
	}
	if (TUniquePtr<FShieldbreakDrillLogic> Movement = MakeShieldbreakMovementDrillLogic(DrillId))
	{
		return Movement;
	}
	if (TUniquePtr<FShieldbreakDrillLogic> Shield = MakeShieldbreakShieldDrillLogic(DrillId))
	{
		return Shield;
	}
	if (IsShieldbreakSandboxDrill(DrillId))
	{
		return MakeShieldbreakSandboxDrillLogic(DrillId);
	}
	if (TUniquePtr<FShieldbreakDrillLogic> Combat = MakeShieldbreakCombatDrillLogic(DrillId))
	{
		return Combat;
	}
	return MakeShieldbreakFinaleDrillLogic(DrillId);
}

AShieldbreakDrillDirector::AShieldbreakDrillDirector()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = ShieldbreakDrillDirectorPrivate::TickSeconds;
	bReplicates = true;
	bAlwaysRelevant = true;
	SetCanBeDamaged(false);
}

void AShieldbreakDrillDirector::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AShieldbreakDrillDirector, HudState);
}

AShieldbreakDrillDirector* AShieldbreakDrillDirector::Find(const UWorld* World)
{
	if (!World)
	{
		return nullptr;
	}
	for (TActorIterator<AShieldbreakDrillDirector> It(const_cast<UWorld*>(World)); It; ++It)
	{
		if (IsValid(*It))
		{
			return *It;
		}
	}
	return nullptr;
}

void AShieldbreakDrillDirector::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UnbindTrainee();
	if (EndPlayReason == EEndPlayReason::Destroyed)
	{
		ClearStage();
		SetArenaPickupsAside(false);
		for (AShieldbreakDrillGate* Gate : SpareGates)
		{
			if (IsValid(Gate))
			{
				Gate->Destroy();
			}
		}
		SpareGates.Reset();
	}
	Super::EndPlay(EndPlayReason);
}

// ---- Control ----

bool AShieldbreakDrillDirector::CanStart(const FDrillDefinition* Definition) const
{
	return Definition && Definition->bLive;
}

bool AShieldbreakDrillDirector::BeginDrill(FName DrillId)
{
	const FDrillDefinition* Definition = ShieldbreakDrillCatalog::Find(DrillId);
	AShieldbreakGameMode* Rules = GetRules();
	if (!HasAuthority() || !Rules || !CanStart(Definition))
	{
		UE_LOG(LogShieldbreak, Warning, TEXT("Drill '%s' cannot be started."), *DrillId.ToString());
		return false;
	}
	Drill = Definition;
	Rules->SetActiveDrill(Drill->Id);
	StageAttempt();
	return true;
}

void AShieldbreakDrillDirector::RetryDrill()
{
	if (HasAuthority() && Drill)
	{
		StageAttempt();
	}
}

void AShieldbreakDrillDirector::AdvanceToNextDrill()
{
	if (HasAuthority() && Drill && HudState.State == EDrillState::Passed && HudState.bHasNextDrill)
	{
		BeginDrill(ShieldbreakDrillCatalog::Next(Drill->Id));
	}
}

void AShieldbreakDrillDirector::SkipDrill()
{
	if (!HasAuthority() || !Drill || HudState.State != EDrillState::Briefing || !HudState.bCanSkip)
	{
		return;
	}
	if (AShieldbreakPlayerController* PC = GetTraineeController())
	{
		FDrillRunResult Result;
		Result.AttemptId = ++LastAttemptId;
		Result.bSkipped = true;
		PC->ClientRecordDrillResult(Drill->Id, Result);
	}
	BeginDrill(ShieldbreakDrillCatalog::Next(Drill->Id));
}

void AShieldbreakDrillDirector::AbandonDrill()
{
	if (!HasAuthority())
	{
		return;
	}
	ClearStage();
	UnbindTrainee();
	SetArenaPickupsAside(false);
	Drill = nullptr;
	if (AShieldbreakCharacter* Trainee = GetTrainee(); Trainee && !HudState.DrillId.IsNone())
	{
		Trainee->GetShieldHealth()->ResetForDrill();
		ApplyLoadout(Trainee);
	}
	PendingRequest = EDrillRequest::None;
	HudState = FDrillHudState();
	PublishHud();
}

// ---- Staging ----

void AShieldbreakDrillDirector::StageAttempt()
{
	ClearStage();
	PendingRequest = EDrillRequest::None;
	bTraineeDied = false;
	StepMisses.Reset();
	AttemptMisses.Reset();
	ReasonTexts.Reset();
	Sheet = FDrillScoreSheet();

	HudState = FDrillHudState();
	HudState.DrillId = Drill->Id;
	HudState.StepCount = Drill->GetTotalSteps();
	HudState.TimeLimit = Drill->TimeLimit;
	HudState.bCanSkip = CanStart(ShieldbreakDrillCatalog::Find(ShieldbreakDrillCatalog::Next(Drill->Id)));
	// Even in the capstone, leave map pickups untouched until the duel starts.
	SetArenaPickupsAside(true);

	FDrillAnchorSet Start;
	const bool bHasStart = ResolveAnchor(Drill->StartAnchor, Start);
	if (bHasStart)
	{
		Checkpoint = Start;
	}
	ResetTrainee();

	Logic = MakeShieldbreakDrillLogic(Drill->Id);
	if (!bHasStart || !Logic || !Logic->Build(*this))
	{
		UE_LOG(LogShieldbreak, Warning, TEXT("Drill %s has no working setup (start anchor %s, rules %s)."), *Drill->Id.ToString(),
			bHasStart ? TEXT("found") : TEXT("missing"), Logic ? TEXT("failed to build") : TEXT("missing"));
		Logic.Reset();
	}
	EnterState(EDrillState::Briefing);
	UE_LOG(LogShieldbreak, Log, TEXT("Drill %s staged."), *Drill->Id.ToString());
}

void AShieldbreakDrillDirector::ClearStage()
{
	Logic.Reset();
	ClearSandboxLoadout();
	for (AShieldbreakDrillGate* Gate : Gates)
	{
		if (IsValid(Gate))
		{
			Gate->SetGateState(EDrillGateState::Hidden);
			SpareGates.Add(Gate);
		}
	}
	Gates.Reset();
	for (AActor* Actor : OwnedActors)
	{
		if (IsValid(Actor))
		{
			Actor->Destroy();
		}
	}
	OwnedActors.Reset();
}

void AShieldbreakDrillDirector::RepeatFrom(int32 Index)
{
	if (HasAuthority() && Drill && GetState() == EDrillState::Running && Drill->GetStep(Index) && Index <= HudState.StepIndex)
	{
		StartStep(Index);
	}
}

void AShieldbreakDrillDirector::ResetDrillPlayer()
{
	if (!HasAuthority() || !Drill) { return; }
	ClearSandboxLoadout();
	ResetTrainee();
}

void AShieldbreakDrillDirector::ReissueDrillLoadout()
{
	if (AShieldbreakCharacter* Player = GetTrainee(); HasAuthority() && Drill && Player)
	{
		ApplyLoadout(Player);
	}
}

void AShieldbreakDrillDirector::SetDuelInProgress(bool bFighting)
{
	if (!HasAuthority() || !Drill || Drill->Id != TEXT("D20")) { return; }
	SetArenaPickupsAside(!bFighting);
	HudState.bDuelInProgress = bFighting;
	PublishHud();
}

void AShieldbreakDrillDirector::ResetTrainee()
{
	AShieldbreakPlayerController* PC = GetTraineeController();
	AShieldbreakGameMode* Rules = GetRules();
	if (!PC || !Rules)
	{
		return;
	}

	AShieldbreakCharacter* Character = GetTrainee();
	FTransform Where;
	if (!Character)
	{
		// The game mode puts a drill player at the checkpoint, and takes them out of the respawn queue.
		Rules->RestartPlayer(PC);
		Character = GetTrainee();
	}
	else if (Rules->GetDrillSpawnTransform(PC, Where))
	{
		Character->StopFire();
		// A retry can reuse the pawn mid-slide or while a Power Jump is charged.
		Character->StopCrouchOrSlide();
		Character->ReleaseJump();
		Character->SetSprinting(false);
		Character->JumpBufferedUntil = -1.f;
		Character->bJumpOnLandPending = false;
		if (Character->IsAegisRaised())
		{
			Character->SetUsingEquipment(false);
		}
		if (UShieldbreakMovementComponent* Movement = Character->GetShieldbreakMovement())
		{
			Movement->JumpCharge = 0.f;
			Movement->StopMovementImmediately();
		}
		Character->SetActorLocation(Where.GetLocation(), false, nullptr, ETeleportType::TeleportPhysics);
		Character->SetActorRotation(Where.GetRotation());
		PC->SetControlRotation(Where.Rotator());
	}
	if (!Character)
	{
		return;
	}
	if (UShieldHealthComponent* ShieldHealth = Character->GetShieldHealth())
	{
		ShieldHealth->ResetForDrill();
	}
	ApplyLoadout(Character);
	BindTrainee();
}

void AShieldbreakDrillDirector::ApplyLoadout(AShieldbreakCharacter* Character) const
{
	// Fresh guns are the way to a full magazine and reserve: GiveWeapon adds to a free slot, and once both are taken it
	// replaces the gun in hand. The order below ends with the rifle in hand and the Sidearm holstered.
	// D07 leaves both slots empty, including on respawn. The next build re-gives the pair below.
	Character->bDrillDisarmed = Drill && Drill->Loadout == EDrillLoadout::NoFiring;
	if (Character->bDrillDisarmed)
	{
		// Do not bring a pending throw or a live frag from the previous stage into the safe room.
		Character->GetWorldTimerManager().ClearTimer(Character->GrenadeReleaseTimer);
		for (TActorIterator<AShieldbreakGrenade> It(GetWorld()); It; ++It)
		{
			if (It->GetOwner() == Character) { It->Destroy(); }
		}
		Character->SetZoomed(false);
		Character->DestroyInventory();
		Character->AddGrenades(Drill->Grenades - Character->GetGrenadeCount());
		return;
	}
	if (Drill && Drill->Loadout == EDrillLoadout::BattleRifleOnly)
	{
		Character->DestroyInventory();
		Character->GiveWeapon(AWeapon_BattleRifle::StaticClass());
	}
	else if (!Character->GetCurrentWeapon() || !Character->GetHolsteredWeapon())
	{
		Character->DestroyInventory();
		Character->GiveWeapon(AWeapon_BattleRifle::StaticClass());
		Character->GiveWeapon(AWeapon_Sidearm::StaticClass());
	}
	else
	{
		AShieldbreakWeapon* const OldHolstered = Character->GetHolsteredWeapon();
		Character->GiveWeapon(AWeapon_Sidearm::StaticClass());
		if (OldHolstered)
		{
			Character->EquipWeapon(OldHolstered);
		}
		Character->GiveWeapon(AWeapon_BattleRifle::StaticClass());
	}
	Character->AddGrenades((Drill ? Drill->Grenades : 2) - Character->GetGrenadeCount());
}

bool AShieldbreakDrillDirector::ResolveAnchor(FName AnchorName, FDrillAnchorSet& OutAnchor) const
{
	AShieldbreakGameMode* Rules = GetRules();
	return Rules && Rules->ResolveDrillAnchor(AnchorName, GetTraineeController(), OutAnchor);
}

AShieldbreakDrillGate* AShieldbreakDrillDirector::PlaceGate(const FDrillAnchorSet& Anchor)
{
	UWorld* const World = GetWorld();
	if (!HasAuthority() || !World)
	{
		return nullptr;
	}
	AShieldbreakDrillGate* Gate = nullptr;
	while (!Gate && SpareGates.Num() > 0)
	{
		Gate = SpareGates.Pop();
		Gate = IsValid(Gate) ? Gate : nullptr;
	}
	if (!Gate)
	{
		FActorSpawnParameters Params;
		Params.Owner = this;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Gate = World->SpawnActor<AShieldbreakDrillGate>(AShieldbreakDrillGate::StaticClass(), FTransform::Identity, Params);
	}
	if (Gate)
	{
		Gate->Place(Anchor.Location, Anchor.Yaw);
		Gates.Add(Gate);
	}
	return Gate;
}

void AShieldbreakDrillDirector::OwnActor(AActor* Actor)
{
	if (IsValid(Actor))
	{
		OwnedActors.AddUnique(Actor);
	}
}

void AShieldbreakDrillDirector::SetMarker(const FVector& WorldLocation)
{
	HudState.bShowMarker = true;
	HudState.MarkerLocation = WorldLocation;
	PublishHud();
}

void AShieldbreakDrillDirector::ClearMarker()
{
	HudState.bShowMarker = false;
	PublishHud();
}

// ---- Player ----

AShieldbreakPlayerController* AShieldbreakDrillDirector::GetTraineeController() const
{
	// Drills are a local session: the trainee is the player at this machine.
	const UWorld* World = GetWorld();
	AShieldbreakPlayerController* PC = World ? Cast<AShieldbreakPlayerController>(World->GetFirstPlayerController()) : nullptr;
	return PC && PC->IsLocalController() ? PC : nullptr;
}

AShieldbreakCharacter* AShieldbreakDrillDirector::GetTrainee() const
{
	const AShieldbreakPlayerController* PC = GetTraineeController();
	AShieldbreakCharacter* Character = PC ? Cast<AShieldbreakCharacter>(PC->GetPawn()) : nullptr;
	return Character && Character->IsAlive() ? Character : nullptr;
}

void AShieldbreakDrillDirector::BindTrainee()
{
	const AShieldbreakCharacter* Character = GetTrainee();
	UShieldHealthComponent* ShieldHealth = Character ? Character->GetShieldHealth() : nullptr;
	if (!ShieldHealth || ShieldHealth == BoundTrainee.Get())
	{
		return;
	}
	UnbindTrainee();
	BoundTrainee = ShieldHealth;
	ShieldHealth->OnDeath.AddUniqueDynamic(this, &AShieldbreakDrillDirector::HandleTraineeDeath);
}

void AShieldbreakDrillDirector::UnbindTrainee()
{
	if (UShieldHealthComponent* Old = BoundTrainee.Get())
	{
		Old->OnDeath.RemoveDynamic(this, &AShieldbreakDrillDirector::HandleTraineeDeath);
	}
	BoundTrainee.Reset();
}

void AShieldbreakDrillDirector::HandleTraineeDeath(AController* Killer)
{
	bTraineeDied = HudState.State == EDrillState::Running;
}

// ---- State machine ----

void AShieldbreakDrillDirector::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!HasAuthority() || !Drill)
	{
		return;
	}

	const EDrillRequest Requested = PendingRequest;
	PendingRequest = EDrillRequest::None;
	switch (Requested)
	{
	case EDrillRequest::Retry: if (HudState.IsShowingResults()) { RetryDrill(); return; } break;
	case EDrillRequest::Next: if (HudState.IsShowingResults()) { AdvanceToNextDrill(); return; } break;
	case EDrillRequest::Skip: SkipDrill(); return;
	default: break;
	}

	// A respawn is a new pawn: watch it, and give it the drill's guns and grenades.
	if (AShieldbreakCharacter* Trainee = GetTrainee(); Trainee && Trainee->GetShieldHealth() != BoundTrainee.Get())
	{
		ApplyLoadout(Trainee);
		BindTrainee();
	}

	switch (HudState.State)
	{
	case EDrillState::Briefing: TickBriefing(); break;
	case EDrillState::Countdown: TickCountdown(); break;
	case EDrillState::Running: TickRunning(); break;
	default: break;
	}
}

void AShieldbreakDrillDirector::EnterState(EDrillState NewState)
{
	HudState.State = NewState;
	StateStartTime = GetServerTime();
	bBriefingArmed = false;
	if (NewState == EDrillState::Countdown)
	{
		HudState.CountdownValue = ShieldbreakDrillDirectorPrivate::CountdownSeconds;
	}
	PublishHud();
}

void AShieldbreakDrillDirector::TickBriefing()
{
	using namespace ShieldbreakDrillDirectorPrivate;
	const AShieldbreakPlayerController* PC = GetTraineeController();
	const AShieldbreakCharacter* Trainee = GetTrainee();
	if (!PC || !Trainee || PC->IsMoveInputIgnored())
	{
		// No body yet, or the Esc menu is open: nobody is reading the prompt, so the 10 seconds wait.
		StateStartTime = GetServerTime();
		return;
	}
	const float Elapsed = GetServerTime() - StateStartTime;
	const UShieldbreakMovementComponent* Movement = Trainee->GetShieldbreakMovement();
	const bool bMoving = Movement && !Movement->GetCurrentAcceleration().IsNearlyZero();
	bBriefingArmed |= !bMoving || Elapsed >= BriefingHeldKeyDelay;
	if ((bMoving && bBriefingArmed) || Elapsed >= BriefingTimeout)
	{
		EnterState(EDrillState::Countdown);
	}
}

void AShieldbreakDrillDirector::TickCountdown()
{
	const float Elapsed = GetServerTime() - StateStartTime;
	const int32 Value = FMath::CeilToInt(ShieldbreakDrillDirectorPrivate::CountdownSeconds - Elapsed);
	if (Value > 0)
	{
		if (Value != HudState.CountdownValue)
		{
			HudState.CountdownValue = Value;
			PublishHud();
		}
		return;
	}
	HudState.CountdownValue = 0;
	HudState.RunStartServerTime = GetServerTime();
	EnterState(EDrillState::Running);
	StartStep(0);
}

void AShieldbreakDrillDirector::StartStep(int32 NewStepIndex)
{
	HudState.StepIndex = NewStepIndex;
	HudState.HintLine.Reset();
	HudState.StepMessage.Reset();
	HudState.bHideSecondary = false;
	StepStartTime = GetServerTime();
	StepMisses.Reset();
	AShieldbreakCharacter* Trainee = GetTrainee();
	if (Logic && Drill->GetStep(NewStepIndex))
	{
		Logic->BeginStep(MakeContext(Trainee));
	}
	PublishHud();
}

FDrillContext AShieldbreakDrillDirector::MakeContext(AShieldbreakCharacter* Trainee)
{
	const float Now = GetServerTime();
	return FDrillContext{ *this, *Drill, *Drill->GetStep(HudState.StepIndex), HudState.StepIndex, Trainee,
		Now - StepStartTime, Now - HudState.RunStartServerTime };
}

void AShieldbreakDrillDirector::TickRunning()
{
	if (bTraineeDied)
	{
		bTraineeDied = false;
		StepMisses.Reset();
		if (Logic && Logic->OnTraineeDied(*this))
		{
			FinishAttempt(false);
			return;
		}
	}
	if (Drill->TimeLimit > 0.f && GetServerTime() - HudState.RunStartServerTime >= Drill->TimeLimit)
	{
		FinishAttempt(false);
		return;
	}

	AShieldbreakCharacter* Trainee = GetTrainee();
	if (!Logic || !Trainee || !Drill->GetStep(HudState.StepIndex))
	{
		return;
	}
	const FDrillContext Context = MakeContext(Trainee);
	if (Logic->CheckStep(Context))
	{
		if (HudState.StepIndex + 1 >= HudState.StepCount)
		{
			FinishAttempt(true);
		}
		else
		{
			StartStep(HudState.StepIndex + 1);
		}
	}
	else if (Logic->HasFailed(Context))
	{
		FinishAttempt(false);
	}
}

// ---- Feedback and results ----

FString AShieldbreakDrillDirector::FormatFeedback(EDrillReason Reason, const FText& Value0, const FText& Value1) const
{
	const FText* Sentence = Drill ? Drill->FindFeedback(Reason) : nullptr;
	return Sentence ? FText::Format(*Sentence, Value0, Value1).ToString() : FString();
}

void AShieldbreakDrillDirector::NoteReason(EDrillReason Reason, const FText& Value0, const FText& Value1)
{
	++AttemptMisses.FindOrAdd(Reason);
	ReasonTexts.FindOrAdd(Reason) = FormatFeedback(Reason, Value0, Value1);
}

void AShieldbreakDrillDirector::ReportMiss(EDrillReason Reason, const FText& Value0, const FText& Value1)
{
	NoteReason(Reason, Value0, Value1);
	if (++StepMisses.FindOrAdd(Reason) >= ShieldbreakDrillDirectorPrivate::MissesBeforeHint)
	{
		HudState.HintLine = ReasonTexts.FindRef(Reason);
		PublishHud();
	}
}

void AShieldbreakDrillDirector::AddPenalty(FName PenaltyId, int32 Count)
{
	Sheet.Penalties.FindOrAdd(PenaltyId) += Count;
}

void AShieldbreakDrillDirector::SetStepMessage(const FText& Message, bool bClearHint)
{
	HudState.StepMessage = Message.ToString();
	HudState.bHideSecondary = true;
	if (bClearHint) { HudState.HintLine.Reset(); }
	PublishHud();
}

void AShieldbreakDrillDirector::FinishAttempt(bool bPassed)
{
	const float TimeTaken = GetServerTime() - HudState.RunStartServerTime;
	const int32 StepsDone = bPassed ? HudState.StepCount : HudState.StepIndex;
	if (Logic)
	{
		Logic->Score(Sheet);
	}
	// A failed attempt earns no time bonus, or giving up early would score better than trying.
	const FDrillScoreBreakdown Score = ShieldbreakDrillCatalog::ComputeScore(*Drill, StepsDone, bPassed ? TimeTaken : 2.f * Drill->Par,
		Sheet.Objectives, Sheet.Penalties);

	HudState.AttemptId = ++LastAttemptId;
	HudState.TimeTaken = TimeTaken;
	HudState.Score = Score.Total;
	HudState.Stars = ShieldbreakDrillCatalog::ComputeStars(bPassed, Score.Total, Logic && Logic->MeetsThreeStarRule());
	HudState.HintLine.Reset();
	HudState.bShowMarker = false;

	HudState.ResultLines.Reset();
	HudState.ResultLines.Add(FDrillResultLine(FString::Printf(TEXT("Steps %d / %d"), StepsDone, HudState.StepCount),
		FString::Printf(TEXT("+%d"), Score.Completion)));
	for (const FDrillObjectiveLine& Line : Drill->Objectives)
	{
		HudState.ResultLines.Add(FDrillResultLine(Line.Label.ToString(),
			FString::Printf(TEXT("+%d"), FMath::Clamp(Sheet.Objectives.FindRef(Line.Id), 0, Line.MaxPoints))));
	}
	HudState.ResultLines.Add(FDrillResultLine(TEXT("Time bonus"), FString::Printf(TEXT("+%d"), Score.TimeBonus)));
	for (const FDrillPenaltyLine& Line : Drill->Penalties)
	{
		const int32 Count = Sheet.Penalties.FindRef(Line.Id);
		if (Count > 0)
		{
			HudState.ResultLines.Add(FDrillResultLine(FString::Printf(TEXT("%s x%d"), *Line.Label.ToString(), Count),
				FString::Printf(TEXT("-%d"), ShieldbreakDrillCatalog::GetPenaltyTotal(Line, Count))));
		}
	}
	HudState.ResultLines.Append(Sheet.Notes);

	EDrillReason Most = EDrillReason::None;
	int32 MostCount = 0;
	for (const TPair<EDrillReason, int32>& Entry : AttemptMisses)
	{
		if (Entry.Value > MostCount)
		{
			Most = Entry.Key;
			MostCount = Entry.Value;
		}
	}
	HudState.ReasonLine = ReasonTexts.FindRef(Sheet.PrimaryReason == EDrillReason::None ? Most : Sheet.PrimaryReason);
	if (!bPassed && HudState.ReasonLine.IsEmpty() && Drill->TimeLimit > 0.f && TimeTaken >= Drill->TimeLimit)
	{
		HudState.ReasonLine = TEXT("Time ran out.");
	}
	HudState.bHasNextDrill = bPassed && HudState.bCanSkip;

	for (AShieldbreakDrillGate* Gate : Gates)
	{
		if (IsValid(Gate))
		{
			Gate->SetGateState(EDrillGateState::Hidden);
		}
	}

	// Recorded first, so the results panel can already show the new best when the HUD picks the state up.
	if (AShieldbreakPlayerController* PC = GetTraineeController())
	{
		FDrillRunResult Result;
		Result.AttemptId = HudState.AttemptId;
		Result.bPassed = bPassed;
		Result.Score = HudState.Score;
		Result.Stars = HudState.Stars;
		Result.TimeSeconds = TimeTaken;
		PC->ClientRecordDrillResult(Drill->Id, Result);
	}
	HudState.bDuelInProgress = false;
	EnterState(bPassed ? EDrillState::Passed : EDrillState::Failed);
	UE_LOG(LogShieldbreak, Log, TEXT("Drill %s %s: %d points, %d stars, %.1f s."), *Drill->Id.ToString(), bPassed ? TEXT("passed") : TEXT("failed"),
		HudState.Score, HudState.Stars, TimeTaken);
}

void AShieldbreakDrillDirector::PublishHud()
{
	++HudRevision;
	ForceNetUpdate();
}

void AShieldbreakDrillDirector::OnRep_DrillHud()
{
	++HudRevision;
}

AShieldbreakGameMode* AShieldbreakDrillDirector::GetRules() const
{
	const UWorld* World = GetWorld();
	return World ? World->GetAuthGameMode<AShieldbreakGameMode>() : nullptr;
}

float AShieldbreakDrillDirector::GetServerTime() const
{
	const UWorld* World = GetWorld();
	if (const AGameStateBase* State = World ? World->GetGameState() : nullptr)
	{
		return static_cast<float>(State->GetServerWorldTimeSeconds());
	}
	return World ? static_cast<float>(World->GetTimeSeconds()) : 0.f;
}
