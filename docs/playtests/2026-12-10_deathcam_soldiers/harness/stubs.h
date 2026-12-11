// Minimal UE stand-ins: just enough to compile AShieldbreakCharacter::UpdateDeathCamera verbatim with g++.
#pragma once
#include <cmath>
#include <cstdio>
#include <initializer_list>
#include <vector>
#include <string>
#define TEXT(x) x
#define UE_ARRAY_COUNT(a) (int)(sizeof(a) / sizeof((a)[0]))
#define SCENE_QUERY_STAT(x) #x
#define UE_LOG(cat, verb, fmt, ...) std::printf("LOG " fmt "\n", __VA_ARGS__)
#define INDEX_NONE (-1)
using int32 = int;
constexpr float UE_PI = 3.14159265f;

struct FVector
{
	double X = 0, Y = 0, Z = 0;
	FVector() = default;
	FVector(double x, double y, double z) : X(x), Y(y), Z(z) {}
	static const FVector ZeroVector;
	FVector operator+(const FVector& o) const { return { X + o.X, Y + o.Y, Z + o.Z }; }
	FVector operator-(const FVector& o) const { return { X - o.X, Y - o.Y, Z - o.Z }; }
	template <typename T> FVector operator*(T s) const { return { X * s, Y * s, Z * s }; }
	FVector& operator+=(const FVector& o) { X += o.X; Y += o.Y; Z += o.Z; return *this; }
	struct FRotator Rotation() const;
	static double Dist(const FVector& a, const FVector& b) { return std::sqrt(DistSquared(a, b)); }
	static double DistSquared(const FVector& a, const FVector& b) { FVector d = a - b; return d.X * d.X + d.Y * d.Y + d.Z * d.Z; }
};
inline const FVector FVector::ZeroVector{};
struct FVector2D
{
	double X, Y;
	FVector2D(double x, double y) : X(x), Y(y) {}
	explicit FVector2D(const FVector& v) : X(v.X), Y(v.Y) {}
	double SizeSquared() const { return X * X + Y * Y; }
	double Size() const { return std::sqrt(SizeSquared()); }
};
struct FRotator
{
	double Pitch, Yaw, Roll;
	FRotator(double p, double y, double r) : Pitch(p), Yaw(y), Roll(r) {}
	FVector Vector() const { const double y = Yaw * UE_PI / 180.0; return { std::cos(y), std::sin(y), 0.0 }; }
};
inline FRotator FVector::Rotation() const { return FRotator(0, std::atan2(Y, X) * 180.0 / UE_PI, 0); }
struct FQuat { static const FQuat Identity; };
inline const FQuat FQuat::Identity{};
struct FMath
{
	template <typename T> static T Max(T a, T b) { return a > b ? a : b; }
	template <typename T> static T Min(T a, T b) { return a < b ? a : b; }
	template <typename T> static T Abs(T a) { return a < 0 ? -a : a; }
	template <typename T> static T Square(T a) { return a * a; }
	template <typename T> static T Clamp(T a, T lo, T hi) { return a < lo ? lo : (a > hi ? hi : a); }
	static FVector VInterpTo(const FVector& c, const FVector& t, float dt, float speed)
	{
		const double a = Clamp<double>(dt * speed, 0.0, 1.0);
		return c + (t - c) * a;
	}
};
enum ECollisionChannel { ECC_Camera };
struct FCollisionShape
{
	float R = 0;
	static FCollisionShape MakeSphere(float r) { FCollisionShape s; s.R = r; return s; }
	float GetSphereRadius() const { return R; }
};
class AActor;
struct FCollisionQueryParams
{
	std::vector<const AActor*> Ignored;
	FCollisionQueryParams(const char*, bool, const AActor* ignore) { Ignored.push_back(ignore); }
	void AddIgnoredActor(const AActor* a) { Ignored.push_back(a); }
};
struct FHitResult { FVector Location; };
template <typename T> struct TAutoConsoleVariable
{
	T V;
	TAutoConsoleVariable(const char*, T v, const char*) : V(v) {}
	T GetValueOnGameThread() const { return V; }
};
struct UCapsuleComponent
{
	FVector C; float R = 34, H = 88;
	float GetScaledCapsuleRadius() const { return R; }
	float GetScaledCapsuleHalfHeight() const { return H; }
	FVector GetComponentLocation() const { return C; }
};
struct USkeletalMeshComponent
{
	FVector Pelvis;
	const void* GetSkeletalMeshAsset() const { return this; }
	int32 GetBoneIndex(const char*) const { return 0; }
	FVector GetBoneLocation(const char*) const { return Pelvis; }
};
class AActor
{
public:
	FVector Loc, Vel; bool bDying = false; std::string Name = "actor";
	virtual ~AActor() = default;
	struct FName { const std::string* S; const char* operator*() const { return S->c_str(); } };
	FName GetName() const { return { &Name }; }
	FVector GetActorLocation() const { return Loc; }
	FVector GetVelocity() const { return Vel; }
	bool IsActorBeingDestroyed() const { return bDying; }
	void SetActorLocationAndRotation(const FVector& l, const FRotator&) { Loc = l; }
	struct UWorld* GetWorld() const;
};
struct FNameSafe { const char* S; const char* operator*() const { return S; } };
inline FNameSafe GetNameSafe(const AActor* a) { return { a ? a->Name.c_str() : "None" }; }
class ACameraActor : public AActor {};
class APlayerController : public AActor
{
public:
	AActor* View = nullptr; AActor* Pawn = nullptr;
	AActor* GetViewTarget() const { return View; }
	AActor* GetPawn() const { return Pawn; }
	void SetViewTarget(AActor* a) { View = a; }
};
template <typename T> struct TWeakObjectPtr { T* P = nullptr; T* Get() const { return P; } };
class AShieldbreakCharacter;
struct UWorld
{
	std::vector<AShieldbreakCharacter*> Characters;
	bool SweepSingleByChannel(FHitResult& Hit, const FVector& Start, const FVector& End, const FQuat&, ECollisionChannel,
		const FCollisionShape& Shape, const FCollisionQueryParams& Params) const;
};
inline UWorld GWorldStub;
inline UWorld* AActor::GetWorld() const { return &GWorldStub; }
template <typename T> struct TActorIterator
{
	UWorld* W; size_t I = 0;
	explicit TActorIterator(UWorld* w) : W(w) {}
	explicit operator bool() const { return I < W->Characters.size(); }
	TActorIterator& operator++() { ++I; return *this; }
	T* operator*() const { return W->Characters[I]; }
	T* operator->() const { return W->Characters[I]; }
};
enum ELogVerbosity { Warning };
inline int LogShieldbreak = 0;
