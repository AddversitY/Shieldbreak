// Keel loop 5 structural kit (Art/blender/build_keel_loop5_struct_kit.py): five pieces that give the ship's plain boxes one
// language. Stringers on every ramp, armour on the cover, a fascia on every deck edge, pilasters on the pillars and under the
// trusses, and a bumper on each outside corner. All of it is placed from the layout's own blocks and ramps, so it follows
// every layout option. Visual only: no collision, shadows, lights or tick, and the blocks underneath are not touched.
// -SBNoKeelLoop5StructKit leaves it off, as do -SBNoMapArt and -SBNoKeelShell.

#pragma once

#include "CoreMinimal.h"
#include "Containers/ArrayView.h"

class AShieldbreakArena;
struct FShieldbreakMapLayout;

namespace ShieldbreakKeelLoop5StructKit
{
	/** The pieces, in the order of FPlacement::Kind. */
	enum EKind : int32 { RampStringer, CoverArmor, PlatformFascia, WallButtress, CornerCap, NumKinds };

	/** SM_SB_Kit_KeelLoop5_<name>. */
	SHIELDBREAK_API const TCHAR* KindName(int32 Kind);

	struct FPlacement
	{
		int32 Kind;
		/** In the arena's space. */
		FTransform At;
		/** The half it stands on: 0 is White (-X), 1 is Black (+X). */
		int32 Team;
	};

	/** Where every piece goes on this layout. TrussX is where the vault trusses hang: their corbels get a pilaster each. The same
	 *  arguments always give the same list. */
	SHIELDBREAK_API TArray<FPlacement> Plan(const FShieldbreakMapLayout& Layout, TConstArrayView<double> TrussX);

	/** The local Fab pack grid (BuildKeelPackKit) dresses these blocks on this machine, so the kit stays out. */
	SHIELDBREAK_API bool IsReplacedByPackGrid(const AShieldbreakArena& Arena);

	/** Keel without -SBNoKeelLoop5StructKit, -SBNoMapArt or -SBNoKeelShell. */
	SHIELDBREAK_API bool IsOn(FName MapId);

	/** One instanced component per piece and half. */
	constexpr int32 NumComponents = NumKinds * 2;

	/** The kit's components on Arena that have a kit mesh and at least one instance: NumComponents when it is all there, and 0
	 *  when it is off, not imported, or the local Fab pack grid dresses Keel instead. */
	SHIELDBREAK_API int32 CountComponents(const AShieldbreakArena& Arena);

	/** Adds the kit to Arena during its construction, after BuildCladding. All five meshes or nothing: one warning if any is missing. */
	void Spawn(AShieldbreakArena& Arena);
}
