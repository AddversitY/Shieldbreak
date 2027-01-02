#include "Game/ShieldbreakKeelLoop3Artifacts.h"

#include "Shieldbreak.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Game/ShieldbreakArena.h"
#include "Game/ShieldbreakKeelArtifacts.h"
#include "Game/ShieldbreakKeelLayout.h"
#include "Game/ShieldbreakKeelLoop5Declutter.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Visuals/ShieldbreakArt.h"

namespace ShieldbreakKeelLoop3ArtifactsPrivate
{
	/** The bulkheads' mid-facing wall, and where the table below has the side doors on it (B1 and B3 on). */
	constexpr double BulkheadX = 3870.0;
	constexpr double TableDoorY = 1500.0;

	FTransform At(double X, double Y, double Z, float Yaw = 0.f)
	{
		return FTransform(FRotator(0.f, Yaw, 0.f), FVector(X, Y, Z));
	}

	FBox Box(double X0, double Y0, double Z0, double X1, double Y1, double Z1)
	{
		return FBox(FVector(X0, Y0, Z0), FVector(X1, Y1, Z1));
	}
}

// Tools/check_keel_loop3_artifacts.py reads the table below (the Blender build uses it too), so keep one call per line.
// Wall pieces have their pivot on the wall and +Y out into the room; hanging pieces have it on the ceiling (1500).
const TArray<ShieldbreakKeelLoop3Artifacts::FPiece>& ShieldbreakKeelLoop3Artifacts::Pieces()
{
	using namespace ShieldbreakKeelLoop3ArtifactsPrivate;
	static const TArray<FPiece> List = {
		// On each bulkhead over the bridge window, seen from mid. The wings leave the painted 01 / 02 between them clear.
		{ TEXT("Figurehead"), true,
			{
				Box(-890, 0, 0, -330, 245, 540),
				Box(330, 0, 0, 890, 245, 540),
				Box(-345, 0, 0, 345, 150, 78),
			},
			{
				At(-3870, 0, 930, -90),
				At(3870, 0, 930, 90),
			} },
		// Over the bridge side doors on the deck side, and over the flank doors on both faces. It fills the plain wall between
		// the leaning vault plates, 2.3 m above the opening.
		{ TEXT("Fairlead"), true,
			{
				Box(-240, 0, 0, 240, 150, 470),
			},
			{
				At(-3870, -1500, 930, -90),
				At(-3870, 1500, 930, -90),
				At(-2550, -1970, 930),
				At(-2550, 1970, 930, 180),
				At(-2550, -2030, 930, 180),
				At(-2550, 2030, 930),
				At(3870, -1500, 930, 90),
				At(3870, 1500, 930, 90),
				At(2550, -1970, 930),
				At(2550, 1970, 930, 180),
				At(2550, -2030, 930, 180),
				At(2550, 2030, 930),
			} },
		// Across the middle band in front of each trench mouth. A lift rider's head peaks at 1224 along x = 0, so the leads
		// start 2 m out from that line and only the yoke crosses it.
		{ TEXT("SoundingLine"), false,
			{
				Box(-800, -80, -190, 800, 80, 0),
				Box(-805, -60, -720, -195, 60, -150),
				Box(195, -60, -720, 805, 60, -150),
			},
			{
				At(0, -1560, 1500),
				At(0, 1560, 1500),
			} },
		// Drawn up over each trench mouth on the flank side, above the two brain tanks on that wall (their tops are at 1076).
		{ TEXT("Floodgate"), false,
			{
				Box(-940, 0, 0, 940, 150, 400),
			},
			{
				At(0, -2030, 1090, 180),
				At(0, 2030, 1090),
			} },
		// Under the dark ceiling of each Galleries flank, between the tall column and the dock. Its shuttles
		// carry the team finish.
		{ TEXT("Loom"), true,
			{
				Box(-660, -430, -560, 660, 430, 0),
			},
			{
				At(-3210, -2760, 1500),
				At(3210, -2760, 1500, 180),
			} },
	};
	return List;
}

bool ShieldbreakKeelLoop3Artifacts::IsOn(FName MapId)
{
	return ShieldbreakKeelArtifacts::IsOn(MapId) && !FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelLoop3Artifacts"));
}

bool ShieldbreakKeelLoop3Artifacts::IsPlaced(const FTransform& Where, uint32 LayoutFlags)
{
	using namespace ShieldbreakKeelLoop3ArtifactsPrivate;
	// In the old layout the bridge side doors stand in the corner, where the vault plates leave a Fairlead no room.
	const FVector Spot = Where.GetLocation();
	return ShieldbreakKeelLayout::BridgeDoorY(LayoutFlags) == TableDoorY
		|| !FMath::IsNearlyEqual(FMath::Abs(Spot.X), BulkheadX) || !FMath::IsNearlyEqual(FMath::Abs(Spot.Y), TableDoorY);
}

void ShieldbreakKeelLoop3Artifacts::Spawn(AShieldbreakArena& Arena)
{
	if (Arena.GetNetMode() == NM_DedicatedServer || !IsOn(Arena.GetMapId()))
	{
		return;
	}
	auto Material = [](const TCHAR* Path) { return ShieldbreakArt::Load<UMaterialInterface>(Path); };
	UMaterialInterface* Plate = Material(TEXT("/Game/Shieldbreak/Art/Keel/MI_SB_KeelPlate.MI_SB_KeelPlate"));
	UMaterialInterface* Frame = Material(TEXT("/Game/Shieldbreak/Art/Keel/MI_SB_KeelFrame.MI_SB_KeelFrame"));

	// The team finishes: the plate scan in satin ivory or polished black, shared by every piece on that half.
	struct FFinish
	{
		FLinearColor Color;
		float Metallic, RoughnessMin, RoughnessMax;
	};
	const FFinish White{ FLinearColor(0.58f, 0.57f, 0.54f), 0.1f, 0.42f, 0.62f };
	const FFinish BlackFlat{ FLinearColor(0.012f, 0.0125f, 0.014f), 0.35f, 0.24f, 0.42f };
	// Loop 4: obsidian metal. The tight highlight along each bevel is meant to lift it off the rough graphite walls. Neutral
	// grey, so it adds no hue of its own. Tools/check_keel_loop4_artifacts.py reads this line.
	const FFinish BlackRim{ FLinearColor(0.032f, 0.032f, 0.033f), 0.82f, 0.16f, 0.30f };
	const bool bBlackRim = !FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelLoop4BlackRim"));
	UMaterialInterface* Finish[2] = { nullptr, nullptr };
	if (Plate)
	{
		for (int32 Team = 0; Team < 2; ++Team)
		{
			if (UMaterialInstanceDynamic* Coat = UMaterialInstanceDynamic::Create(Plate, &Arena))
			{
				const FFinish& Look = Team == 0 ? White : bBlackRim ? BlackRim : BlackFlat;
				Coat->SetVectorParameterValue(TEXT("BaseColor"), Look.Color);
				Coat->SetScalarParameterValue(TEXT("Metallic"), Look.Metallic);
				Coat->SetScalarParameterValue(TEXT("RoughnessMin"), Look.RoughnessMin);
				Coat->SetScalarParameterValue(TEXT("RoughnessMax"), Look.RoughnessMax);
				Coat->SetScalarParameterValue(TEXT("DetailContrast"), 0.35f);
				if (Team == 1 && bBlackRim)
				{
					// The scan's relief breaks the highlight up; flatter, it runs the length of a strake.
					Coat->SetScalarParameterValue(TEXT("ReliefDepth"), 0.0004f);
				}
				Finish[Team] = Coat;
			}
		}
	}

	const bool bDeclutter = ShieldbreakKeelLoop5Declutter::IsOn(Arena.GetMapId());
	int32 Kinds = 0, Placed = 0;
	for (const FPiece& Piece : Pieces())
	{
		const FString Name = FString::Printf(TEXT("SM_SB_Kit_KeelLoop3_%s"), Piece.Name);
		UStaticMesh* Mesh = ShieldbreakArt::Load<UStaticMesh>(*FString::Printf(TEXT("/Game/Shieldbreak/Art/MapKit/%s.%s"), *Name, *Name));
		if (!Mesh)
		{
			continue;
		}
		++Kinds;
		// One instanced component per kind, or one per half for the team pieces.
		for (int32 Team = 0; Team < (Piece.bTeam ? 2 : 1); ++Team)
		{
			TArray<FTransform> Spots;
			for (const FTransform& Where : Piece.At)
			{
				if ((!Piece.bTeam || (Where.GetLocation().X < 0.0) == (Team == 0)) && IsPlaced(Where, Arena.GetKeelLayoutFlags())
					&& (!bDeclutter || ShieldbreakKeelLoop5Declutter::KeepsLoop3Piece(Piece.Name, Where)))
				{
					Spots.Add(Where);
				}
			}
			if (Spots.IsEmpty())
			{
				continue;   // the loop 5 declutter left this kind out
			}
			// The same settings as the loop 2 artifacts: a stable name on every machine, static, no collision, navigation or
			// shadow, and out of Lumen's scene.
			auto* Set = NewObject<UInstancedStaticMeshComponent>(&Arena,
				FName(*FString::Printf(TEXT("KeelLoop3_%s%s"), Piece.Name, !Piece.bTeam ? TEXT("") : Team == 0 ? TEXT("_White") : TEXT("_Black"))), RF_Transient);
			Set->SetNetAddressable();
			Set->SetMobility(EComponentMobility::Static);
			Set->SetStaticMesh(Mesh);
			Set->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Set->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
			Set->SetGenerateOverlapEvents(false);
			Set->SetCanEverAffectNavigation(false);
			Set->SetCastShadow(false);
			Set->bAffectDistanceFieldLighting = false;
			Set->bAffectDynamicIndirectLighting = false;
			Set->bReceivesDecals = false;   // the bridge numbers' decal boxes reach 45 cm out of the wall
			Set->SetupAttachment(Arena.GetRootComponent());

			const TArray<FStaticMaterial>& Slots = Mesh->GetStaticMaterials();
			for (int32 Index = 0; Index < Slots.Num(); ++Index)
			{
				const FString Slot = Slots[Index].MaterialSlotName.ToString();
				UMaterialInterface* Use = Slot.StartsWith(TEXT("M_Ivory")) ? Finish[Team] : Slot.StartsWith(TEXT("M_HullPlate")) ? Plate
					: Slot.StartsWith(TEXT("M_HullFrame")) ? Frame : nullptr;
				if (Use)
				{
					Set->SetMaterial(Index, Use);   // the amber and lamp slots keep the instances the importer gave them
				}
			}
			for (const FTransform& Where : Spots)
			{
				Set->AddInstance(FTransform(Where.GetRotation(), Where.GetLocation() + FVector(0.0, 0.0, Arena.GetLayout().FloorZ)));
			}
			Placed += Spots.Num();
			Set->RegisterComponent();
			Arena.AddInstanceComponent(Set);
		}
	}
	UE_LOG(LogShieldbreak, Log, TEXT("Keel loop 3 artifacts: %d of %d kinds, %d placed (visual only)."), Kinds, Pieces().Num(), Placed);
	static bool bWarned = false;
	if (Kinds < Pieces().Num() && !bWarned)
	{
		bWarned = true;
		UE_LOG(LogShieldbreak, Warning, TEXT("Keel loop 3 artifacts: %d kinds are not imported, so they are left out. Run Tools\\ImportKeelLoop3Artifacts.bat."),
			Pieces().Num() - Kinds);
	}
}
