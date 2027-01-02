// Rejoin after a dropout: the server holds a leaving human's team and stats for a short time, keyed by a token
// the player's machine saved and sends when it joins (docs/REJOIN.md). Plain bookkeeping with no world, so the
// self-test can check it; AShieldbreakGameMode applies it.

#pragma once

#include "CoreMinimal.h"

namespace ShieldbreakRejoin
{
	/** Login URL option carrying the token. */
	inline const TCHAR* const UrlOption = TEXT("SBRejoin");
	constexpr float DefaultWindowSeconds = 90.f;
	constexpr int32 MaxWindowSeconds = 300;
	/** A connected player with the same token who has sent nothing for this long has dropped without the server
	 *  having timed them out yet, so the returning player replaces them. */
	constexpr double StaleConnectionSeconds = 5.0;
	constexpr int32 MinKeyLength = 8;
	constexpr int32 MaxKeyLength = 64;

	/** The token if it is 8 to 64 ASCII letters, digits, hyphens or underscores; otherwise empty. */
	SHIELDBREAK_API FString SanitizeKey(const FString& Key);

	/** Team (0 or 1) for an arriving human. Preferred is their held team, or any other value for a newcomer.
	 *  Humans and Bots are who is on each team now; Held is the slots reserved for others. A returner gets
	 *  their team unless PerTeam humans are already on it. A newcomer goes where there is an unreserved human
	 *  slot, then to the side with fewer humans and reservations, then fewer players, then team 0. */
	SHIELDBREAK_API uint8 PickTeam(uint8 Preferred, const int32 (&Humans)[2], const int32 (&Bots)[2],
		const int32 (&Held)[2], int32 PerTeam);
}

/** What a returning player gets back. */
struct FShieldbreakRejoinRecord
{
	FString Key;
	FString Name;
	uint8 Team = 255;
	int32 PlayerId = 0;
	int32 Kills = 0;
	int32 Deaths = 0;
	int32 Medals = 0;
	int32 ColorIndex = INDEX_NONE;
	double ExpiresAt = 0.0;
};

/** The reservations of one match. Now is in seconds on any clock that only goes forward. */
class SHIELDBREAK_API FShieldbreakRejoinSlots
{
public:
	/** Holds a slot until Now + WindowSeconds, replacing any the same key already had. */
	void Reserve(FShieldbreakRejoinRecord Record, double Now, double WindowSeconds);
	/** Takes the reservation out. False if there is none or it has expired. */
	bool Claim(const FString& Key, double Now, FShieldbreakRejoinRecord& Out);
	bool Has(const FString& Key, double Now) const;
	/** Live reservations. */
	int32 Num(double Now) const;
	int32 NumOnTeam(uint8 Team, double Now) const;
	/** A new round: stats start over, slots stay held. */
	void ResetStats();

private:
	const FShieldbreakRejoinRecord* Find(const FString& Key, double Now) const;

	TArray<FShieldbreakRejoinRecord> Records;
};
