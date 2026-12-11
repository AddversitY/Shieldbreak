// First-launch shader preparation (docs/RELEASE.md 1.5).
// Packaged builds ship cooked shaders, but the GPU driver still compiles each pipeline state (PSO) the first time it
// is needed, which is what made the first launch slow. UE's PSO precaching (on, pinned in Config/DefaultEngine.ini)
// compiles them in the background as content loads and holds back drawing a mesh until its PSOs are ready, instead of
// hitching. This counts that outstanding work for the "PREPARING SHADERS" line on the main menu and logs every
// busy -> idle span as "LogShieldbreak: ShaderPrep: ..." so QA can time a cold first launch against a warm one.

#pragma once

#include "CoreMinimal.h"

namespace ShieldbreakShaderPrep
{
	/** Outstanding PSO precache requests and bundled pipeline-cache precompiles; 0 when idle or nothing renders. */
	int32 PendingWork();

	/** Starts the once-per-process watcher that logs busy -> idle spans. Game only: no-op in the editor,
	 *  commandlets (cook) and anything that cannot render. */
	void StartWatch();
}
