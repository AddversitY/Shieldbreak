// Keel's doors and stairs (-SBTestFilter=traversal on ?Map=Keel): a standing capsule fits through every deck door and up
// every ramp, no ramp end or threshold stands proud of its floor, no wall dressing fills a doorway or a flight, and a
// soldier walks the awkward ones without a bump. With -SBNoKeelTraversalFix (the old geometry) the same measurements are
// written as INFO lines instead of checks, so a "before" run shows what the fix removed.
// The one exception is the floor between each door and the nearest stairs: that is always a check, so it fails with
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
	TArray<FLane> Lanes(const FShieldbreakMapLayout& Layout)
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
			for (const double X : { -3900.0, 3900.0 })
			{
				AddDoor(FVector(X, Side * 1650.0, 350.0), FVector(1.0, 0.0, 0.0));
			}
		}
		for (const FShieldbreakMapRamp& Ramp : Layout.Ramps)
		{
			const bool bUp = Ramp.End.Z > Ramp.Start.Z;
			const FVector Low = bUp ? Ramp.Start : Ramp.End, High = bUp ? Ramp.End : Ramp.Start;
			Out.Add({ FString::Printf(TEXT("ramp (%.0f, %.0f, %.0f) up to %.0f"), Low.X, Low.Y, Low.Z, High.Z), Low, High, Ramp.Width * 0.5, true });
		}
		return Out;
	}

	/** The least level floor from a doorway to the nearest stairs (cm). The flank landings are 270 deep; the overwatch stairs
	 *  start 240 inside the bridges' side doors. */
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
	const bool bFixOn = !FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelTraversalFix"));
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
			for (const FLane& Lane : Lanes(Arena->GetLayout()))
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
		[this, Arena](float Elapsed)
		{
			const FShieldbreakMapLayout& Layout = Arena->GetLayout();
			struct FOpening { FString Name; FBox Box; double Floor; };
			TArray<FOpening> Openings;
			TArray<FLane> DeckDoors;
			for (const FLane& Lane : Lanes(Layout))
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
			for (const FOpening& Opening : Openings)
			{
				double Gap = 1.0e6;
				for (const FShieldbreakMapRamp& Ramp : Layout.Ramps)
				{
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
				if (Gap < MinDoorFloor - 1.0)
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
			TArray<FString> Short;
			for (const FLane& Door : DeckDoors)
			{
				const FVector Middle = (Door.From + Door.To) * 0.5, Through = Flat(Door.To - Door.From), Side = SideOf(Door);
				for (const double Out : { -1.0, 1.0 })
				{
					double Level = MinDoorFloor;
					for (const double Across : { -(Door.HalfWidth - 45.0), 0.0, Door.HalfWidth - 45.0 })
					{
						for (double Along = 5.0; Along < Level; Along += 10.0)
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
					if (Level < MinDoorFloor)
					{
						const FVector Face = Middle + Through * (Out * 30.0);
						Short.Add(FString::Printf(TEXT("%s, face (%.0f, %.0f): level for %.0f cm"), *Door.Name, Face.X, Face.Y, Level));
					}
				}
			}
			Check(TEXT("Keel traversal: solid level floor for 240 cm out of both faces of every deck door"), Short.Num() == 0,
				FString::Printf(TEXT("%d short; %s (expected to fail with the landings switched off)"), Short.Num(), *FString::Join(Short, TEXT("; "))));
			return true;
		}, 5.f });

	Steps.Add({ TEXT("Keel traversal: no wall dressing in doors or stairs"),
		nullptr,
		[this, Arena, Report](float Elapsed)
		{
			struct FPiece { FString Mesh; FTransform Where; FBox Local; FBox World; };
			TArray<FPiece> Pieces;
			TArray<FVector> Edges;   // points along every edge strip's lip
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
				// Trim, window bars and lights also use Cube, even on machines without the local pack.
				if (!Mesh || !(bPortal || bEdge || bCurb || IsWallDressing(Name))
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
					if (bPortal)
					{
						// The shell sill ends at local +Y 60 (build_keel_shell_kit.py). Check only the downhill faces: the sill must end
						// before the second tread of the stairs out there, on the landing or (without one) on the top tread.
						const FVector Face = Where.GetLocation();
						if (FMath::IsNearlyEqual(FMath::Abs(Face.X), 2550.0, 1.0) && FMath::IsNearlyEqual(FMath::Abs(Face.Y), 2030.0, 1.0))
						{
							const double Tip = FMath::Abs(Where.TransformPosition(FVector(0.0, 60.0, 0.0)).Y);
							const bool bSupported = Arena->GetLayout().Ramps.ContainsByPredicate([&Face, Tip](const FShieldbreakMapRamp& Ramp)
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
			TArray<FString> Inside, Crossed;
			for (const FLane& Lane : Lanes(Arena->GetLayout()))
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
	struct FWalk { const TCHAR* Name; FVector Feet; float Yaw; float Seconds; float TopZ; float EndZ; };
	const TArray<FWalk> Walks = {
		{ TEXT("out of a flank door and down its stairs"), FVector(-2550.0, 1500.0, 350.0), 90.f, 2.9f, 350.f, 0.f },
		{ TEXT("up the flank stairs and in at the door"), FVector(-2550.0, 3250.0, 0.0), -90.f, 2.9f, 350.f, 350.f },
		{ TEXT("out of a Galleries flank door and down its stairs"), FVector(2550.0, -1500.0, 350.0), -90.f, 2.9f, 350.f, 0.f },
		{ TEXT("up the Breach catwalk stairs"), FVector(-4150.0, 3350.0, 350.0), 0.f, 2.4f, 650.f, 650.f },
		{ TEXT("up the overwatch stairs"), FVector(-4040.0, 1250.0, 350.0), 180.f, 1.7f, 700.f, 700.f },
	};
	struct FWalkState { int32 Index = 0; bool bWalking = false; float Highest = -1.0e6f; };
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
				A = SpawnDummy(Arena->GetActorTransform().TransformPosition(Walk.Feet + FVector(0.0, 0.0, CapsuleHalfHeight + 8.0)), Walk.Yaw, true);
				Mark = Now();
				State->bWalking = false;
				State->Highest = -1.0e6f;
				return false;
			}
			const float FeetZ = static_cast<float>(Arena->GetActorTransform().InverseTransformPosition(A->GetActorLocation()).Z) - A->GetSimpleCollisionHalfHeight();
			if (!State->bWalking)
			{
				if (Now() - Mark > 0.8f)   // landed and settled
				{
					State->bWalking = true;
					Mark = Now();
				}
				return false;
			}
			A->AddMovementInput(FRotator(0.f, Walk.Yaw, 0.f).Vector(), 1.f);
			State->Highest = FMath::Max(State->Highest, FeetZ);
			if (Now() - Mark > Walk.Seconds)
			{
				const UShieldbreakMovementComponent* Move = A->GetShieldbreakMovement();
				// Standing feet float about 2.2 cm over flat ground.
				Report(FString::Printf(TEXT("Keel traversal: %s"), Walk.Name),
					State->Highest < Walk.TopZ + 3.5f && FMath::Abs(FeetZ - Walk.EndZ) < 5.f && Move && Move->IsMovingOnGround(),
					FString::Printf(TEXT("feet highest %.1f cm over the landing, ended %.1f cm from the %.0f floor"), State->Highest - Walk.TopZ, FeetZ - Walk.EndZ, Walk.EndZ));
				++State->Index;
				ClearDummies();
			}
			return false;
		}, 30.f });

	if (!FParse::Param(FCommandLine::Get(), TEXT("SBTraversalShots")))
	{
		return;
	}
	// One view per fixed spot, from eye height (red side; blue mirrors it). t06, t07 and t16 to t24 are the door landings: shoot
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
		{ TEXT("t08_bridge_door_out"), FVector(-4250.0, 1650.0, 506.0), FVector(-3500.0, 1750.0, 440.0) },
		{ TEXT("t09_bridge_door_in"), FVector(-3350.0, 1750.0, 506.0), FVector(-3900.0, 1700.0, 450.0) },
		{ TEXT("t10_overwatch_stairs_foot"), FVector(-3850.0, 1750.0, 506.0), FVector(-4350.0, 1200.0, 430.0) },
		{ TEXT("t11_overwatch_stairs_down"), FVector(-4950.0, 1250.0, 856.0), FVector(-4100.0, 1250.0, 380.0) },
		{ TEXT("t12_bridge_window_sill"), FVector(-4250.0, 250.0, 506.0), FVector(-3900.0, -100.0, 455.0) },
		{ TEXT("t13_dock_stairs_down"), FVector(-4150.0, 2500.0, 506.0), FVector(-3300.0, 2500.0, 60.0) },
		{ TEXT("t14_trench_mouth_jamb"), FVector(-700.0, 1500.0, 156.0), FVector(-1000.0, 2050.0, 200.0) },
		{ TEXT("t15_crane_arm_foot"), FVector(-1700.0, 150.0, 506.0), FVector(-1250.0, 0.0, 360.0) },
		{ TEXT("t16_flank_landing_side"), FVector(-3050.0, 2850.0, 156.0), FVector(-2550.0, 2200.0, 340.0) },
		{ TEXT("t17_flank_landing_ahead"), FVector(-2550.0, 2080.0, 506.0), FVector(-2550.0, 2900.0, 100.0) },
		{ TEXT("t18_galleries_door_out"), FVector(-2550.0, -1650.0, 506.0), FVector(-2550.0, -2600.0, 200.0) },
		{ TEXT("t19_galleries_door_from_floor"), FVector(-2300.0, -3250.0, 156.0), FVector(-2550.0, -2030.0, 480.0) },
		{ TEXT("t20_galleries_landing_side"), FVector(-3050.0, -2800.0, 156.0), FVector(-2550.0, -2200.0, 340.0) },
		{ TEXT("t21_blue_flank_door_out"), FVector(2550.0, 1650.0, 506.0), FVector(2550.0, 2600.0, 200.0) },
		{ TEXT("t22_blue_flank_landing_side"), FVector(3050.0, 2850.0, 156.0), FVector(2550.0, 2200.0, 340.0) },
		{ TEXT("t23_blue_galleries_door_out"), FVector(2550.0, -1650.0, 506.0), FVector(2550.0, -2600.0, 200.0) },
		{ TEXT("t24_blue_galleries_landing_side"), FVector(3050.0, -2800.0, 156.0), FVector(2550.0, -2200.0, 340.0) },
		{ TEXT("t25_bridge_door_in_to_stairs"), FVector(-3900.0, 1650.0, 506.0), FVector(-4500.0, 1300.0, 440.0) },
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
