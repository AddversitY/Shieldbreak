// Compiles AShieldbreakCharacter::UpdateDeathCamera verbatim (solve.inc, cut by line range from the edited
// ShieldbreakCharacter.cpp; decl.inc is its death-camera constants and the new CVar) against stubs.h, then runs it.
#include "stubs.h"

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

bool UWorld::SweepSingleByChannel(FHitResult& Hit, const FVector& Start, const FVector& End, const FQuat&, ECollisionChannel,
	const FCollisionShape& Shape, const FCollisionQueryParams& Params) const
{
	// Flat open floor; only live soldiers' capsules block ECC_Camera (Pawn profile). Start-penetrating hits return Start.
	const int Steps = 400;
	for (int i = 0; i <= Steps; ++i)
	{
		const FVector P = Start + (End - Start) * (double(i) / Steps);
		for (const AShieldbreakCharacter* C : Characters)
		{
			bool bIgnored = false;
			for (const AActor* I : Params.Ignored) { bIgnored |= I == C; }
			if (bIgnored || !C->IsAlive()) { continue; }
			const FVector O = P - C->StubCapsule.C;
			const double Z = std::max(0.0, std::fabs(O.Z) - (C->StubCapsule.H - C->StubCapsule.R));
			if (O.X * O.X + O.Y * O.Y + Z * Z <= std::pow(C->StubCapsule.R + Shape.R, 2))
			{
				Hit.Location = i == 0 ? Start : Start + (End - Start) * (double(i - 1) / Steps);
				return true;
			}
		}
	}
	return false;
}

static bool EyeInside(const FVector& Eye, const AShieldbreakCharacter& S)
{
	const FVector O = Eye - S.StubCapsule.C;
	const double R = S.StubCapsule.R + 10.0;
	const double Z = std::max(0.0, std::fabs(O.Z) - (S.StubCapsule.H + 10.0 - R));
	return O.X * O.X + O.Y * O.Y + Z * Z < R * R;
}

// Scenario: the dead player's body at the origin (pelvis z 20). After 1.2 s a soldier either stands on the body or
// walks across the settled camera spot at 660 uu/s. Returns frames with the eye inside the soldier over 1.5 s.
static int Run(int Fix, bool bStandOver, double Fps, double* OutDist)
{
	ShieldbreakCharacterPrivate::CVarDeathCamClearSoldiers.V = Fix;
	AShieldbreakCharacter Dead; Dead.bAlive = false; Dead.Name = "dead"; Dead.StubBody.Pelvis = FVector(0, 0, 20);
	AShieldbreakCharacter Soldier; Soldier.Name = "soldier"; Soldier.bAlive = false; // not in play until 1.2 s
	ACameraActor Camera; Camera.Name = "deathcam"; Camera.Loc = FVector(0, 0, 80);
	APlayerController PC; PC.View = &Camera;
	Dead.DeathCamera = &Camera; Dead.DeathViewer.P = &PC;
	GWorldStub.Characters = { &Dead, &Soldier };
	const double Dt = 1.0 / Fps;
	Dead.UpdateDeathCamera(0.f);
	for (int i = 0; i < int(1.2 * Fps); ++i) { Dead.UpdateDeathCamera(float(Dt)); }
	const FVector Spot = Camera.Loc;
	Soldier.bAlive = true;
	if (bStandOver) { Soldier.StubCapsule.C = FVector(0, 0, 88); Soldier.Vel = FVector(); }
	else { Soldier.StubCapsule.C = FVector(Spot.X, Spot.Y - 260, 88); Soldier.Vel = FVector(0, 660, 0); }
	int Inside = 0;
	for (int i = 0; i < int(1.5 * Fps); ++i)
	{
		Soldier.StubCapsule.C += Soldier.Vel * Dt; // the soldier moves first, then the body ticks, then the frame renders
		Dead.UpdateDeathCamera(float(Dt));
		Inside += EyeInside(Camera.Loc, Soldier) ? 1 : 0;
	}
	*OutDist = FVector::Dist(Camera.Loc, FVector(0, 0, 60));
	return Inside;
}

int main()
{
	std::printf("UpdateDeathCamera compiled verbatim; frames with the eye inside the soldier over 1.5 s\n");
	for (const bool bStand : { false, true })
	{
		for (const double Fps : { 30.0, 60.0, 130.0 })
		{
			double D0 = 0, D1 = 0;
			const int Old = Run(0, bStand, Fps, &D0);
			const int New = Run(1, bStand, Fps, &D1);
			std::printf("%-34s %5.0f fps   sb.DeathCamClearSoldiers 0: %3d (cam %3.0f cm from pivot)   1: %3d (cam %3.0f cm)\n",
				bStand ? "soldier stands over the body" : "soldier walks across the camera", Fps, Old, D0, New, D1);
		}
	}
	return 0;
}
