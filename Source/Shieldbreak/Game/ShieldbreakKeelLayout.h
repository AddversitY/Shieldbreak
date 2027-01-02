#pragma once

#include "CoreMinimal.h"

// Shared by the local arena builder, GameState replication and the layout A/B tests.
namespace ShieldbreakKeelLayout
{
	constexpr uint32 TraversalFix = 1u << 0;
	constexpr uint32 DoorLandings = 1u << 1;
	constexpr uint32 B1 = 1u << 2;
	constexpr uint32 B2 = 1u << 3;
	constexpr uint32 B3 = 1u << 4;
	constexpr uint32 B4 = 1u << 5;
	constexpr uint32 B5 = 1u << 6;
	constexpr uint32 AuthoritativeValid = 1u << 31;

	uint32 FromCommandLine();
}
