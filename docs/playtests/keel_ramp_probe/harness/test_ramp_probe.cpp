// Off-engine harness for the SM_FLOOR_08 package probe in AShieldbreakArena::ApplySurface.
// The function body is a verbatim cut (cut.py) from a git revision or working tree; FPackageName::DoesPackageExist is
// a counted stub (ue_stub.h). For every scenario (map x flags x pack asset x hull MIs x glow/world materials x MID
// creation x style x tile scale) it writes:
//   behavior.txt  every observable effect (SetMaterial paths, loads, MID params, return value), no probe counts
//   probes.txt    the number of DoesPackageExist calls and their paths per scenario
// and checks the probe contract: exactly one call where the answer can be read (Keel, not -SBLegacyKeelHull,
// style ramp/slide, -SBNoKeelAlienSlice, neither -SBNoKeelPacks nor -SBNoKeelPackKit), zero everywhere else.
// Material equivalence across revisions is checked by comparing behavior.txt between runs (verify_all.sh).
#include "ue_stub.h"

namespace ShieldbreakArenaPrivate
{
#include "surfacekind.inc"
}

#include "applysurface.inc"

#include <cstdlib>
#include <fstream>
#include <sstream>

static const char* const kProbePath = "/Game/Modular_Scifi_Mechanic_Base/Mesh/SM/SRTUCTURE/FLOOR/SM_FLOOR_08";
static const char* const kFlags[] = { "SBLegacyKeelHull", "SBNoKeelAlienSlice", "SBNoKeelPacks", "SBNoKeelPackKit" };
static const char* const kStyles[] = { "floor", "wall", "red", "blue", "dark", "metal", "bridge", "cover", "ramp", "slide",
	"glow", "water", "grass", "rock", "stone", "sand", "team", "unknown", "" };

int main(int Argc, char** Argv)
{
	if (Argc != 2)
	{
		std::fprintf(stderr, "usage: test <outdir>\n");
		return 2;
	}
	const std::string Out = Argv[1];
	std::ofstream Behavior(Out + "/behavior.txt"), Probes(Out + "/probes.txt");

	long Cases = 0, Required = 0, RequiredOk = 0, Unused = 0, UnusedCalls = 0, BadPath = 0, SpotFail = 0;
	std::map<std::string, long> RequiredByKind;
	for (const char* Map : { "Keel", "Spire" })
	for (int FlagMask = 0; FlagMask < 16; ++FlagMask)
	for (int Pack = 0; Pack < 2; ++Pack)
	for (int Hull = 0; Hull < 2; ++Hull)
	for (int Mats = 0; Mats < 4; ++Mats)
	for (int MidFail = 0; MidFail < 2; ++MidFail)
	for (const char* Style : kStyles)
	for (float Tile : { 1.f, 2.f })
	{
		StubCmd::Params().clear();
		std::string FlagText;
		for (int F = 0; F < 4; ++F)
		{
			if (FlagMask & (1 << F))
			{
				StubCmd::Params().insert(kFlags[F]);
				FlagText += std::string(FlagText.empty() ? "" : "+") + kFlags[F];
			}
		}
		StubProbe::PackPresent() = Pack != 0;
		StubAssets::HullPresent() = Hull != 0;
		StubMid::Fail() = MidFail != 0;

		AShieldbreakArena Arena;
		Arena.MapId = FName(Map);
		UMaterialInterface Glow{ "/Game/Shieldbreak/Art/Materials/M_SB_Surface.M_SB_Surface" };
		UMaterialInterface Base{ "/Engine/BasicShapes/BasicShapeMaterial" };
		UMaterialInterface Panel{ "MI_SB_World_Panel" }, TileMat{ "MI_SB_World_Tile" }, Stone{ "MI_SB_World_Stone" }, Grass{ "MI_SB_World_Grass" };
		Arena.BaseMaterial = &Base;
		if (Mats & 1)
		{
			Arena.GlowMaterial = &Glow;
		}
		if (Mats & 2)
		{
			Arena.SurfaceMaterials.Add(FName("Panel"), &Panel);
			Arena.SurfaceMaterials.Add(FName("Tile"), &TileMat);
			Arena.SurfaceMaterials.Add(FName("Stone"), &Stone);
			Arena.SurfaceMaterials.Add(FName("Grass"), &Grass);
		}

		StubLog::Lines().clear();
		StubMid::Pool().clear();
		StubProbe::Calls() = 0;
		StubProbe::Paths().clear();
		UMeshComponent Mesh;
		UMaterialInstanceDynamic* Result = Arena.ApplySurface(&Mesh, FName(Style), FLinearColor(0.5f, 0.25f, 0.75f), Tile);
		const std::string Ret = Result ? "mid" + std::to_string(Result->Serial) : std::string("null");

		std::ostringstream Key;
		Key << "map=" << Map << " flags=" << (FlagText.empty() ? "-" : FlagText) << " pack=" << Pack << " hull=" << Hull
			<< " glowmat=" << (Mats & 1) << " worldmats=" << ((Mats >> 1) & 1) << " midfail=" << MidFail
			<< " style=" << (*Style ? Style : "<none>") << " tile=" << Tile;
		Behavior << Key.str() << " | ";
		for (const std::string& L : StubLog::Lines())
		{
			Behavior << L << "; ";
		}
		Behavior << "return " << Ret << "\n";
		Probes << Key.str() << " | calls=" << StubProbe::Calls();
		for (const std::string& P : StubProbe::Paths())
		{
			Probes << " " << P;
			if (P != kProbePath)
			{
				++BadPath;
			}
		}
		Probes << "\n";

		++Cases;
		const bool bKeel = std::string(Map) == "Keel" && !(FlagMask & 1);
		const bool bRamp = std::string(Style) == "ramp" || std::string(Style) == "slide";
		const bool bReads = bKeel && bRamp && (FlagMask & 2);
		const bool bNeeds = bReads && !(FlagMask & 4) && !(FlagMask & 8);
		if (bNeeds)
		{
			++Required;
			if (StubProbe::Calls() == 1)
			{
				++RequiredOk;
			}
		}
		else if (StubProbe::Calls() != 0)
		{
			++Unused;
			UnusedCalls += StubProbe::Calls();
		}

		// Fixed spot expectations (base semantics), so an equal-but-wrong pair of revisions cannot pass.
		if (bKeel && bRamp && Hull)
		{
			const char* Want = !(FlagMask & 2) ? "MI_SB_KeelMauveDark" : (bNeeds && Pack) ? "MI_SB_KeelFrame" : "MI_SB_KeelHazard";
			bool bFound = false;
			for (const std::string& L : StubLog::Lines())
			{
				bFound |= L.rfind("SetMaterial 0 /Game/Shieldbreak/Art/Keel/", 0) == 0 && L.find(std::string(Want) + ".") != std::string::npos;
			}
			if (!bFound)
			{
				++SpotFail;
				std::printf("SPOT FAIL want %s: %s\n", Want, Key.str().c_str());
			}
		}
	}

	std::printf("cases=%ld required=%ld required_with_exactly_one_call=%ld unused_cases_with_calls=%ld unused_calls=%ld bad_path=%ld spot_fail=%ld\n",
		Cases, Required, RequiredOk, Unused, UnusedCalls, BadPath, SpotFail);
	const bool bPass = RequiredOk == Required && Unused == 0 && BadPath == 0 && SpotFail == 0;
	std::printf("%s\n", bPass ? "RESULT GREEN" : "RESULT RED");
	return bPass ? 0 : 1;
}
