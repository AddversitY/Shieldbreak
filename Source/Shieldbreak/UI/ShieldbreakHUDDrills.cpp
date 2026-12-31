// The guided drill HUD: one prompt in the lower third with the player's own keys in amber, the step and clock line, the
// marker on the current goal, and the results panel. White and amber only. A frame draws ready-made text: strings are
// built and measured when the director's state, the input device, a key binding, the tips setting or the window changes.

#include "UI/ShieldbreakHUD.h"

#include "Audio/ShieldbreakSFX.h"
#include "Camera/PlayerCameraManager.h"
#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Player/ShieldbreakCharacter.h"
#include "Player/ShieldbreakInputSet.h"
#include "Player/ShieldbreakPlayerController.h"
#include "Player/ShieldbreakSettings.h"
#include "Practice/ShieldbreakDrillCatalog.h"
#include "Practice/ShieldbreakDrillDirector.h"

namespace ShieldbreakHUDDrillsPrivate
{
	const FLinearColor DrillAmber(1.f, 0.72f, 0.25f, 1.f);
	const FLinearColor DrillInk(0.025f, 0.035f, 0.05f, 0.85f);
	const FLinearColor DrillWhite(1.f, 1.f, 1.f, 1.f);
	const FLinearColor DrillMuted(1.f, 1.f, 1.f, 0.62f);

	// Sizes at 1080p.
	constexpr float PromptLine = 27.f;
	constexpr float SecondaryLine = 20.f;
	constexpr float PromptWidth = 1200.f;
	constexpr float PromptTop = 0.755f;
	constexpr float ResultsWidth = 640.f;
	constexpr float ResultsTop = 0.2f;
	constexpr float ResultsMargin = 44.f;
	constexpr float PollSeconds = 0.5f;

	/** A piece of a prompt that must not be broken over two lines. */
	struct FAtom
	{
		FString Text;
		bool bAmber = false;
		/** No space before it in the source. */
		bool bGlued = false;
	};

	/** Brackets are found before keys are filled in, so a control bound to the [ key cannot confuse them. */
	void SplitPrompt(const FString& Source, const UShieldbreakInputSet* Inputs, TArray<FAtom>& OutAtoms)
	{
		FAtom Current;
		auto Finish = [&Current, &OutAtoms](bool bNextAmber)
		{
			if (!Current.Text.IsEmpty())
			{
				OutAtoms.Add(Current);
				Current.Text.Reset();
				Current.bGlued = true;
			}
			Current.bAmber = bNextAmber;
		};
		for (int32 Index = 0; Index < Source.Len(); ++Index)
		{
			const TCHAR Char = Source[Index];
			if (Char == TEXT('['))
			{
				Finish(true);
				Current.Text.AppendChar(Char);
			}
			else if (Char == TEXT(']') && Current.bAmber)
			{
				Current.Text.AppendChar(Char);
				Finish(false);
			}
			else if (Char == TEXT('{'))
			{
				const int32 End = Source.Find(TEXT("}"), ESearchCase::CaseSensitive, ESearchDir::FromStart, Index);
				if (End != INDEX_NONE)
				{
					Current.Text += Inputs ? Inputs->GetKeyName(FName(*Source.Mid(Index + 1, End - Index - 1))) : FString(TEXT("?"));
					Index = End;
				}
			}
			else if (Char == TEXT(' ') && !Current.bAmber)
			{
				Finish(false);
				Current.bGlued = false;
			}
			else
			{
				Current.Text.AppendChar(Char);
			}
		}
		Finish(false);
	}

	FString FormatClock(int32 Seconds)
	{
		return FString::Printf(TEXT("%d:%02d"), Seconds / 60, Seconds % 60);
	}
}

// ---- Text layout (only when something changed) ----

void AShieldbreakHUD::AddDrillRun(const FString& Source, float X, float Y, float LineHeight, const FLinearColor& Color, int32 Align)
{
	UFont* Font = GEngine->GetMediumFont();
	float W = 0.f;
	float H = 0.f;
	Canvas->TextSize(Font, Source, W, H, 1.f, 1.f);
	FDrillTextRun& Run = DrillHud.Runs.AddDefaulted_GetRef();
	Run.Scale = LineHeight * S / FMath::Max(H, 1.f);
	Run.Text = FText::FromString(Source);
	Run.Color = Color;
	Run.Offset = FVector2D(X - W * Run.Scale * (Align == 0 ? 0.5f : Align > 0 ? 1.f : 0.f), Y);
}

float AShieldbreakHUD::AddDrillText(const FString& Source, float Y, float LineHeight, float MaxWidth, const FLinearColor& Color)
{
	using namespace ShieldbreakHUDDrillsPrivate;
	TArray<FAtom> Atoms;
	SplitPrompt(Source, UShieldbreakInputSet::Get(), Atoms);
	if (Atoms.Num() == 0)
	{
		return Y;
	}

	UFont* Font = GEngine->GetMediumFont();
	auto Measure = [this, Font](const FString& Str, float& OutHeight)
	{
		float W = 0.f;
		Canvas->TextSize(Font, Str, W, OutHeight, 1.f, 1.f);
		return W;
	};
	float UnitHeight = 0.f;
	float Unused = 0.f;
	const float Space = Measure(TEXT("o o"), UnitHeight) - Measure(TEXT("oo"), Unused);
	const float Scale = LineHeight * S / FMath::Max(UnitHeight, 1.f);
	const float Limit = MaxWidth * S / Scale;

	struct FPiece
	{
		FString Text;
		bool bAmber = false;
		float X = 0.f;
	};
	TArray<FPiece> Pieces;
	float X = 0.f;
	auto EndLine = [&]()
	{
		for (const FPiece& Piece : Pieces)
		{
			FDrillTextRun& Run = DrillHud.Runs.AddDefaulted_GetRef();
			Run.Text = FText::FromString(Piece.Text);
			Run.Color = Piece.bAmber ? DrillAmber : Color;
			Run.Offset = FVector2D((Piece.X - X * 0.5f) * Scale, Y);
			Run.Scale = Scale;
		}
		Pieces.Reset();
		X = 0.f;
		Y += LineHeight * S;
	};
	for (const FAtom& Atom : Atoms)
	{
		const float W = Measure(Atom.Text, Unused);
		if (Pieces.Num() > 0 && !Atom.bGlued && X + Space + W > Limit)
		{
			EndLine();
		}
		const float Gap = Pieces.Num() > 0 && !Atom.bGlued ? Space : 0.f;
		if (Pieces.Num() > 0 && Pieces.Last().bAmber == Atom.bAmber)
		{
			Pieces.Last().Text += (Gap > 0.f ? TEXT(" ") : TEXT("")) + Atom.Text;
		}
		else
		{
			FPiece& Piece = Pieces.AddDefaulted_GetRef();
			Piece.Text = Atom.Text;
			Piece.bAmber = Atom.bAmber;
			Piece.X = X + Gap;
		}
		X += Gap + W;
	}
	EndLine();
	return Y;
}

void AShieldbreakHUD::LayOutDrillPrompt(const FDrillDefinition& Drill, const FDrillHudState& State)
{
	using namespace ShieldbreakHUDDrillsPrivate;
	if (State.State == EDrillState::Briefing)
	{
		// The goal, then how to begin. The first step's own prompt follows with the countdown.
		const float Y = AddDrillText(Drill.Goal.ToString(), 0.f, PromptLine, PromptWidth, DrillWhite) + 6.f * S;
		FString Start = DrillHud.bGamepad ? TEXT("Move with the [Left Stick] to start") : TEXT("Move with [{MoveForward}] [{MoveLeft}] [{MoveBack}] [{MoveRight}] to start");
		if (State.bCanSkip)
		{
			Start += DrillHud.bGamepad ? TEXT(" - [View] skips this drill") : TEXT(" - [{Scoreboard}] skips this drill");
		}
		AddDrillText(Start, Y, SecondaryLine, PromptWidth, DrillMuted);
		return;
	}
	const FDrillStepDef* Step = Drill.GetStep(State.StepIndex);
	if (!Step)
	{
		return;
	}
	const FString Primary = State.StepMessage.IsEmpty() ? (DrillHud.bGamepad ? Step->Prompt.Pad : Step->Prompt.Kbm).ToString() : State.StepMessage;
	const float Y = AddDrillText(Primary, 0.f, PromptLine, PromptWidth, DrillWhite) + 6.f * S;
	if (!State.HintLine.IsEmpty())
	{
		// A hint is about something the player just did, so it shows even with the new-player tips off.
		AddDrillText(TEXT("[!] ") + State.HintLine, Y, SecondaryLine, PromptWidth, DrillWhite);
	}
	else if (DrillHud.bTips && !State.bHideSecondary)
	{
		AddDrillText(Step->Prompt.Secondary.ToString(), Y, SecondaryLine, PromptWidth, DrillMuted);
	}
}

void AShieldbreakHUD::LayOutDrillResults(const FDrillDefinition& Drill, const FDrillHudState& State, const AShieldbreakPlayerController* PC)
{
	using namespace ShieldbreakHUDDrillsPrivate;
	const bool bPassed = State.State == EDrillState::Passed;
	const float Edge = (ResultsWidth * 0.5f - ResultsMargin) * S;
	const float RowHeight = 21.f;

	float Y = 20.f * S;
	AddDrillRun(Drill.Name.ToString().ToUpper(), 0.f, Y, 20.f, DrillMuted, 0);
	Y += 26.f * S;
	// DrawDrillResults puts the check or the X to the left of this word.
	AddDrillRun(bPassed ? TEXT("PASSED") : TEXT("FAILED"), 0.f, Y, 40.f, bPassed ? DrillWhite : DrillMuted, 0);
	Y += 48.f * S;
	DrillHud.StarsY = Y + 14.f * S;
	Y += 36.f * S;
	AddDrillRun(FString::Printf(TEXT("%d POINTS"), State.Score), 0.f, Y, 26.f, DrillWhite, 0);
	Y += 30.f * S;
	AddDrillRun(FString::Printf(TEXT("%.1f s  -  par %.0f s"), State.TimeTaken, Drill.Par), 0.f, Y, 19.f, DrillMuted, 0);
	Y += 32.f * S;

	for (const FDrillResultLine& Row : State.ResultLines)
	{
		AddDrillRun(Row.Label, -Edge, Y, 19.f, DrillMuted, -1);
		AddDrillRun(Row.Value, Edge, Y, 19.f, DrillWhite, 1);
		Y += RowHeight * S;
	}
	Y += 8.f * S;
	DrillHud.RuleY = Y;
	Y += 10.f * S;

	if (PC && State.AttemptId > 0 && PC->GetDrillOutcomeAttempt() == State.AttemptId)
	{
		const FDrillRecordOutcome& Outcome = PC->GetDrillOutcome();
		AddDrillRun(FString::Printf(TEXT("Best %d"), Outcome.BestScore), -Edge, Y, 19.f, DrillWhite, -1);
		const int32 Delta = State.Score - Outcome.PreviousBestScore;
		AddDrillRun(Outcome.bHadPreviousBest ? FString::Printf(TEXT("%s%d vs your best"), Delta > 0 ? TEXT("+") : TEXT(""), Delta) : FString(TEXT("First result")),
			Edge, Y, 19.f, Outcome.bHadPreviousBest && Delta > 0 ? DrillAmber : DrillMuted, 1);
		Y += 28.f * S;
	}
	if (!State.ReasonLine.IsEmpty())
	{
		Y = AddDrillText(State.ReasonLine, Y, 20.f, ResultsWidth - 2.f * ResultsMargin, DrillWhite) + 8.f * S;
	}

	FString Actions = DrillHud.bGamepad ? TEXT("[X] RETRY") : TEXT("[{ReloadVent}] RETRY");
	if (State.bHasNextDrill)
	{
		Actions += DrillHud.bGamepad ? TEXT(" - [D-Pad Up] NEXT DRILL") : TEXT(" - [{Interact}] NEXT DRILL");
	}
	Actions += DrillHud.bGamepad ? TEXT(" - [Menu] MENU") : TEXT(" - [Esc] MENU");
	Y = AddDrillText(Actions, Y + 4.f * S, 22.f, ResultsWidth - 2.f * ResultsMargin, DrillWhite);
	DrillHud.BlockHeight = Y + 18.f * S;
}

// ---- Drawing ----

void AShieldbreakHUD::DrawDrillRun(const FDrillTextRun& Run, float X, float Y)
{
	FlushTris();
	FCanvasTextItem Item(FVector2D(X, Y) + Run.Offset, Run.Text, GEngine->GetMediumFont(), Run.Color);
	Item.Scale = FVector2D(Run.Scale, Run.Scale);
	Item.EnableShadow(FLinearColor(0.f, 0.f, 0.f, 0.8f));
	Canvas->DrawItem(Item);
}

const AShieldbreakDrillDirector* AShieldbreakHUD::PollDrill(const AShieldbreakCharacter* Character)
{
	const float Now = LocalTime();
	if (Now >= DrillHud.NextPollTime)
	{
		DrillHud.NextPollTime = Now + ShieldbreakHUDDrillsPrivate::PollSeconds;
		if (!DrillHud.Director.IsValid())
		{
			DrillHud.Director = AShieldbreakDrillDirector::Find(GetWorld());
			DrillHud.bValid = false;
			DrillHud.bHeardAny = false;
		}
		uint32 Hash = 0;
		if (const UShieldbreakInputSet* Inputs = UShieldbreakInputSet::Get())
		{
			for (const FShieldbreakKeyBinding& Binding : Inputs->GetBindings())
			{
				Hash = HashCombine(Hash, GetTypeHash(Binding.Key));
			}
		}
		const bool bTips = ShieldbreakSettings::GetShowTips();
		DrillHud.bValid &= Hash == DrillHud.BindingHash && bTips == DrillHud.bTips;
		DrillHud.BindingHash = Hash;
		DrillHud.bTips = bTips;
	}
	// Between lives the last device stays.
	const bool bGamepad = Character ? Character->IsUsingGamepadLook() : DrillHud.bGamepad;
	DrillHud.bValid &= bGamepad == DrillHud.bGamepad;
	DrillHud.bGamepad = bGamepad;
	return DrillHud.Director.Get();
}

void AShieldbreakHUD::DrawDrill(AShieldbreakCharacter* Character, AShieldbreakPlayerController* PC)
{
	using namespace ShieldbreakHUDDrillsPrivate;
	const AShieldbreakDrillDirector* Director = PollDrill(Character);
	const FDrillDefinition* Drill = Director ? ShieldbreakDrillCatalog::Find(Director->GetHudState().DrillId) : nullptr;
	if (!Drill || Director->GetState() == EDrillState::None || !GEngine)
	{
		return;
	}
	const FDrillHudState& State = Director->GetHudState();
	if (State.bDuelInProgress) { return; }
	const int32 Outcome = PC ? PC->GetDrillOutcomeAttempt() : 0;
	if (!DrillHud.bValid || DrillHud.Revision != Director->GetHudRevision() || DrillHud.OutcomeAttempt != Outcome || DrillHud.LaidOutScale != S)
	{
		DrillHud.Runs.Reset();
		if (State.IsShowingResults())
		{
			LayOutDrillResults(*Drill, State, PC);
		}
		else
		{
			LayOutDrillPrompt(*Drill, State);
		}
		DrillHud.bValid = true;
		DrillHud.Revision = Director->GetHudRevision();
		DrillHud.OutcomeAttempt = Outcome;
		DrillHud.LaidOutScale = S;
		DrillHud.ClockSeconds = INDEX_NONE;
		DrillHud.MarkerMeters = INDEX_NONE;
	}
	PlayDrillCues(State);

	if (State.bShowMarker)
	{
		DrawDrillMarker(State.MarkerLocation);
	}
	// The controls card and the scoreboard use the same part of the screen.
	if (PC && (PC->IsHelpVisible() || PC->IsScoreboardVisible()))
	{
		return;
	}
	if (State.IsShowingResults())
	{
		DrawDrillResults(State);
		return;
	}
	const float Top = Canvas->ClipY * PromptTop;
	DrawDrillClock(*Drill, State, Top - 30.f * S);
	for (const FDrillTextRun& Run : DrillHud.Runs)
	{
		DrawDrillRun(Run, Canvas->ClipX * 0.5f, Top);
	}
}

void AShieldbreakHUD::DrawDrillClock(const FDrillDefinition& Drill, const FDrillHudState& State, float Y)
{
	using namespace ShieldbreakHUDDrillsPrivate;
	const bool bCountdown = State.State == EDrillState::Countdown;
	int32 Seconds = 0;
	if (State.State == EDrillState::Running)
	{
		const float Elapsed = FMath::Max(0.f, ServerTime() - State.RunStartServerTime);
		// Time left if the drill has a limit, otherwise time taken.
		Seconds = State.TimeLimit > 0.f ? FMath::Max(0, FMath::CeilToInt(State.TimeLimit - Elapsed)) : FMath::FloorToInt(Elapsed);
	}
	if (Seconds != DrillHud.ClockSeconds)
	{
		DrillHud.ClockSeconds = Seconds;
		FString Status = Drill.Name.ToString().ToUpper();
		if (bCountdown)
		{
			Status = FString::FromInt(State.CountdownValue);
		}
		else if (State.State == EDrillState::Running)
		{
			Status = FString::Printf(TEXT("%s  -  STEP %d / %d  -  %s"), *Status, State.StepIndex + 1, State.StepCount, *FormatClock(Seconds));
		}
		// Made by the same helper as the rest, then taken out of the list because it changes more often.
		AddDrillRun(Status, 0.f, 0.f, bCountdown ? 84.f : SecondaryLine, bCountdown ? DrillAmber : DrillMuted, 0);
		DrillHud.Clock = DrillHud.Runs.Pop();
	}
	DrawDrillRun(DrillHud.Clock, Canvas->ClipX * 0.5f, bCountdown ? Canvas->ClipY * 0.3f : Y);
}

void AShieldbreakHUD::DrawDrillMarker(const FVector& WorldLocation)
{
	using namespace ShieldbreakHUDDrillsPrivate;
	if (!PlayerOwner || !PlayerOwner->PlayerCameraManager)
	{
		return;
	}
	const FVector CameraLocation = PlayerOwner->PlayerCameraManager->GetCameraLocation();
	const FVector CameraForward = PlayerOwner->PlayerCameraManager->GetCameraRotation().Vector();
	const FVector Screen = Project(WorldLocation);

	// Off-screen or behind: held at the screen edge in the right direction, like the objective markers.
	const float Margin = 40.f * S;
	float X = static_cast<float>(Screen.X);
	float Y = static_cast<float>(Screen.Y);
	if (FVector::DotProduct(WorldLocation - CameraLocation, CameraForward) <= 0.0)
	{
		X = Canvas->ClipX - X;
		Y = Canvas->ClipY - Margin;
	}
	X = FMath::Clamp(X, Margin, Canvas->ClipX - Margin);
	Y = FMath::Clamp(Y, Margin, Canvas->ClipY - Margin);

	const float Size = 9.f * S;
	Line(X, Y - Size, X + Size, Y, DrillAmber, 2.f * S);
	Line(X + Size, Y, X, Y + Size, DrillAmber, 2.f * S);
	Line(X, Y + Size, X - Size, Y, DrillAmber, 2.f * S);
	Line(X - Size, Y, X, Y - Size, DrillAmber, 2.f * S);

	const int32 Meters = FMath::RoundToInt(static_cast<float>(FVector::Dist(CameraLocation, WorldLocation)) / 100.f);
	if (Meters != DrillHud.MarkerMeters)
	{
		DrillHud.MarkerMeters = Meters;
		AddDrillRun(FString::Printf(TEXT("%dm"), Meters), 0.f, 0.f, 16.f, DrillAmber, 0);
		DrillHud.Marker = DrillHud.Runs.Pop();
	}
	DrawDrillRun(DrillHud.Marker, X, Y + 12.f * S);
}

void AShieldbreakHUD::DrawDrillResults(const FDrillHudState& State)
{
	using namespace ShieldbreakHUDDrillsPrivate;
	const float CX = Canvas->ClipX * 0.5f;
	const float Top = Canvas->ClipY * ResultsTop;
	const float W = ResultsWidth * S;
	Box(CX - W * 0.5f, Top, W, DrillHud.BlockHeight, DrillInk);
	Box(CX - W * 0.5f, Top, W, 3.f * S, DrillAmber);
	Box(CX - W * 0.5f + ResultsMargin * S, Top + DrillHud.RuleY, W - 2.f * ResultsMargin * S, FMath::Max(1.f, S), FLinearColor(1.f, 1.f, 1.f, 0.2f));

	// A check or an X beside the word, both amber.
	const float MX = CX - 112.f * S;
	const float MY = Top + 66.f * S;
	const float R = 10.f * S;
	if (State.State == EDrillState::Passed)
	{
		Line(MX - R, MY, MX - R * 0.25f, MY + R * 0.75f, DrillAmber, 4.f * S);
		Line(MX - R * 0.25f, MY + R * 0.75f, MX + R, MY - R * 0.75f, DrillAmber, 4.f * S);
	}
	else
	{
		Line(MX - R, MY - R, MX + R, MY + R, DrillAmber, 4.f * S);
		Line(MX - R, MY + R, MX + R, MY - R, DrillAmber, 4.f * S);
	}

	// Three stars, drawn in one batch: each is five points around a pentagon.
	for (int32 Star = 0; Star < 3; ++Star)
	{
		const FVector2D Center(CX + (Star - 1) * 40.f * S, Top + DrillHud.StarsY);
		const FLinearColor Color = Star < State.Stars ? DrillAmber : FLinearColor(1.f, 1.f, 1.f, 0.16f);
		auto Point = [&Center](int32 Index, float Radius)
		{
			const float Angle = FMath::DegreesToRadians(-90.f + 36.f * Index);
			return Center + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Radius;
		};
		const float Outer = 15.f * S;
		const float Inner = 6.2f * S;
		for (int32 Tip = 0; Tip < 10; Tip += 2)
		{
			AddTri(Point(Tip, Outer), Point(Tip + 1, Inner), Point(Tip - 1, Inner), Color);
			AddTri(Center, Point(Tip - 1, Inner), Point(Tip + 1, Inner), Color);
		}
	}

	for (const FDrillTextRun& Run : DrillHud.Runs)
	{
		DrawDrillRun(Run, CX, Top);
	}
}

void AShieldbreakHUD::PlayDrillCues(const FDrillHudState& State)
{
	const uint8 NewState = static_cast<uint8>(State.State);
	const bool bChangedState = NewState != DrillHud.HeardState;
	if (DrillHud.bHeardAny)
	{
		if (State.State == EDrillState::Countdown && (bChangedState || State.CountdownValue != DrillHud.HeardCount))
		{
			FShieldbreakSFX::Play2D(this, EShieldbreakSound::HitMarker, 0.7f, 0.8f);
		}
		else if (State.State == EDrillState::Running && bChangedState)
		{
			FShieldbreakSFX::Play2D(this, EShieldbreakSound::HitMarker, 1.f, 1.3f);
		}
		else if (State.State == EDrillState::Running && State.StepIndex != DrillHud.HeardStep)
		{
			FShieldbreakSFX::Play2D(this, EShieldbreakSound::HitMarker, 1.f, 1.f);
		}
		else if (State.State == EDrillState::Passed && bChangedState)
		{
			FShieldbreakSFX::Play2D(this, EShieldbreakSound::KillMarker);
		}
		else if (State.State == EDrillState::Failed && bChangedState)
		{
			FShieldbreakSFX::Play2D(this, EShieldbreakSound::HitMarker, 0.7f, 0.5f);
		}
	}
	DrillHud.bHeardAny = true;
	DrillHud.HeardState = NewState;
	DrillHud.HeardStep = State.StepIndex;
	DrillHud.HeardCount = State.CountdownValue;
}
