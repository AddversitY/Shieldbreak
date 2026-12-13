// Late sight loss and low-pillar continuity during a wall-driven death-camera turn (card t_3d9fb033). Compiles
// AShieldbreakCharacter::UpdateDeathCamera and its constants (solve.inc / decl.inc, cut fresh by run.py from a named
// source or a named predicate variant) against the unchanged docs/playtests/2026-12-10_deathcam_soldiers/harness/stubs.h.
//
// Same frame loop, output format and sweep stub as docs/playtests/death-sight/model.cpp (so its seven cases can be
// compared byte for byte with that suite's frozen evidence), extended in two ways only:
//   * each box has its own top (z[0,Top]); the old cases keep Top = 400;
//   * each case has its own drift speed (cm/s; the old cases keep 60).
// Cases (box x then y ranges in cm; drift Dir * min(24, Speed t)):
//   none near far both disp shifted clear      death-sight/model.cpp, unchanged
//   offgrid      near pillar at y[35.25,61.25], drift 61.75 cm/s            (QA t_60733d50 off-grid control)
//   mirrorAlone  clear's mirrored pillar only                                (#41 controls, Lead attachment #41)
//   innerAlone   x[-165,-145] y[65,85] only
//   late         mirrored pillar + x[-165,-145] y[65,85]                     #41 RED: late sight loss 4/8/16
//   offset       mirrored pillar + x[-165,-145] y[265,285]                   (+200 Y: clear)
//   emptyNeg     no box, drift -Y
//   sp400/sp123/sp90  x[-195,-185] y[34,44] top 400/123/90, drift 240 cm/s  #42 (Lead attachment #42): sp123 RED is a
//                false cut on 0354b5b; sp400 has real base sight loss 0/1/2; sp90 has no turn.
// Sight witnesses, kept apart: exact = closed segment Pivot..Eye vs closed box (slab, analytic); sampled = 499 interior
// points (death-static-turn Blocked(), NOT analytic).
// Query stub: a sphere (R > 0) is the old 1000-step sampled sweep; a zero-radius shape (a line trace, as UE treats
// FCollisionShape() / LineShape) is tested with the exact slab. Every query on a scored side-change frame is also
// printed as a "Q ..." line (start, end, radius, hit).
// ShieldbreakOracleFan is a REFERENCE only for the "oracle" variant: 1001 exact rays from Pivot to the chord. It is
// not an Unreal query and no product variant calls it.
#include "stubs.h"
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <string>

class AShieldbreakCharacter : public AActor
{
public:
	bool bAlive = true;
	UCapsuleComponent StubCapsule;
	USkeletalMeshComponent StubBody;
	ACameraActor* DeathCamera = nullptr;
	TWeakObjectPtr<APlayerController> DeathViewer;
	float DeathCameraYaw = 0.f;
	int32 DeathCameraSide = -1;
	bool IsAlive() const { return bAlive; }
	const USkeletalMeshComponent* GetMesh() const { return &StubBody; }
	UCapsuleComponent* GetCapsuleComponent() const { return const_cast<UCapsuleComponent*>(&StubCapsule); }
	void UpdateDeathCamera(float DeltaSeconds);
};

bool ShieldbreakOracleFan(const FVector& Pivot, const FVector& Current, const FVector& Desired);

namespace ShieldbreakCharacterPrivate
{
#include "decl.inc"
}

#include "solve.inc"

struct Box { double X0, X1, Y0, Y1, Top = 400.; };
static std::vector<Box> Boxes;
static double BoxD2(const Box& B, const FVector& P)
{
	const double x = std::max({ 0., B.X0 - P.X, P.X - B.X1 }), y = std::max({ 0., B.Y0 - P.Y, P.Y - B.Y1 }),
		z = std::max({ 0., -P.Z, P.Z - B.Top });
	return x * x + y * y + z * z;
}
static double SolidD2(const FVector& P)
{
	double d = 1e18;
	for (const Box& B : Boxes) { d = std::min(d, BoxD2(B, P)); }
	return d;
}
// Analytic: does the closed segment A..E meet the closed box? (Liang-Barsky slabs.)
static bool Exact(const FVector& A, const FVector& E, const Box& B)
{
	double t0 = 0., t1 = 1.;
	const double a[3] = { A.X, A.Y, A.Z }, d[3] = { E.X - A.X, E.Y - A.Y, E.Z - A.Z };
	const double lo[3] = { B.X0, B.Y0, 0. }, hi[3] = { B.X1, B.Y1, B.Top };
	for (int k = 0; k < 3; ++k)
	{
		if (d[k] == 0.)
		{
			if (a[k] < lo[k] || a[k] > hi[k]) { return false; }
			continue;
		}
		double u = (lo[k] - a[k]) / d[k], v = (hi[k] - a[k]) / d[k];
		if (u > v) { std::swap(u, v); }
		t0 = std::max(t0, u);
		t1 = std::min(t1, v);
		if (t0 > t1) { return false; }
	}
	return true;
}
static bool ExactAny(const FVector& A, const FVector& E)
{
	for (const Box& B : Boxes) { if (Exact(A, E, B)) { return true; } }
	return false;
}

struct QueryRec { FVector A, B; double R; int Hit; };
static std::vector<QueryRec> Queries;
static int Sweeps = 0, Hits = 0;
bool UWorld::SweepSingleByChannel(FHitResult& Hit, const FVector& Start, const FVector& End, const FQuat&, ECollisionChannel,
	const FCollisionShape& Shape, const FCollisionQueryParams&) const
{
	++Sweeps;
	if (Shape.R <= 0.f)
	{
		const bool h = ExactAny(Start, End);
		Hits += h;
		Hit.Location = Start;
		Queries.push_back({ Start, End, 0., h });
		return h;
	}
	const int Steps = 1000;
	for (int i = 0; i <= Steps; ++i)
	{
		const FVector P = Start + (End - Start) * (double(i) / Steps);
		if (SolidD2(P) <= double(Shape.R) * Shape.R)
		{
			++Hits;
			Hit.Location = i == 0 ? Start : Start + (End - Start) * (double(i - 1) / Steps);
			Queries.push_back({ Start, End, Shape.R, 1 });
			return true;
		}
	}
	Queries.push_back({ Start, End, Shape.R, 0 });
	return false;
}
bool ShieldbreakOracleFan(const FVector& Pivot, const FVector& Current, const FVector& Desired)
{
	for (int i = 0; i <= 1000; ++i)
	{
		if (ExactAny(Pivot, Current + (Desired - Current) * (i / 1000.0))) { return true; }
	}
	return false;
}

// Sampled, exactly as death-static-turn/model.cpp Blocked(): 499 interior points, inside means distance 0.
static bool Sampled(const FVector& Eye, const FVector& Pivot, const Box& B)
{
	for (int i = 1; i < 500; ++i)
	{
		if (BoxD2(B, Pivot + (Eye - Pivot) * (i / 500.0)) == 0.) { return true; }
	}
	return false;
}

struct Case { const char* Name; double Dir; std::vector<Box> B; double Speed = 60.; };

int main()
{
	const Box Near{ -145, -115, 34, 60 }, Mirror{ -145, -115, -60, -34 }, Inner{ -165, -145, 65, 85 };
	const std::vector<Case> Cases = {
		{ "none", 1, {} },
		{ "near", 1, { Near } },
		{ "far", 1, { { -259, -219, 70, 130 } } },
		{ "both", 1, { Near, { -259, -219, 70, 130 } } },
		{ "disp", 1, { Near, { -259, -219, 275, 335 } } },
		{ "shifted", 1, { Near, { -259, -219, 145, 205 } } },
		{ "clear", -1, { Mirror } },
		{ "offgrid", 1, { { -145, -115, 35.25, 61.25 } }, 61.75 },
		{ "mirrorAlone", -1, { Mirror } },
		{ "innerAlone", -1, { Inner } },
		{ "late", -1, { Mirror, Inner } },
		{ "offset", -1, { Mirror, { -165, -145, 265, 285 } } },
		{ "emptyNeg", -1, {} },
		{ "sp400", 1, { { -195, -185, 34, 44, 400. } }, 240. },
		{ "sp123", 1, { { -195, -185, 34, 44, 123. } }, 240. },
		{ "sp90", 1, { { -195, -185, 34, 44, 90. } }, 240. },
	};
	for (const char* mode : { "main", "own" }) for (int hz : { 30, 60, 120 }) for (int on : { 0, 1 }) for (const Case& K : Cases)
	{
		const bool own = std::strcmp(mode, "own") == 0;
		Boxes = K.B; Sweeps = Hits = 0;
		ShieldbreakCharacterPrivate::CVarDeathCamClearSoldiers.V = on;
		AShieldbreakCharacter dead; dead.bAlive = false; dead.StubBody.Pelvis = FVector(0, 0, 20);
		ACameraActor c; c.Loc = FVector(0, 0, 80); ACameraActor foreign; foreign.Loc = FVector(500, 500, 500);
		APlayerController pc; pc.View = &c; dead.DeathViewer.P = &pc; dead.DeathCamera = &c;
		GWorldStub.Characters = { &dead };
		dead.UpdateDeathCamera(0.f);
		for (int t = 0; t < hz; ++t) { dead.UpdateDeathCamera(1.f / hz); }
		const int SettleSweeps = Sweeps, SettleSide = dead.DeathCameraSide;
		uint64_t hash = 1469598103934665603ull;
		int eye = 0, sphere = 0, exact = 0, sampled = 0, disagree = 0, changes = 0, change_tick = -1;
		int exact_b[2] = { 0, 0 }, sampled_b[2] = { 0, 0 };
		int turn_sweeps = 0, steady_sweeps = 0, max_steady = 0, max_frame = 0, view_miss = 0, retake = 0, foreign_moved = 0;
		double max_step = 0., turn_step = 0.;
		int prev = dead.DeathCameraSide;
		FVector last = c.Loc;
		std::vector<std::string> qlines;
		for (int t = 1; t <= 2 * hz; ++t)
		{
			dead.StubBody.Pelvis.Y = K.Dir * std::min(24., K.Speed * t / hz);
			const FVector Pivot(0, dead.StubBody.Pelvis.Y, 60);
			if (own && t == 2) { pc.View = &pc; }
			if (own && (t == 3 || t == 4)) { pc.View = &foreign; }
			if (own && t == 5) { pc.View = &c; }
			const int Before = Sweeps;
			const FVector Was = c.Loc;
			Queries.clear();
			dead.UpdateDeathCamera(1.f / hz);
			const int q = Sweeps - Before;
			if (own && t == 2) { retake += pc.View == &c; }
			if (own && (t == 3 || t == 4)) { foreign_moved += !(c.Loc.X == Was.X && c.Loc.Y == Was.Y && c.Loc.Z == Was.Z) || pc.View != &foreign; continue; }
			view_miss += pc.View != &c;
			const bool turn = dead.DeathCameraSide != prev;
			if (turn) { ++changes; if (change_tick < 0) { change_tick = t; } }
			prev = dead.DeathCameraSide;
			max_frame = std::max(max_frame, q);
			if (turn) { turn_sweeps += q; } else { steady_sweeps += q; max_steady = std::max(max_steady, q); }
			if (turn)
			{
				for (const QueryRec& Q : Queries)
				{
					char qb[256];
					std::snprintf(qb, sizeof qb, "Q %s,%s,%d,%d,%d,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%g,%d", mode, K.Name, hz, on, t,
						Q.A.X, Q.A.Y, Q.A.Z, Q.B.X, Q.B.Y, Q.B.Z, Q.R, Q.Hit);
					qlines.push_back(qb);
				}
			}
			const double step = FVector::Dist(last, c.Loc);
			last = c.Loc;
			max_step = std::max(max_step, step);
			if (turn) { turn_step = std::max(turn_step, step); }
			const double d = SolidD2(c.Loc);
			eye += d == 0.; sphere += d < 400.;
			bool fe = false, fs = false;
			char cols[2][32] = { "-", "-" };
			for (size_t k = 0; k < Boxes.size(); ++k)
			{
				const bool e = Exact(Pivot, c.Loc, Boxes[k]), s = Sampled(c.Loc, Pivot, Boxes[k]);
				exact_b[k] += e; sampled_b[k] += s; fe |= e; fs |= s; disagree += e != s;
				std::snprintf(cols[k], sizeof cols[k], "%d/%d/%d/%d", BoxD2(Boxes[k], c.Loc) == 0., BoxD2(Boxes[k], c.Loc) < 400., e, s);
			}
			exact += fe; sampled += fs;
			char buf[96]; const int n = std::snprintf(buf, sizeof buf, "%a,%a,%a;", c.Loc.X, c.Loc.Y, c.Loc.Z);
			for (int k = 0; k < n; ++k) { hash = (hash ^ (unsigned char)buf[k]) * 1099511628211ull; }
			std::printf("F %s,%s,%d,%d,%d,%d,%d,%d,%.4f,%.4f,%.4f,%.1f,%.4f,%s,%s\n", mode, K.Name, hz, on, t, dead.DeathCameraSide,
				turn, q, c.Loc.X, c.Loc.Y, c.Loc.Z, Pivot.Y, step, cols[0], cols[1]);
		}
		std::printf("S mode=%s case=%s hz=%d on=%d settle_side=%d settle_sweeps=%d side=%d side_changes=%d change_tick=%d "
			"turn_sweeps=%d steady_sweeps=%d max_steady_frame_sweeps=%d max_frame_sweeps=%d sweep_hits=%d eye_in_solid=%d "
			"sphere_overlap=%d sight_exact=%d sight_sampled=%d exact_b0=%d exact_b1=%d sampled_b0=%d sampled_b1=%d "
			"witness_disagree=%d max_step=%.2f turn_step=%.2f view_miss=%d retake=%d foreign_moved=%d end=%.2f,%.2f,%.2f path=%016llx\n",
			mode, K.Name, hz, on, SettleSide, SettleSweeps, dead.DeathCameraSide, changes, change_tick, turn_sweeps, steady_sweeps,
			max_steady, max_frame, Hits, eye, sphere, exact, sampled, exact_b[0], exact_b[1], sampled_b[0], sampled_b[1], disagree,
			max_step, turn_step, view_miss, retake, foreign_moved, c.Loc.X, c.Loc.Y, c.Loc.Z, (unsigned long long)hash);
		for (const std::string& l : qlines) { std::printf("%s\n", l.c_str()); }
	}
	return 0;
}
