// Minimal Unreal stand-ins for compiling verbatim cuts of ShieldbreakMapArt::Cladding / CladTop and
// AShieldbreakArena::BuildCladding off-engine (g++, no UE). Only what the cut code touches. The maths follow UE 5
// conventions (FRotationMatrix axes, FVector::Rotation, FMatrix::Rotator, RoundToInt = floor(x + 0.5)).
// Paths the tests never execute (the -SBKeelPackWalls refit of pack meshes) abort if reached.
#pragma once

#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <functional>
#include <initializer_list>
#include <set>
#include <string>
#include <utility>
#include <vector>

typedef char TCHAR;
typedef int int32;
typedef unsigned int uint32;
#define TEXT(x) x
#define UE_PI 3.14159265358979323846

[[noreturn]] inline void StubUnreachable(const char* What)
{
	std::fprintf(stderr, "stub: unreachable path reached: %s\n", What);
	std::abort();
}

// ---------------------------------------------------------------- containers
template <int N> struct TInlineAllocator {};

template <typename T, typename A = void>
struct TArray : std::vector<T>
{
	using std::vector<T>::vector;
	TArray() = default;
	TArray(std::initializer_list<T> L) : std::vector<T>(L) {}
	int32 Num() const { return static_cast<int32>(this->size()); }
	int32 Add(const T& V) { this->push_back(V); return Num() - 1; }
	int32 Add(T&& V) { this->push_back(std::move(V)); return Num() - 1; }
	T& AddDefaulted_GetRef() { this->emplace_back(); return this->back(); }
	template <typename P> bool ContainsByPredicate(P Pred) const { for (const T& V : *this) { if (Pred(V)) return true; } return false; }
	template <typename P> const T* FindByPredicate(P Pred) const { for (const T& V : *this) { if (Pred(V)) return &V; } return nullptr; }
	template <typename P> T* FindByPredicate(P Pred) { for (T& V : *this) { if (Pred(V)) return &V; } return nullptr; }
	bool IsEmpty() const { return this->empty(); }
	void Reset() { this->clear(); }
};

template <typename K, typename V>
struct TMap
{
	std::deque<std::pair<K, V>> Items;
	TMap() = default;
	TMap(std::initializer_list<std::pair<K, V>> L) : Items(L) {}
	V& Add(const K& Key) { for (auto& P : Items) { if (P.first == Key) return P.second; } Items.emplace_back(Key, V()); return Items.back().second; }
	V& Add(const K& Key, const V& Value) { V& Slot = Add(Key); Slot = Value; return Slot; }
	const V* Find(const K& Key) const { for (const auto& P : Items) { if (P.first == Key) return &P.second; } return nullptr; }
	V* Find(const K& Key) { for (auto& P : Items) { if (P.first == Key) return &P.second; } return nullptr; }
	int32 Num() const { return static_cast<int32>(Items.size()); }
};

// ---------------------------------------------------------------- strings
struct FString
{
	std::string S;
	FString() = default;
	FString(const char* C) : S(C ? C : "") {}
	FString(std::string In) : S(std::move(In)) {}
	const char* operator*() const { return S.c_str(); }
	static FString Printf(const char* Fmt, ...)
	{
		char Buffer[4096];
		va_list Args;
		va_start(Args, Fmt);
		std::vsnprintf(Buffer, sizeof(Buffer), Fmt, Args);
		va_end(Args);
		return FString(Buffer);
	}
	bool StartsWith(const char* P) const { return S.rfind(P, 0) == 0; }
	bool Contains(const char* P) const { return S.find(P) != std::string::npos; }
	FString operator+(const FString& O) const { return FString(S + O.S); }
	bool operator==(const FString& O) const { return S == O.S; }
	int32 ParseIntoArray(TArray<FString>& Out, const char* Delim, bool bCullEmpty) const
	{
		Out.Reset();
		size_t Start = 0, Len = std::strlen(Delim);
		while (true)
		{
			const size_t At = S.find(Delim, Start);
			const std::string Part = S.substr(Start, At == std::string::npos ? std::string::npos : At - Start);
			if (!Part.empty() || !bCullEmpty) Out.Add(FString(Part));
			if (At == std::string::npos) break;
			Start = At + Len;
		}
		return Out.Num();
	}
	bool Split(const char* Delim, FString* L, FString* R) const
	{
		const size_t At = S.find(Delim);
		if (At == std::string::npos) return false;
		*L = FString(S.substr(0, At));
		*R = FString(S.substr(At + std::strlen(Delim)));
		return true;
	}
};

struct FName
{
	std::string S;
	FName() = default;
	FName(const char* C) : S(C ? C : "") {}
	FName(const FString& F) : S(F.S) {}
	FString ToString() const { return FString(S); }
	bool operator==(const FName& O) const { return S == O.S; }
	bool operator!=(const FName& O) const { return S != O.S; }
	bool IsNone() const { return S.empty(); }
};

struct FCString
{
	static int Strncmp(const char* A, const char* B, size_t N) { return std::strncmp(A, B, N); }
	static float Atof(const char* A) { return static_cast<float>(std::atof(A)); }
};

struct FPaths
{
	static FString GetBaseFilename(const FString& Path)
	{
		std::string P = Path.S;
		const size_t Slash = P.find_last_of('/');
		if (Slash != std::string::npos) P = P.substr(Slash + 1);
		const size_t Dot = P.find_last_of('.');
		if (Dot != std::string::npos) P = P.substr(0, Dot);
		return FString(P);
	}
};

// ---------------------------------------------------------------- command line
namespace StubCmd
{
	inline std::set<std::string>& Params() { static std::set<std::string> P; return P; }
}
struct FCommandLine { static const char* Get() { return "<stub>"; } };
struct FParse
{
	static bool Param(const char*, const char* Name) { return StubCmd::Params().count(Name) > 0; }
	static bool Value(const char*, const char*, FString&, bool = true) { return false; }
	static bool Value(const char*, const char*, double&) { return false; }
	static bool Value(const char*, const char*, float&) { return false; }
};

// ---------------------------------------------------------------- maths
struct FMath
{
	template <typename T> static T Max(T A, T B) { return A > B ? A : B; }
	template <typename T> static T Min(T A, T B) { return A < B ? A : B; }
	template <typename T> static T Abs(T A) { return A < 0 ? -A : A; }
	template <typename T> static T Clamp(T V, T L, T H) { return V < L ? L : (V > H ? H : V); }
	static int32 FloorToInt(double V) { return static_cast<int32>(std::floor(V)); }
	static int32 FloorToInt32(double V) { return FloorToInt(V); }
	static int32 RoundToInt(double V) { return FloorToInt(V + 0.5); }
	static bool IsNearlyEqual(double A, double B, double Tol = 1e-8) { return std::fabs(A - B) <= Tol; }
	static bool IsNearlyZero(double A, double Tol = 1e-8) { return std::fabs(A) <= Tol; }
	static double RadiansToDegrees(double R) { return R * (180.0 / UE_PI); }
	static double DegreesToRadians(double D) { return D * (UE_PI / 180.0); }
	static double Atan2(double Y, double X) { return std::atan2(Y, X); }
	static double Sqrt(double V) { return std::sqrt(V); }
	static double Cos(double V) { return std::cos(V); }
	static double Sin(double V) { return std::sin(V); }
};

struct FVector2D
{
	double X = 0, Y = 0;
	FVector2D() = default;
	FVector2D(double InX, double InY) : X(InX), Y(InY) {}
	FVector2D operator+(const FVector2D& O) const { return { X + O.X, Y + O.Y }; }
	FVector2D operator-(const FVector2D& O) const { return { X - O.X, Y - O.Y }; }
	FVector2D operator*(double S) const { return { X * S, Y * S }; }
	static double DotProduct(const FVector2D& A, const FVector2D& B) { return A.X * B.X + A.Y * B.Y; }
};

struct FRotator;
struct FVector
{
	double X = 0, Y = 0, Z = 0;
	static const FVector ZeroVector;
	FVector() = default;
	explicit FVector(double V) : X(V), Y(V), Z(V) {}
	FVector(double InX, double InY, double InZ) : X(InX), Y(InY), Z(InZ) {}
	FVector operator+(const FVector& O) const { return { X + O.X, Y + O.Y, Z + O.Z }; }
	FVector operator-(const FVector& O) const { return { X - O.X, Y - O.Y, Z - O.Z }; }
	FVector operator-() const { return { -X, -Y, -Z }; }
	FVector operator*(double S) const { return { X * S, Y * S, Z * S }; }
	FVector operator*(const FVector& O) const { return { X * O.X, Y * O.Y, Z * O.Z }; }
	FVector operator/(double S) const { return { X / S, Y / S, Z / S }; }
	FVector operator/(const FVector& O) const { return { X / O.X, Y / O.Y, Z / O.Z }; }
	double operator|(const FVector& O) const { return X * O.X + Y * O.Y + Z * O.Z; }
	double Size() const { return std::sqrt(X * X + Y * Y + Z * Z); }
	FVector ComponentMax(const FVector& O) const { return { FMath::Max(X, O.X), FMath::Max(Y, O.Y), FMath::Max(Z, O.Z) }; }
	FRotator Rotation() const;
};
inline const FVector FVector::ZeroVector(0.0, 0.0, 0.0);
inline FVector operator*(double S, const FVector& V) { return V * S; }

struct FLinearColor
{
	float R = 0, G = 0, B = 0, A = 0;
	static const FLinearColor Transparent;
	FLinearColor() = default;
	FLinearColor(float InR, float InG, float InB, float InA = 1.f) : R(InR), G(InG), B(InB), A(InA) {}
	bool operator==(const FLinearColor& O) const { return R == O.R && G == O.G && B == O.B && A == O.A; }
	FLinearColor operator*(float S) const { return { R * S, G * S, B * S, A * S }; }
};
inline const FLinearColor FLinearColor::Transparent(0.f, 0.f, 0.f, 0.f);

namespace EAxis { enum Type { None, X, Y, Z }; }

struct FRotator
{
	double Pitch = 0, Yaw = 0, Roll = 0;
	static const FRotator ZeroRotator;
	FRotator() = default;
	FRotator(double P, double Y, double R) : Pitch(P), Yaw(Y), Roll(R) {}
	// UE FRotationTranslationMatrix axes.
	void Axes(FVector& AX, FVector& AY, FVector& AZ) const
	{
		const double SP = std::sin(FMath::DegreesToRadians(Pitch)), CP = std::cos(FMath::DegreesToRadians(Pitch));
		const double SY = std::sin(FMath::DegreesToRadians(Yaw)), CY = std::cos(FMath::DegreesToRadians(Yaw));
		const double SR = std::sin(FMath::DegreesToRadians(Roll)), CR = std::cos(FMath::DegreesToRadians(Roll));
		AX = FVector(CP * CY, CP * SY, SP);
		AY = FVector(SR * SP * CY - CR * SY, SR * SP * SY + CR * CY, -SR * CP);
		AZ = FVector(-(CR * SP * CY + SR * SY), CY * SR - CR * SP * SY, CR * CP);
	}
	FVector RotateVector(const FVector& V) const { FVector AX, AY, AZ; Axes(AX, AY, AZ); return AX * V.X + AY * V.Y + AZ * V.Z; }
};
inline const FRotator FRotator::ZeroRotator(0.0, 0.0, 0.0);

inline FRotator FVector::Rotation() const
{
	return FRotator(FMath::RadiansToDegrees(std::atan2(Z, std::sqrt(X * X + Y * Y))), FMath::RadiansToDegrees(std::atan2(Y, X)), 0.0);
}

struct FMatrix
{
	FVector AX, AY, AZ, T;   // scaled axes and origin
	FMatrix operator*(const FMatrix&) const { StubUnreachable("FMatrix * FMatrix"); }
	FRotator Rotator() const
	{
		FRotator R(FMath::RadiansToDegrees(std::atan2(AX.Z, std::sqrt(AX.X * AX.X + AX.Y * AX.Y))), FMath::RadiansToDegrees(std::atan2(AX.Y, AX.X)), 0.0);
		FVector SX, SY, SZ;
		R.Axes(SX, SY, SZ);
		R.Roll = FMath::RadiansToDegrees(std::atan2(AZ | SY, AY | SY));
		return R;
	}
};

struct FRotationMatrix : FMatrix
{
	explicit FRotationMatrix(const FRotator& R) { R.Axes(AX, AY, AZ); T = FVector::ZeroVector; }
	FVector GetUnitAxis(EAxis::Type A) const { return A == EAxis::X ? AX : A == EAxis::Y ? AY : AZ; }
	static FMatrix MakeFromXZ(const FVector& XAxis, const FVector& ZAxis)
	{
		auto Norm = [](const FVector& V) { const double S = V.Size(); return V / S; };
		auto Cross = [](const FVector& A, const FVector& B) { return FVector(A.Y * B.Z - A.Z * B.Y, A.Z * B.X - A.X * B.Z, A.X * B.Y - A.Y * B.X); };
		const FVector NX = Norm(XAxis);
		FVector NZ = Norm(ZAxis);
		const FVector NY = Norm(Cross(NZ, NX));
		NZ = Cross(NX, NY);
		FMatrix M;
		M.AX = NX; M.AY = NY; M.AZ = NZ; M.T = FVector::ZeroVector;
		return M;
	}
};

struct FTransform;
struct FBox
{
	FVector Min, Max;
	FBox() = default;
	FBox(const FVector& InMin, const FVector& InMax) : Min(InMin), Max(InMax) {}
	FVector GetSize() const { return Max - Min; }
	FVector GetCenter() const { return (Min + Max) * 0.5; }
	bool IsInsideOrOn(const FVector& P) const { return P.X >= Min.X && P.X <= Max.X && P.Y >= Min.Y && P.Y <= Max.Y && P.Z >= Min.Z && P.Z <= Max.Z; }
	FBox TransformBy(const FTransform&) const { StubUnreachable("FBox::TransformBy"); }
};

struct FTransform
{
	FRotator Rot;
	FVector Loc;
	FVector Scale = FVector(1.0, 1.0, 1.0);
	FTransform() = default;
	FTransform(const FRotator& R, const FVector& L, const FVector& S = FVector(1.0, 1.0, 1.0)) : Rot(R), Loc(L), Scale(S) {}
	explicit FTransform(const FRotator& R) : Rot(R) {}
	explicit FTransform(const FMatrix&) { StubUnreachable("FTransform(FMatrix)"); }
	FVector GetLocation() const { return Loc; }
	FVector GetScale3D() const { return Scale; }
	FRotator Rotator() const { return Rot; }
	FVector GetUnitAxis(EAxis::Type A) const { FVector AX, AY, AZ; Rot.Axes(AX, AY, AZ); return A == EAxis::X ? AX : A == EAxis::Y ? AY : AZ; }
	void SetTranslation(const FVector& L) { Loc = L; }
	FVector TransformPosition(const FVector&) const { StubUnreachable("FTransform::TransformPosition"); }
	FMatrix ToMatrixWithScale() const { StubUnreachable("FTransform::ToMatrixWithScale"); }
};

// ---------------------------------------------------------------- objects
struct FStaticMaterial { FName MaterialSlotName; };

struct UStaticMesh
{
	std::string Path;
	FBox Bounds = FBox(FVector(-200.0, -200.0, -10.0), FVector(200.0, 200.0, 0.0));
	TArray<FStaticMaterial> Materials;
	FBox GetBoundingBox() const { return Bounds; }
	const TArray<FStaticMaterial>& GetStaticMaterials() const { return Materials; }
};

struct UMaterialInterface {};
struct UMaterialInstanceDynamic
{
	void SetVectorParameterValue(const char*, const FLinearColor&) {}
	void SetScalarParameterValue(const FName&, float) {}
};

namespace ECollisionEnabled { enum Type { NoCollision, QueryOnly, QueryAndPhysics }; }
enum ENetMode { NM_Standalone, NM_DedicatedServer, NM_ListenServer, NM_Client };

struct UInstancedStaticMeshComponent
{
	std::string BaseName;
	UStaticMesh* Mesh = nullptr;
	TArray<FTransform> Instances;
	bool bCastShadow = true;
	bool bAffectDistanceFieldLighting = true;
	ECollisionEnabled::Type Collision = ECollisionEnabled::QueryAndPhysics;
	bool bRegistered = false;
	int32 MaterialWrites = 0;
	int32 SurfaceCalls = 0;
	int32 AddInstance(const FTransform& T) { return Instances.Add(T); }
	int32 GetInstanceCount() const { return Instances.Num(); }
	void SetCastShadow(bool b) { bCastShadow = b; }
	void SetCollisionEnabled(ECollisionEnabled::Type T) { Collision = T; }
	void RegisterComponent() { bRegistered = true; }
	void SetMaterial(int32, UMaterialInterface*) { ++MaterialWrites; }
	UMaterialInstanceDynamic* CreateDynamicMaterialInstance(int32) { ++MaterialWrites; return nullptr; }
};
using UMeshComponent = UInstancedStaticMeshComponent;

// Asset registry: ShieldbreakArt::Load<UStaticMesh>(Path) finds a mesh only if the scenario says it exists.
namespace StubAssets
{
	inline std::function<bool(const std::string&)>& Exists() { static std::function<bool(const std::string&)> F; return F; }
	inline std::deque<UStaticMesh>& Pool() { static std::deque<UStaticMesh> P; return P; }
	inline std::vector<std::string>& Requests() { static std::vector<std::string> R; return R; }
}
namespace ShieldbreakArt
{
	template <typename T> T* Load(const char* Path);
	template <> inline UStaticMesh* Load<UStaticMesh>(const char* Path)
	{
		StubAssets::Requests().push_back(Path);
		if (!StubAssets::Exists() || !StubAssets::Exists()(Path)) return nullptr;
		for (UStaticMesh& M : StubAssets::Pool()) { if (M.Path == Path) return &M; }
		StubAssets::Pool().push_back(UStaticMesh());
		StubAssets::Pool().back().Path = Path;
		return &StubAssets::Pool().back();
	}
	template <> inline UMaterialInterface* Load<UMaterialInterface>(const char*) { return nullptr; }
}

// Logging: UE_LOG lines go to one captured string per scenario.
namespace StubLog { inline std::string& Text() { static std::string T; return T; } }
#define UE_LOG(Category, Verbosity, Fmt, ...) do { char LogBuf[1024]; std::snprintf(LogBuf, sizeof(LogBuf), Fmt, ##__VA_ARGS__); StubLog::Text() += LogBuf; StubLog::Text() += "\n"; } while (0)

// ---------------------------------------------------------------- map data (fields used by the cut code)
struct FShieldbreakMapBlock { FVector Min; FVector Max; FLinearColor Color; FName Style; };
struct FShieldbreakMapRamp { FVector Start; FVector End; float Width; float Thickness; FLinearColor Color; FName Style; };
struct FShieldbreakMapLayout
{
	FString DisplayName;
	FString InspiredBy;
	FVector2D HalfExtent = FVector2D(3500.0, 2500.0);
	float FloorZ = 0.f;
	float MaxZ = 1600.f;
	bool bIndoor = false;
	TArray<FShieldbreakMapBlock> Blocks;
	TArray<FShieldbreakMapRamp> Ramps;
};
