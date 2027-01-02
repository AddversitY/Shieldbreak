// Launch rules shared by the game mode and the self-test. The front end itself is SShieldbreakMainMenu.

#pragma once

#include "CoreMinimal.h"
#include "Containers/ArrayView.h"

namespace ShieldbreakMenu
{
	/** A row in the match browser: what ?Map= / the label shows, and the one line under it. */
	struct FChoice
	{
		const TCHAR* Name;
		const TCHAR* Description;
	};

	/** Longest description that stays on one line of a browser column at the 720p reference layout. */
	inline constexpr int32 MaxDescriptionLength = 70;

	/** True when a launch with these URL options and command line should open the main menu instead of a match. */
	SHIELDBREAK_API bool ShouldShowMainMenu(const FString& Options, const TCHAR* CommandLine);

	/** URL options for a match, e.g. "Map=Keel?Mode=CTF?Bots=7?Skill=1" (plus "?listen" when hosting). */
	SHIELDBREAK_API FString BuildMatchOptions(FName MapId, const FString& Mode, int32 Bots, int32 Skill, bool bListen);

	/** Back to the main menu (disconnects from or closes the current match). */
	SHIELDBREAK_API void ReturnToMainMenu(const UObject* WorldContext);

	/** The four modes, in menu order, as the ?Mode= values the game mode accepts. */
	SHIELDBREAK_API const TArray<FString>& GetModes();

	/** The launch maps in menu order; each name is the map id. */
	SHIELDBREAK_API TConstArrayView<FChoice> GetMapChoices();

	/** Display names and descriptions, in the same order as GetModes() and EShieldbreakGameType. */
	SHIELDBREAK_API TConstArrayView<FChoice> GetModeChoices();
}
