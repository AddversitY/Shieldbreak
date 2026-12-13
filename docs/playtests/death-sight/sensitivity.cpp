// Sensitivity family for the near-pillar sight sweep (card t_00ff2e28). Same verbatim UpdateDeathCamera slice and stubs
// as model.cpp. One pillar z[0,400] at x centre XC, width W, starting 34 cm from the body's line on the side the body
// drifts towards (Dir=+1, the sight-crossing family) or mirrored away from it (Dir=-1, the clear family). The pelvis
// drifts Dir * min(Drift, Speed t). One row per run that settles on side 0. Sight is analytic (slab), never sampled.
// Columns: hz xc w depth dir drift speed side_changes sight_exact eye_in_solid sphere_overlap max_step turn_sweeps steady_sweeps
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

struct Box { double X0, X1, Y0, Y1; };
static Box B;
static double BoxD2(const FVector& P)
{
	const double x = std::max({ 0., B.X0 - P.X, P.X - B.X1 }), y = std::max({ 0., B.Y0 - P.Y, P.Y - B.Y1 }),
		z = std::max({ 0., -P.Z, P.Z - 400. });
	return x * x + y * y + z * z;
}
static int Sweeps = 0;
bool UWorld::SweepSingleByChannel(FHitResult& Hit, const FVector& Start, const FVector& End, const FQuat&, ECollisionChannel,
	const FCollisionShape& Shape, const FCollisionQueryParams&) const
{
	++Sweeps;
	const int Steps = 1000;
	for (int i = 0; i <= Steps; ++i)
	{
		const FVector P = Start + (End - Start) * (double(i) / Steps);
		if (BoxD2(P) <= double(Shape.R) * Shape.R)
		{
			Hit.Location = i == 0 ? Start : Start + (End - Start) * (double(i - 1) / Steps);
			return true;
		}
	}
	return false;
}
static bool Exact(const FVector& A, const FVector& E)
{
	double t0 = 0., t1 = 1.;
	const double a[3] = { A.X, A.Y, A.Z }, d[3] = { E.X - A.X, E.Y - A.Y, E.Z - A.Z };
	const double lo[3] = { B.X0, B.Y0, 0. }, hi[3] = { B.X1, B.Y1, 400. };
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

int main()
{
	for (int hz : { 30, 60, 120 }) for (double xc : { -230., -190., -150., -130., -110., -80., -50. })
	for (double w : { 10., 30., 60. }) for (double depth : { 10., 26., 60. }) for (double drift : { 24., 48. })
	for (double speed : { 30., 60., 120., 240. }) for (int dir : { 1, -1 })
	{
		B = dir > 0 ? Box{ xc - w / 2, xc + w / 2, 34., 34. + depth } : Box{ xc - w / 2, xc + w / 2, -34. - depth, -34. };
		ShieldbreakCharacterPrivate::CVarDeathCamClearSoldiers.V = 1;
		AShieldbreakCharacter dead; dead.bAlive = false; dead.StubBody.Pelvis = FVector(0, 0, 20);
		ACameraActor c; c.Loc = FVector(0, 0, 80); APlayerController pc; pc.View = &c; dead.DeathViewer.P = &pc; dead.DeathCamera = &c;
		GWorldStub.Characters = { &dead };
		dead.UpdateDeathCamera(0.f);
		for (int t = 0; t < hz; ++t) { dead.UpdateDeathCamera(1.f / hz); }
		if (dead.DeathCameraSide != 0) { continue; }
		int changes = 0, sight = 0, eye = 0, sphere = 0, prev = 0, turn_sweeps = 0, steady_sweeps = 0;
		double max_step = 0.;
		FVector last = c.Loc;
		const int frames = int(hz * (drift / speed + 1.5));
		for (int t = 1; t <= frames; ++t)
		{
			dead.StubBody.Pelvis.Y = dir * std::min(drift, speed * t / hz);
			const FVector Pivot(0, dead.StubBody.Pelvis.Y, 60);
			const int Before = Sweeps;
			dead.UpdateDeathCamera(1.f / hz);
			const bool turn = dead.DeathCameraSide != prev;
			changes += turn; prev = dead.DeathCameraSide;
			(turn ? turn_sweeps : steady_sweeps) += Sweeps - Before;
			sight += Exact(Pivot, c.Loc); eye += BoxD2(c.Loc) == 0.; sphere += BoxD2(c.Loc) < 400.;
			max_step = std::max(max_step, FVector::Dist(last, c.Loc));
			last = c.Loc;
		}
		std::printf("%d %g %g %g %d %g %g %d %d %d %d %.2f %d %d\n", hz, xc, w, depth, dir, drift, speed, changes, sight, eye, sphere,
			max_step, turn_sweeps, steady_sweeps);
	}
	return 0;
}
