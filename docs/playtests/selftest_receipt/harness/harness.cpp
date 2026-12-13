// Verbatim harness for AShieldbreakSelfTest::Finish (and Check, plus SelfTestRunId when present), cut
// fresh by run.py from `git show <rev>:Source/Shieldbreak/Test/ShieldbreakSelfTest.cpp` into finish.inc.
// Stubs: a minimal FString/TArray, FParse::Value (an approximation of UE's behaviour, not checked against
// the engine source here: case-insensitive find that skips quoted text, optional quoted value, stops at
// ",) \r\n\t"), FGuid, an in-memory file system
// with injectable save/move faults, UE_LOG and QuitGame recorders. Model only: not UE, not a build.
//
// Usage: harness LINES PASSED FAILED MODETAG SAVE MOVE PREEXIST OUTDIR CMDLINE
//   LINES     file with the report lines Finish starts from (header .. last step row), LF separated
//   SAVE      ok | fail_open (nothing written, false) | fail_partial (half written, false) | fail_close (all written, false)
//   MOVE      ok | fail_keep (false, nothing changes) | fail_after_delete (destination deleted, false)
//   PREEXIST  0 | 1 (an older report is already at the report path) | 2 (another file holds the first temp name)
// Writes every file of the fake Saved/Logs into OUTDIR (one file each) and prints the log lines.
#include <algorithm>
#include <cctype>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

typedef char TCHAR;
#define TEXT(x) x
typedef unsigned int uint32;
typedef int int32;

struct FString
{
	std::string S;
	FString() {}
	FString(const char* C) : S(C) {}
	explicit FString(const std::string& X) : S(X) {}
	const char* operator*() const { return S.c_str(); }
	int32 Len() const { return (int32)S.size(); }
	bool IsEmpty() const { return S.empty(); }
	bool operator==(const FString& O) const { return S == O.S; }
	bool operator==(const char* O) const { return S == O; }
	FString operator+(const FString& O) const { return FString(S + O.S); }
	FString operator/(const FString& O) const { return FString(S + "/" + O.S); }
	std::string::const_iterator begin() const { return S.begin(); }
	std::string::const_iterator end() const { return S.end(); }
	static FString Printf(const char* Fmt, ...)
	{
		char Buf[8192];
		va_list Args;
		va_start(Args, Fmt);
		vsnprintf(Buf, sizeof(Buf), Fmt, Args);
		va_end(Args);
		return FString(std::string(Buf));
	}
	template <typename A>
	static FString Join(const A& Items, const char* Sep)
	{
		std::string R;
		for (size_t I = 0; I < Items.V.size(); ++I)
		{
			R += (I ? Sep : "") + Items.V[I].S;
		}
		return FString(R);
	}
};
inline FString operator+(const char* A, const FString& B) { return FString(std::string(A) + B.S); }

template <typename T>
struct TArray
{
	std::vector<T> V;
	void Add(const T& X) { V.push_back(X); }
	int32 Num() const { return (int32)V.size(); }
	const T& operator[](int32 I) const { return V[I]; }
};

// ---- recorders
static std::vector<std::string> GLogLines;
#define UE_LOG(Cat, Verb, Fmt, ...) ((void)(Cat), GLogLines.push_back(std::string(#Verb ": ") + *FString::Printf(Fmt, ##__VA_ARGS__)))

// ---- command line and FParse::Value (approximation for the cases used here)
static std::string GCmdLine;
struct FCommandLine { static const TCHAR* Get() { return GCmdLine.c_str(); } };
struct FParse
{
	static const char* Strifind(const char* Str, const char* Find)
	{
		const size_t N = strlen(Find);
		bool bInQuotes = false;
		for (const char* P = Str; *P; ++P)
		{
			if (*P == '"')
			{
				bInQuotes = !bInQuotes;
				continue;
			}
			if (!bInQuotes && strncasecmp(P, Find, N) == 0)
			{
				return P;
			}
		}
		return nullptr;
	}
	static bool Value(const TCHAR* Stream, const TCHAR* Match, FString& Out)
	{
		const char* Found = Strifind(Stream, Match);
		if (!Found)
		{
			return false;
		}
		const char* Start = Found + strlen(Match);
		const char* End;
		if (*Start == '"')
		{
			++Start;
			End = strchr(Start, '"');
			if (!End)
			{
				End = Start + strlen(Start);
			}
		}
		else
		{
			Start += strspn(Start, " \r\n\t");
			End = Start + strcspn(Start, ",) \r\n\t");
		}
		Out = FString(std::string(Start, End));
		return true;
	}
};

// ---- GUIDs: deterministic, upper-case 32 hex digits like EGuidFormats::Digits
enum class EGuidFormats { Digits };
struct FGuid
{
	unsigned N;
	static FGuid NewGuid()
	{
		static unsigned Counter = 0xA000;
		return FGuid{++Counter};
	}
	FString ToString(EGuidFormats) const { return FString::Printf("%032X", N); }
};

// ---- file system with faults
static std::map<std::string, std::string> GFiles;
static std::string GSaveMode = "ok", GMoveMode = "ok";
static int GSaveCalls = 0, GMoveCalls = 0;
enum EFileWrite { FILEWRITE_None = 0, FILEWRITE_NoReplaceExisting = 2 };
struct IFileManager
{
	static IFileManager& Get()
	{
		static IFileManager M;
		return M;
	}
	bool Move(const TCHAR* Dest, const TCHAR* Src, bool Replace = true)
	{
		++GMoveCalls;
		GLogLines.push_back(std::string("MOVE ") + Src + " -> " + Dest);
		if (!GFiles.count(Src) || GMoveMode == "fail_keep")
		{
			return false;
		}
		if (GFiles.count(Dest) && Replace)
		{
			GFiles.erase(Dest);
		}
		if (GMoveMode == "fail_after_delete" || GFiles.count(Dest))
		{
			return false;
		}
		GFiles[Dest] = GFiles[Src];
		GFiles.erase(Src);
		return true;
	}
};
struct FFileHelper
{
	enum class EEncodingOptions { AutoDetect };
	static bool SaveStringToFile(const FString& Text, const TCHAR* Filename, EEncodingOptions = EEncodingOptions::AutoDetect,
		IFileManager* = &IFileManager::Get(), uint32 WriteFlags = 0)
	{
		++GSaveCalls;
		GLogLines.push_back(std::string("SAVE ") + Filename);
		for (unsigned char C : Text.S)
		{
			if (C > 127)
			{
				fprintf(stderr, "non-ASCII report text is outside this harness\n");
				exit(3);
			}
		}
		if ((WriteFlags & FILEWRITE_NoReplaceExisting) && GFiles.count(Filename))
		{
			return false;
		}
		if (GSaveMode == "fail_open")
		{
			return false;
		}
		if (GSaveMode == "fail_partial")
		{
			GFiles[Filename] = Text.S.substr(0, Text.S.size() / 2);
			return false;
		}
		GFiles[Filename] = Text.S;
		return GSaveMode == "ok";
	}
};
static std::string GSavedDir = "C:/Shield break (x86)/Saved/";
struct FPaths { static FString ProjectSavedDir() { return FString(GSavedDir.substr(0, GSavedDir.size() - 1)); } };

// ---- the class surface Finish and Check touch
enum class EQuitPreference { Quit };
struct UKismetSystemLibrary
{
	static void QuitGame(const void*, void*, EQuitPreference, bool) { GLogLines.push_back("QUIT"); }
};
struct LogShieldbreakTag {};
static LogShieldbreakTag LogShieldbreak;

class AShieldbreakSelfTest
{
public:
	void Finish();
	void Check(const FString& What, bool bPassed, const FString& Detail = FString());
	void ClearDummies() { GLogLines.push_back("CLEAR_DUMMIES"); }
	bool bFinished = false;
	int32 Passed = 0;
	int32 Failed = 0;
	TArray<FString> Lines;
	TArray<FString> InsideViewReports;
	FString ModeTag = TEXT("Bot");
};

#include "finish.inc"

int main(int Argc, char** Argv)
{
	if (Argc != 10)
	{
		fprintf(stderr, "usage: harness LINES PASSED FAILED MODETAG SAVE MOVE PREEXIST OUTDIR CMDLINE\n");
		return 2;
	}
	AShieldbreakSelfTest T;
	std::ifstream In(Argv[1], std::ios::binary);
	std::stringstream Buf;
	Buf << In.rdbuf();
	std::string Text = Buf.str(), Line;
	std::istringstream Ls(Text);
	while (std::getline(Ls, Line))
	{
		T.Lines.Add(FString(Line));
	}
	T.Passed = atoi(Argv[2]);
	T.Failed = atoi(Argv[3]);
	T.ModeTag = FString(std::string(Argv[4]));
	GSaveMode = Argv[5];
	GMoveMode = Argv[6];
	const std::string Report = GSavedDir + "Logs/" + (T.ModeTag == "Bot" ? std::string("SelfTest.txt") : "SelfTest-" + T.ModeTag.S + ".txt");
	if (std::string(Argv[7]) == "1")
	{
		GFiles[Report] = "older report\n";
	}
	if (std::string(Argv[7]) == "2") // another file already holds the first temporary name Finish will pick
	{
		GFiles[Report + "." + *FString::Printf("%032X", 0xA001u) + ".tmp"] = "another writer's file\n";
	}
	GCmdLine = Argv[9];
	T.Finish();
	const std::string Out = Argv[8];
	for (const auto& F : GFiles)
	{
		const std::string Name = F.first.substr(F.first.rfind('/') + 1);
		std::ofstream O(Out + "/" + Name, std::ios::binary);
		O << F.second;
	}
	printf("files %zu saves %d moves %d finished %d\n", GFiles.size(), GSaveCalls, GMoveCalls, T.bFinished ? 1 : 0);
	for (const auto& L : GLogLines)
	{
		printf("%s\n", L.c_str());
	}
	return 0;
}
