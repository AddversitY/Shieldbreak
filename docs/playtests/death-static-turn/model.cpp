// Wall-driven side change past a second pillar, no living soldier (card t_a280b3ae). Compiles
// AShieldbreakCharacter::UpdateDeathCamera and its constants (solve.inc / decl.inc, cut fresh by run.py from a named
// source) against the existing docs/playtests/2026-12-10_deathcam_soldiers/harness/stubs.h.
// Geometry (cm): after a 1 s settle the pelvis drifts in Y from 0 to +24 at 60 cm/s. Near pillar x[-145,-115] y[34,60]
// takes side 0 away (0 -> 1); far pillar x[-259,-219] y[70,130] sits across the straight ease. Both z[0,400].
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

static bool NearOn = false, FarOn = false;
static double Box(const FVector& P, double CX, double CY, double RX, double RY)
{
	const double x = std::max(0., std::fabs(P.X - CX) - RX), y = std::max(0., std::fabs(P.Y - CY) - RY),
		z = std::max(0., std::fabs(P.Z - 200.) - 200.);
	return x * x + y * y + z * z;
}
static double NearD2(const FVector& P) { return NearOn ? Box(P, -130., 47., 15., 13.) : 1e18; }
static double FarD2(const FVector& P) { return FarOn ? Box(P, -239., 100., 20., 30.) : 1e18; }
static double SolidD2(const FVector& P) { return std::min(NearD2(P), FarD2(P)); }

static int Sweeps = 0, Hits = 0;
bool UWorld::SweepSingleByChannel(FHitResult& Hit, const FVector& Start, const FVector& End, const FQuat&, ECollisionChannel,
	const FCollisionShape& Shape, const FCollisionQueryParams&) const
{
	++Sweeps;
	const int Steps = 1000;
	for (int i = 0; i <= Steps; ++i)
	{
		const FVector P = Start + (End - Start) * (double(i) / Steps);
		if (SolidD2(P) <= double(Shape.R) * Shape.R)
		{
			++Hits;
			Hit.Location = i == 0 ? Start : Start + (End - Start) * (double(i - 1) / Steps);
			return true;
		}
	}
	return false;
}

// Pivot-to-eye line through a solid (sampled strictly between the ends).
static bool Blocked(const FVector& Eye, const FVector& Pivot, double (*D2)(const FVector&))
{
	for (int i = 1; i < 500; ++i)
	{
		if (D2(Pivot + (Eye - Pivot) * (i / 500.0)) == 0.) { return true; }
	}
	return false;
}

int main()
{
	for (int hz : { 30, 60, 120 }) for (int on : { 0, 1 }) for (int nearb : { 0, 1 }) for (int farb : { 0, 1 })
	{
		NearOn = nearb; FarOn = farb; Sweeps = Hits = 0;
		ShieldbreakCharacterPrivate::CVarDeathCamClearSoldiers.V = on;
		AShieldbreakCharacter dead; dead.bAlive = false; dead.StubBody.Pelvis = FVector(0, 0, 20);
		ACameraActor c; c.Loc = FVector(0, 0, 80); APlayerController pc; pc.View = &c; dead.DeathViewer.P = &pc; dead.DeathCamera = &c;
		GWorldStub.Characters = { &dead };
		dead.UpdateDeathCamera(0.f);
		for (int t = 0; t < hz; ++t) { dead.UpdateDeathCamera(1.f / hz); }
		const int SettleSweeps = Sweeps, SettleSide = dead.DeathCameraSide;
		uint64_t hash = 1469598103934665603ull;
		int eye = 0, eyefar = 0, sphere = 0, sight = 0, sightnear = 0, sightfar = 0, changes = 0, first = -1, change_tick = -1;
		int prev = dead.DeathCameraSide;
		int max_frame_sweeps = 0;
		for (int t = 1; t <= 2 * hz; ++t)
		{
			dead.StubBody.Pelvis.Y = std::min(24., 60. * t / hz);
			const FVector Pivot(0, dead.StubBody.Pelvis.Y, 60);
			const int Before = Sweeps;
			dead.UpdateDeathCamera(1.f / hz);
			max_frame_sweeps = std::max(max_frame_sweeps, Sweeps - Before);
			if (dead.DeathCameraSide != prev) { ++changes; if (change_tick < 0) { change_tick = t; } }
			prev = dead.DeathCameraSide;
			const double d = SolidD2(c.Loc);
			eye += d == 0.; eyefar += FarD2(c.Loc) == 0.; sphere += d < 400.;
			if (d == 0. && first < 0) { first = t; }
			const bool bn = Blocked(c.Loc, Pivot, NearD2), bf = Blocked(c.Loc, Pivot, FarD2);
			sight += bn || bf; sightnear += bn; sightfar += bf;
			char buf[96]; const int n = std::snprintf(buf, sizeof buf, "%a,%a,%a;", c.Loc.X, c.Loc.Y, c.Loc.Z);
			for (int k = 0; k < n; ++k) { hash = (hash ^ (unsigned char)buf[k]) * 1099511628211ull; }
		}
		std::printf("hz=%d on=%d near=%d far=%d settle_side=%d side=%d side_changes=%d change_tick=%d end=%.2f,%.2f,%.2f "
			"settle_sweeps=%d run_sweeps=%d max_frame_sweeps=%d sweep_hits=%d first_inside=%d eye_in_solid=%d eye_in_far=%d "
			"sphere_overlap=%d sight_blocked=%d sight_near=%d sight_far=%d path=%016llx\n",
			hz, on, nearb, farb, SettleSide, dead.DeathCameraSide, changes, change_tick, c.Loc.X, c.Loc.Y, c.Loc.Z, SettleSweeps,
			Sweeps - SettleSweeps, max_frame_sweeps, Hits, first, eye, eyefar, sphere, sight, sightnear, sightfar,
			(unsigned long long)hash);
	}
	return 0;
}
