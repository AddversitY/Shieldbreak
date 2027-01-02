#pragma once

#include "CoreMinimal.h"

/** The Keel options that change collision. GameState replicates these values, so keep the bit assignments stable.
 *  -SBNoKeelPass3, -SBNoKeelFpsPass3 and -SBNoKeelArtifacts are visual only and local to each machine: not listed here. */
enum EShieldbreakKeelLayoutBits : uint32
{
	SBKeelBit_TraversalFix = 1u << 0,      // -SBNoKeelTraversalFix (also turns off the landings, B1 and B2)
	SBKeelBit_DoorLandings = 1u << 1,      // -SBNoKeelDoorLandings (also turns off B2)
	SBKeelBit_B1_Overwatch = 1u << 2,      // -SBNoKeelB1
	SBKeelBit_B2_FlankBalcony = 1u << 3,   // -SBNoKeelB2
	SBKeelBit_B3_DockStairs = 1u << 4,     // -SBNoKeelB3 (its bridge door move also needs B1)
	SBKeelBit_B4_CoverFlag = 1u << 5,      // -SBNoKeelB4
	SBKeelBit_B5_SkillJumps = 1u << 6,     // -SBNoKeelB5
	SBKeelBit_Loop4Sightlines = 1u << 7,   // -SBKeelLoop4Sightlines (opt-in, default off)
};

// Shared by the local arena builder, GameState replication and the layout A/B tests.
namespace ShieldbreakKeelLayout
{
	/** Set on the replicated value only: tells an all-off layout from one that has not arrived. */
	constexpr uint32 AuthoritativeValid = 1u << 31;

	/** This machine's own options. Only the server's reach the match. */
	uint32 FromCommandLine();

	/** Distance of the bridge side doors' middle from the map's long axis. B3 recenters them only with B1: the
	 *  stairs B1 replaces (|y| 1100 to 1400) would stand 150 cm into the moved opening. */
	constexpr double BridgeDoorY(uint32 Flags)
	{
		return (Flags & SBKeelBit_B1_Overwatch) && (Flags & SBKeelBit_B3_DockStairs) ? 1500.0 : 1650.0;
	}
}
