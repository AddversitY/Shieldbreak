#include "Game/ShieldbreakKeelArtifacts.h"

#include "Shieldbreak.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Game/ShieldbreakArena.h"
#include "Game/ShieldbreakKeelLoop3Artifacts.h"
#include "Game/ShieldbreakKeelLoop5Declutter.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Visuals/ShieldbreakArt.h"

namespace ShieldbreakKeelArtifactsPrivate
{
	FTransform At(double X, double Y, double Z, float Yaw = 0.f)
	{
		return FTransform(FRotator(0.f, Yaw, 0.f), FVector(X, Y, Z));
	}

	FBox Box(double X0, double Y0, double Z0, double X1, double Y1, double Z1)
	{
		return FBox(FVector(X0, Y0, Z0), FVector(X1, Y1, Z1));
	}
}

// Tools/check_keel_artifacts.py reads the two tables below (and the preview renders use it), so keep one call per line.
const TArray<ShieldbreakKeelArtifacts::FPiece>& ShieldbreakKeelArtifacts::Pieces()
{
	using namespace ShieldbreakKeelArtifactsPrivate;
	static const TArray<FPiece> List = {
		// Over the pod. A lift rider peaks with the head at 1224 along x = 0, so the rib tips only drop lower out past the
		// pod's sides and away from that line. Its rails sit 28 cm up inside the solid ceiling (1500 to 1600).
		{ TEXT("Keelstone"),
			{
				Box(-862, -480, -270, 862, 480, 0),
				Box(-862, -640, -352, -190, -480, 0),
				Box(190, -640, -352, 862, -480, 0),
				Box(-862, 480, -352, -190, 640, 0),
				Box(190, 480, -352, 862, 640, 0),
			},
			{
				At(0, 0, 1528),
			} },
		// Round the centre torn rib of the Breach.
		{ TEXT("Tourniquet"),
			{
				Box(-106, -434, -465, 106, 385, 0),
			},
			{
				At(0, 2650, 1500),
			} },
		// On the Galleries hull behind the reactor ring, above the brain tank at x -392 (its top is at 682).
		{ TEXT("Choir"),
			{
				Box(-506, 0, 0, 506, 153, 786),
			},
			{
				At(0, -3600, 700),
			} },
		// Under each command canopy's lens, over the flag. Small enough to stay clear of B1's top landing (|x| 4600, z 700).
		{ TEXT("Astrolabe"),
			{
				Box(-240, -241, -122, 240, 241, 6),
			},
			{
				At(-4300, 0, 1236),
				At(4300, 0, 1236, 180),
			} },
		// Between each approach deck's two pillars.
		{ TEXT("Semaphore"),
			{
				Box(-56, -444, -174, 56, 444, 212),
			},
			{
				At(-2100, 0, 1170),
				At(2100, 0, 1170, 180),
			} },
		// Over each corner dock, clear of the shell bays' haunches and the lamp at y +-2400. The grapple hangs on the far side.
		{ TEXT("MooringWinch"),
			{
				Box(-362, -192, -526, 387, 224, 0),
			},
			{
				At(-4400, 2860, 1500),
				At(4400, 2860, 1500),
				At(-4400, -2860, 1500, 180),
				At(4400, -2860, 1500, 180),
			} },
	};
	return List;
}

const TArray<ShieldbreakKeelArtifacts::FCamera>& ShieldbreakKeelArtifacts::Cameras()
{
	// Standing eye height (156 cm over the floor) everywhere.
	static const TArray<FCamera> List = {
		{ TEXT("a01_keelstone_deck"), FVector(-1500, 1100, 506), FVector(0, 0, 1060) },
		{ TEXT("a02_keelstone_trench"), FVector(-300, -1550, 156), FVector(0, 0, 1040) },
		{ TEXT("a03_tourniquet_floor"), FVector(-1250, 2230, 156), FVector(0, 2650, 950) },
		{ TEXT("a04_tourniquet_catwalk"), FVector(-620, 3400, 806), FVector(0, 2650, 1090) },
		{ TEXT("a05_choir_ring"), FVector(0, -2540, 156), FVector(0, -3600, 960) },
		{ TEXT("a06_choir_mouth"), FVector(0, -1500, 156), FVector(0, -3600, 800) },
		{ TEXT("a07_astrolabe_deck"), FVector(-4200, -750, 506), FVector(-4300, 0, 1090) },
		{ TEXT("a08_astrolabe_overwatch"), FVector(-4950, 500, 856), FVector(-4300, 0, 1100) },
		{ TEXT("a09_semaphore_window"), FVector(-3250, 250, 506), FVector(-2100, 0, 1080) },
		{ TEXT("a10_semaphore_arm"), FVector(-1150, -50, 581), FVector(-2100, 0, 1110) },
		{ TEXT("a11_winch_spawn"), FVector(-5000, 2400, 506), FVector(-4400, 2860, 1100) },
		{ TEXT("a12_winch_south"), FVector(-4050, -2250, 506), FVector(-4400, -2860, 1150) },
	};
	return List;
}

bool ShieldbreakKeelArtifacts::IsOn(FName MapId)
{
	if (MapId != FName(TEXT("Keel")))
	{
		return false;
	}
	// The clamp holds a torn rib and the astrolabe hangs from a canopy, so the looks without those pieces have neither.
	for (const TCHAR* Off : { TEXT("SBNoKeelArtifacts"), TEXT("SBNoMapArt"), TEXT("SBNoKeelDepth"), TEXT("SBNoKeelShell"), TEXT("SBNoKeelAlienSlice") })
	{
		if (FParse::Param(FCommandLine::Get(), Off))
		{
			return false;
		}
	}
	return true;
}

void ShieldbreakKeelArtifacts::Build(AShieldbreakArena& Arena)
{
	if (Arena.GetNetMode() == NM_DedicatedServer || !IsOn(Arena.GetMapId()))
	{
		return;
	}
	auto Material = [](const TCHAR* Path) { return ShieldbreakArt::Load<UMaterialInterface>(Path); };
	// Bound here and not through ApplyKitSurfaces, which turns M_HullAmber violet on Keel.
	UMaterialInterface* Plate = Material(TEXT("/Game/Shieldbreak/Art/Keel/MI_SB_KeelPlate.MI_SB_KeelPlate"));
	UMaterialInterface* Frame = Material(TEXT("/Game/Shieldbreak/Art/Keel/MI_SB_KeelFrame.MI_SB_KeelFrame"));
	UMaterialInterface* Pulse = FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelPulse")) ? nullptr
		: Material(TEXT("/Game/Shieldbreak/Art/Keel/MI_SB_KeelPulse.MI_SB_KeelPulse"));

	const bool bDeclutter = ShieldbreakKeelLoop5Declutter::IsOn(Arena.GetMapId());
	int32 Kinds = 0, Placed = 0;
	for (const FPiece& Piece : Pieces())
	{
		const FString Name = FString::Printf(TEXT("SM_SB_Kit_KeelArtifact_%s"), Piece.Name);
		UStaticMesh* Mesh = ShieldbreakArt::Load<UStaticMesh>(*FString::Printf(TEXT("/Game/Shieldbreak/Art/MapKit/%s.%s"), *Name, *Name));
		if (!Mesh)
		{
			continue;
		}
		// The same settings as AShieldbreakArena::AddDecoration and the depth kit: a stable name on every machine, static,
		// no collision or navigation, no shadow, and out of Lumen's distance field.
		auto* Set = NewObject<UInstancedStaticMeshComponent>(&Arena, FName(*FString::Printf(TEXT("KeelArtifact_%s"), Piece.Name)), RF_Transient);
		Set->SetNetAddressable();
		Set->SetMobility(EComponentMobility::Static);
		Set->SetStaticMesh(Mesh);
		Set->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Set->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
		Set->SetGenerateOverlapEvents(false);
		Set->SetCanEverAffectNavigation(false);
		Set->SetCastShadow(false);
		Set->bAffectDistanceFieldLighting = false;
		Set->SetupAttachment(Arena.GetRootComponent());

		const bool bKeelstone = FCString::Strcmp(Piece.Name, TEXT("Keelstone")) == 0;
		const bool bBreathes = Pulse && FCString::Strcmp(Piece.Name, TEXT("Choir")) == 0;
		const TArray<FStaticMaterial>& Slots = Mesh->GetStaticMaterials();
		for (int32 Index = 0; Index < Slots.Num(); ++Index)
		{
			const FString Slot = Slots[Index].MaterialSlotName.ToString();
			// The iris shares HullAmber with the blade shoes and rib tips. Keep the reduction local to this mesh.
			if (bKeelstone && Slot.StartsWith(TEXT("M_HullAmber")))
			{
				if (UMaterialInstanceDynamic* Amber = Set->CreateDynamicMaterialInstance(Index))
				{
					// Authored at 1.5. Loop 5: an inlay, so the sixteen rib tips stop reading as a string of lamps.
					Amber->SetScalarParameterValue(TEXT("EmissiveStrength"), bDeclutter ? 0.5f : 1.1f);
				}
				continue;
			}
			UMaterialInterface* Use = Slot.StartsWith(TEXT("M_HullPlate")) ? Plate : Slot.StartsWith(TEXT("M_HullFrame")) ? Frame
				: bBreathes && Slot.StartsWith(TEXT("M_HullAmber")) ? Pulse : nullptr;
			if (!Use)
			{
				continue;   // the amber and lamp slots keep the instances the importer gave them
			}
			Set->SetMaterial(Index, Use);
			if (Use == Pulse)
			{
				// The shared pulse runs in world X, so the nine mouths light in turn along the stack.
				if (UMaterialInstanceDynamic* Mouths = Set->CreateDynamicMaterialInstance(Index))
				{
					Mouths->SetVectorParameterValue(TEXT("EmissiveColor"), FLinearColor(1.f, 0.5f, 0.12f));
				}
			}
		}
		for (const FTransform& Where : Piece.At)
		{
			if (bDeclutter && !ShieldbreakKeelLoop5Declutter::KeepsArtifact(Piece.Name, Where))
			{
				continue;
			}
			Set->AddInstance(FTransform(Where.GetRotation(), Where.GetLocation() + FVector(0.0, 0.0, Arena.GetLayout().FloorZ)));
		}
		Set->RegisterComponent();
		Arena.AddInstanceComponent(Set);
		++Kinds;
		Placed += Set->GetInstanceCount();
	}
	UE_LOG(LogShieldbreak, Log, TEXT("Keel artifacts: %d of %d kinds, %d placed (visual only)."), Kinds, Pieces().Num(), Placed);
	static bool bWarned = false;
	if (Kinds < Pieces().Num() && !bWarned)
	{
		bWarned = true;
		UE_LOG(LogShieldbreak, Warning, TEXT("Keel artifacts: %d kinds are not imported, so they are left out. Run Tools\\ImportKeelArtifacts.bat."),
			Pieces().Num() - Kinds);
	}
	ShieldbreakKeelLoop3Artifacts::Spawn(Arena);
}
