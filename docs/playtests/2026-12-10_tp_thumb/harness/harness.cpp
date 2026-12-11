// Runs the edited SolveGripContact (extracted verbatim from ShieldbreakBodyAnimator.cpp into decl.inc/solve.inc)
// against SM_SB_BattleRifle's real triangles and the third-person right thumb pose logged on 2026-12-09.
// Usage: harness tris.txt cases.txt
#include "stubs.h"
#include <cstdio>
#include <string>

namespace ShieldbreakGrip
{
	constexpr int32 NumJoints = 15;
	inline const char* const LeftBones[NumJoints] = { "index_01_l", "index_02_l", "index_03_l", "middle_01_l", "middle_02_l", "middle_03_l",
		"ring_01_l", "ring_02_l", "ring_03_l", "pinky_01_l", "pinky_02_l", "pinky_03_l", "thumb_01_l", "thumb_02_l", "thumb_03_l" };
	inline const char* const RightBones[NumJoints] = { "index_01_r", "index_02_r", "index_03_r", "middle_01_r", "middle_02_r", "middle_03_r",
		"ring_01_r", "ring_02_r", "ring_03_r", "pinky_01_r", "pinky_02_r", "pinky_03_r", "thumb_01_r", "thumb_02_r", "thumb_03_r" };
}
#define TCHAR char

namespace Harness
{
	struct Tri { FVector A, B, C; };
	std::vector<Tri> Tris;
	FVector Thumb[4];   // the posed thumb: _01, _02, _03, tip
	FVector PalmN;

	bool LineHits(const FVector& A, const FVector& B)
	{
		const FVector D = B - A;
		for (const Tri& T : Tris)
		{
			const FVector E1 = T.B - T.A, E2 = T.C - T.A, H = FVector::CrossProduct(D, E2);
			const double Det = FVector::DotProduct(E1, H);
			if (std::fabs(Det) < 1e-12) { continue; }
			const double F = 1.0 / Det; const FVector S = A - T.A; const double U = F * FVector::DotProduct(S, H);
			if (U < 0 || U > 1) { continue; }
			const FVector Q = FVector::CrossProduct(S, E1); const double V = F * FVector::DotProduct(D, Q);
			if (V < 0 || U + V > 1) { continue; }
			const double W = F * FVector::DotProduct(E2, Q);
			if (W >= 0 && W <= 1) { return true; }
		}
		return false;
	}
}

namespace ShieldbreakBodyAnimatorPrivate
{
	TAutoConsoleVariable<float> CVarGripSkin("sb.GripSkin", 0.55f, "");
	#include "decl.inc"

	bool SegmentHits(const TArray<UPrimitiveComponent*, TInlineAllocator<2>>&, const FVector& A, const FVector& B, float Radius)
	{
		if (FVector::DistSquared(A, B) < 0.0001) { return false; }
		if (Harness::LineHits(A, B)) { return true; }
		if (Radius <= 0.f) { return false; }
		// sphere sweep approximated by 12 parallel lines on the sweep's radius
		const FVector D = (B - A).GetSafeNormal();
		const FVector U = FVector::CrossProduct(D, std::fabs(D.Z) < 0.9 ? FVector(0, 0, 1) : FVector(1, 0, 0)).GetSafeNormal();
		const FVector V = FVector::CrossProduct(D, U);
		for (int32 K = 0; K < 12; ++K)
		{
			const double Ang = 6.283185307179586 * K / 12;
			const FVector Off = U * (Radius * std::cos(Ang)) + V * (Radius * std::sin(Ang));
			if (Harness::LineHits(A + Off, B + Off)) { return true; }
		}
		return false;
	}
	bool FingerPoints(const USkeletalMeshComponent*, const TCHAR* const*, int32 Finger, FVector (&Out)[4])
	{
		if (Finger != 4) { return false; } // only the thumb is modelled
		for (int32 I = 0; I < 4; ++I) { Out[I] = Harness::Thumb[I]; }
		return true;
	}
	FVector PalmNormal(const USkeletalMeshComponent*, bool) { return Harness::PalmN; }

	#include "solve.inc"
}

using namespace ShieldbreakBodyAnimatorPrivate;

// The anim instance's ApplyFingerCurls for one finger: each joint turns about (its bone x palm normal), in order.
static void Pose(const FVector (&Base)[4], const float* Curls, FVector (&Out)[4])
{
	for (int32 I = 0; I < 4; ++I) { Out[I] = Base[I]; }
	for (int32 J = 0; J < 3; ++J)
	{
		const FVector Along = J < 2 ? Out[J + 1] - Out[J] : Out[2] - Out[1];
		const FVector Axis = FVector::CrossProduct(Along.GetSafeNormal(), Harness::PalmN).GetSafeNormal();
		const FQuat Turn(Axis, FMath::DegreesToRadians((double)Curls[J]));
		for (int32 K = J + 1; K < 4; ++K) { Out[K] = Out[J] + Turn.RotateVector(Out[K] - Out[J]); }
	}
}

int main(int argc, char** argv)
{
	if (argc < 3) { std::printf("usage: harness tris.txt cases.txt\n"); return 2; }
	FILE* F = std::fopen(argv[1], "r");
	int N = 0;
	if (!F || std::fscanf(F, "%d", &N) != 1) { return 2; }
	for (int I = 0; I < N; ++I)
	{
		Harness::Tri T;
		if (std::fscanf(F, "%lf %lf %lf %lf %lf %lf %lf %lf %lf", &T.A.X, &T.A.Y, &T.A.Z, &T.B.X, &T.B.Y, &T.B.Z, &T.C.X, &T.C.Y, &T.C.Z) != 9) { return 2; }
		Harness::Tris.push_back(T);
	}
	std::fclose(F);
	float RightMax[15]; for (float& M : RightMax) { M = 40.f; }
	FILE* C = std::fopen(argv[2], "r");
	char Name[64];
	int Totals[2][2] = {};
	while (C && std::fscanf(C, "%63s", Name) == 1)
	{
		FVector Logged[4];
		std::fscanf(C, "%lf %lf %lf", &Harness::PalmN.X, &Harness::PalmN.Y, &Harness::PalmN.Z);
		for (FVector& P : Logged) { std::fscanf(C, "%lf %lf %lf", &P.X, &P.Y, &P.Z); }
		std::printf("%-22s", Name);
		for (const float Escape : { 0.f, 65.f })
		{
			for (const float Base0 : { 0.f, 16.f, 32.f })
			{
				// The logged pose already carries Base0 of base curl: the animated pose is that undone.
				FVector Anim[4];
				const float Undo[3] = { -Base0, 0.f, 0.f };
				Pose(Logged, Undo, Anim);
				float Curls[15] = {};
				Curls[12] = Base0; Curls[13] = 20.f; Curls[14] = 20.f;
				TArray<UPrimitiveComponent*, TInlineAllocator<2>> Parts; Parts.Add(nullptr);
				USkeletalMeshComponent Mesh;
				for (int32 Solve = 0; Solve < 25; ++Solve) // 2.5 s of third-person solves, 0.1 s apart
				{
					Pose(Anim, Curls + 12, Harness::Thumb);
					SolveGripContact(&Mesh, Parts, false, Curls, -50.f, RightMax, 0.1f, Escape);
				}
				Pose(Anim, Curls + 12, Harness::Thumb);
				std::string Left;
				const char* Names[3] = { "thumb_01_r", "thumb_02_r", "thumb_03_r" };
				for (int32 K = 0; K < 3; ++K) { if (Harness::LineHits(Harness::Thumb[K], Harness::Thumb[K + 1])) { Left += std::string(Left.empty() ? "" : "+") + Names[K]; } }
				const int Mode = Escape > 0.f ? 1 : 0;
				Totals[Mode][0] += Left.empty() ? 1 : 0; Totals[Mode][1] += 1;
				std::printf(" | %s b%02d->%5.1f/%5.1f/%5.1f %s", Mode ? "C" : "S", (int)Base0, Curls[12], Curls[13], Curls[14], Left.empty() ? "clear" : Left.c_str());
			}
		}
		std::printf("\n");
	}
	std::printf("SUMMARY clear/cases: shipped (sb.GripThumbBaseEscape 0) %d/%d, candidate (65) %d/%d\n", Totals[0][0], Totals[0][1], Totals[1][0], Totals[1][1]);
	return 0;
}
