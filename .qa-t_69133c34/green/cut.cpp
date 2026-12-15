// Curb-height witness harness (t_3f5978c8). Generated into a .cpp by verify.py, which pastes two blocks cut VERBATIM
// from a ShieldbreakSelfTest.cpp: the step runner from AShieldbreakSelfTest::Tick, and the whole 40 cm curb step block
// from BuildFeelSteps (the FCurbSlide struct, Begin, Update, the four checks, timeout 8 and MinChecks 4).
// Everything else here is a stub. The pawn's per-frame position, gap, speed and slide/fall state come from a scenario
// file (replayed from recorded Unreal reports, or modified copies of them): this is a MODEL of the world around the
// real fixture code, not Unreal and not gameplay.
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <memory>
#include <string>
#include <vector>

typedef int32_t int32;
typedef uint64_t uint64;
#define TEXT(x) x
#define UE_LOG(...) ((void)0)
#define SCENE_QUERY_STAT(x) 0

struct FString
{
	std::string S;
	FString() {}
	FString(const char* In) : S(In) {}
	const char* operator*() const { return S.c_str(); }
	FString operator+(const char* Rhs) const { FString Out; Out.S = S + Rhs; return Out; }
	bool IsEmpty() const { return S.empty(); }
	bool Contains(const char* Sub) const { return S.find(Sub) != std::string::npos; }
	static FString Printf(const char* Fmt, ...)
	{
		char Buf[2048];
		va_list Args; va_start(Args, Fmt); vsnprintf(Buf, sizeof(Buf), Fmt, Args); va_end(Args);
		return FString(Buf);
	}
};
template <typename T> struct TArray
{
	std::vector<T> V;
	bool IsValidIndex(int32 I) const { return I >= 0 && I < static_cast<int32>(V.size()); }
	T& operator[](int32 I) { return V[static_cast<size_t>(I)]; }
	void Add(const T& Item) { V.push_back(Item); }
	int32 Num() const { return static_cast<int32>(V.size()); }
};
template <typename T> using TSharedRef = std::shared_ptr<T>;
template <typename T> std::shared_ptr<T> MakeShared() { return std::make_shared<T>(); }
struct FMath
{
	template <typename T> static T Max(T A, T B) { return A > B ? A : B; }
	template <typename T> static T Abs(T A) { return A < 0 ? -A : A; }
};
struct FVector
{
	double X = 0, Y = 0, Z = 0;
	FVector() {}
	FVector(double InX, double InY, double InZ) : X(InX), Y(InY), Z(InZ) {}
	double Size2D() const { return std::sqrt(X * X + Y * Y); }
	static const FVector ForwardVector;
};
const FVector FVector::ForwardVector = { 1, 0, 0 };
struct FQuat {};
static uint64 GFrameCounter = 0;
static FString Num(float Value) { return FString::Printf(TEXT("%.2f"), Value); }

// ---- world stubs: one pawn whose state the scenario sets before every frame
struct FFrame { float Dt = 0, XRel = 0, Gap = 0, Speed = 0; int32 Sliding = 0, Falling = 0, Entries = 0, Scrapes = 0; };
struct FScenario
{
	std::string Name;
	int32 NullBlock = 0, NullPawn = 0, StallHitch = 0; float Reach = 0.f, ApproachGap = 40.09f; double T0 = 10.0, Y = 0.0; int Mode = 0;
	std::vector<FFrame> Frames;
};
struct FPawnState { double X = 0, Y = 0, Z = 0; float Speed = 0; int32 Sliding = 0, Falling = 0, Entries = 0, Scrapes = 0; };
static FPawnState GPawn;
static float GDt = 1.f / 60.f;
static float GReach = 47.4f;
static const float GRadius = 40.f, GHalf = 50.f;

struct AActor { std::string N = "Curb"; bool Live = true; FString GetName() const { return FString(N.c_str()); } };
template<class T> struct TWeakObjectPtr {
    T* Ptr=nullptr;
    TWeakObjectPtr& operator=(T* P) { Ptr=P; return *this; }
    T* Get() const { return Ptr && Ptr->Live ? Ptr : nullptr; }
    bool IsValid() const { return Get()!=nullptr; }
};
struct FHitResult {
    AActor* Actor=nullptr;
    FVector ImpactPoint;
    AActor* GetActor() const { return Actor; }
};
struct FFindFloorResult {
    bool Blocking=false, Walkable=false;
    FHitResult HitResult;
    bool IsWalkableFloor() const { return Blocking && Walkable; }
};
static AActor Other, *Spawned=nullptr;
static FVector CurbCenter, CurbSize;
static int Mode=0, Queries=0, FreshCurb=0, OtherHits=0, LateQueries=0, PrePressQueries=0;
static size_t Sample=0;
static bool Replayed=false, WasClear=false;
struct UShieldbreakMovementComponent
{
	FFindFloorResult CurrentFloor;
    void FindFloor(const FVector& Pos, FFindFloorResult& R, bool CanUseCache) const {
        ++Queries;
        PrePressQueries += !Replayed;
        LateQueries += WasClear;
        if (CanUseCache) { R=CurrentFloor; return; }
        R={};
        const bool xTop=std::abs(Pos.X-CurbCenter.X)<CurbSize.X/2;
        const double bottom=Pos.Z-GHalf-CurbCenter.Z;
        const bool elevated=std::isfinite(bottom) && bottom >= 37 && bottom <= 43.2;
        if (!xTop || !elevated || GPawn.Falling || Mode==4 || (Mode==10 && Replayed) || (Mode==9 && !WasClear)) return;
        const bool lane=std::abs(Pos.Y-CurbCenter.Y)<CurbSize.Y/2;
        const bool shelf=std::abs(Pos.Y-300)<40;
        if (!lane && !shelf) return;
        R.Blocking=Mode!=5; R.Walkable=Mode!=6;
        R.HitResult.Actor=(shelf || Mode==1 || Mode==3 || (Mode==8 && Sample!=4)) ? &Other : Spawned;
        if (Mode==11) R.HitResult.Actor=nullptr;
        R.HitResult.ImpactPoint={Pos.X, Pos.Y, CurbCenter.Z+(Mode==7 ? 36.5 : (Mode==12 ? std::nan("") : CurbSize.Z))};
        if (R.IsWalkableFloor() && R.HitResult.Actor==&Other) ++OtherHits;
        if (R.IsWalkableFloor() && R.HitResult.Actor && R.HitResult.Actor==Spawned && R.HitResult.Actor->Live) ++FreshCurb;
    }
    float SprintSpeed = 1000.f;
	int32 SlideEntryCount = 0;
	bool IsSliding() const { return GPawn.Sliding != 0; }
	bool IsFalling() const { return GPawn.Falling != 0; }
	float GetSlideFloorReach() const { return GReach; }
};
struct UShieldbreakCharacterAudio { int32 GetSlideSoundCount() const { return GPawn.Scrapes; } };
struct UCapsuleComponent
{
	float GetScaledCapsuleRadius() const { return GRadius; }
	float GetScaledCapsuleHalfHeight() const { return GHalf; }
	FQuat GetComponentQuat() const { return FQuat(); }
};
struct AShieldbreakCharacter
{
	UShieldbreakMovementComponent MoveObj; UShieldbreakCharacterAudio AudioObj; UCapsuleComponent CapsuleObj;
	int32 Presses = 0, Stops = 0;
	UShieldbreakMovementComponent* GetShieldbreakMovement() { MoveObj.SlideEntryCount = GPawn.Entries; return &MoveObj; }
	template <typename T> T* FindComponentByClass() { return &AudioObj; }
	UCapsuleComponent* GetCapsuleComponent() { return &CapsuleObj; }
	FVector GetVelocity() const { return FVector(GPawn.Speed, 0, 0); }
	FVector GetActorLocation() const { return FVector(GPawn.X, GPawn.Y, GPawn.Z); }
	void AddMovementInput(const FVector&, float) {}
	void SetSprinting(bool) {}
	void StartCrouchOrSlide() { ++Presses; }
	void StopCrouchOrSlide() { ++Stops; }
};
struct FOverlapResult { AActor* GetActor() const { return nullptr; } };
struct FCollisionShape { static FCollisionShape MakeCapsule(float, float) { return FCollisionShape(); } };
struct FCollisionQueryParams { FCollisionQueryParams(int, bool, const void*) {} };
enum { ECC_Pawn = 2 };
struct UWorldStub
{
	float GetDeltaSeconds() const { return GDt; }
	bool OverlapMultiByChannel(TArray<FOverlapResult>&, const FVector&, const FQuat&, int, const FCollisionShape&, const FCollisionQueryParams&) const { return false; }
};

struct FHarness
{
	struct FStep { FString Name; std::function<void()> Begin; std::function<bool(float)> Update; float Timeout = 10.f; int32 MinChecks = 0; };
	TArray<FStep> Steps;
	int32 StepIndex = -1;
	float StepStartTime = 0.f;
	int32 StepChecksAtStart = 0;
	bool bFinished = false;
	TArray<FString> Lines;
	int32 Passed = 0, Failed = 0, Phase = 0;
	float Mark = -1.f;
	double WorldTime = 0.0;
	FVector RunwayStart = FVector(0, 0, 0);
	AShieldbreakCharacter PawnObj;
	AShieldbreakCharacter* A = nullptr;
	AActor BlockObj;
	int32 NullBlock = 0, NullPawn = 0, BlocksSpawned = 0;
	UWorldStub WorldObj;

	UWorldStub* GetWorld() { return &WorldObj; }
	float Now() const { return static_cast<float>(WorldTime); }
	void Finish() { bFinished = true; }
	void ClearDummies() {}
	float FloorZ(const FVector&) const { return 0.f; }
	AActor* SpawnTestBlock(const FVector& C, const FVector& S) { ++BlocksSpawned; CurbCenter=C; CurbSize=S; return Spawned=NullBlock ? nullptr : &BlockObj; }
	AShieldbreakCharacter* SpawnDummy(const FVector&, float, bool) { return NullPawn ? nullptr : &PawnObj; }
	void Check(const FString& What, bool bPassed, const FString& Detail = FString())
	{
		Lines.Add(FString::Printf("%s  %s%s%s", bPassed ? "PASS" : "FAIL", *What, Detail.S.empty() ? "" : "  -- ", *Detail));
		(bPassed ? Passed : Failed)++;
	}

	void BuildCurb()
	{
	{
		struct FCurbSlide
		{
			int32 Phase = 0; float Mark = 0.f; uint64 PressFrame = 0; uint64 ClearFrame = 0;
			int32 EntryFrames = -1, ScrapeFrames = -1, LandFrames = -1, Entries0 = 0, Scrapes0 = 0;
			int32 FallFrames = 0, PenFrames = 0, Frames = 0; float SumDt = 0.f; FString PenWith;
			float ClearAt = -1.f, LandedX = -1.f, SpeedEdge = 0.f, SpeedAfter = -1.f, MaxSpeedAfter = 0.f;
			bool bCurb = false; int32 TopFrames = 0; TWeakObjectPtr<AActor> Curb;
		};
		TSharedRef<FCurbSlide> S = MakeShared<FCurbSlide>();
		Steps.Add({ TEXT("One crouch is one slide over a 40 cm curb"),
			[this, S]()
			{
				ClearDummies();
				*S = FCurbSlide();
				const float Floor = FloorZ(RunwayStart);
				// A 40 cm platform from 3 m to 10 m ahead; the runner walks up onto it (the walk climbs 45 cm), slides along it
				// and off its far edge.
				S->Curb = SpawnTestBlock(FVector(RunwayStart.X + 650.f, RunwayStart.Y, Floor), FVector(700.f, 400.f, 40.f));
				S->bCurb = S->Curb.IsValid();
				A = SpawnDummy(RunwayStart, 0.f, true);
			},
			[this, S](float Elapsed)
			{
				UShieldbreakMovementComponent* Move = A ? A->GetShieldbreakMovement() : nullptr;
				const UShieldbreakCharacterAudio* Audio = A ? A->FindComponentByClass<UShieldbreakCharacterAudio>() : nullptr;
				const UCapsuleComponent* Capsule = A ? A->GetCapsuleComponent() : nullptr;
				if (!Move || !Audio || !Capsule) { Check(TEXT("Curb slide test has a moving pawn with audio"), false); return true; }
				if (!S->bCurb) { Check(TEXT("Curb slide test spawned its 40 cm curb"), false, TEXT("SpawnTestBlock returned null")); return true; }
				const float Floor = FloorZ(RunwayStart);
				const float Edge = RunwayStart.X + 1000.f;
				const float Speed = static_cast<float>(A->GetVelocity().Size2D());
				const FVector Loc = A->GetActorLocation();
				const float X = static_cast<float>(Loc.X);
				const float Radius = Capsule->GetScaledCapsuleRadius();
				const float HalfHeight = Capsule->GetScaledCapsuleHalfHeight();
				const float Gap = static_cast<float>(Loc.Z) - HalfHeight - Floor;
				const float Clear = Edge + Radius + 2.f;
				if (Elapsed > 0.4f) { A->AddMovementInput(FVector::ForwardVector, 1.f); }
				// Phase 0 waits; it never ends the step. Begin's asset loads hitch 1.6-2.8 s, which the world clamps to
				// MaxUndilatedFrameTime 0.4 s, so the first update sees Elapsed ~0.4 and "> 0.4" is a rounding coin toss.
				// f48c304 returned true here (no press, no checks: a false green); now the step goes on to the next frame.
				if (S->Phase == 0)
				{
					if (Elapsed > 0.4f) { A->SetSprinting(true); S->Phase = 1; }
					return false;
				}
				if (S->Phase == 1)
				{
					if ((Speed >= Move->SprintSpeed - 30.f && X > RunwayStart.X + 360.f) || Elapsed > 4.f)
					{
						// The press: everything below is counted from this frame.
						S->Entries0 = Move->SlideEntryCount;
						S->Scrapes0 = Audio->GetSlideSoundCount();
						S->PressFrame = GFrameCounter;
						A->StartCrouchOrSlide();
						S->Mark = Now();
						S->Phase = 2;
					}
					return false;
				}
				if (S->Phase != 2)
				{
					Check(TEXT("Curb slide test reaches the crouch press"), false, FString::Printf(TEXT("unexpected phase %d"), S->Phase));
					return true;
				}

				const int32 SincePress = static_cast<int32>(GFrameCounter - S->PressFrame);
				++S->Frames;
				S->SumDt += GetWorld()->GetDeltaSeconds();
				if (S->EntryFrames < 0 && Move->IsSliding()) { S->EntryFrames = SincePress; }
				if (S->ScrapeFrames < 0 && Audio->GetSlideSoundCount() > S->Scrapes0) { S->ScrapeFrames = SincePress; }
				if (Move->IsFalling()) { ++S->FallFrames; }
				// Penetration: a capsule 1 cm smaller all round touches nothing unless the real one is over 1 cm into something.
				{
					TArray<FOverlapResult> Overlaps;
					FCollisionQueryParams Query(SCENE_QUERY_STAT(ShieldbreakCurbSlidePen), false, A);
					if (GetWorld()->OverlapMultiByChannel(Overlaps, Loc, Capsule->GetComponentQuat(), ECC_Pawn,
						FCollisionShape::MakeCapsule(Radius - 1.f, HalfHeight - 1.f), Query))
					{
						++S->PenFrames;
						if (S->PenWith.IsEmpty() && Overlaps.Num() > 0 && Overlaps[0].GetActor()) { S->PenWith = Overlaps[0].GetActor()->GetName(); }
					}
				}
				// Traversal witness: a supported frame on the 40 cm top (whole capsule past the curb's front, centre short of
				// its edge), after the press and before clearing. Any one frame on the 7 m top will do, so a low frame rate
				// needs no sample in the few cm by the edge. A null, missing, flat or wrong-height curb never counts.
				// The support must be the spawned curb itself: a fresh floor query this frame (not the cached CurrentFloor)
				// must find a walkable blocking hit on that actor's 40 cm top. Another 40 cm surface, beside the curb or in
				// its place in the same lane, at the same height and X, never counts.
				if (S->ClearAt < 0.f && X > RunwayStart.X + 300.f + Radius && X < Edge && FMath::Abs(Gap - 40.f) <= 3.f && !Move->IsFalling())
				{
					const AActor* CurbActor = S->Curb.Get();
					FFindFloorResult Support;
					Move->FindFloor(Loc, Support, false);
					if (CurbActor && Support.IsWalkableFloor() && Support.HitResult.GetActor() == CurbActor
						&& FMath::Abs(static_cast<float>(Support.HitResult.ImpactPoint.Z) - Floor - 40.f) <= 3.f)
					{
						++S->TopFrames;
					}
				}
				if (X < Edge - 40.f) { S->SpeedEdge = Speed; }
				if (X > Edge - 20.f && X < Clear + 400.f)
				{
					Lines.Add(FString::Printf(TEXT("INFO  curb slide: frame %d, dt %s ms, x %s past the edge, gap %s cm, %s uu/s, sliding %d, falling %d"),
						SincePress, *Num(GetWorld()->GetDeltaSeconds() * 1000.f), *Num(X - Edge), *Num(Gap), *Num(Speed),
						Move->IsSliding() ? 1 : 0, Move->IsFalling() ? 1 : 0));
				}
				if (X >= Clear)
				{
					if (S->ClearAt < 0.f) { S->ClearAt = Now(); S->ClearFrame = GFrameCounter; }
					S->MaxSpeedAfter = FMath::Max(S->MaxSpeedAfter, Speed);
					if (S->LandFrames < 0 && Gap <= 3.f) { S->LandFrames = static_cast<int32>(GFrameCounter - S->ClearFrame); S->LandedX = X - Clear; }
					if (S->SpeedAfter < 0.f && Now() - S->ClearAt >= 0.1f) { S->SpeedAfter = Speed; }
				}
				if ((S->SpeedAfter >= 0.f && S->LandFrames >= 0) || (S->ClearAt > 0.f && Now() - S->ClearAt > 0.6f) || Now() - S->Mark > 2.5f)
				{
					const int32 Entries = Move->SlideEntryCount - S->Entries0;
					const int32 Scrapes = Audio->GetSlideSoundCount() - S->Scrapes0;
					const float Fps = S->SumDt > 0.f ? S->Frames / S->SumDt : 0.f;
					Lines.Add(FString::Printf(TEXT("INFO  curb slide summary: %.1f FPS over %d frames, reach %s cm, entry after %d frames, scrape after %d, ")
						TEXT("%d starts, %d scrapes, %d falling frames, %d penetrating frames%s, landed %d frames / %s cm past clearing, top speed after %s"),
						Fps, S->Frames, *Num(Move->GetSlideFloorReach()), S->EntryFrames, S->ScrapeFrames, Entries, Scrapes, S->FallFrames,
						S->PenFrames, S->PenWith.IsEmpty() ? TEXT("") : *FString::Printf(TEXT(" (%s)"), *S->PenWith), S->LandFrames, *Num(S->LandedX), *Num(S->MaxSpeedAfter)));
					// Only reported when it fails, so a valid run still records exactly the four checks below (MinChecks 4).
					if (S->TopFrames <= 0)
					{
						Check(TEXT("Curb slide test crossed the 40 cm curb top before clearing its edge"), false,
							TEXT("no frame after the press stood 37-43 cm up between the curb's front and edge on a fresh walkable floor hit on the spawned curb's top"));
					}
					Check(TEXT("A crouch at sprint speed starts the slide within one frame"), S->EntryFrames >= 0 && S->EntryFrames <= 1,
						FString::Printf(TEXT("slide after %d frames, scrape after %d (-1 = never)"), S->EntryFrames, S->ScrapeFrames));
					Check(TEXT("One crouch over a 40 cm curb is one slide: one start, one scrape, never airborne"),
						Entries == 1 && Scrapes == 1 && S->FallFrames == 0,
						FString::Printf(TEXT("%d starts, %d scrapes, %d falling frames, top speed after the edge %s (at the edge %s)"),
							Entries, Scrapes, S->FallFrames, *Num(S->MaxSpeedAfter), *Num(S->SpeedEdge)));
					Check(TEXT("...down on the lower floor within a frame of clearing the edge, still sliding, keeping its speed"),
						S->LandFrames >= 0 && S->LandFrames <= 1 && Move->IsSliding() && S->SpeedAfter > S->SpeedEdge * 0.8f,
						FString::Printf(TEXT("landed %d frames / %s cm after clearing (-1 = never); sliding=%d, %s uu/s 0.1 s after, %s at the edge"),
							S->LandFrames, *Num(S->LandedX), Move->IsSliding() ? 1 : 0, *Num(S->SpeedAfter), *Num(S->SpeedEdge)));
					Check(TEXT("...and the capsule never sinks into the curb or floor"), S->PenFrames == 0,
						FString::Printf(TEXT("%d of %d frames overlapped by more than 1 cm%s"), S->PenFrames, S->Frames,
							S->PenWith.IsEmpty() ? TEXT("") : *FString::Printf(TEXT(" (%s)"), *S->PenWith)));
					A->StopCrouchOrSlide();
					A->SetSprinting(false);
					return true;
				}
				return false;
			}, 8.f, 4 });
	}

	}
	void Tick()
	{
	if (StepIndex >= 0 && Steps.IsValidIndex(StepIndex))
	{
		FStep& Step = Steps[StepIndex];
		const float Elapsed = Now() - StepStartTime;
		bool bDone = false;
		if (Step.Update)
		{
			bDone = Step.Update(Elapsed);
		}
		else
		{
			bDone = true;
		}
		bool bTimedOut = false;
		if (!bDone && Elapsed > Step.Timeout)
		{
			Check(Step.Name + TEXT(" finished in time"), false, FString::Printf(TEXT("timed out after %.1f s (phase %d)"), Step.Timeout, Phase));
			bDone = true;
			bTimedOut = true;
		}
		if (!bDone)
		{
			return;
		}
		// Fail closed: a step that ends before its checks ran (an early return true, a timeout) must not read as green.
		// The timeout FAIL above is not one of the step's checks, so a timed-out step fails this too.
		const int32 ChecksRun = Passed + Failed - StepChecksAtStart - (bTimedOut ? 1 : 0);
		if (Step.MinChecks > 0 && ChecksRun < Step.MinChecks)
		{
			Check(Step.Name + TEXT(" ran all its checks"), false,
				FString::Printf(TEXT("%d of %d checks ran before the step ended after %.2f s"), ChecksRun, Step.MinChecks, Elapsed));
		}
	}

	++StepIndex;
	if (!Steps.IsValidIndex(StepIndex))
	{
		Finish();
		return;
	}

	Lines.Add(FString::Printf(TEXT("-- %s"), *Steps[StepIndex].Name));
	UE_LOG(LogShieldbreak, Log, TEXT("SelfTest: step %s"), *Steps[StepIndex].Name);
	StepStartTime = Now();
	StepChecksAtStart = Passed + Failed;
	if (Steps[StepIndex].Begin)
	{
		Steps[StepIndex].Begin();
	}
	}
};

static bool ReadScenarios(const char* Path, std::vector<FScenario>& Out)
{
	FILE* F = std::fopen(Path, "r");
	if (!F) { return false; }
	char Buf[512];
	while (std::fgets(Buf, sizeof(Buf), F))
	{
		char Name[256];
		if (std::sscanf(Buf, "scenario %255s", Name) == 1) { Out.push_back(FScenario()); Out.back().Name = Name; continue; }
		if (Out.empty()) { continue; }
		FScenario& Sc = Out.back();
		int32 IV; float FV;
		if (std::sscanf(Buf, "nullblock %d", &IV) == 1) { Sc.NullBlock = IV; continue; }
		if (std::sscanf(Buf, "nullpawn %d", &IV) == 1) { Sc.NullPawn = IV; continue; }
		if (std::sscanf(Buf, "stallhitch %d", &IV) == 1) { Sc.StallHitch = IV; continue; }
		if (std::sscanf(Buf, "reach %f", &FV) == 1) { Sc.Reach = FV; continue; }
		if (std::sscanf(Buf, "approachgap %f", &FV) == 1) { Sc.ApproachGap = FV; continue; }
		double DV;
		if (std::sscanf(Buf, "t0 %lf", &DV) == 1) { Sc.T0 = DV; continue; }
		if (std::sscanf(Buf, "y %lf", &DV) == 1) { Sc.Y = DV; continue; }
	if (std::sscanf(Buf, "mode %d", &IV) == 1) { Sc.Mode = IV; continue; }
	FFrame Fr;
		char GapTok[64];
		if (std::sscanf(Buf, "f %f %f %63s %f %d %d %d %d", &Fr.Dt, &Fr.XRel, GapTok, &Fr.Speed, &Fr.Sliding, &Fr.Falling, &Fr.Entries, &Fr.Scrapes) == 8)
		{
			Fr.Gap = std::strcmp(GapTok, "nan") == 0 ? std::nanf("") : static_cast<float>(std::atof(GapTok));
			Sc.Frames.push_back(Fr);
		}
	}
	std::fclose(F);
	return true;
}

// One scenario: tick the runner like the engine. Before the press the pawn waits, then stands sprinting on the curb
// top 361 cm along the runway (the press condition), unless StallHitch: then it never reaches sprint speed and one
// 9 s frame (a hitch) carries Elapsed past the 8 s timeout. After the press, the recorded/modified frames play in
// order; once they run out the last frame repeats (time still advancing) until the step ends.
static void RunScenario(const FScenario& Sc)
{
	FHarness H;
	H.NullBlock = Sc.NullBlock; H.NullPawn = Sc.NullPawn;
	GReach = Sc.Reach;
	GPawn = FPawnState();
    GPawn.Y = Sc.Y; Mode=Sc.Mode; Other.N="Curb"; Spawned=nullptr;
    Queries=FreshCurb=OtherHits=LateQueries=PrePressQueries=0; Replayed=WasClear=false; Sample=0;
	GPawn.Z = GHalf + 0.09f;
	H.BuildCurb();
	// World clock origin: "Now() - ClearAt >= 0.1f" (3 frames at 30 FPS, 12 at 120) is a float-rounding toss that
	// depends on the absolute world time, which the reports do not record, so replays run at several origins.
	H.WorldTime = Sc.T0;
	const float Dt0 = Sc.Frames.empty() ? 1.f / 60.f : Sc.Frames[0].Dt;
	size_t Next = 0; bool bPressed = false; int32 Hitched = 0;
	for (int32 Frame = 0; Frame < 20000 && !H.bFinished; ++Frame)
	{
		float Dt = Dt0;
		if (bPressed)
		{
			Replayed=true; Sample=Next;
            if (Mode==13 && Spawned) Spawned->Live=false;
            const FFrame& Fr = Sc.Frames.empty() ? FFrame() : Sc.Frames[Next < Sc.Frames.size() ? Next : Sc.Frames.size() - 1];
			if (!Sc.Frames.empty()) { Dt = Fr.Dt; }
			GPawn.X = H.RunwayStart.X + 1000.0 + Fr.XRel;
			GPawn.Z = Fr.Gap + GHalf;
			GPawn.Speed = Fr.Speed; GPawn.Sliding = Fr.Sliding; GPawn.Falling = Fr.Falling;
			GPawn.Entries = Fr.Entries; GPawn.Scrapes = Fr.Scrapes;
			auto& Cached=H.PawnObj.MoveObj.CurrentFloor;
            Cached.Blocking=Cached.Walkable=true;
            Cached.HitResult.Actor=Mode==2 ? &Other : Spawned;
            Cached.HitResult.ImpactPoint={GPawn.X,GPawn.Y,40.0};
            ++Next;
		}
		else if (H.StepIndex >= 0 && H.Now() - H.StepStartTime > (Sc.StallHitch ? 0.3f : 0.5f))
		{
			if (Sc.StallHitch) { GPawn.Speed = 100.f; GPawn.X = H.RunwayStart.X + 50.0; if (!Hitched) { Dt = 9.f; Hitched = 1; } }
			else { GPawn.Speed = 1000.f; GPawn.X = H.RunwayStart.X + 361.0; GPawn.Z = Sc.ApproachGap + GHalf; }
		}
		GDt = Dt;
		if (Frame > 0) { H.WorldTime += static_cast<double>(Dt); }
		++GFrameCounter;
		H.Tick();
        if (Replayed && GPawn.X>=1042.0) WasClear=true;
		if (!bPressed && H.PawnObj.Presses > 0) { bPressed = true; }
	}
	std::printf("== %s presses=%d blocks=%d replayed=%zu of %zu finished=%d passed=%d failed=%d\n", Sc.Name.c_str(),
		H.PawnObj.Presses, H.BlocksSpawned, Next, Sc.Frames.size(), H.bFinished ? 1 : 0, H.Passed, H.Failed);
	std::printf("   MODEL queries=%d curb=%d other=%d prepress=%d afterclear=%d\n", Queries, FreshCurb, OtherHits, PrePressQueries, LateQueries);
    for (FString& L : H.Lines.V) { std::printf("   %s\n", *L); }
}

int main(int Argc, char** Argv)
{
	if (Argc < 2) { std::fprintf(stderr, "usage: harness scenarios.txt\n"); return 2; }
	std::vector<FScenario> All;
	if (!ReadScenarios(Argv[1], All) || All.empty()) { std::fprintf(stderr, "no scenarios\n"); return 2; }
	for (const FScenario& Sc : All) { RunScenario(Sc); }
	return 0;
}
