// Guided practice drills: the shared data types. A drill is static data (FDrillDefinition, in
// Practice/ShieldbreakDrillCatalog.cpp) plus a small rules object (FShieldbreakDrillLogic, in
// Practice/ShieldbreakDrillDirector.h) that watches the real game. Drills are FName ids (D01..D20), not an enum,
// so the list can grow without touching these types.

#pragma once

#include "CoreMinimal.h"
#include "ShieldbreakDrillTypes.generated.h"

/** The attempt state machine: Briefing > Countdown > Running > Passed or Failed. None = no drill is up. */
UENUM()
enum class EDrillState : uint8
{
	None,
	/** Not timed: the player reads the prompt. Ends on their first movement input or after 10 s. */
	Briefing,
	Countdown,
	/** The only state in which the attempt timer runs and step checks are evaluated. */
	Running,
	Passed,
	Failed
};

/** What the player can ask the director for between attempts. */
enum class EDrillRequest : uint8 { None, Retry, Next, Skip };

/** Why an attempt at a step missed. Each drill's Feedback table turns the ones it uses into one plain sentence. */
enum class EDrillReason : uint8
{
	None,
	// Movement (D01-D05)
	SprintNotUsed,
	SlideSlow,
	SlideExitedEarly,
	CarryLanded,
	NoSlideBeforeJump,
	JumpedFlat,
	PowerReleasedEarly,
	PowerNotCrouched,
	// Shield (D06-D08)
	PeekedEarly,
	StoodInOpen,
	VentEarly,
	VentLate,
	VentWrongTime,
	PulseLate,
	PulseNoMelee,
	PulseOutOfRange,
	// Combat (D02, D09-D13)
	LowAccuracy,
	StoodStill,
	MeleeWhiff,
	NotBehind,
	SlowSwap,
	ReloadedMidFight,
	UnzoomedHits,
	SniperBody,
	FuseTooFar,
	Airburst,
	NoLaunch,
	JumpMistimed,
	// Sandbox (D14-D17). ChargeTelegraphed is reserved by the spec until a target can really dodge, so it is not here.
	RocketSelfHit,
	DirectHitHabit,
	EarlyRelease,
	TankedRocket,
	BarrierDrained,
	CamoSpotted,
	OvershieldWasted,
	// Tracker, objectives, capstone (D18-D20)
	TrackerBlip,
	DidntWatchTracker,
	FlagRoute,
	HillContested,
	DiedRecharging,
	Count
};

/**
 * What a drill opponent does (spec 6.3). Duel is the default and means "no order": the bot plays exactly as in a normal
 * match. The controller ticks Hold, StrafeOnly and Sentry. The shield lessons tick ScriptedPressure and PulsePartner
 * on the director clock with autonomous AI disabled, so only one source can fire the partner's shots.
 */
enum class EDrillBotOrder : uint8
{
	Duel,
	/** Stand still, no fire. */
	Hold,
	/** The normal combat strafe, firing only if Params.bFire. */
	StrafeOnly,
	/** Fire until the player's shield breaks, then hold. */
	ScriptedPressure,
	/** Timed bursts that pop the shield and never touch health. */
	PulsePartner,
	/** Stationary; sees only what the motion tracker rules would show. */
	Sentry,
	/** Walk to Params.Target, fight normally on sight. */
	ContestPowerup
};

struct FDrillOrderParams
{
	bool bFire = false;
	/** Stretches the pause between shots (existing fire discipline; never a damage scale). */
	float FireIntervalScale = 1.f;
	float StrafeScale = 1.f;
	/** Follow one straight leg instead of reversing randomly (crossing / hill entry). */
	bool bWalkToTarget = false;
	/** PulsePartner: seconds between shield pops. */
	float Cadence = 0.f;
	/** ContestPowerup: where to go (feet, world space). */
	FVector Target = FVector::ZeroVector;
	/** Hold: face the player, or keep FacingYaw (D09's turned dummy). */
	bool bFacePlayer = true;
	float FacingYaw = 0.f;
};

/**
 * One on-screen prompt. Kbm may hold {BindingId} tokens (UShieldbreakInputSet ids), which the HUD replaces with the
 * player's own key. Pad strings are literal, because controller buttons are fixed. Text in [brackets] draws in amber.
 */
struct FDrillPrompt
{
	FText Kbm;
	FText Pad;
	/** Optional "why" line under the prompt. Hidden when the new-player tips setting is off. May hold tokens too. */
	FText Secondary;
};

struct FDrillStepDef
{
	FName StepId;
	/** Which signal completes the step; the drill's logic switches on it. */
	FName CheckId;
	FDrillPrompt Prompt;
	/** Seconds in which this step counts as quick, for drills that score splits. 0 = not used. */
	float SplitPar = 0.f;
};

/** The corrective sentence for a reason code. {0} and {1} are filled in by AShieldbreakDrillDirector::ReportMiss. */
struct FDrillFeedback
{
	EDrillReason Reason = EDrillReason::None;
	FText Text;
};

/** One line of a drill's objective table. A drill's lines always add up to 400. */
struct FDrillObjectiveLine
{
	FName Id;
	FText Label;
	int32 MaxPoints = 0;
};

struct FDrillPenaltyLine
{
	FName Id;
	FText Label;
	/** Points lost each time. */
	int32 Points = 0;
	/** Most this line can cost in one attempt; 0 = no limit. */
	int32 MaxTotal = 0;
};

enum class EDrillLoadout : uint8
{
	/** Battle Rifle in hand, Sidearm holstered: the normal spawn. */
	Standard,
	BattleRifleOnly,
	/** No firing (D07: the drill is about the vent key). */
	NoFiring
};

struct FDrillDefinition
{
	FName Id;
	/** The drill that unlocks this one. None for the first. */
	FName Prerequisite;
	FText Name;
	FText Teaches;
	/** The one-line briefing. */
	FText Goal;
	/** Seconds. The time bonus is full at or under Par and gone at twice Par. */
	float Par = 60.f;
	/** Running time after which the attempt fails; 0 = no time limit. */
	float TimeLimit = 0.f;
	EDrillLoadout Loadout = EDrillLoadout::Standard;
	int32 Grenades = 2;
	FName StartAnchor;
	TArray<FDrillStepDef> Steps;
	/** How many times the step list is played through to pass (D07's three vents). At least 1. */
	int32 Cycles = 1;
	/** Attempts at a cycle before the drill fails; 0 = not limited. */
	int32 MaxCycles = 0;
	TArray<FDrillObjectiveLine> Objectives;
	TArray<FDrillPenaltyLine> Penalties;
	TArray<FDrillFeedback> Feedback;
	/** Extra condition for the third star, or empty. The logic answers it (MeetsThreeStarRule). */
	FText ThreeStarRule;
	/** False while the drill's runtime rules are not written: it is listed, but it cannot be started. */
	bool bLive = false;

	int32 GetTotalSteps() const { return Steps.Num() * FMath::Max(1, Cycles); }
	const FDrillStepDef* GetStep(int32 OverallIndex) const
	{
		return Steps.Num() > 0 && OverallIndex >= 0 && OverallIndex < GetTotalSteps() ? &Steps[OverallIndex % Steps.Num()] : nullptr;
	}
	const FText* FindFeedback(EDrillReason Reason) const
	{
		const FDrillFeedback* Found = Feedback.FindByPredicate([Reason](const FDrillFeedback& Entry) { return Entry.Reason == Reason; });
		return Found ? &Found->Text : nullptr;
	}
};

/** A named place on the map, resolved from the layout: feet height, with the direction to face. */
struct FDrillAnchorSet
{
	FName AnchorName;
	FVector Location = FVector::ZeroVector;
	float Yaw = 0.f;
};

/** How one attempt ended. Sent once per attempt to the owning client, which keeps the saved progress. */
USTRUCT()
struct FDrillRunResult
{
	GENERATED_BODY()

	/** Counts up per director, so a result that arrives twice is recorded once. */
	UPROPERTY() int32 AttemptId = 0;
	UPROPERTY() bool bPassed = false;
	/** Skipped from the briefing: unlocks the next drill, earns nothing. */
	UPROPERTY() bool bSkipped = false;
	UPROPERTY() int32 Score = 0;
	UPROPERTY() int32 Stars = 0;
	UPROPERTY() float TimeSeconds = 0.f;
};

/** One row of the results panel. Plain strings: localizing the results panel is noted as v2 work in the spec. */
USTRUCT()
struct FDrillResultLine
{
	GENERATED_BODY()

	UPROPERTY() FString Label;
	UPROPERTY() FString Value;

	FDrillResultLine() = default;
	FDrillResultLine(const FString& InLabel, const FString& InValue) : Label(InLabel), Value(InValue) {}
};

/**
 * Everything the HUD needs, replicated by the director and only sent when something changes. The prompt texts are not in
 * here: every machine has the catalog, so DrillId and StepIndex are enough. Times are server times, so the clock
 * runs on the HUD without replicating every tick.
 */
USTRUCT()
struct FDrillHudState
{
	GENERATED_BODY()

	UPROPERTY() FName DrillId;
	UPROPERTY() EDrillState State = EDrillState::None;
	/** 0-based, over all cycles. */
	UPROPERTY() int32 StepIndex = 0;
	UPROPERTY() int32 StepCount = 0;
	/** 3, 2, 1 during Countdown. */
	UPROPERTY() int32 CountdownValue = 0;
	/** Server time Running began, or -1. */
	UPROPERTY() float RunStartServerTime = -1.f;
	UPROPERTY() float TimeLimit = 0.f;
	/** Where the current step wants the player to go. */
	UPROPERTY() bool bShowMarker = false;
	UPROPERTY() FVector MarkerLocation = FVector::ZeroVector;
	/** Corrective hint for this step; replaces the secondary line while set. */
	UPROPERTY() FString HintLine;
	/** A short outcome or reset beat between repetitions of a step. */
	UPROPERTY() FString StepMessage;
	UPROPERTY() bool bHideSecondary = false;
	UPROPERTY() bool bDuelInProgress = false;
	/** The briefing offers SKIP (there is a playable drill after this one). */
	UPROPERTY() bool bCanSkip = false;

	// Results (Passed / Failed).
	UPROPERTY() int32 AttemptId = 0;
	UPROPERTY() float TimeTaken = 0.f;
	UPROPERTY() int32 Score = 0;
	UPROPERTY() int32 Stars = 0;
	UPROPERTY() TArray<FDrillResultLine> ResultLines;
	/** The most frequent miss, as a sentence. */
	UPROPERTY() FString ReasonLine;
	UPROPERTY() bool bHasNextDrill = false;

	bool IsShowingResults() const { return State == EDrillState::Passed || State == EDrillState::Failed; }
};
