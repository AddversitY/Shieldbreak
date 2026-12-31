#pragma once

#include "CoreMinimal.h"

/** Game-thread only. Start once at the front end, then poll from the Play button. */
namespace ShieldbreakShaderWarmup
{
	SHIELDBREAK_API void Start();
	SHIELDBREAK_API bool IsReady();
	/** Monotonic estimate in [0, 1]. Reaches 1 on completion or timeout. */
	SHIELDBREAK_API float GetProgress();

	/** Module teardown, including an editor unload during streaming. */
	void Shutdown();
}
