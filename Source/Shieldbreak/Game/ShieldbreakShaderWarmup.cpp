#include "Game/ShieldbreakShaderWarmup.h"

#include "Shieldbreak.h"
#include "Containers/Ticker.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/App.h"
#include "Misc/PackageName.h"
#include "ShaderPipelineCache.h"
#include "UObject/SoftObjectPath.h"
#if WITH_EDITOR
#include "ShaderCompiler.h"
#endif

namespace ShieldbreakWarmupPrivate
{
	constexpr double MaxWaitSeconds = 45.0;
	constexpr double QuietSeconds = 0.25;
	bool bStarted = false;
	float Progress = 1.f;
	double Deadline = 0.0;
	double IdleSince = 0.0;
	uint32 PeakJobs = 0;
	TSharedPtr<FStreamableHandle> Load;
	FTSTicker::FDelegateHandle Ticker;
	IConsoleVariable* ResourcePrecache = nullptr;

	void RestorePrecache()
	{
		if (ResourcePrecache)
		{
			ResourcePrecache->Set(0, ECVF_SetByConstructor);
			ResourcePrecache = nullptr;
		}
	}

	void Poll()
	{
		if (Progress >= 1.f)
		{
			return;
		}

		const double Now = FPlatformTime::Seconds();
		if (Now >= Deadline)
		{
			UE_LOG(LogShieldbreak, Warning, TEXT("Keel warmup exceeded %.0fs. Allowing Play while work finishes."), MaxWaitSeconds);
		}
		else if (Load && !Load->HasLoadCompleted())
		{
			Progress = FMath::Max(Progress, 0.5f * Load->GetLoadProgress());
			return;
		}
		else
		{
			RestorePrecache();
			uint32 Pending = FShaderPipelineCache::NumPrecompilesRemaining();
#if WITH_EDITOR
			if (GShaderCompilingManager)
			{
				Pending += static_cast<uint32>(FMath::Max(0, GShaderCompilingManager->GetNumRemainingJobs()));
			}
#endif
			PeakJobs = FMath::Max(PeakJobs, Pending);
			const float Fraction = PeakJobs ? 1.f - static_cast<float>(Pending) / PeakJobs : 0.f;
			Progress = FMath::Max(Progress, 0.5f + 0.49f * Fraction);
			// PostLoad can enqueue more work on subsequent frames. Require a quiet interval.
			if (Pending > 0)
			{
				IdleSince = 0.0;
				return;
			}
			if (IdleSince == 0.0)
			{
				IdleSince = Now;
			}
			if (Now - IdleSince < QuietSeconds)
			{
				return;
			}
		}

		RestorePrecache();
		Load.Reset();
		Progress = 1.f;
	}
}

void ShieldbreakShaderWarmup::Start()
{
	using namespace ShieldbreakWarmupPrivate;
	if (bStarted || IsRunningCommandlet() || IsRunningDedicatedServer() || !FApp::CanEverRender()
		|| !UAssetManager::IsInitialized())
	{
		return;
	}
	bStarted = true;
	Deadline = FPlatformTime::Seconds() + MaxWaitSeconds;
	Progress = 0.f;

	// A bare menu has no arena components. Stream representative surfaces, shell and Fab
	// meshes so their materials and resource PSOs are requested before sampling the queues.
	TArray<FSoftObjectPath> Paths;
	for (const TCHAR* Package : {
		TEXT("/Game/Shieldbreak/Art/Keel/MI_SB_KeelMauve"),
		TEXT("/Game/Shieldbreak/Art/Keel/MI_SB_KeelMauveDark"),
		TEXT("/Game/Shieldbreak/Art/Keel/MI_SB_KeelPlate"),
		TEXT("/Game/Shieldbreak/Art/Keel/MI_SB_KeelFrame"),
		TEXT("/Game/Shieldbreak/Art/Keel/MI_SB_KeelDeck"),
		TEXT("/Game/Shieldbreak/Art/Keel/MI_SB_KeelPulse"),
		TEXT("/Game/Shieldbreak/Art/Keel/MI_SB_KeelWindowGlass"),
		TEXT("/Game/Shieldbreak/Art/Keel/M_SB_KeelDeepSpace"),
		TEXT("/Game/Shieldbreak/Art/MapKit/SM_SB_Kit_KeelShell_WallBay"),
		TEXT("/Game/Shieldbreak/Art/MapKit/SM_SB_Kit_KeelShell_ReactorCell"),
		TEXT("/Game/Shieldbreak/Art/MapKit/SM_SB_Kit_AlienPod"),
		TEXT("/Game/Shieldbreak/Art/MapKit/SM_SB_Kit_AlienPanel"),
		TEXT("/Game/Modular_Scifi_Mechanic_Base/Mesh/SM/SRTUCTURE/WALL/SM_WALL_12"),
		TEXT("/Game/Modular_Scifi_Mechanic_Base/Mesh/SM/SRTUCTURE/CEILING/SM_CEILING_05"),
		TEXT("/Game/Modular_Scifi_Mechanic_Base/Mesh/SM/SRTUCTURE/FLOOR/SM_FLOOR_08"),
		TEXT("/Game/StarterBundle/ModularSci_Int/Meshes/SM_FloorPanel_D"),
		TEXT("/Game/StarterBundle/ModularScifiProps/Meshes/SM_Floor_B") })
	{
		// The git-ignored packs are optional in development worktrees.
		if (FPackageName::DoesPackageExist(Package))
		{
			Paths.Emplace(FString(Package) + TEXT(".") + FPackageName::GetShortName(Package));
		}
	}

	if (!Paths.IsEmpty())
	{
		// Change only the engine default during PostLoad. Respect explicit project/command-line overrides.
		IConsoleVariable* Resources = IConsoleManager::Get().FindConsoleVariable(TEXT("r.PSOPrecache.Resources"));
		if (Resources && Resources->GetInt() == 0 && (Resources->GetFlags() & ECVF_SetByMask) == ECVF_SetByConstructor)
		{
			Resources->Set(1, ECVF_SetByConstructor);
			ResourcePrecache = Resources;
		}
		Load = UAssetManager::GetStreamableManager().RequestAsyncLoad(MoveTemp(Paths), FStreamableDelegate());
	}

	// Finish and release resources even if the menu never queries progress.
	Ticker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([](float)
	{
		return !ShieldbreakShaderWarmup::IsReady();
	}), 0.1f);
}

bool ShieldbreakShaderWarmup::IsReady()
{
	return GetProgress() >= 1.f;
}

float ShieldbreakShaderWarmup::GetProgress()
{
	ShieldbreakWarmupPrivate::Poll();
	return ShieldbreakWarmupPrivate::Progress;
}

void ShieldbreakShaderWarmup::Shutdown()
{
	FTSTicker::RemoveTicker(ShieldbreakWarmupPrivate::Ticker);
	ShieldbreakWarmupPrivate::RestorePrecache();
	ShieldbreakWarmupPrivate::Load.Reset();
}
