// -SBViewCapture=<view>: benchmark instrumentation, not product code. Holds one named -SBShots camera (for example
// 11_hero_breach with -SBHeroShots on Keel) for a warmup and then a fixed-length CSV profile, and proves the hold:
//  * the named view must exist and its transform must equal the pin given on the command line
//    (-SBViewFrom=x/y/z -SBViewAt=x/y/z, the same From/LookAt pair the view table uses), else no CSV is taken;
//  * every frame of warmup and capture checks the player's view target, the camera actor and the camera manager's
//    final POV against the pin; any wrong or fallback camera FAILs (during warmup it also aborts the capture);
//  * the CSV carries per-frame columns SBViewHold (1 held, 0 not), SBViewErrMm, SBBotControllers and SBBotsAlive,
//    plus metadata naming the view, its transform, the bot count, warmup and frame count.
// Options: -SBCaptureBots=N (default 0), -SBCaptureWarmup=seconds (default 30), -SBCaptureFrames=N (default 9000).
// Report: Saved/Logs/SelfTest-ViewCapture.txt. Driver and validator: Tools/CaptureViewFrameTime.ps1,
// Tools/validate_view_capture.py.

#include "Test/ShieldbreakSelfTest.h"

#include "Shieldbreak.h"
#include "AI/ShieldbreakBotController.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/ShieldbreakArena.h"
#include "Game/ShieldbreakGameMode.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/DateTime.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Misc/ScopeLock.h"
#include "Player/ShieldbreakCharacter.h"
#include "ProfilingDebugging/CsvProfiler.h"

namespace ShieldbreakViewCapturePrivate
{
	/** Bumped whenever the capture method changes; the validator requires base and candidate to match. */
	const TCHAR* const Instrumentation = TEXT("sb-viewcapture-1");
	// The camera actor must sit exactly on the pin; the camera manager's final POV gets a hair of float slack.
	constexpr double ActorLocTolCm = 0.01;
	constexpr double ActorRotTolDeg = 0.001;
	constexpr double PovLocTolCm = 0.1;
	constexpr double PovRotTolDeg = 0.01;

	bool ParseTriple(const TCHAR* Key, FVector& Out)
	{
		FString Text;
		if (!FParse::Value(FCommandLine::Get(), Key, Text))
		{
			return false;
		}
		TArray<FString> Parts;
		Text.ParseIntoArray(Parts, TEXT("/"));
		if (Parts.Num() != 3)
		{
			return false;
		}
		for (const FString& Part : Parts)
		{
			if (!Part.IsNumeric())
			{
				return false;
			}
		}
		Out = FVector(FCString::Atod(*Parts[0]), FCString::Atod(*Parts[1]), FCString::Atod(*Parts[2]));
		return true;
	}

	FString CVarText(const TCHAR* Name)
	{
		const IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(Name);
		return Var ? Var->GetString() : FString(TEXT("missing"));
	}

	FString Vec(const FVector& V)
	{
		return FString::Printf(TEXT("%.3f/%.3f/%.3f"), V.X, V.Y, V.Z);
	}

	FString Rot(const FRotator& R)
	{
		return FString::Printf(TEXT("%.4f/%.4f/%.4f"), R.Pitch, R.Yaw, R.Roll);
	}

	/**
	 * Empty when the profile on disk is the one this capture asked for, else why not. Recorded is the path the profiler
	 * opened, read while capturing (UE clears GetOutputFilename() once the file is written); Finished is the path its
	 * OnCSVProfileFinished delegate reported; Size and LastLine are what is on disk now (Size < 0: no file).
	 */
	FString WrittenCsvProblem(const FString& Recorded, const FString& Finished, const FString& CsvName, const FString& View,
		int32 Frames, int64 Size, const FString& LastLine)
	{
		if (Recorded.IsEmpty())
		{
			return TEXT("profiler named no output file while capturing");
		}
		if (Finished.IsEmpty())
		{
			return TEXT("profiler never reported the file finished");
		}
		if (!Finished.Equals(Recorded, ESearchCase::CaseSensitive))
		{
			return FString::Printf(TEXT("profiler finished %s, not the capture's %s"), *Finished, *Recorded);
		}
		if (!FPaths::GetCleanFilename(Recorded).Equals(CsvName + TEXT(".csv"), ESearchCase::CaseSensitive))
		{
			return FString::Printf(TEXT("%s is not %s.csv (renamed or compressed output)"), *Recorded, *CsvName);
		}
		if (Size <= 0)
		{
			return FString::Printf(TEXT("%s is %s"), *Recorded, Size < 0 ? TEXT("not on disk") : TEXT("empty"));
		}
		if (!LastLine.StartsWith(TEXT("[HasHeaderRowAtEnd],1,"), ESearchCase::CaseSensitive))
		{
			return TEXT("final metadata row missing (file not finalized)");
		}
		const FString Row = LastLine + TEXT(",");
		const FString Wanted[] = {
			FString::Printf(TEXT(",[sbinstrumentation],%s,"), Instrumentation),
			FString::Printf(TEXT(",[sbview],%s,"), *View),
			FString::Printf(TEXT(",[sbframes],%d,"), Frames),
		};
		for (const FString& Want : Wanted)
		{
			if (!Row.Contains(Want, ESearchCase::CaseSensitive))
			{
				return FString::Printf(TEXT("metadata row lacks %s"), *Want.LeftChop(1).RightChop(1));
			}
		}
		return FString();
	}

	/** The file's size (-1 if missing) and its last non-empty line, read from at most the final 256 KB. */
	FString LastCsvLine(const FString& Path, int64& Size)
	{
		Size = IFileManager::Get().FileSize(*Path);
		TUniquePtr<FArchive> Reader(Size > 0 ? IFileManager::Get().CreateFileReader(*Path) : nullptr);
		if (!Reader)
		{
			return FString();
		}
		const int64 Count = FMath::Min<int64>(Size, 256 * 1024);
		TArray<ANSICHAR> Bytes;
		Bytes.SetNumUninitialized(static_cast<int32>(Count));
		Reader->Seek(Size - Count);
		Reader->Serialize(Bytes.GetData(), Count);
		if (Reader->IsError())
		{
			return FString();
		}
		FString Tail = FString::ConstructFromPtrSize(Bytes.GetData(), static_cast<int32>(Count));
		Tail.TrimEndInline();
		int32 Break = INDEX_NONE;
		if (!Tail.FindLastChar(TEXT('\n'), Break))
		{
			return Count == Size ? Tail : FString(); // one line longer than the window: no usable row
		}
		return Tail.Mid(Break + 1);
	}

	struct FState
	{
		FString View;
		FTransform Pin;
		bool bReady = false;      // view found, pin matched, CSV available: capture may run
		bool bAborted = false;
		int32 Bots = 0;
		float Warmup = 30.f;
		int32 Frames = 9000;
		FString CsvName;
		FString CsvFile;          // GetOutputFilename() while capturing; UE resets it after the write
		FString FinishedFile;     // from OnCSVProfileFinished, under FinishedLock (may fire on the CSV thread)
		FCriticalSection FinishedLock;
		FDelegateHandle FinishedHandle;
		int32 Phase = 0;          // 0 warmup, 1 waiting for capture start, 2 capturing, 3 writing file, 4 done
		double PhaseStart = 0.0;
		// Hold bookkeeping, split by warmup and capture.
		int32 WarmupFrames = 0;
		int32 WarmupBad = 0;
		int32 CaptureFrames = 0;
		int32 CaptureBad = 0;
		double MaxLocErr = 0.0;
		double MaxRotErr = 0.0;
		FString FirstBad;
		uint64 StartFrame = 0;
		uint64 EndFrame = 0;
		double StartSeconds = 0.0;
		double EndSeconds = 0.0;
		int32 MinControllers = MAX_int32;
		int32 MaxControllers = -1;
		int32 MinAlive = MAX_int32;
		int32 MaxAlive = -1;
		bool bShotTaken = false;
	};
}

void AShieldbreakSelfTest::BuildViewCaptureSteps(const TArray<TPair<FString, FTransform>>& Views, const FString& Wanted)
{
	using namespace ShieldbreakViewCapturePrivate;
	ModeTag = TEXT("ViewCapture");
	TSharedRef<FState> S = MakeShared<FState>();
	S->View = Wanted;
	FParse::Value(FCommandLine::Get(), TEXT("SBCaptureBots="), S->Bots);
	FParse::Value(FCommandLine::Get(), TEXT("SBCaptureWarmup="), S->Warmup);
	FParse::Value(FCommandLine::Get(), TEXT("SBCaptureFrames="), S->Frames);
	S->Warmup = FMath::Max(S->Warmup, 5.f);
	S->Frames = FMath::Max(S->Frames, 100);
	// Generous bound: warmup, then the capture at a 10 FPS floor, then the file write.
	const float Timeout = S->Warmup + S->Frames / 10.f + 120.f;

	// Counts bot controllers and their living soldiers.
	auto CountBots = [this](int32& Controllers, int32& Alive)
	{
		Controllers = 0;
		Alive = 0;
		for (TActorIterator<AShieldbreakBotController> It(GetWorld()); It; ++It)
		{
			if (!IsValid(*It) || It->IsActorBeingDestroyed())
			{
				continue;
			}
			++Controllers;
			const AShieldbreakCharacter* Soldier = Cast<AShieldbreakCharacter>(It->GetPawn());
			Alive += (Soldier && Soldier->IsAlive()) ? 1 : 0;
		}
	};

	// One frame's hold check: view target, camera actor and the camera manager's final POV against the pin.
	auto Held = [this, S](double& LocErr, double& RotErr, FString& Why) -> bool
	{
		LocErr = 0.0;
		RotErr = 0.0;
		const APlayerController* PC = GetWorld()->GetFirstPlayerController();
		if (!PC || !PC->PlayerCameraManager)
		{
			Why = TEXT("no player controller or camera manager");
			return false;
		}
		const AActor* Target = PC->GetViewTarget();
		if (!ChaseCamera || Target != ChaseCamera)
		{
			Why = FString::Printf(TEXT("view target is %s (fallback camera)"), Target ? *Target->GetName() : TEXT("none"));
			return false;
		}
		const FVector ActorLoc = ChaseCamera->GetActorLocation();
		const FRotator ActorRot = ChaseCamera->GetActorRotation();
		const FVector PovLoc = PC->PlayerCameraManager->GetCameraLocation();
		const FRotator PovRot = PC->PlayerCameraManager->GetCameraRotation();
		const FVector PinLoc = S->Pin.GetLocation();
		const FRotator PinRot = S->Pin.Rotator();
		LocErr = FMath::Max(FVector::Dist(ActorLoc, PinLoc), FVector::Dist(PovLoc, PinLoc));
		const FRotator ActorDelta = (ActorRot - PinRot).GetNormalized();
		const FRotator PovDelta = (PovRot - PinRot).GetNormalized();
		RotErr = FMath::Max(ActorDelta.GetManhattanDistance(FRotator::ZeroRotator), PovDelta.GetManhattanDistance(FRotator::ZeroRotator));
		if (FVector::Dist(ActorLoc, PinLoc) > ActorLocTolCm || !ActorRot.Equals(PinRot, ActorRotTolDeg))
		{
			Why = FString::Printf(TEXT("camera actor moved to %s %s"), *Vec(ActorLoc), *Rot(ActorRot));
			return false;
		}
		if (FVector::Dist(PovLoc, PinLoc) > PovLocTolCm || !PovRot.Equals(PinRot, PovRotTolDeg))
		{
			Why = FString::Printf(TEXT("rendered POV at %s %s"), *Vec(PovLoc), *Rot(PovRot));
			return false;
		}
		return true;
	};

	Steps.Add({ FString::Printf(TEXT("View capture %s"), *Wanted),
		[this, S, Views]()
		{
			Lines.Add(FString::Printf(TEXT("INFO  viewcapture instrumentation=%s"), Instrumentation));
			FString Tag = TEXT("shot");
			FParse::Value(FCommandLine::Get(), TEXT("SBShotTag="), Tag);
			const AShieldbreakArena* Arena = AShieldbreakArena::Find(GetWorld());
			const FString Map = Arena ? Arena->GetMapId().ToString().ToLower() : TEXT("none");
			Lines.Add(FString::Printf(TEXT("INFO  viewcapture tag=%s map=%s view=%s"), *Tag, *Map, *S->View));

			const TPair<FString, FTransform>* Found = Views.FindByPredicate([S](const TPair<FString, FTransform>& V) { return V.Key == S->View; });
			TArray<FString> Names;
			for (const TPair<FString, FTransform>& V : Views)
			{
				Names.Add(V.Key);
			}
			Check(TEXT("View capture: named view exists (no fallback)"), Found != nullptr,
				Found ? S->View : FString::Printf(TEXT("%s not among %s"), *S->View, *FString::Join(Names, TEXT(" "))));

			FVector From, At;
			const bool bPinned = ParseTriple(TEXT("SBViewFrom="), From) && ParseTriple(TEXT("SBViewAt="), At) && !From.Equals(At);
			Check(TEXT("View capture: pin given (-SBViewFrom/-SBViewAt)"), bPinned,
				bPinned ? FString::Printf(TEXT("from %s at %s"), *Vec(From), *Vec(At)) : FString(TEXT("missing or malformed")));
			if (bPinned)
			{
				// Same construction as the view table's AddView, so a matching pin is equal to the last bit.
				S->Pin = FTransform((At - From).Rotation(), From);
				Lines.Add(FString::Printf(TEXT("INFO  viewcapture pin from=%s at=%s loc=%s rot=%s"), *Vec(From), *Vec(At),
					*Vec(S->Pin.GetLocation()), *Rot(S->Pin.Rotator())));
			}
			bool bMatches = false;
			if (Found && bPinned)
			{
				const FTransform& T = Found->Value;
				bMatches = FVector::Dist(T.GetLocation(), S->Pin.GetLocation()) <= ActorLocTolCm && T.Rotator().Equals(S->Pin.Rotator(), ActorRotTolDeg);
				Check(TEXT("View capture: view table transform equals the pin"), bMatches,
					FString::Printf(TEXT("table loc=%s rot=%s"), *Vec(T.GetLocation()), *Rot(T.Rotator())));
			}

#if CSV_PROFILER
			const bool bCsv = FCsvProfiler::Get() != nullptr;
#else
			const bool bCsv = false;
#endif
			Check(TEXT("View capture: CSV profiler is compiled in"), bCsv);
			S->bReady = Found && bPinned && bMatches && bCsv;
			if (!S->bReady)
			{
				S->bAborted = true;
				return;
			}

			if (!ChaseCamera)
			{
				FActorSpawnParameters CameraParams;
				CameraParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
				ChaseCamera = GetWorld()->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), FTransform::Identity, CameraParams);
			}
			ChaseCamera->SetActorTransform(S->Pin);
			if (APlayerController* Viewer = GetWorld()->GetFirstPlayerController())
			{
				Viewer->SetViewTarget(ChaseCamera);
				if (FParse::Param(FCommandLine::Get(), TEXT("SBCleanShots")))
				{
					if (AHUD* Overlay = Viewer->GetHUD()) Overlay->bShowHUD = false;
				}
			}
			// As the -SBShots loop does for any view that isn't an overhead one.
			if (AShieldbreakArena* ViewArena = AShieldbreakArena::Find(GetWorld()))
			{
				ViewArena->SetCeilingHidden(S->View.EndsWith(TEXT("corner")) || S->View.EndsWith(TEXT("top")));
			}
			if (AShieldbreakGameMode* GameMode = GetWorld()->GetAuthGameMode<AShieldbreakGameMode>())
			{
				GameMode->SetBotCount(S->Bots);
			}
			const UCameraComponent* Lens = ChaseCamera->GetCameraComponent();
			Lines.Add(FString::Printf(TEXT("INFO  viewcapture transform loc=%s rot=%s fov=%.2f"), *Vec(ChaseCamera->GetActorLocation()),
				*Rot(ChaseCamera->GetActorRotation()), Lens ? Lens->FieldOfView : -1.f));
			Lines.Add(FString::Printf(TEXT("INFO  viewcapture settings maxfps=%s vsync=%s screenpercentage=%s cleanshots=%d"),
				*CVarText(TEXT("t.MaxFPS")), *CVarText(TEXT("r.VSync")), *CVarText(TEXT("r.ScreenPercentage")),
				FParse::Param(FCommandLine::Get(), TEXT("SBCleanShots")) ? 1 : 0));
			Lines.Add(FString::Printf(TEXT("INFO  viewcapture plan bots=%d warmup=%.1f frames=%d"), S->Bots, S->Warmup, S->Frames));
			S->CsvName = FString::Printf(TEXT("ViewCapture_%s_%s_%s_%s"), *Map, *Tag, *S->View, *FDateTime::Now().ToString(TEXT("%Y%m%d_%H%M%S")));
			S->Phase = 0;
			S->PhaseStart = FPlatformTime::Seconds();
		},
		[this, S, Held, CountBots](float Elapsed)
		{
			if (S->bAborted)
			{
				return true;
			}
#if CSV_PROFILER
			FCsvProfiler* Csv = FCsvProfiler::Get();
			int32 Controllers = 0, Alive = 0;
			CountBots(Controllers, Alive);
			double LocErr = 0.0, RotErr = 0.0;
			FString Why;
			// The first half second lets the camera manager pick up the new view target.
			const bool bCheck = Elapsed > 0.5f && S->Phase <= 2;
			const bool bHeld = !bCheck || Held(LocErr, RotErr, Why);
			if (bCheck)
			{
				S->MaxLocErr = FMath::Max(S->MaxLocErr, LocErr);
				S->MaxRotErr = FMath::Max(S->MaxRotErr, RotErr);
				if (!bHeld && S->FirstBad.IsEmpty())
				{
					S->FirstBad = FString::Printf(TEXT("%s at %.2f s, phase %d"), *Why, Elapsed, S->Phase);
				}
			}

			if (S->Phase == 0)
			{
				if (bCheck)
				{
					++S->WarmupFrames;
					S->WarmupBad += bHeld ? 0 : 1;
				}
				if (!bHeld)
				{
					// Wrong or fallback camera before the profile: no CSV at all.
					S->bAborted = true;
					Check(TEXT("View capture: warmup held the pinned view"), false, S->FirstBad);
					return true;
				}
				if (!S->bShotTaken && Elapsed > 2.5f)
				{
					TakeShot(FString::Printf(TEXT("capture_%s"), *S->View), false); // visual proof, well before the CSV
					S->bShotTaken = true;
				}
				if (Elapsed >= S->Warmup)
				{
					Check(TEXT("View capture: warmup held the pinned view"), S->WarmupBad == 0,
						FString::Printf(TEXT("%d frames over %.1f s"), S->WarmupFrames, Elapsed));
					Lines.Add(FString::Printf(TEXT("INFO  viewcapture warmup seconds=%.2f frames=%d bad=%d"), Elapsed, S->WarmupFrames, S->WarmupBad));
					Lines.Add(FString::Printf(TEXT("INFO  viewcapture bots at capture start requested=%d gamemode=%d controllers=%d alive=%d"), S->Bots,
						GetWorld()->GetAuthGameMode<AShieldbreakGameMode>() ? GetWorld()->GetAuthGameMode<AShieldbreakGameMode>()->GetBotCount() : -1,
						Controllers, Alive));
					const FTransform& P = S->Pin;
					FCsvProfiler::SetMetadata(TEXT("SBInstrumentation"), Instrumentation);
					FCsvProfiler::SetMetadata(TEXT("SBView"), *S->View);
					FCsvProfiler::SetMetadata(TEXT("SBViewLoc"), *Vec(P.GetLocation()));
					FCsvProfiler::SetMetadata(TEXT("SBViewRot"), *Rot(P.Rotator()));
					FCsvProfiler::SetMetadata(TEXT("SBBots"), *FString::FromInt(S->Bots));
					FCsvProfiler::SetMetadata(TEXT("SBWarmupSeconds"), *FString::Printf(TEXT("%.1f"), S->Warmup));
					FCsvProfiler::SetMetadata(TEXT("SBFrames"), *FString::FromInt(S->Frames));
					// The engine's own word that the file is finished; compared with the path recorded while capturing.
					const TWeakPtr<FState> WeakState = S;
					S->FinishedHandle = Csv->OnCSVProfileFinished().AddLambda([WeakState](const FString& Written)
					{
						if (const TSharedPtr<FState> Live = WeakState.Pin())
						{
							FScopeLock Lock(&Live->FinishedLock);
							Live->FinishedFile = Written;
						}
					});
					Csv->BeginCapture(S->Frames, FString(), S->CsvName);
					S->Phase = 1;
					S->PhaseStart = FPlatformTime::Seconds();
				}
				return false;
			}
			if (S->Phase == 1)
			{
				if (FCsvProfiler::IsCapturing())
				{
					S->Phase = 2;
					S->CsvFile = Csv->GetOutputFilename(); // only valid until the write ends
					S->StartFrame = GFrameCounter;
					S->StartSeconds = FPlatformTime::Seconds();
					CSV_EVENT_GLOBAL(TEXT("SBViewHoldStart %s"), *S->View);
				}
				else if (FPlatformTime::Seconds() - S->PhaseStart > 10.0)
				{
					Check(TEXT("View capture: CSV capture started"), false, TEXT("not capturing 10 s after BeginCapture"));
					Csv->OnCSVProfileFinished().Remove(S->FinishedHandle);
					S->bAborted = true;
					return true;
				}
				else
				{
					if (!bHeld)
					{
						++S->CaptureBad; // the pin broke between warmup and the first CSV frame
					}
					return false;
				}
			}
			if (S->Phase == 2)
			{
				if (FCsvProfiler::IsCapturing())
				{
					if (S->CsvFile.IsEmpty())
					{
						S->CsvFile = Csv->GetOutputFilename();
					}
					++S->CaptureFrames;
					S->CaptureBad += bHeld ? 0 : 1;
					S->MinControllers = FMath::Min(S->MinControllers, Controllers);
					S->MaxControllers = FMath::Max(S->MaxControllers, Controllers);
					S->MinAlive = FMath::Min(S->MinAlive, Alive);
					S->MaxAlive = FMath::Max(S->MaxAlive, Alive);
					FCsvProfiler::RecordCustomStat("SBViewHold", CSV_CATEGORY_INDEX_GLOBAL, bHeld ? 1 : 0, ECsvCustomStatOp::Set);
					FCsvProfiler::RecordCustomStat("SBViewErrMm", CSV_CATEGORY_INDEX_GLOBAL, LocErr * 10.0, ECsvCustomStatOp::Set);
					FCsvProfiler::RecordCustomStat("SBBotControllers", CSV_CATEGORY_INDEX_GLOBAL, Controllers, ECsvCustomStatOp::Set);
					FCsvProfiler::RecordCustomStat("SBBotsAlive", CSV_CATEGORY_INDEX_GLOBAL, Alive, ECsvCustomStatOp::Set);
					if (!bHeld)
					{
						CSV_EVENT_GLOBAL(TEXT("SBViewHoldBroken %s"), *Why);
					}
					return false;
				}
				S->EndFrame = GFrameCounter;
				S->EndSeconds = FPlatformTime::Seconds();
				S->Phase = 3;
			}
			if (S->Phase == 3)
			{
				if (Csv->IsWritingFile() || Csv->IsEndCapturePending())
				{
					return false;
				}
				S->Phase = 4;
				Csv->OnCSVProfileFinished().Remove(S->FinishedHandle);
				FString Finished;
				{
					FScopeLock Lock(&S->FinishedLock);
					Finished = S->FinishedFile;
				}
				// GetOutputFilename() is empty by now (UE resets it once the file is written), so the report names the
				// path recorded while capturing, and only after checking the finished file on disk is that capture's.
				int64 CsvBytes = -1;
				const FString LastLine = S->CsvFile.IsEmpty() ? FString() : LastCsvLine(S->CsvFile, CsvBytes);
				const FString CsvProblem = WrittenCsvProblem(S->CsvFile, Finished, S->CsvName, S->View, S->Frames, CsvBytes, LastLine);
				const FString File = S->CsvFile.IsEmpty() ? FString() : FPaths::ConvertRelativePathToFull(S->CsvFile);
				Lines.Add(FString::Printf(TEXT("INFO  viewcapture csv requested=%d frames=%d startframe=%llu endframe=%llu seconds=%.3f file=%s"),
					S->Frames, S->CaptureFrames, S->StartFrame, S->EndFrame, S->EndSeconds - S->StartSeconds, *File));
				Lines.Add(FString::Printf(TEXT("INFO  viewcapture hold frames=%d bad=%d maxlocerrcm=%.4f maxroterrdeg=%.5f first=%s"),
					S->CaptureFrames, S->CaptureBad, S->MaxLocErr, S->MaxRotErr, S->FirstBad.IsEmpty() ? TEXT("none") : *S->FirstBad));
				Lines.Add(FString::Printf(TEXT("INFO  viewcapture bots during capture controllers=%d..%d alive=%d..%d"),
					S->MinControllers, S->MaxControllers, S->MinAlive, S->MaxAlive));
				Check(TEXT("View capture: every captured frame held the pinned view"), S->CaptureBad == 0 && S->CaptureFrames > 0,
					FString::Printf(TEXT("%d of %d frames off the pin%s%s"), S->CaptureBad, S->CaptureFrames,
						S->FirstBad.IsEmpty() ? TEXT("") : TEXT("; first: "), *S->FirstBad));
				Check(TEXT("View capture: bot controllers stayed at the requested count"), S->MinControllers == S->Bots && S->MaxControllers == S->Bots,
					FString::Printf(TEXT("requested %d, saw %d..%d"), S->Bots, S->MinControllers, S->MaxControllers));
				Lines.Add(FString::Printf(TEXT("INFO  viewcapture csvfile bytes=%lld finished=%s"), CsvBytes, Finished.IsEmpty() ? TEXT("none") : *Finished));
				Check(TEXT("View capture: CSV file written"), CsvProblem.IsEmpty() && !File.IsEmpty() && File.Contains(S->CsvName),
					CsvProblem.IsEmpty() ? File : FString::Printf(TEXT("%s; %s"), *CsvProblem, File.IsEmpty() ? TEXT("no path") : *File));
				return true;
			}
			return S->Phase >= 4;
#else
			return true;
#endif
		}, Timeout });
}
