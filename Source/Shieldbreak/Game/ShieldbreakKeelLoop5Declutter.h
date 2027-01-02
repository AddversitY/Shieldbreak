// Keel loop 5 ceiling declutter (docs/KEEL_LOOP5_AUDIT.md). One truss every 16 m, with the Keelstone in the middle bay, and one
// landmark per room with dark ceiling round it. Everything that hangs between them goes: cables, louvres, the old I-beams, the
// sounding lines, the looms and the repeats of the winch, the Fairlead and the torn rib. Visual only: it removes or moves pieces
// that never had collision. -SBNoKeelLoop5Declutter brings loop 4's ceiling back exactly.

#pragma once

#include "CoreMinimal.h"
#include "Containers/ArrayView.h"

namespace ShieldbreakKeelLoop5Declutter
{
	/** Keel in its shell look with the depth kit, without -SBNoKeelLoop5Declutter. Without the trusses the old ceiling stays. */
	SHIELDBREAK_API bool IsOn(FName MapId);

	/** Where the vault trusses hang along X. Their lamps and the structural kit's pilasters follow them. */
	SHIELDBREAK_API TConstArrayView<double> TrussX(bool bDeclutter);

	/** What stays when the declutter is on. Name is the piece's name in its own table. */
	SHIELDBREAK_API bool KeepsTornRib(double X);
	SHIELDBREAK_API bool KeepsArtifact(const TCHAR* Name, const FTransform& Where);
	SHIELDBREAK_API bool KeepsLoop3Piece(const TCHAR* Name, const FTransform& Where);

	/** A lamp whose panel would glow right behind a landmark. The light itself always stays. */
	SHIELDBREAK_API bool HidesLampPanel(const FVector& At, bool bArtifacts);
}
