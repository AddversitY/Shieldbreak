// Curb-height witness harness (t_3f5978c8). Generated into a .cpp by verify.py, which pastes two blocks cut VERBATIM
// from a ShieldbreakSelfTest.cpp: the step runner from AShieldbreakSelfTest::Tick, and the whole 40 cm curb step block
// from BuildFeelSteps (the FCurbSlide struct, Begin, Update, the four checks, timeout 8 and MinChecks 4).
// Everything else here is a stub. The pawn's per-frame position, gap, speed and slide/fall state come from a scenario
// file (replayed from recorded Unreal reports, or modified copies of them): this is a MODEL of the world around the
// real fixture code, not Unreal and not gameplay.
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <memory>
#include <string>
#include <vector>

typedef int32_t int32;
typedef uint64_t uint64;
#define TEXT(x) x
#define UE_LOG(...) ((void)0)
#define SCENE_QUERY_STAT(x) 0

struct FString
{
	std::string S;
	FString() {}
	FString(const char* In) : S(In) {}
	const char* operator*() const { return S.c_str(); }
	FString operator+(const char* Rhs) const { FString Out; Out.S = S + Rhs; return Out; }
	bool IsEmpty() const { return S.empty(); }
	bool Contains(const char* Sub) const { return S.find(Sub) != std::string::npos; }
	static FString Printf(const char* Fmt, ...)
	{
		char Buf[2048];
		va_list Args; va_start(Args, Fmt); vsnprintf(Buf, sizeof(Buf), Fmt, Args); va_end(Args);
		return FString(Buf);
	}
};
template <typename T> struct TArray
{
	std::vector<T> V;
	bool IsValidIndex(int32 I) const { return I >= 0 && I < static_cast<int32>(V.size()); }
	T& operator[](int32 I) { return V[static_cast<size_t>(I)]; }
	void Add(const T& Item) { V.push_back(Item); }
	int32 Num() const { return static_cast<int32>(V.size()); }
};
template <typename T> using TSharedRef = std::shared_ptr<T>;
template <typename T> std::shared_ptr<T> MakeShared() { return std::make_shared<T>(); }
struct FMath
{
	template <typename T> static T Max(T A, T B) { return A > B ? A : B; }
	template <typename T> static T Abs(T A) { return A < 0 ? -A : A; }
};
struct FVector
{
	double X = 0, Y = 0, Z = 0;
	FVector() {}
	FVector(double InX, double InY, double InZ) : X(InX), Y(InY), Z(InZ) {}
	double Size2D() const { return std::sqrt(X * X + Y * Y); }
	static const FVector ForwardVector;
};
const FVector FVector::ForwardVector = { 1, 0, 0 };
struct FQuat {};
static uint64 GFrameCounter = 0;
static FString Num(float Value) { return FString::Printf(TEXT("%.2f"), Value); }

// ---- world stubs: one pawn whose state the scenario sets before every frame
struct FFrame { float Dt = 0, XRel = 0, Gap = 0, Speed = 0; int32 Sliding = 0, Falling = 0, Entries = 0, Scrapes = 0; };
struct FScenario
{
	std::string Name;
	int32 NullBlock = 0, NullPawn = 0, StallHitch = 0; float Reach = 0.f, ApproachGap = 40.09f; double T0 = 10.0;
	std::vector<FFrame> Frames;
};
struct FPawnState { double X = 0, Z = 0; float Speed = 0; int32 Sliding = 0, Falling = 0, Entries = 0, Scrapes = 0; };
static FPawnState GPawn;
static float GDt = 1.f / 60.f;
static float GReach = 47.4f;
static const float GRadius = 40.f, GHalf = 50.f;

struct AActor { std::string N = "Curb"; FString GetName() const { return FString(N.c_str()); } };
struct UShieldbreakMovementComponent
{
	float SprintSpeed = 1000.f;
	int32 SlideEntryCount = 0;
	bool IsSliding() const { return GPawn.Sliding != 0; }
	bool IsFalling() const { return GPawn.Falling != 0; }
	float GetSlideFloorReach() const { return GReach; }
};
struct UShieldbreakCharacterAudio { int32 GetSlideSoundCount() const { return GPawn.Scrapes; } };
struct UCapsuleComponent
{
	float GetScaledCapsuleRadius() const { return GRadius; }
	float GetScaledCapsuleHalfHeight() const { return GHalf; }
	FQuat GetComponentQuat() const { return FQuat(); }
};
struct AShieldbreakCharacter
{
	UShieldbreakMovementComponent MoveObj; UShieldbreakCharacterAudio AudioObj; UCapsuleComponent CapsuleObj;
	int32 Presses = 0, Stops = 0;
	UShieldbreakMovementComponent* GetShieldbreakMovement() { MoveObj.SlideEntryCount = GPawn.Entries; return &MoveObj; }
	template <typename T> T* FindComponentByClass() { return &AudioObj; }
	UCapsuleComponent* GetCapsuleComponent() { return &CapsuleObj; }
	FVector GetVelocity() const { return FVector(GPawn.Speed, 0, 0); }
	FVector GetActorLocation() const { return FVector(GPawn.X, 0, GPawn.Z); }
	void AddMovementInput(const FVector&, float) {}
	void SetSprinting(bool) {}
	void StartCrouchOrSlide() { ++Presses; }
	void StopCrouchOrSlide() { ++Stops; }
};
struct FOverlapResult { AActor* GetActor() const { return nullptr; } };
struct FCollisionShape { static FCollisionShape MakeCapsule(float, float) { return FCollisionShape(); } };
struct FCollisionQueryParams { FCollisionQueryParams(int, bool, const void*) {} };
enum { ECC_Pawn = 2 };
struct UWorldStub
{
	float GetDeltaSeconds() const { return GDt; }
	bool OverlapMultiByChannel(TArray<FOverlapResult>&, const FVector&, const FQuat&, int, const FCollisionShape&, const FCollisionQueryParams&) const { return false; }
};

struct FHarness
{
	struct FStep { FString Name; std::function<void()> Begin; std::function<bool(float)> Update; float Timeout = 10.f; int32 MinChecks = 0; };
	TArray<FStep> Steps;
	int32 StepIndex = -1;
	float StepStartTime = 0.f;
	int32 StepChecksAtStart = 0;
	bool bFinished = false;
	TArray<FString> Lines;
	int32 Passed = 0, Failed = 0, Phase = 0;
	float Mark = -1.f;
	double WorldTime = 0.0;
	FVector RunwayStart = FVector(0, 0, 0);
	AShieldbreakCharacter PawnObj;
	AShieldbreakCharacter* A = nullptr;
	AActor BlockObj;
	int32 NullBlock = 0, NullPawn = 0, BlocksSpawned = 0;
	UWorldStub WorldObj;

	UWorldStub* GetWorld() { return &WorldObj; }
	float Now() const { return static_cast<float>(WorldTime); }
	void Finish() { bFinished = true; }
	void ClearDummies() {}
	float FloorZ(const FVector&) const { return 0.f; }
	AActor* SpawnTestBlock(const FVector&, const FVector&) { ++BlocksSpawned; return NullBlock ? nullptr : &BlockObj; }
	AShieldbreakCharacter* SpawnDummy(const FVector&, float, bool) { return NullPawn ? nullptr : &PawnObj; }
	void Check(const FString& What, bool bPassed, const FString& Detail = FString())
	{
		Lines.Add(FString::Printf("%s  %s%s%s", bPassed ? "PASS" : "FAIL", *What, Detail.S.empty() ? "" : "  -- ", *Detail));
		(bPassed ? Passed : Failed)++;
	}

	void BuildCurb()
	{
/*@CURB_STEP@*/
	}
	void Tick()
	{
/*@RUNNER@*/
	}
};

static bool ReadScenarios(const char* Path, std::vector<FScenario>& Out)
{
	FILE* F = std::fopen(Path, "r");
	if (!F) { return false; }
	char Buf[512];
	while (std::fgets(Buf, sizeof(Buf), F))
	{
		char Name[256];
		if (std::sscanf(Buf, "scenario %255s", Name) == 1) { Out.push_back(FScenario()); Out.back().Name = Name; continue; }
		if (Out.empty()) { continue; }
		FScenario& Sc = Out.back();
		int32 IV; float FV;
		if (std::sscanf(Buf, "nullblock %d", &IV) == 1) { Sc.NullBlock = IV; continue; }
		if (std::sscanf(Buf, "nullpawn %d", &IV) == 1) { Sc.NullPawn = IV; continue; }
		if (std::sscanf(Buf, "stallhitch %d", &IV) == 1) { Sc.StallHitch = IV; continue; }
		if (std::sscanf(Buf, "reach %f", &FV) == 1) { Sc.Reach = FV; continue; }
		if (std::sscanf(Buf, "approachgap %f", &FV) == 1) { Sc.ApproachGap = FV; continue; }
		double DV;
		if (std::sscanf(Buf, "t0 %lf", &DV) == 1) { Sc.T0 = DV; continue; }
		FFrame Fr;
		char GapTok[64];
		if (std::sscanf(Buf, "f %f %f %63s %f %d %d %d %d", &Fr.Dt, &Fr.XRel, GapTok, &Fr.Speed, &Fr.Sliding, &Fr.Falling, &Fr.Entries, &Fr.Scrapes) == 8)
		{
			Fr.Gap = std::strcmp(GapTok, "nan") == 0 ? std::nanf("") : static_cast<float>(std::atof(GapTok));
			Sc.Frames.push_back(Fr);
		}
	}
	std::fclose(F);
	return true;
}

// One scenario: tick the runner like the engine. Before the press the pawn waits, then stands sprinting on the curb
// top 361 cm along the runway (the press condition), unless StallHitch: then it never reaches sprint speed and one
// 9 s frame (a hitch) carries Elapsed past the 8 s timeout. After the press, the recorded/modified frames play in
// order; once they run out the last frame repeats (time still advancing) until the step ends.
static void RunScenario(const FScenario& Sc)
{
	FHarness H;
	H.NullBlock = Sc.NullBlock; H.NullPawn = Sc.NullPawn;
	GReach = Sc.Reach;
	GPawn = FPawnState();
	GPawn.Z = GHalf + 0.09f;
	H.BuildCurb();
	// World clock origin: "Now() - ClearAt >= 0.1f" (3 frames at 30 FPS, 12 at 120) is a float-rounding toss that
	// depends on the absolute world time, which the reports do not record, so replays run at several origins.
	H.WorldTime = Sc.T0;
	const float Dt0 = Sc.Frames.empty() ? 1.f / 60.f : Sc.Frames[0].Dt;
	size_t Next = 0; bool bPressed = false; int32 Hitched = 0;
	for (int32 Frame = 0; Frame < 20000 && !H.bFinished; ++Frame)
	{
		float Dt = Dt0;
		if (bPressed)
		{
			const FFrame& Fr = Sc.Frames.empty() ? FFrame() : Sc.Frames[Next < Sc.Frames.size() ? Next : Sc.Frames.size() - 1];
			if (!Sc.Frames.empty()) { Dt = Fr.Dt; }
			GPawn.X = H.RunwayStart.X + 1000.0 + Fr.XRel;
			GPawn.Z = Fr.Gap + GHalf;
			GPawn.Speed = Fr.Speed; GPawn.Sliding = Fr.Sliding; GPawn.Falling = Fr.Falling;
			GPawn.Entries = Fr.Entries; GPawn.Scrapes = Fr.Scrapes;
			++Next;
		}
		else if (H.StepIndex >= 0 && H.Now() - H.StepStartTime > 0.5f)
		{
			if (Sc.StallHitch) { GPawn.Speed = 100.f; GPawn.X = H.RunwayStart.X + 50.0; if (!Hitched) { Dt = 9.f; Hitched = 1; } }
			else { GPawn.Speed = 1000.f; GPawn.X = H.RunwayStart.X + 361.0; GPawn.Z = Sc.ApproachGap + GHalf; }
		}
		GDt = Dt;
		if (Frame > 0) { H.WorldTime += static_cast<double>(Dt); }
		++GFrameCounter;
		H.Tick();
		if (!bPressed && H.PawnObj.Presses > 0) { bPressed = true; }
	}
	std::printf("== %s presses=%d blocks=%d replayed=%zu of %zu finished=%d passed=%d failed=%d\n", Sc.Name.c_str(),
		H.PawnObj.Presses, H.BlocksSpawned, Next, Sc.Frames.size(), H.bFinished ? 1 : 0, H.Passed, H.Failed);
	for (FString& L : H.Lines.V) { std::printf("   %s\n", *L); }
}

int main(int Argc, char** Argv)
{
	if (Argc < 2) { std::fprintf(stderr, "usage: harness scenarios.txt\n"); return 2; }
	std::vector<FScenario> All;
	if (!ReadScenarios(Argv[1], All) || All.empty()) { std::fprintf(stderr, "no scenarios\n"); return 2; }
	for (const FScenario& Sc : All) { RunScenario(Sc); }
	return 0;
}
