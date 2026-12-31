#include "Shieldbreak.h"

#include "Engine/World.h"
#include "Game/ShieldbreakBuildInfo.h"
#include "Game/ShieldbreakGameMode.h"
#include "Game/ShieldbreakShaderWarmup.h"
#include "Misc/NetworkVersion.h"
#include "Modules/ModuleManager.h"
#include "UObject/UObjectGlobals.h"

DEFINE_LOG_CATEGORY(LogShieldbreak);

class FShieldbreakGameModule final : public FDefaultGameModuleImpl
{
public:
	virtual void StartupModule() override
	{
		FNetworkVersion::GetLocalNetworkVersionOverride.BindStatic(&ShieldbreakBuildInfo::GetNetworkVersion);
		FNetworkVersion::InvalidateNetworkChecksum();

		MenuLoadHandle = FCoreUObjectDelegates::PostLoadMapWithWorld.AddStatic(&StartMenuWarmup);
	}

	virtual void ShutdownModule() override
	{
		FCoreUObjectDelegates::PostLoadMapWithWorld.Remove(MenuLoadHandle);
		ShieldbreakShaderWarmup::Shutdown();
		FNetworkVersion::GetLocalNetworkVersionOverride.Unbind();
		FNetworkVersion::InvalidateNetworkChecksum();
	}

private:
	static void StartMenuWarmup(UWorld* World)
	{
		// Follow the actual game mode decision, including explicit match URLs and -SBSelfTest.
		const AShieldbreakGameMode* Rules = World ? World->GetAuthGameMode<AShieldbreakGameMode>() : nullptr;
		if (Rules && Rules->IsFrontEnd())
		{
			ShieldbreakShaderWarmup::Start();
		}
	}

	FDelegateHandle MenuLoadHandle;
};

IMPLEMENT_PRIMARY_GAME_MODULE(FShieldbreakGameModule, Shieldbreak, "Shieldbreak");
