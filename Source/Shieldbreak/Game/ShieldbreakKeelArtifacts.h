// Keel's six signature artifacts (Art/blender/build_keel_artifacts.py, docs/KEEL_ARTIFACTS.md): one overhead silhouette
// per zone. Visual only: no collision, no shadows, no lights, no tick, and nothing here differs between server and client.
// -SBNoKeelArtifacts leaves them off.

#pragma once

#include "CoreMinimal.h"

class AShieldbreakArena;

namespace ShieldbreakKeelArtifacts
{
	/** One kind of artifact. */
	struct FPiece
	{
		/** SM_SB_Kit_KeelArtifact_<Name>. */
		const TCHAR* Name;
		/** Boxes that hold the whole mesh, in its own space. build_keel_artifacts.py refuses a mesh that leaves them. */
		TArray<FBox> Volumes;
		/** Where it hangs, from the map's floor origin. */
		TArray<FTransform> At;
	};

	/** A fixed screenshot camera (-SBArtifactShots), in the same space. */
	struct FCamera
	{
		const TCHAR* Name;
		FVector From;
		FVector LookAt;
	};

	SHIELDBREAK_API const TArray<FPiece>& Pieces();
	SHIELDBREAK_API const TArray<FCamera>& Cameras();

	/** Keel, without -SBNoKeelArtifacts, and with the shell and depth kits whose parts the artifacts hang from. */
	SHIELDBREAK_API bool IsOn(FName MapId);

	/** Adds the artifacts to Arena during its construction. A mesh that is not imported yet is skipped with one warning. */
	void Build(AShieldbreakArena& Arena);
}
