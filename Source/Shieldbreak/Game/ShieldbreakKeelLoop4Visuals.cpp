#include "Game/ShieldbreakKeelLoop4Visuals.h"

#include "Shieldbreak.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Game/ShieldbreakMaps.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace ShieldbreakKeelLoop4VisualsPrivate
{
	// Dimensions in cm, using the same 100 cm cube as the Loop 3 rails.
	void Strip(TArray<FTransform>& Group, const FTransform& Frame, const FVector& Center, const FVector& Size)
	{
		Group.Add(FTransform(Frame.GetRotation(), Frame.TransformPosition(Center), Frame.GetScale3D() * Size / 100.0));
	}

	void AddCleats(const FShieldbreakMapRamp& Ramp, TArray<FTransform>& Graphite)
	{
		const FVector Run = Ramp.End - Ramp.Start;
		const double Length = Run.Size();
		const double Span = Ramp.Width - 88.0; // Rails are centred 28 cm in from each edge.
		if (Ramp.Style != FName(TEXT("ramp")) || Length < 200.0 || FMath::Abs(Run.Z) < 1.0 || Span <= 0.0)
		{
			return; // Excludes the crane arms.
		}

		// Match Cladding's local X along the run, even on descending flights. FloorMetal2 tops
		// out at local Z 1. Embed the strips halfway to avoid coplanar faces at grazing angles.
		const FTransform Slope(Run.Rotation(), Ramp.Start);
		constexpr int32 Count = 6;
		for (int32 Index = 1; Index <= Count; ++Index)
		{
			Strip(Graphite, Slope, FVector(Length * Index / (Count + 1), 0, 1), FVector(10, Span, 1.2));
		}
	}

	void AddFanRims(const TArray<UInstancedStaticMeshComponent*>& Sets, TArray<FTransform>& Platinum)
	{
		if (Platinum.IsEmpty())
		{
			return; // Never open a batch just for fan trim.
		}
		for (const UInstancedStaticMeshComponent* Set : Sets)
		{
			const UStaticMesh* Mesh = Set->GetStaticMesh();
			if (!Mesh || Mesh->GetFName() != FName(TEXT("SM_SB_Kit_FanHousing")))
			{
				continue;
			}
			for (int32 Index = 0; Index < Set->GetInstanceCount(); ++Index)
			{
				FTransform Housing;
				if (Set->GetInstanceTransform(Index, Housing, false))
				{
					// build_keel_hero.py: frame faces -Y at -28. Trace the inner lip between
					// the 66 cm opening radius and the hazard stencil starting at Z 70.
					for (const double Sign : { -1.0, 1.0 })
					{
						Strip(Platinum, Housing, FVector(0, -28, Sign * 69), FVector(140, 1.6, 2));
						Strip(Platinum, Housing, FVector(Sign * 69, -28, 0), FVector(2, 1.6, 136));
					}
				}
			}
		}
	}
}

void ShieldbreakKeelLoop4Visuals::Apply(const FShieldbreakMapLayout& Layout, bool bSmoothFlights,
	const TArray<UInstancedStaticMeshComponent*>& Sets, TArray<FTransform>& Graphite, TArray<FTransform>& Platinum)
{
	using namespace ShieldbreakKeelLoop4VisualsPrivate;
	if (FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelLoop4Treads")))
	{
		UE_LOG(LogShieldbreak, Log, TEXT("Keel Loop 4 treads and fan rims off (-SBNoKeelLoop4Treads)."));
		return;
	}

	const int32 InitialGraphite = Graphite.Num();
	const int32 InitialPlatinum = Platinum.Num();
	if (bSmoothFlights)
	{
		for (const FShieldbreakMapRamp& Ramp : Layout.Ramps)
		{
			AddCleats(Ramp, Graphite);
		}
	}
	AddFanRims(Sets, Platinum);
	UE_LOG(LogShieldbreak, Log, TEXT("Keel Loop 4 added %d tread cleats and %d fan rim strips."),
		Graphite.Num() - InitialGraphite, Platinum.Num() - InitialPlatinum);
}
