// Saved progress for the guided practice drills: free functions over GameUserSettings.ini, section [Shieldbreak.Drills],
// like Player/ShieldbreakSettings. It is a local practice record: per machine, not tied to an account, not replicated and
// not protected. Which drills are unlocked is worked out from the results and never stored.

#pragma once

#include "CoreMinimal.h"
#include "Practice/ShieldbreakDrillTypes.h"

struct FDrillRecord
{
	int32 BestScore = 0;
	/** Seconds of the fastest pass; 0 = never passed. */
	float BestTime = 0.f;
	int32 Stars = 0;
	int32 Passes = 0;
	int32 Attempts = 0;
	bool bSkipped = false;

	bool HasActivity() const { return Attempts > 0 || Passes > 0 || bSkipped; }
};

/** What recording a result changed, for the results panel ("+120 vs your best"). */
struct FDrillRecordOutcome
{
	bool bHadPreviousBest = false;
	int32 PreviousBestScore = 0;
	int32 BestScore = 0;
};

namespace ShieldbreakDrillProgress
{
	/** Written as Version. A section from a newer build reads as fresh progress and is replaced on the next record. */
	inline constexpr int32 SchemaVersion = 1;

	SHIELDBREAK_API FDrillRecord Get(FName DrillId);
	/** Saves an attempt and flushes. Best score, best time and stars only ever improve. */
	SHIELDBREAK_API FDrillRecordOutcome RecordResult(FName DrillId, const FDrillRunResult& Result);

	/** The first drill always is; any other needs the one before it passed or skipped. */
	SHIELDBREAK_API bool IsUnlocked(FName DrillId);
	SHIELDBREAK_API int32 GetPassedCount();
	SHIELDBREAK_API int32 GetTotalStars();
	SHIELDBREAK_API bool HasAnyProgress();
	/** The drill last recorded, or None. */
	SHIELDBREAK_API FName GetLastDrill();
	/** First drill that is unlocked, playable and not passed yet; the last played one (or D01) when there is none. */
	SHIELDBREAK_API FName GetContinueDrill();

	/** Clears the whole section and flushes. */
	SHIELDBREAK_API void Reset();
	/** Drops the in-memory copy, so the next read comes from the config again. */
	SHIELDBREAK_API void Reload();

	/** The section in use. Any -SBSelfTest launch uses a separate one, so a test run cannot touch a player's record. */
	SHIELDBREAK_API const TCHAR* GetSection();
}
