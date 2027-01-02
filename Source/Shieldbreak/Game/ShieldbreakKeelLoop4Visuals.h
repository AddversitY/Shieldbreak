#pragma once

#include "CoreMinimal.h"

struct FShieldbreakMapLayout;
class UInstancedStaticMeshComponent;

namespace ShieldbreakKeelLoop4Visuals
{
	/** Append arena-local cube transforms before Loop 3 registers its non-colliding inlay batches. */
	void Apply(const FShieldbreakMapLayout& Layout, bool bSmoothFlights, const TArray<UInstancedStaticMeshComponent*>& Sets,
		TArray<FTransform>& Graphite, TArray<FTransform>& Platinum);
}
