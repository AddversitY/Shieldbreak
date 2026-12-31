// Runs a guided practice drill: stages it on the map, walks the Briefing > Countdown > Running > Passed/Failed state
// machine, scores it and tells the HUD. Lives on the server and exists only in drill mode.
//
// Adding a drill's rules (the catalog already has its text, steps and scoring table):
//  1. Derive from FShieldbreakDrillLogic: place things in Build, answer each step's CheckId in CheckStep, and fill the
//     objective lines in Score. A new instance is made for every attempt, so member variables need no reset code.
//  2. Return it from MakeShieldbreakDrillLogic (ShieldbreakDrillDirector.cpp) for the drill's id.
//  3. Set bLive on the drill's definition in the catalog.
// The logic only watches the game (component delegates, movement queries, hit flags). It never scripts the player.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Practice/ShieldbreakDrillTypes.h"
#include "ShieldbreakDrillDirector.generated.h"

class AShieldbreakCharacter;
class AShieldbreakDrillDirector;
class AShieldbreakDrillGate;
class AShieldbreakGameMode;
class AShieldbreakPlayerController;
class UShieldHealthComponent;

/** What a step check gets to look at. Valid only for the call. */
struct FDrillContext
{
	AShieldbreakDrillDirector& Director;
	const FDrillDefinition& Drill;
	const FDrillStepDef& Step;
	/** Over all cycles: Step is Drill.Steps[StepIndex % Drill.Steps.Num()]. */
	int32 StepIndex = 0;
	/** The player's living pawn. Never null in CheckStep. */
	AShieldbreakCharacter* Trainee = nullptr;
	/** Seconds in this step, and in Running. */
	float StepElapsed = 0.f;
	float RunElapsed = 0.f;
};

/** Collects what an attempt earned. Lines are capped by the catalog's table when the score is computed. */
struct FDrillScoreSheet
{
	TMap<FName, int32> Objectives;
	TMap<FName, int32> Penalties;
	/** Extra rows for the results panel, e.g. the slowest gate. */
	TArray<FDrillResultLine> Notes;
	/** Some scoring tables choose feedback by points lost instead of frequency. */
	EDrillReason PrimaryReason = EDrillReason::None;

	void Award(FName ObjectiveId, int32 Points) { Objectives.FindOrAdd(ObjectiveId) += Points; }
};

/** One attempt at one drill. */
class SHIELDBREAK_API FShieldbreakDrillLogic
{
public:
	virtual ~FShieldbreakDrillLogic() = default;

	/** Places gates, targets and pickups. The player is already reset and at the start. False = it cannot be staged here. */
	virtual bool Build(AShieldbreakDrillDirector& Director) = 0;
	/** The step became current (for the first step, when Running starts). */
	virtual void BeginStep(const FDrillContext& Context) {}
	/** 10 times a second while Running with a living player. True completes the step. */
	virtual bool CheckStep(const FDrillContext& Context) = 0;
	/** Something other than the time limit ended it: out of cycles, out of ammo. */
	virtual bool HasFailed(const FDrillContext& Context) { return false; }
	/** The player died while Running. True fails the drill; false lets them respawn at the checkpoint. */
	virtual bool OnTraineeDied(AShieldbreakDrillDirector& Director) { return false; }
	/** The attempt is over: award the objective lines. Penalties were already counted with AddPenalty. */
	virtual void Score(FDrillScoreSheet& Sheet) = 0;
	virtual bool MeetsThreeStarRule() const { return true; }
};

UCLASS(NotPlaceable, Transient)
class SHIELDBREAK_API AShieldbreakDrillDirector : public AActor
{
	GENERATED_BODY()

public:
	AShieldbreakDrillDirector();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void Tick(float DeltaSeconds) override;

	static AShieldbreakDrillDirector* Find(const UWorld* World);

	// ---- Server: control ----

	/** Tears down whatever is up and stages this drill in place. False (and nothing changes) if it cannot be started. */
	bool BeginDrill(FName DrillId);
	/** The same drill again from its briefing. */
	void RetryDrill();
	/** The next drill in teaching order, in place: no travel. Does nothing unless the last attempt passed. */
	void AdvanceToNextDrill();
	/** From the briefing: marks the drill skipped, which unlocks the next one, and stages that. */
	void SkipDrill();
	/** Clears the stage. Leaving the match is the menu's job. */
	void AbandonDrill();

	/** From player input: carried out on the next tick, because rebuilding replaces weapons that are reading the same press. */
	void Request(EDrillRequest NewRequest) { PendingRequest = NewRequest; }

	// ---- Server: for drill logic ----

	/** World space and on the player's half. False if the anchor is unknown. */
	bool ResolveAnchor(FName AnchorName, FDrillAnchorSet& OutAnchor) const;
	/** A pooled gate, placed and Upcoming. Hidden again on teardown. */
	AShieldbreakDrillGate* PlaceGate(const FDrillAnchorSet& Anchor);
	/** Bots, targets and pickups a drill spawned: destroyed on teardown. */
	void OwnActor(AActor* Actor);
	/** Where the player comes back after dying (feet height). Building a drill sets it to the start anchor. */
	void SetCheckpoint(const FDrillAnchorSet& Anchor) { Checkpoint = Anchor; }
	const FDrillAnchorSet& GetCheckpoint() const { return Checkpoint; }
	void SetMarker(const FVector& WorldLocation);
	void ClearMarker();
	/** Repeat a sequence after an invalid finish, without resetting the attempt clock or score. */
	void RepeatFrom(int32 Index);
	/** In-session resets for a new round, duel or objective. */
	void ResetDrillPlayer();
	void ReissueDrillLoadout();
	void SetDuelInProgress(bool bFighting);
	/** Counts a miss. From the second one with the same reason in a step, its sentence shows under the prompt. */
	void ReportMiss(EDrillReason Reason, const FText& Value0 = FText::GetEmpty(), const FText& Value1 = FText::GetEmpty());
	/** Like ReportMiss, but for the results panel only. */
	void NoteReason(EDrillReason Reason, const FText& Value0 = FText::GetEmpty(), const FText& Value1 = FText::GetEmpty());
	void AddPenalty(FName PenaltyId, int32 Count = 1);
	/** Between repetitions. Empty restores the input prompt without repeating its first-cycle explanation. */
	void SetStepMessage(const FText& Message, bool bClearHint = false);
	int32 GetReasonCount(EDrillReason Reason, bool bThisStep = false) const
	{
		return bThisStep ? StepMisses.FindRef(Reason) : AttemptMisses.FindRef(Reason);
	}

	AShieldbreakPlayerController* GetTraineeController() const;
	/** The player's living pawn, or null. */
	AShieldbreakCharacter* GetTrainee() const;

	// ---- Queries ----

	const FDrillHudState& GetHudState() const { return HudState; }
	/** Changes with every HUD update on this machine; the HUD rebuilds its cached text when it moves. */
	int32 GetHudRevision() const { return HudRevision; }
	EDrillState GetState() const { return HudState.State; }
	const FDrillDefinition* GetDrill() const { return Drill; }
	/** Gates in use, in the order the drill placed them. */
	const TArray<TObjectPtr<AShieldbreakDrillGate>>& GetGates() const { return Gates; }

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	bool CanStart(const FDrillDefinition* Definition) const;
	/** Resets the player and the stage and goes to Briefing. */
	void StageAttempt();
	void ClearStage();
	/** Alive: moved and restored in place. Dead or gone: a fresh pawn through the game mode. */
	void ResetTrainee();
	void ApplyLoadout(AShieldbreakCharacter* Character) const;
	void BindTrainee();
	void UnbindTrainee();
	UFUNCTION() void HandleTraineeDeath(AController* Killer);

	void EnterState(EDrillState NewState);
	void TickBriefing();
	void TickCountdown();
	void TickRunning();
	void StartStep(int32 NewStepIndex);
	void FinishAttempt(bool bPassed);
	/** Sends HudState to the HUD here and on clients. */
	void PublishHud();
	UFUNCTION() void OnRep_DrillHud();

	FDrillContext MakeContext(AShieldbreakCharacter* Trainee);
	FString FormatFeedback(EDrillReason Reason, const FText& Value0, const FText& Value1) const;
	AShieldbreakGameMode* GetRules() const;
	float GetServerTime() const;

	UPROPERTY(ReplicatedUsing = OnRep_DrillHud)
	FDrillHudState HudState;
	int32 HudRevision = 0;

	/** Points into the catalog, which lives for the whole session. */
	const FDrillDefinition* Drill = nullptr;
	TUniquePtr<FShieldbreakDrillLogic> Logic;
	FDrillAnchorSet Checkpoint;

	UPROPERTY(Transient) TArray<TObjectPtr<AShieldbreakDrillGate>> Gates;
	UPROPERTY(Transient) TArray<TObjectPtr<AShieldbreakDrillGate>> SpareGates;
	UPROPERTY(Transient) TArray<TObjectPtr<AActor>> OwnedActors;
	TWeakObjectPtr<UShieldHealthComponent> BoundTrainee;

	EDrillRequest PendingRequest = EDrillRequest::None;
	float StateStartTime = 0.f;
	float StepStartTime = 0.f;
	/** Movement input counts once it has been seen idle, so keys still held from the last attempt do not skip the briefing. */
	bool bBriefingArmed = false;
	bool bTraineeDied = false;
	int32 LastAttemptId = 0;

	TMap<EDrillReason, int32> StepMisses;
	TMap<EDrillReason, int32> AttemptMisses;
	/** The latest filled-in sentence per reason, for the results panel. */
	TMap<EDrillReason, FString> ReasonTexts;
	FDrillScoreSheet Sheet;

	void SetArenaPickupsAside(bool bSetAside);
	void ClearSandboxLoadout();
	TArray<TWeakObjectPtr<AActor>> SuspendedPickups;
};
