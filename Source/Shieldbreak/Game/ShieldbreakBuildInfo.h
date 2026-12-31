#pragma once

#include "CoreMinimal.h"

namespace ShieldbreakBuildInfo
{
	/** The package stamp, or "dev" for an unstamped or uncooked build. */
	SHIELDBREAK_API const FString& GetLabel();
	SHIELDBREAK_API uint32 GetNetworkVersion();
}
