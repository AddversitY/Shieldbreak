// Offline model, NOT a UE run. Compiles the three death-camera self-test steps verbatim (steps.inc, helper.inc from
// cut.py) inside a stand-in AShieldbreakSelfTest, drives them with the runner's Tick logic (ShieldbreakSelfTest.cpp
// Tick: Update(Elapsed), timeout -> "<step> finished in time" failure, Begin of the next step) and a scripted world.
// Prints one line per step per scenario per frame rate; run_controls.py judges the lines.
#include "stubs.h"
#include <cstdlib>
#include <cstring>

namespace ShieldbreakSelfTestPrivate
{
	const FVector RangeA(1200.f, 1450.f, 100.f);
	const FVector RangeB(1600.f, 1450.f, 100.f);

	FString Num(float Value)
	{
		return FString::Printf(TEXT("%.2f"), Value);
	}

#include "helper.inc"
}

// What the world does this run. Every substitute view sits exactly where the body's own death camera is, so geometry
// alone can never tell them apart: only view identity can.
enum class EView { Own, Foreign, OtherSoldierDeathCam, Overview, Chase, Controller, AdversarialNull, NoManager, NoController };

struct FScenario
{
	const char* Name;
	EView View = EView::Own;            // view for the whole run after the kill
	bool bDeathCam = true;              // the dead soldier gets a death camera
	bool bDies = true;
	bool bCamFix = true;                // sb.DeathCamClearSoldiers 1 behaviour (else the old path: inside a soldier)
	float CamDist = 297.f;              // settled camera distance from the pelvis
	float WalkerMissX = 0.f;            // walker lane offset from the settled spot
	bool bStanderStuck = false;         // the stander ignores the step's teleport onto the body
	// One-frame substitution: in step SubStep, on the first frame at or after SubAt s since the kill, the view is SubView.
	int32 SubStep = -1;
	float SubAt = 0.f;
	bool bSubAfter = false;             // first frame strictly after SubAt (to land on a "> T" gate frame)
	EView SubView = EView::Foreign;
	int32 Passes = 1;                   // run the three steps this many times; substitution only in pass 1
};

struct FStep
{
	FString Name;
	std::function<void()> Begin;
	std::function<bool(float)> Update;
	float Timeout = 10.f;
};

struct FCheckRecord { std::string What; bool bPassed; std::string Detail; };

class AShieldbreakSelfTest
{
public:
	// World
	UWorld World;
	double Time = 0.0;
	std::vector<std::unique_ptr<UObject>> Pool; // objects are never freed during a run (no address reuse)
	APlayerController* LocalPC = nullptr;
	APlayerCameraManager* Manager = nullptr;
	AShieldbreakCharacter* Other = nullptr; // another dead soldier whose own death camera can take the view
	ACameraActor* ForeignCamera = nullptr;
	std::vector<AShieldbreakCharacter*> Living;

	// Members the steps use (names as in ShieldbreakSelfTest.h)
	TArray<FStep> Steps;
	AShieldbreakCharacter* A = nullptr;
	AShieldbreakCharacter* B = nullptr;
	ACameraActor* ChaseCamera = nullptr;
	ACameraActor* OverviewCamera = nullptr;
	float Mark = -1.f;
	float Value0 = 0.f;
	float Value1 = 0.f;
	int32 Phase = 0;
	std::vector<FCheckRecord> Checks;

	const FScenario* Sc = nullptr;
	bool bStanderIgnores = false;

	template <typename T> T* Make(const char* Name)
	{
		T* Object = new T();
		Object->ObjName = Name;
		Pool.emplace_back(Object);
		return Object;
	}

	const UWorld* GetWorld() const { return &World; }
	float Now() const { return static_cast<float>(Time); }
	void Check(const FString& What, bool bPassed, const FString& Detail) { Checks.push_back({ What.Str, bPassed, Detail.Str }); }
	void TakeShot(const FString&, bool) {}

	void ClearDummies()
	{
		for (AShieldbreakCharacter* Character : Living) { Character->bGarbage = true; }
		Living.clear();
		if (A) { A->bGarbage = true; if (A->DeathCam) { A->DeathCam->bGarbage = true; } }
		A = nullptr;
		B = nullptr;
		Mark = -1.f;
		Value0 = Value1 = 0.f;
		Phase = 0;
	}
	AShieldbreakCharacter* SpawnDummy(const FVector& Where, float, bool bWalker)
	{
		AShieldbreakCharacter* Character = Make<AShieldbreakCharacter>(bWalker ? "Walker" : "Dummy");
		Character->Loc = bWalker ? Where + FVector(Sc->WalkerMissX, 0.f, 0.f) : Where;
		Character->bIgnoreTeleports = !bWalker && bStanderIgnores;
		Living.push_back(Character);
		return Character;
	}
	AShieldbreakCharacter* PossessLocalDummy(const FTransform& Where)
	{
		AShieldbreakCharacter* Character = Make<AShieldbreakCharacter>("LocalDummy");
		Character->Loc = Where.Translation;
		Manager->ViewTarget = Character;
		return Character;
	}
	void Damage(AShieldbreakCharacter* Victim, float, UClass*, AShieldbreakCharacter*)
	{
		if (!Victim || !Sc->bDies) { return; }
		Victim->bAliveFlag = false;
		if (Sc->bDeathCam) { Victim->DeathCam = Make<ACameraActor>("DeathCamera"); }
	}

	void BuildDeathCameraSteps()
	{
#include "steps.inc"
	}

	// The settled death-camera spot, and what the camera does about soldiers near it (fix or old path).
	FVector DeathCameraLocation(const AShieldbreakCharacter* Dead) const
	{
		const FVector Pelvis = Dead->Loc;
		const double Back = std::sqrt(static_cast<double>(Sc->CamDist) * Sc->CamDist - 40.0 * 40.0);
		const FVector Settled = Pelvis + FVector(-Back, 0.f, 40.f);
		const FVector Pivot = Pelvis + FVector(0.f, 0.f, 40.f);
		for (const AShieldbreakCharacter* Soldier : Living)
		{
			if (Soldier->bGarbage || !Soldier->IsAlive()) { continue; }
			const FVector2D Near(Settled - Soldier->Loc);
			const FVector2D AtPivot(Pivot - Soldier->Loc);
			if (Sc->bCamFix && Near.Size() < 34.0 + 10.0 + 30.0)
			{
				return Settled + FVector(0.f, 0.f, 250.f); // lifted clear above the soldier's head
			}
			if (!Sc->bCamFix && AtPivot.Size() < 34.0)
			{
				return Pivot; // old path: every sweep starts inside the stander and stops at the pivot
			}
		}
		return Settled;
	}

	void ApplyView(EView View, const FVector& Eye)
	{
		World.FirstPC = LocalPC;
		LocalPC->PlayerCameraManager = Manager;
		LocalPC->bAdversarialNullView = false;
		LocalPC->Loc = Eye;
		ForeignCamera->Loc = Other->DeathCam->Loc = OverviewCamera->Loc = ChaseCamera->Loc = Eye;
		switch (View)
		{
		case EView::Own: Manager->ViewTarget = A ? A->GetDeathCamera() : nullptr; break;
		case EView::Foreign: Manager->ViewTarget = ForeignCamera; break;
		case EView::OtherSoldierDeathCam: Manager->ViewTarget = Other->DeathCam; break;
		case EView::Overview: Manager->ViewTarget = OverviewCamera; break;
		case EView::Chase: Manager->ViewTarget = ChaseCamera; break;
		case EView::Controller: Manager->ViewTarget = nullptr; break;
		case EView::AdversarialNull: Manager->ViewTarget = nullptr; LocalPC->bAdversarialNullView = true; break;
		case EView::NoManager: LocalPC->PlayerCameraManager = nullptr; break;
		case EView::NoController: World.FirstPC = nullptr; break;
		}
		Manager->CameraLocation = Eye;
	}

	// One frame of world before the self-test's Tick: walkers walk, the death camera moves, the view is applied.
	void WorldTick(float Dt, int32 Step, int32 Pass, bool& bSubUsed)
	{
		for (AShieldbreakCharacter* Soldier : Living)
		{
			if (Soldier->PendingInput.Size() > 0.0)
			{
				Soldier->Loc = Soldier->Loc + Soldier->PendingInput * (600.0 * Dt);
				Soldier->PendingInput = FVector();
			}
		}
		if (!A || A->IsAlive() || Mark < 0.f)
		{
			Manager->ViewTarget = A;
			Manager->CameraLocation = A ? A->Loc + FVector(0.f, 0.f, 60.f) : FVector();
			World.FirstPC = LocalPC;
			LocalPC->PlayerCameraManager = Manager;
			return;
		}
		const FVector Eye = DeathCameraLocation(A);
		if (A->DeathCam) { A->DeathCam->Loc = Eye; }
		EView View = Sc->View;
		const float SinceKill = Now() - Mark;
		if (!bSubUsed && Pass == 0 && Step == Sc->SubStep && (Sc->bSubAfter ? SinceKill > Sc->SubAt : SinceKill >= Sc->SubAt))
		{
			View = Sc->SubView;
			bSubUsed = true;
		}
		ApplyView(View, Eye);
	}

	void Run(const FScenario& Scenario, int32 Fps)
	{
		Sc = &Scenario;
		bStanderIgnores = Scenario.bStanderStuck;
		IConsoleManager::Get().ClearSoldiers.Value = Scenario.bCamFix ? 1 : 0; // reported in the walker detail only
		World.FirstPC = LocalPC = Make<APlayerController>("PlayerController");
		LocalPC->PlayerCameraManager = Manager = Make<APlayerCameraManager>("PlayerCameraManager");
		ForeignCamera = Make<ACameraActor>("CameraActor_Foreign");
		OverviewCamera = Make<ACameraActor>("CameraActor_Overview");
		ChaseCamera = Make<ACameraActor>("CameraActor_Chase");
		Other = Make<AShieldbreakCharacter>("OtherDeadSoldier");
		Other->bAliveFlag = false;
		Other->DeathCam = Make<ACameraActor>("CameraActor_OtherDeathCam");
		BuildDeathCameraSteps();
		const int32 PerPass = Steps.Num();
		for (int32 Pass = 1; Pass < Scenario.Passes; ++Pass)
		{
			for (int32 I = 0; I < PerPass; ++I) { Steps.Add(Steps[I]); }
		}
		const float Dt = 1.f / static_cast<float>(Fps);
		int32 StepIndex = -1;
		float StepStartTime = 0.f;
		bool bSubUsed = false;
		size_t ChecksAtBegin = 0;
		for (int32 Frame = 0; Frame < 100000; ++Frame)
		{
			Time += Dt;
			WorldTick(Dt, StepIndex % (PerPass ? PerPass : 1), PerPass ? StepIndex / PerPass : 0, bSubUsed);
			if (Steps.IsValidIndex(StepIndex))
			{
				FStep& Step = Steps[StepIndex];
				const float Elapsed = Now() - StepStartTime;
				bool bDone = Step.Update ? Step.Update(Elapsed) : true;
				if (!bDone && Elapsed > Step.Timeout)
				{
					Check(Step.Name + TEXT(" finished in time"), false, FString::Printf(TEXT("timed out after %.1f s (phase %d)"), Step.Timeout, Phase));
					bDone = true;
				}
				if (!bDone) { continue; }
				int32 Fails = 0;
				for (size_t C = ChecksAtBegin; C < Checks.size(); ++C) { Fails += Checks[C].bPassed ? 0 : 1; }
				printf("scenario=%s fps=%d pass=%d step=%d name=\"%s\" timeout=%.1f end=%.4f checks=%zu result=%s",
					Scenario.Name, Fps, StepIndex / PerPass, StepIndex % PerPass, *Step.Name, static_cast<double>(Step.Timeout),
					static_cast<double>(Elapsed), Checks.size() - ChecksAtBegin, Fails == 0 && Checks.size() > ChecksAtBegin ? "PASS" : "FAIL");
				for (size_t C = ChecksAtBegin; C < Checks.size(); ++C)
				{
					printf(" | %s [%s] %s", Checks[C].What.c_str(), Checks[C].bPassed ? "ok" : "FAIL", Checks[C].Detail.c_str());
				}
				printf("\n");
			}
			++StepIndex;
			if (!Steps.IsValidIndex(StepIndex)) { return; }
			StepStartTime = Now();
			ChecksAtBegin = Checks.size();
			if (Steps[StepIndex].Begin) { Steps[StepIndex].Begin(); }
		}
		printf("scenario=%s fps=%d RUNAWAY\n", Scenario.Name, Fps);
	}
};

int main()
{
	std::vector<FScenario> All;
	auto Add = [&All](FScenario S) { All.push_back(S); };
	{ FScenario S; S.Name = "valid"; Add(S); }
	{ FScenario S; S.Name = "foreign_same_class"; S.View = EView::Foreign; Add(S); }
	{ FScenario S; S.Name = "other_soldier_death_camera"; S.View = EView::OtherSoldierDeathCam; Add(S); }
	{ FScenario S; S.Name = "overview"; S.View = EView::Overview; Add(S); }
	{ FScenario S; S.Name = "chase"; S.View = EView::Chase; Add(S); }
	{ FScenario S; S.Name = "null_deathcam_controller_view"; S.View = EView::Controller; S.bDeathCam = false; Add(S); }
	{ FScenario S; S.Name = "null_null_adversarial"; S.View = EView::AdversarialNull; S.bDeathCam = false; Add(S); }
	{ FScenario S; S.Name = "null_deathcam_own_slot"; S.View = EView::Own; S.bDeathCam = false; Add(S); }
	{ FScenario S; S.Name = "no_manager"; S.View = EView::NoManager; Add(S); }
	{ FScenario S; S.Name = "no_controller"; S.View = EView::NoController; Add(S); }
	{ FScenario S; S.Name = "sub1_outside_check_frame"; S.SubStep = 0; S.SubAt = 1.6f; S.bSubAfter = true; Add(S); }
	{ FScenario S; S.Name = "sub1_walk_reference_frame"; S.SubStep = 1; S.SubAt = 1.2f; S.bSubAfter = true; Add(S); }
	{ FScenario S; S.Name = "sub1_walk_mid"; S.SubStep = 1; S.SubAt = 2.0f; Add(S); }
	{ FScenario S; S.Name = "sub1_walk_mid_controller"; S.SubStep = 1; S.SubAt = 2.0f; S.SubView = EView::Controller; Add(S); }
	{ FScenario S; S.Name = "sub1_walk_verdict_frame"; S.SubStep = 1; S.SubAt = 2.7f; S.bSubAfter = true; Add(S); }
	{ FScenario S; S.Name = "sub1_stand_first_frame"; S.SubStep = 2; S.SubAt = 1.2f; S.bSubAfter = true; Add(S); }
	{ FScenario S; S.Name = "sub1_stand_mid"; S.SubStep = 2; S.SubAt = 2.0f; Add(S); }
	{ FScenario S; S.Name = "sub1_stand_mid_no_manager"; S.SubStep = 2; S.SubAt = 2.0f; S.SubView = EView::NoManager; Add(S); }
	{ FScenario S; S.Name = "sub1_stand_verdict_frame"; S.SubStep = 2; S.SubAt = 2.7f; S.bSubAfter = true; Add(S); }
	{ FScenario S; S.Name = "repeat_sub1_walk_then_clean"; S.SubStep = 1; S.SubAt = 2.0f; S.Passes = 2; Add(S); }
	{ FScenario S; S.Name = "repeat_sub1_stand_then_clean"; S.SubStep = 2; S.SubAt = 2.0f; S.Passes = 2; Add(S); }
	{ FScenario S; S.Name = "alive_subject"; S.bDies = false; Add(S); }
	{ FScenario S; S.Name = "real_inside_cvar_off"; S.bCamFix = false; Add(S); }
	{ FScenario S; S.Name = "bad_distance_100"; S.CamDist = 100.f; Add(S); }
	{ FScenario S; S.Name = "walker_misses_spot"; S.WalkerMissX = 60.f; Add(S); }
	{ FScenario S; S.Name = "stander_not_over_body"; S.bStanderStuck = true; Add(S); }
	const char* Only = getenv("DV_SCENARIO");
	for (const FScenario& S : All)
	{
		if (Only && std::strcmp(Only, S.Name) != 0) { continue; }
		for (int32 Fps : { 30, 60, 144 })
		{
			AShieldbreakSelfTest Test;
			Test.Run(S, Fps);
		}
	}
	return 0;
}
