// Drives the production MeasurePistolGrip (cut verbatim into grip.inc by cut.py) frame by frame on a fake clock.
// Exit code = number of failed checks.
#include "stubs.h"

namespace ShieldbreakBodyAnimatorPrivate
{
#include "grip.inc"
}
using ShieldbreakBodyAnimatorPrivate::MeasurePistolGrip;

static int Failures = 0;
static void Check(bool bOk, const char* What, const std::string& Detail)
{
	std::printf("%s  %s -- %s\n", bOk ? "PASS" : "FAIL", What, Detail.c_str());
	Failures += bOk ? 0 : 1;
}
static int Probes(const std::string& Name)
{
	int N = 0;
	for (const std::string& L : GLog) { if (L.rfind("Pistol grip of " + Name + ":", 0) == 0) { ++N; } }
	return N;
}
static const double Frame = 1.0 / 60.0;

int main()
{
	// 1. Transient: the first trace (draw frame) runs while the mesh isn't ready; it is ready the next frame, as the
	//    QA log shows (StaticMeshCompiler "Waiting on ... SM_SB_Sniper_NoMag" in the same frame, right after the miss).
	//    The self-test reads the hold 2.2 s after the equip.
	{
		UStaticMesh Mesh{ "Transient_Sniper_NoMag", false, true };
		UStaticMeshComponent Gun; Gun.Mesh = &Mesh;
		GNow = 1000.0;
		const bool bFirst = MeasurePistolGrip(&Gun).bValid;
		Mesh.bReady = true;
		long TracesBefore = GTraces, EarlyTraces = 0;
		bool bAt22 = false;
		for (double T = Frame; T <= 2.2 + 1e-9; T += Frame)
		{
			GNow = 1000.0 + T;
			const long Before = GTraces;
			bAt22 = MeasurePistolGrip(&Gun).bValid;
			if (T < 0.99) { EarlyTraces += GTraces - Before; }
		}
		Check(!bFirst, "transient: the not-ready first trace misses (precondition)", bFirst ? "valid" : "NOT FOUND");
		Check(bAt22, "transient: same asset is valid by the self-test's 2.2 s read", bAt22 ? "valid" : "still NOT FOUND (cached miss)");
		Check(EarlyTraces == 0, "transient: no re-trace in the frames inside the retry gap", std::to_string(EarlyTraces) + " traces");
		Check(Probes(Mesh.Name) <= 2, "transient: at most 2 traces to recover", std::to_string(Probes(Mesh.Name)) + " probes, "
			+ std::to_string(GTraces - TracesBefore) + " line traces after the first");
	}
	// 2. Persistent miss (a mesh with no pistol grip): stays NOT FOUND, traced a bounded number of times over 30 s at 60 FPS.
	{
		UStaticMesh Mesh{ "NoGrip", true, false };
		UStaticMeshComponent Gun; Gun.Mesh = &Mesh;
		bool bEverValid = false;
		long LateTraces = 0;
		for (double T = 0; T <= 30.0; T += Frame)
		{
			GNow = 2000.0 + T;
			const long Before = GTraces;
			bEverValid |= MeasurePistolGrip(&Gun).bValid;
			if (T > 10.0) { LateTraces += GTraces - Before; }
		}
		Check(!bEverValid, "persistent miss: never reported valid", bEverValid ? "valid" : "NOT FOUND");
		const int N = Probes(Mesh.Name);
		Check(N >= 1 && N <= 4, "persistent miss: bounded traces (<= 4 probes in 30 s at 60 FPS)", std::to_string(N) + " probes");
		Check(LateTraces == 0, "persistent miss: no traces after 10 s", std::to_string(LateTraces) + " line traces");
	}
	// 3. Warm valid: found on the first trace, never traced again (even if its collision later went away).
	{
		UStaticMesh Mesh{ "Warm_BattleRifle", true, true };
		UStaticMeshComponent Gun; Gun.Mesh = &Mesh;
		GNow = 3000.0;
		const auto& First = MeasurePistolGrip(&Gun);
		const bool bFirst = First.bValid;
		const double Half = First.HalfWidth, CY = First.Centre.Y;
		const long After = GTraces;
		Mesh.bReady = false;
		bool bAll = true;
		for (double T = Frame; T <= 30.0; T += Frame) { GNow = 3000.0 + T; bAll &= MeasurePistolGrip(&Gun).bValid; }
		char Buf[160];
		std::snprintf(Buf, sizeof(Buf), "half width %.2f, centre Y %.2f, %ld line traces after the first probe, %d probes", Half, CY, GTraces - After, Probes(Mesh.Name));
		Check(bFirst && std::fabs(Half - 1.85) < 0.01 && std::fabs(CY - (-1.30)) < 0.3, "warm valid: first trace finds the 1.85 cm grip", Buf);
		Check(bAll && GTraces == After && Probes(Mesh.Name) == 1, "warm valid: kept, no re-trace for 30 s", Buf);
	}
	// 4. Unrelated assets interleaved every frame: a valid one, a transient one, a persistent miss, and a second object
	//    with the transient one's name (keys are objects, not names).
	{
		UStaticMesh Valid{ "U_Valid", true, true }, Trans{ "U_Trans", false, true }, Miss{ "U_Miss", true, false }, Twin{ "U_Trans", true, true };
		UStaticMeshComponent GV, GT, GM, GW; GV.Mesh = &Valid; GT.Mesh = &Trans; GM.Mesh = &Miss; GW.Mesh = &Twin;
		bool bV = true, bT = false, bM = false, bW = true;
		for (double T = 0; T <= 5.0; T += Frame)
		{
			GNow = 4000.0 + T;
			if (T > 0.0) { Trans.bReady = true; }
			bV &= MeasurePistolGrip(&GV).bValid;
			bT = MeasurePistolGrip(&GT).bValid;
			bM |= MeasurePistolGrip(&GM).bValid;
			bW &= MeasurePistolGrip(&GW).bValid;
		}
		Check(bV && Probes("U_Valid") == 1, "unrelated: valid asset valid every frame, 1 probe", std::to_string(Probes("U_Valid")) + " probes");
		Check(bT, "unrelated: transient asset recovers beside the others", bT ? "valid" : "NOT FOUND");
		Check(!bM && Probes("U_Miss") <= 4, "unrelated: miss stays a miss, bounded", std::to_string(Probes("U_Miss")) + " probes");
		Check(bW, "unrelated: same-name other object unaffected by the transient's miss", bW ? "valid" : "NOT FOUND");
	}
	// 5. No mesh / no Trigger socket: the shared None, nothing traced or cached.
	{
		UStaticMesh Mesh{ "NoSocket", true, true };
		UStaticMeshComponent NoMesh, NoSocket; NoSocket.Mesh = &Mesh; NoSocket.bTriggerSocket = false;
		const long Before = GTraces;
		const bool b1 = MeasurePistolGrip(&NoMesh).bValid, b2 = MeasurePistolGrip(&NoSocket).bValid, b3 = MeasurePistolGrip(nullptr).bValid;
		Check(!b1 && !b2 && !b3 && GTraces == Before && Probes("NoSocket") == 0, "no mesh / no socket / null: invalid, untraced", std::to_string(GTraces - Before) + " traces");
	}
	std::printf("%d failed\n", Failures);
	return Failures;
}
