// Offline regression for the four aggregate FPS reports in ShieldbreakSelfTest.cpp.
// The member declarations and every statement under test are cut verbatim from the source by cut_sites.py;
// this file only stubs the few UE names those statements touch and drives a fake clock and frame counter.
// Build: g++ -std=c++20 -Wall -Wextra -Wshadow -Wconversion -Werror=format -I<gen dir> harness.cpp
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

typedef uint64_t uint64;
#define TEXT(x) x

// ---- stubs -------------------------------------------------------------------------------------------------
static double GNow = 0.0;      // what FPlatformTime::Seconds() returns
static uint64 GFrameCounter = 0;
struct FPlatformTime { static double Seconds() { return GNow; } };
struct FMath { template <typename T> static T Max(T A, T B) { return A < B ? B : A; } };
struct FString
{
	std::string S;
	FString() = default;
	FString(const char* In) : S(In) {}
	const char* operator*() const { return S.c_str(); }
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
	FString What = "round 1, Battle Rifle zoomed, new";
#include "sites_gen.inc"
};

// ---- scenarios ---------------------------------------------------------------------------------------------
struct FSite { const char* Id; double Nominal; void (FSelfTest::*Begin)(); void (FSelfTest::*Report)(); };

static std::string Expected(const char* Id, long double Frames, long double Seconds)
{
	char Buf[512];
	const std::string Id_(Id);
	if (Id_ == "bot")
	{
		const long double Fps = Frames / (Seconds < 1.0L ? 1.0L : Seconds);
		snprintf(Buf, sizeof(Buf), "INFO  average %.1f FPS over %.0f real seconds with 4 bots", (double)Fps, (double)Seconds);
	}
	else if (Id_ == "look")
	{
		snprintf(Buf, sizeof(Buf), "INFO  %s: %.1f FPS over %.1f s", "round 1, Battle Rifle zoomed, new", (double)(Frames / Seconds), (double)Seconds);
	}
	else if (Id_ == "fixed")
	{
		snprintf(Buf, sizeof(Buf), "INFO  fixed-view FPS %.1f over %.1f s", (double)(Frames / Seconds), (double)Seconds);
	}
	else
	{
		snprintf(Buf, sizeof(Buf), "INFO  fixed-view FPS %.1f over %.1f s (first person, no bots)", (double)(Frames / Seconds), (double)Seconds);
	}
	return Buf;
}

static bool NearTie(long double V, int Decimals)
{
	const long double Scaled = V * std::pow(10.0L, Decimals);
	const long double Frac = Scaled - std::floor(Scaled);
	return std::fabs(Frac - 0.5L) < 1e-6L;
}

int main()
{
	const FSite Sites[] = {
		{ "bot", 75.0, &FSelfTest::Begin_bot, &FSelfTest::Report_bot },
		{ "look", 10.0, &FSelfTest::Begin_look, &FSelfTest::Report_look },
		{ "fixed", 20.0, &FSelfTest::Begin_fixed, &FSelfTest::Report_fixed },
		{ "fp", 20.0, &FSelfTest::Begin_fp, &FSelfTest::Report_fp },
	};
	struct FClock { const char* Name; double Start; bool bControl; };
	const FClock Clocks[] = {
		{ "small clock 1.25 s (control)", 1.25, true },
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
	};
	const double Overshoots[] = { 0.0, 0.0031, 0.0167 };   // the window closes on the first frame past the boundary
	const double Rates[] = { 110.0, 154.4 };

	int Total = 0, Fails = 0, ControlTotal = 0, ControlFails = 0;
	int SiteFails[4] = { 0, 0, 0, 0 };
	for (int S = 0; S < 4; ++S)
	{
		for (const FClock& C : Clocks)
		{
			for (const FFrame& F : Frames)
			{
				for (double Over : Overshoots)
				{
					for (double Rate : Rates)
					{
						const double Window = Sites[S].Nominal + Over;
						const uint64 FrameCount = (uint64)std::llround(Rate * Window);
						FSelfTest T;
						GNow = C.Start;
						GFrameCounter = F.Start;
						(T.*Sites[S].Begin)();
						GNow = C.Start + Window;   // the platform clock is a double
						GFrameCounter = F.Start + FrameCount;
						(T.*Sites[S].Report)();
						const long double TrueSeconds = (long double)GNow - (long double)C.Start;
						const long double TrueFps = (long double)FrameCount / TrueSeconds;
						if (NearTie(TrueFps, 1) || NearTie(TrueSeconds, 1))
						{
							printf("SKIP  tie: %s %s %s\n", Sites[S].Id, C.Name, F.Name);
							continue;
						}
						const std::string Want = Expected(Sites[S].Id, (long double)FrameCount, TrueSeconds);
						const std::string Got = T.Lines.L.size() == 1 ? T.Lines.L[0] : std::string("<") + std::to_string(T.Lines.L.size()) + " lines>";
						const bool bControl = C.bControl && F.bControl;
						const bool bOk = Got == Want;
						++Total;
						ControlTotal += bControl;
						if (!bOk)
						{
							++Fails;
							++SiteFails[S];
							ControlFails += bControl;
						}
						printf("%s %-5s %-30s %-22s win %.4f s %5.1f fps%s\n      got:  %s\n      want: %s\n",
							bOk ? "PASS" : "FAIL", Sites[S].Id, C.Name, F.Name, Window, Rate, bControl ? " [control]" : "",
							Got.c_str(), Want.c_str());
					}
				}
			}
		}
	}
	printf("\nSUMMARY %d/%d match (controls %d/%d); failures by site: bot %d, look %d, fixed %d, fp %d\n",
		Total - Fails, Total, ControlTotal - ControlFails, ControlTotal, SiteFails[0], SiteFails[1], SiteFails[2], SiteFails[3]);
	return Fails == 0 ? 0 : 1;
}
