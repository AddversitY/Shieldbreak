// cut from Source/Shieldbreak/Game/ShieldbreakArena.cpp lines 87-129
namespace ShieldbreakArenaPrivate
{
	/** Lumen bounce light and reflections are on unless -SBNoLumen (see SpawnLighting). */
	bool UsesLumen()
	{
		return !FParse::Param(FCommandLine::Get(), TEXT("SBNoLumen"));
	}

	/** One piece of Keel's shell kit (Art/blender/build_keel_shell_kit.py), or null until Tools/ImportKeelShell.bat ran. */
	UStaticMesh* LoadKeelShell(const TCHAR* Piece)
	{
		return ShieldbreakArt::Load<UStaticMesh>(*FString::Printf(TEXT("/Game/Shieldbreak/Art/MapKit/SM_SB_Kit_KeelShell_%s.SM_SB_Kit_KeelShell_%s"), Piece, Piece));
	}

	/** Keel's shell look (2026-11-25, docs/KEEL_SHELL_KIT.md): the curved glossy hull bays, deck plates, edge strips and
	 *  arched doors, plus the darker lighting that goes with them (locked exposure, low sky light). On by default in the
	 *  alien look once the kit is imported; without the meshes Keel keeps its previous look. -SBNoKeelShell keeps the
	 *  previous look (geometry and lighting both) for side-by-side comparisons. */
	bool KeelShellOn(FName MapId)
	{
		return MapId == FName(TEXT("Keel")) && !FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelShell"))
			&& !FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelAlienSlice")) && LoadKeelShell(TEXT("WallBay")) != nullptr;
	}

	/** -SBKeelFallbackDeck: Keel's two mirrored horizontal metal approach slabs (26 x 40 m, top at Z 350, between each
	 *  base and the midship). Empty unless exactly that mirrored pair is in the layout, so nothing else is ever decked. */
	TArray<FBox> KeelFallbackDeckSlabs(const FShieldbreakMapLayout& Layout)
	{
		TArray<FBox> Slabs;
		for (const FShieldbreakMapBlock& Block : Layout.Blocks)
		{
			const FVector Size = Block.Max - Block.Min;
			if (Block.Style == FName(TEXT("metal")) && FMath::IsNearlyEqual(Block.Min.Z, static_cast<double>(Layout.FloorZ), 1.0)
				&& FMath::IsNearlyEqual(Block.Max.Z, Layout.FloorZ + 350.0, 1.0) && Size.X >= 2000.0 && Size.Y >= 2000.0)
			{
				Slabs.Add(FBox(Block.Min, Block.Max));
			}
		}
		const bool bMirroredPair = Slabs.Num() == 2 && FMath::IsNearlyEqual(Slabs[0].Min.X, -Slabs[1].Max.X, 1.0)
			&& FMath::IsNearlyEqual(Slabs[0].Max.X, -Slabs[1].Min.X, 1.0) && FMath::IsNearlyEqual(Slabs[0].Min.Y, Slabs[1].Min.Y, 1.0)
			&& FMath::IsNearlyEqual(Slabs[0].Max.Y, Slabs[1].Max.Y, 1.0);
		return bMirroredPair ? Slabs : TArray<FBox>();
	}

}

