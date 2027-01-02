#include "Game/ShieldbreakKeelLoop3Visuals.h"

#include "Shieldbreak.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Game/ShieldbreakArena.h"
#include "Game/ShieldbreakKeelLayout.h"
#include "Game/ShieldbreakKeelLoop4Visuals.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace ShieldbreakKeelLoop3VisualsPrivate
{
	// All dimensions in cm. Keep the face's depth scale, including the shortened cowls above old flank stairs.
	struct FInlays
	{
		TArray<FTransform> Graphite;
		TArray<FTransform> Platinum;
		TArray<FTransform> Amber;

		static void Bar(TArray<FTransform>& Group, const FTransform& Frame, const FVector& Center, const FVector& Size)
		{
			Group.Add(FTransform(Frame.GetRotation(), Frame.TransformPosition(Center), Frame.GetScale3D() * Size / 100.0));
		}

		void Portal(const FTransform& Face)
		{
			// build_keel_shell_kit.py: face at Y 62, crown at Z 354..404, sill top at 3.
			// Match the original sill light's 3.5 cm top without crossing its line at Y 10.
			const bool bWhite = Face.GetLocation().X < 0.0;
			Bar(Graphite, Face, FVector(0, 62, 374), FVector(188, 4, 18));
			Bar(Graphite, Face, FVector(0, 34, 2.6), FVector(188, 16, 1.2));
			if (bWhite)
			{
				Bar(Platinum, Face, FVector(0, 64, 374), FVector(124, 2, 9));
				Bar(Platinum, Face, FVector(0, 34, 3), FVector(124, 8, 1));
			}
			for (const double Sign : { -1.0, 1.0 })
			{
				// White has amber end stops. On Black they become two distinct bars with a dark centre.
				const double X = Sign * (bWhite ? 78.0 : 56.0);
				const double Width = bWhite ? 12.0 : 56.0;
				Bar(Amber, Face, FVector(X, 64, 374), FVector(Width, 2, 9));
				Bar(Amber, Face, FVector(X, 34, 3), FVector(Width, 8, 1));

				// Short returns on the outer plate, outside the 500 cm opening and below the sightline.
				Bar(Graphite, Face, FVector(Sign * 276, 62, 76), FVector(18, 4, 112));
				Bar(bWhite ? Platinum : Amber, Face, FVector(Sign * 276, 64, 76), FVector(8, 2, bWhite ? 96 : 44));
			}
		}

		void Flight(const FShieldbreakMapRamp& Ramp, bool bSteps, uint32 Flags)
		{
			if (Ramp.Style != FName(TEXT("ramp")))
			{
				return; // Keep the two crane arms clear.
			}
			const FVector Low = Ramp.Start.Z < Ramp.End.Z ? Ramp.Start : Ramp.End;
			const FVector High = Ramp.Start.Z < Ramp.End.Z ? Ramp.End : Ramp.Start;
			const FVector Climb = High - Low;
			const double Length = Climb.Size();
			if (Length < 200.0 || Climb.Z < 1.0)
			{
				return;
			}

			TArray<FTransform>& Side = High.X < 0.0 ? Platinum : Amber;
			const double Edge = Ramp.Width * 0.5 - 52.0;
			if (bSteps)
			{
				// Match BuildKeelPackKit's 15 cm maximum rise and half-cm lift. The AlienStep nose
				// band spans 30..52 of its 102 units. Sit on that band at the foot and on the last flat tread.
				const int32 Steps = FMath::CeilToInt(Climb.Z / 15.0);
				const double Rise = Climb.Z / Steps;
				const double Tread = FVector::Dist2D(Low, High) / Steps;
				const FRotator Turn = FVector(Climb.X, Climb.Y, 0).Rotation();
				for (const double Sign : { -1.0, 1.0 })
				{
					Bar(Side, FTransform(Turn, Low), FVector(0, Sign * Edge, 0.5 + Rise * 0.4), FVector(1.6, 54, 2.5));
					Bar(Side, FTransform(Turn, High), FVector(-Tread * 0.5, Sign * Edge, 0.5), FVector(9, 54, 1.6));
				}
			}
			else
			{
				// Without the local pack, Cladding lays FloorMetal2 at +1 along the slope normal.
				// Two inlaid rails with short returns at either end. Never draw a line across the path.
				const FTransform Slope(Climb.Rotation(), Low);
				for (const double Sign : { -1.0, 1.0 })
				{
					Bar(Side, Slope, FVector(Length * 0.5, Sign * (Edge + 24), 1), FVector(Length - 130, 5, 1.6));
					for (const double X : { 48.0, Length - 48.0 })
					{
						Bar(Side, Slope, FVector(X, Sign * Edge, 1), FVector(9, 54, 1.6));
					}
				}
			}

			// Continue along the open edge of B2's 8 m balcony to lead the eye round the turn.
			// Leave the existing Breach curb cap alone. This line sits inboard on the flat deck.
			if ((Flags & SBKeelBit_B2_FlankBalcony) && High.GetAbs().Equals(FVector(2000, 2180, 350), 1.0))
			{
				const FVector Offset(FMath::Sign(High.X) * 380, FMath::Sign(High.Y) * 122, 1);
				Bar(Side, FTransform(High), Offset, FVector(660, 6, 2));
			}
		}
	};

	UMaterialInstanceDynamic* Finish(AShieldbreakArena& Arena, UMaterialInterface* Surface,
		const FLinearColor& Base, const FLinearColor& Emission)
	{
		UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(Surface, &Arena);
		if (Material)
		{
			Material->SetVectorParameterValue(TEXT("BaseColor"), Base);
			Material->SetVectorParameterValue(TEXT("EmissiveColor"), Emission);
			Material->SetScalarParameterValue(TEXT("EmissiveStrength"), 1.f);
			Material->SetScalarParameterValue(TEXT("Metallic"), 0.35f);
			Material->SetScalarParameterValue(TEXT("Roughness"), 0.52f);
		}
		return Material;
	}

	void Place(AShieldbreakArena& Arena, UStaticMesh* Cube, const TCHAR* Name, UMaterialInterface* Material,
		const TArray<FTransform>& Instances)
	{
		if (Instances.IsEmpty())
		{
			return;
		}
		auto* Set = NewObject<UInstancedStaticMeshComponent>(&Arena, FName(Name), RF_Transient);
		Set->SetNetAddressable();
		Set->SetMobility(EComponentMobility::Static);
		Set->SetStaticMesh(Cube);
		Set->SetMaterial(0, Material);
		Set->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
		Set->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Set->SetGenerateOverlapEvents(false);
		Set->SetCanEverAffectNavigation(false);
		Set->SetCastShadow(false);
		Set->bAffectDistanceFieldLighting = false;
		Set->SetVisibleInRayTracing(false);
		Set->SetupAttachment(Arena.GetRootComponent());
		for (const FTransform& Instance : Instances)
		{
			Set->AddInstance(Instance);
		}
		Set->RegisterComponent();
		Arena.AddInstanceComponent(Set);
	}
}

void ShieldbreakKeelLoop3Visuals::Apply(AShieldbreakArena& Arena, UStaticMesh* Cube, UMaterialInterface* Surface)
{
	using namespace ShieldbreakKeelLoop3VisualsPrivate;
	if (Arena.GetMapId() != FName(TEXT("Keel")) || Arena.GetNetMode() == NM_DedicatedServer || !Cube || !Surface)
	{
		return;
	}
	for (const TCHAR* Off : { TEXT("SBNoKeelLoop3Visuals"), TEXT("SBNoMapArt"), TEXT("SBNoKeelShell"), TEXT("SBNoKeelAlienSlice") })
	{
		if (FParse::Param(FCommandLine::Get(), Off))
		{
			UE_LOG(LogShieldbreak, Log, TEXT("Keel Loop 3 visuals off (-%s)."), Off);
			return;
		}
	}

	// These are per-arena overrides. Never edit a shared asset or reuse a previous layout's components.
	auto* Graphite = Finish(Arena, Surface, FLinearColor(0.032f, 0.032f, 0.032f), FLinearColor::Black);
	auto* Platinum = Finish(Arena, Surface, FLinearColor(0.32f, 0.32f, 0.31f), FLinearColor(0.24f, 0.24f, 0.23f));
	auto* Amber = Finish(Arena, Surface, FLinearColor(0.22f, 0.11f, 0.03f), FLinearColor(0.48f, 0.21f, 0.04f));
	if (!Graphite || !Platinum || !Amber)
	{
		return;
	}

	FInlays Inlays;
	bool bSteps = false, bHullSlopes = false;
	TArray<UInstancedStaticMeshComponent*> Sets;
	Arena.GetComponents(Sets);
	for (UInstancedStaticMeshComponent* Set : Sets)
	{
		const UStaticMesh* Mesh = Set->GetStaticMesh();
		if (!Mesh || Set->GetInstanceCount() == 0)
		{
			continue;
		}
		const FName Name = Mesh->GetFName();
		if (Name == FName(TEXT("SM_SB_Kit_AlienStep")))
		{
			bSteps = true;
		}
		else if (Name == FName(TEXT("SM_H_FloorMetal2")))
		{
			bHullSlopes = true;
		}
		else if (Name == FName(TEXT("SM_SB_Kit_KeelShell_Portal")))
		{
			// Both faces are already in arena space, including the replicated bridge-door move.
			for (int32 Index = 0; Index < Set->GetInstanceCount(); ++Index)
			{
				FTransform Face;
				if (Set->GetInstanceTransform(Index, Face, false))
				{
					Inlays.Portal(Face);
				}
			}
		}
		// The fallback hull's hot horizontal bands run behind helmets at the bridge exits.
		// Reuse the low-output pearl finish on just the light slots, retaining their housings.
		else if (Name == FName(TEXT("SM_H_WallBand")))
		{
			Set->SetMaterialByName(TEXT("M_HullLight"), Platinum);
		}
		else if (Name == FName(TEXT("SM_H_BandAccent")) || Name == FName(TEXT("SM_H_WallPlate")))
		{
			Set->SetMaterialByName(TEXT("M_HullAmber"), Platinum);
		}
	}
	if (bSteps || bHullSlopes)
	{
		for (const FShieldbreakMapRamp& Ramp : Arena.GetLayout().Ramps)
		{
			Inlays.Flight(Ramp, bSteps, Arena.GetKeelLayoutFlags());
		}
	}
	ShieldbreakKeelLoop4Visuals::Apply(Arena.GetLayout(), bHullSlopes && !bSteps, Sets, Inlays.Graphite, Inlays.Platinum);
	Place(Arena, Cube, TEXT("KeelLoop3Graphite"), Graphite, Inlays.Graphite);
	Place(Arena, Cube, TEXT("KeelLoop3Platinum"), Platinum, Inlays.Platinum);
	Place(Arena, Cube, TEXT("KeelLoop3Amber"), Amber, Inlays.Amber);
	UE_LOG(LogShieldbreak, Log, TEXT("Keel Loop 3 visuals on. Graphite %d, platinum %d, amber %d. Steps %d, hull slopes %d."),
		Inlays.Graphite.Num(), Inlays.Platinum.Num(), Inlays.Amber.Num(), bSteps, bHullSlopes);
}
