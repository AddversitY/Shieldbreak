// Minimal UE stand-ins for compiling the death-camera self-test steps verbatim (offline model, not the engine).
// Semantics copied from UE 5.8 where they decide outcomes:
//   APlayerController::GetViewTarget(): the camera manager's target, or the controller itself when there is none
//   (Engine/Private/PlayerController.cpp:587-592). IsValid(): non-null and not garbage.
#pragma once
#include <cmath>
#include <cstdarg>
#include <cstddef>
#include <cstdio>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

using int32 = int;
#define TEXT(x) x
#define INDEX_NONE (-1)

struct FString
{
	std::string Str;
	FString() = default;
	FString(const char* In) : Str(In ? In : "") {}
	explicit FString(std::string In) : Str(std::move(In)) {}
	const char* operator*() const { return Str.c_str(); }
	FString operator+(const char* Other) const { return FString(Str + Other); }
	__attribute__((format(printf, 1, 2))) static FString Printf(const char* Fmt, ...)
	{
		char Buf[4096];
		va_list Args;
		va_start(Args, Fmt);
		vsnprintf(Buf, sizeof(Buf), Fmt, Args);
		va_end(Args);
		return FString(std::string(Buf));
	}
};

struct FVector
{
	double X = 0, Y = 0, Z = 0;
	FVector() = default;
	FVector(double InX, double InY, double InZ) : X(InX), Y(InY), Z(InZ) {}
	FVector operator+(const FVector& O) const { return FVector(X + O.X, Y + O.Y, Z + O.Z); }
	FVector operator-(const FVector& O) const { return FVector(X - O.X, Y - O.Y, Z - O.Z); }
	FVector operator*(double S) const { return FVector(X * S, Y * S, Z * S); }
	double Size() const { return std::sqrt(X * X + Y * Y + Z * Z); }
	static double Dist(const FVector& P, const FVector& Q) { return (P - Q).Size(); }
	static const FVector ZeroVector;
};
inline const FVector FVector::ZeroVector(0, 0, 0);

struct FVector2D
{
	double X = 0, Y = 0;
	explicit FVector2D(const FVector& V) : X(V.X), Y(V.Y) {}
	FVector2D(double InX, double InY) : X(InX), Y(InY) {}
	double SizeSquared() const { return X * X + Y * Y; }
	double Size() const { return std::sqrt(SizeSquared()); }
};

struct FTransform
{
	FVector Translation;
	explicit FTransform(const FVector& InTranslation) : Translation(InTranslation) {}
	FVector InverseTransformPosition(const FVector& P) const { return P - Translation; } // upright, unscaled capsules
};

struct FMath
{
	template <typename T> static T Min(T P, T Q) { return P < Q ? P : Q; }
	template <typename T> static T Max(T P, T Q) { return P > Q ? P : Q; }
	template <typename T> static T Abs(T P) { return P < 0 ? -P : P; }
};

enum class ETeleportType { None, TeleportPhysics };

struct UObject
{
	std::string ObjName;
	bool bGarbage = false;
	virtual ~UObject() = default;
};
template <typename T> bool IsValid(const T* Object) { return Object && !Object->bGarbage; }
inline FString GetNameSafe(const UObject* Object) { return Object ? FString(Object->ObjName.c_str()) : FString("None"); }

struct AActor : UObject
{
	FVector Loc;
	FVector GetActorLocation() const { return Loc; }
	template <typename T> bool IsA() const { return dynamic_cast<const T*>(this) != nullptr; }
};
struct ACameraActor : AActor {};

struct USkeletalMeshComponent
{
	const AActor* MeshOwner = nullptr;
	int32 GetBoneIndex(const char*) const { return 0; }
	FVector GetBoneLocation(const char*) const { return MeshOwner->Loc; } // pelvis = actor origin in this model
};

struct UCapsuleComponent
{
	const AActor* CapsuleOwner = nullptr;
	FTransform GetComponentTransform() const { return FTransform(CapsuleOwner->Loc); }
	float GetUnscaledCapsuleRadius() const { return 34.f; }
	float GetUnscaledCapsuleHalfHeight() const { return 88.f; }
};

struct AShieldbreakCharacter : AActor
{
	bool bAliveFlag = true;
	bool bIgnoreTeleports = false;
	ACameraActor* DeathCam = nullptr;
	FVector PendingInput;
	USkeletalMeshComponent MeshComp;
	UCapsuleComponent CapsuleComp;
	AShieldbreakCharacter() { MeshComp.MeshOwner = this; CapsuleComp.CapsuleOwner = this; }
	bool IsAlive() const { return bAliveFlag; }
	const USkeletalMeshComponent* GetMesh() const { return &MeshComp; }
	ACameraActor* GetDeathCamera() const { return DeathCam; }
	UCapsuleComponent* GetCapsuleComponent() const { return const_cast<UCapsuleComponent*>(&CapsuleComp); }
	void AddMovementInput(const FVector& Direction, float Scale) { PendingInput = PendingInput + Direction * Scale; }
	void SetActorLocation(const FVector& NewLoc, bool, std::nullptr_t, ETeleportType)
	{
		if (!bIgnoreTeleports) { Loc = NewLoc; }
	}
};

struct APlayerCameraManager : AActor
{
	AActor* ViewTarget = nullptr;
	FVector CameraLocation;
	AActor* GetViewTarget() const { return ViewTarget; }
	FVector GetCameraLocation() const { return CameraLocation; }
};

struct APlayerController : AActor
{
	APlayerCameraManager* PlayerCameraManager = nullptr;
	bool bAdversarialNullView = false; // predicate-level null/null: a view target of nullptr (UE returns the controller)
	AActor* GetViewTarget() const
	{
		if (bAdversarialNullView) { return nullptr; }
		AActor* ManagerTarget = PlayerCameraManager ? PlayerCameraManager->GetViewTarget() : nullptr;
		return ManagerTarget ? ManagerTarget : const_cast<APlayerController*>(this);
	}
};

struct UWorld
{
	APlayerController* FirstPC = nullptr;
	APlayerController* GetFirstPlayerController() const { return FirstPC; }
};

struct UShieldTuningData { float MaxShield = 70.f; float MaxHealth = 45.f; };
template <typename T> const T* GetDefault() { static T Default; return &Default; }
struct UClass;
struct UDamageType_Ballistic { static UClass* StaticClass() { return nullptr; } };

struct IConsoleVariable { int32 Value = 1; int32 GetInt() const { return Value; } };
struct IConsoleManager
{
	IConsoleVariable ClearSoldiers;
	static IConsoleManager& Get() { static IConsoleManager Manager; return Manager; }
	IConsoleVariable* FindConsoleVariable(const char* Name) { return std::string(Name) == "sb.DeathCamClearSoldiers" ? &ClearSoldiers : nullptr; }
};

template <typename T> using TSharedRef = std::shared_ptr<T>;
template <typename T, typename... ArgTypes> std::shared_ptr<T> MakeShared(ArgTypes&&... Args) { return std::make_shared<T>(std::forward<ArgTypes>(Args)...); }

template <typename T> struct TWeakObjectPtr
{
	T* Ptr = nullptr;
	TWeakObjectPtr& operator=(T* In) { Ptr = In; return *this; }
	T* Get() const { return IsValid(Ptr) ? Ptr : nullptr; }
	void Reset() { Ptr = nullptr; }
};

template <typename T> struct TArray
{
	std::vector<T> Items;
	void Add(T Item) { Items.push_back(std::move(Item)); }
	int32 Num() const { return static_cast<int32>(Items.size()); }
	bool IsValidIndex(int32 I) const { return I >= 0 && I < Num(); }
	T& operator[](int32 I) { return Items[static_cast<size_t>(I)]; }
};
