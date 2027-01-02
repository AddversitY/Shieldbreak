// Keel's doors and stairs (-SBTestFilter=traversal on ?Map=Keel): a standing capsule fits through every deck door and up
// every ramp, no ramp end or threshold stands proud of its floor, no wall dressing fills a doorway or a flight, and a
// soldier walks the awkward ones without a bump. With -SBNoKeelTraversalFix the original flushness and dressing measurements are
// written as INFO lines instead of checks, so a "before" run shows what the fix removed.
// The floor between each door and the nearest stairs is always a check. It fails with
// -SBNoKeelDoorLandings or -SBNoKeelTraversalFix (the layouts where the flank doors open straight onto their stairs).
// -SBTraversalShots adds one screenshot per fixed spot (-SBShotTag=<name> names the files, -SBCleanShots hides the HUD).

#include "Test/ShieldbreakSelfTest.h"

#include "Shieldbreak.h"
#include "Camera/CameraActor.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/HitResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Game/ShieldbreakArena.h"
#include "Game/ShieldbreakKeelLayout.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Player/ShieldbreakCharacter.h"
#include "Player/ShieldbreakMovementComponent.h"

namespace ShieldbreakKeelTraversalPrivate
{
	constexpr float CapsuleRadius = 40.f, CapsuleHalfHeight = 92.f;   // AShieldbreakCharacter standing

	/** A stretch a player moves along: the centreline of its walking surface, and how far to each side must stay clear. */
	struct FLane
	{
		FString Name;
		FVector From;
		FVector To;
		double HalfWidth;
		bool bRamp;
	};

	/** The 12 deck doors (5 x 3.5 m, floor 350, walls 60 cm thick), then every ramp from its low to its high end. */
	TArray<FLane> Lanes(const AShieldbreakArena* Arena)
	{
		TArray<FLane> Out;
		auto AddDoor = [&Out](const FVector& Middle, const FVector& Through)
		{
			Out.Add({ FString::Printf(TEXT("door (%.0f, %.0f)"), Middle.X, Middle.Y), Middle - Through * 130.0, Middle + Through * 130.0, 250.0, false });
		};
		for (const double Side : { -1.0, 1.0 })
		{
			for (const double X : { -4450.0, -2550.0, 2550.0, 4450.0 })
			{
				AddDoor(FVector(X, Side * 2000.0, 350.0), FVector(0.0, 1.0, 0.0));
			}
			const double BridgeY = ShieldbreakKeelLayout::BridgeDoorY(Arena->GetKeelLayoutFlags());
			for (const double X : { -3900.0, 3900.0 })
			{
				AddDoor(FVector(X, Side * BridgeY, 350.0), FVector(1.0, 0.0, 0.0));
			}
		}
		for (const FShieldbreakMapRamp& Ramp : Arena->GetLayout().Ramps)
		{
			const bool bUp = Ramp.End.Z > Ramp.Start.Z;
			const FVector Low = bUp ? Ramp.Start : Ramp.End, High = bUp ? Ramp.End : Ramp.Start;
			Out.Add({ FString::Printf(TEXT("ramp (%.0f, %.0f, %.0f) up to %.0f"), Low.X, Low.Y, Low.Z, High.Z), Low, High, Ramp.Width * 0.5, true });
		}
		return Out;
	}

	/** Common minimum even with the previous layout. B1 and B2 require more on both faces. */
	constexpr double MinDoorFloor = 240.0;

	/** The gap seen from above between two boxes, 0 when they touch. */
	double GapBetween(const FBox& A, const FBox& B)
	{
		const double X = FMath::Max(0.0, FMath::Max(A.Min.X - B.Max.X, B.Min.X - A.Max.X));
		const double Y = FMath::Max(0.0, FMath::Max(A.Min.Y - B.Max.Y, B.Min.Y - A.Max.Y));
		return FMath::Sqrt(X * X + Y * Y);
	}

	FVector Flat(const FVector& V) { return FVector(V.X, V.Y, 0.0).GetSafeNormal(); }
	FVector SideOf(const FLane& Lane) { const FVector D = Flat(Lane.To - Lane.From); return FVector(-D.Y, D.X, 0.0); }

	/** Wall dressing that must never stand in a lane (arches, ramp curbs, treads and floors belong there). */
	bool IsWallDressing(const FString& Mesh)
	{
		return Mesh == TEXT("Cube") || Mesh.Contains(TEXT("AlienPanel")) || Mesh.Contains(TEXT("KeelShell_WallBay"))
			|| Mesh.Contains(TEXT("KeelShell_Rib")) || Mesh.Contains(TEXT("KeelBrainTank")) || Mesh.Contains(TEXT("AlienVaultPlate"));
	}
}

void AShieldbreakSelfTest::BuildKeelTraversalSteps(const AShieldbreakArena* Arena)
{
	using namespace ShieldbreakKeelTraversalPrivate;
	if (!Arena || Arena->GetMapId() != FName(TEXT("Keel")))
	{
		return;
	}
	const uint32 Flags = Arena->GetKeelLayoutFlags();
	const bool bFixOn = (Flags & SBKeelBit_TraversalFix) != 0;
	// A check with the fix on, a measurement with it off.
	auto Report = [this, bFixOn](const FString& What, bool bGood, const FString& Detail)
	{
		if (bFixOn)
		{
			Check(What, bGood, Detail);
			return;
		}
		Lines.Add(FString::Printf(TEXT("INFO  traversal fix off: %s: %s  -- %s"), *What, bGood ? TEXT("clear") : TEXT("NOT clear"), *Detail));
	};

	Steps.Add({ TEXT("Keel traversal: doors and ramps are clear and flush"),
		nullptr,
		[this, Arena, Report](float Elapsed)
		{
			if (Elapsed < 0.5f)
			{
				return false;
			}
			const FTransform ToWorld = Arena->GetActorTransform();
			const FCollisionObjectQueryParams Solid(ECC_WorldStatic);
			const FCollisionQueryParams Params(SCENE_QUERY_STAT(ShieldbreakKeelTraversal), false);
			TArray<FString> Blocked, Lips;
			double WorstLip = 0.0;
			int32 Doors = 0, Ramps = 0;
			for (const FLane& Lane : Lanes(Arena))
			{
				(Lane.bRamp ? Ramps : Doors)++;
				const FVector Side = SideOf(Lane), Ahead = Flat(Lane.To - Lane.From);
				const double Run = FVector::Dist2D(Lane.From, Lane.To), Slope = (Lane.To.Z - Lane.From.Z) / Run;
				// The floor is sampled 80 cm past both ends of a ramp, so its joints with both landings are in it.
				const double Past = Lane.bRamp ? 80.0 : 0.0;
				double Lip = 0.0;
				for (const double Across : { -(Lane.HalfWidth - 45.0), 0.0, Lane.HalfWidth - 45.0 })
				{
					// 12 cm over the surface: on a 29 degree slope the round foot needs 6.
					const FVector Lift = Side * Across + FVector(0.0, 0.0, CapsuleHalfHeight + 12.0);
					FHitResult Hit;
					if (GetWorld()->SweepSingleByObjectType(Hit, ToWorld.TransformPosition(Lane.From + Lift), ToWorld.TransformPosition(Lane.To + Lift),
						FQuat::Identity, Solid, FCollisionShape::MakeCapsule(CapsuleRadius, CapsuleHalfHeight), Params))
					{
						Blocked.AddUnique(Lane.Name);
					}
					double Last = 0.0;
					bool bHaveLast = false;
					for (double Along = -Past + 2.5; Along < Run + Past; Along += 5.0)
					{
						const double Expected = Lane.From.Z + Slope * FMath::Clamp(Along, 0.0, Run);
						const FVector At = FVector(Lane.From.X, Lane.From.Y, Expected) + Ahead * Along + Side * Across;
						if (!GetWorld()->LineTraceSingleByObjectType(Hit, ToWorld.TransformPosition(At + FVector(0.0, 0.0, 150.0)),
							ToWorld.TransformPosition(At - FVector(0.0, 0.0, 150.0)), Solid, Params))
						{
							Blocked.AddUnique(Lane.Name + TEXT(" (no floor)"));
							bHaveLast = false;
							continue;
						}
						const double Z = ToWorld.InverseTransformPosition(Hit.ImpactPoint).Z;
						Lip = FMath::Max(Lip, Z - FMath::Max(Lane.From.Z, Lane.To.Z));
						// Between two samples a ramp may climb its own slope, nothing more. (Down a door's stairs is not a lip.)
						if (Lane.bRamp && bHaveLast)
						{
							Lip = FMath::Max(Lip, FMath::Abs(Z - Last) - 5.0 * Slope - 0.5);
						}
						Last = Z;
						bHaveLast = true;
					}
				}
				WorstLip = FMath::Max(WorstLip, Lip);
				if (Lip > 1.0)
				{
					Lips.Add(FString::Printf(TEXT("%s %.1f cm"), *Lane.Name, Lip));
				}
			}
			Report(TEXT("Keel traversal: a standing soldier fits through every deck door and along every ramp"), Blocked.Num() == 0 && Doors == 12 && Ramps == 22,
				FString::Printf(TEXT("%d doors, %d ramps; %s"), Doors, Ramps, *FString::Join(Blocked, TEXT("; "))));
			Report(TEXT("Keel traversal: no threshold or ramp end stands proud of its floor"), Lips.Num() == 0,
				FString::Printf(TEXT("worst %.2f cm; %s"), WorstLip, *FString::Join(Lips, TEXT("; "))));
			// The lanes above follow the live ramps, so they cannot detect a return to the old 170 cm turning space.
			// Probe 235 cm from the bridge wall (5 cm before the new stair foot) on all four approaches.
			int32 FlatTurns = 0;
			for (const double X : { -4165.0, 4165.0 })
			{
				for (const double Y : { -1250.0, 1250.0 })
				{
					FHitResult Hit;
					if (GetWorld()->LineTraceSingleByObjectType(Hit, ToWorld.TransformPosition(FVector(X, Y, 500.0)),
						ToWorld.TransformPosition(FVector(X, Y, 300.0)), Solid, Params)
						&& FMath::IsNearlyEqual(ToWorld.InverseTransformPosition(Hit.ImpactPoint).Z, 350.0, 1.0))
					{
						++FlatTurns;
					}
				}
			}
			Report(TEXT("Keel traversal: flat turning space before the overwatch stairs"), FlatTurns == 4,
				FString::Printf(TEXT("%d/4 approaches level at 235 cm"), FlatTurns));

			// The flank landings bridge the lower route along the band wall. A solid plinth would pass the floor traces.
			int32 ClearBelow = 0;
			for (const double X : { -2550.0, 2550.0 })
			{
				for (const double Y : { -2165.0, 2165.0 })
				{
					FHitResult Hit;
					const FVector Middle(X, Y, CapsuleHalfHeight + 5.0), Across(320.0, 0.0, 0.0);
					if (!GetWorld()->SweepSingleByObjectType(Hit, ToWorld.TransformPosition(Middle - Across), ToWorld.TransformPosition(Middle + Across),
						FQuat::Identity, Solid, FCollisionShape::MakeCapsule(CapsuleRadius, CapsuleHalfHeight), Params))
					{
						++ClearBelow;
					}
				}
			}
			Report(TEXT("Keel traversal: a standing soldier fits under each flank landing"), ClearBelow == 4,
				FString::Printf(TEXT("%d/4 lower routes clear"), ClearBelow));
			return true;
		}, 5.f });

	Steps.Add({ TEXT("Keel traversal: every door has level floor before the nearest stairs"),
		nullptr,
		[this, Arena, Flags](float Elapsed)
		{
			const FShieldbreakMapLayout& Layout = Arena->GetLayout();
			auto RequiredDepth = [Flags](const FVector& Middle)
			{
				const double X = FMath::Abs(Middle.X);
				return ((X == 3900 && (Flags & SBKeelBit_B1_Overwatch)) || (X == 2550 && (Flags & SBKeelBit_B2_FlankBalcony)))
					? 270.0 : MinDoorFloor;
			};
			struct FOpening { FString Name; FBox Box; double Floor; };
			TArray<FOpening> Openings;
			TArray<FLane> DeckDoors;
			for (const FLane& Lane : Lanes(Arena))
			{
				if (Lane.bRamp)
				{
					continue;
				}
				DeckDoors.Add(Lane);
				// The doorway itself: as wide as the door, through the 60 cm wall.
				const FVector Middle = (Lane.From + Lane.To) * 0.5, Corner = SideOf(Lane) * Lane.HalfWidth + Flat(Lane.To - Lane.From) * 30.0;
				FBox Box(ForceInit);
				Box += Middle - Corner;
				Box += Middle + Corner;
				Openings.Add({ Lane.Name, Box, Middle.Z });
			}
			for (const double Side : { -1.0, 1.0 })   // the two trench mouths, 20 m wide
			{
				Openings.Add({ FString::Printf(TEXT("trench mouth (0, %.0f)"), Side * 2000.0),
					FBox(FVector(-1000.0, Side * 2000.0 - 30.0, 0.0), FVector(1000.0, Side * 2000.0 + 30.0, 0.0)), 0.0 });
			}

			// From the layout: each doorway to the nearest part of any stairs that start, end or pass at its floor.
			TArray<FString> Near;
			double Least = 1.0e6;
			FString LeastName;
			// B3 without B1 leaves the bridge side doors at |y| 1650, 130 cm from the flush Dock flights on plan only: the band
			// wall at |y| 2000 stands between them, solid to the ceiling. The Dock doors still measure those flights.
			const bool bOldDoorsFlushDock = (Flags & SBKeelBit_B3_DockStairs) && !(Flags & SBKeelBit_B1_Overwatch);
			for (const FOpening& Opening : Openings)
			{
				const bool bIgnoreDock = bOldDoorsFlushDock && FMath::IsNearlyEqual(FMath::Abs(Opening.Box.GetCenter().X), 3900.0, 1.0);
				double Gap = 1.0e6;
				for (const FShieldbreakMapRamp& Ramp : Layout.Ramps)
				{
					if (bIgnoreDock && FMath::Min(FMath::Abs(Ramp.Start.Y), FMath::Abs(Ramp.End.Y)) > 2000.0)
					{
						continue;
					}
					if (FMath::Min(Ramp.Start.Z, Ramp.End.Z) > Opening.Floor + 50.0 || FMath::Max(Ramp.Start.Z, Ramp.End.Z) < Opening.Floor - 50.0)
					{
						continue;
					}
					const FVector Ahead = Flat(Ramp.End - Ramp.Start), Side = FVector(-Ahead.Y, Ahead.X, 0.0) * (Ramp.Width * 0.5);
					FBox Stairs(ForceInit);
					for (const FVector& End : { Ramp.Start, Ramp.End })
					{
						Stairs += End - Side;
						Stairs += End + Side;
					}
					Gap = FMath::Min(Gap, GapBetween(Opening.Box, Stairs));
				}
				if (Gap < Least)
				{
					Least = Gap;
					LeastName = Opening.Name;
				}
				if (Gap < RequiredDepth(Opening.Box.GetCenter()))
				{
					Near.Add(FString::Printf(TEXT("%s %.0f cm"), *Opening.Name, Gap));
				}
			}
			Check(TEXT("Keel traversal: no stairs within 240 cm of a door"), DeckDoors.Num() == 12 && Near.Num() == 0,
				FString::Printf(TEXT("%d openings, nearest %.0f cm at %s; too near: %s (expected to fail with the landings switched off)"),
					Openings.Num(), Least, *LeastName, *FString::Join(Near, TEXT("; "))));

			// From the collision: the floor really is solid and level that far out of both faces of every deck door.
			const FTransform ToWorld = Arena->GetActorTransform();
			const FCollisionQueryParams Params(SCENE_QUERY_STAT(ShieldbreakKeelDoorFloor), false);
			TArray<FString> Short, BlockedAprons;
			int32 DeepFaces = 0;
			for (const FLane& Door : DeckDoors)
			{
				const FVector Middle = (Door.From + Door.To) * 0.5, Through = Flat(Door.To - Door.From), Side = SideOf(Door);
				for (const double Out : { -1.0, 1.0 })
				{
					const double Depth = RequiredDepth(Middle);
					DeepFaces += Depth == 270.0 ? 1 : 0;
					double Level = Depth;
					for (const double Across : { -(Door.HalfWidth - 45.0), 0.0, Door.HalfWidth - 45.0 })
					{
						const FVector Start = Middle + Side * Across + FVector(0, 0, CapsuleHalfHeight + 8.f);
						FHitResult Sweep;
						if (GetWorld()->SweepSingleByObjectType(Sweep, ToWorld.TransformPosition(Start),
							ToWorld.TransformPosition(Start + Through * (Out * (30.0 + Depth))), FQuat::Identity,
							FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeCapsule(CapsuleRadius, CapsuleHalfHeight), Params))
						{
							BlockedAprons.AddUnique(Door.Name);
						}
						for (double Along = 5.0; Along <= Level; Along += 5.0)
						{
							const FVector At = Middle + Through * (Out * (30.0 + Along)) + Side * Across;
							FHitResult Hit;
							const bool bFloor = GetWorld()->LineTraceSingleByObjectType(Hit, ToWorld.TransformPosition(At + FVector(0.0, 0.0, 150.0)),
								ToWorld.TransformPosition(At - FVector(0.0, 0.0, 50.0)), FCollisionObjectQueryParams(ECC_WorldStatic), Params);
							if (!bFloor || !FMath::IsNearlyEqual(ToWorld.InverseTransformPosition(Hit.ImpactPoint).Z, Middle.Z, 1.0))
							{
								Level = Along - 5.0;
							}
						}
					}
					if (Level < Depth)
					{
						const FVector Face = Middle + Through * (Out * 30.0);
						Short.Add(FString::Printf(TEXT("%s, face (%.0f, %.0f): level for %.0f cm"), *Door.Name, Face.X, Face.Y, Level));
					}
				}
			}
			Check(TEXT("Keel traversal: solid level floor for 240 cm out of both faces of every deck door"), Short.Num() == 0,
				FString::Printf(TEXT("%d short; %s (expected to fail with the landings switched off)"), Short.Num(), *FString::Join(Short, TEXT("; "))));
			const int32 ExpectedFaces = ((Flags & SBKeelBit_B1_Overwatch) ? 8 : 0) + ((Flags & SBKeelBit_B2_FlankBalcony) ? 8 : 0);
			Check(TEXT("Keel traversal: standing clearance on both aprons, 270 cm at B1 bridge and B2 flank doors"),
				DeepFaces == ExpectedFaces && Short.IsEmpty() && Near.IsEmpty() && BlockedAprons.IsEmpty(),
				FString::Printf(TEXT("%d/%d deep faces, %d short, %d near stairs, blocked: %s"), DeepFaces, ExpectedFaces,
					Short.Num(), Near.Num(), *FString::Join(BlockedAprons, TEXT("; "))));
			return true;
		}, 5.f });

	Steps.Add({ TEXT("Keel traversal: mirrored stairs, cover and skill routes"),
		nullptr,
		[this, Arena, Flags](float)
		{
			const FShieldbreakMapLayout& Layout = Arena->GetLayout();
			const FTransform ToWorld = Arena->GetActorTransform();
			const FCollisionObjectQueryParams Solid(ECC_WorldStatic);
			const FCollisionQueryParams Params(SCENE_QUERY_STAT(ShieldbreakKeelLayout), false);
			auto HasBlock = [&Layout](const FVector& Center, const FVector& Size)
			{
				return Layout.Blocks.ContainsByPredicate([&](const FShieldbreakMapBlock& Block)
				{
					return ((Block.Min + Block.Max) * 0.5).Equals(Center, 1.0) && (Block.Max - Block.Min).Equals(Size, 1.0);
				});
			};
			auto HasFlight = [&Layout](const FVector& Start, const FVector& End, double Width)
			{
				return Layout.Ramps.ContainsByPredicate([&](const FShieldbreakMapRamp& Ramp)
				{
					return Ramp.Start.Equals(Start, 1.0) && Ramp.End.Equals(End, 1.0) && Ramp.Width == Width;
				});
			};
			bool bMirrored = true;
			for (const FShieldbreakMapBlock& Block : Layout.Blocks)
			{
				const FVector Center = (Block.Min + Block.Max) * 0.5;
				bMirrored &= HasBlock(FVector(-Center.X, Center.Y, Center.Z), Block.Max - Block.Min);
			}
			double Steepest = 0.0;
			for (const FShieldbreakMapRamp& Ramp : Layout.Ramps)
			{
				const FVector Delta = Ramp.End - Ramp.Start;
				Steepest = FMath::Max(Steepest, FMath::RadiansToDegrees(FMath::Atan2(FMath::Abs(Delta.Z), FVector::Dist2D(Ramp.Start, Ramp.End))));
				bMirrored &= HasFlight(FVector(-Ramp.Start.X, Ramp.Start.Y, Ramp.Start.Z), FVector(-Ramp.End.X, Ramp.End.Y, Ramp.End.Z), Ramp.Width);
			}
			Check(TEXT("Keel traversal: mirror symmetry and at most 30 degrees on every flight"), bMirrored && Steepest <= 30.0 && Layout.Ramps.Num() == 22,
				FString::Printf(TEXT("mask 0x%02x, mirrored %d, steepest %.2f degrees"), Flags, bMirrored ? 1 : 0, Steepest));

			auto Clear = [&](const FVector& From, const FVector& To)
			{
				FHitResult Hit;
				const FVector Up(0, 0, CapsuleHalfHeight + 8.f);
				return !GetWorld()->SweepSingleByObjectType(Hit, ToWorld.TransformPosition(From + Up), ToWorld.TransformPosition(To + Up),
					FQuat::Identity, Solid, FCollisionShape::MakeCapsule(CapsuleRadius, CapsuleHalfHeight), Params);
			};
			auto Screened = [&](const FVector& From, const FVector& To)
			{
				FHitResult Hit;
				return GetWorld()->LineTraceSingleByObjectType(Hit, ToWorld.TransformPosition(From), ToWorld.TransformPosition(To), Solid, Params);
			};
			int32 SafeSpawns = 0;
			for (const FVector& Feet : Layout.Spawns)
			{
				const bool bPair = Layout.Spawns.ContainsByPredicate([&](const FVector& Other) { return Other.Equals(FVector(-Feet.X, Feet.Y, Feet.Z), 1.0); });
				if (bPair && Clear(Feet, Feet + FVector(0, 0, 1)) && Screened(Feet + FVector(0, 0, 5), Feet - FVector(0, 0, 5)))
				{
					++SafeSpawns;
				}
			}
			Check(TEXT("Keel traversal: all mirrored spawns have floor and standing room"), SafeSpawns == 10 && SafeSpawns == Layout.Spawns.Num(),
				FString::Printf(TEXT("%d/%d clear"), SafeSpawns, Layout.Spawns.Num()));

			// -SBKeelLoop4Sightlines moves the consoles 80 cm toward mid and takes 220 cm off the baffles' inner end
			// (ApplyLoop4Sightlines in ShieldbreakArena.cpp).
			const bool bSightlines = (Flags & SBKeelBit_Loop4Sightlines) != 0;
			const double ConsoleX = bSightlines ? 4390.0 : 4470.0;
			const double BaffleY = bSightlines ? 1670.0 : 1560.0, BaffleLength = bSightlines ? 600.0 : 820.0;
			bool bBridge = true, bBalcony = true, bDock = true, bCover = true, bJumps = true;
			for (const double X : { -1.0, 1.0 })
			{
				bBridge &= HasBlock(FVector(X * 5050, 0, 350), FVector(300, 4000, 700))
					&& HasBlock(FVector(X * 4750, 0, 525), FVector(300, 900, 350));
				const FVector Flag = Layout.FlagLocations[X < 0 ? 0 : 1];
				bCover &= Clear(FVector(X * 4300, -500, 350), FVector(X * 4300, 500, 350));
				for (const double PodY : { -250.0, 0.0, 250.0 })
				{
					const FVector Eye(X * 680, PodY, 806);
					bCover &= Screened(Eye, Flag) && Screened(Eye, Flag + FVector(0, 0, 94));
				}
				bJumps &= HasBlock(FVector(X * 1100, 3175, 705), FVector(200, 150, 110))
					&& Clear(FVector(X * 1500, 3350, 650), FVector(0, 3350, 650));
				for (const double Y : { -1.0, 1.0 })
				{
					bBridge &= HasFlight(FVector(X * 4750, Y * 1150, 350), FVector(X * 4750, Y * 450, 700), 300)
						&& HasBlock(FVector(X * ConsoleX, Y * 750, 405), FVector(200, 300, 110))
						&& Clear(FVector(X * 4450, Y * 2200, 350), FVector(X * 4450, Y * 1000, 350));
					bBalcony &= HasBlock(FVector(X * 2400, Y * 2180, 330), FVector(800, 300, 40))
						&& HasFlight(FVector(X * 2000, Y * 2180, 350), FVector(X * 1300, Y * 2180, 0), 300)
						&& Clear(FVector(X * 2550, Y * 2180, 350), FVector(X * 2050, Y * 2180, 350))
						&& Clear(FVector(X * 1300, Y * 2180, 0), FVector(X * 1100, Y * 2180, 0))
						&& Clear(FVector(X * 1300, Y * 2180, 0), FVector(X * 1300, Y * 2530, 0));
					bDock &= HasFlight(FVector(X * 3900, Y * 2280, 350), FVector(X * 3200, Y * 2280, 0), 500);
					// The baffle leaves 390 cm from the flank jamb and 480 cm from the window wall.
					bCover &= HasBlock(FVector(X * 3290, Y * BaffleY, 455), FVector(200, BaffleLength, 210))
						&& Screened(FVector(X * 4200, Y * 1500, 506), FVector(0, Y * 1500, 506))
						&& Clear(FVector(X * 3600, Y * 1500, 350), FVector(X * 3600, 0, 350));
					bJumps &= HasBlock(FVector(X * 400, Y * 350, 700), FVector(200, 100, 100))
						&& HasBlock(FVector(X * 1000, Y * 600, 105), FVector(200, 300, 210))
						&& HasBlock(FVector(X * 800, Y * 600, 215), FVector(200, 300, 430))
						&& Clear(FVector(0, Y * 250, 650), FVector(0, 0, 650))
						// Standing clearance across the crests of both jump routes.
						&& Clear(FVector(X * 1000, Y * 600, 460), FVector(X * 1400, Y * 600, 460))
						&& Clear(FVector(X * 1000, Y * 600, 460), FVector(X * 800, Y * 600, 460))
						&& Clear(FVector(X * 800, Y * 600, 680), FVector(X * 600, Y * 250, 680));
				}
			}
			if (Flags & SBKeelBit_B1_Overwatch) { Check(TEXT("Keel traversal: B1 inward stairs, full rear decks and clear Dock entries"), bBridge); }
			if (Flags & SBKeelBit_B2_FlankBalcony) { Check(TEXT("Keel traversal: B2 balcony turns and flights toward mid"), bBalcony); }
			if (Flags & SBKeelBit_B3_DockStairs) { Check(TEXT("Keel traversal: B3 Dock flights flush with the band wall"), bDock); }
			if (Flags & SBKeelBit_B4_CoverFlag) { Check(TEXT("Keel traversal: B4 long lanes interrupted, flag stands screened from Pod"), bCover); }
			if (Flags & SBKeelBit_B5_SkillJumps) { Check(TEXT("Keel traversal: B5 crane steps, low rims, catwalk cover and open lift exits"), bJumps); }
			return true;
		}, 5.f });

	Steps.Add({ TEXT("Keel traversal: Galleries stair foot to walkway"),
		nullptr,
		[this, Arena, Flags](float)
		{
			// Measure actual edge-to-edge space to both the slab and its access
			// flight, which now lies directly opposite the new foot at |x|=1300.
			const FShieldbreakMapLayout& Layout = Arena->GetLayout();
			int32 Sides = 0;
			double Least = 1.0e6;
			for (const FLane& Lane : Lanes(Arena))
			{
				if (!Lane.bRamp || Lane.From.Z != 0 || Lane.To.Y >= -2000 || Lane.To.Y <= -3000 || FMath::Abs(Lane.To.X) >= 3000)
				{
					continue;
				}
				const FVector Across = SideOf(Lane) * Lane.HalfWidth;
				FBox Foot(ForceInit);
				Foot += Lane.From - Across;
				Foot += Lane.From + Across;
				for (const FShieldbreakMapBlock& Block : Layout.Blocks)
				{
					if (Block.Min.Y == -3600 && Block.Max.Z == 350 && Block.Min.Z == 310 && Block.Min.X * Lane.From.X > 0)
					{
						Least = FMath::Min(Least, GapBetween(Foot, FBox(Block.Min, Block.Max)));
						++Sides;
					}
				}
				for (const FShieldbreakMapRamp& Ramp : Layout.Ramps)
				{
					if (Ramp.Start.Y < -3000 && Ramp.Start.X * Lane.From.X > 0)
					{
						const FVector Edge(0, Ramp.Width * 0.5, 0);
						FBox Access(ForceInit);
						Access += Ramp.Start - Edge;
						Access += Ramp.End + Edge;
						Least = FMath::Min(Least, GapBetween(Foot, Access));
					}
				}
			}
			const FString Detail = FString::Printf(TEXT("%d/2 sides, minimum %.0f cm"), Sides, Least);
			if (Flags & SBKeelBit_B2_FlankBalcony)
			{
				Check(TEXT("Keel traversal: Galleries stair feet have at least 200 cm to the walkway"), Sides == 2 && Least >= 200.0, Detail);
			}
			else
			{
				Lines.Add(TEXT("INFO  B2 off, Galleries gap: ") + Detail);
			}
			return true;
		}, 5.f });

	Steps.Add({ TEXT("Keel traversal: both bridges and flank stairs connect to both crane arms"),
		nullptr,
		[this, Arena, Flags](float)
		{
			if (FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelCenteredNav")))
			{
				return true;
			}
			const FTransform ToWorld = Arena->GetActorTransform();
			const TArray<FVector>& Nodes = Arena->GetWaypoints();
			TArray<FString> Missing;
			// Require the actual floor sample at each destination. Nearest alone
			// can silently select the trench floor under a missing arm or balcony.
			const int32 Pod = Arena->FindNearestWaypoint(ToWorld.TransformPosition(FVector(0, 0, 700)), false);
			auto RoundTrip = [&](const FVector& Feet)
			{
				const FVector At = ToWorld.TransformPosition(Feet + FVector(0, 0, 50));
				const int32 Node = Arena->FindNearestWaypoint(At, false);
				TArray<int32> Route;
				if (!Nodes.IsValidIndex(Node) || !Nodes[Node].Equals(At, 2.0)
					|| !Arena->FindPath(Pod, Node, Route) || !Arena->FindPath(Node, Pod, Route))
				{
					Missing.Add(Feet.ToString());
				}
			};
			RoundTrip(FVector(0, 0, 650));
			for (const double X : { -1.0, 1.0 })
			{
				RoundTrip(FVector(X * 900, 0, 550));
				RoundTrip(FVector(X * 1200, 0, 400));
				for (const double Y : { -1.0, 1.0 })
				{
					RoundTrip(FVector(X * 4200, Y * 1500, 350));
					RoundTrip(FVector(X * 4500, Y * 2400, 350));
					if (Flags & SBKeelBit_B1_Overwatch)
					{
						RoundTrip(FVector(X * 5050, Y * 1500, 700));
						RoundTrip(FVector(X * 4800, Y * 900, 475));
					}
					if (Flags & SBKeelBit_B2_FlankBalcony)
					{
						RoundTrip(FVector(X * 2400, Y * 2100, 350));
						RoundTrip(FVector(X * 1500, Y * 2100, 100));
					}
					if (Flags & SBKeelBit_B3_DockStairs)
					{
						RoundTrip(FVector(X * 3600, Y * 2400, 200));
					}
				}
			}
			Check(TEXT("Keel traversal: bot paths both ways to both arms, bridges, docks and balconies"), Missing.IsEmpty(),
				FString::Printf(TEXT("%d nodes, missing round trips: %s"), Nodes.Num(), *FString::Join(Missing, TEXT("; "))));
			return true;
		}, 5.f });

	Steps.Add({ TEXT("Keel traversal: no wall dressing in doors or stairs"),
		nullptr,
		[this, Arena, Report, Flags](float Elapsed)
		{
			struct FPiece { FString Mesh; FTransform Where; FBox Local; FBox World; };
			TArray<FPiece> Pieces;
			TArray<FVector> Edges;   // points along every edge strip's lip
			TArray<FString> Overwatch;   // dressing in B1's flights or on its top landing
			int32 SupportedSills = 0;
			bool bHasPortals = false;
			TArray<UInstancedStaticMeshComponent*> Sets;
			Arena->GetComponents(Sets);
			const FTransform ToWorld = Arena->GetActorTransform();
			for (const UInstancedStaticMeshComponent* Set : Sets)
			{
				const UStaticMesh* Mesh = Set ? Set->GetStaticMesh() : nullptr;
				const FString Name = Mesh ? Mesh->GetName() : FString();
				const bool bEdge = Name.Contains(TEXT("KeelShell_EdgeStrip"));
				const bool bCurb = Name.Contains(TEXT("AlienRampEdge"));
				const bool bPortal = Name.Contains(TEXT("KeelShell_Portal"));
				const bool bConsole = Name.Contains(TEXT("KeelShell_BridgeConsole"));
				// Trim, window bars and lights also use Cube, even on machines without the local pack.
				if (!Mesh || !(bPortal || bEdge || bCurb || bConsole || IsWallDressing(Name))
					|| (Name == TEXT("Cube") && !Set->GetName().StartsWith(TEXT("KeelPackKit_"))))
				{
					continue;
				}
				bHasPortals |= bPortal;
				FBox Local = Mesh->GetBoundingBox();
				if (Name.Contains(TEXT("KeelShell_WallBay")) || Name.Contains(TEXT("KeelShell_Rib")))
				{
					// Their bounds reach 3.6 m out for the haunch under the ceiling; at a soldier's height they stay within 1.5 m.
					Local.Max.X = FMath::Min<double>(Local.Max.X, 150.0);
				}
				for (int32 Index = 0; Index < Set->GetInstanceCount(); ++Index)
				{
					FTransform Where;
					if (!Set->GetInstanceTransform(Index, Where, true))
					{
						continue;
					}
					Where = Where.GetRelativeTransform(ToWorld);
					if (bConsole)
					{
						// The flights' inner side is at |x| 4600 and their curb reaches 21.5 cm out of it.
						const FBox Body = Local.TransformBy(Where);
						const double Reach = FMath::Max(FMath::Abs(Body.Min.X), FMath::Abs(Body.Max.X));
						if ((Flags & SBKeelBit_B1_Overwatch) && Reach > 4578.5)
						{
							Overwatch.Add(FString::Printf(TEXT("console at (%.0f, %.0f) reaches %.1f"), Where.GetLocation().X, Where.GetLocation().Y, Reach));
						}
						continue;
					}
					if (bPortal)
					{
						// The shell sill ends at local +Y 60 (build_keel_shell_kit.py). Check only the downhill faces: the sill must end
						// before the second tread of the stairs out there, on the landing or (without one) on the top tread.
						const FVector Face = Where.GetLocation();
						if (FMath::IsNearlyEqual(FMath::Abs(Face.X), 2550.0, 1.0) && FMath::IsNearlyEqual(FMath::Abs(Face.Y), 2030.0, 1.0))
						{
							const double Tip = FMath::Abs(Where.TransformPosition(FVector(0.0, 60.0, 0.0)).Y);
							const FVector SillTip = Where.TransformPosition(FVector(0, 60, -5));
							const bool bSlab = Arena->GetLayout().Blocks.ContainsByPredicate([&SillTip](const FShieldbreakMapBlock& Block)
							{
								return FBox(Block.Min, Block.Max).IsInside(SillTip) && FMath::IsNearlyEqual(Block.Max.Z, SillTip.Z + 5, 1.0);
							});
							const bool bSupported = bSlab || Arena->GetLayout().Ramps.ContainsByPredicate([&Face, Tip](const FShieldbreakMapRamp& Ramp)
							{
								const bool bStartHigh = Ramp.Start.Z > Ramp.End.Z;
								const FVector& High = bStartHigh ? Ramp.Start : Ramp.End;
								const double Tread = FVector::Dist2D(Ramp.Start, Ramp.End) / 24.0;
								return FMath::IsNearlyEqual(High.X, Face.X, 1.0) && High.Y * Face.Y > 0.0 && FMath::IsNearlyEqual(High.Z, Face.Z, 1.0)
									&& Tip <= FMath::Abs(High.Y) + Tread;
							});
							if (Tip > 2030.0 && bSupported)
							{
								++SupportedSills;
							}
						}
						continue;
					}
					if (bEdge || bCurb)
					{
						// Without the shell, flat ledges use the same mesh as the sloped stair sides.
						// Both meshes pivot on the lip, along local X for curbs and Y for shell strips.
						const FVector First = Where.TransformPosition(bCurb ? FVector(Local.Min.X, 0.0, 0.0) : FVector(0.0, Local.Min.Y, 0.0));
						const FVector Last = Where.TransformPosition(bCurb ? FVector(Local.Max.X, 0.0, 0.0) : FVector(0.0, Local.Max.Y, 0.0));
						if (FMath::IsNearlyEqual(First.Z, Last.Z, 1.0))
						{
							const int32 Samples = FMath::Max(1, FMath::CeilToInt(FVector::Dist2D(First, Last) / 10.0));
							for (int32 Sample = 0; Sample < Samples; ++Sample)
							{
								Edges.Add(FMath::Lerp(First, Last, (Sample + 0.5) / Samples));
							}
						}
						continue;
					}
					Pieces.Add({ Name, Where, Local, Local.TransformBy(Where) });
				}
			}
			if (bHasPortals)
			{
				Report(TEXT("Keel traversal: flank door sills stay on the landing or top tread"), SupportedSills == 4,
					FString::Printf(TEXT("%d/4 supported"), SupportedSills));
			}
			if (Pieces.Num() == 0 && Edges.Num() == 0)
			{
				Lines.Add(TEXT("INFO  Keel traversal: no wall dressing on this machine (local packs missing, or switched off); nothing to check"));
				return true;
			}
			if (Flags & SBKeelBit_B1_Overwatch)
			{
				// The rear deck and the top landing (|x| 4600 to 4900, |y| to 450) are one floor: no lip or panel along the join.
				for (const FVector& Edge : Edges)
				{
					if (FMath::Abs(Edge.Z - 700.0) < 10.0 && FMath::IsNearlyEqual(FMath::Abs(Edge.X), 4900.0, 30.0) && FMath::Abs(Edge.Y) < 445.0)
					{
						Overwatch.Add(FString::Printf(TEXT("edge strip at (%.0f, %.0f)"), Edge.X, Edge.Y));
					}
				}
				for (const FPiece& Piece : Pieces)
				{
					for (const double X : { -4750.0, 4750.0 })
					{
						if (Piece.Mesh.Contains(TEXT("AlienPanel"))
							&& Piece.World.Intersect(FBox(FVector(X - 145.0, -445.0, 360.0), FVector(X + 145.0, 445.0, 690.0))))
						{
							Overwatch.Add(FString::Printf(TEXT("%s at (%.0f, %.0f)"), *Piece.Mesh, Piece.Where.GetLocation().X, Piece.Where.GetLocation().Y));
						}
					}
				}
				Check(TEXT("Keel traversal: B1 top landing join is bare and the helm consoles clear the stair curbs"), Overwatch.IsEmpty(),
					FString::Printf(TEXT("%d in the way; %s"), Overwatch.Num(), *FString::Join(Overwatch, TEXT("; "))));
			}
			TArray<FString> Inside, Crossed;
			for (const FLane& Lane : Lanes(Arena))
			{
				const FVector Side = SideOf(Lane), Ahead = Flat(Lane.To - Lane.From);
				const double Run = FVector::Dist2D(Lane.From, Lane.To);
				// Flights along a hull wall keep its 40 cm of ordinary cladding; a doorway only its frame's 16 cm.
				const double Half = Lane.HalfWidth - (Lane.bRamp ? 45.0 : 20.0);
				FBox Space(ForceInit);
				for (const double Across : { -Half, Half })
				{
					Space += Lane.From + Side * Across;
					Space += Lane.To + Side * Across + FVector(0.0, 0.0, 180.0);
				}
				for (const FPiece& Piece : Pieces)
				{
					if (!Piece.World.Intersect(Space))
					{
						continue;
					}
					bool bHit = false;
					for (double Along = 5.0; Along < Run && !bHit; Along += 10.0)
					{
						const FVector Floor = FMath::Lerp(Lane.From, Lane.To, Along / Run);
						for (int32 Column = -5; Column <= 5 && !bHit; ++Column)
						{
							for (const double Up : { 25.0, 60.0, 100.0, 140.0, 180.0 })   // from above the treads to head height
							{
								const FVector Point = Floor + Side * (Half * Column / 5.0) + FVector(0.0, 0.0, Up);
								bHit = bHit || Piece.Local.IsInsideOrOn(Piece.Where.InverseTransformPosition(Point));
							}
						}
					}
					if (bHit)
					{
						Inside.Add(FString::Printf(TEXT("%s: %s at (%.0f, %.0f, %.0f)"), *Lane.Name, *Piece.Mesh,
							Piece.Where.GetLocation().X, Piece.Where.GetLocation().Y, Piece.Where.GetLocation().Z));
					}
				}
				if (!Lane.bRamp)
				{
					// A drop edge belongs at a drop, never across a doorway.
					const FVector Middle = (Lane.From + Lane.To) * 0.5;
					const bool bStrip = Edges.ContainsByPredicate([&](const FVector& Edge)
					{
						const FVector Off = Edge - Middle;
						return FMath::Abs(Off.Z) < 10.0 && FMath::Abs(FVector::DotProduct(Off, Ahead)) < Run * 0.5
							&& FMath::Abs(FVector::DotProduct(Off, Side)) < Lane.HalfWidth - 5.0;
					});
					if (bStrip)
					{
						Crossed.Add(Lane.Name);
					}
					continue;
				}
				for (const FVector& End : { Lane.From, Lane.To })
				{
					const bool bStrip = Edges.ContainsByPredicate([&](const FVector& Edge)
					{
						const FVector Off = Edge - End;
						return FMath::Abs(Off.Z) < 10.0 && FMath::Abs(FVector::DotProduct(Off, Ahead)) < 30.0
							&& FMath::Abs(FVector::DotProduct(Off, Side)) < Lane.HalfWidth - 5.0;
					});
					if (bStrip)
					{
						Crossed.Add(FString::Printf(TEXT("%s at z %.0f"), *Lane.Name, End.Z));
					}
				}
			}
			if (Pieces.Num() > 0)
			{
				Report(TEXT("Keel traversal: no wall dressing stands in a doorway or on a flight"), Inside.Num() == 0,
					FString::Printf(TEXT("%d pieces looked at, %d in the way; %s"), Pieces.Num(), Inside.Num(), *FString::Join(Inside, TEXT("; "))));
			}
			if (Edges.Num() > 0)
			{
				Report(TEXT("Keel traversal: no edge strip crosses a doorway or a ramp's end"), Crossed.Num() == 0,
					FString::Printf(TEXT("%d crossings; %s"), Crossed.Num(), *FString::Join(Crossed, TEXT("; "))));
			}
			else
			{
				Lines.Add(TEXT("INFO  Keel traversal: no flat edge strips or curbs to check"));
			}
			return true;
		}, 5.f });

	// A real soldier over the flights that felt awkward. At the top the capsule must never rise over its standing height
	// on the landing: the old ramp ends lifted it 6 to 7 cm there (docs/playtests/2026-12-08_physics_pass7/Phys7Walk-Keel.csv).
	// Steer through the balcony turn by position. A timed straight walk can fall
	// off the balcony and still report the expected final floor height.
	struct FWalk { const TCHAR* Name; FVector Feet; FVector Turn; FVector End; };
	const bool bBalcony = (Flags & SBKeelBit_B2_FlankBalcony) != 0;
	const bool bRear = (Flags & SBKeelBit_B1_Overwatch) != 0;
	const FVector BreachDoor(-2550, 1500, 350);
	const FVector BreachTurn(-2550, bBalcony ? 2180 : 2300, 350);
	const FVector BreachFoot = bBalcony ? FVector(-1100, 2180, 0) : FVector(-2550, 3250, 0);
	const TArray<FWalk> Walks = {
		{ TEXT("out of a flank door and down its stairs"), BreachDoor, BreachTurn, BreachFoot },
		{ TEXT("up the flank stairs and in at the door"), BreachFoot, BreachTurn, BreachDoor },
		{ TEXT("out of a Galleries flank door and down its stairs"), FVector(2550, -1500, 350), FVector(2550, -BreachTurn.Y, 350), -BreachFoot },
		{ TEXT("up the Breach catwalk stairs"), FVector(-4150, 3350, 350), FVector(-3900, 3350, 350), FVector(-2950, 3350, 650) },
		{ TEXT("up the overwatch stairs"), bRear ? FVector(-4750, 1550, 350) : FVector(-4040, 1250, 350),
			bRear ? FVector(-4750, 1150, 350) : FVector(-4170, 1250, 350), bRear ? FVector(-4750, 200, 700) : FVector(-5000, 1250, 700) },
	};
	struct FWalkState { int32 Index = 0; bool bWalking = false; bool bTurned = false; double Highest = -1.0e6; };
	TSharedRef<FWalkState> State = MakeShared<FWalkState>();
	Steps.Add({ TEXT("Keel traversal: a soldier walks the doors and stairs without a bump"),
		[this, State]()
		{
			ClearDummies();
			*State = FWalkState();
		},
		[this, Arena, Report, Walks, State](float Elapsed)
		{
			if (!Walks.IsValidIndex(State->Index))
			{
				ClearDummies();
				return true;
			}
			const FWalk& Walk = Walks[State->Index];
			if (!A)
			{
				const FVector At = Arena->GetActorTransform().TransformPosition(Walk.Feet + FVector(0, 0, CapsuleHalfHeight + 8.f));
				A = SpawnDummy(At, static_cast<float>((Walk.Turn - Walk.Feet).Rotation().Yaw), true);
				Mark = Now();
				State->bWalking = false;
				State->bTurned = false;
				State->Highest = -1.0e6f;
				return false;
			}
			const FVector Feet = Arena->GetActorTransform().InverseTransformPosition(A->GetActorLocation()) - FVector(0, 0, A->GetSimpleCollisionHalfHeight());
			if (!State->bWalking)
			{
				if (Now() - Mark > 0.8f)   // landed and settled
				{
					State->bWalking = true;
					Mark = Now();
				}
				return false;
			}
			State->bTurned |= FVector::Dist2D(Feet, Walk.Turn) < 50.0;
			const FVector Target = State->bTurned ? Walk.End : Walk.Turn;
			A->AddMovementInput(Arena->GetActorTransform().TransformVectorNoScale(Flat(Target - Feet)), 1.f);
			State->Highest = FMath::Max(State->Highest, Feet.Z);
			const double Remaining = FVector::Dist2D(Feet, Walk.End);
			if (Remaining < 50.0 || Now() - Mark > 4.5f)
			{
				const UShieldbreakMovementComponent* Move = A->GetShieldbreakMovement();
				const double TopZ = FMath::Max(Walk.Feet.Z, Walk.End.Z);
				// Standing feet float about 2.2 cm over flat ground.
				Report(FString::Printf(TEXT("Keel traversal: %s"), Walk.Name),
					State->bTurned && Remaining < 50.0 && State->Highest < TopZ + 3.5 && FMath::Abs(Feet.Z - Walk.End.Z) < 5.0 && Move && Move->IsMovingOnGround(),
					FString::Printf(TEXT("peak %.1f cm above landing, end offset XY %.1f, Z %.1f cm"), State->Highest - TopZ, Remaining, Feet.Z - Walk.End.Z));
				++State->Index;
				ClearDummies();
			}
			return false;
		}, 30.f });

	if (!FParse::Param(FCommandLine::Get(), TEXT("SBTraversalShots")))
	{
		return;
	}
	// One view per fixed spot, from eye height (White side, mirrored on Black). t06, t07 and t16 to t24 are the door landings: shoot
	// them again with -SBNoKeelDoorLandings for the "before" set.
	struct FView { const TCHAR* Name; FVector From; FVector LookAt; };
	const FView Views[] = {
		{ TEXT("t01_catwalk_stairs_up"), FVector(-4150.0, 3300.0, 506.0), FVector(-3200.0, 3450.0, 760.0) },
		{ TEXT("t02_catwalk_stairs_top"), FVector(-3450.0, 3350.0, 700.0), FVector(-3000.0, 3350.0, 690.0) },
		{ TEXT("t03_catwalk_stairs_down"), FVector(-3050.0, 3350.0, 806.0), FVector(-3900.0, 3350.0, 430.0) },
		{ TEXT("t04_walkway_stairs_down"), FVector(-2050.0, -3350.0, 506.0), FVector(-1200.0, -3350.0, 60.0) },
		{ TEXT("t05_walkway_stairs_up"), FVector(-950.0, -3250.0, 156.0), FVector(-1800.0, -3350.0, 420.0) },
		{ TEXT("t06_flank_door_out"), FVector(-2550.0, 1650.0, 506.0), FVector(-2550.0, 2600.0, 200.0) },
		{ TEXT("t07_flank_door_from_breach"), FVector(-2300.0, 3250.0, 156.0), FVector(-2550.0, 2030.0, 480.0) },
		{ TEXT("t08_bridge_door_out"), FVector(-4250.0, 1500.0, 506.0), FVector(-3500.0, 1500.0, 440.0) },
		{ TEXT("t09_bridge_door_in"), FVector(-3530.0, 1500.0, 506.0), FVector(-3900.0, 1700.0, 450.0) },
		{ TEXT("t10_overwatch_stairs_foot"), FVector(-4230.0, 1470.0, 506.0), FVector(-4750.0, 850.0, 530.0) },
		{ TEXT("t11_overwatch_stairs_down"), FVector(-4950.0, 250.0, 856.0), FVector(-4750.0, 1250.0, 380.0) },
		{ TEXT("t12_bridge_window_sill"), FVector(-4250.0, 400.0, 506.0), FVector(-3900.0, -100.0, 455.0) },
		{ TEXT("t13_dock_stairs_down"), FVector(-4150.0, 2280.0, 506.0), FVector(-3300.0, 2280.0, 60.0) },
		{ TEXT("t14_trench_mouth_jamb"), FVector(-700.0, 1500.0, 156.0), FVector(-1000.0, 2050.0, 200.0) },
		{ TEXT("t15_crane_arm_foot"), FVector(-1700.0, 150.0, 506.0), FVector(-1250.0, 0.0, 360.0) },
		{ TEXT("t16_flank_landing_side"), FVector(-3050.0, 2850.0, 156.0), FVector(-2550.0, 2200.0, 340.0) },
		{ TEXT("t17_flank_landing_ahead"), FVector(-2550.0, 2080.0, 506.0), FVector(-2550.0, 2900.0, 100.0) },
		{ TEXT("t18_galleries_door_out"), FVector(-2550.0, -1650.0, 506.0), FVector(-2550.0, -2600.0, 200.0) },
		{ TEXT("t19_galleries_door_from_floor"), FVector(-2600.0, -3250.0, 156.0), FVector(-2550.0, -2030.0, 480.0) },
		{ TEXT("t20_galleries_landing_side"), FVector(-3050.0, -2800.0, 156.0), FVector(-2550.0, -2200.0, 340.0) },
		{ TEXT("t21_black_flank_door_out"), FVector(2550.0, 1650.0, 506.0), FVector(2550.0, 2600.0, 200.0) },
		{ TEXT("t22_black_flank_landing_side"), FVector(3050.0, 2850.0, 156.0), FVector(2550.0, 2200.0, 340.0) },
		{ TEXT("t23_black_galleries_door_out"), FVector(2550.0, -1650.0, 506.0), FVector(2550.0, -2600.0, 200.0) },
		{ TEXT("t24_black_galleries_landing_side"), FVector(3050.0, -2800.0, 156.0), FVector(2550.0, -2200.0, 340.0) },
		{ TEXT("t25_bridge_door_in_to_stairs"), FVector(-3900.0, 1500.0, 506.0), FVector(-4750.0, 1100.0, 440.0) },
		{ TEXT("t26_dock_door_in_to_stairs"), FVector(-4450.0, 2150.0, 506.0), FVector(-4450.0, 1250.0, 450.0) },
	};
	for (const FView& View : Views)
	{
		const FTransform Camera((View.LookAt - View.From).Rotation(), View.From);
		Steps.Add({ FString::Printf(TEXT("Keel traversal view %s"), View.Name),
			[this, Arena, Camera]()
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
					Viewer->SetViewTarget(ChaseCamera);
					if (AHUD* Overlay = FParse::Param(FCommandLine::Get(), TEXT("SBCleanShots")) ? Viewer->GetHUD() : nullptr) { Overlay->bShowHUD = false; }
				}
			},
			[this, Name = FString(View.Name)](float Elapsed)
			{
				if (Phase == 0 && Elapsed > 2.5f)   // let streaming and exposure settle
				{
					TakeShot(Name, false);
					Phase = 1;
				}
				return Elapsed > 3.5f;
			}, 8.f });
	}
}
