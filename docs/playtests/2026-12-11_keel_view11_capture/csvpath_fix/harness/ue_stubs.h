// Minimal stand-ins for the UE types the cut functions touch. Semantics follow UE where they matter:
// ESearchCase is honoured, FileSize returns -1 for a missing file, ConstructFromPtrSize takes a byte count.
#pragma once
#include <algorithm>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cwchar>
#include <fstream>
#include <memory>
#include <string>
#include <sys/stat.h>
#include <vector>

typedef wchar_t TCHAR;
typedef char ANSICHAR;
typedef int32_t int32;
typedef int64_t int64;
#define TEXT(x) L##x
#define INDEX_NONE (-1)

namespace ESearchCase { enum Type { CaseSensitive, IgnoreCase }; }

static std::wstring Lower(std::wstring s) { for (auto& c : s) c = (wchar_t)towlower(c); return s; }

class FString
{
public:
	std::wstring S;
	FString() {}
	FString(const TCHAR* In) : S(In ? In : L"") {}
	FString(std::wstring In) : S(std::move(In)) {}
	bool IsEmpty() const { return S.empty(); }
	const TCHAR* operator*() const { return S.c_str(); }
	FString operator+(const TCHAR* R) const { return FString(S + R); }
	FString operator+(const FString& R) const { return FString(S + R.S); }
	bool Equals(const FString& O, ESearchCase::Type C) const { return C == ESearchCase::CaseSensitive ? S == O.S : Lower(S) == Lower(O.S); }
	bool StartsWith(const TCHAR* P, ESearchCase::Type C) const
	{
		std::wstring A = S, B = P;
		if (C == ESearchCase::IgnoreCase) { A = Lower(A); B = Lower(B); }
		return A.compare(0, B.size(), B) == 0;
	}
	bool Contains(const FString& Sub, ESearchCase::Type C) const
	{
		return C == ESearchCase::CaseSensitive ? S.find(Sub.S) != std::wstring::npos : Lower(S).find(Lower(Sub.S)) != std::wstring::npos;
	}
	FString LeftChop(int32 N) const { return FString(S.substr(0, S.size() > (size_t)N ? S.size() - N : 0)); }
	FString RightChop(int32 N) const { return FString((size_t)N < S.size() ? S.substr(N) : std::wstring()); }
	FString Mid(int32 Start) const { return FString((size_t)Start < S.size() ? S.substr(Start) : std::wstring()); }
	void TrimEndInline() { while (!S.empty() && iswspace(S.back())) S.pop_back(); }
	bool FindLastChar(TCHAR Ch, int32& Index) const
	{
		size_t P = S.rfind(Ch);
		Index = P == std::wstring::npos ? INDEX_NONE : (int32)P;
		return P != std::wstring::npos;
	}
	static FString ConstructFromPtrSize(const ANSICHAR* Str, int32 Size)
	{
		std::wstring W;
		for (int32 i = 0; i < Size; ++i) W.push_back((wchar_t)(unsigned char)Str[i]);
		return FString(W);
	}
	static FString Printf(const TCHAR* Fmt, ...)
	{
		// UE's %s takes TCHAR*; glibc's wide printf needs %ls for that.
		std::wstring F;
		for (const TCHAR* p = Fmt; *p; ++p)
		{
			F.push_back(*p);
			if (*p == L'%' && p[1] == L's') F.push_back(L'l');
			else if (*p == L'%' && p[1] == L'%') { F.push_back(L'%'); ++p; }
		}
		std::vector<wchar_t> Buf(65536);
		va_list Args;
		va_start(Args, Fmt);
		vswprintf(Buf.data(), Buf.size(), F.c_str(), Args);
		va_end(Args);
		return FString(Buf.data());
	}
};

template <typename T> class TArray
{
public:
	std::vector<T> V;
	void SetNumUninitialized(int32 N) { V.resize(N); }
	T* GetData() { return V.data(); }
};
template <typename T> using TUniquePtr = std::unique_ptr<T>;

struct FMath
{
	template <typename T> static T Min(T A, T B) { return A < B ? A : B; }
};

static std::string Narrow(const FString& F) { std::string N; for (wchar_t c : F.S) N.push_back((char)c); return N; }

class FArchive
{
public:
	std::ifstream In;
	bool bError = false;
	void Seek(int64 Pos) { In.seekg(Pos); bError |= !In; }
	void Serialize(void* V, int64 Length) { In.read((char*)V, Length); bError |= (In.gcount() != Length); }
	bool IsError() const { return bError; }
};

class IFileManager
{
public:
	static IFileManager& Get() { static IFileManager M; return M; }
	int64 FileSize(const TCHAR* Path)
	{
		struct stat St;
		return stat(Narrow(FString(Path)).c_str(), &St) == 0 ? (int64)St.st_size : -1;
	}
	FArchive* CreateFileReader(const TCHAR* Path)
	{
		FArchive* A = new FArchive();
		A->In.open(Narrow(FString(Path)), std::ios::binary);
		if (!A->In) { delete A; return nullptr; }
		return A;
	}
};

struct FPaths
{
	static FString GetCleanFilename(const FString& P)
	{
		size_t I = P.S.find_last_of(L"/\\");
		return FString(I == std::wstring::npos ? P.S : P.S.substr(I + 1));
	}
};
