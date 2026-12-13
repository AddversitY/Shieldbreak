// Offline harness for the "Recharge delay and refill" self-test step. NOT Unreal, NOT a game run.
//
// run.py cuts these slices fresh from the source under test into the build folder next to a copy of
// this file (so #include finds the fresh slices, never stale ones):
//   tick.inc      AShieldbreakSelfTest::Tick body (the step runner: Update, timeout row, next step, Begin)
//   recharge.inc  the whole Steps.Add({ TEXT("Recharge delay and refill"), <Begin>, <Update>, 14.f }) statement
//   getters.inc   BuildSteps' ShieldOf / HealthOf lambdas
//   num.inc       ShieldbreakSelfTestPrivate::Num
//   tuning.inc    the five default UShieldTuningData values the step reads
// Everything else is a stub. The previous step ("Shield absorbs damage") is SCRIPTED here: it sets A and
// Mark (the hit time) and leaves Phase alone, as the real one does; Phase starts at the entry value (1 is
// what the default route's final first-person jolt step leaves behind). Shield/health values are
// deterministic stimuli (functions of time since the hit), not a model of the shield component.
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

#define TEXT(x) x
#define UE_LOG(...) ((void)0)

struct FString
{
	std::string S;
	FString() {}
	FString(const char* C) : S(C) {}
	explicit FString(const std::string& X) : S(X) {}
	const char* operator*() const { return S.c_str(); }
	FString operator+(const char* O) const { return FString(S + O); }
	static FString Printf(const char* Fmt, ...)
	{
		char Buf[1024];
		va_list Args;
		va_start(Args, Fmt);
		vsnprintf(Buf, sizeof(Buf), Fmt, Args);
		va_end(Args);
		return FString(std::string(Buf));
	}
};

template <class T> struct TArray
{
	std::vector<T> V;
	void Add(const T& X) { V.push_back(X); }
	bool IsValidIndex(int I) const { return I >= 0 && I < (int)V.size(); }
	T& operator[](int I) { return V[I]; }
	int Num() const { return (int)V.size(); }
};
template <class F> using TFunction = std::function<F>;

struct FMath
{
	static float Max(float X, float Y) { return X > Y ? X : Y; }
};

struct UShieldTuningData
{
#include "tuning.inc"
};

// ---- stimulus ------------------------------------------------------------------------------
enum EStim { Valid, Premature, Undamaged, LateRefill, FailedHealth, LateStart };
static const UShieldTuningData Tuning;
static double GClock = 0.0;   // world seconds
static double GHitTime = 0.0; // when the scripted previous step hit the dummy
static EStim GStim = Valid;

struct UShieldHealthComponent
{
	float Since() const { return (float)(GClock - GHitTime); }
	float GetShield() const
	{
		const float T = Since(), D = Tuning.RechargeDelay, R = Tuning.RechargeDuration, M = Tuning.MaxShield;
		switch (GStim)
		{
		case Undamaged: return M;
		case Premature: if (T >= D - 0.5f && T < D) return 1.f; break;
		case LateRefill: return T < D ? 0.f : std::fmin(M, (T - D) / (R + 1.f) * M); // full 1 s late
		case LateStart: return T < D + 0.2f ? 0.f : std::fmin(M, (T - D - 0.2f) / R * M);
		default: break;
		}
		return T < D ? 0.f : std::fmin(M, (T - D) / R * M);
	}
	float GetHealth() const
	{
		if (GStim == Undamaged) return Tuning.MaxHealth;
		const float Start = Tuning.MaxHealth - 20.f; // what "Shield absorbs damage" leaves (60 into 40 shield)
		if (GStim == FailedHealth) return Start;
		const float Full = Tuning.RechargeDelay + Tuning.RechargeDuration;
		const float T = Since();
		return T < Full ? Start : std::fmin(Tuning.MaxHealth, Start + (T - Full) * Tuning.HealthRegenPerSecond);
	}
};
struct AShieldbreakCharacter
{
	UShieldHealthComponent Comp;
	UShieldHealthComponent* GetShieldHealth() const { return const_cast<UShieldHealthComponent*>(&Comp); }
};
static AShieldbreakCharacter Dummy;

namespace ShieldbreakSelfTestPrivate
{
#include "num.inc"
}

struct FRow { std::string Name, Detail; bool Ok; float SinceHit; };

struct ActorBase { virtual ~ActorBase() {} virtual void Tick(float) {} };

struct AShieldbreakSelfTest : ActorBase
{
	typedef ActorBase Super;
	struct FStep
	{
		FString Name;
		TFunction<void()> Begin;
		TFunction<bool(float)> Update;
		float Timeout = 10.f;
	};
	TArray<FStep> Steps;
	int StepIndex = -1;
	float StepStartTime = 0.f;
	bool bFinished = false;
	TArray<FString> Lines;
	int Passed = 0, Failed = 0;
	AShieldbreakCharacter* A = nullptr;
	AShieldbreakCharacter* B = nullptr;
	float Mark = -1.f, Value0 = 0.f, Value1 = 0.f;
	int Phase = 0;
	std::vector<FRow> Rows;
	int Cleared = 0;

	float Now() const { return (float)GClock; }
	void ViewOverviewIfUnpossessed() {}
	void CheckViewNotInsideCharacter() {}
	void Finish() { bFinished = true; }
	void ClearDummies() { ++Cleared; A = nullptr; B = nullptr; Mark = -1.f; Value0 = Value1 = 0.f; Phase = 0; }
	void Check(const FString& What, bool bPassed, const FString& Detail = FString())
	{
		Rows.push_back({ What.S, Detail.S, bPassed, Now() - Mark });
		(bPassed ? Passed : Failed)++;
	}

	void Tick(float DeltaSeconds) override
#include "tick.inc"

	// Run state the driver reads.
	bool bSetupDone = false, bReachedNext = false;
	AShieldbreakCharacter* AtSetup = nullptr; float MarkAtSetup = 0.f;
	AShieldbreakCharacter* AtNext = nullptr; float MarkAtNext = 0.f; int PhaseAtNext = -1;

	void Build(int SetupKind)
	{
		using namespace ShieldbreakSelfTestPrivate;
		const UShieldTuningData* T = &Tuning;
		const float MaxShield = T->MaxShield;
		const float MaxHealth = T->MaxHealth;
#include "getters.inc"
		// SCRIPTED stand-in for "Shield absorbs damage": damage dealt this frame, Mark = Now(), Phase untouched.
		// SetupKind 1: no dummy (A null); 2: Mark never set (still -1, as after ClearDummies).
		Steps.Add({ TEXT("Shield absorbs damage"), nullptr,
			[this, SetupKind](float)
			{
				A = SetupKind == 1 ? nullptr : &Dummy;
				GHitTime = GClock;
				if (SetupKind != 2) Mark = Now();
				bSetupDone = true; AtSetup = A; MarkAtSetup = Mark;
				return true;
			}, 5.f });
#include "recharge.inc"
		// Sentinel for the next step: records what the recharge step left behind.
		Steps.Add({ TEXT("Next"), [this]() { bReachedNext = true; AtNext = A; MarkAtNext = Mark; PhaseAtNext = Phase; },
			[](float) { return false; }, 1000.f });
		(void)MaxShield; (void)MaxHealth; (void)ShieldOf; (void)HealthOf;
	}
};

static const char* StimName(EStim S)
{
	static const char* N[] = { "valid", "premature", "undamaged", "late_refill", "failed_health", "late_start" };
	return N[S];
}

// argv: hz entryPhase stim setupKind sched [X Gap]
//   sched 0: steady frames every 1/hz from the hit
//   sched 1: steady frames while before hit+X, one frame at exactly hit+X, then ONE frame Gap seconds later
//            (a hitch), then steady again
int main(int argc, char** argv)
{
	if (argc < 6) return 64;
	const int Hz = atoi(argv[1]), Entry = atoi(argv[2]), Setup = atoi(argv[4]), Sched = atoi(argv[5]);
	GStim = (EStim)atoi(argv[3]);
	const double X = argc > 6 ? atof(argv[6]) : 0.0;
	const double Gap = argc > 7 ? atof(argv[7]) : 0.0;
	AShieldbreakSelfTest H;
	H.Build(Setup);
	H.Phase = Entry;
	const double Dt = 1.0 / Hz;
	GClock = 120.0;
	H.Tick((float)Dt); // starts the scripted setup step
	GClock += Dt;
	H.Tick((float)Dt); // setup Update: hit + Mark; the recharge step starts (Begin) on this same frame
	int Stage = Sched == 1 ? 0 : 2, Frames = 0;
	for (int F = 1; F <= Hz * 40 && !H.bReachedNext; ++F)
	{
		double Next = GClock + Dt;
		if (Stage == 0 && Next >= GHitTime + X) { Next = GHitTime + X; Stage = 1; }
		else if (Stage == 1) { Next = GClock + Gap; Stage = 2; }
		GClock = Next;
		H.Tick((float)Dt);
		++Frames;
	}
	printf("CASE hz=%d entry=%d stim=%s setup=%d sched=%d x=%.6f gap=%.6f\n", Hz, Entry, StimName(GStim), Setup, Sched, X, Gap);
	for (const FRow& R : H.Rows)
		printf("ROW|%s|%d|%.9g|%.2f|%s\n", R.Name.c_str(), R.Ok ? 1 : 0, (double)R.SinceHit, (double)R.SinceHit, R.Detail.c_str());
	printf("END next=%d phase_at_next=%d a_kept=%d mark_kept=%d cleared=%d frames=%d\n", H.bReachedNext ? 1 : 0,
		H.PhaseAtNext, H.AtNext == H.AtSetup ? 1 : 0, H.MarkAtNext == H.MarkAtSetup ? 1 : 0, H.Cleared, Frames);
	return 0;
}
