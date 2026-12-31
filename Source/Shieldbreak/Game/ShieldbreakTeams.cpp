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
		// SetArmorColor recognises the two endpoints. Leave some reflectance on black flags.
		case White: return FLinearColor::White;
		case Black: return FLinearColor(0.035f, 0.035f, 0.035f);
		default: return FLinearColor(0.6f, 0.6f, 0.6f);
		}
	}

	FLinearColor GetTeamUIColor(uint8 Team)
	{
		switch (Team)
		{
		case White: return FLinearColor(0.96f, 0.96f, 0.96f);
		case Black: return FLinearColor(0.52f, 0.52f, 0.52f);
		default: return FLinearColor(1.f, 0.66f, 0.2f);
		}
	}

	FString GetTeamName(uint8 Team)
	{
		switch (Team)
		{
		case White: return TEXT("White Team");
		case Black: return TEXT("Black Team");
		default: return TEXT("No Team");
		}
	}
}
