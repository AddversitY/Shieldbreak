// Off-engine test of -SBKeelFallbackDeck: runs the verbatim AShieldbreakArena::BuildCladding,
// ShieldbreakMapArt::Cladding/CladTop/GetLook and the KeelShell helpers (cut by cut.py from one revision) on the real
// Keel and Spire block/ramp data, under stubbed assets and command lines, and checks what the cladding pass places.
//
// build: g++ -std=c++20 -Wall -Wextra -Wshadow -I<cutdir> -I. test_fallback_deck.cpp
// run:   ./a.out <dumpdir>    (writes one canonical dump per scenario for cross-revision comparison)
// exit:  0 all checks pass, 1 any check fails.
#include "ue_stub.h"

#include <algorithm>
#include <map>
#include <memory>
#include <sstream>

#include "look_types.inc"

namespace ShieldbreakMapArt
{
	const FShieldbreakMapLook& GetLook(FName MapId);
	TArray<FShieldbreakArtGroup> Cladding(FName MapId, const FShieldbreakMapLayout& Layout);
}
#include "mapart_private.inc"
#include "mapart_public.inc"
#include "arena_private.inc"

struct AShieldbreakArena
{
	FName MapId;
	FShieldbreakMapLayout Layout;
	ENetMode NetMode = NM_Standalone;
	bool bPackKitBuilds = false;
	int32 PackKitCalls = 0;
	std::vector<std::unique_ptr<UInstancedStaticMeshComponent>> Decorations;
	TArray<UInstancedStaticMeshComponent*> Components;

	ENetMode GetNetMode() const { return NetMode; }
	bool BuildKeelPackKit() { ++PackKitCalls; return bPackKitBuilds; }
	template <typename T> T* AddDecoration(const TCHAR* BaseName, UStaticMesh* Mesh)
	{
		Decorations.push_back(std::make_unique<T>());
		T* C = Decorations.back().get();
		C->BaseName = BaseName;
		C->Mesh = Mesh;
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);   // as the real AddDecoration
		return C;
	}
	void ApplyKitSurfaces(UMeshComponent* Mesh, const FShieldbreakMapLook&, float = 0.f) const { ++Mesh->SurfaceCalls; }
	void AddInstanceComponent(UInstancedStaticMeshComponent* C) { Components.Add(C); }
	void BuildCladding();
};
#include "buildcladding.inc"

// ------------------------------------------------------------------------------------------------ scenario plumbing
static void LayoutKeel(FShieldbreakMapLayout& L)
{
#include "layout_keel.inc"
}
static void LayoutSpire(FShieldbreakMapLayout& L)
{
#include "layout_spire.inc"
}

struct FScenario
{
	std::string Name;
	std::string Map = "Keel";
	std::vector<std::string> Params;
	std::vector<std::string> MissingAssets;   // substrings of asset paths that do not exist
	bool bPackKitBuilds = false;
	ENetMode NetMode = NM_Standalone;
	std::function<void(FShieldbreakMapLayout&)> EditLayout;
};

struct FRun
{
	std::unique_ptr<AShieldbreakArena> Arena;
	std::string Log;
	std::string Dump;
};

static std::string Fmt(double V) { char B[32]; std::snprintf(B, sizeof(B), "%.3f", std::fabs(V) < 5e-4 ? 0.0 : V); return B; }
static std::string TransformKey(const FTransform& T)
{
	return Fmt(T.Loc.X) + "," + Fmt(T.Loc.Y) + "," + Fmt(T.Loc.Z) + "|" + Fmt(T.Rot.Pitch) + "," + Fmt(T.Rot.Yaw) + ","
		+ Fmt(T.Rot.Roll) + "|" + Fmt(T.Scale.X) + "," + Fmt(T.Scale.Y) + "," + Fmt(T.Scale.Z);
}

static FRun Run(const FScenario& S)
{
	StubCmd::Params().clear();
	for (const std::string& P : S.Params) StubCmd::Params().insert(P);
	StubLog::Text().clear();
	// The mesh pool is never cleared: earlier runs' components keep pointing at their meshes (paths are compared later).
	StubAssets::Requests().clear();
	const std::vector<std::string> Missing = S.MissingAssets;
	StubAssets::Exists() = [Missing](const std::string& Path)
	{
		const bool bProject = Path.rfind("/Game/Shieldbreak/Art/MapKit/", 0) == 0 || Path.rfind("/Game/Shieldbreak/Art/SciFiKit/", 0) == 0;
		if (!bProject) return false;   // no Fab / StarterBundle packs on this machine
		for (const std::string& M : Missing) { if (Path.find(M) != std::string::npos) return false; }
		return true;
	};
	FRun R;
	R.Arena = std::make_unique<AShieldbreakArena>();
	R.Arena->MapId = FName(S.Map.c_str());
	(S.Map == "Keel" ? LayoutKeel : LayoutSpire)(R.Arena->Layout);
	if (S.EditLayout) S.EditLayout(R.Arena->Layout);
	R.Arena->NetMode = S.NetMode;
	R.Arena->bPackKitBuilds = S.bPackKitBuilds;
	R.Arena->BuildCladding();
	R.Log = StubLog::Text();
	std::ostringstream D;
	D << "packkit_calls " << R.Arena->PackKitCalls << "\n";
	for (const UInstancedStaticMeshComponent* C : R.Arena->Components)
	{
		D << "component " << C->BaseName << " mesh=" << (C->Mesh ? C->Mesh->Path : "null") << " shadow=" << C->bCastShadow
			<< " df=" << C->bAffectDistanceFieldLighting << " collision=" << C->Collision << " registered=" << C->bRegistered
			<< " materialwrites=" << C->MaterialWrites << " surfaces=" << C->SurfaceCalls << " n=" << C->Instances.Num() << "\n";
		for (const FTransform& T : C->Instances) D << "  " << TransformKey(T) << "\n";
	}
	// Only the hull/cladding summary line is part of the cross-revision dump; the new deck line is checked separately.
	std::istringstream L(R.Log);
	for (std::string Line; std::getline(L, Line);) { if (Line.find("cladding:") != std::string::npos) D << "log " << Line << "\n"; }
	R.Dump = D.str();
	return R;
}

// ------------------------------------------------------------------------------------------------ independent oracle
// The two approach slabs straight from ShieldbreakMapsData.cpp:46-47 (not from the code under test).
struct FSlab { double X0, X1, Y0, Y1, Top; };
static const FSlab Slabs[2] = { { -3900.0, -1300.0, -2000.0, 2000.0, 350.0 }, { 1300.0, 3900.0, -2000.0, 2000.0, 350.0 } };
static bool OverSlabTop(const FVector& P, double Lift)
{
	for (const FSlab& S : Slabs)
	{
		if (P.X > S.X0 && P.X < S.X1 && P.Y > S.Y0 && P.Y < S.Y1 && std::fabs(P.Z - (S.Top + Lift)) < 0.05) return true;
	}
	return false;
}
static bool IsHullTopPiece(const UInstancedStaticMeshComponent* C)
{
	return C->BaseName == "Cladding" && C->Mesh && C->Mesh->Path.find("/SM_H_Floor") != std::string::npos
		&& C->Mesh->Path.find("FloorDark") == std::string::npos;
}
// A plate's world footprint (X size, Y size) from its yaw and its 400 cm-tile scale.
static std::pair<double, double> Footprint(const FTransform& T)
{
	const FVector AX = T.GetUnitAxis(EAxis::X);
	const bool bTurned = std::fabs(AX.X) < 0.5;
	return bTurned ? std::make_pair(T.Scale.Y * 400.0, T.Scale.X * 400.0) : std::make_pair(T.Scale.X * 400.0, T.Scale.Y * 400.0);
}

static int Failures = 0, Checks = 0;
static void Check(bool bOk, const std::string& Scenario, const std::string& What)
{
	++Checks;
	if (!bOk) ++Failures;
	std::printf("  [%s] %s: %s\n", bOk ? "PASS" : "FAIL", Scenario.c_str(), What.c_str());
}

struct FCounts { int HullSlabTop = 0; int HullTotal = 0; int Deck = 0; int DeckComponents = 0; };
static FCounts Count(const FRun& R)
{
	FCounts N;
	for (const UInstancedStaticMeshComponent* C : R.Arena->Components)
	{
		if (C->BaseName == "Cladding") N.HullTotal += C->Instances.Num();
		if (IsHullTopPiece(C)) { for (const FTransform& T : C->Instances) N.HullSlabTop += OverSlabTop(T.Loc, 1.0) ? 1 : 0; }
		if (C->BaseName == "KeelFallbackDeck") { N.Deck += C->Instances.Num(); ++N.DeckComponents; }
	}
	return N;
}

int main(int Argc, char** Argv)
{
	const std::string DumpDir = Argc > 1 ? Argv[1] : "";
	const std::string Flag = "SBKeelFallbackDeck";
	auto Dump = [&DumpDir](const std::string& Name, const FRun& R)
	{
		if (DumpDir.empty()) return;
		FILE* F = std::fopen((DumpDir + "/" + Name + ".dump").c_str(), "w");
		if (F) { std::fputs(R.Dump.c_str(), F); std::fclose(F); }
	};

	// ---- baseline: unflagged, packs missing (the QA repro): trace what CladTop puts on the slab tops.
	FScenario Base{ "S0_unflagged_missing_packs" };
	const FRun R0 = Run(Base);
	Dump(Base.Name, R0);
	const FCounts N0 = Count(R0);
	std::printf("%s\n", Base.Name.c_str());
	std::map<std::string, int> TracePieces;
	for (const UInstancedStaticMeshComponent* C : R0.Arena->Components)
	{
		for (const FTransform& T : C->Instances)
		{
			if (!OverSlabTop(T.Loc, 1.0)) continue;
			const auto FP = Footprint(T);
			TracePieces[FPaths::GetBaseFilename(C->Mesh->Path).S + " yaw=" + Fmt(T.Rot.Yaw) + " " + Fmt(FP.first) + "x" + Fmt(FP.second)
				+ " z=" + Fmt(T.Loc.Z) + (T.Loc.X < 0 ? " red(-X)" : " blue(+X)")]++;
		}
	}
	for (const auto& P : TracePieces) std::printf("  CladTop trace: %3d x %s\n", P.second, P.first.c_str());
	std::printf("  hull cladding instances %d, slab-top hull plates %d, deck plates %d\n", N0.HullTotal, N0.HullSlabTop, N0.Deck);
	Check(R0.Arena->PackKitCalls == 1, Base.Name, "pack kit was tried (and missing) before the hull fallback");
	Check(N0.HullSlabTop == 140, Base.Name, "140 hull top plates on the two approach slabs (2 x 10 x 7)");
	Check(N0.Deck == 0 && N0.DeckComponents == 0, Base.Name, "no fallback deck without the flag");
	Check(R0.Log.find("Keel fallback deck") == std::string::npos, Base.Name, "no deck diagnostic without the flag");

	// ---- the opt-in.
	FScenario Green{ "S1_flag_missing_packs", "Keel", { Flag } };
	const FRun R1 = Run(Green);
	Dump(Green.Name, R1);
	const FCounts N1 = Count(R1);
	std::printf("%s\n  hull cladding instances %d, slab-top hull plates %d, deck plates %d (components %d)\n", Green.Name.c_str(),
		N1.HullTotal, N1.HullSlabTop, N1.Deck, N1.DeckComponents);
	Check(N1.Deck == 140 && N1.DeckComponents == 1, Green.Name, "140 deck plates in one KeelFallbackDeck component");
	Check(N1.HullSlabTop == 0, Green.Name, "replaced, not overlaid: no hull plate left on the slab tops");
	Check(N1.HullTotal == N0.HullTotal - 140, Green.Name, "hull instances drop by exactly the replaced 140");
	std::istringstream Logs(R1.Log);
	std::string DeckLine;
	for (std::string Line; std::getline(Logs, Line);) { if (Line.find("Keel fallback deck:") != std::string::npos) DeckLine = Line; }
	std::printf("  log: %s\n", DeckLine.c_str());
	Check(DeckLine.rfind("Keel fallback deck: 140 ", 0) == 0, Green.Name, "diagnostic reports the actual replacement count 140");
	// Everything but the slab-top plates is unchanged: same components (in order), same instances.
	{
		auto Collect = [](const FRun& R, bool bDropSlabTops)
		{
			std::vector<std::string> Out;
			for (const UInstancedStaticMeshComponent* C : R.Arena->Components)
			{
				if (C->BaseName == "KeelFallbackDeck") continue;
				for (const FTransform& T : C->Instances)
				{
					if (bDropSlabTops && IsHullTopPiece(C) && OverSlabTop(T.Loc, 1.0)) continue;
					Out.push_back(C->Mesh->Path + " " + TransformKey(T) + " shadow=" + std::to_string(C->bCastShadow) + " df="
						+ std::to_string(C->bAffectDistanceFieldLighting) + " mw=" + std::to_string(C->MaterialWrites));
				}
			}
			std::sort(Out.begin(), Out.end());
			return Out;
		};
		const auto Kept0 = Collect(R0, true), Kept1 = Collect(R1, false);
		Check(Kept0 == Kept1 && !Kept0.empty(), Green.Name, "all other blocks, walls, ramps, undersides and bands identical ("
			+ std::to_string(Kept1.size()) + " instances)");
	}
	// Deck plates: project-owned shell FloorPlate, visual only, own glossy slots, top 0.6 + 0.8 = 1.4 cm, same footprints.
	{
		const UInstancedStaticMeshComponent* Deck = nullptr;
		for (const UInstancedStaticMeshComponent* C : R1.Arena->Components) { if (C->BaseName == "KeelFallbackDeck") Deck = C; }
		const bool bHave = Deck != nullptr;
		Check(bHave && Deck->Mesh && Deck->Mesh->Path == "/Game/Shieldbreak/Art/MapKit/SM_SB_Kit_KeelShell_FloorPlate.SM_SB_Kit_KeelShell_FloorPlate",
			Green.Name, "mesh is the project KeelShell FloorPlate");
		Check(bHave && !Deck->bCastShadow && !Deck->bAffectDistanceFieldLighting && Deck->Collision == ECollisionEnabled::NoCollision && Deck->bRegistered,
			Green.Name, "no shadows, no distance field, no collision, registered");
		Check(bHave && Deck->MaterialWrites == 0 && Deck->SurfaceCalls == 0, Green.Name, "glossy palette slots untouched (no SetMaterial/MID/ApplyKitSurfaces)");
		bool bPose = bHave, bInside = bHave;
		double Area[2] = { 0.0, 0.0 };
		std::vector<std::string> DeckPrints, HullPrints;
		for (int32 I = 0; bHave && I < Deck->Instances.Num(); ++I)
		{
			const FTransform& T = Deck->Instances[I];
			bPose &= T.Rot.Pitch == 0.0 && T.Rot.Yaw == 0.0 && T.Rot.Roll == 0.0 && std::fabs(T.Loc.Z - 350.6) < 1e-6 && T.Scale.Z == 1.0;
			const double W = T.Scale.X * 400.0, H = T.Scale.Y * 400.0;
			bool bIn = false;
			for (int32 K = 0; K < 2; ++K)
			{
				const FSlab& S = Slabs[K];
				if (T.Loc.X - W / 2 >= S.X0 - 1e-6 && T.Loc.X + W / 2 <= S.X1 + 1e-6 && T.Loc.Y - H / 2 >= S.Y0 - 1e-6 && T.Loc.Y + H / 2 <= S.Y1 + 1e-6)
				{
					bIn = true;
					Area[K] += W * H;
				}
			}
			bInside &= bIn;
			DeckPrints.push_back(Fmt(T.Loc.X) + "," + Fmt(T.Loc.Y) + " " + Fmt(W) + "x" + Fmt(H));
			for (int32 J = 0; J < I; ++J)
			{
				const FTransform& O = Deck->Instances[J];
				const double OW = O.Scale.X * 400.0, OH = O.Scale.Y * 400.0;
				const double DX = std::min(T.Loc.X + W / 2, O.Loc.X + OW / 2) - std::max(T.Loc.X - W / 2, O.Loc.X - OW / 2);
				const double DY = std::min(T.Loc.Y + H / 2, O.Loc.Y + OH / 2) - std::max(T.Loc.Y - H / 2, O.Loc.Y - OH / 2);
				bInside &= !(DX > 1e-6 && DY > 1e-6);
			}
		}
		for (const UInstancedStaticMeshComponent* C : R0.Arena->Components)
		{
			if (!IsHullTopPiece(C)) continue;
			for (const FTransform& T : C->Instances)
			{
				if (!OverSlabTop(T.Loc, 1.0)) continue;
				const auto FP = Footprint(T);
				HullPrints.push_back(Fmt(T.Loc.X) + "," + Fmt(T.Loc.Y) + " " + Fmt(FP.first) + "x" + Fmt(FP.second));
			}
		}
		std::sort(DeckPrints.begin(), DeckPrints.end());
		std::sort(HullPrints.begin(), HullPrints.end());
		Check(bPose, Green.Name, "every deck plate unrotated, pivot Z 350.6 (top 1.4 cm over collision), Z scale 1");
		Check(bInside && std::fabs(Area[0] - 2600.0 * 4000.0) < 1.0 && std::fabs(Area[1] - 2600.0 * 4000.0) < 1.0, Green.Name,
			"plates tile each slab top exactly (inside, no overlap, area 2600 x 4000)");
		Check(DeckPrints == HullPrints, Green.Name, "one deck plate per replaced hull plate, same centre and footprint");
	}

	// ---- negative controls: must be byte-identical to the unflagged run of the same situation, with no deck.
	struct FControl { FScenario With; FScenario Without; };
	auto Pair = [&Flag](std::string Name, std::vector<std::string> Params, std::vector<std::string> Missing = {}, bool bPack = false,
		ENetMode Mode = NM_Standalone, std::string Map = "Keel", std::function<void(FShieldbreakMapLayout&)> Edit = nullptr)
	{
		FControl C;
		C.Without = FScenario{ Name + "_unflagged", Map, Params, Missing, bPack, Mode, Edit };
		Params.push_back(Flag);
		C.With = FScenario{ Name, Map, Params, Missing, bPack, Mode, Edit };
		return C;
	};
	auto DropSlab = [](FShieldbreakMapLayout& L)
	{
		for (auto It = L.Blocks.begin(); It != L.Blocks.end(); ++It)
		{
			if (It->Style == FName("metal") && It->Min.X == 1300.0 && It->Max.Z == 350.0) { L.Blocks.erase(It); return; }
		}
	};
	auto ShiftSlab = [](FShieldbreakMapLayout& L)
	{
		for (FShieldbreakMapBlock& B : L.Blocks) { if (B.Style == FName("metal") && B.Min.X == 1300.0 && B.Max.Z == 350.0) B.Max.X = 3800.0; }
	};
	const std::vector<FControl> Controls = {
		Pair("N01_full_pack_grid", {}, {}, true),
		Pair("N02_no_keel_packs", { "SBNoKeelPacks" }),
		Pair("N03_no_keel_pack_kit", { "SBNoKeelPackKit" }),
		Pair("N04_missing_floorplate", {}, { "KeelShell_FloorPlate" }),
		Pair("N05_missing_shell_kit", {}, { "SM_SB_Kit_KeelShell_" }),
		Pair("N06_no_keel_shell", { "SBNoKeelShell" }),
		Pair("N07_no_alien_slice", { "SBNoKeelAlienSlice" }),
		Pair("N08_missing_hull_floor_tile", {}, { "SM_H_FloorMetal." }),
		Pair("N09_dedicated_server", {}, {}, false, NM_DedicatedServer),
		Pair("N10_other_map_spire", {}, {}, false, NM_Standalone, "Spire"),
		Pair("N11_quaternius_clad", { "SBQuaterniusClad" }),
		Pair("N12_no_cladding", { "SBNoCladding" }),
		Pair("N13_one_slab_only", {}, {}, false, NM_Standalone, "Keel", DropSlab),
		Pair("N14_slabs_not_mirrored", {}, {}, false, NM_Standalone, "Keel", ShiftSlab),
	};
	for (const FControl& C : Controls)
	{
		const FRun A = Run(C.With), B = Run(C.Without);
		Dump(C.With.Name, A);
		Dump(C.Without.Name, B);
		const FCounts NA = Count(A);
		std::printf("%s\n", C.With.Name.c_str());
		Check(NA.Deck == 0 && NA.DeckComponents == 0, C.With.Name, "no deck plates");
		Check(A.Dump == B.Dump, C.With.Name, "placement identical to the unflagged run (" + std::to_string(NA.HullTotal) + " hull instances)");
		std::istringstream L(A.Log);
		for (std::string Line; std::getline(L, Line);) { if (Line.find("Keel fallback deck:") != std::string::npos) std::printf("  log: %s\n", Line.c_str()); }
	}
	// N15 with the flag must still deck the slabs: the pack-walls refit only swaps walls, and it has no pack meshes here.
	{
		const FRun R = Run(FScenario{ "P15_pack_walls_with_flag", "Keel", { "SBKeelPackWalls", Flag } });
		Check(Count(R).Deck == 140, "P15_pack_walls_with_flag", "-SBKeelPackWalls (no pack meshes) still decks 140 (walls untouched)");
	}

	std::printf("\nRESULT: %d checks, %d failed -> %s\n", Checks, Failures, Failures ? "RED" : "GREEN");
	return Failures ? 1 : 0;
}
