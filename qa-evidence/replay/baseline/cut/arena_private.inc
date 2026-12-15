// cut from Source/Shieldbreak/Game/ShieldbreakArena.cpp lines 87-109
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

}

