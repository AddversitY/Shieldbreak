// Keel loop 3 set dressing (Art/blender/build_keel_loop3_artifacts.py, docs/KEEL_LOOP3_ARTIFACTS.md): five kinds that mark the
// bases, the door approaches, the trench mouths and the dark Galleries flanks. Visual only: no collision, shadows, lights or
// tick, and nothing here differs between server and client. -SBNoKeelLoop3Artifacts leaves them off, as does
// -SBNoKeelArtifacts.

#pragma once

#include "CoreMinimal.h"

class AShieldbreakArena;

namespace ShieldbreakKeelLoop3Artifacts
{
	/** One kind of set piece. */
	struct FPiece
	{
		/** SM_SB_Kit_KeelLoop3_<Name>. */
		const TCHAR* Name;
		/** Its M_Ivory slot is white on the White half (-X) and black on the Black half (+X). */
		bool bTeam;
		/** Boxes that hold the whole mesh, in its own space. The Blender build refuses a mesh that leaves them. */
		TArray<FBox> Volumes;
		/** Where it goes, from the map's floor origin. */
		TArray<FTransform> At;
	};

	SHIELDBREAK_API const TArray<FPiece>& Pieces();

	/** Keel with the loop 2 artifacts on, without -SBNoKeelLoop3Artifacts. */
	SHIELDBREAK_API bool IsOn(FName MapId);

	/** Whether the layout these flags build has room for the piece at Where. The side-door Fairleads need B1's and B3's doors. */
	SHIELDBREAK_API bool IsPlaced(const FTransform& Where, uint32 LayoutFlags);

	/** Adds the set pieces to Arena during its construction. A mesh that is not imported yet is skipped with one warning. */
	void Spawn(AShieldbreakArena& Arena);
}
