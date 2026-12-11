#include "Game/ShieldbreakShaderPrep.h"

#include "Shieldbreak.h"
#include "Containers/Ticker.h"
#include "CoreGlobals.h"
#include "HAL/PlatformTime.h"
#include "Misc/App.h"
#include "Misc/CoreMisc.h"
#include "PipelineStateCache.h"
#include "ShaderPipelineCache.h"

namespace ShieldbreakShaderPrep
{
	int32 PendingWork()
	{
		if (!FApp::CanEverRender())
		{
			return 0;
		}
		// Includes PipelineStateCache::NumActivePrecacheRequests(), so it is not added again here.
		return static_cast<int32>(FShaderPipelineCache::NumPrecompilesRemaining());
	}

	void StartWatch()
	{
		static bool bStarted = false;
		if (bStarted || GIsEditor || IsRunningCommandlet() || IsRunningDedicatedServer() || !FApp::CanEverRender())
		{
			return;
		}
		bStarted = true;

		struct FSpan
		{
			double BusySince = -1.0;
			int32 Peak = 0;
			int32 Count = 0;
		};
		TSharedRef<FSpan> Span = MakeShared<FSpan>();
		// Polled a few times a second on the core ticker, so it keeps running across map travel.
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Span](float)
		{
			const int32 Pending = PendingWork();
			const double Now = FPlatformTime::Seconds();
			if (Pending > 0)
			{
				if (Span->BusySince < 0.0)
				{
					Span->BusySince = Now;
					Span->Peak = 0;
					UE_LOG(LogShieldbreak, Log, TEXT("ShaderPrep: busy, %d pending (%.1f s after start, PSO precaching %s)"),
						Pending, Now - GStartTime, PipelineStateCache::IsPSOPrecachingEnabled() ? TEXT("on") : TEXT("off"));
				}
				Span->Peak = FMath::Max(Span->Peak, Pending);
			}
			else if (Span->BusySince >= 0.0)
			{
				++Span->Count;
				UE_LOG(LogShieldbreak, Log, TEXT("ShaderPrep: idle after %.2f s busy (span %d, peak %d pending, %.1f s after start)"),
					Now - Span->BusySince, Span->Count, Span->Peak, Now - GStartTime);
				Span->BusySince = -1.0;
			}
			return true;
		}), 0.25f);
	}
}
