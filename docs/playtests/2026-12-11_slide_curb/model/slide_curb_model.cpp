// Portable 2D (x, z) model of Shieldbreak's sprint -> crouch -> slide over a curb drop.
// NOT Unreal: it re-implements the decision logic of UShieldbreakMovementComponent
// (UpdateCharacterStateBeforeMovement / EnterSlide / PhysSlide / FindSlideSurface) and the parts of
// UCharacterMovementComponent it leans on (FindFloor, AdjustFloorHeight, swept moves, falling, landing,
// walking braking) for one capsule over one box edge. Numbers are model output; the desktop self-test
// "A slide keeps one slide over a 40 cm curb" is the acceptance test.
//
// Variants:  main   = origin/main 73a39b0 (centre line trace, 30 cm reach, no step-down snap)
//            snap30 = engine/slide-step-down 58f93eb (snap onto a floor within 30 cm, sb.SlideStepDown 1)
//            fix    = this change: the slide keeps any floor the walk would step down to (MaxStepHeight 45 + MAX_FLOOR_DIST 2.4)
// Build: g++ -O2 -std=c++17 -Wall -Wextra -Wshadow slide_curb_model.cpp -o slide_curb_model
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

namespace {
constexpr double R = 40.0, HHStand = 92.0, HHCrouch = 58.0;
constexpr double Gravity = -980.0 * 1.6;
constexpr double SprintSpeed = 1020, SlideMinEntry = 650, SlideBoost = 450, SlideMax = 1450, SlideExit = 380;
constexpr double SlideFriction = 0.35, SlideBraking = 530, Glue = 120;
constexpr double MaxStepHeight = 45, MaxFloorDist = 2.4, MinFloorDist = 1.9, WalkableZ = 0.71;
constexpr double CrouchSpeed = 260, GroundFriction = 8, BrakingFrictionFactor = 2, BrakingDecel = 3200;
constexpr double LegacyReach = 30;

enum class Variant { Main, Snap30, Fix };
enum class Mode { Walk, Slide, Fall };

struct World { double Edge, Drop; };  // box: x < Edge, z < Drop (platform top at Drop); floor z < 0.

struct Contact { double Dist; double Nx, Nz; bool Face; };

// Signed clearance of a sphere at (bx, bz) to the world, with the outward normal at the closest point.
Contact Clearance(const World& W, double bx, double bz)
{
	Contact Best{ bz - R, 0, 1, true };  // lower floor
	double Px, Pz; bool Face;
	if (bx <= W.Edge) { Px = bx; Pz = W.Drop; Face = true; }
	else if (bz <= W.Drop) { Px = W.Edge; Pz = bz; Face = false; }
	else { Px = W.Edge; Pz = W.Drop; Face = false; }
	const double Dx = bx - Px, Dz = bz - Pz, L = std::hypot(Dx, Dz);
	if (bx <= W.Edge && bz <= W.Drop) { Best = { -(W.Drop - bz) - R, 0, 1, true }; return Best; }
	const double D = L - R;
	if (D < Best.Dist) { Best = { D, L > 1e-9 ? Dx / L : 0, L > 1e-9 ? Dz / L : 1, Face }; }
	return Best;
}

struct Pawn
{
	double X = 0, Z = 0, Vx = 0, Vz = 0, HH = HHStand;
	Mode M = Mode::Walk;
	bool WantsCrouch = false, Crouched = false;
	double MinClear = 1e9;
	double Bx() const { return X; }
	double Bz() const { return Z - HH + R; }
};

struct Hit { bool Blocked = false; double Time = 1; double Nx = 0, Nz = 1; bool Walkable = false; };

// Swept move of the bottom sphere; stops 0.1 short of contact like SafeMoveUpdatedComponent's pull-back.
Hit Sweep(const World& W, Pawn& P, double Dx, double Dz)
{
	Hit H;
	const double Len = std::hypot(Dx, Dz);
	if (Len < 1e-9) return H;
	auto ClearAt = [&](double T) { return Clearance(W, P.Bx() + Dx * T, P.Bz() + Dz * T).Dist; };
	const int Steps = std::max(8, static_cast<int>(Len / 0.25));
	double Lo = 0, Hi = -1;
	for (int I = 1; I <= Steps; ++I)
	{
		const double T = static_cast<double>(I) / Steps;
		if (ClearAt(T) < 0) { Hi = T; break; }
		Lo = T;
	}
	if (Hi < 0) { P.X += Dx; P.Z += Dz; return H; }
	for (int I = 0; I < 40; ++I) { const double Mid = (Lo + Hi) / 2; (ClearAt(Mid) < 0 ? Hi : Lo) = Mid; }
	const double Back = std::min(Lo, 0.1 / Len);
	const double T = Lo - Back;
	P.X += Dx * T; P.Z += Dz * T;
	const Contact C = Clearance(W, P.Bx() + Dx * Hi, P.Bz() + Dz * Hi);
	H.Blocked = true; H.Time = T; H.Nx = C.Nx; H.Nz = C.Nz;
	// ImpactNormal of a face is up; of the corner it's the contact direction.
	H.Walkable = (C.Face ? 1.0 : C.Nz) >= WalkableZ;
	return H;
}

struct Floor { bool Walkable = false; double Dist = 1e9; double Nx = 0, Nz = 1; };

// FindFloor: capsule sweep down MaxStepHeight + MaxFloorDist, falling back to a centre line trace when the sweep
// hit is not walkable (the CMC's bLineTrace path).
Floor FindFloor(const World& W, const Pawn& P)
{
	Floor F;
	const double Reach = MaxStepHeight + MaxFloorDist;
	double Best = 1e9, Nx = 0, Nz = 1; bool Face = true;
	const double Bz = P.Bz(), Bx = P.Bx();
	if (Bz - R >= -1e-6) { Best = Bz - R; }  // lower floor
	if (Bx <= W.Edge) { const double D = Bz - R - W.Drop; if (D >= -1e-6 && D < Best) { Best = D; Face = true; Nx = 0; Nz = 1; } }
	else if (Bx - W.Edge < R)
	{
		const double Zc = W.Drop + std::sqrt(R * R - (Bx - W.Edge) * (Bx - W.Edge));
		const double D = Bz - Zc;
		if (D >= -1e-6 && D < Best) { Best = D; Face = false; const double L = std::hypot(Bx - W.Edge, Zc - W.Drop); Nx = (Bx - W.Edge) / L; Nz = (Zc - W.Drop) / L; }
	}
	if (Best > Reach) return F;
	const bool Walk = (Face ? 1.0 : Nz) >= WalkableZ;
	if (Walk) { F = { true, std::max(0.0, Best), Face ? 0.0 : Nx, Face ? 1.0 : Nz }; return F; }
	// Line trace from the centre.
	const double Feet = P.Z - P.HH;
	const double Under = Bx <= W.Edge ? W.Drop : 0.0;
	const double LineDist = Feet - Under;
	if (LineDist <= Reach) { F = { true, std::max(0.0, LineDist), 0, 1 }; }
	return F;
}

// FindSlideSurface: centre line trace HalfHeight + Reach down: 30 on main / snap30, MaxStepHeight with the fix, so
// the slide keeps any floor the walk would step down to. The trace hits a face, so its normal is the face's.
bool SlideSurface(const World& W, const Pawn& P, Variant V, double Reach, double& Nx, double& Nz)
{
	(void)V;
	const double Under = P.X <= W.Edge ? W.Drop : 0.0;
	if (P.Z - Under <= P.HH + Reach) { Nx = 0; Nz = 1; return true; }
	return false;
}

struct Stats
{
	int PressTick = -1, EntryTick = -1, Entries = 0, Scrapes = 0, FallTicks = 0, Landings = 0;
	double ClearAt = -1, LandedX = -1, GapAfter = -1, SpeedEdge = 0, SpeedAfter = 0, PeakSpeedAfter = 0, MinClear = 1e9;
	int PersistentPenTicks = 0;
	std::string Trace;
};

void Crouch(Pawn& P, bool bOn)
{
	if (bOn && !P.Crouched) { P.Z -= HHStand - HHCrouch; P.HH = HHCrouch; P.Crouched = true; }  // base maintained
	if (!bOn && P.Crouched) { P.Z += HHStand - HHCrouch; P.HH = HHStand; P.Crouched = false; }
}

void PhysFall(const World& W, Pawn& P, double Dt, Stats& S);
void PhysWalk(const World& W, Pawn& P, double Dt);

void SlideMove(const World& W, Pawn& P, double Dt, Variant V, Stats& S)
{
	const double Reach = V == Variant::Fix ? MaxStepHeight + MaxFloorDist : LegacyReach;
	double Nx, Nz;
	if (!SlideSurface(W, P, V, Reach, Nx, Nz)) { P.M = Mode::Fall; PhysFall(W, P, Dt, S); return; }
	// Gravity along the surface.
	const double Gn = Gravity * Nz;  // g . n
	P.Vx += (0 - Gn * Nx) * Dt; P.Vz += (Gravity - Gn * Nz) * Dt;
	const double Sp = std::hypot(P.Vx, P.Vz);
	if (Sp > 1e-6) { const double Ns = std::clamp(Sp - (SlideFriction * Sp + SlideBraking) * Dt, 0.0, SlideMax); P.Vx *= Ns / Sp; P.Vz *= Ns / Sp; }
	{ const double Vn = P.Vx * Nx + P.Vz * Nz; P.Vx -= Vn * Nx; P.Vz -= Vn * Nz; }
	const double X0 = P.X, Z0 = P.Z;
	double Rx = P.Vx * Dt, Rz = (P.Vz - Glue) * Dt;
	for (int Pass = 0; Pass < 3 && std::hypot(Rx, Rz) > 1e-6; ++Pass)
	{
		const Hit H = Sweep(W, P, Rx, Rz);
		if (!H.Blocked) break;
		const double Lx = Rx * (1 - H.Time), Lz = Rz * (1 - H.Time);
		const double Dn = Lx * H.Nx + Lz * H.Nz;
		Rx = Lx - Dn * H.Nx; Rz = Lz - Dn * H.Nz;  // ComputeSlideVector / SlideAlongSurface
		if (!(H.Walkable && Pass < 2)) { Sweep(W, P, Rx, Rz); break; }
	}
	const double MovedX = (P.X - X0) / Dt, MovedZ = (P.Z - Z0) / Dt;
	P.Vx = MovedX; P.Vz = std::max(MovedZ, P.Vz);
	if (V != Variant::Main)
	{
		const Floor F = FindFloor(W, P);
		if (F.Walkable && F.Dist > MaxFloorDist && F.Dist <= Reach) { Sweep(W, P, 0, -(F.Dist - (MinFloorDist + MaxFloorDist) / 2)); }
	}
	if (!SlideSurface(W, P, V, Reach, Nx, Nz)) P.M = Mode::Fall;
	else if (std::fabs(P.Vx) < SlideExit) P.M = Mode::Walk;
}

void PhysFall(const World& W, Pawn& P, double Dt, Stats& S)
{
	++S.FallTicks;
	const double Vz0 = P.Vz;
	P.Vz += Gravity * Dt;
	double Rx = P.Vx * Dt, Rz = (Vz0 + P.Vz) / 2 * Dt;
	for (int Pass = 0; Pass < 3 && std::hypot(Rx, Rz) > 1e-6; ++Pass)
	{
		const Hit H = Sweep(W, P, Rx, Rz);
		if (!H.Blocked) break;
		const Floor F = FindFloor(W, P);
		if (H.Walkable && F.Walkable && F.Dist <= MaxFloorDist && P.Vz <= 0)
		{
			P.M = Mode::Walk; P.Vz = 0; ++S.Landings;
			PhysWalk(W, P, Dt * (1 - H.Time));
			return;
		}
		const double Lx = Rx * (1 - H.Time), Lz = Rz * (1 - H.Time);
		const double Dn = Lx * H.Nx + Lz * H.Nz;
		Rx = Lx - Dn * H.Nx; Rz = Lz - Dn * H.Nz;
		const double Vn = P.Vx * H.Nx + P.Vz * H.Nz;
		if (Vn < 0) { P.Vx -= Vn * H.Nx; P.Vz -= Vn * H.Nz; }
	}
}

void PhysWalk(const World& W, Pawn& P, double Dt)
{
	if (Dt <= 1e-6) return;
	const bool Sprinting = !P.Crouched;
	const double Max = Sprinting ? SprintSpeed : CrouchSpeed;
	double V = P.Vx;
	if (V > Max)
	{
		// ApplyVelocityBraking (Friction * BrakingFrictionFactor, BrakingDecelerationWalking), substeps of 1/33 s,
		// not below max speed while accelerating forward.
		double Left = Dt;
		while (Left > 1e-6) { const double Sub = std::min(Left, 1.0 / 33); V -= (GroundFriction * BrakingFrictionFactor * V + BrakingDecel) * Sub; Left -= Sub; }
		V = std::max(V, Max);
	}
	else V = std::min(Max, V + 6000 * Dt);
	P.Vx = V; P.Vz = 0;
	Sweep(W, P, V * Dt, 0);
	const Floor F = FindFloor(W, P);
	if (!F.Walkable) { P.M = Mode::Fall; return; }
	if (F.Dist > MaxFloorDist || F.Dist < MinFloorDist) Sweep(W, P, 0, -(F.Dist - (MinFloorDist + MaxFloorDist) / 2));
}

Stats Run(Variant V, double Hz, double Drop, double PressBeforeEdge, bool Verbose)
{
	const World W{ 1000.0, Drop };
	const double Dt = 1.0 / Hz;
	Pawn P; P.X = 0; P.Z = Drop + HHStand + 2.15; P.Vx = SprintSpeed; P.M = Mode::Walk;
	Stats S;
	bool WasSliding = false;
	const double Clear = W.Edge + R + 2;
	for (int Tick = 0; Tick < static_cast<int>(3.0 * Hz); ++Tick)
	{
		// Input (player controller ticks before the pawn's movement): one crouch press, held.
		if (S.PressTick < 0 && P.X >= W.Edge - PressBeforeEdge) { S.PressTick = Tick; P.WantsCrouch = true; }
		// UpdateCharacterStateBeforeMovement.
		if (P.M == Mode::Walk && P.WantsCrouch && std::fabs(P.Vx) >= SlideMinEntry)
		{
			P.Vx = std::min(SlideMax, P.Vx + SlideBoost); P.M = Mode::Slide; ++S.Entries;
			if (S.EntryTick < 0) S.EntryTick = Tick;
		}
		Crouch(P, P.WantsCrouch);
		switch (P.M) { case Mode::Walk: PhysWalk(W, P, Dt); break; case Mode::Slide: SlideMove(W, P, Dt, V, S); break; case Mode::Fall: PhysFall(W, P, Dt, S); break; }
		// Audio component tick: one scrape per not-sliding -> sliding transition.
		const bool Sliding = P.M == Mode::Slide;
		if (Sliding && !WasSliding) ++S.Scrapes;
		WasSliding = Sliding;
		const double C = Clearance(W, P.Bx(), P.Bz()).Dist;
		S.MinClear = std::min(S.MinClear, C);
		if (C < -0.5) ++S.PersistentPenTicks;
		const double Gap = P.Z - P.HH - 0.0;
		if (P.X < W.Edge - 40) S.SpeedEdge = P.Vx;
		if (P.X >= Clear)
		{
			const double T = Tick * Dt;
			if (S.ClearAt < 0) S.ClearAt = T;
			if (S.LandedX < 0 && Gap <= 3) S.LandedX = P.X - Clear;
			if (S.GapAfter < 0 && T - S.ClearAt >= 0.1 - 1e-9) { S.GapAfter = Gap; S.SpeedAfter = P.Vx; }
		}
		if (P.X > W.Edge - 20 && P.X < Clear + 400) S.PeakSpeedAfter = std::max(S.PeakSpeedAfter, P.X > W.Edge ? P.Vx : 0.0);
		if (Verbose && P.X > W.Edge - 60 && P.X < Clear + 200)
		{
			char Line[200];
			std::snprintf(Line, sizeof Line, "  t%03d x%+8.2f gap %6.2f v %7.2f mode %s clear %+6.2f\n", Tick, P.X - W.Edge, Gap, P.Vx,
				P.M == Mode::Walk ? "walk " : P.M == Mode::Slide ? "slide" : "fall ", C);
			S.Trace += Line;
		}
		if (P.X > Clear + 600) break;
	}
	return S;
}
}  // namespace

int main(int Argc, char** Argv)
{
	const bool Verbose = Argc > 1 && std::strcmp(Argv[1], "-v") == 0;
	const char* Names[] = { "main", "snap30", "fix" };
	std::printf("variant hz drop | press->entry ticks | entries scrapes fallTicks landings | landedPastClear gap@0.1s | v_edge v@0.1s v_peak_after | minClear penTicks\n");
	for (int Vi = 0; Vi < 3; ++Vi)
		for (double Hz : { 30.0, 60.0, 120.0 })
			for (double Drop : { 20.0, 30.0, 35.0, 40.0, 45.0, 60.0 })
			{
				const Stats S = Run(static_cast<Variant>(Vi), Hz, Drop, 500.0, Verbose);
				std::printf("%-6s %3.0f %2.0f | %d | %d %d %3d %d | %7.2f %6.2f | %7.2f %7.2f %7.2f | %6.2f %d\n", Names[Vi], Hz, Drop,
					S.EntryTick - S.PressTick, S.Entries, S.Scrapes, S.FallTicks, S.Landings, S.LandedX, S.GapAfter,
					S.SpeedEdge, S.SpeedAfter, S.PeakSpeedAfter, S.MinClear, S.PersistentPenTicks);
				if (Verbose) std::fputs(S.Trace.c_str(), stdout);
			}
	// Input at the curb itself: the press lands while the walk is stepping down the curb.
	std::printf("\npress at/after the edge (drop 40): variant hz pressOffset | press->entry ticks entries scrapes fallTicks minClear\n");
	for (int Vi = 0; Vi < 3; ++Vi)
		for (double Hz : { 30.0, 60.0, 120.0 })
			for (double Off : { 20.0, 0.0, -20.0, -45.0 })
			{
				const Stats S = Run(static_cast<Variant>(Vi), Hz, 40.0, Off, false);
				std::printf("%-6s %3.0f %+4.0f | %d %d %d %3d %6.2f\n", Names[Vi], Hz, -Off, S.EntryTick - S.PressTick, S.Entries, S.Scrapes,
					S.FallTicks, S.MinClear);
			}
	return 0;
}
