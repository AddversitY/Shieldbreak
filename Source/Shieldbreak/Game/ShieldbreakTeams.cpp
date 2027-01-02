#include "Game/ShieldbreakTeams.h"

#include "Engine/World.h"
#include "Game/ShieldbreakGameState.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"
#include "Player/ShieldbreakPlayerState.h"

namespace ShieldbreakTeams
{
	uint8 GetTeam(const AActor* Actor)
	{
		// Walk owner / instigator links (weapon -> character, grenade -> thrower) a few steps.
		for (int32 Depth = 0; Actor && Depth < 4; ++Depth)
		{
			const AShieldbreakPlayerState* State = Cast<AShieldbreakPlayerState>(Actor);
			if (!State)
			{
				if (const APawn* Pawn = Cast<APawn>(Actor))
				{
					State = Pawn->GetPlayerState<AShieldbreakPlayerState>();
				}
				else if (const AController* Controller = Cast<AController>(Actor))
				{
					State = Controller->GetPlayerState<AShieldbreakPlayerState>();
				}
			}
			if (State)
			{
				return State->GetTeamId();
			}
			Actor = Actor->GetInstigator() ? Actor->GetInstigator() : Actor->GetOwner();
		}
		return NoTeam;
	}

	bool AreTeammates(const AActor* A, const AActor* B)
	{
		const uint8 TeamA = GetTeam(A);
		return TeamA != NoTeam && TeamA == GetTeam(B);
	}

	bool IsTeamGame(const UObject* WorldContext)
	{
		const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
		const AShieldbreakGameState* GameState = World ? World->GetGameState<AShieldbreakGameState>() : nullptr;
		return GameState && GameState->IsTeamGame();
	}

	FLinearColor GetTeamColor(uint8 Team)
	{
		switch (Team)
		{
		case Red: return FLinearColor(0.88f, 0.84f, 0.75f);
		case Blue: return FLinearColor(0.16f, 0.15f, 0.14f);
		default: return FLinearColor(0.6f, 0.6f, 0.6f);
		}
	}

	FLinearColor GetObjectiveColor(uint8 Team)
	{
		return Team == Blue ? FLinearColor(0.42f, 0.40f, 0.37f) : GetTeamColor(Team);
	}

	bool IsTeamColor(const FLinearColor& Color)
	{
		return Color.Equals(GetTeamColor(Red)) || Color.Equals(GetTeamColor(Blue));
	}

	FLinearColor GetHudColor(const FLinearColor& Color, float Brighten)
	{
		return Color.Equals(GetTeamColor(Blue)) ? FLinearColor(0.60f, 0.59f, 0.57f) : Color * Brighten;
	}

	FString GetTeamName(uint8 Team)
	{
		switch (Team)
		{
		case Red: return TEXT("White Team");
		case Blue: return TEXT("Black Team");
		default: return TEXT("No Team");
		}
	}
}
