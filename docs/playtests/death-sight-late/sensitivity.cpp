// Sensitivity families for the side-change sight predicate (card t_3d9fb033). Same verbatim UpdateDeathCamera slice,
// stubs and query stub as model.cpp (sphere = 1000-step sampled sweep, zero radius = exact slab line). Sight is analytic
// (slab) only. No family is used to choose a constant; they only count fixed / missed / unneeded cuts per variant.
//   single  the death-sight/sensitivity.cpp family unchanged (one z[0,400] pillar, 3024 runs that settle on side 0)
//   low     the same grid with the pillar top lowered to 100, 123 or 150 cm (low obstacles the eye line clears)
//   late    the mirrored pillar x[-145,-115] y[-60,-34] fixed, drift -Y, plus a second z[0,400] box: x centre
//           -205..-130, width 10/20/40, y from 25 to 125, depth 20 (the #41 shape and its neighbours)
// Columns: family hz a b c d dir drift speed | side_changes sight_exact eye_in_solid sphere_overlap max_step turn_sweeps
//          steady_sweeps max_turn_frame_sweeps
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

bool ShieldbreakOracleFan(const FVector& Pivot, const FVector& Current, const FVector& Desired);

namespace ShieldbreakCharacterPrivate
{
#include "decl.inc"
}

#include "solve.inc"

struct Box { double X0, X1, Y0, Y1, Top; };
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
static int Sweeps = 0;
bool UWorld::SweepSingleByChannel(FHitResult& Hit, const FVector& Start, const FVector& End, const FQuat&, ECollisionChannel,
	const FCollisionShape& Shape, const FCollisionQueryParams&) const
{
	++Sweeps;
	if (Shape.R <= 0.f)
	{
		Hit.Location = Start;
		return ExactAny(Start, End);
	}
	const int Steps = 1000;
	for (int i = 0; i <= Steps; ++i)
	{
		const FVector P = Start + (End - Start) * (double(i) / Steps);
		if (SolidD2(P) <= double(Shape.R) * Shape.R)
		{
			Hit.Location = i == 0 ? Start : Start + (End - Start) * (double(i - 1) / Steps);
			return true;
		}
	}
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

static void Run(const char* family, int hz, double a, double b, double c, double d, int dir, double drift, double speed)
{
	ShieldbreakCharacterPrivate::CVarDeathCamClearSoldiers.V = 1;
	AShieldbreakCharacter dead; dead.bAlive = false; dead.StubBody.Pelvis = FVector(0, 0, 20);
	ACameraActor cam; cam.Loc = FVector(0, 0, 80); APlayerController pc; pc.View = &cam; dead.DeathViewer.P = &pc; dead.DeathCamera = &cam;
	GWorldStub.Characters = { &dead };
	dead.UpdateDeathCamera(0.f);
	for (int t = 0; t < hz; ++t) { dead.UpdateDeathCamera(1.f / hz); }
	if (dead.DeathCameraSide != 0) { return; }
	int changes = 0, sight = 0, eye = 0, sphere = 0, prev = 0, turn_sweeps = 0, steady_sweeps = 0, max_turn = 0;
	double max_step = 0.;
	FVector last = cam.Loc;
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
		if (turn) { max_turn = std::max(max_turn, Sweeps - Before); }
		sight += ExactAny(Pivot, cam.Loc); eye += SolidD2(cam.Loc) == 0.; sphere += SolidD2(cam.Loc) < 400.;
		max_step = std::max(max_step, FVector::Dist(last, cam.Loc));
		last = cam.Loc;
	}
	std::printf("%s %d %g %g %g %g %d %g %g %d %d %d %d %.2f %d %d %d\n", family, hz, a, b, c, d, dir, drift, speed, changes, sight,
		eye, sphere, max_step, turn_sweeps, steady_sweeps, max_turn);
}

int main()
{
	// single (a=xc b=w c=depth d=top) and low.
	for (double top : { 400., 100., 123., 150. })
	for (int hz : { 30, 60, 120 }) for (double xc : { -230., -190., -150., -130., -110., -80., -50. })
	for (double w : { 10., 30., 60. }) for (double depth : { 10., 26., 60. }) for (double drift : { 24., 48. })
	for (double speed : { 30., 60., 120., 240. }) for (int dir : { 1, -1 })
	{
		Boxes = { dir > 0 ? Box{ xc - w / 2, xc + w / 2, 34., 34. + depth, top } : Box{ xc - w / 2, xc + w / 2, -34. - depth, -34., top } };
		Run(top == 400. ? "single" : "low", hz, xc, w, depth, top, dir, drift, speed);
	}
	// late (a=xc b=w c=y0 d=depth).
	for (int hz : { 30, 60, 120 }) for (double xc : { -205., -180., -155., -130. }) for (double w : { 10., 20., 40. })
	for (double y0 : { 25., 45., 65., 85., 105., 125. }) for (double speed : { 30., 60., 120. })
	{
		Boxes = { { -145, -115, -60, -34, 400. }, { xc - w / 2, xc + w / 2, y0, y0 + 20., 400. } };
		Run("late", hz, xc, w, y0, 20., -1, 24., speed);
	}
	return 0;
}
