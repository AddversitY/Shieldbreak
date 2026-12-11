// Minimal Unreal stand-ins: just enough API for SolveGripContact to compile unchanged and run offline.
#pragma once
#include <cmath>
#include <cstdint>
#include <vector>
#include <algorithm>
typedef int32_t int32;
#define TEXT(x) x
#define UE_SMALL_NUMBER 1e-8

struct FVector
{
	double X = 0, Y = 0, Z = 0;
	FVector() = default;
	FVector(double InX, double InY, double InZ) : X(InX), Y(InY), Z(InZ) {}
	static const FVector ZeroVector;
	FVector operator+(const FVector& V) const { return { X + V.X, Y + V.Y, Z + V.Z }; }
	FVector operator-(const FVector& V) const { return { X - V.X, Y - V.Y, Z - V.Z }; }
	FVector operator*(double S) const { return { X * S, Y * S, Z * S }; }
	FVector operator/(double S) const { return { X / S, Y / S, Z / S }; }
	double SizeSquared() const { return X * X + Y * Y + Z * Z; }
	double Size() const { return std::sqrt(SizeSquared()); }
	bool IsNearlyZero(double Tol = 1e-4) const { return std::fabs(X) <= Tol && std::fabs(Y) <= Tol && std::fabs(Z) <= Tol; }
	FVector GetSafeNormal() const { const double S = SizeSquared(); return S < 1e-8 ? ZeroVector : *this / std::sqrt(S); }
	static double DotProduct(const FVector& A, const FVector& B) { return A.X * B.X + A.Y * B.Y + A.Z * B.Z; }
	static FVector CrossProduct(const FVector& A, const FVector& B) { return { A.Y * B.Z - A.Z * B.Y, A.Z * B.X - A.X * B.Z, A.X * B.Y - A.Y * B.X }; }
	static double DistSquared(const FVector& A, const FVector& B) { return (A - B).SizeSquared(); }
};
inline const FVector FVector::ZeroVector(0, 0, 0);

struct FQuat
{
	FVector Axis; double Angle = 0;
	FQuat(const FVector& InAxis, double InAngle) : Axis(InAxis.GetSafeNormal()), Angle(InAngle) {}
	FVector RotateVector(const FVector& V) const
	{
		const double C = std::cos(Angle), S = std::sin(Angle);
		return V * C + FVector::CrossProduct(Axis, V) * S + Axis * (FVector::DotProduct(Axis, V) * (1 - C));
	}
};

namespace FMath
{
	template <class T> T Max(T A, T B) { return A > B ? A : B; }
	template <class T> T Min(T A, T B) { return A < B ? A : B; }
	template <class T> T Clamp(T V, T Lo, T Hi) { return V < Lo ? Lo : (V > Hi ? Hi : V); }
	inline int32 CeilToInt(float V) { return (int32)std::ceil(V); }
	inline double DegreesToRadians(double D) { return D * 3.14159265358979323846 / 180.0; }
}

template <int N> struct TInlineAllocator {};
template <class T, class A = void> struct TArray
{
	std::vector<T> Items;
	int32 Num() const { return (int32)Items.size(); }
	void Add(const T& V) { Items.push_back(V); }
	typename std::vector<T>::const_iterator begin() const { return Items.begin(); }
	typename std::vector<T>::const_iterator end() const { return Items.end(); }
};

template <class T> struct TAutoConsoleVariable
{
	T Value;
	TAutoConsoleVariable(const char*, T Default, const char*) : Value(Default) {}
	T GetValueOnGameThread() const { return Value; }
};

struct UPrimitiveComponent {};      // the gun: triangles live in the harness
struct USkeletalMeshComponent {};   // the hand: joints live in the harness
