// Team helpers shared by the game mode, damage filtering, bots and the HUD. A team lives on
// AShieldbreakPlayerState; anything owned or instigated by a player (pawn, controller, weapon, grenade) resolves to it.

#pragma once

#include "CoreMinimal.h"

class AActor;
class UObject;

namespace ShieldbreakTeams
{
	inline constexpr uint8 NoTeam = 255;
	// Legacy IDs: White is team 0, Black is team 1.
	inline constexpr uint8 Red = 0;
	inline constexpr uint8 Blue = 1;
	inline constexpr int32 NumTeams = 2;
	inline const FLinearColor AmberTrim(1.f, 0.55f, 0.18f);

	/** Team of a pawn, controller, player state, or anything owned/instigated by one. NoTeam in free-for-all. */
	SHIELDBREAK_API uint8 GetTeam(const AActor* Actor);

	/** Both resolve to the same real team (always false in free-for-all). */
	SHIELDBREAK_API bool AreTeammates(const AActor* A, const AActor* B);

	SHIELDBREAK_API bool IsTeamGame(const UObject* WorldContext);

	SHIELDBREAK_API FLinearColor GetTeamColor(uint8 Team);
	/** Lighter graphite for Black objective surfaces against dark arena geometry. */
	SHIELDBREAK_API FLinearColor GetObjectiveColor(uint8 Team);
	SHIELDBREAK_API bool IsTeamColor(const FLinearColor& Color);
	/** A team or player colour for HUD text and markers: brightened, with the Black team's graphite as a grey that reads on dark maps. */
	SHIELDBREAK_API FLinearColor GetHudColor(const FLinearColor& Color, float Brighten = 1.5f);
	SHIELDBREAK_API FString GetTeamName(uint8 Team);
}
