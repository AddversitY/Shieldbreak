// Pillar crossing on a soldier-driven side change (card t_56ed66f8). Compiles AShieldbreakCharacter::UpdateDeathCamera
// and its constants (solve.inc / decl.inc, cut fresh by run.py from a named source) against the existing stubs.h.
// Lead geometry: soldier capsule R40/H92 approaches the settled side-0 spot from y -180 to -60 at 240 cm/s.
// Wall 0: none. Wall 1: solid pillar x[-259,-219] y[70,130] z[0,400]. Wall 2: the same pillar displaced to y[270,330].
#include "stubs.h"
#include <algorithm>
#include <cstdint>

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

namespace ShieldbreakCharacterPrivate
{
#include "decl.inc"
}

#include "solve.inc"

static int WallMode = 0;
static double BoxD2(const FVector& P)
{
	const double CY = WallMode == 2 ? 300. : 100.;
	const double x = std::max(0., std::fabs(P.X + 239.) - 20.), y = std::max(0., std::fabs(P.Y - CY) - 30.),
		z = std::max(0., std::fabs(P.Z - 200.) - 200.);
	return x * x + y * y + z * z;
}
static int Sweeps = 0, HitWall = 0, HitPawn = 0;
bool UWorld::SweepSingleByChannel(FHitResult& Hit, const FVector& Start, const FVector& End, const FQuat&, ECollisionChannel,
	const FCollisionShape& Shape, const FCollisionQueryParams& Params) const
{
	++Sweeps;
	const int Steps = 400;
	for (int i = 0; i <= Steps; ++i)
	{
		const FVector P = Start + (End - Start) * (double(i) / Steps);
		const FVector Back = i == 0 ? Start : Start + (End - Start) * (double(i - 1) / Steps);
		if (WallMode && BoxD2(P) <= double(Shape.R) * Shape.R)
		{
			++HitWall; Hit.Location = Back; return true;
		}
		for (const AShieldbreakCharacter* C : Characters)
		{
			bool bIgnored = false;
			for (const AActor* I : Params.Ignored) { bIgnored |= I == C; }
			if (bIgnored || !C->IsAlive()) { continue; }
			const FVector O = P - C->StubCapsule.C;
			const double Z = std::max(0.0, std::fabs(O.Z) - (C->StubCapsule.H - C->StubCapsule.R));
			if (O.X * O.X + O.Y * O.Y + Z * Z <= std::pow(C->StubCapsule.R + Shape.R, 2))
			{
				++HitPawn; Hit.Location = Back; return true;
			}
		}
	}
	return false;
}

// Eye inside the soldier's capsule (+10 cm), as the existing harness measures it.
static bool EyeInPawn(const FVector& Eye, const AShieldbreakCharacter& S)
{
	const FVector O = Eye - S.StubCapsule.C;
	const double R = S.StubCapsule.R + 10.0;
	const double Z = std::max(0.0, std::fabs(O.Z) - (S.StubCapsule.H + 10.0 - R));
	return O.X * O.X + O.Y * O.Y + Z * Z < R * R;
}
// Camera-to-pivot line passes through solid (pillar or living soldier capsule).
static bool SightBlocked(const FVector& Eye, const FVector& Pivot, const AShieldbreakCharacter& S)
{
	for (int i = 1; i < 200; ++i)
	{
		const FVector P = Eye + (Pivot - Eye) * (i / 200.0);
		if (WallMode && BoxD2(P) == 0.) { return true; }
		if (S.bAlive)
		{
			const FVector O = P - S.StubCapsule.C;
			const double Z = std::max(0.0, std::fabs(O.Z) - (S.StubCapsule.H - S.StubCapsule.R));
			if (O.X * O.X + O.Y * O.Y + Z * Z < double(S.StubCapsule.R) * S.StubCapsule.R) { return true; }
		}
	}
	return false;
}

int main()
{
	for (int hz : { 30, 60, 120 }) for (int on : { 0, 1 }) for (int wall : { 0, 1, 2 }) for (int pawn : { 0, 1 })
	{
		WallMode = wall; Sweeps = HitWall = HitPawn = 0;
		ShieldbreakCharacterPrivate::CVarDeathCamClearSoldiers.V = on;
		AShieldbreakCharacter dead, s; dead.bAlive = false; dead.StubBody.Pelvis = FVector(0, 0, 20);
		ACameraActor c; c.Loc = FVector(0, 0, 80); APlayerController pc; pc.View = &c; dead.DeathViewer.P = &pc; dead.DeathCamera = &c;
		s.bAlive = pawn; s.StubCapsule.R = 40; s.StubCapsule.H = 92; s.StubCapsule.C = FVector(-280, -180, 92);
		GWorldStub.Characters = { &dead, &s };
		const FVector Pivot(0, 0, 60);
		dead.UpdateDeathCamera(0.f);
		for (int t = 0; t < hz; ++t) { dead.UpdateDeathCamera(1.f / hz); }
		const int SettleSweeps = Sweeps;
		uint64_t hash = 1469598103934665603ull;
		int eye = 0, overlap = 0, inpawn = 0, sight = 0, changes = 0, prev = dead.DeathCameraSide;
		for (int t = 1; t <= 2 * hz; ++t)
		{
			s.StubCapsule.C.Y = std::min(-60., -180. + 240. * t / hz); s.Vel.Y = t * 2 < hz ? 240. : 0.;
			dead.UpdateDeathCamera(1.f / hz);
			changes += dead.DeathCameraSide != prev; prev = dead.DeathCameraSide;
			eye += wall && BoxD2(c.Loc) == 0.; overlap += wall && BoxD2(c.Loc) < 400.;
			inpawn += pawn && EyeInPawn(c.Loc, s); sight += SightBlocked(c.Loc, Pivot, s);
			char buf[96]; const int n = std::snprintf(buf, sizeof buf, "%.6f,%.6f,%.6f;", c.Loc.X, c.Loc.Y, c.Loc.Z);
			for (int k = 0; k < n; ++k) { hash = (hash ^ (unsigned char)buf[k]) * 1099511628211ull; }
		}
		std::printf("hz=%d on=%d wall=%d pawn=%d end=%.2f,%.2f,%.2f side=%d side_changes=%d settle_sweeps=%d run_sweeps=%d "
			"sweep_wall_hits=%d sweep_pawn_hits=%d eye_in_box=%d sphere_overlap=%d eye_in_pawn=%d sight_blocked=%d path=%016llx\n",
			hz, on, wall, pawn, c.Loc.X, c.Loc.Y, c.Loc.Z, dead.DeathCameraSide, changes, SettleSweeps, Sweeps - SettleSweeps,
			HitWall, HitPawn, eye, overlap, inpawn, sight, (unsigned long long)hash);
	}
	return 0;
}
