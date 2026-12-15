// Minimal Unreal stand-ins for compiling a verbatim cut of AShieldbreakArena::ApplySurface (and
// ShieldbreakArenaPrivate::SurfaceKind) off-engine with g++. Only what the cut touches.
// FPackageName::DoesPackageExist is the counted stub: every call is counted and its path recorded.
#pragma once

#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

typedef char TCHAR;
#define TEXT(x) x

// ---------------------------------------------------------------- strings
struct FString
{
	std::string S;
	FString() = default;
	FString(const char* C) : S(C ? C : "") {}
	FString(std::string In) : S(std::move(In)) {}
	const char* operator*() const { return S.c_str(); }
	bool operator==(const char* O) const { return S == O; }
	template <typename... A> static FString Printf(const char* Fmt, A... Args)
	{
		char Buffer[1024];
		std::snprintf(Buffer, sizeof(Buffer), Fmt, Args...);
		return FString(Buffer);
	}
};

struct FName
{
	std::string S;
	FName() = default;
	FName(const char* C) : S(C ? C : "") {}
	FString ToString() const { return FString(S.empty() ? std::string("None") : S); }
	bool operator==(const FName& O) const { return S == O.S; }
	bool operator!=(const FName& O) const { return S != O.S; }
	bool operator<(const FName& O) const { return S < O.S; }
	bool IsNone() const { return S.empty(); }
};
static const FName NAME_None;

struct FCString
{
	static int Strcmp(const char* A, const char* B) { return std::strcmp(A, B); }
};

struct FLinearColor
{
	float R = 0, G = 0, B = 0, A = 1;
	FLinearColor() = default;
	FLinearColor(float InR, float InG, float InB, float InA = 1.f) : R(InR), G(InG), B(InB), A(InA) {}
	FLinearColor operator*(float F) const { return FLinearColor(R * F, G * F, B * F, A * F); }
};

// ---------------------------------------------------------------- command line + counted package probe
namespace StubCmd
{
	inline std::set<std::string>& Params() { static std::set<std::string> P; return P; }
}
struct FCommandLine { static const char* Get() { return "<stub>"; } };
struct FParse
{
	static bool Param(const char*, const char* Name) { return StubCmd::Params().count(Name) > 0; }
};

namespace StubProbe
{
	inline int& Calls() { static int N = 0; return N; }
	inline bool& PackPresent() { static bool B = false; return B; }
	inline std::vector<std::string>& Paths() { static std::vector<std::string> V; return V; }
}
struct FPackageName
{
	static bool DoesPackageExist(const char* Path)
	{
		++StubProbe::Calls();
		StubProbe::Paths().push_back(Path);
		return StubProbe::PackPresent();
	}
};

// ---------------------------------------------------------------- materials / components
struct UMaterialInterface
{
	std::string Path;
};
template <typename T> using TObjectPtr = T*;

struct FHashedMaterialParameterInfo
{
	FName Name;
	explicit FHashedMaterialParameterInfo(FName In) : Name(In) {}
};

namespace StubLog
{
	inline std::vector<std::string>& Lines() { static std::vector<std::string> V; return V; }
	inline void Add(const std::string& S) { Lines().push_back(S); }
	inline std::string Color(const FLinearColor& C)
	{
		char B[128];
		std::snprintf(B, sizeof(B), "(%.4f,%.4f,%.4f,%.4f)", C.R, C.G, C.B, C.A);
		return B;
	}
}

struct UMaterialInstanceDynamic
{
	int Serial = 0;
	void SetVectorParameterValue(const char* Name, const FLinearColor& C)
	{
		StubLog::Add("mid" + std::to_string(Serial) + ".vec " + Name + "=" + StubLog::Color(C));
	}
	void SetScalarParameterValue(const char* Name, float V)
	{
		char B[64];
		std::snprintf(B, sizeof(B), "%.4f", V);
		StubLog::Add("mid" + std::to_string(Serial) + ".scalar " + Name + "=" + B);
	}
	bool GetScalarParameterValue(const FHashedMaterialParameterInfo& Info, float& Out) const
	{
		StubLog::Add("mid" + std::to_string(Serial) + ".get " + Info.Name.S);
		if (Info.Name.S == "TileSize") { Out = 200.f; return true; }
		return false;
	}
};

namespace StubMid
{
	inline bool& Fail() { static bool B = false; return B; }
	inline std::vector<std::unique_ptr<UMaterialInstanceDynamic>>& Pool() { static std::vector<std::unique_ptr<UMaterialInstanceDynamic>> V; return V; }
}

struct UMeshComponent
{
	void SetMaterial(int Index, UMaterialInterface* M)
	{
		StubLog::Add("SetMaterial " + std::to_string(Index) + " " + (M ? M->Path : std::string("null")));
	}
	UMaterialInstanceDynamic* CreateDynamicMaterialInstance(int Index)
	{
		if (StubMid::Fail()) { StubLog::Add("CreateMID " + std::to_string(Index) + " -> null"); return nullptr; }
		StubMid::Pool().push_back(std::make_unique<UMaterialInstanceDynamic>());
		UMaterialInstanceDynamic* M = StubMid::Pool().back().get();
		M->Serial = static_cast<int>(StubMid::Pool().size());
		StubLog::Add("CreateMID " + std::to_string(Index) + " -> mid" + std::to_string(M->Serial));
		return M;
	}
};

// ---------------------------------------------------------------- asset loads
namespace StubAssets
{
	inline std::string& MissingPath() { static std::string S; return S; }
	// Hull material instances present (Keel MI_SB_Keel*); absent means ShieldbreakArt::Load returns null.
	inline bool& HullPresent() { static bool B = true; return B; }
	inline std::map<std::string, std::unique_ptr<UMaterialInterface>>& Objects() { static std::map<std::string, std::unique_ptr<UMaterialInterface>> M; return M; }
	inline UMaterialInterface* Object(const std::string& Path)
	{
		auto& Slot = Objects()[Path];
		if (!Slot) { Slot = std::make_unique<UMaterialInterface>(); Slot->Path = Path; }
		return Slot.get();
	}
}

namespace ShieldbreakArt
{
	template <typename T> T* Load(const char* Path)
	{
		StubLog::Add(std::string("Load ") + Path + ((StubAssets::HullPresent() && StubAssets::MissingPath() != Path) ? " -> ok" : " -> null"));
		return (StubAssets::HullPresent() && StubAssets::MissingPath() != Path) ? StubAssets::Object(Path) : nullptr;
	}
}

struct FShieldbreakMapLook { float KitGlowStrength = 7.5f; };
namespace ShieldbreakMapArt
{
	inline FShieldbreakMapLook GetLook(FName MapId)
	{
		FShieldbreakMapLook L;
		L.KitGlowStrength = MapId == FName("Keel") ? 7.5f : 4.f;
		return L;
	}
}

template <typename K, typename V> struct TMap
{
	std::map<K, V> M;
	const V* Find(const K& Key) const { auto It = M.find(Key); return It == M.end() ? nullptr : &It->second; }
	void Add(const K& Key, const V& Value) { M[Key] = Value; }
};

// ---------------------------------------------------------------- the class under test
class AShieldbreakArena
{
public:
	FName MapId;
	UMaterialInterface* GlowMaterial = nullptr;
	UMaterialInterface* BaseMaterial = nullptr;
	TMap<FName, TObjectPtr<UMaterialInterface>> SurfaceMaterials;
	UMaterialInstanceDynamic* ApplySurface(UMeshComponent* Mesh, FName Style, const FLinearColor& Color, float TileScale = 1.f) const;
};
