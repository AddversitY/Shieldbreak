#include "Game/ShieldbreakBuildInfo.h"

#include "HAL/PlatformProperties.h"
#include "Misc/Crc.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

const FString& ShieldbreakBuildInfo::GetLabel()
{
	static const FString Label = []() -> FString
	{
		// Packaging leaves a stamp in the source tree. Never use it for editor or -game sessions.
		FString Stamp;
		if (FPlatformProperties::RequiresCookedData() &&
			FFileHelper::LoadFileToString(Stamp, *(FPaths::ProjectContentDir() / TEXT("Splash/BuildStamp.txt"))))
		{
			Stamp.TrimStartAndEndInline();
			if (!Stamp.IsEmpty())
			{
				return Stamp;
			}
		}
		return TEXT("dev");
	}();
	return Label;
}

uint32 ShieldbreakBuildInfo::GetNetworkVersion()
{
	constexpr uint32 DevVersion = 0x53424456u;
	const FString& Label = GetLabel();
	if (Label == TEXT("dev"))
	{
		return DevVersion;
	}

	// Reserve the development value even if a stamped build happens to hash to it.
	const uint32 Version = FCrc::StrCrc32(*Label);
	return Version == DevVersion ? DevVersion + 1u : Version;
}
