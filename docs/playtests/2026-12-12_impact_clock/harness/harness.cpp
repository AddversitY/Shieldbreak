// Offline regression for the ImpactShots "Firing FPS (20 s)" report in ShieldbreakImpactFXShots.cpp.
// The member declarations and every statement under test are cut verbatim from the source by cut_impact.py;
// this file only stubs the few UE names those statements touch and drives a fake clock, frame counter and
// sb.ImpactFX console variable (1, 0, or not registered).
// Build: g++ -std=c++20 -Wall -Wextra -Wshadow -Wconversion -Werror=format -I<gen dir> harness.cpp
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

typedef uint64_t uint64;
#define TEXT(x) x

// ---- stubs -------------------------------------------------------------------------------------------------
static double GNow = 0.0;      // what FPlatformTime::Seconds() returns
static uint64 GFrameCounter = 0;
struct FPlatformTime { static double Seconds() { return GNow; } };
struct IConsoleVariable
{
	int Value = 0;
	int GetInt() const { return Value; }
};
static IConsoleVariable GImpactFXVar;
static bool GImpactFXRegistered = true;
static int GLookups = 0;
struct IConsoleManager
{
	static IConsoleManager& Get() { static IConsoleManager M; return M; }
	IConsoleVariable* FindConsoleVariable(const char* Name)
	{
		++GLookups;
		return (GImpactFXRegistered && std::strcmp(Name, "sb.ImpactFX") == 0) ? &GImpactFXVar : nullptr;
	}
};
struct FString
{
	std::string S;
	FString() = default;
	FString(const char* In) : S(In) {}
	__attribute__((format(printf, 1, 2))) static FString Printf(const char* Fmt, ...)
	{
		char Buf[512];
		va_list Args;
		va_start(Args, Fmt);
		vsnprintf(Buf, sizeof(Buf), Fmt, Args);
		va_end(Args);
		return FString(Buf);
	}
};
struct FLines
{
	std::vector<std::string> L;
	void Add(const FString& In) { L.push_back(In.S); }
};

struct FSelfTest
{
#include "members_gen.inc"
	FLines Lines;
#include "site_gen.inc"
};

// ---- scenarios ---------------------------------------------------------------------------------------------
static bool NearTie(long double V, int Decimals)
{
	const long double Scaled = V * std::pow(10.0L, Decimals);
	const long double Frac = Scaled - std::floor(Scaled);
	return std::fabs(Frac - 0.5L) < 1e-6L;
}

int main()
{
	struct FClock { const char* Name; double Start; bool bControl; };
	const FClock Clocks[] = {
		{ "small clock 1.25 s (control)", 1.25, true },
		{ "clock 4321.0625 s (control)", 4321.0625, true },
		{ "2^24 - 0.3 s", 16777216.0 - 0.3, false },
		{ "Windows base 2^24 s", 16777216.0, false },
		{ "2^24 + 0.75 s (lead's case)", 16777216.75, false },
		{ "2^24 + 1 h + 0.37 s", 16777216.0 + 3600.37, false },
		{ "2^24 + 30 d + 0.999 s", 16777216.0 + 2592000.999, false },
	};
	struct FFrame { const char* Name; uint64 Start; bool bControl; };
	const FFrame Frames[] = {
		{ "frame 1000 (control)", 1000, true },
		{ "frame 2^24+1", 16777217ull, false },
		{ "frame 123456789", 123456789ull, false },
		{ "frame 2^40+3", (1ull << 40) + 3ull, false },
	};
	const double Overshoots[] = { 0.0, 0.0031, 0.0167 };   // the window closes on the first frame past 20 s
	const double Rates[] = { 110.0, 154.4 };
	struct FVar { const char* Name; bool bRegistered; int Value; };
	const FVar Vars[] = { { "sb.ImpactFX 1", true, 1 }, { "sb.ImpactFX 0", true, 0 }, { "sb.ImpactFX missing", false, 0 } };
	const double Nominal = 20.0;

	int Total = 0, Fails = 0, ControlTotal = 0, ControlFails = 0, Skips = 0;
	for (const FClock& C : Clocks)
	{
		for (const FFrame& F : Frames)
		{
			for (double Over : Overshoots)
			{
				for (double Rate : Rates)
				{
					for (const FVar& V : Vars)
					{
						const double Window = Nominal + Over;
						const uint64 FrameCount = (uint64)std::llround(Rate * Window);
						GImpactFXRegistered = V.bRegistered;
						GImpactFXVar.Value = V.Value;
						GLookups = 0;
						FSelfTest T;
						GNow = C.Start;
						GFrameCounter = F.Start;
						T.Begin_impact();
						GNow = C.Start + Window;   // the platform clock is a double
						GFrameCounter = F.Start + FrameCount;
						T.Report_impact();
						const long double TrueSeconds = (long double)GNow - (long double)C.Start;
						const long double TrueFps = (long double)FrameCount / TrueSeconds;
						if (NearTie(TrueFps, 1) || NearTie(TrueSeconds, 1))
						{
							++Skips;
							printf("SKIP  tie: %s %s\n", C.Name, F.Name);
							continue;
						}
						char Want[512];
						snprintf(Want, sizeof(Want), "INFO  firing FPS %.1f over %.1f s (sb.ImpactFX %d)", (double)TrueFps, (double)TrueSeconds,
							V.bRegistered ? V.Value : -1);
						const std::string Got = T.Lines.L.size() == 1 ? T.Lines.L[0] : std::string("<") + std::to_string(T.Lines.L.size()) + " lines>";
						const bool bControl = C.bControl && F.bControl;
						const bool bOk = Got == Want && GLookups == 1;
						++Total;
						ControlTotal += bControl;
						if (!bOk)
						{
							++Fails;
							ControlFails += bControl;
						}
						printf("%s %-30s %-22s win %.4f s %5.1f fps %-19s%s\n      got:  %s\n      want: %s\n",
							bOk ? "PASS" : "FAIL", C.Name, F.Name, Window, Rate, V.Name, bControl ? " [control]" : "", Got.c_str(), Want);
					}
				}
			}
		}
	}
	printf("\nSUMMARY %d/%d match (controls %d/%d), %d tie skips\n", Total - Fails, Total, ControlTotal - ControlFails, ControlTotal, Skips);
	return Fails == 0 ? 0 : 1;
}
