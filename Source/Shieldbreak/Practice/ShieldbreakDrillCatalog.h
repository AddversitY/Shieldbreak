// The 20 guided practice drills as data, in teaching order: prompts, steps, pars, scoring tables and feedback, plus the
// named Keel anchors they are staged at and the shared scoring formula. No UObjects and no world access: the director
// passes in the arena's layout. Spec: drills are designed in one place, and the rules that watch the game live in
// Practice/ShieldbreakDrillDirector.

#pragma once

#include "CoreMinimal.h"
#include "Practice/ShieldbreakDrillTypes.h"

struct FShieldbreakMapLayout;

/** The parts of a score, for the results panel and the self-test. */
struct FDrillScoreBreakdown
{
	int32 Completion = 0;
	int32 Objective = 0;
	int32 TimeBonus = 0;
	int32 Penalties = 0;
	int32 Total = 0;
};

namespace ShieldbreakDrillCatalog
{
	/** Every drill's objective table adds up to this. */
	inline constexpr int32 ObjectiveBudget = 400;
	inline constexpr int32 CompletionPoints = 400;
	inline constexpr int32 MaxTimeBonus = 200;
	inline constexpr int32 MaxScore = 1000;
	inline constexpr int32 TwoStarScore = 700;
	inline constexpr int32 ThreeStarScore = 900;

	/** All drills in teaching order. Built once. */
	SHIELDBREAK_API const TArray<FDrillDefinition>& All();
	/** Null for an unknown id. Case-insensitive, like every FName. */
	SHIELDBREAK_API const FDrillDefinition* Find(FName DrillId);
	/** The drill after this one, or None after the last (or for an unknown id). */
	SHIELDBREAK_API FName Next(FName DrillId);
	/** The drill exists and its runtime rules are written, so it can be started. */
	SHIELDBREAK_API bool IsLive(FName DrillId);

	/** The map every drill runs on. */
	SHIELDBREAK_API FName GetMapId();
	/** "Map=Keel?Mode=Slayer?Teams=1?Bots=0?Drill=D01?Practice=1", for OpenLevel and SB_Drill. */
	SHIELDBREAK_API FString BuildTravelOptions(FName DrillId);

	/** The {BindingId} tokens in a prompt, in order (repeats included). */
	SHIELDBREAK_API void GetTokens(const FString& PromptText, TArray<FName>& OutTokens);

	/** Names of every anchor in the Keel table. A drill's own anchors start with its id ("D01.Gate1"). */
	SHIELDBREAK_API void GetAnchorNames(TArray<FName>& OutNames);
	/**
	 * Finds an anchor on the layout, in map-local space at feet height. bMirror gives the same spot on the +X half (Keel is
	 * mirror symmetric). False if the name is unknown or the layout has nothing to resolve it against.
	 */
	SHIELDBREAK_API bool ResolveAnchor(const FShieldbreakMapLayout& Layout, FName AnchorName, bool bMirror, FDrillAnchorSet& OutAnchor);

	/**
	 * The one scoring formula: 400 x steps done + objective points (each line and the sum capped) + time bonus -
	 * penalties, clamped to 0..1000. ObjectivePoints and PenaltyCounts are keyed by the definition's line ids.
	 */
	SHIELDBREAK_API FDrillScoreBreakdown ComputeScore(const FDrillDefinition& Drill, int32 StepsCompleted, float TimeSeconds,
		const TMap<FName, int32>& ObjectivePoints, const TMap<FName, int32>& PenaltyCounts);
	/** What one penalty line cost, with its cap. */
	SHIELDBREAK_API int32 GetPenaltyTotal(const FDrillPenaltyLine& Line, int32 Count);
	/** 0 unless passed; then 1, 2 from 700 and 3 from 900 (and only if the drill's extra rule is met). */
	SHIELDBREAK_API int32 ComputeStars(bool bPassed, int32 Score, bool bThreeStarRuleMet);
}
