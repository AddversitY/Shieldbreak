// Keel's artifacts (-SBTestFilter=artifacts on ?Map=Keel): require each mesh and its visual-only instance set,
// then check clearance over a jumping player. The same again for the loop 3 set. With -SBNoKeelArtifacts require zero
// components of either set, with -SBNoKeelLoop3Artifacts zero of the loop 3 set.
// The gravity lifts must wear the loop 4 floor emitter and show no pole; with -SBNoKeelLoop4GravLift, both old shapes.
// The loop 5 structure check verifies that imported meshes actually reach the live arena, and that the off switch removes them.
// The loop 5 materials check does the same for the hull finishes.
// The loop 5 declutter check counts everything that hangs from the ceiling, against loop 4's numbers with -SBNoKeelLoop5Declutter.
// -SBArtifactShots captures the artifact views plus the loop 5 comparisons (-SBShotTag=<name>, -SBCleanShots hides the HUD).

#include "Test/ShieldbreakSelfTest.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/HitResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/ShieldbreakArena.h"
#include "Game/ShieldbreakGameMode.h"
#include "Game/ShieldbreakGravLift.h"
#include "Game/ShieldbreakKeelArtifacts.h"
#include "Game/ShieldbreakKeelLayout.h"
#include "Game/ShieldbreakKeelLoop3Artifacts.h"
#include "Game/ShieldbreakKeelLoop5Declutter.h"
#include "Game/ShieldbreakKeelLoop5StructKit.h"
#include "Game/ShieldbreakObjectives.h"
#include "Game/ShieldbreakTeams.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstance.h"
#include "Math/BoxSphereBounds.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Player/ShieldbreakCharacter.h"
#include "Player/ShieldbreakPlayerState.h"
#include "Visuals/ShieldbreakArt.h"

namespace ShieldbreakKeelArtifactStepsPrivate
{
	/** One instanced component the map should have built. */
	struct FExpected
	{
		FString Component;
		FString Mesh;
		TArray<FTransform> At;
		TArray<FBox> Volumes;
	};

	TArray<FExpected> Loop2(bool bDeclutter)
	{
		TArray<FExpected> Out;
		for (const ShieldbreakKeelArtifacts::FPiece& Piece : ShieldbreakKeelArtifacts::Pieces())
		{
			FExpected Set{ FString::Printf(TEXT("KeelArtifact_%s"), Piece.Name), FString::Printf(TEXT("SM_SB_Kit_KeelArtifact_%s"), Piece.Name),
				Piece.At, Piece.Volumes };
			if (bDeclutter)
			{
				Set.At.RemoveAll([&Piece](const FTransform& Where) { return !ShieldbreakKeelLoop5Declutter::KeepsArtifact(Piece.Name, Where); });
			}
			Out.Add(MoveTemp(Set));
		}
		return Out;
	}

	/** The team pieces have one component per half of the map. */
	TArray<FExpected> Loop3(uint32 LayoutFlags, bool bDeclutter)
	{
		TArray<FExpected> Out;
		for (const ShieldbreakKeelLoop3Artifacts::FPiece& Piece : ShieldbreakKeelLoop3Artifacts::Pieces())
		{
			for (int32 Team = 0; Team < (Piece.bTeam ? 2 : 1); ++Team)
			{
				const TCHAR* Half = !Piece.bTeam ? TEXT("") : Team == 0 ? TEXT("_White") : TEXT("_Black");
				FExpected Set{ FString::Printf(TEXT("KeelLoop3_%s%s"), Piece.Name, Half), FString::Printf(TEXT("SM_SB_Kit_KeelLoop3_%s"), Piece.Name),
					{}, Piece.Volumes };
				for (const FTransform& Where : Piece.At)
				{
					if ((!Piece.bTeam || (Where.GetLocation().X < 0.0) == (Team == 0)) && ShieldbreakKeelLoop3Artifacts::IsPlaced(Where, LayoutFlags)
						&& (!bDeclutter || ShieldbreakKeelLoop5Declutter::KeepsLoop3Piece(Piece.Name, Where)))
					{
						Set.At.Add(Where);
					}
				}
				if (!Set.At.IsEmpty())
				{
					Out.Add(MoveTemp(Set));
				}
			}
		}
		return Out;
	}

	/** The ceiling's own pieces, counted by mesh. Plain numbers, not the game's rules, so a change to those shows up here. */
	TArray<FString> CheckLoop5Ceiling(const AShieldbreakArena& Arena, bool bDeclutter, bool bArtifacts, bool bLoop3)
	{
		// The side-door Fairleads are only there with B1's and B3's doors.
		const int32 SideDoors = ShieldbreakKeelLayout::BridgeDoorY(Arena.GetKeelLayoutFlags()) == 1500.0 ? 4 : 0;
		struct FCount
		{
			const TCHAR* Mesh;
			int32 Loop4, Loop5;
		};
		const FCount Counts[] = {
			{ TEXT("SM_SB_Kit_KeelShell_VaultTruss"), 6, 4 },
			{ TEXT("SM_SB_Kit_KeelShell_CableDrape"), 16, 0 },
			{ TEXT("SM_SB_Kit_KeelShell_LouvrePanel"), 80, 0 },
			{ TEXT("SM_SB_Kit_KeelShell_TornRib"), 5, 3 },
			{ TEXT("SM_SB_Kit_KeelShell_CommandCanopy"), 2, 2 },
			{ TEXT("SM_SB_Kit_KeelShell_ReactorCrown"), 1, 1 },
			{ TEXT("SM_SB_Kit_CeilingBeam"), 8, 0 },
			{ TEXT("SM_SB_Kit_KeelArtifact_Keelstone"), bArtifacts ? 1 : 0, bArtifacts ? 1 : 0 },
			{ TEXT("SM_SB_Kit_KeelArtifact_Tourniquet"), bArtifacts ? 1 : 0, bArtifacts ? 1 : 0 },
			{ TEXT("SM_SB_Kit_KeelArtifact_Semaphore"), bArtifacts ? 2 : 0, bArtifacts ? 2 : 0 },
			{ TEXT("SM_SB_Kit_KeelArtifact_MooringWinch"), bArtifacts ? 4 : 0, bArtifacts ? 2 : 0 },
			{ TEXT("SM_SB_Kit_KeelLoop3_Fairlead"), bLoop3 ? 8 + SideDoors : 0, bLoop3 ? SideDoors : 0 },
			{ TEXT("SM_SB_Kit_KeelLoop3_SoundingLine"), bLoop3 ? 2 : 0, 0 },
			{ TEXT("SM_SB_Kit_KeelLoop3_Loom"), bLoop3 ? 2 : 0, 0 },
		};
		TArray<FString> Problems;
		TArray<UInstancedStaticMeshComponent*> Sets;
		Arena.GetComponents(Sets);
		for (const FCount& Count : Counts)
		{
			int32 Found = 0;
			for (const UInstancedStaticMeshComponent* Set : Sets)
			{
				if (Set->GetStaticMesh() && Set->GetStaticMesh()->GetName() == Count.Mesh && Set->IsRegistered() && Set->IsVisible())
				{
					Found += Set->GetInstanceCount();
				}
			}
			const int32 Wanted = bDeclutter ? Count.Loop5 : Count.Loop4;
			if (Found != Wanted)
			{
				Problems.Add(FString::Printf(TEXT("%s: %d, wanted %d"), Count.Mesh, Found, Wanted));
			}
		}

		// Every truss in its bay, and the same on both halves.
		for (const UInstancedStaticMeshComponent* Set : Sets)
		{
			if (!bDeclutter || !Set->GetStaticMesh() || Set->GetStaticMesh()->GetName() != TEXT("SM_SB_Kit_KeelShell_VaultTruss"))
			{
				continue;
			}
			for (const double X : { -3200.0, -1600.0, 1600.0, 3200.0 })
			{
				bool bThere = false;
				for (int32 Index = 0; Index < Set->GetInstanceCount(); ++Index)
				{
					FTransform Where;
					bThere |= Set->GetInstanceTransform(Index, Where, false) && FMath::IsNearlyEqual(Where.GetLocation().X, X, 1.0);
				}
				if (!bThere)
				{
					Problems.Add(FString::Printf(TEXT("no truss at x %.0f"), X));
				}
			}
		}
		return Problems;
	}

	bool HasNonzeroBounds(const FBoxSphereBounds& Bounds)
	{
		return !Bounds.ContainsNaN() && Bounds.BoxExtent.GetMin() > 0.0 && Bounds.SphereRadius > 0.0;
	}

	/** Material slots on Arena that use one of the loop 5 finishes, directly or through a dynamic instance. */
	int32 CountLoop5Finishes(const AShieldbreakArena& Arena)
	{
		TArray<UStaticMeshComponent*> Components;
		Arena.GetComponents(Components);
		int32 Slots = 0;
		for (const UStaticMeshComponent* Component : Components)
		{
			for (int32 Slot = 0; Slot < Component->GetNumMaterials(); ++Slot)
			{
				const UMaterialInterface* Finish = Component->GetMaterial(Slot);
				while (Finish && !Finish->GetName().StartsWith(TEXT("MI_SB_KeelLoop5")))
				{
					const UMaterialInstance* Instance = Cast<UMaterialInstance>(Finish);
					Finish = Instance ? Instance->Parent.Get() : nullptr;
				}
				Slots += Finish ? 1 : 0;
			}
		}
		return Slots;
	}

	TArray<FString> CheckLoop5StructKit(const AShieldbreakArena& Arena, bool bOff)
	{
		const FString Prefix(TEXT("SM_SB_Kit_KeelLoop5_"));
		const FString Folder(TEXT("/Game/Shieldbreak/Art/MapKit/"));
		TSet<FString> Missing;
		for (const TCHAR* Kind : { TEXT("RampStringer"), TEXT("CoverArmor"), TEXT("PlatformFascia"),
			TEXT("WallButtress"), TEXT("CornerCap") })
		{
			Missing.Add(Prefix + Kind);
		}

		TArray<FString> Problems;
		TArray<UStaticMeshComponent*> Components;
		Arena.GetComponents(Components);
		for (const UStaticMeshComponent* Component : Components)
		{
			const UStaticMesh* Mesh = Component->GetStaticMesh();
			const FString Name = Mesh ? Mesh->GetName() : FString();
			if (!Name.StartsWith(Prefix) && !Component->GetName().StartsWith(TEXT("KeelLoop5_")))
			{
				continue;
			}
			if (bOff)
			{
				Problems.Add(Component->GetName() + TEXT(" is present with the kit off"));
				continue;
			}

			const UInstancedStaticMeshComponent* Set = Cast<UInstancedStaticMeshComponent>(Component);
			if (!Name.StartsWith(Prefix) || Mesh->GetPathName() != Folder + Name + TEXT(".") + Name
				|| Mesh->GetNumLODs() <= 0 || Mesh->GetNumTriangles(0) <= 0 || !HasNonzeroBounds(Mesh->GetBounds())
				|| !Set || !Set->IsRegistered() || !Set->IsVisible() || Set->GetInstanceCount() <= 0 || !HasNonzeroBounds(Set->Bounds)
				|| Set->GetCollisionEnabled() != ECollisionEnabled::NoCollision || Set->CastShadow
				|| Set->CanEverAffectNavigation() || Set->bAffectDistanceFieldLighting)
			{
				Problems.Add(Component->GetName() + TEXT(" has no valid visual-only instance set"));
				continue;
			}
			Missing.Remove(Name);
		}
		if (!bOff)
		{
			for (const FString& Name : Missing)
			{
				Problems.Add(TEXT("no live instances of ") + Name);
			}
			const int32 Live = ShieldbreakKeelLoop5StructKit::CountComponents(Arena);
			if (Live != ShieldbreakKeelLoop5StructKit::NumComponents)
			{
				Problems.Add(FString::Printf(TEXT("%d of %d sets are live"), Live, static_cast<int32>(ShieldbreakKeelLoop5StructKit::NumComponents)));
			}
		}
		return Problems;
	}
}

void AShieldbreakSelfTest::BuildKeelArtifactSteps(const AShieldbreakArena* Arena)
{
	using namespace ShieldbreakKeelArtifactStepsPrivate;
	if (!Arena || Arena->GetMapId() != FName(TEXT("Keel")))
	{
		return;
	}
	// Prefix also marks the meshes (SM_SB_Kit_<Prefix>), so a component that lost its mesh or its name still counts.
	auto AddSetStep = [this, Arena](const FString& Label, const FString& Prefix, const TArray<FExpected>& Expected, bool bOff)
	{
		Steps.Add({ Label + TEXT(": visual only and out of reach"),
			nullptr,
			[this, Arena, Label, Prefix, Expected, bOff](float Elapsed)
			{
				if (Elapsed < 0.5f)
				{
					return false;
				}

				TArray<UStaticMeshComponent*> Components;
				Arena->GetComponents(Components);
				Components.RemoveAll([&Prefix](const UStaticMeshComponent* Component)
				{
					const UStaticMesh* Mesh = Component->GetStaticMesh();
					return !Component->GetName().StartsWith(Prefix) && !(Mesh && Mesh->GetName().StartsWith(TEXT("SM_SB_Kit_") + Prefix));
				});
				if (bOff)
				{
					Check(Label + TEXT(" are left out when turned off"), Components.IsEmpty(),
						FString::Printf(TEXT("%d artifact components found"), Components.Num()));
					return true;
				}

				TArray<FString> Problems;
				for (const FExpected& Item : Expected)
				{
					const FString MeshPath = FString::Printf(TEXT("/Game/Shieldbreak/Art/MapKit/%s.%s"), *Item.Mesh, *Item.Mesh);
					UStaticMesh* Mesh = ShieldbreakArt::Load<UStaticMesh>(*MeshPath);
					if (!Mesh || Mesh->GetPathName() != MeshPath)
					{
						Problems.AddUnique(FString::Printf(TEXT("could not load %s"), *MeshPath));
						continue;
					}
					if (Mesh->GetNumLODs() <= 0 || Mesh->GetNumTriangles(0) <= 0 || !HasNonzeroBounds(Mesh->GetBounds()))
					{
						Problems.AddUnique(FString::Printf(TEXT("%s has empty mesh geometry or bounds"), *Item.Mesh));
						continue;
					}

					const FName ComponentName(*Item.Component);
					UStaticMeshComponent* const* Match = Components.FindByPredicate([ComponentName](const UStaticMeshComponent* Component)
					{
						return Component->GetFName() == ComponentName;
					});
					const UInstancedStaticMeshComponent* Set = Match ? Cast<UInstancedStaticMeshComponent>(*Match) : nullptr;
					if (!Set || !Set->IsRegistered() || Set->GetStaticMesh() != Mesh)
					{
						Problems.Add(FString::Printf(TEXT("%s has no registered instance set using its mesh"), *Item.Component));
						continue;
					}
					if (Set->GetInstanceCount() != Item.At.Num() || !HasNonzeroBounds(Set->Bounds)
						|| Set->GetCollisionEnabled() != ECollisionEnabled::NoCollision || Set->CastShadow
						|| Set->CanEverAffectNavigation() || Set->bAffectDistanceFieldLighting)
					{
						Problems.Add(FString::Printf(TEXT("%s has wrong instance count, bounds or visual-only settings"), *Item.Component));
					}
				}
				Check(Label + TEXT(" have their expected meshes and visual-only instance sets"),
					Problems.IsEmpty() && Components.Num() == Expected.Num(),
					FString::Printf(TEXT("%d/%d artifact components%s%s"), Components.Num(), Expected.Num(),
						Problems.IsEmpty() ? TEXT("") : TEXT("; "), *FString::Join(Problems, TEXT("; "))));

				// Jump height 258 cm (900 cm/s at 1.6 g) plus a 184 cm soldier. Tools/check_keel_artifacts.py and
				// check_keel_loop3_artifacts.py hold floors to the higher Power Jump; here anything solid counts, low cover included.
				constexpr double Reach = 442.0;
				// Just inside the volume: a wall piece's back lies exactly on its wall, and a trace down that plane could go either way.
				constexpr double Inset = 2.0;
				const FTransform ToWorld = Arena->GetActorTransform() * FTransform(FVector(0.0, 0.0, Arena->GetLayout().FloorZ));
				const FCollisionObjectQueryParams Solid(ECC_WorldStatic);
				const FCollisionQueryParams Params(SCENE_QUERY_STAT(ShieldbreakKeelArtifacts), false);
				TArray<FString> Low;
				double Least = TNumericLimits<double>::Max();
				for (const FExpected& Item : Expected)
				{
					for (const FTransform& Where : Item.At)
					{
						for (const FBox& Volume : Item.Volumes)
						{
							// Straight down from the underside, every 60 cm or less.
							const FVector Size = Volume.GetSize() - FVector(2.0 * Inset, 2.0 * Inset, 0.0);
							const int32 CountX = FMath::CeilToInt32(Size.X / 60.0), CountY = FMath::CeilToInt32(Size.Y / 60.0);
							for (int32 IX = 0; IX <= CountX; ++IX)
							{
								for (int32 IY = 0; IY <= CountY; ++IY)
								{
									const FVector Local(Volume.Min.X + Inset + Size.X * IX / CountX, Volume.Min.Y + Inset + Size.Y * IY / CountY, Volume.Min.Z);
									const FVector From = (Where * ToWorld).TransformPosition(Local);
									FHitResult Hit;
									if (!GetWorld()->LineTraceSingleByObjectType(Hit, From, From - FVector(0.0, 0.0, 2000.0), Solid, Params) || Hit.bStartPenetrating)
									{
										continue;   // over nothing, or a corner sunk into the pillar or wall it is mounted on
									}
									const double Drop = From.Z - Hit.ImpactPoint.Z;
									Least = FMath::Min(Least, Drop);
									if (Drop < Reach)
									{
										Low.AddUnique(FString::Printf(TEXT("%s at (%.0f, %.0f): %.0f cm"), *Item.Component, From.X, From.Y, Drop));
									}
								}
							}
						}
					}
				}
				Check(Label + TEXT(" clear a jumping player's head"), Low.IsEmpty() && Least < 2000.0,
					FString::Printf(TEXT("least drop %.0f cm, needs %.0f%s%s"), Least, Reach,
						Low.IsEmpty() ? TEXT("") : TEXT("; "), *FString::Join(Low, TEXT("; "))));
				return true;
			}, 10.f });
	};
	// The loop 3 set is built with the loop 2 set, so turning that off removes both.
	const bool bAllOff = FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelArtifacts"));
	const bool bDeclutter = ShieldbreakKeelLoop5Declutter::IsOn(Arena->GetMapId());
	AddSetStep(TEXT("Keel artifacts"), TEXT("KeelArtifact_"), Loop2(bDeclutter), bAllOff);
	AddSetStep(TEXT("Keel loop 3 artifacts"), TEXT("KeelLoop3_"), Loop3(Arena->GetKeelLayoutFlags(), bDeclutter),
		bAllOff || FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelLoop3Artifacts")));

	// A missing pad makes the game fall back to the old shapes with only a warning, so here it is a failure.
	// -SBNoMapArt asks for the old shapes too (AShieldbreakGravLift::BuildKeelPad).
	const bool bOldLifts = FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelLoop4GravLift")) || FParse::Param(FCommandLine::Get(), TEXT("SBNoMapArt"));
	Steps.Add({ TEXT("Keel loop 4 artifacts: gravity-lift pads"),
		nullptr,
		[this, Arena, bOldLifts](float Elapsed)
		{
			if (Elapsed < 0.5f)
			{
				return false;
			}

			const FString PadPath(TEXT("/Game/Shieldbreak/Art/MapKit/SM_SB_Kit_KeelLoop4_GravLiftPad.SM_SB_Kit_KeelLoop4_GravLiftPad"));
			const FString OldPath(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
			TArray<FString> Problems;
			if (!bOldLifts)
			{
				const UStaticMesh* Art = ShieldbreakArt::Load<UStaticMesh>(*PadPath);
				if (!Art || Art->GetPathName() != PadPath)
				{
					Problems.Add(TEXT("could not load ") + PadPath);
				}
				else
				{
					// On the floor and below a knee, so nothing in the mesh itself can stand up like the old pole.
					const FBox Box = Art->GetBoundingBox();
					if (Art->GetNumLODs() <= 0 || Art->GetNumTriangles(0) <= 0 || !HasNonzeroBounds(Art->GetBounds()))
					{
						Problems.Add(TEXT("the pad has empty mesh geometry or bounds"));
					}
					else if (Box.Min.Z < -1.0 || Box.Max.Z > 40.0 || FMath::Max(Box.Max.X - Box.Min.X, Box.Max.Y - Box.Min.Y) > 200.0)
					{
						Problems.Add(FString::Printf(TEXT("the pad is the wrong size: %s"), *Box.ToString()));
					}
				}
			}

			int32 Found = 0;
			for (TActorIterator<AShieldbreakGravLift> It(GetWorld()); It; ++It)
			{
				++Found;
				const FVector Spot = It->GetActorLocation();
				const FString Where = FString::Printf(TEXT("lift at (%.0f, %.0f)"), Spot.X, Spot.Y);
				const UStaticMeshComponent* Pad = nullptr;
				int32 Shown = 0;   // every mesh a player sees on the lift, whatever its name
				TArray<UStaticMeshComponent*> Parts;
				It->GetComponents(Parts);
				for (const UStaticMeshComponent* Part : Parts)
				{
					const UStaticMesh* Mesh = Part->GetStaticMesh();
					if (Part->GetName() == TEXT("PadMesh"))
					{
						Pad = Part;
					}
					if (!Mesh || !Part->IsRegistered() || !Part->IsVisible())
					{
						continue;
					}
					++Shown;
					if (Mesh->GetPathName() != (bOldLifts ? OldPath : PadPath))
					{
						Problems.Add(FString::Printf(TEXT("%s: %s shows %s"), *Where, *Part->GetName(), *Mesh->GetName()));
					}
					if (Part->GetCollisionEnabled() != ECollisionEnabled::NoCollision)
					{
						Problems.Add(FString::Printf(TEXT("%s: %s has collision"), *Where, *Part->GetName()));
					}
				}
				// New: the pad alone. Old: the disc and the pole.
				if (!Pad || !Pad->IsVisible() || Shown != (bOldLifts ? 2 : 1))
				{
					Problems.Add(FString::Printf(TEXT("%s: %d meshes showing, pad %s"), *Where, Shown, Pad && Pad->IsVisible() ? TEXT("shown") : TEXT("missing")));
				}
				else if (!bOldLifts)
				{
					const FVector Feet = Pad->GetComponentLocation();
					const bool bOnBase = Arena->GetLayout().Lifts.ContainsByPredicate([Arena, &Feet](const FShieldbreakMapLift& Lift)
					{
						return Arena->GetActorTransform().TransformPosition(Lift.Base).Equals(Feet, 1.0);
					});
					if (!bOnBase || !Pad->GetComponentScale().Equals(FVector::OneVector, 0.01) || Pad->CastShadow
						|| Pad->CanEverAffectNavigation() || Pad->bAffectDistanceFieldLighting)
					{
						Problems.Add(Where + TEXT(": the pad has the wrong place, scale or visual-only settings"));
					}
				}
			}
			const int32 Expected = Arena->GetLayout().Lifts.Num();
			Check(bOldLifts ? TEXT("Keel gravity lifts fall back to the old disc and pole when the loop 4 pad is turned off")
				: TEXT("Keel gravity lifts all use the loop 4 floor emitter and show no pole"),
				Expected > 0 && Found == Expected && Problems.IsEmpty(),
				FString::Printf(TEXT("%d/%d lifts%s%s"), Found, Expected, Problems.IsEmpty() ? TEXT("") : TEXT("; "),
					*FString::Join(Problems, TEXT("; "))));
			return true;
		}, 10.f });

	// On a machine with the local Fab pack grid, that grid dresses these blocks and the kit has to stay out.
	const bool bNoLoop5Kit = !ShieldbreakKeelLoop5StructKit::IsOn(Arena->GetMapId()) || ShieldbreakKeelLoop5StructKit::IsReplacedByPackGrid(*Arena);
	Steps.Add({ TEXT("Keel artifacts: loop 5 structural kit"),
		nullptr,
		[this, Arena, bNoLoop5Kit](float Elapsed)
		{
			if (Elapsed < 0.5f)
			{
				return false;
			}
			const TArray<FString> Problems = CheckLoop5StructKit(*Arena, bNoLoop5Kit);
			Check(bNoLoop5Kit ? TEXT("Keel loop 5 structural kit is absent")
				: TEXT("Keel loop 5 structural kit has five live visual-only mesh types"),
				Problems.IsEmpty(), FString::Join(Problems, TEXT("; ")));
			return true;
		}, 10.f });

	// Missing finishes make the game keep loop 4's with only a warning, so here that is a failure.
	bool bLoop5Finishes = true;
	for (const TCHAR* Off : { TEXT("SBNoKeelLoop5Materials"), TEXT("SBNoMapArt"), TEXT("SBLegacyKeelHull"), TEXT("SBNoKeelShell"), TEXT("SBNoKeelAlienSlice") })
	{
		bLoop5Finishes &= !FParse::Param(FCommandLine::Get(), Off);
	}
	Steps.Add({ TEXT("Keel artifacts: loop 5 materials"),
		nullptr,
		[this, Arena, bLoop5Finishes](float Elapsed)
		{
			if (Elapsed < 0.5f)
			{
				return false;
			}
			const int32 Slots = CountLoop5Finishes(*Arena);
			const bool bRight = bLoop5Finishes ? Slots > 0 : Slots == 0;
			Check(bLoop5Finishes ? TEXT("Keel loop 5 materials are on the hull") : TEXT("Keel loop 5 materials are absent"),
				bRight, bRight ? FString() : FString::Printf(TEXT("%d slots (Tools/MakeKeelSurfaces.bat makes them)"), Slots));
			return true;
		}, 10.f });

	// Only for the shipping look: without the shell, the depth kit or the map art there is no such ceiling in either state.
	bool bShippingCeiling = true;
	for (const TCHAR* Off : { TEXT("SBNoMapArt"), TEXT("SBNoKeelDepth"), TEXT("SBNoKeelShell"), TEXT("SBNoKeelAlienSlice"), TEXT("SBLegacyKeelHero") })
	{
		bShippingCeiling &= !FParse::Param(FCommandLine::Get(), Off);
	}
	if (bShippingCeiling)
	{
		const bool bArtifacts = ShieldbreakKeelArtifacts::IsOn(Arena->GetMapId()), bLoop3 = ShieldbreakKeelLoop3Artifacts::IsOn(Arena->GetMapId());
		const bool bOldCeiling = FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelLoop5Declutter"));
		Steps.Add({ TEXT("Keel artifacts: loop 5 ceiling declutter"),
			nullptr,
			[this, Arena, bArtifacts, bLoop3, bOldCeiling](float Elapsed)
			{
				if (Elapsed < 0.5f)
				{
					return false;
				}
				const TArray<FString> Problems = CheckLoop5Ceiling(*Arena, !bOldCeiling, bArtifacts, bLoop3);
				Check(bOldCeiling ? TEXT("Keel loop 5 declutter is off and the loop 4 ceiling is complete")
					: TEXT("Keel loop 5 declutter leaves four even trusses and one landmark per room"),
					Problems.IsEmpty(), FString::Join(Problems, TEXT("; ")));
				return true;
			}, 10.f });
	}

	// The generic -SBShots path bypasses the map steps. These cameras keep a living local pawn
	// for DrawObjectives and use -SBNoHelp to keep the HUD visible without the controls overlay.
	if (FParse::Param(FCommandLine::Get(), TEXT("SBKeelModeShots")))
	{
		using namespace ShieldbreakTeams;
		const AShieldbreakGameMode* GameMode = GetWorld()->GetAuthGameMode<AShieldbreakGameMode>();
		auto AddModeShot = [this, Arena](const TCHAR* ShotName, bool bHill, uint8 Team)
		{
			Steps.Add({ FString::Printf(TEXT("KeelModeShot: %s"), ShotName),
				[this, Arena, bHill, Team]()
				{
					ClearDummies();
					APlayerController* Viewer = GetWorld()->GetFirstPlayerController();
					if (!Viewer || Arena->GetSpawnTransforms().IsEmpty())
					{
						return;
					}
					A = PossessLocalDummy(Arena->GetSpawnTransforms()[0]);
					if (AShieldbreakPlayerState* State = Viewer->GetPlayerState<AShieldbreakPlayerState>())
					{
						State->SetTeamId(Red);
						State->SetPlayerColor(GetTeamColor(Red));
					}
					if (!ChaseCamera)
					{
						FActorSpawnParameters Params;
						Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
						ChaseCamera = GetWorld()->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), FTransform::Identity, Params);
					}
					if (!A || !ChaseCamera)
					{
						return;
					}

					FVector Eye, Target;
					if (bHill)
					{
						TActorIterator<AShieldbreakHill> Hill(GetWorld());
						if (!Hill)
						{
							return;
						}
						const FVector Center = Hill->GetActorLocation();
						Target = Center - FVector(0, 0, 140);
						Eye = Center + FVector(0, -760, 420);
						if (Team < NumTeams)
						{
							B = SpawnTeamDummy(Center + FVector(0, 0, 60), -90.f, Team);
						}
					}
					else
					{
						TActorIterator<AShieldbreakCarriable> Flag(GetWorld());
						for (; Flag; ++Flag)
						{
							if (Flag->GetKind() == EShieldbreakCarriableKind::Flag && Flag->GetTeam() == Team && Flag->IsAtHome())
							{
								break;
							}
						}
						if (!Flag)
						{
							return;
						}
						const FVector Home = Flag->GetActorLocation();
						Target = Home + FVector(0, 25, 45);
						Eye = Home + FVector(Team == Red ? 380 : -380, -200, 200);
					}
					ChaseCamera->SetActorLocationAndRotation(Eye, (Target - Eye).Rotation());
					Viewer->SetViewTarget(ChaseCamera);
					Phase = 1;
				},
				[this, Name = FString(ShotName), bHill, Team](float Elapsed)
				{
					if (Phase < 2 && Elapsed > 3.f)
					{
						const APlayerController* Viewer = GetWorld()->GetFirstPlayerController();
						const AHUD* HUD = Viewer ? Viewer->GetHUD() : nullptr;
						bool bReady = Phase == 1 && A && A->IsAlive() && HUD && HUD->bShowHUD
							&& Viewer->GetPawn() == A && Viewer->GetViewTarget() == ChaseCamera;
						if (bHill)
						{
							TActorIterator<AShieldbreakHill> Hill(GetWorld());
							bReady &= Hill && Hill->GetControllingTeam() == Team;
						}
						Check(TEXT("Keel mode shot has its expected objective state, camera and HUD: ") + Name, bReady);
						if (bReady)
						{
							TakeShot(Name, true);
						}
						Phase = 2;
					}
					return Elapsed > 4.f;
				}, 10.f });
		};
		if (GameMode && GameMode->GetGameType() == EShieldbreakGameType::KingOfTheHill)
		{
			AddModeShot(TEXT("hill_amber"), true, NoTeam);
			AddModeShot(TEXT("hill_white"), true, Red);
			AddModeShot(TEXT("hill_black"), true, Blue);
		}
		else if (GameMode && GameMode->GetGameType() == EShieldbreakGameType::CaptureTheFlag)
		{
			AddModeShot(TEXT("flag_white"), false, Red);
			AddModeShot(TEXT("flag_black"), false, Blue);
		}
	}

	if (!FParse::Param(FCommandLine::Get(), TEXT("SBArtifactShots")))
	{
		return;
	}
	auto AddArtifactView = [this, Arena](const ShieldbreakKeelArtifacts::FCamera& View, float ComparisonFov = 0.f)
	{
		const FTransform Camera((View.LookAt - View.From).Rotation(), View.From + FVector(0.0, 0.0, Arena->GetLayout().FloorZ));
		Steps.Add({ FString::Printf(TEXT("Keel artifacts view %s"), View.Name),
			[this, Arena, Camera, ComparisonFov]()
			{
				ClearDummies();
				if (!ChaseCamera)
				{
					FActorSpawnParameters CameraParams;
					CameraParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
					ChaseCamera = GetWorld()->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), FTransform::Identity, CameraParams);
				}
				APlayerController* Viewer = GetWorld()->GetFirstPlayerController();
				if (ChaseCamera && Viewer)
				{
					ChaseCamera->SetActorTransform(Camera * Arena->GetActorTransform());
					if (ComparisonFov > 0.f)
					{
						ChaseCamera->GetCameraComponent()->SetFieldOfView(ComparisonFov);
						ChaseCamera->GetCameraComponent()->bConstrainAspectRatio = false;
					}
					Viewer->SetViewTarget(ChaseCamera);
					if (AHUD* Overlay = FParse::Param(FCommandLine::Get(), TEXT("SBCleanShots")) ? Viewer->GetHUD() : nullptr) { Overlay->bShowHUD = false; }
				}
			},
			[this, Arena, Camera, ComparisonFov, Name = FString(View.Name)](float Elapsed)
			{
				if (Phase == 0 && Elapsed > 2.5f)   // let streaming and exposure settle
				{
					bool bReady = true;
					if (ComparisonFov > 0.f)
					{
						const APlayerController* Viewer = GetWorld()->GetFirstPlayerController();
						const FVector Eye = Arena->GetActorTransform().TransformPosition(Camera.GetLocation());
						bReady = ChaseCamera && Viewer && Viewer->GetViewTarget() == ChaseCamera
							&& !GetWorld()->OverlapBlockingTestByChannel(Eye, FQuat::Identity, ECC_Camera, FCollisionShape::MakeSphere(12.f));
						Check(TEXT("Keel loop 5 comparison camera is active and clear: ") + Name, bReady);
					}
					if (bReady)
					{
						TakeShot(Name, false);
					}
					Phase = 1;
				}
				return Elapsed > 3.5f;
			}, 8.f });
	};
	for (const ShieldbreakKeelArtifacts::FCamera& View : ShieldbreakKeelArtifacts::Cameras())
	{
		AddArtifactView(View);
	}
	// Fitted to the reference by loop 4's SoundingLine weights, pod hanger poles and Keelstone rib tips. From the Black
	// approach, the X-axis pod ramp enters at left, the B5 step fills the foreground and the White column frames the right.
	AddArtifactView({ TEXT("l5_vincent_view"), FVector(1523, -1120, 479), FVector(750, -558, 771) }, 89.2f);
	// Along the vault from between the White-side column rows, with the ceiling bays to both sides of the Keelstone.
	AddArtifactView({ TEXT("l5_ceiling_overview"), FVector(-2850, -200, 540), FVector(0, 0, 1460) }, 100.f);
}
