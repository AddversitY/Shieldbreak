// Runs the verbatim phase-3 CSV checks (cut.inc) against QA's real 9000-frame CSVs and fail-closed mutations.
// Usage: test_written_csv <real.csv> <CsvName> <scratch dir>   (repeat the first two for more CSVs)
#include "ue_stubs.h"
#include "cut.inc"

#include <cstdio>
#include <cstring>

using namespace ShieldbreakViewCapturePrivate;

static int Failures = 0;
static int Cases = 0;

static FString W(const std::string& S) { return FString(std::wstring(S.begin(), S.end())); }

// Mirrors phase 3: size + last line from disk, then the verdict.
static FString Verdict(const std::string& Recorded, const std::string& Finished, const std::string& CsvName, const char* View, int32 Frames)
{
	int64 Bytes = -1;
	const FString Rec = W(Recorded);
	const FString Last = Rec.IsEmpty() ? FString() : LastCsvLine(Rec, Bytes);
	return WrittenCsvProblem(Rec, W(Finished), W(CsvName), W(View), Frames, Bytes, Last);
}

static void Expect(const char* Name, const FString& Problem, bool bWantPass, const char* WantText = nullptr)
{
	++Cases;
	const std::string P = Narrow(Problem);
	bool Ok = bWantPass ? P.empty() : (!P.empty() && (!WantText || P.find(WantText) != std::string::npos));
	printf("%s  %-58s -> %s\n", Ok ? "ok  " : "BAD ", Name, P.empty() ? "PASS (no problem)" : P.c_str());
	Failures += Ok ? 0 : 1;
}

static std::string ReadAll(const std::string& P) { std::ifstream I(P, std::ios::binary); return std::string((std::istreambuf_iterator<char>(I)), {}); }
static void WriteAll(const std::string& P, const std::string& D) { std::ofstream O(P, std::ios::binary); O << D; }
static std::string Replace(std::string S, const std::string& A, const std::string& B)
{
	size_t I = S.rfind(A);
	if (I == std::string::npos) { printf("mutation anchor %s missing\n", A.c_str()); ++Failures; return S; }
	return S.replace(I, A.size(), B);
}

int main(int argc, char** argv)
{
	if (argc < 4 || (argc - 2) % 2 != 0)
	{
		fprintf(stderr, "usage: %s <csv> <CsvName> [<csv> <CsvName>...] <scratch>\n", argv[0]);
		return 2;
	}
	const std::string Scratch = argv[argc - 1];
	const char* View = "11_hero_breach";
	for (int a = 1; a < argc - 1; a += 2)
	{
		const std::string Csv = argv[a], Name = argv[a + 1];
		printf("-- %s\n", Name.c_str());
		Expect("real CSV, recorded == finished", Verdict(Csv, Csv, Name, View, 9000), true);
		// The shipped bug: GetOutputFilename() read after the write is empty.
		Expect("old code: path read after the write (empty)", Verdict("", Csv, Name, View, 9000), false, "no output file");
		Expect("finished delegate never fired", Verdict(Csv, "", Name, View, 9000), false, "never reported");
		Expect("finished a different file", Verdict(Csv, Csv + ".other", Name, View, 9000), false, "not the capture's");
		Expect("CsvName from another capture", Verdict(Csv, Csv, Name + "x", View, 9000), false, "is not");
		Expect("CsvName case differs", Verdict(Csv, Csv, "viewcapture" + Name.substr(11), View, 9000), false, "is not");
		Expect("wrong view requested", Verdict(Csv, Csv, Name, "10_hero_spine", 9000), false, "[sbview],10_hero_spine");
		Expect("frame count is a prefix (900 vs 9000)", Verdict(Csv, Csv, Name, View, 900), false, "[sbframes],900");

		const std::string Data = ReadAll(Csv);
		const std::string Dir = Scratch + "/";
		const std::string Missing = Dir + Name + ".csv";
		std::remove(Missing.c_str());
		Expect("file not on disk", Verdict(Missing, Missing, Name, View, 9000), false, "not on disk");
		WriteAll(Missing, "");
		Expect("empty file", Verdict(Missing, Missing, Name, View, 9000), false, "empty");
		const size_t LastNl = Data.find_last_of('\n');
		WriteAll(Missing, Data.substr(0, LastNl + 1));
		Expect("metadata row cut off (not finalized)", Verdict(Missing, Missing, Name, View, 9000), false, "final metadata row missing");
		WriteAll(Missing, Replace(Data, "[sbinstrumentation],sb-viewcapture-1", "[sbinstrumentation],sb-viewcapture-0"));
		Expect("other instrumentation in metadata", Verdict(Missing, Missing, Name, View, 9000), false, "[sbinstrumentation]");
		WriteAll(Missing, Replace(Data, "[sbview],11_hero_breach", "[sbview],11_hero_breachX"));
		Expect("metadata view has a suffix", Verdict(Missing, Missing, Name, View, 9000), false, "[sbview]");
		WriteAll(Missing, Data + "\r\n");
		Expect("trailing CRLF after the metadata row", Verdict(Missing, Missing, Name, View, 9000), true);
		const std::string Gz = Dir + Name + ".csv.gz";
		WriteAll(Gz, Data);
		Expect("compressed output (.csv.gz)", Verdict(Gz, Gz, Name, View, 9000), false, "renamed or compressed");
		std::remove(Gz.c_str());
		std::remove(Missing.c_str());
	}
	printf("RESULT %d cases, %d wrong\n", Cases, Failures);
	return Failures ? 1 : 0;
}
