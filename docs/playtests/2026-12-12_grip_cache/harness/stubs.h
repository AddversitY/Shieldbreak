// Minimal UE stand-ins for compiling MeasurePistolGrip verbatim. Only what the cut touches.
#pragma once
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <map>
#include <string>
#include <vector>

typedef char TCHAR;
typedef int32_t int32;
#define TEXT(x) x

struct FString
{
	std::string S;
	FString() = default;
	FString(const char* In) : S(In) {}
	FString(std::string In) : S(std::move(In)) {}
	const TCHAR* operator*() const { return S.c_str(); }
};

struct FVector
{
	double X = 0, Y = 0, Z = 0;
	FVector() = default;
	FVector(double InX, double InY, double InZ) : X(InX), Y(InY), Z(InZ) {}
	static const FVector ZeroVector;
	FVector operator+(const FVector& O) const { return { X + O.X, Y + O.Y, Z + O.Z }; }
	FVector operator-(const FVector& O) const { return { X - O.X, Y - O.Y, Z - O.Z }; }
	FString ToCompactString() const
	{
		char Buf[96];
		std::snprintf(Buf, sizeof(Buf), "V(X=%.2f, Y=%.2f, Z=%.2f)", X, Y, Z);
		return FString(Buf);
	}
};
inline const FVector FVector::ZeroVector{};

/** Translation-only transform: enough to prove the cut uses component space consistently. */
struct FTransform
{
	FVector T;
	FVector TransformPosition(const FVector& P) const { return P + T; }
	FVector InverseTransformPosition(const FVector& P) const { return P - T; }
	FVector GetLocation() const { return T; }
};

struct FHitResult { FVector ImpactPoint; };
struct FCollisionQueryParams { FCollisionQueryParams(int, bool) {} };
#define SCENE_QUERY_STAT(x) 0
enum ERelativeTransformSpace { RTS_World, RTS_Component };

namespace FMath { template <class T> T Abs(T V) { return V < 0 ? -V : V; } }

/** Controllable clock: FPlatformTime::Seconds() returns GNow. */
inline double GNow = 0.0;
struct FPlatformTime { static double Seconds() { return GNow; } };

inline long GNextSerial = 1;
struct UStaticMesh
{
	std::string Name;
	bool bReady = true;      // false: collision not available yet (every trace misses)
	bool bHasGrip = true;    // false: this mesh really has no pistol grip (persistent miss)
	long Serial;             // unique per object, like UObject index + serial (stack objects reuse addresses)
	UStaticMesh(std::string InName, bool bInReady, bool bInHasGrip) : Name(std::move(InName)), bReady(bInReady), bHasGrip(bInHasGrip), Serial(GNextSerial++) {}
	FString GetName() const { return FString(Name); }
};

/** Counts every LineTraceComponent so the tests can prove "no re-trace" and bounded retries. */
inline long GTraces = 0;

struct UStaticMeshComponent
{
	UStaticMesh* Mesh = nullptr;
	FVector World{ 100.0, -50.0, 30.0 };
	bool bTriggerSocket = true;
	UStaticMesh* GetStaticMesh() const { return Mesh; }
	bool DoesSocketExist(const TCHAR*) const { return bTriggerSocket; }
	FTransform GetComponentTransform() const { return FTransform{ World }; }
	// The BR/Sniper trigger socket, mesh space (0, 3.7, -7).
	FTransform GetSocketTransform(const TCHAR*, ERelativeTransformSpace) const { return FTransform{ FVector(0.0, 3.7, -7.0) }; }
	/** A grip block 3.7 cm wide (X -1.85..1.85) from 3 to 7 cm behind the trigger (Y 0.7..-3.3), any height. */
	bool LineTraceComponent(FHitResult& Out, const FVector& Start, const FVector& End, const FCollisionQueryParams&) const
	{
		++GTraces;
		if (!Mesh || !Mesh->bReady || !Mesh->bHasGrip) { return false; }
		const FVector S = Start - World, E = End - World;
		if (S.Y > 0.7 || S.Y < -3.3) { return false; }
		const double HitX = S.X < E.X ? -1.85 : 1.85;
		Out.ImpactPoint = FVector(HitX, S.Y, S.Z) + World;
		return true;
	}
};

/** TWeakObjectPtr stand-in: identity by the object's unique serial, as the real one uses object index + serial, so a
 *  new object at a dead one's address is a different key. */
template <class T> struct TWeakObjectPtr
{
	long Serial = 0;
	TWeakObjectPtr(T* In) : Serial(In ? In->Serial : 0) {}
	bool operator<(const TWeakObjectPtr& O) const { return Serial < O.Serial; }
};

template <class K, class V> struct TMap
{
	std::map<K, V> M;
	V* Find(const K& Key) { auto It = M.find(Key); return It == M.end() ? nullptr : &It->second; }
	V& Add(const K& Key, const V& Value) { M.erase(Key); return M.emplace(Key, Value).first->second; }
	V& Add(const K& Key) { return Add(Key, V()); }
	int Num() const { return (int)M.size(); }
};

inline std::vector<std::string> GLog;
#define UE_LOG(Cat, Verbosity, Fmt, ...) do { char LogBuf[512]; std::snprintf(LogBuf, sizeof(LogBuf), Fmt, ##__VA_ARGS__); GLog.emplace_back(LogBuf); } while (0)
