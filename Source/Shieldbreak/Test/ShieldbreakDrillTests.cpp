// -SBSelfTest -SBDrills: the guided practice drill suite, on Keel. The world starts as a normal Slayer match, so the
// checks that need one (drill resets must do nothing) run first; then the suite begins a drill session and plays First
// Steps for real, with a pawn owned by the local player and driven along a scripted route.
// Report: Saved/Logs/SelfTest-Drills.txt. The check names are the ones in the drills spec.

#include "Test/ShieldbreakSelfTest.h"

#include "Shieldbreak.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/HitResult.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/ShieldbreakArena.h"
#include "Game/ShieldbreakGameMode.h"
#include "Game/ShieldbreakGameState.h"
#include "GameFramework/PlayerController.h"
#include "Input/Events.h"
#include "InputCoreTypes.h"
#include "Layout/Children.h"
#include "Layout/Geometry.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Player/ShieldbreakCharacter.h"
#include "Player/ShieldbreakInputSet.h"
#include "Player/ShieldbreakMovementComponent.h"
#include "Player/ShieldbreakPlayerController.h"
#include "Practice/ShieldbreakDrillCatalog.h"
#include "Practice/ShieldbreakDrillDirector.h"
#include "Practice/ShieldbreakDrillProgress.h"
#include "Practice/ShieldbreakDrillTarget.h"
#include "Shield/ShieldHealthComponent.h"
#include "UI/SShieldbreakMainMenu.h"
#include "UI/ShieldbreakMenu.h"
#include "Weapons/ShieldbreakDamageTypes.h"
#include "Weapons/ShieldbreakWeapon.h"
#include "Weapons/ShieldbreakWeaponClasses.h"
#include "Widgets/Text/STextBlock.h"

/** Opens the menu's pages and reads back the buttons a player would see. */
struct FShieldbreakDrillMenuTest
{
	struct FButton
	{
		FString Label;
		bool bEnabled = false;
	};

	explicit FShieldbreakDrillMenuTest(AShieldbreakPlayerController* PC)
		: Menu(SNew(SShieldbreakMainMenu).Controller(TWeakObjectPtr<AShieldbreakPlayerController>(PC)).InMatch(false))
	{
	}

	void OpenHome() { Menu->Home(); }
	void OpenPlay() { Menu->Play(); }
	void OpenBrowser(int32 Intent) { Menu->Multiplayer(Intent); }
	void OpenDrills() { Menu->Drills(); }
	void ShowForShot() { GEngine->GameViewport->AddViewportWidgetContent(Menu, 100); }
	void HideAfterShot() { GEngine->GameViewport->RemoveViewportWidgetContent(Menu); }
	int32 GetPage() const { return Menu->Page; }
	void PressEscape()
	{
		Menu->OnKeyDown(FGeometry(), FKeyEvent(EKeys::Escape, FModifierKeysState(), 0, false, 0, 0));
	}

	TArray<FButton> GetButtons() const
	{
		TArray<FButton> Buttons;
		CollectButtons(Menu, Buttons);
		return Buttons;
	}
	TArray<FString> GetLabels() const
	{
		TArray<FString> Labels;
		for (const FButton& Button : GetButtons())
		{
			Labels.Add(Button.Label);
		}
		return Labels;
	}

private:
	static FString FindFirstText(const TSharedRef<SWidget>& Widget)
	{
		if (Widget->GetType() == FName(TEXT("STextBlock")))
		{
			return StaticCastSharedRef<STextBlock>(Widget)->GetText().ToString();
		}
		FChildren* Children = Widget->GetChildren();
		for (int32 Index = 0; Children && Index < Children->Num(); ++Index)
		{
			const FString Found = FindFirstText(Children->GetChildAt(Index));
			if (!Found.IsEmpty())
			{
				return Found;
			}
		}
		return FString();
	}

	static void CollectButtons(const TSharedRef<SWidget>& Widget, TArray<FButton>& OutButtons)
	{
		if (Widget->GetType() == FName(TEXT("SButton")))
		{
			FButton& Button = OutButtons.AddDefaulted_GetRef();
			Button.Label = FindFirstText(Widget);
			Button.bEnabled = Widget->IsEnabled();
			return;
		}
		FChildren* Children = Widget->GetChildren();
		for (int32 Index = 0; Children && Index < Children->Num(); ++Index)
		{
			CollectButtons(Children->GetChildAt(Index), OutButtons);
		}
	}

	TSharedRef<SShieldbreakMainMenu> Menu;
};

namespace ShieldbreakDrillTestsPrivate
{
	const TCHAR* const FirstStepsGates[] = { TEXT("D01.Gate1"), TEXT("D01.Gate2"), TEXT("D01.Gate3"), TEXT("D01.Gate4") };

	/** A walkable line through First Steps, on the -X half: start, gate 1, back and up the ramp to gate 2, down, onto the block, the last gate. */
	struct FRoutePoint
	{
		float X;
		float Y;
		/** The slow run waits here before it goes for the next gate. */
		bool bWaitBefore;
	};
	const FRoutePoint FirstStepsRoute[] =
	{
		{ -4650.f, 1750.f, false },
		{ -4080.f, 1600.f, true },
		{ -4040.f, 1300.f, true },
		{ -4450.f, 1250.f, false },
		{ -4930.f, 1250.f, false },
		{ -4450.f, 1250.f, true },
		{ -4040.f, 1280.f, false },
		{ -4040.f, 1650.f, false },
		{ -3800.f, 1650.f, false },
		{ -3560.f, 1450.f, false },
		{ -3250.f, 1450.f, false },
		{ -2600.f, 1300.f, true },
		{ -1350.f, 1250.f, false },
		{ -350.f, 1250.f, false },
	};
	constexpr int32 BlockPoint = 10;
	constexpr float BlockJumpX = -3620.f;
	/** Longer than First Steps' 15 s split par, so the slow run misses every split. */
	constexpr float SlowWait = 15.6f;

	/** Everything a retry has to put back. */
	struct FSnapshot
	{
		FVector Location = FVector::ZeroVector;
		float Yaw = 0.f;
		float ShieldValue = -1.f;
		float HealthValue = -1.f;
		FName InHand;
		FName Holstered;
		int32 Magazine = -1;
		int32 Reserve = -1;
		int32 Grenades = -1;
		int32 StepIndex = -1;
		FString GateStates;

		FString Describe() const
		{
			return FString::Printf(TEXT("at %s yaw %.0f, shield %.0f, health %.0f, %s %d/%d + %s, %d grenades, step %d, gates %s"), *Location.ToCompactString(),
				Yaw, ShieldValue, HealthValue, *InHand.ToString(), Magazine, Reserve, *Holstered.ToString(), Grenades, StepIndex, *GateStates);
		}
		bool Matches(const FSnapshot& Other) const
		{
			return FVector::Dist(Location, Other.Location) < 15.0 && FMath::Abs(FMath::FindDeltaAngleDegrees(Yaw, Other.Yaw)) < 2.f
				&& FMath::IsNearlyEqual(ShieldValue, Other.ShieldValue, 0.1f) && FMath::IsNearlyEqual(HealthValue, Other.HealthValue, 0.1f)
				&& InHand == Other.InHand && Holstered == Other.Holstered && Magazine == Other.Magazine && Reserve == Other.Reserve
				&& Grenades == Other.Grenades && StepIndex == Other.StepIndex && GateStates == Other.GateStates;
		}
	};

	struct FTestState
	{
		TWeakObjectPtr<AShieldbreakDrillDirector> Director;
		FSnapshot Setup;
		// Scripted run.
		int32 RoutePoint = 1;
		int32 LastStep = INDEX_NONE;
		float StepSince = 0.f;
		/** When this run's briefing was first seen, or -1. */
		float BriefingSince = -1.f;
		bool bJumped = false;
		float TimeBefore = 0.f;
	};

	AShieldbreakPlayerController* GetPlayer(const UWorld* World)
	{
		return World ? Cast<AShieldbreakPlayerController>(World->GetFirstPlayerController()) : nullptr;
	}

	FSnapshot TakeSnapshot(const AShieldbreakDrillDirector& Director)
	{
		FSnapshot Result;
		const AShieldbreakCharacter* Trainee = Director.GetTrainee();
		if (!Trainee)
		{
			return Result;
		}
		Result.Location = Trainee->GetActorLocation();
		Result.Yaw = static_cast<float>(Trainee->GetControlRotation().Yaw);
		if (const UShieldHealthComponent* ShieldHealth = Trainee->GetShieldHealth())
		{
			Result.ShieldValue = ShieldHealth->GetShield();
			Result.HealthValue = ShieldHealth->GetHealth();
		}
		if (const AShieldbreakWeapon* Weapon = Trainee->GetCurrentWeapon())
		{
			Result.InHand = Weapon->GetClass()->GetFName();
			Result.Magazine = Weapon->GetAmmoInMagazine();
			Result.Reserve = Weapon->GetReserveAmmo();
		}
		if (const AShieldbreakWeapon* Weapon = Trainee->GetHolsteredWeapon())
		{
			Result.Holstered = Weapon->GetClass()->GetFName();
		}
		Result.Grenades = Trainee->GetGrenadeCount();
		Result.StepIndex = Director.GetHudState().StepIndex;
		for (const AShieldbreakDrillGate* Gate : Director.GetGates())
		{
			Result.GateStates += !Gate ? TEXT("?") : Gate->GetGateState() == EDrillGateState::Active ? TEXT("A")
				: Gate->GetGateState() == EDrillGateState::Upcoming ? TEXT("U") : TEXT("H");
		}
		return Result;
	}

	/** Any movement key: what starts the countdown. */
	void PushForward(const AShieldbreakDrillDirector& Director)
	{
		if (AShieldbreakCharacter* Trainee = Director.GetTrainee())
		{
			Trainee->AddMovementInput(Trainee->GetActorForwardVector());
		}
	}

	bool StandInGate(const AShieldbreakDrillDirector& Director, int32 GateIndex)
	{
		FDrillAnchorSet Anchor;
		AShieldbreakCharacter* Trainee = Director.GetTrainee();
		if (!Trainee || !Director.ResolveAnchor(FName(FirstStepsGates[GateIndex]), Anchor))
		{
			return false;
		}
		Trainee->SetActorLocation(Anchor.Location + FVector(0.0, 0.0, Trainee->GetSimpleCollisionHalfHeight() + 5.0), false, nullptr, ETeleportType::TeleportPhysics);
		return true;
	}

	void ResetRun(FTestState& State)
	{
		State.RoutePoint = 1;
		State.LastStep = INDEX_NONE;
		State.bJumped = false;
		State.BriefingSince = -1.f;
	}

	/** One frame of a First Steps run on foot, through the same movement calls the input handlers make. */
	void DriveRun(FTestState& State, bool bSlow, float TimeNow)
	{
		const AShieldbreakDrillDirector* Director = State.Director.Get();
		AShieldbreakCharacter* Trainee = Director ? Director->GetTrainee() : nullptr;
		APlayerController* PC = Director ? Director->GetTraineeController() : nullptr;
		if (!Trainee || !PC)
		{
			return;
		}
		if (Director->GetState() == EDrillState::Briefing)
		{
			// A moment without input first: keys held over from the last attempt do not start a drill.
			State.BriefingSince = State.BriefingSince < 0.f ? TimeNow : State.BriefingSince;
			if (TimeNow - State.BriefingSince > 0.4f)
			{
				PushForward(*Director);
			}
			return;
		}
		if (Director->GetState() != EDrillState::Running)
		{
			return;
		}
		const int32 Step = Director->GetHudState().StepIndex;
		if (Step != State.LastStep)
		{
			State.LastStep = Step;
			State.StepSince = TimeNow;
		}

		// The blue team drills on the mirrored +X half.
		const double Side = Trainee->GetActorLocation().X > 0.0 ? -1.0 : 1.0;
		const FVector Here = Trainee->GetActorLocation();
		auto PointAt = [Side, &Here](int32 Index) { return FVector(FirstStepsRoute[Index].X * Side, FirstStepsRoute[Index].Y, Here.Z); };
		if (State.RoutePoint + 1 < static_cast<int32>(UE_ARRAY_COUNT(FirstStepsRoute)) && FVector::Dist2D(Here, PointAt(State.RoutePoint)) < 80.0)
		{
			++State.RoutePoint;
		}
		if (bSlow && FirstStepsRoute[State.RoutePoint].bWaitBefore && TimeNow - State.StepSince < SlowWait)
		{
			return;
		}
		const FVector Direction = (PointAt(State.RoutePoint) - Here).GetSafeNormal2D();
		PC->SetControlRotation(Direction.Rotation());
		Trainee->SetSprinting(!bSlow && Step == 3);
		Trainee->AddMovementInput(Direction);
		if (State.bJumped)
		{
			Trainee->ReleaseJump();
		}
		else if (State.RoutePoint == BlockPoint && Here.X * Side > BlockJumpX)
		{
			State.bJumped = true;
			Trainee->PressJump();
		}
	}

	FString DescribeResult(const FDrillHudState& Hud)
	{
		FString Text = FString::Printf(TEXT("%d points, %d stars, %.1f s"), Hud.Score, Hud.Stars, Hud.TimeTaken);
		for (const FDrillResultLine& Row : Hud.ResultLines)
		{
			Text += FString::Printf(TEXT(", %s %s"), *Row.Label, *Row.Value);
		}
		return Text;
	}
}

void AShieldbreakSelfTest::BuildDrillSteps()
{
	using namespace ShieldbreakDrillTestsPrivate;
	ModeTag = TEXT("Drills");
	const TSharedRef<FTestState> State = MakeShared<FTestState>();

	// ---- Catalog ----
	Steps.Add({ TEXT("Drill catalog"), [this]()
	{
		const TArray<FDrillDefinition>& All = ShieldbreakDrillCatalog::All();
		FString Order;
		FString Chain;
		FString Sums;
		FString Prompts;
		FString Forbidden;

		TSet<FName> Bindings;
		for (const FShieldbreakKeyBinding& Binding : UShieldbreakInputSet::Get()->GetBindings())
		{
			Bindings.Add(Binding.Id);
		}
		const TCHAR* const Banned[] = { TEXT("Shield Shaping"), TEXT("SMG"), TEXT("Plasma Rifle"), TEXT("cook"), TEXT("rocket jump") };
		int32 StepCount = 0;
		for (int32 Index = 0; Index < All.Num(); ++Index)
		{
			const FDrillDefinition& Drill = All[Index];
			const FString Id = Drill.Id.ToString();
			if (!Drill.bLive || Id != FString::Printf(TEXT("D%02d"), Index + 1)) { Order += Id + TEXT(" "); }
			if (Drill.Prerequisite != (Index > 0 ? All[Index - 1].Id : FName())) { Chain += Id + TEXT(" "); }

			int32 Sum = 0;
			for (const FDrillObjectiveLine& Line : Drill.Objectives) { Sum += Line.MaxPoints; }
			if (Sum != ShieldbreakDrillCatalog::ObjectiveBudget) { Sums += FString::Printf(TEXT("%s=%d "), *Id, Sum); }

			TArray<FString> Texts = { Drill.Name.ToString(), Drill.Teaches.ToString(), Drill.Goal.ToString(), Drill.ThreeStarRule.ToString() };
			for (const FDrillFeedback& Entry : Drill.Feedback) { Texts.Add(Entry.Text.ToString()); }
			if (Drill.Steps.Num() == 0) { Prompts += Id + TEXT(" has no steps; "); }
			for (const FDrillStepDef& Step : Drill.Steps)
			{
				++StepCount;
				if (Step.Prompt.Kbm.IsEmpty() || Step.Prompt.Pad.IsEmpty())
				{
					Prompts += FString::Printf(TEXT("%s.%s is missing a prompt; "), *Id, *Step.StepId.ToString());
				}
				for (const FText& Prompt : { Step.Prompt.Kbm, Step.Prompt.Pad, Step.Prompt.Secondary })
				{
					Texts.Add(Prompt.ToString());
					TArray<FName> Tokens;
					ShieldbreakDrillCatalog::GetTokens(Prompt.ToString(), Tokens);
					for (const FName Token : Tokens)
					{
						if (!Bindings.Contains(Token)) { Prompts += FString::Printf(TEXT("%s.%s uses {%s}; "), *Id, *Step.StepId.ToString(), *Token.ToString()); }
					}
				}
			}
			for (const FString& Entry : Texts)
			{
				for (const TCHAR* Word : Banned)
				{
					if (Entry.Contains(Word, ESearchCase::IgnoreCase)) { Forbidden += FString::Printf(TEXT("%s: \"%s\"; "), *Id, *Entry); }
				}
			}
		}
		Check(TEXT("Drills.Catalog.Count"), All.Num() == 20 && Order.IsEmpty(), FString::Printf(TEXT("%d drills%s%s"), All.Num(),
			Order.IsEmpty() ? TEXT(" in order") : TEXT(", out of order: "), *Order));
		Check(TEXT("Drills.Catalog.UnlockChain"), All.Num() == 20 && Chain.IsEmpty(), Chain);
		Check(TEXT("Drills.Catalog.ObjectiveSums"), All.Num() == 20 && Sums.IsEmpty(), Sums);
		Check(TEXT("Drills.Catalog.PromptsComplete"), StepCount >= 20 && Bindings.Num() > 0 && Prompts.IsEmpty(),
			Prompts.IsEmpty() ? FString::Printf(TEXT("%d steps"), StepCount) : Prompts);
		Check(TEXT("Drills.Catalog.NoForbiddenContent"), All.Num() == 20 && Forbidden.IsEmpty(), Forbidden);
		Check(TEXT("Drills.Launch.Options"), ShieldbreakDrillCatalog::BuildTravelOptions(TEXT("D01")) == TEXT("Map=Keel?Mode=Slayer?Teams=1?Bots=0?Drill=D01?Practice=1")
			&& !ShieldbreakMenu::ShouldShowMainMenu(TEXT("?Drill=D01"), TEXT("-game"))
			&& ShieldbreakMenu::ShouldShowMainMenu(TEXT("?Menu?Drill=D01"), TEXT("-game"))
			&& ShieldbreakMenu::ShouldShowMainMenu(TEXT("?Drill=Unknown"), TEXT("-game")),
			ShieldbreakDrillCatalog::BuildTravelOptions(TEXT("D01")));
	}, nullptr, 5.f });

	// ---- Every live drill anchor in both orientations. ----
	Steps.Add({ TEXT("Drill anchors on Keel"), [this]()
	{
		const AShieldbreakArena* Arena = AShieldbreakArena::Find(GetWorld());
		if (!Arena || Arena->GetMapId() != ShieldbreakDrillCatalog::GetMapId())
		{
			Check(TEXT("The drill suite runs on Keel"), false, Arena ? Arena->GetMapId().ToString() : FString(TEXT("no arena")));
			return;
		}
		const UCapsuleComponent* Capsule = GetDefault<AShieldbreakCharacter>()->GetCapsuleComponent();
		const float Radius = Capsule->GetUnscaledCapsuleRadius();
		const float HalfHeight = Capsule->GetUnscaledCapsuleHalfHeight();
		TArray<FName> Names;
		ShieldbreakDrillCatalog::GetAnchorNames(Names);
		FString BadFloor;
		FString BadClear;
		int32 LiveAnchors = 0;
		for (const FName Name : Names)
		{
			const bool bLive = ShieldbreakDrillCatalog::IsLive(FName(*Name.ToString().Left(3)));
			for (int32 Mirror = 0; Mirror < 2; ++Mirror)
			{
				FDrillAnchorSet Anchor;
				FHitResult Hit;
				bool bFloor = false;
				bool bClear = false;
				if (ShieldbreakDrillCatalog::ResolveAnchor(Arena->GetLayout(), Name, Mirror == 1, Anchor))
				{
					const FVector Feet = Arena->GetActorTransform().TransformPosition(Anchor.Location);
					const FCollisionQueryParams Params(SCENE_QUERY_STAT(ShieldbreakDrillAnchor), false);
					bFloor = GetWorld()->LineTraceSingleByChannel(Hit, Feet + FVector(0.0, 0.0, 50.0), Feet - FVector(0.0, 0.0, 50.0), ECC_Visibility, Params)
						&& !Hit.bStartPenetrating;
					bClear = bFloor && !GetWorld()->OverlapBlockingTestByChannel(FVector(Feet.X, Feet.Y, Hit.ImpactPoint.Z + HalfHeight + 5.0), FQuat::Identity,
						ECC_Pawn, FCollisionShape::MakeCapsule(Radius, HalfHeight), Params);
				}
				const FString Tag = Name.ToString() + (Mirror == 1 ? TEXT(" (mirrored) ") : TEXT(" "));
				LiveAnchors += bLive ? 1 : 0;
				if (bLive)
				{
					BadFloor += bFloor ? FString() : Tag;
					BadClear += bClear ? FString() : Tag;
				}
				else if (!bFloor || !bClear)
				{
					Lines.Add(FString::Printf(TEXT("INFO  anchor %s: %s"), *Tag, bFloor ? TEXT("blocked at capsule size") : TEXT("no floor within 50")));
				}
			}
		}
		Check(TEXT("Drills.Anchors.Floors"), LiveAnchors > 0 && BadFloor.IsEmpty(), BadFloor.IsEmpty() ? FString::Printf(TEXT("%d anchors of playable drills"), LiveAnchors) : BadFloor);
		Check(TEXT("Drills.Anchors.Clear"), LiveAnchors > 0 && BadClear.IsEmpty(), BadClear);
	}, nullptr, 5.f });

	// ---- Saved progress (a config section of its own in self-test launches) ----
	Steps.Add({ TEXT("Drill progress"), [this]()
	{
		// Spelled out in full: an actor has a Reset() of its own.
		namespace Progress = ShieldbreakDrillProgress;
		const FString Section = Progress::GetSection();
		Check(TEXT("The suite does not touch the player's drill progress"), Section != TEXT("Shieldbreak.Drills"), Section);

		Progress::Reset();
		FDrillRunResult Good;
		Good.AttemptId = 1;
		Good.bPassed = true;
		Good.Score = 860;
		Good.Stars = 2;
		Good.TimeSeconds = 42.5f;
		Progress::RecordResult(TEXT("D01"), Good);
		Progress::Reload();
		const FDrillRecord First = Progress::Get(TEXT("D01"));

		FDrillRunResult Worse = Good;
		Worse.AttemptId = 2;
		Worse.Score = 500;
		Worse.Stars = 1;
		Worse.TimeSeconds = 90.f;
		Progress::RecordResult(TEXT("D01"), Worse);
		Progress::Reload();
		const FDrillRecord Second = Progress::Get(TEXT("D01"));

		const bool bFirst = First.BestScore == 860 && First.Stars == 2 && First.Passes == 1 && First.Attempts == 1 && FMath::IsNearlyEqual(First.BestTime, 42.5f, 0.01f);
		const bool bSecond = Second.BestScore == 860 && Second.Stars == 2 && Second.Passes == 2 && Second.Attempts == 2 && FMath::IsNearlyEqual(Second.BestTime, 42.5f, 0.01f);
		const bool bUnlockByPass = Progress::IsUnlocked(TEXT("D01")) && Progress::IsUnlocked(TEXT("D02")) && !Progress::IsUnlocked(TEXT("D03"));
		FString OnDisk;
		FFileHelper::LoadFileToString(OnDisk, *GGameUserSettingsIni);
		Lines.Add(FString::Printf(TEXT("INFO  %s is %sin %s"), *Section, OnDisk.Contains(Section) ? TEXT("") : TEXT("not "), *GGameUserSettingsIni));

		Progress::Reset();
		Progress::Reload();
		const bool bCleared = !Progress::HasAnyProgress() && !Progress::Get(TEXT("D01")).HasActivity() && Progress::Get(TEXT("D01")).BestScore == 0 && Progress::GetTotalStars() == 0;
		Check(TEXT("Drills.Progress.RoundTrip"), bFirst && bSecond && bCleared, FString::Printf(TEXT("read back %d, after a worse run %d (%d passes), cleared %d"),
			First.BestScore, Second.BestScore, Second.Passes, bCleared ? 1 : 0));

		const bool bLockedAtFirst = Progress::IsUnlocked(TEXT("D01")) && !Progress::IsUnlocked(TEXT("D02"));
		FDrillRunResult Skip;
		Skip.AttemptId = 3;
		Skip.bSkipped = true;
		Progress::RecordResult(TEXT("D01"), Skip);
		Progress::Reload();
		const bool bUnlockBySkip = Progress::IsUnlocked(TEXT("D02")) && !Progress::IsUnlocked(TEXT("D03")) && Progress::GetPassedCount() == 0;
		Check(TEXT("Drills.Progress.Unlock"), bUnlockByPass && bLockedAtFirst && bUnlockBySkip, FString::Printf(TEXT("by pass %d, locked when empty %d, by skip %d"),
			bUnlockByPass ? 1 : 0, bLockedAtFirst ? 1 : 0, bUnlockBySkip ? 1 : 0));
		Progress::Reset();
	}, nullptr, 5.f });

	// ---- Menu pages, read from the widgets themselves ----
	Steps.Add({ TEXT("Drill menu pages"), [this]()
	{
		ShieldbreakDrillProgress::Reset();
		FShieldbreakDrillMenuTest Menu(GetPlayer(GetWorld()));
		auto Join = [](const TArray<FString>& Labels) { return FString::Join(Labels, TEXT(", ")); };
		const FString DrillsLabel = TEXT("GUIDED DRILLS");

		Menu.OpenHome();
		const TArray<FString> Home = Menu.GetLabels();
		Menu.OpenPlay();
		const TArray<FString> PlayPage = Menu.GetLabels();
		const TArray<FString> WantHome = { TEXT("PLAY"), TEXT("JOIN"), TEXT("SETTINGS"), TEXT("CONTROLS"), TEXT("EXIT") };
		const TArray<FString> WantPlay = { TEXT("MULTIPLAYER"), TEXT("HOST MATCH"), TEXT("PRACTICE"), TEXT("BACK") };
		Check(TEXT("Drills.Menu.PlayUnchanged"), Home == WantHome && PlayPage == WantPlay, Join(Home) + TEXT(" | ") + Join(PlayPage));

		Menu.OpenBrowser(0);
		const bool bInBrowse = Menu.GetLabels().Contains(DrillsLabel);
		Menu.OpenBrowser(1);
		const bool bInHost = Menu.GetLabels().Contains(DrillsLabel);
		Menu.OpenBrowser(2);
		const TArray<FString> Practice = Menu.GetLabels();
		Check(TEXT("Drills.Menu.PracticeOnly"), !bInBrowse && !bInHost && Practice.Contains(DrillsLabel) && Practice.Contains(TEXT("START PRACTICE")) && Practice.Contains(TEXT("BACK")),
			FString::Printf(TEXT("browse %d, host %d, practice: %s"), bInBrowse ? 1 : 0, bInHost ? 1 : 0, *Join(Practice)));

		Menu.OpenDrills();
		const TArray<FShieldbreakDrillMenuTest::FButton> Buttons = Menu.GetButtons();
		int32 Rows = 0;
		FString Enabled;
		bool bBack = false;
		for (const FShieldbreakDrillMenuTest::FButton& Button : Buttons)
		{
			bBack |= Button.Label == TEXT("BACK");
			for (const FDrillDefinition& Drill : ShieldbreakDrillCatalog::All())
			{
				if (Button.Label == Drill.Name.ToString())
				{
					++Rows;
					Enabled += Button.bEnabled ? Drill.Id.ToString() + TEXT(" ") : FString();
				}
			}
		}
		Menu.PressEscape();
		const bool bReturned = Menu.GetPage() == 5 && Menu.GetLabels().Contains(DrillsLabel);
		Check(TEXT("Drills.Menu.DrillPage"), Rows == 20 && Enabled == TEXT("D01 ") && bBack && bReturned,
			FString::Printf(TEXT("%d rows, enabled: %s, BACK button %d, Escape returns to the practice browser %d"), Rows, *Enabled, bBack ? 1 : 0, bReturned ? 1 : 0));
	}, nullptr, 5.f });

	BuildDrillMatchControl();
	BuildMovementDrillSetupSteps();

	// ---- Entering a drill ----
	Steps.Add({ TEXT("Drill reset isolation"),
		[this]()
		{
			const AShieldbreakArena* Arena = AShieldbreakArena::Find(GetWorld());
			FDrillAnchorSet Anchor;
			if (Arena && ShieldbreakDrillCatalog::ResolveAnchor(Arena->GetLayout(), TEXT("D01.Gate4"), false, Anchor))
			{
				A = SpawnDummy(Arena->GetActorTransform().TransformPosition(Anchor.Location) + FVector(0.0, 0.0, 100.0), 0.f, false);
			}
		},
		[this, State](float Elapsed)
		{
			if (Elapsed < 0.3f) { return false; }
			AShieldbreakGameMode* Rules = GetWorld()->GetAuthGameMode<AShieldbreakGameMode>();
			UShieldHealthComponent* ShieldHealth = A ? A->GetShieldHealth() : nullptr;
			if (!Rules || !ShieldHealth)
			{
				Check(TEXT("Drills.Reset.Isolation"), false, TEXT("no test pawn"));
				ClearDummies();
				return true;
			}
			// A normal match first: the call must leave a hurt pawn exactly as it is.
			const bool bNormalMatch = !Rules->IsDrillMode() && AShieldbreakDrillDirector::Find(GetWorld()) == nullptr;
			Damage(A, ShieldHealth->GetMaxShield() + 20.f, UDamageType_Ballistic::StaticClass());
			const float HurtShield = ShieldHealth->GetShield();
			const float HurtHealth = ShieldHealth->GetHealth();
			ShieldHealth->ResetForDrill();
			const bool bHurt = HurtShield < ShieldHealth->GetMaxShield() && HurtHealth < ShieldHealth->GetMaxHealth() && !ShieldHealth->IsDead();
			const bool bUntouched = ShieldHealth->GetShield() == HurtShield && ShieldHealth->GetHealth() == HurtHealth;

			const bool bBegan = Rules->BeginDrillSession(TEXT("D01"));
			State->Director = AShieldbreakDrillDirector::Find(GetWorld());
			ShieldHealth->ResetForDrill();
			const bool bRestored = ShieldHealth->GetShield() == ShieldHealth->GetMaxShield() && ShieldHealth->GetHealth() == ShieldHealth->GetMaxHealth();
			Check(TEXT("Drills.Reset.Isolation"), bNormalMatch && bHurt && bUntouched && bBegan && bRestored,
				FString::Printf(TEXT("normal match %d, hurt to %.0f/%.0f, untouched %d; in drill mode restored %d"), bNormalMatch ? 1 : 0, HurtShield, HurtHealth,
					bUntouched ? 1 : 0, bRestored ? 1 : 0));

			const AShieldbreakGameState* GameState = GetWorld()->GetGameState<AShieldbreakGameState>();
			Check(TEXT("Drill mode has a director, no bots and the drill's id on the game state"), State->Director.IsValid() && Rules->IsDrillMode()
				&& Rules->GetBotCount() == 0 && GameState && GameState->GetDrillId() == FName(TEXT("D01")));
			ClearDummies();
			return true;
		}, 5.f });

	Steps.Add({ TEXT("Drill briefing to running"), nullptr,
		[this, State](float Elapsed)
		{
			AShieldbreakDrillDirector* Director = State->Director.Get();
			if (!Director || (!Director->GetTrainee() && Elapsed > 3.f))
			{
				Check(TEXT("Drills.Flow.BriefingToRunning"), false, TEXT("no director or no player pawn"));
				return true;
			}
			const FDrillHudState& Hud = Director->GetHudState();
			switch (Phase)
			{
			case 0: // Hands off: nothing may start, and no time may count.
				if (Elapsed < 2.f) { return false; }
				State->Setup = TakeSnapshot(*Director);
				Lines.Add(TEXT("INFO  drill setup: ") + State->Setup.Describe());
				Value0 = Hud.State == EDrillState::Briefing && Hud.RunStartServerTime < 0.f ? 1.f : 0.f;
				Phase = 1;
				return false;
			case 1:
				PushForward(*Director);
				if (Hud.State == EDrillState::Briefing) { return false; }
				Value1 = Hud.State == EDrillState::Countdown && Hud.RunStartServerTime < 0.f ? 1.f : 0.f;
				Mark = Now();
				Phase = 2;
				return false;
			default:
				if (Hud.State == EDrillState::Countdown) { return false; }
				const float Countdown = Now() - Mark;
				Check(TEXT("Drills.Flow.BriefingToRunning"), Value0 > 0.f && Value1 > 0.f && Hud.State == EDrillState::Running && Hud.RunStartServerTime > 0.f
					&& Hud.StepIndex == 0 && Countdown > 2.5f && Countdown < 3.6f, FString::Printf(TEXT("waited in briefing %d, countdown first %d, then %.1f s to running"),
						Value0 > 0.f ? 1 : 0, Value1 > 0.f ? 1 : 0, Countdown));
				ClearDummies();
				return true;
			}
		}, 15.f });

	Steps.Add({ TEXT("Drill step advance"), nullptr,
		[this, State](float Elapsed)
		{
			AShieldbreakDrillDirector* Director = State->Director.Get();
			if (!Director) { return true; }
			const FDrillHudState& Hud = Director->GetHudState();
			// Each phase puts the player somewhere and looks again half a second later (the director checks ten times a second).
			if (Mark >= 0.f && Now() - Mark < 0.5f) { return false; }
			switch (Phase)
			{
			case 0: // Gate 3 while gate 1 is due.
				StandInGate(*Director, 2);
				break;
			case 1:
				Value0 = Hud.StepIndex == 0 && Hud.State == EDrillState::Running ? 1.f : 0.f;
				StandInGate(*Director, 0);
				break;
			case 2:
				Value1 = Hud.StepIndex == 1 ? 1.f : 0.f;
				// Dying costs points, not the attempt, and the way back starts at the gate just passed.
				if (AShieldbreakCharacter* Trainee = Director->GetTrainee())
				{
					Damage(Trainee, 5000.f, UDamageType_Ballistic::StaticClass());
				}
				break;
			case 3:
			{
				const AShieldbreakCharacter* Trainee = Director->GetTrainee();
				if (!Trainee && Now() - Mark < 3.f) { return false; }
				FDrillAnchorSet Gate;
				const bool bFound = Director->ResolveAnchor(FName(FirstStepsGates[0]), Gate);
				const double Away = Trainee ? FVector::Dist2D(Trainee->GetActorLocation(), Gate.Location) : -1.0;
				Check(TEXT("Dying in a drill respawns the player at the last gate, on the same step"), bFound && Trainee && Away < 60.0
					&& Hud.State == EDrillState::Running && Hud.StepIndex == 1, FString::Printf(TEXT("%.0f from gate 1 after %.1f s, step %d"), Away, Now() - Mark, Hud.StepIndex));
				StandInGate(*Director, 1);
				break;
			}
			case 4:
				Value1 += Hud.StepIndex == 2 ? 1.f : 0.f;
				StandInGate(*Director, 2);
				break;
			case 5:
				Value1 += Hud.StepIndex == 3 ? 1.f : 0.f;
				StandInGate(*Director, 3);
				break;
			default:
				Check(TEXT("Drills.Flow.StepAdvance"), Value0 > 0.f && Value1 > 2.5f && Hud.State == EDrillState::Passed,
					FString::Printf(TEXT("gate 3 out of order ignored %d, steps advanced in order %d of 3, passed %d"), Value0 > 0.f ? 1 : 0,
						FMath::RoundToInt(Value1), Hud.State == EDrillState::Passed ? 1 : 0));
				Check(TEXT("A respawn is listed as a penalty"), Hud.ResultLines.ContainsByPredicate([](const FDrillResultLine& Row) { return Row.Value == TEXT("-25"); }),
					DescribeResult(Hud));
				ClearDummies();
				return true;
			}
			++Phase;
			Mark = Now();
			return false;
		}, 15.f });

	Steps.Add({ TEXT("Drill result is recorded and retry resets"),
		[this, State]()
		{
			AShieldbreakDrillDirector* Director = State->Director.Get();
			if (!Director) { return; }
			const FDrillRecord Record = ShieldbreakDrillProgress::Get(TEXT("D01"));
			Check(TEXT("A finished drill is saved once to the player's progress"), Record.Passes == 1 && Record.Attempts == 1 && Record.BestScore == Director->GetHudState().Score,
				FString::Printf(TEXT("%d passes, %d attempts, best %d"), Record.Passes, Record.Attempts, Record.BestScore));
		},
		[this, State](float Elapsed)
		{
			AShieldbreakDrillDirector* Director = State->Director.Get();
			if (!Director) { return true; }
			if (Phase == 0)
			{
				if (Elapsed < 0.4f) { return false; }
				// Spoil everything the setup snapshot holds, then ask for a retry the way the results panel does.
				if (AShieldbreakCharacter* Trainee = Director->GetTrainee())
				{
					Damage(Trainee, 60.f, UDamageType_Ballistic::StaticClass());
					Trainee->GiveWeapon(AWeapon_SniperRifle::StaticClass());
					Trainee->AddGrenades(-1);
				}
				Value0 = TakeSnapshot(*Director).Matches(State->Setup) ? 0.f : 1.f;
				Director->Request(EDrillRequest::Retry);
				Mark = Now();
				Phase = 1;
				return false;
			}
			if (Now() - Mark < 1.f) { return false; }
			const FSnapshot After = TakeSnapshot(*Director);
			Check(TEXT("Drills.Flow.RetryResets"), Value0 > 0.f && Director->GetState() == EDrillState::Briefing && After.Matches(State->Setup),
				FString::Printf(TEXT("spoiled first %d; now %s"), Value0 > 0.f ? 1 : 0, *After.Describe()));
			ClearDummies();
			return true;
		}, 6.f });

	// ---- Two real runs ----
	Steps.Add({ TEXT("Drill perfect run"),
		[State]() { ResetRun(*State); },
		[this, State](float Elapsed)
		{
			const AShieldbreakDrillDirector* Director = State->Director.Get();
			if (!Director) { return true; }
			const FDrillHudState& Hud = Director->GetHudState();
			if (!Hud.IsShowingResults() && Elapsed < 70.f)
			{
				DriveRun(*State, false, Now());
				return false;
			}
			const AShieldbreakCharacter* Trainee = Director->GetTrainee();
			Check(TEXT("Drills.Scoring.Formula (perfect run, at least 900)"), Hud.State == EDrillState::Passed && Hud.Score >= 900 && Hud.Stars == 3 && Hud.ReasonLine.IsEmpty(),
				FString::Printf(TEXT("%s; state %d, step %d, route point %d, at %s"), *DescribeResult(Hud), static_cast<int32>(Hud.State), Hud.StepIndex, State->RoutePoint,
					Trainee ? *Trainee->GetActorLocation().ToCompactString() : TEXT("nowhere")));
			return true;
		}, 80.f });

	Steps.Add({ TEXT("Drill slow walking run"),
		[State]()
		{
			ResetRun(*State);
			if (AShieldbreakDrillDirector* Director = State->Director.Get())
			{
				Director->RetryDrill();
			}
		},
		[this, State](float Elapsed)
		{
			const AShieldbreakDrillDirector* Director = State->Director.Get();
			if (!Director) { return true; }
			const FDrillHudState& Hud = Director->GetHudState();
			if (!Hud.IsShowingResults() && Elapsed < 150.f)
			{
				DriveRun(*State, true, Now());
				return false;
			}
			Check(TEXT("Drills.Scoring.Formula (walking run passes below 700)"), Hud.State == EDrillState::Passed && Hud.Score > 0 && Hud.Score < 700 && Hud.Stars == 1
				&& !Hud.ReasonLine.IsEmpty(), FString::Printf(TEXT("%s; \"%s\"; state %d, step %d, route point %d"), *DescribeResult(Hud), *Hud.ReasonLine,
					static_cast<int32>(Hud.State), Hud.StepIndex, State->RoutePoint));
			return true;
		}, 160.f });

	// ---- On to the next drill without travelling ----
	Steps.Add({ TEXT("Next drill in session"),
		[this, State]()
		{
			State->TimeBefore = Now();
			if (AShieldbreakDrillDirector* Director = State->Director.Get()) { Director->Request(EDrillRequest::Next); }
		},
		[this, State](float Elapsed)
		{
			if (Elapsed < 0.5f) { return false; }
			AShieldbreakDrillDirector* Director = State->Director.Get();
			const AShieldbreakGameState* GameState = GetWorld()->GetGameState<AShieldbreakGameState>();
			const FName Wanted(TEXT("D02"));
			const bool bStaged = Director && Director == AShieldbreakDrillDirector::Find(GetWorld()) && Director->GetDrill() && Director->GetDrill()->Id == Wanted
				&& Director->GetState() == EDrillState::Briefing && Director->GetTrainee() && GameState && GameState->GetDrillId() == Wanted;
			// Time since the request is this step's own time: a travel would have ended the suite and restarted the clock.
			const float SinceRequest = Now() - State->TimeBefore;
			Check(TEXT("Drills.Flow.NextInSession"), bStaged && SinceRequest >= 0.5f && SinceRequest < 1.5f,
				FString::Printf(TEXT("%s, same director %d, %.2f s later"), Director && Director->GetDrill() ? *Director->GetDrill()->Id.ToString() : TEXT("no drill"),
					Director && Director == AShieldbreakDrillDirector::Find(GetWorld()) ? 1 : 0, SinceRequest));

			int32 Shown = 0;
			for (TActorIterator<AShieldbreakDrillGate> It(GetWorld()); It; ++It)
			{
				Shown += It->GetGateState() != EDrillGateState::Hidden && !(Director && Director->GetGates().Contains(*It)) ? 1 : 0;
			}
			Check(TEXT("The last drill's gates are cleared away"), Shown == 0, FString::Printf(TEXT("%d left"), Shown));
			if (Director)
			{
				Director->AbandonDrill();
				Check(TEXT("Abandoning a drill clears the stage"), Director->GetState() == EDrillState::None && Director->GetGates().Num() == 0 && Director->GetDrill() == nullptr);
			}
			ShieldbreakDrillProgress::Reset();
			return true;
		}, 5.f });

	BuildMovementDrillSteps();
	BuildShieldDrillSteps();
	Steps.Add({ TEXT("Drills.Bots.Orders summary"), [this]()
	{
		const FDrillOrderChecks& Orders = DrillOrderChecks;
		Check(TEXT("Drills.Bots.Orders"), Orders.bHold && Orders.bStrafe && Orders.bStrafeFire && Orders.bPressure && Orders.bPulse,
			FString::Printf(TEXT("Hold %d, StrafeOnly %d, with fire %d, ScriptedPressure %d, PulsePartner %d"),
				Orders.bHold ? 1 : 0, Orders.bStrafe ? 1 : 0, Orders.bStrafeFire ? 1 : 0, Orders.bPressure ? 1 : 0, Orders.bPulse ? 1 : 0));
	}, nullptr, 5.f });
	BuildCombatDrillSteps();
	BuildSandboxDrillSteps();
	BuildFinaleDrillSteps();
}

// Use the same Slate page as the menu checks, in a rendered viewport for -SBDrillShots.
void AShieldbreakSelfTest::BuildDrillPageShot()
{
	using namespace ShieldbreakDrillTestsPrivate;
	struct FPageShot { TSharedPtr<FShieldbreakDrillMenuTest> Page; };
	const TSharedRef<FPageShot> MenuShot = MakeShared<FPageShot>();
	Steps.Add({ TEXT("Guided drills page"), [this, MenuShot]()
	{
		Phase = 0;
		if (GEngine && GEngine->GameViewport)
		{
			MenuShot->Page = MakeShared<FShieldbreakDrillMenuTest>(GetPlayer(GetWorld()));
			MenuShot->Page->OpenDrills();
			MenuShot->Page->ShowForShot();
		}
	}, [this, MenuShot](float Elapsed)
	{
		if (!MenuShot->Page || !GEngine || !GEngine->GameViewport) { return false; }
		if (Elapsed < 0.6f) { return false; }
		if (Phase == 0) { TakeShot(TEXT("drill_page"), true); Phase = 1; return false; }
		if (Elapsed < 1.f) { return false; }
		MenuShot->Page->HideAfterShot();
		MenuShot->Page.Reset();
		return true;
	} });
}
