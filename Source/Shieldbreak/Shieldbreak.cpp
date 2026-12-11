#include "Shieldbreak.h"

#include "Game/ShieldbreakShaderPrep.h"
#include "Modules/ModuleManager.h"

DEFINE_LOG_CATEGORY(LogShieldbreak);

class FShieldbreakModule : public FDefaultGameModuleImpl
{
public:
	virtual void StartupModule() override
	{
		// Logs first-launch shader/PSO preparation in game builds (docs/RELEASE.md, first-launch shader compile).
		ShieldbreakShaderPrep::StartWatch();
	}
};

IMPLEMENT_PRIMARY_GAME_MODULE(FShieldbreakModule, Shieldbreak, "Shieldbreak");
