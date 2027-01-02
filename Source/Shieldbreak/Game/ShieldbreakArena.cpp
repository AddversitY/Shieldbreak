#include "Game/ShieldbreakArena.h"

#include "Shieldbreak.h"
#include "ComponentRecreateRenderStateContext.h"
#include "Components/AudioComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/DecalComponent.h"
#include "Misc/Paths.h"
#include "Misc/PackageName.h"
#include "GameFramework/RotatingMovementComponent.h"
#include "HAL/IConsoleManager.h"
#include "Components/SkyLightComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Audio/ShieldbreakAmbience.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/HitResult.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/SkyLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/ShieldbreakGameMode.h"
#include "Game/ShieldbreakGameState.h"
#include "Game/ShieldbreakKeelLayout.h"
#include "Game/ShieldbreakKeelLoop3Visuals.h"
#include "Game/ShieldbreakKeelLoop5Declutter.h"
#include "Game/ShieldbreakKeelLoop5Visuals.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Math/Color.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "ProceduralMeshComponent.h"
#include "Test/ShieldbreakNetworkTest.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"
#include "Weapons/ShieldbreakWeaponPickup.h"
#include "Weapons/ShieldbreakPowerup.h"
#include "Game/ShieldbreakGravLift.h"
#include "Game/ShieldbreakKeelArtifacts.h"
#include "Game/ShieldbreakKeelLoop5StructKit.h"
#include "Game/ShieldbreakMapArt.h"
#include "Game/ShieldbreakTeams.h"
#include "Visuals/ShieldbreakArt.h"

uint32 ShieldbreakKeelLayout::FromCommandLine()
{
	const TCHAR* Cmd = FCommandLine::Get();
	uint32 Flags = 0;
	// Keep the original negative controls: no traversal fix restores the old stair
	// joints and bridge approach, no door landings restores the perpendicular chute.
	if (!FParse::Param(Cmd, TEXT("SBNoKeelTraversalFix")))
	{
		Flags |= SBKeelBit_TraversalFix;
		if (!FParse::Param(Cmd, TEXT("SBNoKeelB1"))) { Flags |= SBKeelBit_B1_Overwatch; }
		if (!FParse::Param(Cmd, TEXT("SBNoKeelDoorLandings")))
		{
			Flags |= SBKeelBit_DoorLandings;
			if (!FParse::Param(Cmd, TEXT("SBNoKeelB2"))) { Flags |= SBKeelBit_B2_FlankBalcony; }
		}
	}
	if (!FParse::Param(Cmd, TEXT("SBNoKeelB3"))) { Flags |= SBKeelBit_B3_DockStairs; }
	if (!FParse::Param(Cmd, TEXT("SBNoKeelB4"))) { Flags |= SBKeelBit_B4_CoverFlag; }
	if (!FParse::Param(Cmd, TEXT("SBNoKeelB5"))) { Flags |= SBKeelBit_B5_SkillJumps; }
	if (FParse::Param(Cmd, TEXT("SBKeelLoop4Sightlines"))) { Flags |= SBKeelBit_Loop4Sightlines; }
	return Flags;
}

namespace ShieldbreakArenaPrivate
{
	constexpr float WaypointLift = 50.f;
	/** Grid spacing of the navigation scan, and the longest walk link (covers two grid steps and diagonals). */
	constexpr float NavGridStep = 300.f;
	constexpr float MaxLinkDistance = 650.f;
	constexpr float MaxDropHeight = 700.f;

	const TArray<int32> EmptyNeighbors;

	/** Surface kind (an MI_SB_World_<Kind> instance) for a palette style; None keeps the flat colour. */
	FName SurfaceKind(FName Style)
	{
		static const FName Glow(TEXT("glow")), Water(TEXT("water")), Floor(TEXT("floor")), Grass(TEXT("grass"));
		static const FName Stone(TEXT("stone")), Rock(TEXT("rock")), Sand(TEXT("sand"));
		if (Style.IsNone() || Style == Glow || Style == Water)
		{
			return NAME_None;
		}
		if (Style == Floor)
		{
			return TEXT("Tile");
		}
		if (Style == Grass)
		{
			return TEXT("Grass");
		}
		if (Style == Stone || Style == Rock || Style == Sand)
		{
			return TEXT("Stone");
		}
		// Walls, towers, bridges, team bases, cover, ramps: Forerunner-style metal panels.
		return TEXT("Panel");
	}

	/** Built structures (not the floor or natural rock) get glowing trim. */
	bool HasTrim(FName Style)
	{
		return SurfaceKind(Style) == FName(TEXT("Panel")) && Style != FName(TEXT("ramp")) && Style != FName(TEXT("slide"));
	}

	const FName RedStyle(TEXT("red")), BlueStyle(TEXT("blue"));
	const FLinearColor TeamPlateColors[] = { FLinearColor(0.48f, 0.45f, 0.40f), FLinearColor(0.075f, 0.073f, 0.070f) };
	const FLinearColor TeamStoneTints[] = { FLinearColor(1.02f, 1.0f, 0.94f), FLinearColor(0.34f, 0.33f, 0.32f) };

	// The generated layouts often use "red" for both halves. Their team sides are ordered by X.
	uint8 TeamForBlockStyle(FName Style, double CenterX)
	{
		if (Style == BlueStyle)
		{
			return ShieldbreakTeams::Blue;
		}
		if (Style == RedStyle)
		{
			return CenterX > 0.0 ? ShieldbreakTeams::Blue : ShieldbreakTeams::Red;
		}
		return ShieldbreakTeams::NoTeam;
	}

	/** Lumen bounce light and reflections are on unless -SBNoLumen (see SpawnLighting). */
	bool UsesLumen()
	{
		return !FParse::Param(FCommandLine::Get(), TEXT("SBNoLumen"));
	}

	/** One piece of Keel's shell kit (Art/blender/build_keel_shell_kit.py), or null until Tools/ImportKeelShell.bat ran. */
	UStaticMesh* LoadKeelShell(const TCHAR* Piece)
	{
		return ShieldbreakArt::Load<UStaticMesh>(*FString::Printf(TEXT("/Game/Shieldbreak/Art/MapKit/SM_SB_Kit_KeelShell_%s.SM_SB_Kit_KeelShell_%s"), Piece, Piece));
	}

	/** Keel's shell look (2026-11-25, docs/KEEL_SHELL_KIT.md): the curved glossy hull bays, deck plates, edge strips and
	 *  arched doors, plus the darker lighting that goes with them (locked exposure, low sky light). On by default in the
	 *  alien look once the kit is imported; without the meshes Keel keeps its previous look. -SBNoKeelShell keeps the
	 *  previous look (geometry and lighting both) for side-by-side comparisons. */
	bool KeelShellOn(FName MapId)
	{
		return MapId == FName(TEXT("Keel")) && !FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelShell"))
			&& !FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelAlienSlice")) && LoadKeelShell(TEXT("WallBay")) != nullptr;
	}

	/** A/B the four beauty touch-ups independently of the shell and Lumen settings. */
	bool KeelRoughFixOn()
	{
		return !FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelRoughFix"));
	}

	/** Construction-time palette only. Keep the rough-spot and Lumen comparisons independent. */
	bool KeelPass2On(FName MapId)
	{
		return MapId == FName(TEXT("Keel")) && !FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelPass2"));
	}

	// Keel traversal fix begin
	/** The overwatch stairs' foot stood 170 cm from the window wall, beside the bridge's side doors: 70 cm more floor to
	 *  turn on. Their top, width and the overwatch stay (26.6 to 29.1 degrees; the map rules allow 30). */
	void WidenOverwatchStairFoot(FShieldbreakMapLayout& Layout)
	{
		for (FShieldbreakMapRamp& Ramp : Layout.Ramps)
		{
			if (FMath::IsNearlyEqual(FMath::Abs(Ramp.Start.X), 4100.0, 1.0) && FMath::IsNearlyEqual(FMath::Abs(Ramp.End.X), 4800.0, 1.0)
				&& FMath::IsNearlyEqual(FMath::Abs(Ramp.Start.Y), 1250.0, 1.0))
			{
				Ramp.Start.X += Ramp.Start.X > 0.0 ? 70.0 : -70.0;
			}
		}
	}

	// Keel door landings begin
	/** The wall's outer face, the landing's outer edge and the stairs' new foot (distance from the map's long axis). */
	constexpr double FlankWallY = 2030.0, FlankLandingY = 2300.0, FlankFootY = 3000.0;

	/** The original landing or the wider B2 balcony. */
	bool IsFlankLanding(const FShieldbreakMapBlock& Block)
	{
		const FVector Middle = (Block.Min + Block.Max) * 0.5, Size = Block.Max - Block.Min;
		return (Middle.GetAbs().Equals(FVector(2550, 2165, 330), 1.0) && Size.Equals(FVector(500, 270, 40), 1.0))
			|| (Middle.GetAbs().Equals(FVector(2400, 2180, 330), 1.0) && Size.Equals(FVector(800, 300, 40), 1.0));
	}

	/** True when a landing carries the floor on at Point. */
	bool OnFlankLanding(const FShieldbreakMapLayout& Layout, const FVector& Point)
	{
		return Layout.Blocks.ContainsByPredicate([&Point](const FShieldbreakMapBlock& Block)
		{
			return IsFlankLanding(Block) && FBox(Block.Min, Block.Max).IsInside(Point);
		});
	}

	/** Each flank flight moves 270 cm out from its door and a slab as wide as the door fills the space, open underneath like the
	 *  Galleries walkway. The flight keeps its width and height; its run goes from 800 to 700 cm, the docks' own stair
	 *  (23.6 to 26.6 degrees), so its foot only moves 170 cm into the lane. */
	void AddFlankDoorLandings(FShieldbreakMapLayout& Layout)
	{
		for (FShieldbreakMapRamp& Ramp : Layout.Ramps)
		{
			if (!FMath::IsNearlyEqual(FMath::Abs(Ramp.Start.X), 2550.0, 1.0) || !FMath::IsNearlyEqual(FMath::Abs(Ramp.Start.Y), FlankWallY, 1.0))
			{
				continue;
			}
			const double Side = Ramp.Start.Y > 0.0 ? 1.0 : -1.0, Floor = Ramp.Start.Z;
			Ramp.Start.Y = Side * FlankLandingY;
			Ramp.End.Y = Side * FlankFootY;
			FBox Slab(ForceInit);
			Slab += FVector(Ramp.Start.X - Ramp.Width * 0.5, Side * FlankWallY, Floor - 40.0);
			Slab += FVector(Ramp.Start.X + Ramp.Width * 0.5, Side * FlankLandingY, Floor);
			Layout.Blocks.Add({ Slab.Min, Slab.Max, FLinearColor(0.23f, 0.24f, 0.26f), FName(TEXT("metal")) });
		}
	}
	// Keel door landings end

	// All edits are in map-local cm, before collision, dressing and the server's waypoint scan.
	// Describe one quadrant, then reflect both corners (including their min/max order).
	FBox KeelBounds(double X, double Y, const FVector& Low, const FVector& High)
	{
		FBox Bounds(ForceInit);
		Bounds += FVector(X * Low.X, Y * Low.Y, Low.Z);
		Bounds += FVector(X * High.X, Y * High.Y, High.Z);
		return Bounds;
	}

	void AddKeelBlock(FShieldbreakMapLayout& Layout, const FBox& Bounds, const TCHAR* Style = TEXT("metal"))
	{
		Layout.Blocks.Add({ Bounds.Min, Bounds.Max, FLinearColor(0.23f, 0.24f, 0.26f), FName(Style) });
	}

	/** B1's shared top landing, which carries the rear deck's floor on at z 700. */
	bool IsOverwatchLanding(const FShieldbreakMapBlock& Block)
	{
		return ((Block.Min + Block.Max) * 0.5).GetAbs().Equals(FVector(4750, 0, 525), 1.0)
			&& (Block.Max - Block.Min).Equals(FVector(300, 900, 350), 1.0);
	}

	/** The part (from, to) of a wall cell From..To that B1's top landing does not cover. The landing is 9 m wide and the rear
	 *  deck's cells are 4 m, so it ends 50 cm into the cells beside it. Cells it does not touch come back whole. */
	FVector2D OverwatchFreeSpan(const FShieldbreakMapLayout& Layout, bool bAlongX, double Plane, double Z, double From, double To)
	{
		for (const FShieldbreakMapBlock& Block : Layout.Blocks)
		{
			if (bAlongX || !IsOverwatchLanding(Block) || !FMath::IsNearlyEqual(Block.Max.Z, Z, 1.0)
				|| !FMath::IsNearlyEqual(FMath::Abs(Plane), 4900.0, 1.0) || Plane * Block.Min.X < 0.0)
			{
				continue;
			}
			if (From < Block.Max.Y && To > Block.Max.Y) { From = Block.Max.Y; }
			if (From < Block.Min.Y && To > Block.Min.Y) { To = Block.Min.Y; }
		}
		return FVector2D(From, To);
	}

	// Opt-in (-SBKeelLoop4Sightlines, default off): open a diagonal exit lane past the exterior bridge
	// side-door cover (27_hero_door_out) while keeping cross-mid spawn-peek lines screened, and pull the
	// interior bridge helm consoles clear of the overwatch stair cheek/toe.
	// Kept above BuildOverwatch so Tools/check_keel_artifacts.py's B1-B5 default-layout scraper stays intact.
	void ApplyLoop4Sightlines(FShieldbreakMapLayout& Layout, uint32 Flags)
	{
		for (FShieldbreakMapBlock& Block : Layout.Blocks)
		{
			const FVector Center = (Block.Min + Block.Max) * 0.5;
			const double X = FMath::Sign(Center.X), Y = FMath::Sign(Center.Y);
			if ((Flags & SBKeelBit_B4_CoverFlag) && Center.GetAbs().Equals(FVector(3290, 1560, 455), 1.0))
			{
				// Trim 220 cm off the inboard edge (|y| 1150 -> 1370, 600 cm span = two 300 cm wall panels).
				// Joins the band wall at |y| 1970, keeps |y| 1500 spawn-peek screened, and opens ~35% of 27_hero_door_out.
				const FBox Baffle = KeelBounds(X, Y, FVector(3190, 1370, 350), FVector(3390, 1970, 560));
				Block.Min = Baffle.Min;
				Block.Max = Baffle.Max;
			}
			else if (!(Flags & SBKeelBit_B4_CoverFlag) && Center.GetAbs().Equals(FVector(3250, 1450, 415), 1.0))
			{
				// Base crate (B4 off): shift 150 cm outboard (|y| 1300..1600 -> 1450..1750), keeping 300x300x130 plinth size.
				const FBox Crate = KeelBounds(X, Y, FVector(3100, 1450, 350), FVector(3400, 1750, 480));
				Block.Min = Crate.Min;
				Block.Max = Crate.Max;
			}
			else if ((Flags & SBKeelBit_B1_Overwatch) && Center.GetAbs().Equals(FVector(4470, 750, 405), 1.0))
			{
				// Pull 80 cm further inboard in |x| (|x| 4370..4570 -> 4290..4490): 110 cm collision gap to B1 stair
				// stringer (|x| 4600), 69.5 cm visual gap from console rear lip to stair curb, 360 cm to window wall.
				const FBox Console = KeelBounds(X, Y, FVector(4290, 600, 350), FVector(4490, 900, 460));
				Block.Min = Console.Min;
				Block.Max = Console.Max;
			}
			else if (!(Flags & SBKeelBit_B1_Overwatch) && Center.GetAbs().Equals(FVector(4500, 750, 405), 1.0))
			{
				// Legacy bridge stairs (B1 off, |y| 1100..1400): pull 50 cm inboard in |y| (|y| 600..900 -> 550..850).
				const FBox Console = KeelBounds(X, Y, FVector(4400, 550, 350), FVector(4600, 850, 460));
				Block.Min = Console.Min;
				Block.Max = Console.Max;
			}
		}
	}

	// B1a. Climb inward along the rear wall to one shared top landing per bridge. The helm consoles
	// stand 30 cm off the inner stringers. From Dock there is 820 cm before the first step.
	void BuildOverwatch(FShieldbreakMapLayout& Layout)
	{
		for (FShieldbreakMapBlock& Block : Layout.Blocks)
		{
			const FVector Center = (Block.Min + Block.Max) * 0.5;
			if (Center.GetAbs().Equals(FVector(5000, 0, 350), 1.0))
			{
				const FBox Rear = KeelBounds(FMath::Sign(Center.X), 1.0, FVector(4900, -2000, 0), FVector(5200, 2000, 700));
				Block.Min = Rear.Min;
				Block.Max = Rear.Max;
			}
			if (Center.GetAbs().Equals(FVector(4500, 750, 405), 1.0))
			{
				// The console's lip reaches 19 cm past its block, into the new flight at |x| 4600.
				const double TowardMid = FMath::Sign(Center.X) * -30;
				Block.Min.X += TowardMid;
				Block.Max.X += TowardMid;
			}
		}
		for (const double X : { -1.0, 1.0 })
		{
			AddKeelBlock(Layout, KeelBounds(X, 1.0, FVector(4600, -450, 350), FVector(4900, 450, 700)));
		}
		for (FShieldbreakMapRamp& Ramp : Layout.Ramps)
		{
			if (Ramp.Start.GetAbs().Equals(FVector(4100, 1250, 350), 1.0))
			{
				const double X = FMath::Sign(Ramp.Start.X), Y = FMath::Sign(Ramp.Start.Y);
				Ramp.Start = FVector(X * 4750, Y * 1150, 350);
				Ramp.End = FVector(X * 4750, Y * 450, 700);
				// Fill down to the bridge deck. A thin flight leaves a crawl-in
				// pocket between the consoles and the rear landing.
				Ramp.Thickness = 320.f;
			}
		}
	}

	// B2. A 500 x 300 door apron plus a 300 x 300 turning square, open underneath.
	// Keep the tall columns and their exact kit sizes, set back from both parallel flights.
	void BuildFlankBalconies(FShieldbreakMapLayout& Layout)
	{
		for (FShieldbreakMapBlock& Block : Layout.Blocks)
		{
			const FVector Center = (Block.Min + Block.Max) * 0.5;
			const FVector Key(FMath::Abs(Center.X), Center.Y, Center.Z);
			const bool bBreach = Key.Equals(FVector(1800, 2450, 750), 1.0);
			if (bBreach || Key.Equals(FVector(2050, -2500, 750), 1.0))
			{
				const FVector Offset = bBreach ? FVector(0, 260, 0) : FVector(FMath::Sign(Center.X) * 100, -210, 0);
				Block.Min += Offset;
				Block.Max += Offset;
			}
		}
		for (FShieldbreakMapRamp& Ramp : Layout.Ramps)
		{
			if (Ramp.Start.GetAbs().Equals(FVector(2550, FlankWallY, 350), 1.0))
			{
				const double X = FMath::Sign(Ramp.Start.X), Y = FMath::Sign(Ramp.Start.Y);
				AddKeelBlock(Layout, KeelBounds(X, Y, FVector(2000, FlankWallY, 310), FVector(2800, 2330, 350)));
				Ramp.Width = 300.f;
				Ramp.Start = FVector(X * 2000, Y * 2180, 350);
				Ramp.End = FVector(X * 1300, Y * 2180, 0);
			}
		}
	}

	void BuildKeelLayout(FShieldbreakMapLayout& Layout, uint32 Flags)
	{
		if (Flags & SBKeelBit_B1_Overwatch)
		{
			BuildOverwatch(Layout);
		}
		else if (Flags & SBKeelBit_TraversalFix)
		{
			WidenOverwatchStairFoot(Layout);
		}
		if (Flags & SBKeelBit_B2_FlankBalcony)
		{
			BuildFlankBalconies(Layout);
		}
		else if (Flags & SBKeelBit_DoorLandings)
		{
			AddFlankDoorLandings(Layout);
		}
		if (Flags & SBKeelBit_B3_DockStairs)
		{
			// A flush dock stair would come within 130 cm of the old side opening
			// across the band wall. Recenter the full 5 m opening at |y|=1500,
			// leaving 280 cm to the flight and aligning with the centered bot grid.
			// Without B1 the opening stays put, clear of the old overwatch stairs.
			const bool bMoveDoors = ShieldbreakKeelLayout::BridgeDoorY(Flags) == 1500.0;
			for (FShieldbreakMapBlock& Block : Layout.Blocks)
			{
				if (!bMoveDoors || FMath::Abs((Block.Min.X + Block.Max.X) * 0.5) != 3900 || Block.Max.Z != 1500)
				{
					continue;
				}
				for (double* Edge : { &Block.Min.Y, &Block.Max.Y })
				{
					if (FMath::Abs(*Edge) == 1400 || FMath::Abs(*Edge) == 1900)
					{
						*Edge -= FMath::Sign(*Edge) * 150;
					}
				}
			}
			for (FShieldbreakMapRamp& Ramp : Layout.Ramps)
			{
				if (Ramp.Start.GetAbs().Equals(FVector(3900, 2500, 350), 1.0))
				{
					Ramp.Start.Y = Ramp.End.Y = FMath::Sign(Ramp.Start.Y) * (FlankWallY + Ramp.Width * 0.5);
				}
			}
		}

		// B4 replaces the low crates in the firing lane. B5 reuses the coolant plinths
		// for the lower step. Neither leaves an old block buried in the new geometry.
		for (FShieldbreakMapBlock& Block : Layout.Blocks)
		{
			const FVector Center = (Block.Min + Block.Max) * 0.5;
			const double X = FMath::Sign(Center.X), Y = FMath::Sign(Center.Y);
			if ((Flags & SBKeelBit_B4_CoverFlag) && Center.GetAbs().Equals(FVector(3250, 1450, 415), 1.0))
			{
				// Join the band wall. Clear of the flanking and bridge aprons by 390 and 480 cm.
				const FBox Baffle = KeelBounds(X, Y, FVector(3190, 1150, 350), FVector(3390, 1970, 560));
				Block.Min = Baffle.Min;
				Block.Max = Baffle.Max;
			}
			if ((Flags & SBKeelBit_B5_SkillJumps) && Center.GetAbs().Equals(FVector(900, 650, 65), 1.0))
			{
				const FBox Step = KeelBounds(X, Y, FVector(900, 450, 0), FVector(1100, 750, 210));
				Block.Min = Step.Min;
				Block.Max = Step.Max;
				Block.Style = FName(TEXT("cover"));
			}
		}
		for (const double X : { -1.0, 1.0 })
		{
			if (Flags & SBKeelBit_B4_CoverFlag)
			{
				// Command table and raised back screen against the window sill. Keep the
				// flag and its pickup approach in place and shield standing defenders too.
				AddKeelBlock(Layout, KeelBounds(X, 1.0, FVector(3930, -200, 350), FVector(4130, 200, 480)), TEXT("cover"));
				AddKeelBlock(Layout, KeelBounds(X, 1.0, FVector(3930, -150, 480), FVector(4030, 150, 580)), TEXT("cover"));
			}
			if (Flags & SBKeelBit_B5_SkillJumps)
			{
				// Stagger against the existing outer catwalk plinths. Leave the lift
				// landing on the pod axis and the crane arms completely clear.
				AddKeelBlock(Layout, KeelBounds(X, 1.0, FVector(1000, 3100, 650), FVector(1200, 3250, 760)), TEXT("cover"));
				for (const double Y : { -1.0, 1.0 })
				{
					AddKeelBlock(Layout, KeelBounds(X, Y, FVector(300, 300, 650), FVector(500, 400, 750)), TEXT("cover"));
					// 210 + 220 + 220 cm to the pod, or jump to the deck from step one.
					AddKeelBlock(Layout, KeelBounds(X, Y, FVector(700, 450, 0), FVector(900, 750, 430)), TEXT("cover"));
				}
			}
		}
		if (Flags & SBKeelBit_Loop4Sightlines)
		{
			ApplyLoop4Sightlines(Layout, Flags);
		}
	}

	bool KeelPass3On(FName MapId)
	{
		return MapId == FName(TEXT("Keel")) && !FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelPass3"));
	}

	/** One opaque M_SB_Surface instance per group of fixtures. */
	UMaterialInstanceDynamic* MakeKeelLine(UMaterialInterface* Surface, UObject* Outer, const FLinearColor& Emission)
	{
		UMaterialInstanceDynamic* Line = Surface ? UMaterialInstanceDynamic::Create(Surface, Outer) : nullptr;
		if (Line)
		{
			Line->SetVectorParameterValue(TEXT("BaseColor"), Emission * 0.2f);
			Line->SetVectorParameterValue(TEXT("EmissiveColor"), Emission);
			Line->SetScalarParameterValue(TEXT("EmissiveStrength"), 1.f);
			Line->SetScalarParameterValue(TEXT("Metallic"), 0.f);
			Line->SetScalarParameterValue(TEXT("Roughness"), 0.45f);
		}
		return Line;
	}

	void ApplyKeelSeams(UInstancedStaticMeshComponent* Set, UMaterialInterface* Line)
	{
		if (!Line)
		{
			return;
		}
		for (const TCHAR* Name : { TEXT("M_ShellGlowBlue"), TEXT("M_ShellGlowCyan") })
		{
			const int32 Slot = Set->GetMaterialIndex(FName(Name));
			if (Slot != INDEX_NONE)
			{
				Set->SetMaterial(Slot, Line);
			}
		}
	}

	/** The parts (from, to) of a block's top edge From..To that no ramp's end meets. The edge lies on the face at Plane, at
	 *  height Z, and runs along X or Y. Slivers under 20 cm are dropped. */
	TArray<FVector2D, TInlineAllocator<4>> RampFreeEdge(const FShieldbreakMapLayout& Layout, bool bAlongX, double Plane, double Z, double From, double To)
	{
		TArray<FVector2D, TInlineAllocator<4>> Parts;
		Parts.Add(FVector2D(From, To));
		for (const FShieldbreakMapRamp& Ramp : Layout.Ramps)
		{
			const bool bRunsAlongX = FMath::Abs(Ramp.End.X - Ramp.Start.X) > FMath::Abs(Ramp.End.Y - Ramp.Start.Y);
			if (bRunsAlongX == bAlongX)
			{
				continue;   // it passes along this edge, not through it
			}
			for (const FVector& End : { Ramp.Start, Ramp.End })
			{
				if (FMath::Abs((bAlongX ? End.Y : End.X) - Plane) > 40.0 || FMath::Abs(End.Z - Z) > 10.0)
				{
					continue;
				}
				const double Middle = bAlongX ? End.X : End.Y;
				const double Low = Middle - Ramp.Width * 0.5, High = Middle + Ramp.Width * 0.5;
				TArray<FVector2D, TInlineAllocator<4>> Left;
				for (const FVector2D& Part : Parts)
				{
					if (High <= Part.X || Low >= Part.Y)
					{
						Left.Add(Part);
						continue;
					}
					if (Low - Part.X >= 20.0) { Left.Add(FVector2D(Part.X, Low)); }
					if (Part.Y - High >= 20.0) { Left.Add(FVector2D(High, Part.Y)); }
				}
				Parts = Left;
			}
		}
		return Parts;
	}

	/** True when Space reaches into the room a player needs on any ramp: its whole run, up to 2.2 m over the surface. */
	bool MeetsFlight(const FShieldbreakMapLayout& Layout, const FBox& Space)
	{
		return Layout.Ramps.ContainsByPredicate([&Space](const FShieldbreakMapRamp& Ramp)
		{
			const bool bRunsAlongX = FMath::Abs(Ramp.End.X - Ramp.Start.X) > FMath::Abs(Ramp.End.Y - Ramp.Start.Y);
			const FVector Side = (bRunsAlongX ? FVector(0.0, 1.0, 0.0) : FVector(1.0, 0.0, 0.0)) * (Ramp.Width * 0.5);
			FBox Flight(ForceInit);
			Flight += Ramp.Start - Side;
			Flight += Ramp.Start + Side + FVector(0.0, 0.0, 220.0);
			Flight += Ramp.End - Side;
			Flight += Ramp.End + Side + FVector(0.0, 0.0, 220.0);
			return Space.Intersect(Flight);
		});
	}
	// Keel traversal fix end
	// ---- Keel FPS pass 3 (2027-01-01, docs/KEEL_FPS_RECOVERY.md) ----
	// No layout, collision, material, light or exposure change. -SBNoKeelFpsPass3 turns all of it off.

	bool KeelFpsPass3On(FName MapId)
	{
		return MapId == FName(TEXT("Keel")) && !FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelFpsPass3"));
	}

	/** A renderer setting Keel turns down while it is loaded: Unreal's own High value, used in place of Epic's. */
	struct FKeelFpsVar
	{
		const TCHAR* Name;
		const TCHAR* Group;       // the quality setting that owns it
		int32 Keel;
		bool bHigherIsCheaper;
		const TCHAR* OldName = nullptr;   // tried only when the engine has no setting called Name
		int32 Before = 0;
		int32 GroupLevel = 0;
		bool bApplied = false;
	};
	// All three only light see-through things (glass, smoke); solid surfaces never read them.
	static FKeelFpsVar KeelFpsVars[] = {
		{ TEXT("r.Lumen.TranslucencyVolume.GridPixelSize"), TEXT("sg.GlobalIlluminationQuality"), 64, true },    // Epic 32
		{ TEXT("r.Lumen.TranslucencyVolume.TraceFromVolume"), TEXT("sg.GlobalIlluminationQuality"), 0, false },  // Epic 1
		// Epic 64. UE 5.7 renamed it: reading the old name there raises an engine error that held up loading Keel for 3.9 s.
		{ TEXT("r.TranslucencyLightingVolume.Dim"), TEXT("sg.EffectsQuality"), 48, false, TEXT("r.TranslucencyLightingVolumeDim") } };
	/** The Keel arenas using them (two in an editor session with a client), so the last one out puts them back. */
	static TArray<const AActor*> KeelFpsUsers;

	int32 ConsoleInt(const TCHAR* Name)
	{
		const IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(Name);
		return Var ? Var->GetInt() : -1;
	}

	IConsoleVariable* FindKeelFpsVar(const FKeelFpsVar& Entry)
	{
		IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(Entry.Name);
		return Var || !Entry.OldName ? Var : IConsoleManager::Get().FindConsoleVariable(Entry.OldName);
	}

	void StartKeelFpsPass3(const AActor* User)
	{
		KeelFpsUsers.Add(User);
		if (KeelFpsUsers.Num() > 1)
		{
			return;
		}
		for (FKeelFpsVar& Entry : KeelFpsVars)
		{
			Entry.bApplied = false;
			IConsoleVariable* Var = FindKeelFpsVar(Entry);
			if (!Var)
			{
				UE_LOG(LogShieldbreak, Warning, TEXT("Keel FPS pass 3: no setting called %s."), Entry.Name);
				continue;
			}
			Entry.Before = Var->GetInt();
			Entry.GroupLevel = ConsoleInt(Entry.Group);
			// Only ever cheaper: a lower quality setting may already be past this value.
			if (Entry.bHigherIsCheaper ? Entry.Before < Entry.Keel : Entry.Before > Entry.Keel)
			{
				// At the quality menu's own priority, so the menu, the console and -ExecCmds still win.
				Var->Set(Entry.Keel, ECVF_SetByScalability);
				Entry.bApplied = Var->GetInt() == Entry.Keel;
			}
			UE_LOG(LogShieldbreak, Log, TEXT("Keel FPS pass 3: %s was %d, now %d."), Entry.Name, Entry.Before, Var->GetInt());
		}
	}

	void StopKeelFpsPass3(const AActor* User)
	{
		if (KeelFpsUsers.Remove(User) == 0 || KeelFpsUsers.Num() > 0)
		{
			return;
		}
		for (FKeelFpsVar& Entry : KeelFpsVars)
		{
			IConsoleVariable* Var = Entry.bApplied ? FindKeelFpsVar(Entry) : nullptr;
			// If the player changed the quality during the match, its values are already in place: keep those.
			if (Var && Var->GetInt() == Entry.Keel && ConsoleInt(Entry.Group) == Entry.GroupLevel)
			{
				Var->Set(Entry.Before, ECVF_SetByScalability);
			}
			Entry.bApplied = false;
		}
	}

	/** The view in Keel's space windows. */
	enum class EKeelSpace : uint8 { Painted, Photo, Off, Flat };

	/** What ships. Switch to Photo only once Vincent has approved it from engine shots (docs/KEEL_FINISH_PLAN.md 1.4). */
	constexpr EKeelSpace KeelShippingSpace = EKeelSpace::Painted;

	/** The view the command line asks for. With several flags the first in this list wins, whatever their order there. */
	EKeelSpace KeelSpaceAsked()
	{
		struct FSpaceFlag { const TCHAR* Name; EKeelSpace Space; };
		static const FSpaceFlag Flags[] = {
			{ TEXT("SBKeelPhotoSpace"), EKeelSpace::Photo },     // NASA photos (M_SB_KeelPhotoSpace)
			{ TEXT("SBKeelPaintedSpace"), EKeelSpace::Painted }, // painted deep space (M_SB_KeelDeepSpace)
			{ TEXT("SBKeelSpaceOff"), EKeelSpace::Off },         // plain dark panels, the frame-time floor
			{ TEXT("SBKeelFlatSpace"), EKeelSpace::Flat } };     // the first, flat panorama (M_SB_KeelSpace)
		int32 Given = 0;
		EKeelSpace Asked = KeelShippingSpace;
		for (const FSpaceFlag& Flag : Flags)
		{
			if (FParse::Param(FCommandLine::Get(), Flag.Name) && ++Given == 1)
			{
				Asked = Flag.Space;
			}
		}
		if (Given > 1)
		{
			UE_LOG(LogShieldbreak, Warning, TEXT("Keel windows: %d view flags given; the order is Photo, Painted, Off, Flat."), Given);
		}
		return Asked;
	}

	/** Why the photo windows can't be shown, or empty when they can. A material whose photos never imported draws black or
	 *  a placeholder, and one that failed to compile draws the engine's checkerboard, so either one keeps the painted view. */
	FString KeelPhotoSpaceProblem(UMaterialInterface* Photo, const UWorld* World)
	{
		if (!Photo)
		{
			return TEXT("M_SB_KeelPhotoSpace is missing; run Tools/DownloadSpacePhotos.ps1, then Tools/MakeKeelPhotoSpace.bat");
		}
		for (const TCHAR* Name : { TEXT("Stars"), TEXT("Planet"), TEXT("Moon") })
		{
			UTexture* Texture = nullptr;
			Photo->GetTextureParameterValue(FHashedMaterialParameterInfo(FName(Name)), Texture, false);
			const UTexture2D* Image = Cast<UTexture2D>(Texture);
			// The imported size, not GetSizeX: that one reports a small stand-in while the texture is still building.
			if (!Image || Image->GetPathName().StartsWith(TEXT("/Engine/")) || Image->GetImportedSize().X < 1024)
			{
				return FString::Printf(TEXT("M_SB_KeelPhotoSpace has no usable %s photo"), Name);
			}
		}
#if WITH_EDITOR
		// Uncooked runs compile shaders on demand. Wait for this one, so a run never starts on the checkerboard.
		if (World && FApp::CanEverRender())
		{
			Photo->EnsureIsComplete();
			UMaterial* Base = Photo->GetBaseMaterial();
			if (!Base || Base->IsCompilingOrHadCompileError(World->GetFeatureLevel()))
			{
				return TEXT("M_SB_KeelPhotoSpace did not compile; see the log");
			}
		}
#endif
		return FString();
	}

	/** Tuning the photo windows without a re-import: each flag sets one material parameter. Returns Photo itself when none is given. */
	UMaterialInterface* TuneKeelPhotoSpace(UMaterialInterface* Photo, UObject* Outer)
	{
		static const TCHAR* const Dials[][2] = { { TEXT("SBSpaceBrightness="), TEXT("Brightness") }, { TEXT("SBSpaceStars="), TEXT("StarGain") },
			{ TEXT("SBSpacePlanet="), TEXT("PlanetGain") }, { TEXT("SBSpaceMoon="), TEXT("MoonGain") },
			{ TEXT("SBSpaceNebula="), TEXT("NebulaGain") }, { TEXT("SBSpacePlanetScale="), TEXT("PlanetScale") } };
		UMaterialInstanceDynamic* Tuned = nullptr;
		for (const auto& Dial : Dials)
		{
			float Value = 0.f, Default = 0.f;
			if (!FParse::Value(FCommandLine::Get(), Dial[0], Value))
			{
				continue;
			}
			if (!Photo->GetScalarParameterValue(FHashedMaterialParameterInfo(FName(Dial[1])), Default))
			{
				UE_LOG(LogShieldbreak, Warning, TEXT("Keel windows: M_SB_KeelPhotoSpace has no %s; re-run Tools/MakeKeelPhotoSpace.bat."), Dial[1]);
				continue;
			}
			Tuned = Tuned ? Tuned : UMaterialInstanceDynamic::Create(Photo, Outer);
			Tuned->SetScalarParameterValue(Dial[1], Value);
			UE_LOG(LogShieldbreak, Log, TEXT("Keel windows: %s %.3f (material default %.3f)."), Dial[1], Value, Default);
		}
		return Tuned ? static_cast<UMaterialInterface*>(Tuned) : Photo;
	}

	/** Emissive share of the mountain ring's colour; -SBMountainLight=<x> overrides it for comparisons. */
	float MountainSelfLight()
	{
		// Lumen's sky light reaches less of the far ring than the old flat sky light did.
		float Value = UsesLumen() ? 0.6f : 0.35f;
		FParse::Value(FCommandLine::Get(), TEXT("SBMountainLight="), Value);
		return FMath::Max(0.f, Value);
	}
}

AShieldbreakArena::AShieldbreakArena()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = false;
	SetCanBeDamaged(false);

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Static);
	RootComponent = Root;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeFinder(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> MaterialFinder(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> ConeFinder(TEXT("/Engine/BasicShapes/Cone.Cone"));
	if (ConeFinder.Succeeded())
	{
		ConeMesh = ConeFinder.Object;
	}
	if (CubeFinder.Succeeded())
	{
		CubeMesh = CubeFinder.Object;
	}
	if (MaterialFinder.Succeeded())
	{
		BaseMaterial = MaterialFinder.Object;
	}
}

AShieldbreakArena* AShieldbreakArena::Find(const UWorld* World)
{
	if (!World)
	{
		return nullptr;
	}
	for (TActorIterator<AShieldbreakArena> It(const_cast<UWorld*>(World)); It; ++It)
	{
		if (IsValid(*It))
		{
			return *It;
		}
	}
	return nullptr;
}

AShieldbreakArena* AShieldbreakArena::EnsureLocal(UWorld* World, FName InMapId)
{
	// Canonicalize before naming: defaults, unknown ids and case variants must produce the
	// same actor path on both machines. Map-specific names also separate a replacement arena.
	const FName ResolvedMapId = ShieldbreakMaps::GetMapIds().Contains(InMapId)
		? InMapId : ShieldbreakMaps::GetDefaultMapId();
	if (AShieldbreakArena* Existing = Find(World))
	{
		if (InMapId.IsNone() || Existing->GetMapId() == ResolvedMapId)
		{
			return Existing;
		}
		// Built for another map (e.g. a client that guessed before the map id replicated): rebuild.
		Existing->Destroy();
	}
	if (!World)
	{
		return nullptr;
	}

	// Characters stand on the arena's pieces, and replicated movement references its movement base by path, so
	// the arena and its pieces must have the same names on every machine and be net-addressable.
	FActorSpawnParameters Params;
	Params.Name = FName(*FString::Printf(TEXT("ShieldbreakArena_%s"), *ResolvedMapId.ToString().ToLower()));
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Params.bDeferConstruction = true;
	if (UObject* NameHolder = StaticFindObjectFast(nullptr, World->PersistentLevel, Params.Name))
	{
		// A destroyed arena awaiting garbage collection still holds the name (map changes).
		NameHolder->Rename(*MakeUniqueObjectName(World->PersistentLevel, NameHolder->GetClass()).ToString(), nullptr,
			REN_DontCreateRedirectors | REN_DoNotDirty | REN_NonTransactional);
	}

	AShieldbreakArena* Arena = World->SpawnActor<AShieldbreakArena>(AShieldbreakArena::StaticClass(), FTransform::Identity, Params);
	if (Arena)
	{
		Arena->SetNetAddressable();
		Arena->MapId = ResolvedMapId;
		Arena->FinishSpawning(FTransform::Identity);
	}
	return Arena;
}

void AShieldbreakArena::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	if (!bGeometryBuilt)
	{
		bGeometryBuilt = true;
		KeelLayoutFlags = ShieldbreakKeelLayout::FromCommandLine();
		BuildLayout();
	}
}

void AShieldbreakArena::BuildLayout()
{
	MapId = ShieldbreakMaps::Build(MapId.IsNone() ? ShieldbreakMaps::GetDefaultMapId() : MapId, Layout);
	if (MapId == FName(TEXT("Keel")))
	{
		ShieldbreakArenaPrivate::BuildKeelLayout(Layout, KeelLayoutFlags);
	}
	else
	{
		KeelLayoutFlags = 0;
	}
	LoadSurfaceMaterials();
	BuildGeometry();
	BuildTrim();
	BuildSpireArt();
	BuildMapArt();
	BuildCreekbedOutposts();
	BuildKeelDepth();
	ShieldbreakKeelArtifacts::Build(*this);
	BuildCladding();
	ShieldbreakKeelLoop5StructKit::Spawn(*this);
	BuildScanArt();
	BuildTerrainScan();
	BuildSpawnPoints();
	ShieldbreakKeelLoop3Visuals::Apply(*this, CubeMesh, GlowMaterial);
	ShieldbreakKeelLoop5Visuals::Apply(*this, CubeMesh, GlowMaterial);
	UE_LOG(LogShieldbreak, Log, TEXT("Built map %s (%s): %d blocks, %d ramps, %d lifts, %d spawns."), *Layout.DisplayName,
		*Layout.InspiredBy, Layout.Blocks.Num(), Layout.Ramps.Num(), Layout.Lifts.Num(), Layout.Spawns.Num());
	FShieldbreakNetworkTest::CheckKeelLayout(*this);
}

void AShieldbreakArena::SyncKeelLayoutFlags(uint32 AuthoritativeFlags)
{
	using namespace ShieldbreakKeelLayout;
	if (MapId != FName(TEXT("Keel")) || (AuthoritativeFlags & AuthoritativeValid) == 0
		|| KeelLayoutFlags == (AuthoritativeFlags & ~AuthoritativeValid))
	{
		return;
	}
	const uint32 OldFlags = KeelLayoutFlags;
	ApplyKeelLayoutFlags(AuthoritativeFlags);
	UE_LOG(LogShieldbreak, Log, TEXT("KeelLayoutFlags synced from server: 0x%08X (was 0x%08X)"), AuthoritativeFlags, OldFlags);
}

void AShieldbreakArena::ApplyKeelLayoutFlags(uint32 Flags)
{
	Flags &= ~ShieldbreakKeelLayout::AuthoritativeValid;
	if (MapId != FName(TEXT("Keel")) || KeelLayoutFlags == Flags)
	{
		return;
	}
	ClearKeelLayoutComponents();
	KeelLayoutFlags = Flags;
	BuildLayout();
	if (HasActorBegunPlay() && GetNetMode() != NM_DedicatedServer)
	{
		BuildInteriorLights();
	}
	if (bGraphBuilt)
	{
		bGraphBuilt = false;
		BuildWaypointGraph();
	}
}

void AShieldbreakArena::ClearKeelLayoutComponents()
{
	// The room dressing includes lights and rotor motors outside Pieces and Decorations.
	// Keep the root and ambient audio. Separate world lights and lifts do not depend on these toggles.
	TInlineComponentArray<UActorComponent*> Components(this);
	for (UActorComponent* Component : Components)
	{
		if (Component == Root.Get() || Component->IsA<UAudioComponent>())
		{
			continue;
		}
		// Release the name before DestroyComponent marks the old object for collection.
		Component->Rename(*MakeUniqueObjectName(this, Component->GetClass()).ToString(), nullptr,
			REN_DontCreateRedirectors | REN_DoNotDirty | REN_NonTransactional);
		Component->DestroyComponent();
	}
	Pieces.Reset();
	Decorations.Reset();
	Ceiling = nullptr;
	KeelSpaceNote.Reset();
	bKeelSpaceFellBack = false;
}

void AShieldbreakArena::BeginPlay()
{
	if (GetNetMode() == NM_Client)
	{
		const AShieldbreakGameState* State = GetWorld()->GetGameState<AShieldbreakGameState>();
		if (State && State->GetMapId() == MapId)
		{
			SyncKeelLayoutFlags(State->GetKeelLayoutFlags());
		}
	}
	Super::BeginPlay();

	// Lifts exist on every machine so the owning client can predict its launch.
	SpawnLifts();

	if (GetNetMode() != NM_DedicatedServer)
	{
		SpawnLighting();
		if (Layout.bIndoor)
		{
			BuildInteriorLights();
			BuildSpireHeroLights();
		}
		else
		{
			BuildBackdrop();
		}
		if (ShieldbreakArenaPrivate::KeelFpsPass3On(MapId))
		{
			ShieldbreakArenaPrivate::StartKeelFpsPass3(this);
			// On a client, pickups can arrive before the arena does; later ones call TrimKeelPickup themselves.
			for (TActorIterator<AActor> It(GetWorld()); It; ++It)
			{
				if (It->IsA<AShieldbreakWeaponPickup>() || It->IsA<AShieldbreakPowerup>())
				{
					TrimKeelPickup(*It);
				}
			}
		}
	}

	// Bots and pickups only in a match. The front end does not build an arena; this also covers a backdrop.
	const AShieldbreakGameMode* Rules = GetWorld()->GetAuthGameMode<AShieldbreakGameMode>();
	if (GetNetMode() != NM_DedicatedServer && !(Rules && Rules->IsFrontEnd()))
	{
		ShieldbreakAmbience::Start(this, MapId, Layout.bIndoor, ShieldbreakMapArt::GetLook(MapId).Water);
	}
	if (HasAuthority() && GetNetMode() != NM_Client && Rules && !Rules->IsFrontEnd())
	{
		BuildWaypointGraph();
		SpawnPickups();
	}
}

void AShieldbreakArena::TrimKeelPickup(AActor* Pickup)
{
	const AShieldbreakArena* Arena = Pickup ? Find(Pickup->GetWorld()) : nullptr;
	if (!Arena || !ShieldbreakArenaPrivate::KeelFpsPass3On(Arena->GetMapId()))
	{
		return;
	}
	TInlineComponentArray<UStaticMeshComponent*> Meshes(Pickup);
	for (UStaticMeshComponent* Mesh : Meshes)
	{
		if (Mesh->bAffectDistanceFieldLighting)
		{
			Mesh->bAffectDistanceFieldLighting = false;
			Mesh->MarkRenderStateDirty();
		}
	}
}

void AShieldbreakArena::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ShieldbreakArenaPrivate::StopKeelFpsPass3(this);
	if (EndPlayReason == EEndPlayReason::Destroyed && GetWorld())
	{
		for (TActorIterator<AActor> It(GetWorld()); It; ++It)
		{
			if (It->GetOwner() == this)
			{
				It->Destroy();
			}
		}
	}
	Super::EndPlay(EndPlayReason);
}

// ---- Geometry helpers ----

void AShieldbreakArena::LoadSurfaceMaterials()
{
	SurfaceMaterials.Reset();
	GlowMaterial = nullptr;
	// -SBFlatMaterials keeps the old flat colours (for comparison shots and slow machines).
	if (FParse::Param(FCommandLine::Get(), TEXT("SBFlatMaterials")))
	{
		return;
	}
	for (const TCHAR* Kind : { TEXT("Panel"), TEXT("Tile"), TEXT("Stone"), TEXT("Grass") })
	{
		const FString Path = FString::Printf(TEXT("/Game/Shieldbreak/Art/Materials/MI_SB_World_%s.MI_SB_World_%s"), Kind, Kind);
		if (UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet))
		{
			SurfaceMaterials.Add(FName(Kind), Material);
		}
	}
	GlowMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Shieldbreak/Art/Materials/M_SB_Surface.M_SB_Surface"), nullptr, LOAD_NoWarn | LOAD_Quiet);
}

UMaterialInstanceDynamic* AShieldbreakArena::ApplySurface(UMeshComponent* Mesh, FName Style, const FLinearColor& Color, float TileScale) const
{
	if (Style == FName(TEXT("glow")) && GlowMaterial)
	{
		Mesh->SetMaterial(0, GlowMaterial);
		UMaterialInstanceDynamic* MID = Mesh->CreateDynamicMaterialInstance(0);
		if (MID)
		{
			MID->SetVectorParameterValue(TEXT("BaseColor"), Color * 0.2f);
			MID->SetVectorParameterValue(TEXT("EmissiveColor"), Color);
			MID->SetScalarParameterValue(TEXT("EmissiveStrength"), ShieldbreakMapArt::GetLook(MapId).KitGlowStrength);
			MID->SetScalarParameterValue(TEXT("Metallic"), 0.f);
			MID->SetScalarParameterValue(TEXT("Roughness"), 0.4f);
		}
		return MID;
	}

	// Keel: the bare block faces (team pillars, walls, ramps) take the same scanned hull materials as its kit, so no flat
	// panel-pattern block shows between the plating. Team blocks use ivory or graphite over the scanned
	// steel; ramps get the hazard paint. -SBLegacyKeelHull keeps the world materials.
	if (MapId == FName(TEXT("Keel")) && !FParse::Param(FCommandLine::Get(), TEXT("SBLegacyKeelHull")))
	{
		const FString Name = Style.ToString();
		const bool bTeamPlate = Style == ShieldbreakArenaPrivate::RedStyle || Style == ShieldbreakArenaPrivate::BlueStyle;
		// With the Fab pack grid on (pack tiles on the ramp tops), the ramp slabs' sides and undersides go dark steel.
		const bool bPackRamps = !FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelPacks")) && !FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelPackKit"))
			&& FPackageName::DoesPackageExist(TEXT("/Game/Modular_Scifi_Mechanic_Base/Mesh/SM/SRTUCTURE/FLOOR/SM_FLOOR_08"));
		const TCHAR* Kind = Name == TEXT("floor") ? TEXT("Deck") : (Name == TEXT("ramp") || Name == TEXT("slide")) ? (!FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelAlienSlice")) ? TEXT("MauveDark") : bPackRamps ? TEXT("Frame") : TEXT("Hazard"))
			: (bTeamPlate || Name == TEXT("wall") || Name == TEXT("metal") || Name == TEXT("bridge")
				|| Name == TEXT("dark") || Name == TEXT("cover")) ? TEXT("Plate") : nullptr;
		if (Kind && FCString::Strcmp(Kind, TEXT("Plate")) == 0 && !FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelAlienSlice")))
		{
			Kind = (Name == TEXT("bridge") || Name == TEXT("cover") || Name == TEXT("metal")) ? TEXT("MauveDark") : TEXT("Mauve");
		}
		if (UMaterialInterface* Hull = Kind ? ShieldbreakArt::Load<UMaterialInterface>(*FString::Printf(
			TEXT("/Game/Shieldbreak/Art/Keel/MI_SB_Keel%s.MI_SB_Keel%s"), Kind, Kind)) : nullptr)
		{
			Mesh->SetMaterial(0, Hull);
			if (bTeamPlate || (FCString::Strcmp(Kind, TEXT("Plate")) == 0 && (Name == TEXT("dark") || Name == TEXT("wall"))))
			{
				if (UMaterialInstanceDynamic* MID = Mesh->CreateDynamicMaterialInstance(0))
				{
					const FLinearColor Hue = bTeamPlate ? Color : FLinearColor(0.08f, 0.085f, 0.095f);
					MID->SetVectorParameterValue(TEXT("BaseColor"), Hue);
					return MID;
				}
			}
			return nullptr;
		}
	}

	const TObjectPtr<UMaterialInterface>* World = SurfaceMaterials.Find(ShieldbreakArenaPrivate::SurfaceKind(Style));
	if (World && *World)
	{
		Mesh->SetMaterial(0, *World);
		UMaterialInstanceDynamic* MID = Mesh->CreateDynamicMaterialInstance(0);
		if (MID)
		{
			MID->SetVectorParameterValue(TEXT("Tint"), Color);
			float TileSize = 0.f;
			if (TileScale != 1.f && MID->GetScalarParameterValue(FHashedMaterialParameterInfo(FName(TEXT("TileSize"))), TileSize))
			{
				MID->SetScalarParameterValue(TEXT("TileSize"), TileSize * TileScale);
			}
		}
		return MID;
	}

	if (BaseMaterial)
	{
		Mesh->SetMaterial(0, BaseMaterial);
	}
	UMaterialInstanceDynamic* MID = Mesh->CreateDynamicMaterialInstance(0);
	if (MID)
	{
		MID->SetVectorParameterValue(TEXT("Color"), Color);
	}
	return MID;
}

template <typename T>
T* AShieldbreakArena::AddDecoration(const TCHAR* BaseName, UStaticMesh* Mesh)
{
	T* Component = NewObject<T>(this, FName(BaseName, Decorations.Num() + 1), RF_Transient);
	if (!Component)
	{
		return nullptr;
	}
	// Deterministic names plus this flag keep the self-test's stable-path check true for trim and backdrop meshes.
	Component->SetNetAddressable();
	Component->SetMobility(EComponentMobility::Static);
	if (Mesh)
	{
		Component->SetStaticMesh(Mesh);
	}
	Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Component->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	Component->SetGenerateOverlapEvents(false);
	Component->SetCanEverAffectNavigation(false);
	Component->SetupAttachment(Root);
	Decorations.Add(Component);
	return Component;
}

UStaticMeshComponent* AShieldbreakArena::AddBox(const FVector& Center, const FVector& Size, const FLinearColor& Color, FName Style, const FRotator& Rotation)
{
	// Blocks, then ramps, are built in layout order on every machine. Never rely on the
	// process-wide auto-name counter: it differs between listen server and joining clients.
	// A provisional Keel piece must not resolve as the server's movement base for a different layout.
	const FName PieceName(MapId == FName(TEXT("Keel"))
		? *FString::Printf(TEXT("Piece_%03d_Keel%02X"), Pieces.Num(), KeelLayoutFlags)
		: *FString::Printf(TEXT("Piece_%03d"), Pieces.Num()));
	UStaticMeshComponent* Piece = NewObject<UStaticMeshComponent>(this, PieceName, RF_Transient);
	if (!Piece)
	{
		return nullptr;
	}

	Piece->SetNetAddressable();
	Piece->SetMobility(EComponentMobility::Static);
	if (CubeMesh)
	{
		Piece->SetStaticMesh(CubeMesh);
	}
	Piece->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	Piece->SetCollisionResponseToChannel(ECC_Weapon, ECR_Block);
	Piece->SetGenerateOverlapEvents(false);
	Piece->SetupAttachment(Root);
	Piece->SetRelativeLocationAndRotation(Center, Rotation);
	Piece->SetRelativeScale3D(Size / 100.f);
	// Same build order on every machine, so the same name: a movement base the server can reference.
	Piece->RegisterComponent();
	AddInstanceComponent(Piece);

	ApplySurface(Piece, Style, Color);

	Pieces.Add(Piece);
	return Piece;
}

UStaticMeshComponent* AShieldbreakArena::AddBlock(const FVector& Min, const FVector& Max, const FLinearColor& Color, FName Style)
{
	return AddBox((Min + Max) * 0.5f, (Max - Min).GetAbs(), Color, Style);
}

UStaticMeshComponent* AShieldbreakArena::AddRamp(const FVector& Start, const FVector& End, float Width, float Thickness, const FLinearColor& Color, FName Style)
{
	const FVector Delta = End - Start;
	float Length = static_cast<float>(Delta.Size()) + 30.f; // overlap both ends a little
	const FRotator Rotation = Delta.Rotation();
	const FVector Up = FRotationMatrix(Rotation).GetUnitAxis(EAxis::Z);
	FVector Center = (Start + End) * 0.5f - Up * (Thickness * 0.5f);
	// Keel traversal fix begin
	// The overlap at the high end carries on up the slope, so it stood 6 to 7 cm over the landing (in the flank doors, right in
	// the doorway). Keep only the low one, which sinks under the floor. Keel only: other maps' collision is unchanged.
	if ((KeelLayoutFlags & SBKeelBit_TraversalFix) && !FMath::IsNearlyEqual(Start.Z, End.Z, 1.0))
	{
		Length -= 15.f;
		Center += Delta.GetSafeNormal() * (End.Z > Start.Z ? -7.5 : 7.5);
	}
	// Keel traversal fix end
	return AddBox(Center, FVector(Length, Width, Thickness), Color, Style, Rotation);
}

// ---- Layout ----

void AShieldbreakArena::BuildGeometry()
{
	for (const FShieldbreakMapBlock& Block : Layout.Blocks)
	{
		const uint8 Team = ShieldbreakArenaPrivate::TeamForBlockStyle(Block.Style, (Block.Min.X + Block.Max.X) * 0.5);
		const FLinearColor& Color = Team < ShieldbreakTeams::NumTeams ? ShieldbreakArenaPrivate::TeamPlateColors[Team] : Block.Color;
		UStaticMeshComponent* Piece = AddBlock(Block.Min, Block.Max, Color, Block.Style);
		// An enclosed map's ceiling: the block that spans the whole map well above the floor.
		if (Layout.bIndoor && Block.Min.Z > Layout.FloorZ + 300.0 && Block.Min.X <= -Layout.HalfExtent.X && Block.Max.X >= Layout.HalfExtent.X
			&& Block.Min.Y <= -Layout.HalfExtent.Y && Block.Max.Y >= Layout.HalfExtent.Y)
		{
			Ceiling = Piece;
		}
	}
	for (const FShieldbreakMapRamp& RampData : Layout.Ramps)
	{
		AddRamp(RampData.Start, RampData.End, RampData.Width, RampData.Thickness, RampData.Color, RampData.Style);
	}
}

namespace ShieldbreakScanPrivate
{
	bool IsPerimeter(const FShieldbreakMapLayout& Layout, const FShieldbreakMapBlock& Block);
	UStaticMesh* AltarFor(const FShieldbreakMapLayout& Layout, const FShieldbreakMapBlock& Block);
}

void AShieldbreakArena::BuildTrim()
{
	using namespace ShieldbreakArenaPrivate;
	if (!GlowMaterial || !CubeMesh)
	{
		return;
	}

	// Keep the neutral and two legacy style batches in their existing component order.
	UInstancedStaticMeshComponent* Strips[3] = { nullptr, nullptr, nullptr };
	const bool bPass2 = KeelPass2On(MapId);
	FLinearColor TeamTrim = ShieldbreakTeams::AmberTrim;
	if (bPass2)
	{
		TeamTrim *= 0.44f;
	}
	else if (MapId == FName(TEXT("Keel")) && !FParse::Param(FCommandLine::Get(), TEXT("SBKeelTeamTrim")))
	{
		// Keep legacy bridge trim subdued. -SBKeelTeamTrim with -SBNoKeelPass2 uses full amber.
		TeamTrim *= 0.55f;
	}
	const FLinearColor Colors[3] = { ShieldbreakMapArt::GetLook(MapId).Trim, TeamTrim, TeamTrim };
	// Enclosed maps: half as bright, or the strips bloom the dim halls out to a wash. -SBTrimGlow=<strength> to compare.
	float TrimGlow = Layout.bIndoor ? 7.f : 14.f;
	const bool bSpireStructure = MapId == FName(TEXT("Spire"))
		&& !FParse::Param(FCommandLine::Get(), TEXT("SBLegacySpirePanels"));
	if (bSpireStructure) TrimGlow = 2.5f;
	FParse::Value(FCommandLine::Get(), TEXT("SBTrimGlow="), TrimGlow);
	for (int32 Index = 0; Index < 3; ++Index)
	{
		Strips[Index] = AddDecoration<UInstancedStaticMeshComponent>(TEXT("Trim"), CubeMesh);
		Strips[Index]->SetCastShadow(false);
		// Brighter than glow blocks: the lines are thin and mostly seen from across the map.
		if (UMaterialInstanceDynamic* MID = ApplySurface(Strips[Index], TEXT("glow"), Colors[Index]))
		{
			MID->SetScalarParameterValue(TEXT("EmissiveStrength"), TrimGlow);
			if (bPass2 && Index != 0)
			{
				MID->SetScalarParameterValue(TEXT("Roughness"), 0.45f);
			}
		}
	}

	constexpr float StripHeight = 14.f, StripDepth = 6.f, TopInset = 30.f, FootHeight = 60.f, EndInset = 30.f;
	const bool bCarvedStone = ShieldbreakMapArt::GetLook(MapId).bScan && !FParse::Param(FCommandLine::Get(), TEXT("SBNoScan"))
		&& !FParse::Param(FCommandLine::Get(), TEXT("SBNoCarve"));
	// Terrain-scan maps bury the perimeter walls in cliffs: a glow line along them reads as a white seam in the rock.
	const bool bTerrainHidesPerimeter = ShieldbreakMapArt::TerrainScanReady(MapId) && !FParse::Param(FCommandLine::Get(), TEXT("SBNoTerrainScan"));
	const FVector2D Half = Layout.HalfExtent;
	int32 Count = 0;
	for (const FShieldbreakMapBlock& Block : Layout.Blocks)
	{
		const FVector3f Size(Block.Max - Block.Min);
		// Quiet structural piers and perimeter bays. Team portals retain their colour, and the central
		// mechanism retains its energy; neutral supports no longer wear glowing outlines at both ends.
		if (bSpireStructure && Block.Style != RedStyle && Block.Style != BlueStyle
			&& Block.Style != FName(TEXT("tower")))
		{
			continue;
		}
		// Sanctum's twist on the stone walkways: a thin line of hard light along each long edge, just under the lip.
		if (bCarvedStone && Block.Style == FName(TEXT("bridge")) && Size.Z < 120.f)
		{
			const FVector Center = (Block.Min + Block.Max) * 0.5;
			const bool bAlongY = Size.Y > Size.X;
			const float Length = (bAlongY ? Size.Y : Size.X) - 2.f * EndInset;
			const float Offset = (bAlongY ? Size.X : Size.Y) * 0.5f + StripDepth * 0.5f - 1.f;
			if (Length >= 250.f)
			{
				const FVector Scale = bAlongY ? FVector(StripDepth, Length, 8.f) : FVector(Length, StripDepth, 8.f);
				for (const float Side : { -1.f, 1.f })
				{
					const FVector At = Center + (bAlongY ? FVector(Side * Offset, 0.0, 0.0) : FVector(0.0, Side * Offset, 0.0));
					Strips[0]->AddInstance(FTransform(FRotator::ZeroRotator, FVector(At.X, At.Y, Block.Min.Z + 10.0), Scale / 100.f));
					++Count;
				}
			}
			continue;
		}
		// Keel's alien ship (option B): low cover is a sculpted cast block (SM_SB_Kit_AlienPlinth_*) with no light line.
		if (MapId == FName(TEXT("Keel")) && Size.Z <= 160.f && !FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelAlienSlice"))
			&& !FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelPlinths")))
		{
			continue;
		}
		if (!HasTrim(Block.Style) || Size.Z < 120.f || (bTerrainHidesPerimeter && ShieldbreakScanPrivate::IsPerimeter(Layout, Block))
			|| (bCarvedStone && (ShieldbreakScanPrivate::IsPerimeter(Layout, Block)
			|| ShieldbreakScanPrivate::AltarFor(Layout, Block))))
		{
			continue;
		}
		UInstancedStaticMeshComponent* Strip = Strips[Block.Style == RedStyle ? 1 : Block.Style == BlueStyle ? 2 : 0];
		TArray<float, TInlineAllocator<2>> Heights;
		Heights.Add(static_cast<float>(Block.Max.Z) - TopInset);
		// Carved scanned stone (BuildScanArt) leans out at the foot over where this line would sit: top line only.
		if (Size.Z >= 400.f && !bCarvedStone)
		{
			Heights.Add(static_cast<float>(Block.Min.Z) + FootHeight);
		}

		const FVector Center = (Block.Min + Block.Max) * 0.5;
		// The four side faces: outward normal, distance from the centre and length along the face.
		struct FFace { FVector Normal; float Offset; float Length; };
		const FFace Faces[4] = {
			{ FVector(1.0, 0.0, 0.0), Size.X * 0.5f, Size.Y }, { FVector(-1.0, 0.0, 0.0), Size.X * 0.5f, Size.Y },
			{ FVector(0.0, 1.0, 0.0), Size.Y * 0.5f, Size.X }, { FVector(0.0, -1.0, 0.0), Size.Y * 0.5f, Size.X } };
		for (const FFace& Face : Faces)
		{
			if (Face.Length < 250.f)
			{
				continue;
			}
			const FVector FaceCenter = Center + Face.Normal * (Face.Offset + StripDepth * 0.5f - 1.f);
			// Skip faces that look out of the map (the back of the perimeter walls).
			if (FMath::Abs(FaceCenter.X) > Half.X + 1.f || FMath::Abs(FaceCenter.Y) > Half.Y + 1.f)
			{
				continue;
			}
			const bool bAlongY = Face.Normal.X != 0.0;
			const float Length = Face.Length - 2.f * EndInset;
			const FVector Scale = bAlongY ? FVector(StripDepth, Length, StripHeight) : FVector(Length, StripDepth, StripHeight);
			for (const float Z : Heights)
			{
				Strip->AddInstance(FTransform(FRotator::ZeroRotator, FVector(FaceCenter.X, FaceCenter.Y, Z), Scale / 100.f));
				++Count;
			}
		}
	}
	for (UInstancedStaticMeshComponent* Strip : Strips)
	{
		Strip->RegisterComponent();
		AddInstanceComponent(Strip);
	}
	UE_LOG(LogShieldbreak, Log, TEXT("%s: %d trim lines."), *Layout.DisplayName, Count);
}

void AShieldbreakArena::BuildSpireArt()
{
	if (MapId != FName(TEXT("Spire")) || GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	// Authoring coordinates are local centimetres. Modules stay outside the walls,
	// or flush with the floor at lifts, so collision, sight lines and jumps stay authored.
	auto Module = [this](const TCHAR* Name, const TCHAR* Style, FLinearColor Tint, const TCHAR* SurfaceKind = nullptr)
	{
		const FString Path = FString::Printf(TEXT("/Game/Shieldbreak/Art/Spire/%s.%s"), Name, Name);
		UStaticMesh* Mesh = ShieldbreakArt::Load<UStaticMesh>(*Path);
		if (!Mesh) return static_cast<UInstancedStaticMeshComponent*>(nullptr);
		auto* Instances = AddDecoration<UInstancedStaticMeshComponent>(TEXT("SpireArt"), Mesh);
		Instances->SetCastShadow(false);
		ApplySurface(Instances, Style, Tint);
		if (SurfaceKind)
		{
			if (UMaterialInterface* Surface = ShieldbreakArt::Load<UMaterialInterface>(*FString::Printf(
				TEXT("/Game/Shieldbreak/Art/Spire/MI_SB_Spire%s.MI_SB_Spire%s"), SurfaceKind, SurfaceKind)))
			{
				Instances->SetMaterial(0, Surface);
				if (UMaterialInstanceDynamic* MID = Instances->CreateDynamicMaterialInstance(0))
				{
					MID->SetVectorParameterValue(TEXT("Tint"), Tint);
				}
			}
		}
		return Instances;
	};
	auto* Collectors = Module(TEXT("SM_SB_Spire_Collector"), TEXT("metal"), FLinearColor(0.32f, 0.40f, 0.43f));
	auto* Panels = Module(TEXT("SM_SB_Spire_ServicePanel"), TEXT("metal"), FLinearColor(0.16f, 0.22f, 0.25f));
	auto* Collars = Module(TEXT("SM_SB_Spire_LiftCollar"), TEXT("glow"), FLinearColor(0.16f, 0.65f, 0.8f));
	for (const float Side : { -1.f, 1.f })
	{
		for (const float X : { -3300.f, -1800.f, 0.f, 1800.f, 3300.f })
		{
			if (Collectors)
			{
				const float HeightScale = X == 0.f ? 1.8f : (FMath::Abs(X) < 2000.f ? 1.35f : 1.1f);
				Collectors->AddInstance(FTransform(FRotator(0.f, Side < 0.f ? 0.f : 180.f, 0.f),
					FVector(X * Layout.HalfExtent.X / 4200.f, Side * (Layout.HalfExtent.Y + 180.f), 700.f), FVector(1.f, 1.f, HeightScale)));
			}
			if (Panels)
			{
				// Face inward, set into the wall's inner surface. Raised above the lower route.
				Panels->AddInstance(FTransform(FRotator(0.f, Side < 0.f ? 180.f : 0.f, 0.f),
					FVector(X * Layout.HalfExtent.X / 4200.f, Side * (Layout.HalfExtent.Y + 25.f), 1080.f), FVector(2.f, 1.f, 1.f)));
			}
		}
	}
	if (Collars)
	{
		for (const auto& Lift : Layout.Lifts)
		{
			Collars->AddInstance(FTransform(FRotator::ZeroRotator, Lift.Base + FVector(0.f, 0.f, 1.f), FVector(1.f)));
		}
	}
	UInstancedStaticMeshComponent* ArchAlloy = nullptr;
	UInstancedStaticMeshComponent* ArchInsets = nullptr;
	UInstancedStaticMeshComponent* Spines = nullptr;
	if (Layout.bIndoor && Ceiling && !FParse::Param(FCommandLine::Get(), TEXT("SBNoSpireArchitecture")))
	{
		const FShieldbreakMapLook& Look = ShieldbreakMapArt::GetLook(MapId);
		ArchAlloy = Module(TEXT("SM_SB_Spire_ArchAlloy"), TEXT("metal"), Look.Metal, TEXT("Alloy"));
		ArchInsets = Module(TEXT("SM_SB_Spire_ArchInset"), TEXT("metal"), Look.DarkMetal, TEXT("Inset"));
		Spines = Module(TEXT("SM_SB_Spire_CeilingSpine"), TEXT("metal"), Look.DarkMetal, TEXT("Inset"));
		const double CeilingZ = Ceiling->Bounds.GetBox().Min.Z - GetActorLocation().Z;
		const double InnerY = Layout.HalfExtent.Y * 0.25;
		const double SpanScale = (Layout.HalfExtent.Y - InnerY) / 2700.0;
		const double StationSpacing = Layout.HalfExtent.X / 3.0;
		for (int32 Station = -2; Station <= 2; ++Station)
		{
			for (const double Side : { -1.0, 1.0 })
			{
				const FTransform At(FRotator(0.f, Side * 90.0, 0.f),
					FVector(Station * StationSpacing, Side * InnerY, CeilingZ - 300.0), FVector(SpanScale, 1.0, 1.0));
				if (ArchAlloy) ArchAlloy->AddInstance(At);
				if (ArchInsets) ArchInsets->AddInstance(At);
				if (Station < 2 && Spines)
				{
					Spines->AddInstance(FTransform(FRotator::ZeroRotator,
						FVector((Station + 0.5) * StationSpacing, Side * InnerY, CeilingZ - 160.0),
						FVector(StationSpacing / 2400.0, 1.0, 1.0)));
				}
			}
		}
	}
	for (auto* Instances : { Collectors, Panels, Collars, ArchAlloy, ArchInsets, Spines })
	{
		if (Instances)
		{
			Instances->RegisterComponent();
			AddInstanceComponent(Instances);
		}
	}
	UE_LOG(LogShieldbreak, Log, TEXT("Spire art: %d collectors, %d service panels, %d lift collars (visual only)."),
		Collectors ? Collectors->GetInstanceCount() : 0, Panels ? Panels->GetInstanceCount() : 0, Collars ? Collars->GetInstanceCount() : 0);
	UE_LOG(LogShieldbreak, Log, TEXT("Spire ceiling: %d alloy ribs, %d recessed webs, %d spine sections (visual only, above ordinary jump/lift arcs)."),
		ArchAlloy ? ArchAlloy->GetInstanceCount() : 0, ArchInsets ? ArchInsets->GetInstanceCount() : 0, Spines ? Spines->GetInstanceCount() : 0);
}

void AShieldbreakArena::ApplyKitSurfaces(UMeshComponent* Mesh, const FShieldbreakMapLook& Look, float SelfLight) const
{
	const UStaticMeshComponent* StaticMesh = Cast<UStaticMeshComponent>(Mesh);
	const UStaticMesh* Asset = StaticMesh ? StaticMesh->GetStaticMesh() : nullptr;
	if (!Asset)
	{
		return;
	}
	// Palette slot (Art/blender/sb_kit.py PALETTE) -> world surface kind and this map's tint for it.
	struct FSlotLook { const TCHAR* Prefix; const TCHAR* Kind; FLinearColor Tint; };
	const FSlotLook SlotLooks[] = {
		{ TEXT("M_Steel"), TEXT("Panel"), Look.Metal }, { TEXT("M_Gunmetal"), TEXT("Panel"), Look.DarkMetal },
		{ TEXT("M_Ivory"), TEXT("Stone"), Look.Carved }, { TEXT("M_Sand"), TEXT("Stone"), Look.Rock },
		{ TEXT("M_Bark"), TEXT("Stone"), Look.Bark }, { TEXT("M_Olive"), TEXT("Grass"), Look.Foliage } };
	// -SBKitAmber=<strength>: Keel's amber accents (M_HullAmber) on the glow material at that strength (0 turns them
	// off), to find how much of the hull's warm cast is their bounce light. Unset keeps the authored material.
	float KitAmber = -1.f;
	FParse::Value(FCommandLine::Get(), TEXT("SBKitAmber="), KitAmber);
	// Keel's hull kit takes the scanned hull materials (Tools/create_keel_surfaces.py: CC0 scans, one world-projected
	// master) on its plate, deck and frame slots. -SBLegacyKeelHull keeps the flat palette instances, for comparisons.
	const bool bKeelScanHull = MapId == FName(TEXT("Keel")) && !FParse::Param(FCommandLine::Get(), TEXT("SBLegacyKeelHull"));
	const TArray<FStaticMaterial>& Slots = Asset->GetStaticMaterials();
	for (int32 Index = 0; Index < Slots.Num(); ++Index)
	{
		const FString Slot = Slots[Index].MaterialSlotName.ToString();
		if (bKeelScanHull)
		{
			const TCHAR* HullKinds[] = { TEXT("Plate"), TEXT("Deck"), TEXT("Frame"), TEXT("Hazard") };
			const bool bAlienHazard = !FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelAlienSlice"));
			UMaterialInterface* Scanned = nullptr;
			for (const TCHAR* Kind : HullKinds)
			{
				if (Slot.StartsWith(FString(TEXT("M_Hull")) + Kind))
				{
					// The alien look: plates go mauve, frames and hazard paint dark mauve, so no grey or orange human hull is left.
					const TCHAR* Use = !bAlienHazard ? Kind : FCString::Strcmp(Kind, TEXT("Plate")) == 0 ? TEXT("Mauve")
						: (FCString::Strcmp(Kind, TEXT("Frame")) == 0 || FCString::Strcmp(Kind, TEXT("Hazard")) == 0
							|| FCString::Strcmp(Kind, TEXT("Deck")) == 0) ? TEXT("MauveDark") : Kind;
					Scanned = ShieldbreakArt::Load<UMaterialInterface>(*FString::Printf(
						TEXT("/Game/Shieldbreak/Art/Keel/MI_SB_Keel%s.MI_SB_Keel%s"), Use, Use));
					break;
				}
			}
			// The wall plates' big amber panels read as glowing terracotta, and as hazard paint they still turned whole
			// pillars orange: they take the gunmetal plate, so orange stays an accent (pod bands, ramp edges).
			// -SBKeelHazardPlates paints them hazard orange instead. The thin amber accents on the bands keep their glow.
			// The reactor pylons breathe: their light slots and columns pulse slowly, out of step (Tools/create_keel_fx.py).
			if (!Scanned && Slot.StartsWith(TEXT("M_HullLight")) && Asset->GetName().StartsWith(TEXT("SM_SB_Kit_ReactorPylon"))
				&& !FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelPulse")))
			{
				Scanned = ShieldbreakArt::Load<UMaterialInterface>(TEXT("/Game/Shieldbreak/Art/Keel/MI_SB_KeelPulse.MI_SB_KeelPulse"));
				if (Scanned && bAlienHazard)
				{
					Mesh->SetMaterial(Index, Scanned);
					if (UMaterialInstanceDynamic* MID = Mesh->CreateDynamicMaterialInstance(Index))
					{
						MID->SetVectorParameterValue(TEXT("EmissiveColor"), FLinearColor(0.55f, 0.18f, 1.0f));
					}
					continue;
				}
			}
			// Other light and amber accents glow violet in the alien look.
			if (!Scanned && bAlienHazard && (Slot.StartsWith(TEXT("M_HullLight")) || Slot.StartsWith(TEXT("M_HullAmber"))))
			{
				Scanned = ShieldbreakArt::Load<UMaterialInterface>(TEXT("/Game/Shieldbreak/Art/Materials/MI_SB_AlienViolet.MI_SB_AlienViolet"));
			}
			// The alien kit's hull: iridescent violet-teal gloss (Tools/create_keel_alien_material.py).
			if (!Scanned && Slot.StartsWith(TEXT("M_AlienDark")))
			{
				Scanned = ShieldbreakArt::Load<UMaterialInterface>(TEXT("/Game/Shieldbreak/Art/Keel/MI_SB_KeelMauveDark.MI_SB_KeelMauveDark"));
			}
			// Rose accents on the alien panels: the mauve hull, tinted warmer.
			if (!Scanned && Slot.StartsWith(TEXT("M_AlienRose")) && FParse::Param(FCommandLine::Get(), TEXT("SBKeelRoseScan")))
			{
				if (UMaterialInterface* Rose = ShieldbreakArt::Load<UMaterialInterface>(TEXT("/Game/Shieldbreak/Art/Keel/MI_SB_KeelMauve.MI_SB_KeelMauve")))
				{
					Mesh->SetMaterial(Index, Rose);
					if (UMaterialInstanceDynamic* MID = Mesh->CreateDynamicMaterialInstance(Index))
					{
						MID->SetVectorParameterValue(TEXT("BaseColor"), FLinearColor(0.15f, 0.055f, 0.10f));
					}
					continue;
				}
			}
			if (!Scanned && Slot.StartsWith(TEXT("M_AlienHull")))
			{
				Scanned = ShieldbreakArt::Load<UMaterialInterface>(TEXT("/Game/Shieldbreak/Art/Keel/MI_SB_KeelMauve.MI_SB_KeelMauve"));
			}
			if (!Scanned && Slot.StartsWith(TEXT("M_HullAmber")) && Asset->GetName().StartsWith(TEXT("SM_H_WallPlate")))
			{
				Scanned = FParse::Param(FCommandLine::Get(), TEXT("SBKeelHazardPlates"))
					? ShieldbreakArt::Load<UMaterialInterface>(TEXT("/Game/Shieldbreak/Art/Keel/MI_SB_KeelHazard.MI_SB_KeelHazard"))
					: ShieldbreakArt::Load<UMaterialInterface>(TEXT("/Game/Shieldbreak/Art/Keel/MI_SB_KeelPlate.MI_SB_KeelPlate"));
			}
			if (Scanned)
			{
				Mesh->SetMaterial(Index, Scanned);
				continue;
			}
		}
		if (KitAmber >= 0.f && Slot.StartsWith(TEXT("M_HullAmber")) && GlowMaterial)
		{
			Mesh->SetMaterial(Index, GlowMaterial);
			if (UMaterialInstanceDynamic* MID = Mesh->CreateDynamicMaterialInstance(Index))
			{
				const FLinearColor Amber(1.0f, 0.5f, 0.12f);
				MID->SetVectorParameterValue(TEXT("BaseColor"), Amber * 0.2f);
				MID->SetVectorParameterValue(TEXT("EmissiveColor"), Amber);
				MID->SetScalarParameterValue(TEXT("EmissiveStrength"), KitAmber);
				MID->SetScalarParameterValue(TEXT("Metallic"), 0.f);
				MID->SetScalarParameterValue(TEXT("Roughness"), 0.4f);
			}
			continue;
		}
		if (Look.KitGlow.A > 0.f && Slot.StartsWith(TEXT("M_Glow")) && GlowMaterial)
		{
			// This map's glow colour instead of the kit's modelled cyan or amber.
			Mesh->SetMaterial(Index, GlowMaterial);
			if (UMaterialInstanceDynamic* MID = Mesh->CreateDynamicMaterialInstance(Index))
			{
				MID->SetVectorParameterValue(TEXT("BaseColor"), Look.KitGlow * 0.2f);
				MID->SetVectorParameterValue(TEXT("EmissiveColor"), Look.KitGlow);
				MID->SetScalarParameterValue(TEXT("EmissiveStrength"), Look.KitGlowStrength);
				MID->SetScalarParameterValue(TEXT("Metallic"), 0.f);
				MID->SetScalarParameterValue(TEXT("Roughness"), 0.4f);
			}
			continue;
		}
		for (const FSlotLook& Entry : SlotLooks)
		{
			if (!Slot.StartsWith(Entry.Prefix))
			{
				continue;
			}
			const TObjectPtr<UMaterialInterface>* World = SurfaceMaterials.Find(FName(Entry.Kind));
			if (World && *World)
			{
				UMaterialInterface* Surface = *World;
				const bool bSpireSurface = MapId == FName(TEXT("Spire"))
					&& !FParse::Param(FCommandLine::Get(), TEXT("SBLegacySpirePanels"));
				const bool bAlloy = Slot.StartsWith(TEXT("M_Steel")) || Slot.StartsWith(TEXT("M_Ivory"));
				const bool bInset = Slot.StartsWith(TEXT("M_Gunmetal"));
				if (bSpireSurface && (bAlloy || bInset))
				{
					const TCHAR* Kind = bInset ? TEXT("Inset") : Asset->GetName().StartsWith(TEXT("SM_F_Floor")) ? TEXT("Deck") : TEXT("Alloy");
					if (UMaterialInterface* SpireMaterial = ShieldbreakArt::Load<UMaterialInterface>(*FString::Printf(
						TEXT("/Game/Shieldbreak/Art/Spire/MI_SB_Spire%s.MI_SB_Spire%s"), Kind, Kind)))
					{
						Surface = SpireMaterial;
					}
				}
				Mesh->SetMaterial(Index, Surface);
				if (UMaterialInstanceDynamic* MID = Mesh->CreateDynamicMaterialInstance(Index))
				{
					MID->SetVectorParameterValue(TEXT("Tint"), bSpireSurface && Slot.StartsWith(TEXT("M_Ivory")) ? Look.Metal : Entry.Tint);
					MID->SetScalarParameterValue(TEXT("SelfLight"), SelfLight);
				}
			}
			break;
		}
	}
}

void AShieldbreakArena::BuildMapArt()
{
	// -SBNoMapArt drops the set pieces, for before/after shots and performance comparisons.
	// Enclosed maps have no outside to dress; ShieldbreakMapArt::Plan gives them only their hero piece.
	if (GetNetMode() == NM_DedicatedServer || FParse::Param(FCommandLine::Get(), TEXT("SBNoMapArt")))
	{
		return;
	}
	const FShieldbreakMapLook& Look = ShieldbreakMapArt::GetLook(MapId);
	// With the scanned terrain (BuildTerrainScan) the scanned rock replaces the faceted rocks and the procedural rock
	// skin, and the dressed-stone tiles take the scanned stone.
	const bool bTerrainScan = ShieldbreakMapArt::TerrainScanReady(MapId);
	UMaterialInterface* ScanStone = bTerrainScan ? ShieldbreakArt::Load<UMaterialInterface>(*FString::Printf(
		TEXT("/Game/Shieldbreak/Art/Scan/MI_SB_Scan_%sStone.MI_SB_Scan_%sStone"), *Look.ScanSet.ToString(), *Look.ScanSet.ToString())) : nullptr;
	int32 Kinds = 0, Placed = 0;
	for (const FShieldbreakArtGroup& Group : ShieldbreakMapArt::Plan(MapId, Layout))
	{
		if (bTerrainScan && Group.Piece.ToString().StartsWith(TEXT("Rock")))
		{
			continue;
		}
		const FString Name = TEXT("SM_SB_Kit_") + Group.Piece.ToString();
		UStaticMesh* Mesh = Group.Instances.Num() > 0 ? ShieldbreakArt::Load<UStaticMesh>(*FString::Printf(TEXT("/Game/Shieldbreak/Art/MapKit/%s.%s"), *Name, *Name)) : nullptr;
		if (!Mesh && Group.Piece == FName(TEXT("CondenserV2")))
		{
			UE_LOG(LogShieldbreak, Warning, TEXT("Condenser V2 asset missing; retaining the original Spire condenser."));
			Mesh = ShieldbreakArt::Load<UStaticMesh>(TEXT("/Game/Shieldbreak/Art/MapKit/SM_SB_Kit_Condenser.SM_SB_Kit_Condenser"));
		}
		if (!Mesh)
		{
			continue;
		}
		// One instanced component per piece: a draw call or two per kind, however many stand around the map.
		auto* Instances = AddDecoration<UInstancedStaticMeshComponent>(TEXT("MapArt"), Mesh);
		Instances->SetCastShadow(Group.Piece == FName(TEXT("CondenserV2")));
		// Without Lumen, distance-field sky occlusion left the kit near black up close (sunlit tops included), so it
		// stays out of the distance fields. Lumen needs them to light it, so with Lumen it stays in.
		Instances->bAffectDistanceFieldLighting = ShieldbreakArenaPrivate::UsesLumen();
		// Pieces laid a few centimetres proud of a block (reliefs, edge bands, the floor inlay) sit inside the block's
		// distance field, so the sky light's occlusion blacks them out; a little self light keeps them reading.
		const bool bFlush = Group.Piece == TEXT("Relief") || Group.Piece == TEXT("Fascia") || Group.Piece == TEXT("Inlay");
		// The rock skin takes its block's colour, so a sand bank and a red-rock mesa stay apart.
		FShieldbreakMapLook GroupLook = Look;
		if (Group.Piece == FName(TEXT("CondenserV2")))
		{
			// The hero's machined alloy is darker than the architectural ceramic around it. Its practical
			// lights reveal the chamfers instead of bleaching the entire assembly into one white shape.
			GroupLook.Metal = FLinearColor(0.30f, 0.35f, 0.40f);
			GroupLook.DarkMetal = FLinearColor(0.06f, 0.08f, 0.10f);
		}
		if (Group.SurfaceTint.A > 0.f)
		{
			GroupLook.Rock = Group.SurfaceTint;
			GroupLook.Carved = Group.SurfaceTint;
		}
		ApplyKitSurfaces(Instances, GroupLook, bFlush ? 0.35f : 0.f);
		if (ScanStone && Group.Piece.ToString().StartsWith(TEXT("StoneFace")))
		{
			for (int32 Slot = 0; Slot < Mesh->GetStaticMaterials().Num(); ++Slot)
			{
				Instances->SetMaterial(Slot, ScanStone);
			}
		}
		if (Group.TeamTint.A > 0.f)
		{
			const TArray<FStaticMaterial>& Slots = Mesh->GetStaticMaterials();
			for (int32 Slot = 0; Slot < Slots.Num(); ++Slot)
			{
				UMaterialInstanceDynamic* MID = Slots[Slot].MaterialSlotName.ToString().StartsWith(TEXT("M_TeamGlow"))
					? Instances->CreateDynamicMaterialInstance(Slot) : nullptr;
				if (MID)
				{
					MID->SetVectorParameterValue(TEXT("BaseColor"), Group.TeamTint * 0.2f);
					MID->SetVectorParameterValue(TEXT("EmissiveColor"), Group.TeamTint);
				}
			}
		}
		for (const FTransform& Instance : Group.Instances)
		{
			Instances->AddInstance(Instance);
		}
		Instances->RegisterComponent();
		AddInstanceComponent(Instances);
		++Kinds;
		Placed += Group.Instances.Num();
	}
	// Keel's landmark paint (Tools/create_keel_decals.py): a big stencilled bridge number over each team's window, read
	// from the Cradle ("01" at -X, "02" at +X), and hazard chevrons along the trench walls under the approach
	// decks. Decals only, no geometry. -SBNoKeelDecals leaves them off.
	if (MapId == FName(TEXT("Keel")) && !FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelDecals")))
	{
		const bool bPass3 = ShieldbreakArenaPrivate::KeelPass3On(MapId);
		UE_LOG(LogShieldbreak, Log, TEXT("Keel visual pass 3: %s"), bPass3 ? TEXT("on") : TEXT("off"));
		struct FKeelDecal { const TCHAR* Material; FVector At; float Yaw; FVector HalfSize; };
		const FKeelDecal Decals[] = {
			{ TEXT("Stencil01"), FVector(-3870.0, 0.0, 1160.0), 180.f, FVector(45.0, 320.0, 320.0) },
			{ TEXT("Stencil02"), FVector(3870.0, 0.0, 1160.0), 0.f, FVector(45.0, 320.0, 320.0) },
			{ TEXT("Chevrons"), FVector(-1300.0, 0.0, 175.0), 0.f, FVector(45.0, 112.0, 900.0) },
			{ TEXT("Chevrons"), FVector(1300.0, 0.0, 175.0), 180.f, FVector(45.0, 112.0, 900.0) },
		};
		int32 DecalCount = 0;
		for (const FKeelDecal& Decal : Decals)
		{
			const bool bChevrons = FCString::Strcmp(Decal.Material, TEXT("Chevrons")) == 0;
			if (bChevrons && !FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelAlienSlice")))
			{
				continue;   // hazard chevrons are human paint; the alien look leaves them off
			}
			UMaterialInterface* Paint = ShieldbreakArt::Load<UMaterialInterface>(*FString::Printf(
				TEXT("/Game/Shieldbreak/Art/Keel/MI_SB_Keel%s.MI_SB_Keel%s"), Decal.Material, Decal.Material));
			if (!Paint)
			{
				continue;
			}
			// Both digit textures are grey with wear in alpha. Keep their distinct masks and use one paint colour.
			if (bPass3 && !bChevrons)
			{
				if (UMaterialInstanceDynamic* Number = UMaterialInstanceDynamic::Create(Paint, this))
				{
					Number->SetVectorParameterValue(TEXT("Tint"), FLinearColor(0.48f, 0.47f, 0.44f));
					Paint = Number;
				}
			}
			UDecalComponent* Component = NewObject<UDecalComponent>(this);
			Component->SetupAttachment(Root);
			Component->SetDecalMaterial(Paint);
			Component->DecalSize = Decal.HalfSize;
			// The decal projects along its X axis into the wall; rolled a quarter turn so the texture stands upright.
			Component->SetRelativeLocationAndRotation(Decal.At + FVector(0.0, 0.0, Layout.FloorZ), FRotator(0.f, Decal.Yaw, -90.f));
			Component->RegisterComponent();
			AddInstanceComponent(Component);
			++DecalCount;
		}
		// Vent fans on the Galleries hull (under the pipework, over the upper walkway): a housing and a rotor that turns
		// (Art/blender/build_keel_hero.py). Six rotors, each with its own rotating movement; -SBNoKeelFans leaves them off.
		UStaticMesh* FanHousing = ShieldbreakArt::Load<UStaticMesh>(TEXT("/Game/Shieldbreak/Art/MapKit/SM_SB_Kit_FanHousing.SM_SB_Kit_FanHousing"));
		UStaticMesh* FanBlades = ShieldbreakArt::Load<UStaticMesh>(TEXT("/Game/Shieldbreak/Art/MapKit/SM_SB_Kit_FanBlades.SM_SB_Kit_FanBlades"));
		if (FanHousing && FanBlades && !FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelFans")))
		{
			const FShieldbreakMapLook& KeelLook = ShieldbreakMapArt::GetLook(MapId);
			auto* Housings = AddDecoration<UInstancedStaticMeshComponent>(TEXT("KeelFanHousing"), FanHousing);
			Housings->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Housings->SetCastShadow(false);
			ApplyKitSurfaces(Housings, KeelLook, 0.f);
			int32 Fan = 0;
			const bool bFpsPass3 = ShieldbreakArenaPrivate::KeelFpsPass3On(MapId);
			for (const double X : { -3400.0, -2600.0, -1000.0, 1000.0, 2600.0, 3400.0 })
			{
				// South hull, facing +Y into the Galleries.
				const FTransform At(FRotator(0.f, 180.f, 0.f), FVector(X, -Layout.HalfExtent.Y + 25.0, Layout.FloorZ + 850.0));
				Housings->AddInstance(At);
				UStaticMeshComponent* Rotor = AddDecoration<UStaticMeshComponent>(TEXT("KeelFanRotor"), FanBlades);
				Rotor->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				Rotor->SetCastShadow(false);
				Rotor->SetMobility(EComponentMobility::Movable);
				Rotor->SetRelativeTransform(At);
				if (bFpsPass3)
				{
					// A turning rotor should not make Lumen update its distance field every frame. The still housing stays in.
					Rotor->bAffectDistanceFieldLighting = false;
				}
				Rotor->RegisterComponent();
				AddInstanceComponent(Rotor);
				ApplyKitSurfaces(Rotor, KeelLook, 0.f);
				URotatingMovementComponent* Spin = NewObject<URotatingMovementComponent>(this);
				Spin->RotationRate = FRotator(Fan % 2 ? 150.f : 190.f, 0.f, 0.f);   // pitch: about the rotor's own Y, the wall normal
				Spin->bRotationInLocalSpace = true;
				Spin->bUpdateOnlyIfRendered = bFpsPass3;   // nobody looking: don't turn it
				Spin->SetUpdatedComponent(Rotor);
				Spin->RegisterComponent();
				AddInstanceComponent(Spin);
				++Fan;
			}
			Housings->RegisterComponent();
			AddInstanceComponent(Housings);
		}
		// Zone light: cold starlight spilling in from the Breach window and a cyan glow over the reactor ring, so the two
		// flanks read differently at a glance (unshadowed points). -SBNoKeelZoneLights for comparisons.
		if (!FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelZoneLights")))
		{
			auto AddZoneLight = [&](const FVector& At, const FLinearColor& Colour, float Candelas, float Radius)
			{
				UPointLightComponent* Light = NewObject<UPointLightComponent>(this);
				Light->SetupAttachment(Root);
				Light->SetMobility(EComponentMobility::Movable);
				Light->SetRelativeLocation(At + FVector(0.0, 0.0, Layout.FloorZ));
				Light->SetIntensityUnits(ELightUnits::Candelas);
				Light->SetIntensity(Candelas);
				Light->SetAttenuationRadius(Radius);
				Light->SetSourceRadius(200.f);
				Light->SetSpecularScale(0.f);   // ambience only: its source must never show as a disc on the polished deck
				Light->SetLightColor(Colour);
				Light->SetCastShadows(false);
				Light->RegisterComponent();
			};
			const FLinearColor Starlight(0.55f, 0.68f, 1.f), ReactorGlow(0.45f, 0.95f, 1.f);
			// The alien look trades the amber for rose and violet.
			const bool bAlienLights = !FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelAlienSlice"));
			for (const double X : { -2400.0, 0.0, 2400.0 })
			{
				AddZoneLight(FVector(X, Layout.HalfExtent.Y - 300.0, 1050.0), Starlight, 70.f, 1900.f);
			}
			// Keel light language (2026-12-07): with the depth pass on, no fill light floats in mid-air. The reactor's glow
			// comes from the crown's hub, and the bridges are lit by their canopy spots instead of a zone light.
			const bool bDepthFixtures = ShieldbreakArenaPrivate::KeelShellOn(MapId) && !FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelDepth"))
				&& ShieldbreakArenaPrivate::LoadKeelShell(TEXT("CommandCanopy")) != nullptr;
			// The alien ship's reactor (sculpted obelisks, no light columns): a dimmer violet glow over the ring.
			AddZoneLight(FVector(0.0, -2800.0, bDepthFixtures ? 1200.0 : 900.0), bAlienLights ? FLinearColor(0.55f, 0.45f, 1.f) : ReactorGlow, bAlienLights ? 80.f : 170.f, 1700.f);
			// Also keep the two bridge backgrounds equal when the canopy kit is unavailable.
			if (!bDepthFixtures)
			{
				if (bPass3)
				{
					for (const double X : { -4500.0, 4500.0 })
					{
						AddZoneLight(FVector(X, 0.0, 1100.0), FLinearColor(0.85f, 0.85f, 0.85f), 60.f, 1600.f);
					}
				}
				else
				{
					AddZoneLight(FVector(-4500.0, 0.0, 1100.0), bAlienLights ? FLinearColor(1.f, 0.6f, 0.8f) : FLinearColor(1.f, 0.72f, 0.55f), bAlienLights ? 35.f : 90.f, 1600.f);
					AddZoneLight(FVector(4500.0, 0.0, 1100.0), FLinearColor(0.62f, 0.75f, 1.f), 90.f, 1600.f);
				}
			}
			// Low amber work lamps on the trench walls.
			for (const double X : { -1150.0, 1150.0 })
			{
				for (const double Y : { -700.0, 700.0 })
				{
					AddZoneLight(FVector(X, Y, 420.0), bAlienLights ? FLinearColor(1.f, 0.80f, 0.60f) : FLinearColor(1.f, 0.62f, 0.28f), bAlienLights ? 9.f : 22.f, 1100.f);
				}
			}
		}
		// Fab Mechanic Base dressing (Epic content on Vincent's personal licence, local only and git-ignored; see
		// docs/KEEL_AAA_PASS.md): conduit trays under the ceiling and strip lights high on the Cradle's band walls,
		// cable bundles hanging in its corners, and junction boxes and panels on the approach-deck walls. All of it is
		// thin or above any jump, so it is visual only. Missing pack (or -SBNoKeelPacks): nothing is added.
		if (!FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelPacks")))
		{
			int32 PackPieces = 0;
			auto Pack = [&](const TCHAR* Path, const TArray<FTransform>& Where, float CullDistance)
			{
				const FString Name = FPaths::GetBaseFilename(Path);
				UStaticMesh* Mesh = ShieldbreakArt::Load<UStaticMesh>(*FString::Printf(TEXT("/Game/Modular_Scifi_Mechanic_Base/Mesh/SM/%s.%s"), Path, *Name));
				if (!Mesh)
				{
					return;
				}
				auto* Instances = AddDecoration<UInstancedStaticMeshComponent>(TEXT("KeelPack"), Mesh);
				Instances->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				Instances->SetCastShadow(false);
				Instances->SetCullDistances(0, CullDistance);
				// The alien look: the pack's grey steel goes dark mauve (door frames, trays, boxes, panels); lamps and their
				// glowing slots keep the pack's materials.
				if (!FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelAlienSlice")) && !Name.Contains(TEXT("LAMP")))
				{
					if (UMaterialInterface* Dark = ShieldbreakArt::Load<UMaterialInterface>(TEXT("/Game/Shieldbreak/Art/Keel/MI_SB_KeelMauveDark.MI_SB_KeelMauveDark")))
					{
						for (int32 Slot = 0; Slot < Mesh->GetStaticMaterials().Num(); ++Slot)
						{
							const UMaterialInterface* Own = Mesh->GetMaterial(Slot);
							const FString Kind = Own ? Own->GetName() : FString();
							if (!Kind.Contains(TEXT("Emis")) && !Kind.Contains(TEXT("Light")) && !Kind.Contains(TEXT("Glow")) && !Kind.Contains(TEXT("Screen")))
							{
								Instances->SetMaterial(Slot, Dark);
							}
						}
					}
				}
				for (const FTransform& At : Where)
				{
					Instances->AddInstance(FTransform(At.GetRotation(), At.GetLocation() + FVector(0.0, 0.0, Layout.FloorZ), At.GetScale3D()));
				}
				Instances->RegisterComponent();
				AddInstanceComponent(Instances);
				PackPieces += Where.Num();
			};
			// Facing: +1 for the wall at y = +1970 (its face looks toward -Y), -1 for the wall at y = -1970.
			auto OnBandWall = [](double X, double Side, double Inset, double Z)
			{
				return FTransform(FRotator(0.f, Side > 0.0 ? 0.f : 180.f, 0.f), FVector(X, Side * (1970.0 - Inset), Z));
			};
			TArray<FTransform> Trays, Strips, Cables, Boxes, Panels;
			for (const double Side : { -1.0, 1.0 })
			{
				for (double X = -3700.0; X <= 3700.0 + 1.0; X += 400.0)
				{
					Trays.Add(OnBandWall(X, Side, 36.0, 1500.0));
				}
				for (const double X : { -3000.0, -1000.0, 1000.0, 3000.0 })
				{
					Strips.Add(OnBandWall(X, Side, 12.0, 1350.0));
				}
				for (const double X : { -3550.0, 3550.0 })
				{
					Cables.Add(FTransform(FRotator(0.f, 90.f, 0.f), FVector(X, Side * 1880.0, 1500.0 - 259.0)));
				}
				for (const double X : { -3500.0, -2000.0, 2000.0, 3500.0 })
				{
					Boxes.Add(OnBandWall(X, Side, 2.0, 490.0));
					Panels.Add(OnBandWall(X + (X < 0.0 ? 160.0 : -160.0), Side, 1.5, 520.0));
				}
			}
			// Ceiling: the pack's 7 x 7 m coffered tiles (55 cm deep, hung from their top face) over the whole ship.
			TArray<FTransform> Tiles;
			for (double X = -4900.0; X <= 4900.0 + 1.0; X += 700.0)
			{
				for (double Y = -3500.0; Y <= 3500.0 + 1.0; Y += 700.0)
				{
					if (!FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelAlienSlice")) && (!FParse::Param(FCommandLine::Get(), TEXT("SBKeelAlienBridgesOnly")) || (FMath::Abs(X) > 3860.0 && FMath::Abs(Y) < 2000.0)))
					{
						continue;   // the alien slice's bridges get their own mauve ceiling (BuildKeelPackKit)
					}
					Tiles.Add(FTransform(FRotator::ZeroRotator, FVector(X, Y, (Ceiling ? (Ceiling->Bounds.GetBox().Min.Z - GetActorLocation().Z) : 1500.0) - Layout.FloorZ)));
				}
			}
			Pack(TEXT("SRTUCTURE/CEILING/SM_CEILING_05"), Tiles, 0.f);
			// Door frames round the 5 x 3.5 m deck doors (bottom at the 3.5 m decks): the band-wall doors to the docks and
			// flank ramps, and the bridges' window-wall doors. The pack frame is 4 m wide; widened to clear the openings.
			TArray<FTransform> DoorFrames;
			const FVector FrameScale(1.55, 1.0, 1.0);
			for (const double Side : { -1.0, 1.0 })
			{
				for (const double X : { -4450.0, -2550.0, 2550.0, 4450.0 })
				{
					DoorFrames.Add(FTransform(FRotator::ZeroRotator, FVector(X, Side * 2000.0, 350.0), FrameScale));
				}
				for (const double X : { -3900.0, 3900.0 })
				{
					const double BridgeY = ShieldbreakKeelLayout::BridgeDoorY(KeelLayoutFlags);
					DoorFrames.Add(FTransform(FRotator(0.f, 90.f, 0.f), FVector(X, Side * BridgeY, 350.0), FrameScale));
				}
			}
			// Option B (2026-11-21): the alien ship gets hand-modelled angular portals (Art/blender/build_keel_columns.py)
			// round the same doors, and round the trench mouths, instead of the pack's frames. -SBNoKeelPortals keeps them.
			bool bPortals = false;
			if (!FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelAlienSlice")) && !FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelPortals")))
			{
				// Keel shell (docs/KEEL_SHELL_KIT.md): the kit's round-arched cowl on both faces of each deck door instead
				// (its pivot is the opening's bottom centre on the wall face, room side +Y; the walls are 60 cm thick).
				UStaticMesh* ShellPortal = ShieldbreakArenaPrivate::KeelShellOn(MapId) ? ShieldbreakArenaPrivate::LoadKeelShell(TEXT("Portal")) : nullptr;
				// A warm guide follows the actual opening on both faces. The wide trench mouths and the older
				// angular kit have no luminous inlay, but each has a separate keystone above the lintel.
				UMaterialInterface* ExitLine = bPass3 ? ShieldbreakArenaPrivate::MakeKeelLine(
					GlowMaterial, this, FLinearColor(1.f, 0.56f, 0.2f)) : nullptr;
				if (ShellPortal)
				{
					auto* Arches = AddDecoration<UInstancedStaticMeshComponent>(TEXT("KeelShellPortal"), ShellPortal);
					Arches->SetCollisionEnabled(ECollisionEnabled::NoCollision);
					Arches->SetCastShadow(false);
					Arches->bAffectDistanceFieldLighting = FParse::Param(FCommandLine::Get(), TEXT("SBKeelShellDF"));
					if (ExitLine)
					{
						Arches->SetMaterialByName(TEXT("M_ShellGlowCyan"), ExitLine);
						// The steel jamb and sill share a slot. Lift the dark reveal and break up the sharp floor glint.
						const int32 Steel = Arches->GetMaterialIndex(TEXT("M_ShellSteel"));
						if (Steel != INDEX_NONE)
						{
							if (UMaterialInstanceDynamic* Reveal = Arches->CreateDynamicMaterialInstance(Steel))
							{
								Reveal->SetVectorParameterValue(TEXT("BaseColor"), FLinearColor(0.16f, 0.16f, 0.17f));
								Reveal->SetScalarParameterValue(TEXT("Metallic"), 0.72f);
								Reveal->SetScalarParameterValue(TEXT("Roughness"), 0.46f);
							}
						}
					}
					for (const FTransform& At : DoorFrames)
					{
						const FVector Across = At.GetRotation().RotateVector(FVector(0.0, 1.0, 0.0));
						for (const double Side : { -1.0, 1.0 })
						{
							const FVector Out = Across * Side;
							const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(Out.Y, Out.X)) - 90.f;
							// Keel traversal fix begin
							// Where stairs fall away right at the wall (the four flank doors without their landings), the cowl and its floor sill stuck out 60 cm
							// over the flight. Keep the sill on the top tread (800 cm / 24 steps): 60 cm at 55% is 33 cm.
							const FVector Face = At.GetLocation() + Out * 30.0 + FVector(0.0, 0.0, Layout.FloorZ);
							const bool bOverStairs = (KeelLayoutFlags & SBKeelBit_TraversalFix)
								&& Layout.Ramps.ContainsByPredicate([&Face](const FShieldbreakMapRamp& Ramp)
								{
									const FVector& High = Ramp.Start.Z > Ramp.End.Z ? Ramp.Start : Ramp.End;
									return FVector::Dist(High, Face) < 50.0;
								});
							Arches->AddInstance(FTransform(FRotator(0.f, Yaw, 0.f), Face, FVector(1.0, bOverStairs ? 0.55 : 1.0, 1.0)));
							// Keel traversal fix end
						}
					}
					Arches->RegisterComponent();
					AddInstanceComponent(Arches);
					bPortals = true;
				}
				UStaticMesh* DeckPortal = ShellPortal ? nullptr
					: ShieldbreakArt::Load<UStaticMesh>(TEXT("/Game/Shieldbreak/Art/MapKit/SM_SB_Kit_AlienPortal_500x350.SM_SB_Kit_AlienPortal_500x350"));
				UStaticMesh* TrenchPortal = ShieldbreakArt::Load<UStaticMesh>(TEXT("/Game/Shieldbreak/Art/MapKit/SM_SB_Kit_AlienPortal_2000x450.SM_SB_Kit_AlienPortal_2000x450"));
				for (UStaticMesh* PortalMesh : { DeckPortal, TrenchPortal })
				{
					if (!PortalMesh)
					{
						continue;
					}
					auto* Portals = AddDecoration<UInstancedStaticMeshComponent>(TEXT("KeelPortal"), PortalMesh);
					Portals->SetCollisionEnabled(ECollisionEnabled::NoCollision);
					Portals->SetCastShadow(false);
					Portals->bAffectDistanceFieldLighting = false;
					ApplyKitSurfaces(Portals, ShieldbreakMapArt::GetLook(MapId), 0.f);
					if (ExitLine)
					{
						Portals->SetMaterialByName(TEXT("M_AlienRose"), ExitLine);
					}
					if (PortalMesh == DeckPortal)
					{
						for (const FTransform& At : DoorFrames)
						{
							Portals->AddInstance(FTransform(At.GetRotation(), At.GetLocation() + FVector(0.0, 0.0, Layout.FloorZ)));
						}
					}
					else
					{
						for (const double Side : { -1.0, 1.0 })
						{
							Portals->AddInstance(FTransform(FRotator::ZeroRotator, FVector(0.0, Side * 2000.0, Layout.FloorZ)));
						}
					}
					Portals->RegisterComponent();
					AddInstanceComponent(Portals);
					bPortals = true;
				}
			}
			if (!bPortals)
			{
				Pack(TEXT("SRTUCTURE/DOOR_FRAME/SM_DOOR_FRAME_01_OUTSIDE"), DoorFrames, 0.f);
			}
			// The shell's bays lean over the band walls, so the pack's wall props there would sit buried inside them.
			if (!ShieldbreakArenaPrivate::KeelShellOn(MapId))
			{
				Pack(TEXT("PROP/BRACKET/SM_WALL_INSTALLATION_02"), Trays, 9000.f);
				Pack(TEXT("PROP/LAMP/SM_LAMP_04"), Strips, 9000.f);
				Pack(TEXT("CABLE_PIPE/SM_CABLE_MASS_01"), Cables, 7000.f);
				Pack(TEXT("PROP/MACHINE/SM_ELECTRIC_BOX_01_CLOSE"), Boxes, 4000.f);
				Pack(TEXT("PROP/OTHERS/SM_PANEL_01"), Panels, 4000.f);
			}
			UE_LOG(LogShieldbreak, Log, TEXT("Keel Fab pack dressing: %d pieces."), PackPieces);
		}
		// Views out (Tools/create_keel_space.py: the space panorama, unlit, parallax), 30 cm proud of the hull in front
		// of its cladding and split by heavy frame mullions; visual only. The Breach's long window over its catwalk (north
		// hull, x +-3200, z 760..1380) and one over each bridge's overwatch (end walls, y +-1600, z 760..1340).
		// Deep space (2026-11-26, Tools/create_keel_deep_space.py): the panel ray-casts a real 3D scene behind the glass
		// (lit gas giant with atmosphere, moon, layered nebula and stars, drifting debris and ships), so the view has depth
		// and parallax, and a glass pane in front reflects the room. -SBKeelFlatSpace keeps the flat panorama.
		// Photoreal windows (2026-12-07, Vincent: "hyper-realistic, photorealistic"; Tools/create_keel_photo_space.py):
		// the same ray-cast scene with NASA's real star map, Jupiter map and Moon map in place of the painted ones.
		// They are opt-in (-SBKeelPhotoSpace) until Vincent approves them, so importing them never changes the shipping look
		// or its cost by itself. The other flags and their order: ShieldbreakArenaPrivate::KeelSpaceAsked.
		using ShieldbreakArenaPrivate::EKeelSpace;
		const EKeelSpace AskedSpace = ShieldbreakArenaPrivate::KeelSpaceAsked();
		UMaterialInterface* Space = nullptr;
		FString SpaceProblem;
		if (AskedSpace == EKeelSpace::Photo)
		{
			UMaterialInterface* Photo = ShieldbreakArt::Load<UMaterialInterface>(TEXT("/Game/Shieldbreak/Art/Keel/M_SB_KeelPhotoSpace.M_SB_KeelPhotoSpace"));
			SpaceProblem = ShieldbreakArenaPrivate::KeelPhotoSpaceProblem(Photo, GetWorld());
			Space = SpaceProblem.IsEmpty() ? ShieldbreakArenaPrivate::TuneKeelPhotoSpace(Photo, this) : nullptr;
		}
		else if (AskedSpace == EKeelSpace::Off)
		{
			// The frame-time floor: plain near-black paint with no space maths. The glass pane stays, so only the view differs.
			if (UMaterialInstanceDynamic* Dark = BaseMaterial ? UMaterialInstanceDynamic::Create(BaseMaterial, this) : nullptr)
			{
				Dark->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.004f, 0.004f, 0.005f));
				Space = Dark;
			}
			else
			{
				SpaceProblem = TEXT("the engine's basic material is missing");
			}
		}
		bKeelSpaceFellBack = !SpaceProblem.IsEmpty();
		if (!Space && AskedSpace != EKeelSpace::Flat)
		{
			Space = ShieldbreakArt::Load<UMaterialInterface>(TEXT("/Game/Shieldbreak/Art/Keel/M_SB_KeelDeepSpace.M_SB_KeelDeepSpace"));
		}
		UMaterialInterface* WindowGlass = Space ? ShieldbreakArt::Load<UMaterialInterface>(TEXT("/Game/Shieldbreak/Art/Keel/MI_SB_KeelWindowGlass.MI_SB_KeelWindowGlass")) : nullptr;
		if (!Space)
		{
			Space = ShieldbreakArt::Load<UMaterialInterface>(TEXT("/Game/Shieldbreak/Art/Keel/M_SB_KeelSpace.M_SB_KeelSpace"));
		}
		const UMaterial* SpaceBase = Space ? Space->GetBaseMaterial() : nullptr;
		KeelSpaceNote = SpaceBase ? SpaceBase->GetName() : FString(TEXT("none"));
		if (bKeelSpaceFellBack)
		{
			KeelSpaceNote += FString::Printf(TEXT(" (FALLBACK: %s)"), *SpaceProblem);
			UE_LOG(LogShieldbreak, Warning, TEXT("Keel windows: the requested view is unavailable, showing %s."), *KeelSpaceNote);
		}
		else
		{
			UE_LOG(LogShieldbreak, Log, TEXT("Keel windows: selected %s (photo opt-in %s)."), *KeelSpaceNote,
				AskedSpace == EKeelSpace::Photo ? TEXT("on") : TEXT("off"));
		}
		UMaterialInterface* Frame = ShieldbreakArt::Load<UMaterialInterface>(!FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelAlienSlice"))
			? TEXT("/Game/Shieldbreak/Art/Keel/MI_SB_KeelMauveDark.MI_SB_KeelMauveDark") : TEXT("/Game/Shieldbreak/Art/Keel/MI_SB_KeelFrame.MI_SB_KeelFrame"));
		if (Space && CubeMesh && !FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelWindow")))
		{
			auto* Mullions = AddDecoration<UInstancedStaticMeshComponent>(TEXT("KeelWindowFrame"), CubeMesh);
			Mullions->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			if (Frame)
			{
				Mullions->SetMaterial(0, Frame);
			}
			// Option B (2026-11-21): the alien ship frames its windows with hand-modelled faceted mullions and heavy angled
			// sills (Art/blender/build_keel_columns.py) instead of plain bars. -SBNoKeelWindowFrames keeps the bars.
			const bool bAlienFrames = !FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelAlienSlice")) && !FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelWindowFrames"));
			TMap<FString, UInstancedStaticMeshComponent*> FrameSets;
			auto FrameSet = [&](const FString& Name) -> UInstancedStaticMeshComponent*
			{
				UInstancedStaticMeshComponent*& Set = FrameSets.FindOrAdd(Name);
				if (!Set)
				{
					if (UStaticMesh* FrameMesh = ShieldbreakArt::Load<UStaticMesh>(*FString::Printf(TEXT("/Game/Shieldbreak/Art/MapKit/%s.%s"), *Name, *Name)))
					{
						Set = AddDecoration<UInstancedStaticMeshComponent>(TEXT("KeelWindowFrame"), FrameMesh);
						Set->SetCollisionEnabled(ECollisionEnabled::NoCollision);
						Set->SetCastShadow(false);
						Set->bAffectDistanceFieldLighting = false;
						ApplyKitSurfaces(Set, ShieldbreakMapArt::GetLook(MapId), 0.f);
					}
				}
				return Set;
			};
			// Center on the hull face, Yaw turns the window's length from X (0) to Y (+-90); the panel's -Y face, which
			// shows the panorama, then faces the room.
			auto AddWindow = [&](const FVector& Center, float Yaw, double HalfLength, double Bottom, double Top)
			{
				const FString MullionName = FString::Printf(TEXT("SM_SB_Kit_AlienWindowMullion_%d"), FMath::RoundToInt(Top - Bottom));
				UInstancedStaticMeshComponent* AlienMullions = bAlienFrames ? FrameSet(MullionName) : nullptr;
				UInstancedStaticMeshComponent* AlienSills = AlienMullions ? FrameSet(TEXT("SM_SB_Kit_AlienWindowSill")) : nullptr;
				const FRotator Turn(0.f, Yaw, 0.f);
				const FVector Middle = Center + FVector(0.0, 0.0, Layout.FloorZ + (Bottom + Top) * 0.5);
				const FVector Inward = Turn.RotateVector(FVector(0.0, -1.0, 0.0));
				UStaticMeshComponent* Window = AddDecoration<UStaticMeshComponent>(TEXT("KeelWindow"), CubeMesh);
				Window->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				Window->SetCastShadow(false);
				Window->SetRelativeLocationAndRotation(Middle, Turn);
				Window->SetRelativeScale3D(FVector(HalfLength / 50.0, 0.02, (Top - Bottom) / 100.0));
				Window->SetMaterial(0, Space);
				Window->RegisterComponent();
				AddInstanceComponent(Window);
				if (WindowGlass)
				{
					// The pane, 3 cm in front of the view: faint room reflections and a teal tint toward its edges.
					UStaticMeshComponent* Pane = AddDecoration<UStaticMeshComponent>(TEXT("KeelWindowGlass"), CubeMesh);
					Pane->SetCollisionEnabled(ECollisionEnabled::NoCollision);
					Pane->SetCastShadow(false);
					Pane->bAffectDistanceFieldLighting = false;
					Pane->SetRelativeLocationAndRotation(Middle + Inward * 3.0, Turn);
					Pane->SetRelativeScale3D(FVector(HalfLength / 50.0, 0.004, (Top - Bottom) / 100.0));
					Pane->SetMaterial(0, WindowGlass);
					Pane->RegisterComponent();
					AddInstanceComponent(Pane);
				}
				if (AlienMullions && AlienSills)
				{
					const FQuat Flip = Turn.Quaternion() * FQuat(FVector::YAxisVector, PI);   // the head: the sill turned over
					for (double Along = -HalfLength; Along <= HalfLength + 1.0; Along += 800.0)
					{
						AlienMullions->AddInstance(FTransform(Turn, Middle + Turn.RotateVector(FVector(Along, 0.0, 0.0))));
						if (Along + 400.0 <= HalfLength)
						{
							const FVector Bay = Turn.RotateVector(FVector(Along + 400.0, 0.0, 0.0));
							AlienSills->AddInstance(FTransform(Turn, Center + FVector(0.0, 0.0, Layout.FloorZ + Bottom) + Bay));
							AlienSills->AddInstance(FTransform(Flip, Center + FVector(0.0, 0.0, Layout.FloorZ + Top) + Bay));
						}
					}
					return;
				}
				for (double Along = -HalfLength; Along <= HalfLength + 1.0; Along += 800.0)
				{
					Mullions->AddInstance(FTransform(Turn, Middle + Turn.RotateVector(FVector(Along, 0.0, 0.0)) + Inward * 15.0,
						FVector(0.5, 0.3, (Top - Bottom + 80.0) / 100.0)));
				}
				for (const double Z : { Bottom, Top })
				{
					Mullions->AddInstance(FTransform(Turn, Center + FVector(0.0, 0.0, Layout.FloorZ + Z) + Inward * 15.0,
						FVector(HalfLength / 50.0 + 0.5, 0.3, 0.4)));
				}
			};
			AddWindow(FVector(0.0, Layout.HalfExtent.Y - 30.0, 0.0), 0.f, 3200.0, 760.0, 1380.0);
			AddWindow(FVector(-Layout.HalfExtent.X + 30.0, 0.0, 0.0), 90.f, 1600.0, 760.0, 1340.0);
			AddWindow(FVector(Layout.HalfExtent.X - 30.0, 0.0, 0.0), -90.f, 1600.0, 760.0, 1340.0);
			Mullions->RegisterComponent();
			AddInstanceComponent(Mullions);
			for (const TPair<FString, UInstancedStaticMeshComponent*>& Set : FrameSets)
			{
				if (Set.Value) { Set.Value->RegisterComponent(); AddInstanceComponent(Set.Value); }
			}
		}
		UE_LOG(LogShieldbreak, Log, TEXT("Keel landmark decals: %d."), DecalCount);
	}
	UE_LOG(LogShieldbreak, Log, TEXT("%s map art: %d kit pieces, %d instances (visual only)."), *Layout.DisplayName, Kinds, Placed);
}

bool AShieldbreakArena::BuildKeelPackKit()
{
	// Every exposed wall face of every block gets the pack's 4 m wall modules at full height and width (stretched a
	// little to fill the span exactly), their detailed +Y face 1 cm proud of the block face and their depth set into
	// the block (at most half its thickness, so a thin wall's two faces never poke through each other). Every
	// walkable top gets the pack's 3 m floor tiles, flush with the collision surface (sunk by their thickness), and
	// every ramp gets floor tiles laid along its slope (tile tops a few millimetres over the collision surface, so they show). Collision stays the blocks and ramps: visual only.
	auto Load = [](const TCHAR* Path) -> UStaticMesh*
	{
		const FString Name = FPaths::GetBaseFilename(Path);
		return ShieldbreakArt::Load<UStaticMesh>(*FString::Printf(TEXT("/Game/Modular_Scifi_Mechanic_Base/Mesh/SM/%s.%s"), Path, *Name));
	};
	const TCHAR* WallPaths[] = { TEXT("SRTUCTURE/WALL/SM_WALL_12"), TEXT("SRTUCTURE/WALL/SM_WALL_07"),
		TEXT("SRTUCTURE/WALL/SM_WALL_09"), TEXT("SRTUCTURE/WALL/SM_WALL_13") };
	const TCHAR* FloorPaths[] = { TEXT("SRTUCTURE/FLOOR/SM_FLOOR_08"), TEXT("SRTUCTURE/FLOOR/SM_FLOOR_07"),
		TEXT("SRTUCTURE/FLOOR/SM_FLOOR_05") };
	TArray<UStaticMesh*> Walls, Floors;
	for (const TCHAR* Path : WallPaths) { if (UStaticMesh* Mesh = Load(Path)) Walls.Add(Mesh); }
	// Floors (2026-11-16, Vincent: "make the floor completely different"): the Modular SciFi Season 1 interior deck
	// panels (Content/StarterBundle, local only) with their own dark plating and inlays, so the floor no longer echoes
	// the Mechanic Base walls. Falls back to the Mechanic Base tiles without that pack (or -SBKeelMechFloors).
	const bool bSeasonFloors = !FParse::Param(FCommandLine::Get(), TEXT("SBKeelMechFloors"));
	const TCHAR* SeasonFloors[] = { TEXT("ModularSci_Int/Meshes/SM_FloorPanel_D"), TEXT("ModularSci_Int/Meshes/SM_FloorPanel_A_2"),
		TEXT("ModularScifiProps/Meshes/SM_Floor_B") };
	for (const TCHAR* Path : SeasonFloors)
	{
		const FString Name = FPaths::GetBaseFilename(Path);
		UStaticMesh* Mesh = bSeasonFloors ? ShieldbreakArt::Load<UStaticMesh>(*FString::Printf(TEXT("/Game/StarterBundle/%s.%s"), Path, *Name)) : nullptr;
		if (Mesh) Floors.Add(Mesh);
	}
	const bool bUsingSeasonFloors = Floors.Num() > 0;
	if (!bUsingSeasonFloors)
	{
		for (const TCHAR* Path : FloorPaths) { if (UStaticMesh* Mesh = Load(Path)) Floors.Add(Mesh); }
	}
	if (Walls.Num() == 0 || Floors.Num() == 0)
	{
		return false;
	}
	TArray<UInstancedStaticMeshComponent*> WallSets, FloorSets;
	auto MakeSet = [this](UStaticMesh* Mesh)
	{
		auto* Set = AddDecoration<UInstancedStaticMeshComponent>(TEXT("KeelPackKit"), Mesh);
		Set->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Set->SetCastShadow(false);
		Set->bAffectDistanceFieldLighting = false;
		return Set;
	};
	for (UStaticMesh* Mesh : Walls) WallSets.Add(MakeSet(Mesh));
	for (UStaticMesh* Mesh : Floors) FloorSets.Add(MakeSet(Mesh));
	// Alien vertical slice (2026-11-16, Vincent chose a true alien ship, reference: his Midship video): inside both
	// bridges the pack modules give way to smooth mottled mauve hull (Art/textures/make_keel_alien_surfaces.py) on
	// every face, dark mauve decks, and thin purple under-glow strips along the foot of each wall. -SBNoKeelAlienSlice
	// keeps the pack there.
	const bool bAlienSlice = !FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelAlienSlice")) && CubeMesh;
	const bool bShell = bAlienSlice && ShieldbreakArenaPrivate::KeelShellOn(MapId);
	const bool bScannedShell = bShell && !FParse::Param(FCommandLine::Get(), TEXT("SBLegacyKeelHull"));
	const bool bRefineSurfaces = bScannedShell && ShieldbreakArenaPrivate::KeelRoughFixOn();
	const bool bPass2 = bScannedShell && ShieldbreakArenaPrivate::KeelPass2On(MapId);
	// 2026-11-17: the look now covers the whole ship (-SBKeelAlienBridgesOnly keeps it to the two bridges).
	const bool bBridgesOnly = FParse::Param(FCommandLine::Get(), TEXT("SBKeelAlienBridgesOnly"));
	auto InSlice = [bAlienSlice, bBridgesOnly](const FVector& P) { return bAlienSlice && (!bBridgesOnly || (FMath::Abs(P.X) > 3860.0 && FMath::Abs(P.Y) < 2000.0)); };
	UInstancedStaticMeshComponent* SkinWalls = nullptr;
	UInstancedStaticMeshComponent* SkinDecks = nullptr;
	UInstancedStaticMeshComponent* Underglow = nullptr;
	UMaterialInstanceDynamic* ColumnSeam = nullptr;
	UInstancedStaticMeshComponent* Panels = nullptr;
	UInstancedStaticMeshComponent* PanelsB = nullptr;
	UInstancedStaticMeshComponent* Decks = nullptr;
	UInstancedStaticMeshComponent* DecksPlain = nullptr;
	TMap<FString, UInstancedStaticMeshComponent*> ColumnSets;
	UInstancedStaticMeshComponent* LedgeEdges = nullptr;
	UInstancedStaticMeshComponent* VaultPlates = nullptr;
	UInstancedStaticMeshComponent* Coves = nullptr;
	UInstancedStaticMeshComponent* PanelsC = nullptr;
	UInstancedStaticMeshComponent* PanelsD = nullptr;
	UInstancedStaticMeshComponent* Glyphs = nullptr;
	UInstancedStaticMeshComponent* Circuits = nullptr;
	UInstancedStaticMeshComponent* CircuitsWarm = nullptr;
	UInstancedStaticMeshComponent* BrainTanks = nullptr;
	UInstancedStaticMeshComponent* BrainTankGlass = nullptr;
	TArray<FVector> BrainTankLights;
	if (bAlienSlice)
	{
		// The sculpted alien wall panel (Art/blender/build_keel_alien.py) on every wall cell, glowing glyph plaques
		// (Art/textures/make_keel_glyphs.py) on some of them.
		if (UStaticMesh* PanelMesh = ShieldbreakArt::Load<UStaticMesh>(TEXT("/Game/Shieldbreak/Art/MapKit/SM_SB_Kit_AlienPanel.SM_SB_Kit_AlienPanel")))
		{
			Panels = MakeSet(PanelMesh);
			ApplyKitSurfaces(Panels, ShieldbreakMapArt::GetLook(MapId), 0.f);
		}
		// The sculpted deck tile (rounded plates, dim violet seams) on the walkable tops; -SBKeelFlatDecks keeps the skin.
		if (!FParse::Param(FCommandLine::Get(), TEXT("SBKeelFlatDecks")))
		{
			if (UStaticMesh* DeckMesh = ShieldbreakArt::Load<UStaticMesh>(TEXT("/Game/Shieldbreak/Art/MapKit/SM_SB_Kit_AlienDeck.SM_SB_Kit_AlienDeck")))
			{
				Decks = MakeSet(DeckMesh);
				ApplyKitSurfaces(Decks, ShieldbreakMapArt::GetLook(MapId), 0.f);
				// Two tiles in three without the seam light: a light cross on every tile read as a grid of marks.
				if (UStaticMesh* PlainMesh = ShieldbreakArt::Load<UStaticMesh>(TEXT("/Game/Shieldbreak/Art/MapKit/SM_SB_Kit_AlienDeckPlain.SM_SB_Kit_AlienDeckPlain")))
				{
					DecksPlain = MakeSet(PlainMesh);
					ApplyKitSurfaces(DecksPlain, ShieldbreakMapArt::GetLook(MapId), 0.f);
				}
			}
		}
		// Curved coves rounding every wall top into the ceiling: opt-in (-SBKeelCoves); under the flat ceiling light they
		// barely read (sl20 shots), so they are not worth the instances by default.
		if (FParse::Param(FCommandLine::Get(), TEXT("SBKeelCoves")))
		{
			if (UStaticMesh* CoveMesh = ShieldbreakArt::Load<UStaticMesh>(TEXT("/Game/Shieldbreak/Art/MapKit/SM_SB_Kit_AlienWallCove.SM_SB_Kit_AlienWallCove")))
			{
				Coves = MakeSet(CoveMesh);
				ApplyKitSurfaces(Coves, ShieldbreakMapArt::GetLook(MapId), 0.f);
			}
		}
		// Two variants break up the repeat (-SBKeelOnePanel keeps one): stacked plates with vents, and a rose inset.
		if (!FParse::Param(FCommandLine::Get(), TEXT("SBKeelOnePanel")))
		{
			if (UStaticMesh* B = ShieldbreakArt::Load<UStaticMesh>(TEXT("/Game/Shieldbreak/Art/MapKit/SM_SB_Kit_AlienPanelB.SM_SB_Kit_AlienPanelB")))
			{
				PanelsB = MakeSet(B);
				ApplyKitSurfaces(PanelsB, ShieldbreakMapArt::GetLook(MapId), 0.f);
			}
			if (UStaticMesh* C = ShieldbreakArt::Load<UStaticMesh>(TEXT("/Game/Shieldbreak/Art/MapKit/SM_SB_Kit_AlienPanelC.SM_SB_Kit_AlienPanelC")))
			{
				PanelsC = MakeSet(C);
				ApplyKitSurfaces(PanelsC, ShieldbreakMapArt::GetLook(MapId), 0.f);
			}
			// Option B: most cells take the large calm plate D (Midship's big hull plates); A, B and C become accents.
			// -SBKeelBusyPanels keeps the old mix.
			if (!FParse::Param(FCommandLine::Get(), TEXT("SBKeelBusyPanels")))
			{
				if (UStaticMesh* D = ShieldbreakArt::Load<UStaticMesh>(TEXT("/Game/Shieldbreak/Art/MapKit/SM_SB_Kit_AlienPanelD.SM_SB_Kit_AlienPanelD")))
				{
					PanelsD = MakeSet(D);
					ApplyKitSurfaces(PanelsD, ShieldbreakMapArt::GetLook(MapId), 0.f);
				}
			}
		}
		// 2026-12-07, Vincent: "remove these random things on all the walls or make them meaningfully aesthetic". The glyph
		// plaques and the amber circuit panels were decoration with no purpose, so they're off by default now (the brain
		// tanks stay). -SBKeelWallGlyphs brings both back.
		const bool bWallGlyphs = FParse::Param(FCommandLine::Get(), TEXT("SBKeelWallGlyphs"));
		if (UMaterialInterface* GlyphMaterial = bWallGlyphs ? ShieldbreakArt::Load<UMaterialInterface>(TEXT("/Game/Shieldbreak/Art/Keel/M_SB_KeelGlyph.M_SB_KeelGlyph")) : nullptr)
		{
			Glyphs = MakeSet(CubeMesh);
			Glyphs->SetMaterial(0, GlyphMaterial);
			// Hull pass: the plaques at strength 8 bounced bright pink pools onto the lower walls; 3.5 keeps them legible.
			if (!FParse::Param(FCommandLine::Get(), TEXT("SBKeelBrightGlows")))
			{
				if (UMaterialInstanceDynamic* MID = Glyphs->CreateDynamicMaterialInstance(0))
				{
					MID->SetScalarParameterValue(TEXT("Strength"), 3.5f);
				}
			}
		}
		// Teal circuit-glass panels high on the walls (Art/textures/make_keel_circuits.py), Midship's glowing glass.
		// -SBNoKeelCircuits turns them off.
		UMaterialInterface* CircuitMaterial = FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelCircuits")) ? nullptr
			: ShieldbreakArt::Load<UMaterialInterface>(TEXT("/Game/Shieldbreak/Art/Keel/M_SB_KeelCircuit.M_SB_KeelCircuit"));
		if (CircuitMaterial)
		{
			Circuits = MakeSet(CubeMesh);
			Circuits->SetMaterial(0, CircuitMaterial);
			// Every third panel glows amber instead (Midship's glass mixes teal with warm orange traces). Off unless
			// -SBKeelWallGlyphs (2026-12-07): those cells keep the plain wall panel.
			CircuitsWarm = bWallGlyphs ? MakeSet(CubeMesh) : nullptr;
			if (CircuitsWarm)
			{
				CircuitsWarm->SetMaterial(0, CircuitMaterial);
			}
			if (UMaterialInstanceDynamic* MID = CircuitsWarm ? CircuitsWarm->CreateDynamicMaterialInstance(0) : nullptr)
			{
				MID->SetVectorParameterValue(TEXT("GlowColor"), FLinearColor(1.0f, 0.42f, 0.08f));
			}
		}
		// Brain tanks (2026-11-26, Art/blender/build_keel_brain_tank.py, docs/KEEL_SHELL_KIT.md): an alien brain behind
		// glass, mid-surgery, in place of each teal circuit panel (the amber ones stay). The opaque tank is a Nanite mesh;
		// glass and fluid haze are a separate translucent mesh. -SBNoKeelBrainTank keeps the teal panels.
		if (Circuits && !FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelBrainTank")))
		{
			UStaticMesh* TankMesh = ShieldbreakArt::Load<UStaticMesh>(TEXT("/Game/Shieldbreak/Art/MapKit/SM_SB_Kit_KeelBrainTank.SM_SB_Kit_KeelBrainTank"));
			UStaticMesh* TankGlassMesh = ShieldbreakArt::Load<UStaticMesh>(TEXT("/Game/Shieldbreak/Art/MapKit/SM_SB_Kit_KeelBrainTankGlass.SM_SB_Kit_KeelBrainTankGlass"));
			if (TankMesh && TankGlassMesh)
			{
				BrainTanks = MakeSet(TankMesh);
				BrainTankGlass = MakeSet(TankGlassMesh);
			}
		}
		SkinWalls = MakeSet(CubeMesh);
		SkinDecks = MakeSet(CubeMesh);
		Underglow = MakeSet(CubeMesh);
		if (UMaterialInterface* Mauve = ShieldbreakArt::Load<UMaterialInterface>(TEXT("/Game/Shieldbreak/Art/Keel/MI_SB_KeelMauve.MI_SB_KeelMauve")))
		{
			SkinWalls->SetMaterial(0, Mauve);
			// The plates below the bridge windows share these four instanced sets with the rest of the ship.
			// Suppress both the cloudy albedo and its matching roughness variation on one shared wall finish.
			// Leave the ceiling, column faces, purple insets and the source Mauve instance alone.
			if (bRefineSurfaces || bPass2)
			{
				UMaterialInstanceDynamic* Wall = UMaterialInstanceDynamic::Create(Mauve, this);
				if (bRefineSurfaces)
				{
					Wall->SetScalarParameterValue(TEXT("DetailContrast"), 0.20f);
				}
				// Lift the panel field behind black armour. Keep the reveals and cover darker,
				// and broaden highlights so the plates stay distinct from white armour.
				if (bPass2)
				{
					Wall->SetVectorParameterValue(TEXT("BaseColor"), FLinearColor(0.104f, 0.108f, 0.122f));
				}
				Wall->SetScalarParameterValue(TEXT("RoughnessMin"), bPass2 ? 0.46f : 0.41f);
				Wall->SetScalarParameterValue(TEXT("RoughnessMax"), bPass2 ? 0.56f : 0.52f);
				for (UInstancedStaticMeshComponent* Set : { Panels, PanelsB, PanelsC, PanelsD })
				{
					if (Set)
					{
						Set->SetMaterialByName(TEXT("M_AlienHull"), Wall);
					}
				}
			}
		}
		if (UMaterialInterface* Dark = ShieldbreakArt::Load<UMaterialInterface>(TEXT("/Game/Shieldbreak/Art/Keel/MI_SB_KeelMauveDark.MI_SB_KeelMauveDark")))
		{
			SkinDecks->SetMaterial(0, Dark);
		}
		if (GlowMaterial)
		{
			Underglow->SetMaterial(0, GlowMaterial);
			if (UMaterialInstanceDynamic* MID = Underglow->CreateDynamicMaterialInstance(0))
			{
				const bool bPurpleLines = FParse::Param(FCommandLine::Get(), TEXT("SBKeelPurpleLines"));
				FLinearColor Line = bPurpleLines ? FLinearColor(0.62f, 0.22f, 1.0f) : FLinearColor(0.12f, 0.28f, 1.0f);
				if (bPass2 && !bPurpleLines)
				{
					// Share this subdued pearl line with the column seams at player height.
					Line = FLinearColor(0.125f, 0.115f, 0.145f);
					MID->SetScalarParameterValue(TEXT("Roughness"), 0.45f);
					ColumnSeam = MID;
				}
				MID->SetVectorParameterValue(TEXT("BaseColor"), Line * 0.2f);
				MID->SetVectorParameterValue(TEXT("EmissiveColor"), Line);
				// Hull pass (2026-11-21): 6 lit pink pools on the walls round every strip; 4 keeps the line, not the wash.
				MID->SetScalarParameterValue(TEXT("EmissiveStrength"), FParse::Param(FCommandLine::Get(), TEXT("SBKeelBrightGlows")) ? 6.f : 4.f);
			}
		}
	}

	// Keel shell kit (2026-11-25, docs/KEEL_SHELL_KIT.md): on long, solid, full-height walls one curved hull bay per
	// 400 cm column replaces the panel dressing from the floor in front up into the ceiling (skirt, leaning wall, ribbed
	// haunch), with a structural rib on every joint and at both ends of each run. Deck plates, edge strips on the drops
	// and arched doors (BuildMapArt) come with it. Visual only, like the rest: collision stays the blocks.
	// -SBNoKeelShell keeps the previous look. -SBKeelShellSetback=<cm> sets the bays' wall line that far behind the block
	// face (0 by default: the kick skirt then reaches 55 cm into the room at the floor, under a player's feet only).
	double ShellSetback = 0.0;
	FParse::Value(FCommandLine::Get(), TEXT("SBKeelShellSetback="), ShellSetback);
	UInstancedStaticMeshComponent* ShellBays = nullptr;
	UInstancedStaticMeshComponent* ShellVents = nullptr;
	UInstancedStaticMeshComponent* ShellMachines = nullptr;   // depth pass: bays with a machinery alcove (-SBNoKeelDepth)
	UInstancedStaticMeshComponent* ShellRibs = nullptr;
	UInstancedStaticMeshComponent* ShellFloors = nullptr;
	UInstancedStaticMeshComponent* ShellEdges = nullptr;
	TArray<FBox> ShellReach;   // the room-side space each bay fills under the ceiling (keeps ceiling ribs out of it)
	if (bShell)
	{
		// Keep the rib veins, bay guides and drop edges below the amber door lines.
		UMaterialInterface* ShellLine = ShieldbreakArenaPrivate::KeelPass3On(MapId)
			? ShieldbreakArenaPrivate::MakeKeelLine(GlowMaterial, this, FLinearColor(0.44f, 0.44f, 0.44f)) : nullptr;
		auto MakeShellSet = [&MakeSet, ShellLine](const TCHAR* Piece) -> UInstancedStaticMeshComponent*
		{
			UStaticMesh* Mesh = ShieldbreakArenaPrivate::LoadKeelShell(Piece);
			if (!Mesh)
			{
				return nullptr;
			}
			// Keep the kit's own metals (no ApplyKitSurfaces). It stays out of Lumen's distance-field
			// scene by default: on the desktop (2026-11-25) it cost 105.6 -> 136.5 fixed-view FPS for no visible change in the shots.
			// -SBKeelShellDF puts it back in.
			UInstancedStaticMeshComponent* Set = MakeSet(Mesh);
			ShieldbreakArenaPrivate::ApplyKeelSeams(Set, ShellLine);
			Set->bAffectDistanceFieldLighting = FParse::Param(FCommandLine::Get(), TEXT("SBKeelShellDF"));
			return Set;
		};
		ShellBays = MakeShellSet(TEXT("WallBay"));
		ShellVents = MakeShellSet(TEXT("WallBayVent"));
		if (!FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelDepth")))
		{
			ShellMachines = MakeShellSet(TEXT("WallBayMachine"));
		}
		ShellRibs = MakeShellSet(TEXT("Rib"));
		ShellFloors = MakeShellSet(TEXT("FloorPlate"));
		ShellEdges = MakeShellSet(TEXT("EdgeStrip"));
	}

	// Blocks the hero set pieces already dress (the Cradle pod, the six reactor pylons) stay as they are.
	auto Dressed =[](const FShieldbreakMapBlock& Block)
	{
		const FVector Size = Block.Max - Block.Min, Center = (Block.Min + Block.Max) * 0.5f;
		const bool bPod = FMath::IsNearlyEqual(Size.X, 1400.f, 5.f) && FMath::IsNearlyEqual(Size.Y, 800.f, 5.f) && FMath::Abs(Center.X) < 5.f;
		const bool bPylon = FMath::IsNearlyEqual(Size.X, 200.f, 5.f) && FMath::IsNearlyEqual(Size.Y, 200.f, 5.f)
			&& FMath::IsNearlyEqual(Size.Z, 600.f, 5.f) && Center.Y < -2000.f && FMath::Abs(Center.X) < 700.f;
		return bPod || bPylon;
	};
	const double CeilingZ = Ceiling ? Ceiling->Bounds.GetBox().Min.Z - GetActorLocation().Z : Layout.FloorZ + 1500.0;
	auto Inside = [this](const FVector& Point)
	{
		return Layout.Blocks.ContainsByPredicate([&Point](const FShieldbreakMapBlock& Block)
		{
			return Point.X > Block.Min.X && Point.X < Block.Max.X && Point.Y > Block.Min.Y && Point.Y < Block.Max.Y
				&& Point.Z > Block.Min.Z && Point.Z < Block.Max.Z;
		});
	};
	const FVector Half(Layout.HalfExtent.X, Layout.HalfExtent.Y, 0.0);
	const bool bTraversalFix = bAlienSlice && (KeelLayoutFlags & SBKeelBit_TraversalFix);   // Keel traversal fix
	const bool bDoorLandings = bAlienSlice && (KeelLayoutFlags & (SBKeelBit_DoorLandings | SBKeelBit_B2_FlankBalcony));   // Keel door landings
	int32 WallCount = 0, FloorCount = 0;
	uint32 Hash = 17;
	struct FFace { FVector Normal; double Plane; double A0, A1; double Thickness; bool bAlongX; };
	for (const FShieldbreakMapBlock& Block : Layout.Blocks)
	{
		// The Cradle pod's walls stay the hero mesh, but its wide top takes the alien deck tile in the alien look (a flat
		// grey slab otherwise, the plainest surface in the hero shots).
		const bool bTopOnly = Dressed(Block) && bAlienSlice && Block.Max.X - Block.Min.X > 1000.0;
		// Keel door landings: deck tiles on top only. The wall dressing would put a fake 78 cm parapet along both sides; the
		// stairs' own curb carries on along them instead (below, with the ramps).
		const bool bLanding = bDoorLandings && InSlice((Block.Min + Block.Max) * 0.5f) && ShieldbreakArenaPrivate::IsFlankLanding(Block);
		// Option B (2026-11-21): floor-to-ceiling pillars get a hand-modelled shroud authored at their exact size
		// (Art/blender/build_keel_columns.py: chamfered shaft, sloped skirt, flared capital) instead of wall panels.
		// -SBNoKeelColumns keeps the panels.
		// Low cover (crates, consoles, coolant blocks, debris) likewise gets a sculpted cast block at its exact size
		// (SM_SB_Kit_AlienPlinth_*); -SBNoKeelPlinths keeps the panels.
		const bool bColumn = Block.Max.Z >= CeilingZ - 1.0 && FMath::Min(Block.Max.X - Block.Min.X, Block.Max.Y - Block.Min.Y) >= 150.0
			&& !FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelColumns"));
		const bool bPlinth = Block.Max.Z - Block.Min.Z <= 160.0 && FMath::Min(Block.Max.X - Block.Min.X, Block.Max.Y - Block.Min.Y) >= 50.0
			&& !FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelPlinths"));
		if (bAlienSlice && !bLanding && (bColumn || bPlinth)
			&& Block.Max.X - Block.Min.X <= 600.0 && Block.Max.Y - Block.Min.Y <= 600.0 && InSlice((Block.Min + Block.Max) * 0.5f))
		{
			const FVector ColumnSize = Block.Max - Block.Min;
			const FVector BlockCenter = (Block.Min + Block.Max) * 0.5f;
			// Depth batch 3: the bridge consoles (200 x 300 x 110, beside each flag) get a sculpted helm console instead of
			// the cast block. Shell materials as authored; +X of the mesh faces the window (blue turned round).
			if (bPlinth && !bColumn && FMath::Abs(BlockCenter.X) >= 4000.0 && FMath::IsNearlyEqual(ColumnSize.X, 200.0, 1.0)
				&& FMath::IsNearlyEqual(ColumnSize.Y, 300.0, 1.0) && FMath::IsNearlyEqual(ColumnSize.Z, 110.0, 1.0)
				&& ShieldbreakArenaPrivate::KeelShellOn(MapId) && !FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelDepth")))
			{
				UInstancedStaticMeshComponent*& Console = ColumnSets.FindOrAdd(TEXT("KeelShell_BridgeConsole"));
				if (!Console)
				{
					if (UStaticMesh* ConsoleMesh = ShieldbreakArenaPrivate::LoadKeelShell(TEXT("BridgeConsole")))
					{
						Console = MakeSet(ConsoleMesh);
					}
				}
				if (Console)
				{
					// B1's stair curb stands 21.5 cm proud of the flight. 12 cm more, for the mesh only, keeps the lip out of it.
					// With Loop 4 sightlines on, the block itself already stands 110 cm off the stringer so mesh stays centered.
					const bool bNeedCurbNudge = (KeelLayoutFlags & SBKeelBit_B1_Overwatch) && !(KeelLayoutFlags & SBKeelBit_Loop4Sightlines);
					const double Nudge = bNeedCurbNudge ? FMath::Sign(BlockCenter.X) * -12.0 : 0.0;
					Console->AddInstance(FTransform(FRotator(0.f, BlockCenter.X > 0.0 ? 180.f : 0.f, 0.f), FVector(BlockCenter.X + Nudge, BlockCenter.Y, Block.Min.Z)));
					continue;
				}
			}
			// Depth batch 4: the 15 m columns (Breach and Galleries) get a layered tall column (plinth, three lit-seam
			// segments, a swollen knuckle, armour plates, corner ribs, a flared capital on brackets) authored at their exact
			// size; the option B shroud read as a box at that height. Shell materials as authored. Falls back to the shroud
			// when the piece isn't imported (only the sizes in build_keel_depth.TALL_COLUMNS exist).
			if (bColumn && ColumnSize.Z >= 1400.0 && ShieldbreakArenaPrivate::KeelShellOn(MapId) && !FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelDepth")))
			{
				const FString TallPiece = FString::Printf(TEXT("TallColumn_%dx%dx%d"), FMath::RoundToInt(ColumnSize.X), FMath::RoundToInt(ColumnSize.Y), FMath::RoundToInt(ColumnSize.Z));
				UInstancedStaticMeshComponent*& Tall = ColumnSets.FindOrAdd(TEXT("KeelShell_") + TallPiece);
				if (!Tall)
				{
					if (UStaticMesh* TallMesh = ShieldbreakArenaPrivate::LoadKeelShell(*TallPiece))
					{
						Tall = MakeSet(TallMesh);
					}
				}
				if (Tall)
				{
					Tall->AddInstance(FTransform(FRotator::ZeroRotator, FVector(BlockCenter.X, BlockCenter.Y, Block.Min.Z)));
					continue;
				}
				ColumnSets.Remove(TEXT("KeelShell_") + TallPiece);
			}
			// Share existing plinth instances for the pod rims and the command screen.
			FVector Authored = ColumnSize;
			if (bPlinth && ColumnSize.Equals(FVector(200, 100, 100), 1.0)) { Authored = FVector(200, 150, 110); }
			if (bPlinth && ColumnSize.Equals(FVector(100, 300, 100), 1.0)) { Authored = FVector(200, 300, 110); }
			const FString ColumnName = FString(bColumn ? TEXT("SM_SB_Kit_AlienColumn_") : TEXT("SM_SB_Kit_AlienPlinth_")) + FString::Printf(TEXT("%dx%dx%d"), FMath::RoundToInt(Authored.X),
				FMath::RoundToInt(Authored.Y), FMath::RoundToInt(Authored.Z));
			// Keep the catwalk panels separate from the pod rims and other plinths using this mesh.
			const bool bCatwalkCover = (KeelLayoutFlags & SBKeelBit_B5_SkillJumps)
				&& FVector(FMath::Abs(BlockCenter.X), BlockCenter.Y, BlockCenter.Z).Equals(FVector(1100, 3175, 705), 1.0);
			UInstancedStaticMeshComponent*& Set = ColumnSets.FindOrAdd(bCatwalkCover ? ColumnName + TEXT("_Catwalk") : ColumnName);
			if (!Set)
			{
				if (UStaticMesh* ColumnMesh = ShieldbreakArt::Load<UStaticMesh>(*FString::Printf(TEXT("/Game/Shieldbreak/Art/MapKit/%s.%s"), *ColumnName, *ColumnName)))
				{
					Set = MakeSet(ColumnMesh);
					ApplyKitSurfaces(Set, ShieldbreakMapArt::GetLook(MapId), 0.f);
					// The recessed face panels share ShellPlate. Leave the steel trim alone.
					const int32 Panel = bCatwalkCover ? Set->GetMaterialIndex(TEXT("M_ShellPlate")) : INDEX_NONE;
					if (Panel != INDEX_NONE)
					{
						if (UMaterialInstanceDynamic* Finish = Set->CreateDynamicMaterialInstance(Panel))
						{
							Finish->SetScalarParameterValue(TEXT("Roughness"), 0.58f);
						}
					}
				}
			}
			if (Set)
			{
				const FVector Scale(ColumnSize.X / Authored.X, ColumnSize.Y / Authored.Y, ColumnSize.Z / Authored.Z);
				Set->AddInstance(FTransform(FRotator::ZeroRotator, FVector(BlockCenter.X, BlockCenter.Y, Block.Min.Z), Scale));
				continue;
			}
		}
		if ((Dressed(Block) && !bTopOnly) || Block.Min.Z >= CeilingZ - 1.0 || Block.Style == FName(TEXT("glow")))
		{
			continue;
		}
		const FVector Size = Block.Max - Block.Min;
		const FFace Faces[] = {
			{ FVector(1, 0, 0), Block.Max.X, Block.Min.Y, Block.Max.Y, Size.X, false },
			{ FVector(-1, 0, 0), Block.Min.X, Block.Min.Y, Block.Max.Y, Size.X, false },
			{ FVector(0, 1, 0), Block.Max.Y, Block.Min.X, Block.Max.X, Size.Y, true },
			{ FVector(0, -1, 0), Block.Min.Y, Block.Min.X, Block.Max.X, Size.Y, true } };
		const double Z0 = Block.Min.Z, Z1 = FMath::Min<double>(Block.Max.Z, CeilingZ);
		if (Z1 - Z0 >= 20.0 && !bTopOnly && !bLanding)
		{
			for (const FFace& Face : Faces)
			{
				const double Span = Face.A1 - Face.A0, Height = Z1 - Z0;
				const int32 Columns = FMath::Max(1, FMath::RoundToInt(Span / 400.0));
				const int32 Rows = FMath::Max(1, FMath::RoundToInt(Height / 400.0));
				const double Width = Span / Columns, RowHeight = Height / Rows;
				// The yaw that turns the module's +Y (detailed) face to the face normal.
				const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(Face.Normal.Y, Face.Normal.X)) - 90.f;
				const FRotator Turn(0.f, Yaw, 0.f);
				// Keel traversal fix begin
				// The jambs of doors, windows and trench mouths (a wall's 60 cm end with a lintel over the gap beside it) stay bare:
				// panels there stood 28 cm into the opening from each side, past the portal's own steel lining.
				if (bTraversalFix && Span <= 80.0)
				{
					const double Mid = (Face.A0 + Face.A1) * 0.5;
					const FVector Beside = (Face.bAlongX ? FVector(Mid, Face.Plane, Z1 - 10.0) : FVector(Face.Plane, Mid, Z1 - 10.0)) + Face.Normal * 15.0;
					if (InSlice(Beside) && Inside(Beside))
					{
						continue;
					}
				}
				// Columns whose shell bay is left out below. They keep the plain wall, with no brain tank in the freed space.
				TArray<bool, TInlineAllocator<32>> ClearedColumn;
				ClearedColumn.Init(false, Columns);
				// Keel traversal fix end
				// Keel shell: which columns of this face take a whole-height hull bay (their cells then skip the panel
				// dressing below). A column qualifies when the wall stands solid from the floor in front up to the
				// ceiling across the whole bay and a metre past both ends (so a door's surround never meets a bay), the
				// floor in front is one level, the space the skirt, wall and 3.6 m haunch fill is open, and the face is
				// not one of the window walls (their views out stay as they are).
				TArray<bool, TInlineAllocator<32>> ShellColumn;
				ShellColumn.Init(false, Columns);
				if (ShellBays && Block.Max.Z >= CeilingZ - 5.0 && Span >= 800.0)
				{
					const FVector N = Face.Normal;
					const FRotator ShellTurn(0.f, FMath::RadiansToDegrees(FMath::Atan2(N.Y, N.X)), 0.f);   // local +X into the room
					auto FacePoint = [&Face](double Along, double Z)
					{
						return Face.bAlongX ? FVector(Along, Face.Plane, Z) : FVector(Face.Plane, Along, Z);
					};
					// The floor in front at an along-wall position: the highest top under the ceiling 30 cm out.
					auto FloorAt = [this, &FacePoint, &N, CeilingZ](double Along)
					{
						const FVector P = FacePoint(Along, 0.0) + N * 30.0;
						double Top = -1.0e9;
						for (const FShieldbreakMapBlock& Other : Layout.Blocks)
						{
							if (P.X > Other.Min.X && P.X < Other.Max.X && P.Y > Other.Min.Y && P.Y < Other.Max.Y && Other.Max.Z <= CeilingZ - 300.0)
							{
								Top = FMath::Max<double>(Top, Other.Max.Z);
							}
						}
						return Top;
					};
					TArray<double, TInlineAllocator<32>> Bases;
					Bases.Init(0.0, Columns);
					for (int32 Column = 0; Column < Columns; ++Column)
					{
						const double L = Face.A0 + Column * Width, R = L + Width, C = (L + R) * 0.5;
						const double Base = FloorAt(C);
						const FVector Mid = FacePoint(C, Base);
						const bool bWindowWall = (FMath::Abs(Mid.Y) > Half.Y - 200.0 && FMath::Abs(Mid.X) < 3400.0)
							|| (FMath::Abs(Mid.X) > Half.X - 200.0 && FMath::Abs(Mid.Y) < 1800.0)
							|| (FMath::Abs(FMath::Abs(Mid.X) - 3900.0) < 100.0 && FMath::Abs(Mid.Y) < 1100.0);
						bool bOk = Base > -1.0e8 && CeilingZ - Base >= 500.0 && !bWindowWall && InSlice(Mid)
							&& FMath::IsNearlyEqual(FloorAt(L + 25.0), Base, 1.0) && FMath::IsNearlyEqual(FloorAt(R - 25.0), Base, 1.0);
						for (double Z = Base + 40.0; bOk && Z < CeilingZ - 20.0; Z += 90.0)
						{
							for (const double A : { L + 25.0, C, R - 25.0 })
							{
								bOk = bOk && Inside(FacePoint(A, Z) - N * 5.0) && !Inside(FacePoint(A, Z) + N * 15.0)
									&& !Inside(FacePoint(A, Z) + N * 60.0);
							}
							for (const double A : { L - 90.0, R + 90.0 })
							{
								bOk = bOk && Inside(FacePoint(A, Z) - N * 5.0);
							}
						}
						for (const double D : { 120.0, 240.0, 360.0 })
						{
							for (const double Dz : { 60.0, 200.0 })
							{
								for (const double A : { L + 25.0, C, R - 25.0 })
								{
									bOk = bOk && !Inside(FacePoint(A, CeilingZ - Dz) + N * D);
								}
							}
						}
						// Keel traversal fix begin
						if (bTraversalFix && bOk)
						{
							// A flight along the wall: the bay's skirt and its ribs would stand on the treads (the Breach catwalk stairs).
							FBox Foot(ForceInit);
							Foot += FacePoint(L - 40.0, Base);
							Foot += FacePoint(R + 40.0, CeilingZ) + N * 130.0;
							bool bClear = !ShieldbreakArenaPrivate::MeetsFlight(Layout, Foot);
							// A doorway in the wall that meets this one at the bay's end: the end rib would stand in its exit (the
							// bridges' side doors). That wall shows as solid close in, open 120 cm out, and solid again over the door.
							for (const double A : { L - 50.0, R + 50.0 })
							{
								bClear = bClear && !(Inside(FacePoint(A, Base + 100.0) + N * 30.0) && !Inside(FacePoint(A, Base + 100.0) + N * 120.0)
									&& Inside(FacePoint(A, CeilingZ - 50.0) + N * 120.0));
							}
							if (!bClear)
							{
								bOk = false;
								ClearedColumn[Column] = true;
								// Keep the space reserved under the ceiling, so no ceiling rib or coffer is added there.
								FBox Kept(ForceInit);
								Kept += FacePoint(L, CeilingZ - 450.0);
								Kept += FacePoint(R, CeilingZ + 10.0) + N * 380.0;
								ShellReach.Add(Kept);
							}
						}
						// Keel traversal fix end
						ShellColumn[Column] = bOk;
						Bases[Column] = Base;
					}
					for (int32 Column = 0; Column < Columns; ++Column)
					{
						if (!ShellColumn[Column])
						{
							continue;
						}
						const double L = Face.A0 + Column * Width, R = L + Width, C = (L + R) * 0.5, Base = Bases[Column];
						// The kit is authored for a 760 cm room; Keel's are 800 to 1500, so the bay stretches up (the haunch
						// still meets the ceiling). Along the wall it fills the column exactly.
						const double ZScale = FMath::Clamp((CeilingZ - Base) / 760.0, 0.6, 2.4);
						const FVector Back = -N * ShellSetback;
						const int32 Pick = (Column * 7 + FMath::Abs(FMath::FloorToInt32(Face.Plane / 100.0)) * 3) % 5;
						UInstancedStaticMeshComponent* BaySet = Pick == 2 && ShellVents ? ShellVents
							: Pick == 4 && ShellMachines ? ShellMachines : ShellBays;
						BaySet->AddInstance(FTransform(ShellTurn, FacePoint(C, Base) + Back, FVector(1.0, Width / 400.0, ZScale)));
						if (ShellRibs)
						{
							// A rib on every joint (the left one of each bay), and one closing the end of each run.
							ShellRibs->AddInstance(FTransform(ShellTurn, FacePoint(L, Base) + Back, FVector(1.0, 1.0, ZScale)));
							if (Column + 1 >= Columns || !ShellColumn[Column + 1] || !FMath::IsNearlyEqual(Bases[Column + 1], Base, 1.0))
							{
								ShellRibs->AddInstance(FTransform(ShellTurn, FacePoint(R, Base) + Back, FVector(1.0, 1.0, ZScale)));
							}
						}
						FBox Reach(ForceInit);
						Reach += FacePoint(L, CeilingZ - 450.0);
						Reach += FacePoint(R, CeilingZ + 10.0) + N * 380.0;
						ShellReach.Add(Reach);
					}
				}
				for (int32 Column = 0; Column < Columns; ++Column)
				{
					if (ShellColumn[Column])
					{
						continue;   // the shell bay covers this column
					}
					const double Along = Face.A0 + (Column + 0.5) * Width;
					// B1: the edge strip and panel stop where the overwatch's top landing carries the floor on.
					FVector2D Open(Along - Width * 0.5, Along + Width * 0.5);
					if (bAlienSlice && (KeelLayoutFlags & SBKeelBit_B1_Overwatch))
					{
						Open = ShieldbreakArenaPrivate::OverwatchFreeSpan(Layout, Face.bAlongX, Face.Plane, Block.Max.Z, Open.X, Open.Y);
					}
					const double OpenMid = (Open.X + Open.Y) * 0.5, OpenWidth = Open.Y - Open.X;
					for (int32 Row = 0; Row < Rows; ++Row)
					{
						const double MidZ = Z0 + (Row + 0.5) * RowHeight;
						const FVector OnFace = Face.bAlongX ? FVector(Along, Face.Plane, MidZ) : FVector(Face.Plane, Along, MidZ);
						const FVector Probe = OnFace + Face.Normal * 15.0;
						if (Inside(Probe) || FMath::Abs(Probe.X) > Half.X || FMath::Abs(Probe.Y) > Half.Y)
						{
							continue;   // covered by a neighbour, or the outside of the hull
						}
						if (InSlice(OnFace))
						{
							// A smooth mauve skin over this cell (the cube is 100 cm), 1 cm proud of the face.
							const FRotator Skin(0.f, Yaw, 0.f);
							const FVector CellBase(Face.bAlongX ? OpenMid : OnFace.X, Face.bAlongX ? OnFace.Y : OpenMid, Z0 + Row * RowHeight);
							const bool bGlyphCell = Row == 0 && RowHeight > 250.0 && (Column % 3) == 1;
							// Light seams: a thin violet slit glowing in the gap between two panels, every fourth column, floor to
							// ceiling (Midship's vertical light lines). -SBNoKeelLightSeams turns them off.
							// Vertical light seams every fourth cell: off since the 2026-12-07 light-language pass (they read as
							// random slabs). -SBKeelLightSeams brings them back.
							if (Underglow && Column % 4 == 3 && Column + 1 < Columns && FParse::Param(FCommandLine::Get(), TEXT("SBKeelLightSeams")))
							{
								const FVector AlongDir = Face.bAlongX ? FVector(1.0, 0.0, 0.0) : FVector(0.0, 1.0, 0.0);
								Underglow->AddInstance(FTransform(Skin, FVector(OnFace.X, OnFace.Y, Z0 + (Row + 0.5) * RowHeight)
									+ AlongDir * (Width * 0.5) + Face.Normal * 9.0, FVector(0.04, 0.02, RowHeight * 0.86 / 100.0)));
							}
							// (Not over the 01 / 02 bridge stencils, which sit high on the window walls at x = +-3870, y = 0.)
							// Keel traversal fix begin
							// No tank in a cleared column, nor where it would stand in a flight (125 cm deep, up to 310 x 240 cm): one hung at
							// head height over the +X Galleries walkway stairs, two were half buried in the overwatch stairs.
							bool bTankRoom = !ClearedColumn[Column];
							if (bTraversalFix && bTankRoom && Row == 1 && (Column % 5) == 2)
							{
								const FVector AlongWall = Face.bAlongX ? FVector(155.0, 0.0, 0.0) : FVector(0.0, 155.0, 0.0);
								FBox Tank(ForceInit);
								Tank += OnFace - AlongWall - FVector(0.0, 0.0, 120.0);
								Tank += OnFace + AlongWall + FVector(0.0, 0.0, 120.0) + Face.Normal * 125.0;
								bTankRoom = !ShieldbreakArenaPrivate::MeetsFlight(Layout, Tank);
							}
							// Keel traversal fix end
							if (Circuits && bTankRoom && Row == 1 && Rows >= 2 && RowHeight > 250.0 && (Column % 5) == 2
								&& !(FMath::Abs(FMath::Abs(OnFace.X) - 3870.0) < 150.0 && FMath::Abs(OnFace.Y) < 600.0))
							{
								const FVector PanelCenter = FVector(OnFace.X, OnFace.Y, Z0 + (Row + 0.5) * RowHeight);
								const bool bWarmCell = (Column / 5 + Row + Rows) % 3 == 0;
								const bool bWarm = bWarmCell && CircuitsWarm;
								if (bWarmCell && !bWarm)
								{
									// amber panel switched off: plain wall
								}
								else if (!bWarm && BrainTanks)
								{
									// The tank (270 x 210 cm, its pivot the centre of its back, local +X out of the wall) sits on the
									// panel's face, scaled uniformly to the teal panel's footprint.
									const double TankScale = FMath::Clamp(FMath::Min(Width * 0.78 / 270.0, RowHeight * 0.7 / 210.0), 0.5, 1.3);
									const FRotator Out(0.f, FMath::RadiansToDegrees(FMath::Atan2(Face.Normal.Y, Face.Normal.X)), 0.f);
									const FTransform Tank(Out, PanelCenter + Face.Normal * 27.0, FVector(TankScale));
									BrainTanks->AddInstance(Tank);
									BrainTankGlass->AddInstance(Tank);
									BrainTankLights.Add(Tank.TransformPosition(FVector(52.0, 0.0, 55.0)));
								}
								else
								{
									(bWarm ? CircuitsWarm : Circuits)->AddInstance(FTransform(Skin, PanelCenter + Face.Normal * 28.0,
										FVector(Width * 0.78 / 100.0, 0.02, RowHeight * 0.7 / 100.0)));
								}
							}
							// Ledges (option B): the ramps' faceted fascia and curb along every walkable top edge that drops a
							// metre or more (decks, overwatches, the catwalk). -SBNoKeelLedges turns it off.
							if (Row == Rows - 1 && Block.Max.Z < CeilingZ - 100.0 && Block.Max.Z - Block.Min.Z >= 100.0
								&& !FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelLedges")))
							{
								// Both the shell strip and the fallback 9 cm curb must stop at landings and ramp ends.
								const bool bFloorGoesOn = bDoorLandings && ShieldbreakArenaPrivate::OnFlankLanding(Layout,
									FVector(OnFace.X, OnFace.Y, Block.Max.Z - 5.0) + Face.Normal * 15.0);
								if (!ShellEdges && !LedgeEdges)
								{
									if (UStaticMesh* EdgeMesh = ShieldbreakArt::Load<UStaticMesh>(TEXT("/Game/Shieldbreak/Art/MapKit/SM_SB_Kit_AlienRampEdge.SM_SB_Kit_AlienRampEdge")))
									{
										LedgeEdges = MakeSet(EdgeMesh);
										ApplyKitSurfaces(LedgeEdges, ShieldbreakMapArt::GetLook(MapId), 0.f);
									}
								}
								if (!bFloorGoesOn && !Inside(FVector(OnFace.X, OnFace.Y, Block.Max.Z + 20.0) + Face.Normal * 40.0))
								{
									TArray<FVector2D, TInlineAllocator<4>> Parts;
									if (bTraversalFix)
									{
										Parts = ShieldbreakArenaPrivate::RampFreeEdge(Layout, Face.bAlongX, Face.Plane, Block.Max.Z, Open.X, Open.Y);
									}
									else
									{
										Parts.Add(Open);
									}
									for (const FVector2D& Part : Parts)
									{
										const double At = (Part.X + Part.Y) * 0.5;
										const FVector Edge = Face.bAlongX ? FVector(At, Face.Plane, Block.Max.Z) : FVector(Face.Plane, At, Block.Max.Z);
										if (ShellEdges)
										{
											// The shell strip faces out along local -X, the fallback curb along +Y.
											const float Out = FMath::RadiansToDegrees(FMath::Atan2(Face.Normal.Y, Face.Normal.X)) + 180.f;
											ShellEdges->AddInstance(FTransform(FRotator(0.f, Out, 0.f), Edge, FVector(1.0, (Part.Y - Part.X) / 400.0, 1.0)));
										}
										else if (LedgeEdges)
										{
											LedgeEdges->AddInstance(FTransform(Skin, Edge + Face.Normal, FVector((Part.Y - Part.X) / 100.0, 1.0, 1.0)));
										}
									}
								}
							}
							// The vault (option B, Midship's trapezoid hull section): on every long full-height wall, the top 5 m
							// lean 1.5 m into the room as heavy hull plates, well above any jump. Not over the windows (the Breach's
							// north hull, the bridges' end walls and window walls) or the 01 / 02 stencils. -SBNoKeelVault.
							const double VaultFoot = CeilingZ - 500.0;
							const bool bWindowWall = (FMath::Abs(OnFace.Y) > Half.Y - 200.0 && FMath::Abs(OnFace.X) < 3400.0)
								|| (FMath::Abs(OnFace.X) > Half.X - 200.0 && FMath::Abs(OnFace.Y) < 1800.0)
								|| (FMath::Abs(FMath::Abs(OnFace.X) - 3900.0) < 100.0 && FMath::Abs(OnFace.Y) < 1100.0);
							const bool bVaultFace = Block.Max.Z >= CeilingZ - 5.0 && Span >= 1200.0 && !bWindowWall
								&& !FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelVault"));
							// Cells wholly behind the vault are hidden: no panel there (it cost frame time for nothing).
							const bool bUnderVault = bVaultFace && Z0 + Row * RowHeight >= VaultFoot - 1.0;
							if (bVaultFace && Z0 + Row * RowHeight <= VaultFoot + 1.0 && Z0 + (Row + 1) * RowHeight > VaultFoot)
							{
								if (!VaultPlates)
								{
									if (UStaticMesh* VaultMesh = ShieldbreakArt::Load<UStaticMesh>(TEXT("/Game/Shieldbreak/Art/MapKit/SM_SB_Kit_AlienVaultPlate.SM_SB_Kit_AlienVaultPlate")))
									{
										VaultPlates = MakeSet(VaultMesh);
										ApplyKitSurfaces(VaultPlates, ShieldbreakMapArt::GetLook(MapId), 0.f);									}
								}
								if (VaultPlates)
								{
									VaultPlates->AddInstance(FTransform(Skin, FVector(OnFace.X, OnFace.Y, VaultFoot) + Face.Normal * 26.0, FVector(Width / 400.0, 1.0, 1.0)));
								}
							}
							if (Coves && Row == Rows - 1 && Block.Max.Z >= CeilingZ - 5.0 && RowHeight > 200.0)
							{
								Coves->AddInstance(FTransform(Skin, FVector(OnFace.X, OnFace.Y, CeilingZ - 1.0) + Face.Normal * 1.0,
									FVector(Width / 400.0, 1.0, 1.0)));
							}
							const int32 Variant = bGlyphCell ? 0 : (Column * 7 + Row * 3 + FMath::Abs(FMath::FloorToInt32(Face.Plane / 100.0))) % 5;
							UInstancedStaticMeshComponent* PanelSet = Variant == 4 && PanelsC ? PanelsC : (Variant == 2 || Variant == 3) && PanelsB ? PanelsB : Panels;
							if (PanelsD && !bGlyphCell)
							{
								const int32 Mix = (Column * 7 + Row * 3 + FMath::Abs(FMath::FloorToInt32(Face.Plane / 100.0))) % 10;
								PanelSet = Mix < 6 ? PanelsD : Mix < 8 ? Panels : Mix == 8 && PanelsB ? PanelsB : PanelsC ? PanelsC : Panels;
							}
							if (bUnderVault)
							{
								// hidden behind the vault plate
							}
							else if (PanelSet)
							{
								// The variants are deeper (30 and 39 cm); squash them to panel A's 27 cm so none pokes through the
								// space windows set into the wall.
								const double Depth = PanelSet == PanelsC ? 27.0 / 39.0 : PanelSet == PanelsB ? 27.0 / 30.0 : 1.0;
								PanelSet->AddInstance(FTransform(Skin, CellBase + Face.Normal * 1.0, FVector(OpenWidth / 400.0, Depth, RowHeight / 400.0)));
							}
							else
							{
								SkinWalls->AddInstance(FTransform(Skin, CellBase + FVector(0.0, 0.0, RowHeight * 0.5) + Face.Normal * 1.5, FVector(OpenWidth / 100.0, 0.02, RowHeight / 100.0)));
							}
							if (Glyphs && Row == 0 && RowHeight > 250.0 && (Column % 3) == 1)
							{
								Glyphs->AddInstance(FTransform(Skin, FVector(OnFace.X, OnFace.Y, Z0 + RowHeight * 0.55) + Face.Normal * 28.0,
									FVector(Width * 0.42 / 100.0, 0.02, RowHeight * 0.6 / 100.0)));
							}
							if (Row == 0)
							{
								// A leaning dark skirting slab along the foot of the wall (tilted 22 degrees out, 25 cm at the
								// floor), the angled lower walls of the reference; the glow strip runs along its top edge.
								const FVector Out = Face.Normal;
								const FRotator Lean = FRotator(0.f, Yaw, 0.f);
								const FQuat Tilt = FQuat(Lean.RotateVector(FVector(1.0, 0.0, 0.0)), FMath::DegreesToRadians(22.0));
								// Keel traversal fix begin
								// The slab stands 118 cm whatever the face's height. On the thin walkway decks that makes it a 78 cm parapet,
								// which also crossed the top of the stairs there; on the bridge windows' sill it floated 8 cm over the top.
								if (bTraversalFix && Z0 + 118.0 > Block.Max.Z
									&& (Block.Max.Z - Block.Min.Z >= 100.0 || ShieldbreakArenaPrivate::RampFreeEdge(Layout, Face.bAlongX, Face.Plane,
										Block.Max.Z, Along - Width * 0.5, Along + Width * 0.5).Num() == 0))
								{
									continue;
								}
								// Keel traversal fix end
								SkinDecks->AddInstance(FTransform(Tilt * Lean.Quaternion(), FVector(OnFace.X, OnFace.Y, Z0 + 60.0) + Out * 14.0,
									FVector(Width / 100.0, 0.06, 1.25)));
								Underglow->AddInstance(FTransform(Skin, FVector(OnFace.X, OnFace.Y, Z0 + 118.0) + Face.Normal * 4.0,
									FVector(Width / 100.0, 0.03, 0.03)));
							}
							continue;
						}
						Hash = Hash * 31u + static_cast<uint32>(Column * 7 + Row * 13 + FMath::Abs(static_cast<int32>(Along)));
						const int32 Pick = static_cast<int32>(Hash % static_cast<uint32>(Walls.Num()));
						const FBox Bounds = Walls[Pick]->GetBoundingBox();
						const double Front = Bounds.Max.Y - 10.0, Depth = Front - Bounds.Min.Y;
						const double DepthScale = FMath::Clamp(Face.Thickness * 0.5 / Depth, 0.1, 1.0);
						const FVector Scale(Width / Bounds.GetSize().X, DepthScale, RowHeight / Bounds.GetSize().Z);
						// Place the pivot so the module's front plane sits 1 cm proud of the face, centred on the column.
						const FVector OnBase = Face.bAlongX ? FVector(Along, Face.Plane, Z0 + Row * RowHeight) : FVector(Face.Plane, Along, Z0 + Row * RowHeight);
						const FVector Base = OnBase + Face.Normal * (1.0 - Front * DepthScale)
							- Turn.RotateVector(FVector(Bounds.GetCenter().X * Scale.X, 0.0, Bounds.Min.Z * Scale.Z));
						WallSets[Pick]->AddInstance(FTransform(Turn, Base, Scale));
						++WallCount;
					}
				}
			}
		}
		// The walkable top, tile by tile where nothing stands on it.
		if (Block.Max.Z < CeilingZ - 100.0)
		{
			const int32 CountX = FMath::Max(1, FMath::RoundToInt(Size.X / 300.0)), CountY = FMath::Max(1, FMath::RoundToInt(Size.Y / 300.0));
			const double StepX = Size.X / CountX, StepY = Size.Y / CountY;
			for (int32 IX = 0; IX < CountX; ++IX)
			{
				for (int32 IY = 0; IY < CountY; ++IY)
				{
					const FVector Top(Block.Min.X + (IX + 0.5) * StepX, Block.Min.Y + (IY + 0.5) * StepY, Block.Max.Z);
					if (Inside(Top + FVector(0.0, 0.0, 30.0)))
					{
						continue;
					}
					if (InSlice(Top))
					{
						if (ShellFloors)
						{
							// Keel shell deck: four rounded plates with tread strips per tile, top 1.4 cm over the collision.
							ShellFloors->AddInstance(FTransform(FRotator::ZeroRotator, Top + FVector(0.0, 0.0, 0.6), FVector(StepX / 400.0, StepY / 400.0, 1.0)));
						}
						else if (Decks)
						{
							// The tile's base sits 2 cm under its pivot: lift it clear of the block top (plates end 3.6 cm up).
							UInstancedStaticMeshComponent* Tiles = DecksPlain && (IX * 7 + IY * 3) % 3 != 0 ? DecksPlain : Decks;
							Tiles->AddInstance(FTransform(FRotator::ZeroRotator, Top + FVector(0.0, 0.0, 2.1), FVector(StepX / 300.0, StepY / 300.0, 1.0)));
						}
						else
						{
							SkinDecks->AddInstance(FTransform(FRotator::ZeroRotator, Top + FVector(0.0, 0.0, 0.5), FVector(StepX / 100.0, StepY / 100.0, 0.01)));
						}
						continue;
					}
					const int32 Pick = (IX * 3 + IY * 5) % Floors.Num();
					const FBox Bounds = Floors[Pick]->GetBoundingBox();
					FloorSets[Pick]->AddInstance(FTransform(FRotator::ZeroRotator, Top - FVector(0.0, 0.0, Bounds.Max.Z - 0.6),
						FVector(StepX / Bounds.GetSize().X, StepY / Bounds.GetSize().Y, 1.0)));
					++FloorCount;
				}
			}
		}
	}
	// Corner posts: the pack's convex corner piece, thinned to 30 cm, on every vertical block edge where both faces
	// show, so the wall modules meet at a capped corner instead of a raw seam.
	if (UStaticMesh* CornerMesh = Load(TEXT("SRTUCTURE/WALL/SM_WALL_03_CORNER_CONVEX")))
	{
		auto* Corners = MakeSet(CornerMesh);
		const FBox CornerBounds = CornerMesh->GetBoundingBox();
		int32 CornerCount = 0;
		for (const FShieldbreakMapBlock& Block : Layout.Blocks)
		{
			const double Z0 = Block.Min.Z, Z1 = FMath::Min<double>(Block.Max.Z, CeilingZ);
			if (Dressed(Block) || Z1 - Z0 < 150.0 || Block.Style == FName(TEXT("glow")) || InSlice((Block.Min + Block.Max) * 0.5f))
			{
				continue;
			}
			for (int32 Corner = 0; Corner < 4; ++Corner)
			{
				const double SX = (Corner & 1) ? 1.0 : -1.0, SY = (Corner & 2) ? 1.0 : -1.0;
				const FVector Edge(SX > 0 ? Block.Max.X : Block.Min.X, SY > 0 ? Block.Max.Y : Block.Min.Y, (Z0 + Z1) * 0.5);
				if (Inside(Edge + FVector(SX * 15.0, 0.0, 0.0)) || Inside(Edge + FVector(0.0, SY * 15.0, 0.0))
					|| Inside(Edge + FVector(SX * 15.0, SY * 15.0, 0.0)) || FMath::Abs(Edge.X) >= Half.X - 1.0 || FMath::Abs(Edge.Y) >= Half.Y - 1.0)
				{
					continue;
				}
				// The piece spans +X/+Y from its pivot: mirror it into this corner's quadrant with the scale signs.
				const FVector Scale(SX * 0.3, SY * 0.3, (Z1 - Z0) / CornerBounds.GetSize().Z);
				const FVector Pivot(Edge.X - SX * 18.0, Edge.Y - SY * 18.0, Z0);
				Corners->AddInstance(FTransform(FRotator::ZeroRotator, Pivot, Scale));
				++CornerCount;
			}
		}
		Corners->RegisterComponent();
		AddInstanceComponent(Corners);
		UE_LOG(LogShieldbreak, Log, TEXT("Keel pack grid: %d corner posts."), CornerCount);
	}
	UStaticMesh* StairMesh = FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelStairs")) ? nullptr : Load(TEXT("PROP/STAIRS/SM_STAIRS_01"));
	// Option B: the alien ship's flights use a hand-modelled chamfered tread instead of the pack's step piece
	// (-SBKeelPackStairs keeps the pack's).
	bool bAlienSteps = false;
	if (StairMesh && bAlienSlice && !FParse::Param(FCommandLine::Get(), TEXT("SBKeelPackStairs")))
	{
		if (UStaticMesh* StepMesh = ShieldbreakArt::Load<UStaticMesh>(TEXT("/Game/Shieldbreak/Art/MapKit/SM_SB_Kit_AlienStep.SM_SB_Kit_AlienStep")))
		{
			StairMesh = StepMesh;
			bAlienSteps = true;
		}
	}
	UInstancedStaticMeshComponent* Stairs = StairMesh ? MakeSet(StairMesh) : nullptr;
	if (Stairs && bAlienSteps)
	{
		ApplyKitSurfaces(Stairs, ShieldbreakMapArt::GetLook(MapId), 0.f);
	}
	else if (Stairs && bAlienSlice)
	{
		// The step treads in the alien hull's dark mauve.
		if (UMaterialInterface* Dark = ShieldbreakArt::Load<UMaterialInterface>(TEXT("/Game/Shieldbreak/Art/Keel/MI_SB_KeelMauveDark.MI_SB_KeelMauveDark")))
		{
			for (int32 Slot = 0; Slot < Stairs->GetNumMaterials(); ++Slot) { Stairs->SetMaterial(Slot, Dark); }
		}
	}
	int32 StairCount = 0;
	// Option B (2026-11-21): a faceted hull fascia with a low curb lines both sides of every ramp in the alien ship
	// (SM_SB_Kit_AlienRampEdge). -SBNoKeelRampEdges turns it off.
	UInstancedStaticMeshComponent* RampEdges = nullptr;
	if (bAlienSlice && !FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelRampEdges")))
	{
		if (UStaticMesh* EdgeMesh = ShieldbreakArt::Load<UStaticMesh>(TEXT("/Game/Shieldbreak/Art/MapKit/SM_SB_Kit_AlienRampEdge.SM_SB_Kit_AlienRampEdge")))
		{
			RampEdges = MakeSet(EdgeMesh);
			ApplyKitSurfaces(RampEdges, ShieldbreakMapArt::GetLook(MapId), 0.f);
			if (bRefineSurfaces)
			{
				// One stretched fascia per side. The existing world panel projects two chamfered plates per
				// tile, keeping an 80 cm pitch on every run. The narrow band follows the slope continuously.
				const int32 Face = RampEdges->GetMaterialIndex(TEXT("M_AlienHull"));
				const int32 Band = RampEdges->GetMaterialIndex(TEXT("M_AlienDark"));
				UMaterialInterface* Panel = SurfaceMaterials.FindRef(TEXT("Panel"));
				if (Face != INDEX_NONE && Panel)
				{
					if (UMaterialInstanceDynamic* MID = RampEdges->CreateDynamicMaterialInstance(Face, Panel))
					{
						MID->SetVectorParameterValue(TEXT("Tint"), FLinearColor(0.095f, 0.10f, 0.12f));
						MID->SetScalarParameterValue(TEXT("TileSize"), 160.f);
						MID->SetScalarParameterValue(TEXT("DetailStrength"), 0.85f);
						MID->SetScalarParameterValue(TEXT("Metallic"), 0.72f);
						MID->SetScalarParameterValue(TEXT("Roughness"), 0.44f);
					}
				}
				if (Band != INDEX_NONE)
				{
					if (UMaterialInstanceDynamic* MID = RampEdges->CreateDynamicMaterialInstance(Band))
					{
						MID->SetVectorParameterValue(TEXT("BaseColor"), FLinearColor(0.055f, 0.024f, 0.095f));
						MID->SetScalarParameterValue(TEXT("RoughnessMin"), 0.42f);
					}
				}
			}
		}
	}
	// Keel door landings: the same curb along both open sides, from the wall to 4 cm past the edge, where the stairs' tilted
	// curb takes over.
	if (RampEdges && bDoorLandings)
	{
		for (const FShieldbreakMapBlock& Block : Layout.Blocks)
		{
			const FVector Middle = (Block.Min + Block.Max) * 0.5;
			if (!ShieldbreakArenaPrivate::IsFlankLanding(Block) || !InSlice(Middle))
			{
				continue;
			}
			const double Side = Middle.Y > 0.0 ? 1.0 : -1.0;
			if (KeelLayoutFlags & SBKeelBit_B2_FlankBalcony)
			{
				// Stairs now leave the inboard end. Wrap only the two exposed edges.
				const double X = FMath::Sign(Middle.X);
				RampEdges->AddInstance(FTransform(FRotator(0.f, Side > 0 ? 0.f : 180.f, 0.f),
					FVector(Middle.X, Side * 2330, Block.Max.Z), FVector(8, 1, 1)));
				RampEdges->AddInstance(FTransform(FRotator(0.f, X > 0 ? -90.f : 90.f, 0.f),
					FVector(X * 2800, Middle.Y, Block.Max.Z), FVector(3, 1, 1)));
				continue;
			}
			const FVector Scale((Block.Max.Y - Block.Min.Y + 4.0) / 100.0, 1.0, 1.0);
			// The mesh runs along its X with its outer face on +Y: at yaw 90 that faces -X, at yaw -90 +X.
			RampEdges->AddInstance(FTransform(FRotator(0.f, 90.f, 0.f), FVector(Block.Min.X, Middle.Y + Side * 2.0, Block.Max.Z), Scale));
			RampEdges->AddInstance(FTransform(FRotator(0.f, -90.f, 0.f), FVector(Block.Max.X, Middle.Y + Side * 2.0, Block.Max.Z), Scale));
		}
	}
	// Ramps: floor tiles laid along the slope, flush with the walking surface.
	for (const FShieldbreakMapRamp& Ramp : Layout.Ramps)
	{
		const FVector Run = Ramp.End - Ramp.Start;
		const double Length = Run.Size();
		if (Length < 50.0)
		{
			continue;
		}
		if (RampEdges && InSlice((Ramp.Start + Ramp.End) * 0.5))
		{
			const FQuat Along = Run.Rotation().Quaternion();
			const FVector Middle = (Ramp.Start + Ramp.End) * 0.5;
			const FVector Side = Along.RotateVector(FVector(0.0, Ramp.Width * 0.5, 0.0));
			RampEdges->AddInstance(FTransform(Along, Middle + Side, FVector(Length / 100.0, 1.0, 1.0)));
			RampEdges->AddInstance(FTransform(Along * FQuat(FVector::UpVector, PI), Middle - Side, FVector(Length / 100.0, 1.0, 1.0)));
			// Cap the 9 cm curb on the exposed (+Y) side of both Breach flights with the existing pearl strip.
			if (ColumnSeam && (KeelLayoutFlags & SBKeelBit_B2_FlankBalcony)
				&& Ramp.Start.Y > 0 && Ramp.Start.GetAbs().Equals(FVector(2000, 2180, 350), 1.0))
			{
				const FVector Cap = Middle + FVector(0, Ramp.Width * 0.5 + 2.0, 0) + Along.RotateVector(FVector(0, 0, 10));
				Underglow->AddInstance(FTransform(Along, Cap, FVector(Length / 100.0, 0.10, 0.025)));
			}
		}
		// Sloped walkways (the "ramp" style, steeper than 8 degrees) become flights of the pack's step piece: one tread
		// every 15 cm of rise, each touching the collision slope at its back edge, so the walking surface stays the
		// smooth ramp (bots, sliding and movement unchanged) and the eye sees stairs. -SBNoKeelStairs keeps tiles.
		const double Rise = Ramp.End.Z - Ramp.Start.Z, Flat = FVector2D(Run.X, Run.Y).Size();
		if (StairMesh && Ramp.Style == FName(TEXT("ramp")) && Flat > 1.0 && FMath::Abs(Rise) / Flat > FMath::Tan(FMath::DegreesToRadians(8.0)))
		{
			const bool bUp = Rise > 0.0;
			const FVector Low = bUp ? Ramp.Start : Ramp.End, High = bUp ? Ramp.End : Ramp.Start;
			const FVector Climb = High - Low;
			const FVector2D Dir = FVector2D(Climb.X, Climb.Y).GetSafeNormal();
			const int32 Steps = FMath::Max(2, FMath::CeilToInt(FMath::Abs(Rise) / 15.0));
			const double Tread = Flat / Steps, Riser = FMath::Abs(Rise) / Steps;
			const FBox StepBounds = StairMesh->GetBoundingBox();
			const FRotator Across(0.f, FMath::RadiansToDegrees(FMath::Atan2(Dir.Y, Dir.X)) + 90.f, 0.f);
			const FVector Scale(Ramp.Width / StepBounds.GetSize().X, Tread / StepBounds.GetSize().Y, Riser / StepBounds.GetSize().Z);
			for (int32 Step = 0; Step < Steps; ++Step)
			{
				const double Mid = (Step + 0.5) * Tread;
				const double TopZ = Low.Z + (Step + 1) * Riser + 0.5;
				const FVector At(Low.X + Dir.X * Mid, Low.Y + Dir.Y * Mid, TopZ - StepBounds.Max.Z * Scale.Z);
				Stairs->AddInstance(FTransform(Across, At - Across.RotateVector(FVector(StepBounds.GetCenter().X * Scale.X,
					StepBounds.GetCenter().Y * Scale.Y, 0.0)), Scale));
				++StairCount;
			}
			continue;
		}
		const FRotator Turn = Run.Rotation();
		const int32 Count = FMath::Max(1, FMath::RoundToInt(Length / 300.0));
		const int32 Across = FMath::Max(1, FMath::RoundToInt(Ramp.Width / 300.0));
		for (int32 Index = 0; Index < Count; ++Index)
		{
			for (int32 Lane = 0; Lane < Across; ++Lane)
			{
				const int32 Pick = Index % Floors.Num();
				const FBox Bounds = Floors[Pick]->GetBoundingBox();
				const FVector Center = Ramp.Start + Run * ((Index + 0.5) / Count)
					+ Turn.RotateVector(FVector(0.0, (Lane + 0.5) * Ramp.Width / Across - Ramp.Width * 0.5, 0.0));
				if (Decks && InSlice(Center))
				{
					// The alien deck tile on ramp tops too (the pack's pale floor panels clashed on the crane arms).
					(DecksPlain ? DecksPlain : Decks)->AddInstance(FTransform(Turn, Center + Turn.RotateVector(FVector(0.0, 0.0, 2.1)),
						FVector(Length / Count / 300.0, Ramp.Width / Across / 300.0, 1.0)));
					continue;
				}
				const FVector Down = Turn.RotateVector(FVector(0.0, 0.0, 0.8 - Bounds.Max.Z));
				FloorSets[Pick]->AddInstance(FTransform(Turn, Center + Down,
					FVector(Length / Count / Bounds.GetSize().X, Ramp.Width / Across / Bounds.GetSize().Y, 1.0)));
				++FloorCount;
			}
		}
	}
	// Wall colour (2026-11-16, Vincent: "wish the walls weren't a full gray"): each of the four wall modules takes its
	// own two-tone scheme on Keel's scanned hull materials: the main panels a deep alien tint (violet, teal, plum or
	// midnight), the big insets another of those tints, and the frames dark teal-steel. The pack's decal
	// sheets stay. -SBKeelGrayWalls keeps the pack's own grey metals.
	if (!FParse::Param(FCommandLine::Get(), TEXT("SBKeelGrayWalls")))
	{
		UMaterialInterface* Plate = ShieldbreakArt::Load<UMaterialInterface>(TEXT("/Game/Shieldbreak/Art/Keel/MI_SB_KeelPlate.MI_SB_KeelPlate"));
		UMaterialInterface* Frame = ShieldbreakArt::Load<UMaterialInterface>(TEXT("/Game/Shieldbreak/Art/Keel/MI_SB_KeelFrame.MI_SB_KeelFrame"));
		const FLinearColor PanelTints[] = { FLinearColor(0.11f, 0.055f, 0.17f), FLinearColor(0.03f, 0.10f, 0.11f),
			FLinearColor(0.13f, 0.045f, 0.10f), FLinearColor(0.045f, 0.055f, 0.13f) };
		const FLinearColor Trim(0.035f, 0.075f, 0.085f);
		for (int32 Index = 0; Plate && Frame && Index < WallSets.Num(); ++Index)
		{
			UInstancedStaticMeshComponent* Set = WallSets[Index];
			for (int32 Slot = 0; Slot < Set->GetNumMaterials(); ++Slot)
			{
				const UMaterialInterface* Current = Set->GetMaterial(Slot);
				const FString Name = Current ? Current->GetName() : FString();
				if (Name.Contains(TEXT("DECALS")) || !Name.StartsWith(TEXT("MI_Metal")))
				{
					continue;
				}
				if (Name == TEXT("MI_Metal_01"))
				{
					Set->SetMaterial(Slot, Plate);
					if (UMaterialInstanceDynamic* MID = Set->CreateDynamicMaterialInstance(Slot))
					{
						MID->SetVectorParameterValue(TEXT("BaseColor"), PanelTints[Index % UE_ARRAY_COUNT(PanelTints)]);
					}
				}
				else if (Name == TEXT("MI_Metal_04"))
				{
					// The big inset panels: another scheme's tint, so every module is two-tone (no glow: as emissive they
					// lit whole walls and blew the frames out, c1 shots).
					Set->SetMaterial(Slot, Plate);
					if (UMaterialInstanceDynamic* MID = Set->CreateDynamicMaterialInstance(Slot))
					{
						MID->SetVectorParameterValue(TEXT("BaseColor"), PanelTints[(Index + 2) % UE_ARRAY_COUNT(PanelTints)] * 0.8f);
					}
				}
				else
				{
					Set->SetMaterial(Slot, Frame);
					if (UMaterialInstanceDynamic* MID = Set->CreateDynamicMaterialInstance(Slot))
					{
						MID->SetVectorParameterValue(TEXT("BaseColor"), Trim);
					}
				}
			}
		}
	}
	if (SkinWalls)
	{
		// The bridges' ceilings: one smooth mauve skin under each (the pack tiles skip the slice).
		if (bBridgesOnly)
		{
			for (const double Side : { -1.0, 1.0 })
			{
				SkinWalls->AddInstance(FTransform(FRotator::ZeroRotator, FVector(Side * 4550.0, 0.0, CeilingZ - 1.5), FVector(13.0, 40.0, 0.02)));
			}
		}
		else
		{
			SkinWalls->AddInstance(FTransform(FRotator::ZeroRotator, FVector(0.0, 0.0, CeilingZ - 1.5), FVector(Half.X / 50.0, Half.Y / 50.0, 0.02)));
		}
	}
	// Thick hull ribs across the ceiling every 6 m (Midship's heavy curved structure), 4 m segments wherever the ceiling
	// is open above a room. -SBNoKeelCeilingRibs turns them off.
	UInstancedStaticMeshComponent* CeilingRibs = nullptr;
	// Not where a shell bay's haunch curves into the ceiling (80 cm margin for the rib's own width).
	auto InShellReach = [&ShellReach](const FVector& Point)
	{
		return ShellReach.ContainsByPredicate([&Point](const FBox& Reach) { return Reach.ExpandBy(80.0).IsInside(Point); });
	};
	// The loop 5 declutter leaves the ceiling plain between the trusses.
	if (bAlienSlice && !ShieldbreakKeelLoop5Declutter::IsOn(MapId) && !FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelCeilingRibs")))
	{
		if (UStaticMesh* RibMesh = ShieldbreakArt::Load<UStaticMesh>(TEXT("/Game/Shieldbreak/Art/MapKit/SM_SB_Kit_AlienCeilingRib.SM_SB_Kit_AlienCeilingRib")))
		{
			CeilingRibs = MakeSet(RibMesh);
			ApplyKitSurfaces(CeilingRibs, ShieldbreakMapArt::GetLook(MapId), 0.f);
			UInstancedStaticMeshComponent* Coffers = nullptr;
			if (!FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelCoffers")))
			{
				if (UStaticMesh* CofferMesh = ShieldbreakArt::Load<UStaticMesh>(TEXT("/Game/Shieldbreak/Art/MapKit/SM_SB_Kit_AlienCoffer.SM_SB_Kit_AlienCoffer")))
				{
					Coffers = MakeSet(CofferMesh);
					ApplyKitSurfaces(Coffers, ShieldbreakMapArt::GetLook(MapId), 0.f);
				}
			}
			for (double X = -Half.X + 300.0; X < Half.X - 100.0; X += 600.0)
			{
				for (double Y = -Half.Y + 200.0; Y < Half.Y - 100.0; Y += 400.0)
				{
					bool bClear = true;
					for (const double Dy : { -180.0, 0.0, 180.0 })
					{
						for (const double Dz : { -20.0, -60.0 })
						{
							const FVector Probe(X, Y + Dy, CeilingZ + Dz);
							bClear = bClear && !Inside(Probe) && InSlice(Probe) && !InShellReach(Probe);
						}
					}
					if (bClear)
					{
						CeilingRibs->AddInstance(FTransform(FRotator::ZeroRotator, FVector(X, Y, CeilingZ - 1.0), FVector(1.0)));
					}
					// Option B: a dark coffer in the bay between this rib and the next, where the whole bay is open
					// ceiling (SM_SB_Kit_AlienCoffer). -SBNoKeelCoffers turns them off.
					bool bBay = bClear && Coffers != nullptr;
					for (const double Dx : { 60.0, 300.0, 540.0 })
					{
						for (const double Dy : { -170.0, 170.0 })
						{
							const FVector Probe(X + Dx, Y + Dy, CeilingZ - 40.0);
							bBay = bBay && !Inside(Probe) && InSlice(Probe) && FMath::Abs(Probe.X) < Half.X - 20.0 && !InShellReach(Probe);
						}
					}
					if (bBay)
					{
						Coffers->AddInstance(FTransform(FRotator::ZeroRotator, FVector(X + 300.0, Y, CeilingZ - 1.0), FVector(1.0)));
					}
				}
			}
			if (Coffers)
			{
				Coffers->RegisterComponent();
				AddInstanceComponent(Coffers);
			}
		}
	}
	for (const TPair<FString, UInstancedStaticMeshComponent*>& Column : ColumnSets)
	{
		if (Column.Value)
		{
			// Only the deck and tall columns carry this slot. Older shrouds have no seam.
			const int32 SeamSlot = ColumnSeam ? Column.Value->GetMaterialIndex(TEXT("M_ShellGlowBlue")) : INDEX_NONE;
			if (SeamSlot != INDEX_NONE)
			{
				Column.Value->SetMaterial(SeamSlot, ColumnSeam);
			}
			UE_LOG(LogShieldbreak, Log, TEXT("Keel alien kit: %d x %s."), Column.Value->GetInstanceCount(), *Column.Key);
			Column.Value->RegisterComponent();
			AddInstanceComponent(Column.Value);
		}
	}
	UE_LOG(LogShieldbreak, Log, TEXT("Keel alien kit: ceiling %.0f, %d coves, %d ceiling ribs, %d deck tiles."), CeilingZ,
		Coves ? Coves->GetInstanceCount() : 0, CeilingRibs ? CeilingRibs->GetInstanceCount() : 0, Decks ? Decks->GetInstanceCount() : 0);
	for (UInstancedStaticMeshComponent* Set : { Panels, PanelsB, PanelsC, PanelsD, Glyphs, Circuits, CircuitsWarm, BrainTanks, BrainTankGlass, Decks, DecksPlain, CeilingRibs, Coves, LedgeEdges, VaultPlates })
	{
		if (Set) { Set->RegisterComponent(); AddInstanceComponent(Set); }
	}
	// Each brain tank is lit softly from inside: one small unshadowed light under its top light bar, whose glow on the wet
	// tissue gives the highlights (the emissive strips alone left it flat). Capped, so a layout change can't flood Keel.
	for (int32 Index = 0; Index < FMath::Min(BrainTankLights.Num(), 24); ++Index)
	{
		UPointLightComponent* Light = NewObject<UPointLightComponent>(this);
		Light->SetupAttachment(Root);
		Light->SetMobility(EComponentMobility::Movable);
		Light->SetRelativeLocation(BrainTankLights[Index]);
		Light->SetIntensityUnits(ELightUnits::Candelas);
		float TankCandelas = 0.5f;
		FParse::Value(FCommandLine::Get(), TEXT("SBBrainTankLight="), TankCandelas);
		Light->SetIntensity(TankCandelas);
		Light->SetAttenuationRadius(260.f);
		Light->SetSourceRadius(40.f);
		Light->SetLightColor(FLinearColor(0.78f, 1.f, 0.95f));
		Light->SetCastShadows(false);
		Light->RegisterComponent();
	}
	if (BrainTanks)
	{
		UE_LOG(LogShieldbreak, Log, TEXT("Keel brain tanks: %d (in place of the teal circuit panels), %d lights."),
			BrainTanks->GetInstanceCount(), FMath::Min(BrainTankLights.Num(), 24));
	}
	if (bShell)
	{
		UE_LOG(LogShieldbreak, Log, TEXT("Keel shell kit: %d wall bays, %d vent bays, %d machine bays, %d ribs, %d deck plates, %d edge strips (visual only)."),
			ShellBays ? ShellBays->GetInstanceCount() : 0, ShellVents ? ShellVents->GetInstanceCount() : 0, ShellMachines ? ShellMachines->GetInstanceCount() : 0,
			ShellRibs ? ShellRibs->GetInstanceCount() : 0, ShellFloors ? ShellFloors->GetInstanceCount() : 0, ShellEdges ? ShellEdges->GetInstanceCount() : 0);
		for (UInstancedStaticMeshComponent* Set : { ShellBays, ShellVents, ShellMachines, ShellRibs, ShellFloors, ShellEdges })
		{
			if (Set) { Set->RegisterComponent(); AddInstanceComponent(Set); }
		}
	}
	for (UInstancedStaticMeshComponent* Set : { SkinWalls, SkinDecks, Underglow })
	{
		if (Set) { Set->RegisterComponent(); AddInstanceComponent(Set); }
	}
	for (UInstancedStaticMeshComponent* Set : WallSets) { Set->RegisterComponent(); AddInstanceComponent(Set); }
	// The pack's floor metals read pale under Keel's lamps (their colour parameters had no visible effect): the floor
	// tiles keep their shapes but take the scanned tread deck, tinted dark violet steel. -SBKeelPaleFloors keeps them.
	UMaterialInterface* Deck = (bUsingSeasonFloors || FParse::Param(FCommandLine::Get(), TEXT("SBKeelPaleFloors"))) ? nullptr
		: ShieldbreakArt::Load<UMaterialInterface>(TEXT("/Game/Shieldbreak/Art/Keel/MI_SB_KeelDeck.MI_SB_KeelDeck"));
	for (UInstancedStaticMeshComponent* Set : FloorSets)
	{
		for (int32 Slot = 0; Deck && Slot < Set->GetNumMaterials(); ++Slot)
		{
			const UMaterialInterface* Current = Set->GetMaterial(Slot);
			if (Current && Current->GetName().Contains(TEXT("DECALS")))
			{
				continue;   // keep the pack's floor markings
			}
			Set->SetMaterial(Slot, Deck);
			if (UMaterialInstanceDynamic* MID = Set->CreateDynamicMaterialInstance(Slot))
			{
				MID->SetVectorParameterValue(TEXT("BaseColor"), FLinearColor(0.055f, 0.05f, 0.075f));
			}
		}
		Set->RegisterComponent();
		AddInstanceComponent(Set);
	}
	if (Stairs) { Stairs->RegisterComponent(); AddInstanceComponent(Stairs); }
	if (RampEdges) { RampEdges->RegisterComponent(); AddInstanceComponent(RampEdges); }
	UE_LOG(LogShieldbreak, Log, TEXT("Keel on the Fab pack grid: %d wall modules, %d floor tiles, %d stair treads (visual only)."), WallCount, FloorCount, StairCount);
	return true;
}

void AShieldbreakArena::BuildKeelDepth()
{
	// Keel visual depth (2026-12-05, Vincent: "We need more visual depth to the map and things created through blender"):
	// layered overhead structure in the shell kit's materials, so the hall is not a floor under a flat ceiling grid.
	// Visual only, no collision, above the jump space: the lamp pods bottom out at 11.55 m mid-span (decks at 3.5 m, the pod's
	// top at 6.5 m and 3 m away), and the corbels reach down to 9 m only against the band walls. Needs the shell look on and the pieces imported (Tools/ImportKeelShell.bat). -SBNoKeelDepth leaves it out.
	if (GetNetMode() == NM_DedicatedServer || !ShieldbreakArenaPrivate::KeelShellOn(MapId)
		|| FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelDepth")))
	{
		return;
	}
	const double CeilingZ = Layout.FloorZ + 1500.0;
	int32 Placed = 0;
	// Retain a tighter highlight on brushed steel than on the graphite wall panels.
	const bool bPass2 = ShieldbreakArenaPrivate::KeelPass2On(MapId);
	const bool bPass3 = ShieldbreakArenaPrivate::KeelPass3On(MapId);
	// Repeated accent seams sit below the deck guides. Keep the actual lamp strips and amber cores intact.
	UMaterialInterface* DepthLine = bPass3 ? ShieldbreakArenaPrivate::MakeKeelLine(
		GlowMaterial, this, FLinearColor(0.30f, 0.30f, 0.30f)) : nullptr;
	auto Place = [&](const TCHAR* Piece, TArrayView<const FTransform> Transforms) -> UInstancedStaticMeshComponent*
	{
		UStaticMesh* Mesh = ShieldbreakArenaPrivate::LoadKeelShell(Piece);
		if (!Mesh || Transforms.Num() == 0)
		{
			return nullptr;
		}
		auto* Set = AddDecoration<UInstancedStaticMeshComponent>(TEXT("KeelDepth"), Mesh);
		ShieldbreakArenaPrivate::ApplyKeelSeams(Set, DepthLine);
		Set->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Set->SetCastShadow(false);
		// Out of the distance-field scene like the rest of the shell (it cost ~30 FPS for no visible change there).
		Set->bAffectDistanceFieldLighting = false;
		for (const FTransform& Transform : Transforms)
		{
			Set->AddInstance(Transform);
		}
		Set->RegisterComponent();
		AddInstanceComponent(Set);
		Placed += Transforms.Num();
		return Set;
	};
	// Vault trusses across the middle band (band walls at y = +-20 m), clear of the doors' lintels and the pod:
	// over the trench mouths (x = +-10 m), over each approach deck (+-18 m) and in front of each bridge window (+-35 m).
	// Loop 5 hangs four at an even 16 m instead, and nothing between them (ShieldbreakKeelLoop5Declutter).
	const bool bDeclutter = ShieldbreakKeelLoop5Declutter::IsOn(MapId);
	const TConstArrayView<double> TrussX = ShieldbreakKeelLoop5Declutter::TrussX(bDeclutter);
	TArray<FTransform> Trusses;
	for (const double X : TrussX)
	{
		Trusses.Add(FTransform(FVector(X, 0.0, CeilingZ)));
	}
	Place(TEXT("VaultTruss"), Trusses);
	// Cables sag between neighbouring trusses on the decks (authored for a 10 m span, stretched along X).
	TArray<FTransform> Cables;
	for (const double Side : { -1.0, 1.0 })
	{
		for (const TPair<double, double>& Span : { TPair<double, double>(1000.0, 1800.0), TPair<double, double>(1800.0, 3500.0) })
		{
			for (const double Y : { -1300.0, -600.0, 600.0, 1300.0 })
			{
				Cables.Add(FTransform(FRotator::ZeroRotator, FVector(Side * (Span.Key + Span.Value) * 0.5, Y, CeilingZ - 120.0),
					FVector((Span.Value - Span.Key) / 1000.0, 1.0, 1.0)));
			}
		}
	}
	if (!bDeclutter)
	{
		Place(TEXT("CableDrape"), Cables);
	}
	// Truss segments under the Breach catwalk (x -32..32 m, y 31..36 m, underside at 6.1 m).
	TArray<FTransform> Catwalk;
	for (int32 Segment = 0; Segment < 16; ++Segment)
	{
		Catwalk.Add(FTransform(FVector(-3000.0 + 400.0 * Segment, 3350.0, Layout.FloorZ + 610.0)));
	}
	UInstancedStaticMeshComponent* CatwalkTrusses = Place(TEXT("CatwalkTruss"), Catwalk);
	// Second ceiling layer over each approach deck and trench mouth: suspended louvre panels between the trusses, with
	// gaps, so the ceiling reads as layers instead of one grid.
	TArray<FTransform> Louvres;
	for (const double Side : { -1.0, 1.0 })
	{
		for (const double X : { 1400.0, 2060.0, 2460.0, 2860.0, 3240.0 })   // 60+ cm clear of the trusses
		{
			for (int32 Row = 0; Row < 8; ++Row)
			{
				Louvres.Add(FTransform(FVector(Side * X, -1575.0 + Row * 450.0, CeilingZ)));
			}
		}
	}
	if (!bDeclutter)
	{
		Place(TEXT("LouvrePanel"), Louvres);
	}
	// Batch 3. Bridges: a faceted command canopy over each flag (frame 1.2 m and lens 2.6 m under the ceiling, 8.9 m over
	// the deck; clear of the overwatch edge at 48 m and the ramps at y +-11.5 m). +X faces the window: blue turned round.
	const double CanopyX = 4300.0;
	const bool bCanopyDepth = !FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelCanopyDepth"));
	UInstancedStaticMeshComponent* Canopies = Place(TEXT("CommandCanopy"), TArray<FTransform>{ FTransform(FVector(-CanopyX, 0.0, CeilingZ)), FTransform(FRotator(0.f, 180.f, 0.f), FVector(CanopyX, 0.0, CeilingZ)) });
	// Canopy material depth pass (2026-12-10): replace flat M_SB_Surface hull/steel slots on CommandCanopy with Keel's
	// world-projected triplanar metallic relief (M_SB_KeelHull), separating the dark satin-etched frame/lens from lighter
	// burnished ribs and downlight bezels. -SBNoKeelCanopyDepth keeps the flat palette materials and old 2-spot rig.
	if (bCanopyDepth && Canopies && Canopies->GetStaticMesh())
	{
		UMaterialInterface* CanopyHullMat = ShieldbreakArt::Load<UMaterialInterface>(TEXT("/Game/Shieldbreak/Art/Keel/MI_SB_KeelFrame.MI_SB_KeelFrame"));
		UMaterialInterface* CanopySteelMat = ShieldbreakArt::Load<UMaterialInterface>(TEXT("/Game/Shieldbreak/Art/Keel/MI_SB_KeelPlate.MI_SB_KeelPlate"));
		const TArray<FStaticMaterial>& CanopySlots = Canopies->GetStaticMesh()->GetStaticMaterials();
		for (int32 SlotIdx = 0; SlotIdx < CanopySlots.Num(); ++SlotIdx)
		{
			const FString SlotName = CanopySlots[SlotIdx].MaterialSlotName.ToString();
			if (CanopyHullMat && SlotName.StartsWith(TEXT("M_ShellHull")))
			{
				Canopies->SetMaterial(SlotIdx, CanopyHullMat);
				if (UMaterialInstanceDynamic* MID = Canopies->CreateDynamicMaterialInstance(SlotIdx))
				{
					// Loop 5: graphite, so the Astrolabe under it stands out instead of the canopy.
					MID->SetVectorParameterValue(TEXT("BaseColor"), bDeclutter ? FLinearColor(0.055f, 0.056f, 0.062f) : FLinearColor(0.11f, 0.042f, 0.17f));
					MID->SetScalarParameterValue(TEXT("Metallic"), 0.88f);
					// Lens and frame share ShellHull. Soften the high-contrast scan and keep the whole
					// finish above the reflection threshold. Preserve the steel bezels and luminous strips.
					const bool bSatin = ShieldbreakArenaPrivate::KeelRoughFixOn();
					MID->SetScalarParameterValue(TEXT("RoughnessMin"), bSatin ? 0.41f : 0.24f);
					MID->SetScalarParameterValue(TEXT("RoughnessMax"), bSatin ? 0.49f : 0.56f);
					MID->SetScalarParameterValue(TEXT("TileSize"), 180.f);
					MID->SetScalarParameterValue(TEXT("ReliefDepth"), bSatin ? 0.0004f : 0.0020f);
					MID->SetScalarParameterValue(TEXT("DetailContrast"), bSatin ? 0.18f : 1.25f);
				}
			}
			else if (CanopySteelMat && SlotName.StartsWith(TEXT("M_ShellSteel")))
			{
				Canopies->SetMaterial(SlotIdx, CanopySteelMat);
				if (UMaterialInstanceDynamic* MID = Canopies->CreateDynamicMaterialInstance(SlotIdx))
				{
					MID->SetVectorParameterValue(TEXT("BaseColor"), FLinearColor(0.19f, 0.15f, 0.24f));
					MID->SetScalarParameterValue(TEXT("Metallic"), 0.94f);
					MID->SetScalarParameterValue(TEXT("RoughnessMin"), bPass2 ? 0.41f : 0.20f);
					MID->SetScalarParameterValue(TEXT("RoughnessMax"), 0.48f);
					MID->SetScalarParameterValue(TEXT("TileSize"), 150.f);
					MID->SetScalarParameterValue(TEXT("ReliefDepth"), 0.0018f);
					MID->SetScalarParameterValue(TEXT("DetailContrast"), bPass2 ? 0.55f : 1.15f);
				}
			}
		}
	}
	// Breach: broken ribs hanging from the ceiling over the open floor (y 26 m, between the band wall and the
	// catwalk; nothing walkable within 5 m below them), turned a little each so the row reads as wreckage.
	TArray<FTransform> Ribs;
	const double RibX[] = { -2800.0, -1300.0, 0.0, 1300.0, 2800.0 };
	const float RibYaw[] = { 8.f, -14.f, 4.f, 14.f, -8.f };
	for (int32 Index = 0; Index < 5; ++Index)
	{
		if (bDeclutter && !ShieldbreakKeelLoop5Declutter::KeepsTornRib(RibX[Index]))
		{
			continue;
		}
		// 1.6x: at authored size they were small and dark from the floor (batch 3 shots). Bottom ~7.14 m over the floor.
		Ribs.Add(FTransform(FRotator(0.f, RibYaw[Index], 0.f), FVector(RibX[Index], 2600.0, CeilingZ), FVector(1.6f)));
	}
	UInstancedStaticMeshComponent* TornRibs = Place(TEXT("TornRib"), Ribs);
	// Breach rib bay material & fixture-aligned lighting pass (2026-12-11, Art/blender/keel_breach_rib_bay.blend):
	// upgrade flat M_SB_Surface hull/steel slots on TornRib and CatwalkTruss to Keel's world-projected triplanar
	// brushed metallic relief (M_SB_KeelHull) so beveled flanges, collars, Warren truss girders, and recessed
	// luminaire housings hold metallic depth in Unreal. -SBNoKeelBreachRibDepth reverts to flat palette + old rig.
	const bool bBreachRibDepth = !FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelBreachRibDepth"));
	if (bBreachRibDepth)
	{
		UMaterialInterface* BreachHullMat = ShieldbreakArt::Load<UMaterialInterface>(TEXT("/Game/Shieldbreak/Art/Keel/MI_SB_KeelFrame.MI_SB_KeelFrame"));
		UMaterialInterface* BreachSteelMat = ShieldbreakArt::Load<UMaterialInterface>(TEXT("/Game/Shieldbreak/Art/Keel/MI_SB_KeelPlate.MI_SB_KeelPlate"));
		auto ApplyBreachBrushedMetal = [&](UInstancedStaticMeshComponent* Target)
		{
			if (!Target || !Target->GetStaticMesh())
			{
				return;
			}
			const TArray<FStaticMaterial>& Slots = Target->GetStaticMesh()->GetStaticMaterials();
			for (int32 SlotIdx = 0; SlotIdx < Slots.Num(); ++SlotIdx)
			{
				const FString SlotName = Slots[SlotIdx].MaterialSlotName.ToString();
				if (BreachHullMat && SlotName.StartsWith(TEXT("M_ShellHull")))
				{
					Target->SetMaterial(SlotIdx, BreachHullMat);
					if (UMaterialInstanceDynamic* MID = Target->CreateDynamicMaterialInstance(SlotIdx))
					{
						MID->SetVectorParameterValue(TEXT("BaseColor"), FLinearColor(0.105f, 0.042f, 0.165f));
						MID->SetScalarParameterValue(TEXT("Metallic"), 0.88f);
						MID->SetScalarParameterValue(TEXT("RoughnessMin"), 0.25f);
						MID->SetScalarParameterValue(TEXT("RoughnessMax"), 0.50f);
						MID->SetScalarParameterValue(TEXT("TileSize"), 170.f);
						MID->SetScalarParameterValue(TEXT("ReliefDepth"), 0.0022f);
						MID->SetScalarParameterValue(TEXT("DetailContrast"), 1.25f);
					}
				}
				else if (BreachSteelMat && SlotName.StartsWith(TEXT("M_ShellSteel")))
				{
					Target->SetMaterial(SlotIdx, BreachSteelMat);
					if (UMaterialInstanceDynamic* MID = Target->CreateDynamicMaterialInstance(SlotIdx))
					{
						MID->SetVectorParameterValue(TEXT("BaseColor"), FLinearColor(0.175f, 0.145f, 0.220f));
						MID->SetScalarParameterValue(TEXT("Metallic"), 0.94f);
						MID->SetScalarParameterValue(TEXT("RoughnessMin"), bPass2 ? 0.41f : 0.21f);
						MID->SetScalarParameterValue(TEXT("RoughnessMax"), 0.44f);
						MID->SetScalarParameterValue(TEXT("TileSize"), 140.f);
						MID->SetScalarParameterValue(TEXT("ReliefDepth"), 0.0020f);
						MID->SetScalarParameterValue(TEXT("DetailContrast"), bPass2 ? 0.55f : 1.18f);
					}
				}
			}
		};
		ApplyBreachBrushedMetal(TornRibs);
		ApplyBreachBrushedMetal(CatwalkTrusses);
	}
	// Batch 5: the Galleries reactor. Six open-cage cells on the pylon blocks round the Camo (ShieldbreakMapArt leaves its
	// obelisks out when these are imported) and a crown on the ceiling whose conduits land on the cells' emitters.
	const FVector2D CellAt[] = { FVector2D(500.0, -2800.0), FVector2D(250.0, -2367.0), FVector2D(-250.0, -2367.0),
		FVector2D(-500.0, -2800.0), FVector2D(-250.0, -3233.0), FVector2D(250.0, -3233.0) };
	TArray<FTransform> Cells;
	for (const FVector2D& At : CellAt)
	{
		Cells.Add(FTransform(FVector(At.X, At.Y, Layout.FloorZ)));
	}
	Place(TEXT("ReactorCell"), Cells);
	// The cells are open cages, so the solid pylon blocks inside them (gameplay collision) showed through as dark
	// monoliths (batch 5 shots). Hide them; they keep their collision.
	if (ShieldbreakArenaPrivate::LoadKeelShell(TEXT("ReactorCell")))
	{
		for (int32 Index = 0; Index < Layout.Blocks.Num(); ++Index)
		{
			const FShieldbreakMapBlock& Block = Layout.Blocks[Index];
			const FVector Size = Block.Max - Block.Min;
			const FVector2D Mid((Block.Min.X + Block.Max.X) * 0.5, (Block.Min.Y + Block.Max.Y) * 0.5);
			bool bCell = false;
			for (const FVector2D& At : CellAt)
			{
				bCell |= FVector2D::Distance(At, Mid) < 50.0;
			}
			bCell = bCell && FMath::IsNearlyEqual(Size.X, 200.0, 5.0) && FMath::IsNearlyEqual(Size.Y, 200.0, 5.0) && FMath::IsNearlyEqual(Size.Z, 600.0, 5.0);
			if (bCell && Pieces.IsValidIndex(Index) && Pieces[Index])
			{
				Pieces[Index]->bAffectIndirectLightingWhileHidden = true;
				Pieces[Index]->SetVisibility(false);
			}
		}
	}
	Place(TEXT("ReactorCrown"), TArray<FTransform>{ FTransform(FVector(0.0, -2800.0, CeilingZ)) });
	// Unshadowed lamps along the architectural strips light the structure from below.
	// -SBNoKeelDepthLights leaves them off (FPS comparisons).
	int32 Lights = 0;
	const bool bDepthLights = Placed > 0 && !FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelDepthLights"));
	const bool bRestoreFill = bDepthLights && bDeclutter && ShieldbreakKeelLoop5Visuals::BrightnessOn();
	if (bDepthLights)
	{
		float PodCd = 30.f;
		FParse::Value(FCommandLine::Get(), TEXT("SBKeelDepthLightCd="), PodCd);
		auto AddLamp = [&](const FVector& At, const FLinearColor& Colour, float Candelas, float Radius, float StripLength = 0.f)
		{
			UPointLightComponent* Lamp = NewObject<UPointLightComponent>(this);
			Lamp->SetupAttachment(GetRootComponent());
			Lamp->SetMobility(EComponentMobility::Movable);
			Lamp->SetRelativeLocation(At);
			Lamp->SetIntensityUnits(ELightUnits::Candelas);
			Lamp->SetIntensity(Candelas);
			Lamp->SetAttenuationRadius(Radius);
			Lamp->SetSourceRadius(StripLength > 0.f ? 6.f : 25.f);
			Lamp->SetSpecularScale(0.35f);   // the strip is real geometry, so Lumen reflects it already
			if (StripLength > 0.f)
			{
				// A tube along the strip: the point light's source length runs along its local X, turned onto Y.
				Lamp->SetRelativeRotation(FRotator(0.f, 90.f, 0.f));
				Lamp->SetSourceLength(StripLength);
			}
			Lamp->SetLightColor(Colour);
			Lamp->SetCastShadows(false);
			Lamp->RegisterComponent();
			++Lights;
		};
		// Keel light language (2026-12-07, Vincent: "the random lights ... do not flow properly from the ceilings ... make
		// them look cohesive"): every lamp sits on a visible fixture. Each truss carries a warm lamp strip under its
		// arched chord, wall to wall, so its light is three tube lights laid along that strip (the source stretched
		// along the strip, so highlights read as lines, not dots). The hanging pods and the corbel lamps are gone.
		const FLinearColor LampWarm(1.f, 0.86f, 0.68f);
		auto ArchZ = [](double Y)
		{
			const double U = FMath::Clamp(Y / 1700.0, -1.0, 1.0);
			return -110.0 + (-270.0 + 110.0) * (1.0 - U * U);
		};
		// The band walls are 8.7 m from the end tubes even directly under a truss. Give those
		// tubes extra output at the existing 14 m cutoff. Keep the centre of each arch warm.
		const FLinearColor FillWhite(0.90f, 0.94f, 1.f);
		const float TrussCd = bRestoreFill ? PodCd * 1.5f : PodCd;
		for (const double X : TrussX)
		{
			for (const double Y : { -1100.0, 0.0, 1100.0 })
			{
				const bool bWallTube = bRestoreFill && Y != 0.0;
				AddLamp(FVector(X, Y, CeilingZ + ArchZ(Y) - 40.0), bWallTube ? FillWhite : LampWarm,
					bWallTube ? PodCd * 2.1f : TrussCd, bWallTube ? 1400.f : 800.f, 1000.f);
			}
		}
		// Neither end tube reaches the middle of the 32 m bay. The pod's two belly strips
		// light both walls from nearly 20 m away and the underside of the vault 11.5 m up.
		for (const double X : { -350.0, 350.0 })
		{
			AddLamp(FVector(X, 0.0, Layout.FloorZ + 350.0), bRestoreFill ? FillWhite : LampWarm,
				PodCd * (bRestoreFill ? 2.25f : 1.3f), bRestoreFill ? 2900.f : 900.f, 400.f);
		}
		// Bridges: warm downlights aligned to each canopy's downlight discs plus upward coffer uplights tucked above the
		// lens rim so the 6 diagonal ribs, chamfered frame and ceiling vault read with metallic depth while the lens
		// underside stays strictly behind the upward cone (no pink blow-out). -SBNoKeelCanopyDepth keeps the old 2 spots.
		float CanopyUpCd = PodCd * 1.6f;
		FParse::Value(FCommandLine::Get(), TEXT("SBKeelCanopyUpCd="), CanopyUpCd);
		// Neutral reflected light above the lens, close to the old uplight's linear luminance.
		const FLinearColor CanopyCoffer = bPass3 ? FLinearColor(0.64f, 0.64f, 0.64f) : FLinearColor(0.45f, 0.66f, 1.f);
		for (const double Side : { -1.0, 1.0 })
		{
			if (bCanopyDepth)
			{
				// Match the 4 physical ShellLamp discs authored in build_keel_depth.py (y = -240, -80, 80, 240, z = -263.5).
				for (const double Y : { -240.0, -80.0, 80.0, 240.0 })
				{
					USpotLightComponent* Spot = NewObject<USpotLightComponent>(this);
					Spot->SetupAttachment(GetRootComponent());
					Spot->SetMobility(EComponentMobility::Movable);
					Spot->SetRelativeLocationAndRotation(FVector(Side * CanopyX, Y, CeilingZ - 268.0), FRotator(-90.f, 0.f, 0.f));
					Spot->SetIntensityUnits(ELightUnits::Candelas);
					Spot->SetIntensity(PodCd * 2.25f);
					Spot->SetAttenuationRadius(1400.f);
					Spot->SetInnerConeAngle(22.f);
					Spot->SetOuterConeAngle(48.f);
					Spot->SetSourceRadius(12.f);
					Spot->SetLightColor(LampWarm);
					Spot->SetCastShadows(false);
					Spot->RegisterComponent();
					++Lights;
				}
				// Upward-aimed coffer uplights at z = -196 (4 cm above the lens top rim at -200): rakes the diagonal ribs,
				// outer chamfered frame underside (-135) and ceiling vault (0) without casting any direct light onto the lens.
				for (const double Y : { -260.0, 260.0 })
				{
					USpotLightComponent* Uplight = NewObject<USpotLightComponent>(this);
					Uplight->SetupAttachment(GetRootComponent());
					Uplight->SetMobility(EComponentMobility::Movable);
					Uplight->SetRelativeLocationAndRotation(FVector(Side * CanopyX, Y, CeilingZ - 196.0), FRotator(90.f, 0.f, 0.f));
					Uplight->SetIntensityUnits(ELightUnits::Candelas);
					Uplight->SetIntensity(CanopyUpCd);
					Uplight->SetAttenuationRadius(1100.f);
					Uplight->SetInnerConeAngle(50.f);
					Uplight->SetOuterConeAngle(86.f);
					Uplight->SetSourceRadius(24.f);
					Uplight->SetLightColor(CanopyCoffer);
					Uplight->SetCastShadows(false);
					Uplight->RegisterComponent();
					++Lights;
				}
			}
			else
			{
				for (const double Y : { -160.0, 160.0 })
				{
					// Spots pointing straight down from the canopy's downlight discs: the light comes from its fixture and never
					// touches the lens above it (a point light there lit the lens up; so did the bridge zone light, now off).
					USpotLightComponent* Spot = NewObject<USpotLightComponent>(this);
					Spot->SetupAttachment(GetRootComponent());
					Spot->SetMobility(EComponentMobility::Movable);
					Spot->SetRelativeLocationAndRotation(FVector(Side * CanopyX, Y, CeilingZ - 268.0), FRotator(-90.f, 0.f, 0.f));
					Spot->SetIntensityUnits(ELightUnits::Candelas);
					Spot->SetIntensity(PodCd * 4.f);
					Spot->SetAttenuationRadius(1400.f);
					Spot->SetInnerConeAngle(25.f);
					Spot->SetOuterConeAngle(50.f);
					Spot->SetSourceRadius(10.f);
					Spot->SetLightColor(LampWarm);
					Spot->SetCastShadows(false);
					Spot->RegisterComponent();
					++Lights;
				}
			}
		}
		// Breach rib bay practicals (2026-12-11, Art/blender/keel_breach_rib_bay.blend): fixture-aligned unshadowed lights
		// tucked into the CatwalkTruss south recessed luminaire cove and each TornRib's baffled -Y luminaire trough plus
		// sheared amber core. -SBNoKeelBreachRibDepth (or -SBNoKeelDepthLights) leaves them off for A/B FPS comparisons.
		if (bBreachRibDepth)
		{
			float BreachRibCd = PodCd;
			FParse::Value(FCommandLine::Get(), TEXT("SBKeelBreachRibCd="), BreachRibCd);
			const FLinearColor BreachCoreAmber(1.f, 0.48f, 0.14f);
			for (const double X : { -2400.0, -1200.0, 0.0, 1200.0, 2400.0 })
			{
				// Tube light oriented along X inside the CatwalkTruss recessed south warm-white luminaire cove.
				UPointLightComponent* CoveLamp = NewObject<UPointLightComponent>(this);
				CoveLamp->SetupAttachment(GetRootComponent());
				CoveLamp->SetMobility(EComponentMobility::Movable);
				CoveLamp->SetRelativeLocationAndRotation(FVector(X, 3162.0, Layout.FloorZ + 520.0), FRotator::ZeroRotator);
				CoveLamp->SetIntensityUnits(ELightUnits::Candelas);
				CoveLamp->SetIntensity(BreachRibCd * 0.85f);
				CoveLamp->SetAttenuationRadius(850.f);
				CoveLamp->SetSourceRadius(6.f);
				CoveLamp->SetSpecularScale(0.35f);
				CoveLamp->SetSourceLength(1000.f);
				CoveLamp->SetLightColor(LampWarm);
				CoveLamp->SetCastShadows(false);
				CoveLamp->RegisterComponent();
				++Lights;
			}
			for (int32 Index = 0; Index < 5; ++Index)
			{
				if (bDeclutter && !ShieldbreakKeelLoop5Declutter::KeepsTornRib(RibX[Index]))
				{
					continue;   // no rib, no lamps
				}
				float SinYaw = 0.f;
				float CosYaw = 1.f;
				FMath::SinCos(&SinYaw, &CosYaw, FMath::DegreesToRadians(RibYaw[Index]));
				// Warm-white spot tucked inside each TornRib's recessed baffled -Y luminaire trough (1.6x scale).
				USpotLightComponent* RibSpot = NewObject<USpotLightComponent>(this);
				RibSpot->SetupAttachment(GetRootComponent());
				RibSpot->SetMobility(EComponentMobility::Movable);
				RibSpot->SetRelativeLocationAndRotation(
					FVector(RibX[Index] + 10.4 * SinYaw, 2600.0 - 10.4 * CosYaw, CeilingZ - 272.0),
					FRotator(-55.f, -90.f + RibYaw[Index], 0.f));
				RibSpot->SetIntensityUnits(ELightUnits::Candelas);
				RibSpot->SetIntensity(BreachRibCd * 0.8f);
				RibSpot->SetAttenuationRadius(1150.f);
				RibSpot->SetInnerConeAngle(28.f);
				RibSpot->SetOuterConeAngle(62.f);
				RibSpot->SetSourceRadius(14.f);
				RibSpot->SetSpecularScale(0.2f);
				RibSpot->SetLightColor(LampWarm);
				RibSpot->SetCastShadows(false);
				RibSpot->RegisterComponent();
				++Lights;
				// Tight warm-amber glow seated on the rib's sheared lower core housing.
				AddLamp(FVector(RibX[Index] - 93.0 * SinYaw, 2600.0 + 93.0 * CosYaw, CeilingZ - 624.0),
					BreachCoreAmber, BreachRibCd * 0.55f, 520.f);
			}
		}
		// Galleries: a warm lamp inside each reactor cell, so the room isn't one purple wash.
		for (const FVector2D& At : CellAt)
		{
			AddLamp(FVector(At.X, At.Y, Layout.FloorZ + 320.0), FLinearColor(1.f, 0.7f, 0.4f), PodCd * 0.5f, 550.f);
		}
	}
	UE_LOG(LogShieldbreak, Log, TEXT("Keel depth: %d overhead pieces, %d lamps, loop 5 declutter %s, vault fill %s."),
		Placed, Lights, bDeclutter ? TEXT("on") : TEXT("off"), bRestoreFill ? TEXT("on") : TEXT("off"));
}

void AShieldbreakArena::BuildCreekbedOutposts()
{
	// Creekbed vertical slice, step 1 (docs/CREEKBED_SLICE_PLAN.md): the team pavilions' pillars, waist walls and roofs
	// were plain team-coloured boxes. Each gets a sculpted shell authored at its exact size (pillars and walls by block
	// size, the roof as one piece round the drop hole), and the box is hidden but keeps its collision, so sightlines and
	// jumps are unchanged. A shell that is not imported yet leaves its box as it was. -SBNoCreekbedOutpost keeps the boxes.
	if (MapId != FName(TEXT("Creekbed")) || GetNetMode() == NM_DedicatedServer
		|| FParse::Param(FCommandLine::Get(), TEXT("SBNoCreekbedOutpost")))
	{
		return;
	}
	static const FName Red(TEXT("red")), Blue(TEXT("blue"));
	auto LoadKit = [](const FString& Name)
	{
		return ShieldbreakArt::Load<UStaticMesh>(*FString::Printf(TEXT("/Game/Shieldbreak/Art/MapKit/%s.%s"), *Name, *Name));
	};
	const FShieldbreakMapLook& Look = ShieldbreakMapArt::GetLook(MapId);
	TMap<UStaticMesh*, UInstancedStaticMeshComponent*> Sets;
	auto AddShell = [&](UStaticMesh* Mesh, const FTransform& Transform)
	{
		UInstancedStaticMeshComponent*& Set = Sets.FindOrAdd(Mesh);
		if (!Set)
		{
			Set = AddDecoration<UInstancedStaticMeshComponent>(TEXT("CreekOutpost"), Mesh);
			Set->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			// Outdoors the pavilion's shade under the roof is most of its shape, and the hidden boxes cast none now.
			Set->SetCastShadow(true);
			Set->bAffectDistanceFieldLighting = ShieldbreakArenaPrivate::UsesLumen();
			ApplyKitSurfaces(Set, Look, 0.f);
		}
		Set->AddInstance(Transform);
	};
	auto Hide = [this](int32 Index)
	{
		if (Pieces.IsValidIndex(Index) && Pieces[Index])
		{
			Pieces[Index]->bAffectIndirectLightingWhileHidden = true;
			Pieces[Index]->SetVisibility(false);
		}
	};
	UStaticMesh* Roof = LoadKit(TEXT("SM_SB_Kit_CreekRoof"));
	// The roof slabs (thin team blocks round each drop hole), per side: hidden under one roof shell.
	FBox RoofBounds[2] = { FBox(ForceInit), FBox(ForceInit) };
	TArray<int32> RoofBlocks;
	int32 Shells = 0;
	for (int32 Index = 0; Index < Layout.Blocks.Num(); ++Index)
	{
		const FShieldbreakMapBlock& Block = Layout.Blocks[Index];
		if (Block.Style != Red && Block.Style != Blue)
		{
			continue;
		}
		const FVector Size = Block.Max - Block.Min;
		if (Size.Z <= 60.0 && Size.X >= 400.0)
		{
			RoofBounds[Block.Min.X < 0.0 ? 0 : 1] += FBox(Block.Min, Block.Max);
			RoofBlocks.Add(Index);
			continue;
		}
		const TCHAR* Kind = Size.Z >= 300.0 ? TEXT("CreekPillar") : Size.Z <= 130.0 ? TEXT("CreekWall") : nullptr;
		UStaticMesh* Mesh = Kind ? LoadKit(FString::Printf(TEXT("SM_SB_Kit_%s_%dx%dx%d"), Kind, FMath::RoundToInt(Size.X),
			FMath::RoundToInt(Size.Y), FMath::RoundToInt(Size.Z))) : nullptr;
		if (Mesh)
		{
			AddShell(Mesh, FTransform(FVector((Block.Min.X + Block.Max.X) * 0.5, (Block.Min.Y + Block.Max.Y) * 0.5, Block.Min.Z)));
			Hide(Index);
			++Shells;
		}
	}
	// The shell is authored for the 15 x 30 m roof; anything else keeps its slabs.
	if (Roof)
	{
		for (int32 Side = 0; Side < 2; ++Side)
		{
			const FBox& Bounds = RoofBounds[Side];
			if (!Bounds.IsValid || !FMath::IsNearlyEqual(Bounds.GetSize().X, 1500.0, 2.0) || !FMath::IsNearlyEqual(Bounds.GetSize().Y, 3000.0, 2.0))
			{
				continue;
			}
			// +X of the shell faces the creek: red (-X half) as authored, blue turned round.
			const FVector Center = Bounds.GetCenter();
			AddShell(Roof, FTransform(FRotator(0.f, Side == 0 ? 0.f : 180.f, 0.f), FVector(Center.X, Center.Y, Bounds.Min.Z)));
			for (const int32 Index : RoofBlocks)
			{
				if ((Layout.Blocks[Index].Min.X < 0.0 ? 0 : 1) == Side)
				{
					Hide(Index);
				}
			}
			++Shells;
		}
	}
	for (const TPair<UStaticMesh*, UInstancedStaticMeshComponent*>& Set : Sets)
	{
		Set.Value->RegisterComponent();
		AddInstanceComponent(Set.Value);
	}
	UE_LOG(LogShieldbreak, Log, TEXT("Creekbed outposts: %d sculpted shells (%d kinds)."), Shells, Sets.Num());
}

void AShieldbreakArena::BuildCladding()
{
	// -SBNoCladding leaves the blocks bare, for before/after shots and performance comparisons.
	if (GetNetMode() == NM_DedicatedServer || FParse::Param(FCommandLine::Get(), TEXT("SBNoCladding")))
	{
		return;
	}
	// Keel on the Fab pack's grid replaces the hull-kit cladding (local pack only; -SBNoKeelPackKit keeps the hull kit).
	if (MapId == FName(TEXT("Keel")) && !FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelPacks"))
		&& !FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelPackKit")) && BuildKeelPackKit())
	{
		return;
	}
	const FShieldbreakMapLook& Look = ShieldbreakMapArt::GetLook(MapId);
	// -SBCladTint=R,G,B overrides the map's plate tint, for before/after shots.
	FLinearColor CladTint = Look.CladTint;
	FString TintArg;
	if (FParse::Value(FCommandLine::Get(), TEXT("SBCladTint="), TintArg, false))
	{
		TArray<FString> Parts;
		if (TintArg.ParseIntoArray(Parts, TEXT(","), true) == 3)
		{
			CladTint = FLinearColor(FCString::Atof(*Parts[0]), FCString::Atof(*Parts[1]), FCString::Atof(*Parts[2]));
		}
	}
	int32 Kinds = 0, Placed = 0;
	for (const FShieldbreakArtGroup& Group : ShieldbreakMapArt::Cladding(MapId, Layout))
	{
		// Our own kits (Spire "F" Forerunner plates, Keel "H" hull plating, Art/blender/build_*_kit.py) use palette slots;
		// "Q" is the Quaternius trim-sheet kit. -SBQuaterniusClad shows any map on the Quaternius panels.
		const bool bForerunner = Look.CladKit != FName(TEXT("Q")) && !FParse::Param(FCommandLine::Get(), TEXT("SBQuaterniusClad"));
		const FString Name = (bForerunner ? FString::Printf(TEXT("SM_%s_"), *Look.CladKit.ToString()) : FString(TEXT("SM_Q_"))) + Group.Piece.ToString();
		UStaticMesh* Mesh = Group.Instances.Num() > 0 ? ShieldbreakArt::Load<UStaticMesh>(*FString::Printf(TEXT("/Game/Shieldbreak/Art/%s/%s.%s"),
			bForerunner ? TEXT("MapKit") : TEXT("SciFiKit"), *Name, *Name)) : nullptr;
		if (!Mesh)
		{
			continue;
		}
		// Keel with the Fab Mechanic Base on this machine (local only, git-ignored): its wall modules replace the hull
		// kit's wall plates, each fitted into the hull piece's box (walls up to 20 cm deep, so they
		// never reach into the play space). The bands and trims stay hull kit.
		// -SBKeelPackFlip turns the walls round (the detailed face is the pack's +Y side: yaw -90 shows it).
		// Opt-in for now (-SBKeelPackWalls): squeezed into the hull kit's 4 x 2 m, 20 cm slots the pack walls lose their
		// depth and read flatter than the hull kit (2026-11-15 before/after); the real fix is rebuilding on the pack's grid.
		if (MapId == FName(TEXT("Keel")) && !FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelPacks"))
			&& FParse::Param(FCommandLine::Get(), TEXT("SBKeelPackWalls")))
		{
			static const TMap<FName, const TCHAR*> PackFor = {
				{ FName(TEXT("WallMetal")), TEXT("SRTUCTURE/WALL/SM_WALL_07") }, { FName(TEXT("WallPlate")), TEXT("SRTUCTURE/WALL/SM_WALL_13") },
				{ FName(TEXT("WallDark")), TEXT("SRTUCTURE/WALL/SM_WALL_12") },
				// The light-band walls (WallBand) stay hull kit: their light slots are the pillars' landmark bands.
				// Floors stay the scanned tread deck: the pack's pale floor tiles washed the decks out (w1 shots).
				};
			const TCHAR* const* PackPath = PackFor.Find(Group.Piece);
			const FString PackName = PackPath ? FPaths::GetBaseFilename(*PackPath) : FString();
			UStaticMesh* PackMesh = PackPath ? ShieldbreakArt::Load<UStaticMesh>(*FString::Printf(
				TEXT("/Game/Modular_Scifi_Mechanic_Base/Mesh/SM/%s.%s"), *PackPath, *PackName)) : nullptr;
			if (PackMesh)
			{
				const bool bWall = !Group.Piece.ToString().StartsWith(TEXT("Floor"));
				FBox Hull = Mesh->GetBoundingBox();
				if (bWall)
				{
					Hull.Max.X = FMath::Max(Hull.Max.X, Hull.Min.X + 20.0);
				}
				const FBox Source = PackMesh->GetBoundingBox();
				// Walls: the pack module's width (X) runs along the hull piece's width (Y), its depth (Y) out of the wall (X).
				const FRotator Turn(0.f, bWall ? (FParse::Param(FCommandLine::Get(), TEXT("SBKeelPackFlip")) ? 90.f : -90.f) : 0.f, 0.f);
				const FBox Turned = Source.TransformBy(FTransform(Turn));
				const FVector Fit = Hull.GetSize() / Turned.GetSize().ComponentMax(FVector(1.0));
				FTransform Local(Turn, FVector::ZeroVector, bWall ? FVector(Fit.Y, Fit.X, Fit.Z) : Fit);
				Local.SetTranslation(Hull.GetCenter() - Local.TransformPosition(Source.GetCenter()));
				const FMatrix LocalMatrix = Local.ToMatrixWithScale();
				auto* PackInstances = AddDecoration<UInstancedStaticMeshComponent>(TEXT("KeelPackClad"), PackMesh);
				PackInstances->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				PackInstances->SetCastShadow(false);
				PackInstances->bAffectDistanceFieldLighting = false;
				for (const FTransform& Instance : Group.Instances)
				{
					PackInstances->AddInstance(FTransform(LocalMatrix * Instance.ToMatrixWithScale()));
				}
				PackInstances->RegisterComponent();
				AddInstanceComponent(PackInstances);
				++Kinds;
				Placed += Group.Instances.Num();
				continue;
			}
		}
		auto* Instances = AddDecoration<UInstancedStaticMeshComponent>(TEXT("Cladding"), Mesh);
		// The blocks underneath already cast the shadows; the panels sit 1-2 cm off them.
		Instances->SetCastShadow(false);
		// Indoors the thousands of panels stay out of the distance fields: the blocks under them already stand there.
		Instances->bAffectDistanceFieldLighting = ShieldbreakArenaPrivate::UsesLumen() && !Layout.bIndoor;
		// The Forerunner plates use palette slots: the map's tinted panel material and glow, like the hero kit (a little
		// self light, as thin pieces laid on a block go dark under the sky light's occlusion).
		if (bForerunner)
		{
			const bool bSpireSurface = MapId == FName(TEXT("Spire"))
				&& !FParse::Param(FCommandLine::Get(), TEXT("SBLegacySpirePanels"));
			FShieldbreakMapLook SurfaceLook = Look;
			if (bSpireSurface && Group.Piece.ToString().StartsWith(TEXT("Floor")))
			{
				SurfaceLook.Metal = FLinearColor(0.23f, 0.28f, 0.32f);
			}
			ApplyKitSurfaces(Instances, SurfaceLook, bSpireSurface ? 0.06f : 0.3f);
		}
		// The trim-sheet slots (Tools/import_scifi_kit.py's M_SB_Trim) take this map's metal and accent colours.
		const TArray<FStaticMaterial>& Slots = bForerunner ? TArray<FStaticMaterial>() : Mesh->GetStaticMaterials();
		for (int32 Slot = 0; Slot < Slots.Num(); ++Slot)
		{
			UMaterialInstanceDynamic* MID = Slots[Slot].MaterialSlotName.ToString().StartsWith(TEXT("M_Trim"))
				? Instances->CreateDynamicMaterialInstance(Slot) : nullptr;
			if (MID)
			{
				// A group's own colour (sandstone paving) overrides the map's metal.
				MID->SetVectorParameterValue(TEXT("Tint"), Group.TeamTint.A > 0.f ? Group.TeamTint : CladTint);
				MID->SetVectorParameterValue(TEXT("AccentColor"), Look.CladAccent);
				// -SBCladScalar=Name:Value sets one of M_SB_Trim's scalars on every plate, for diagnosis.
				FString ScalarArg, ScalarName, ScalarValue;
				if (FParse::Value(FCommandLine::Get(), TEXT("SBCladScalar="), ScalarArg) && ScalarArg.Split(TEXT(":"), &ScalarName, &ScalarValue))
				{
					MID->SetScalarParameterValue(FName(*ScalarName), FCString::Atof(*ScalarValue));
				}
				// Floor plates keep their accent lines painted but barely lit, or the whole floor reads as a glowing grid.
				if (Group.Piece.ToString().StartsWith(TEXT("Floor")))
				{
					MID->SetScalarParameterValue(TEXT("AccentGlow"), Layout.bIndoor ? 0.3f : 0.6f);
				}
				else if (Layout.bIndoor)
				{
					// Indoors the bands' accent lines are a hint, not a light source: the lamps and trim light the halls.
					MID->SetScalarParameterValue(TEXT("AccentGlow"), 2.f);
				}
				if (Layout.bIndoor)
				{
					// Brushed rather than polished: past Lumen's reflection roughness cut-off, so the floors and walls
					// skip traced reflections (1.8 ms on Keel, R13) and read as worn hull metal.
					MID->SetScalarParameterValue(TEXT("RoughnessScale"), 1.7f);
				}
			}
		}
		for (const FTransform& Instance : Group.Instances)
		{
			Instances->AddInstance(Instance);
		}
		Instances->RegisterComponent();
		AddInstanceComponent(Instances);
		++Kinds;
		Placed += Group.Instances.Num();
	}
	UE_LOG(LogShieldbreak, Log, TEXT("%s cladding: %d kit pieces, %d instances (visual only)."), *Layout.DisplayName, Kinds, Placed);
}

void AShieldbreakArena::BuildBackdrop()
{
	if (!CubeMesh)
	{
		return;
	}

	// The same scenery on every machine for a map, so seed from its id.
	FRandomStream Random(static_cast<int32>(GetTypeHash(MapId.ToString())));
	const float Reach = static_cast<float>(FMath::Max(Layout.HalfExtent.X, Layout.HalfExtent.Y));
	const FShieldbreakMapLook& Look = ShieldbreakMapArt::GetLook(MapId);
	const FLinearColor GroundColor = Look.Ground, RockColor = Look.Rock;

	// Ground out to the horizon, a few metres below the map floor so the arena reads as a raised platform.
	UStaticMeshComponent* Ground = AddDecoration<UStaticMeshComponent>(TEXT("Backdrop"), CubeMesh);
	Ground->SetCastShadow(false);
	Ground->SetRelativeLocation(FVector(0.f, 0.f, Layout.FloorZ - 400.f));
	Ground->SetRelativeScale3D(FVector(2000.f, 2000.f, 1.f));
	Ground->RegisterComponent();
	AddInstanceComponent(Ground);
	ApplySurface(Ground, Look.GroundStyle, GroundColor, 6.f);
	if (UMaterialInterface* Scanned = Look.bScan && !FParse::Param(FCommandLine::Get(), TEXT("SBNoScan"))
		? ShieldbreakArt::Load<UMaterialInterface>(TEXT("/Game/Shieldbreak/Art/Scan/MI_SB_Scan_Ground.MI_SB_Scan_Ground")) : nullptr)
	{
		Ground->SetMaterial(0, Scanned);
	}
	const bool bTerrainScan = ShieldbreakMapArt::TerrainScanReady(MapId);
	if (bTerrainScan)
	{
		const FString Set = Look.ScanSet.ToString();
		if (UMaterialInterface* Scanned = ShieldbreakArt::Load<UMaterialInterface>(*FString::Printf(
			TEXT("/Game/Shieldbreak/Art/Scan/MI_SB_Scan_%sGround.MI_SB_Scan_%sGround"), *Set, *Set)))
		{
			Ground->SetMaterial(0, Scanned);
		}
	}

	// A ring of mountains, hazy in the fog: the faceted ring from Art/blender/build_environment.py (inner edge at
	// 100 m, scaled so it starts just past this map's walls), turned and stretched per map so each skyline differs.
	// With the scanned look the far crags (BuildScanArt) are the skyline.
	if ((Look.bScan && !FParse::Param(FCommandLine::Get(), TEXT("SBNoScan"))) || bTerrainScan)
	{
		return;
	}
	if (UStaticMesh* Ring = ShieldbreakArt::Load<UStaticMesh>(TEXT("/Game/Shieldbreak/Art/Environment/SM_SB_Mountains.SM_SB_Mountains")))
	{
		UStaticMeshComponent* Mountains = AddDecoration<UStaticMeshComponent>(TEXT("Backdrop"), Ring);
		Mountains->SetCastShadow(false);
		const float Spread = (Reach + 3000.f) / 10000.f;
		Mountains->SetRelativeLocation(FVector(0.f, 0.f, Layout.FloorZ - 400.f));
		Mountains->SetRelativeRotation(FRotator(0.f, Random.FRandRange(0.f, 360.f), 0.f));
		Mountains->SetRelativeScale3D(FVector(Spread, Spread, Random.FRandRange(0.8f, 1.25f)));
		Mountains->RegisterComponent();
		AddInstanceComponent(Mountains);
		// Far past Lumen's range and the shadow distance, the ring came out near black on the PC (only a fog-pale rim):
		// keep it out of distance-field lighting and let it glow faintly in its own colour so the skyline reads.
		Mountains->bAffectDistanceFieldLighting = false;
		if (UMaterialInstanceDynamic* Rock = ApplySurface(Mountains, TEXT("rock"), RockColor, 4.f))
		{
			Rock->SetScalarParameterValue(TEXT("SelfLight"), ShieldbreakArenaPrivate::MountainSelfLight());
		}
		return;
	}
	// Without the imported ring: the old engine cones.
	if (!ConeMesh)
	{
		return;
	}
	constexpr int32 Peaks = 22;
	for (int32 Index = 0; Index < Peaks; ++Index)
	{
		const float Angle = (Index + Random.FRandRange(-0.35f, 0.35f)) * static_cast<float>(UE_TWO_PI) / Peaks;
		const float Distance = Reach * 2.f + Random.FRandRange(9000.f, 22000.f);
		const float Width = Random.FRandRange(9000.f, 18000.f);
		const float Height = Random.FRandRange(3000.f, 9000.f) * (Distance / (Reach * 2.f + 15000.f));
		UStaticMeshComponent* Peak = AddDecoration<UStaticMeshComponent>(TEXT("Backdrop"), ConeMesh);
		Peak->SetCastShadow(false);
		// The engine cone is 100 x 100 x 100 with its pivot at the centre.
		Peak->SetRelativeLocation(FVector(FMath::Cos(Angle) * Distance, FMath::Sin(Angle) * Distance, Layout.FloorZ - 400.f + Height * 0.5f));
		Peak->SetRelativeRotation(FRotator(0.f, Random.FRandRange(0.f, 360.f), 0.f));
		Peak->SetRelativeScale3D(FVector(Width, Width * Random.FRandRange(0.6f, 1.f), Height) / 100.f);
		Peak->RegisterComponent();
		AddInstanceComponent(Peak);
		ApplySurface(Peak, TEXT("rock"), RockColor * Random.FRandRange(0.85f, 1.15f));
	}
}

void AShieldbreakArena::SetCeilingHidden(bool bHideCeiling)
{
	if (Ceiling)
	{
		Ceiling->SetVisibility(!bHideCeiling);
	}
}

void AShieldbreakArena::BuildInteriorLights()
{
	if (!Ceiling || FParse::Param(FCommandLine::Get(), TEXT("SBNoInteriorLights")))
	{
		return;
	}
	// Pools of light, not an even wash: a grid of work lamps hung under the ceiling, each a downward spot (the ceiling
	// stays dark, the floor gets pools with shade between) with its fixture drawn as a glowing panel, so every light
	// has a visible source. Unshadowed (cheap); the volumetric haze (SpawnLighting) shows their cones. Spacing and
	// strength are overridable (-SBLampSpacing= -SBLampCd=), and -SBPointLamps brings back the old even point lamps.
	const FShieldbreakMapLook& Look = ShieldbreakMapArt::GetLook(MapId);
	const bool bSpots = !FParse::Param(FCommandLine::Get(), TEXT("SBPointLamps"));
	// Spots: 24 m apart at 250 cd with an 18 m reach. Same gunmetal look as the old 17 m / 150 cd / 26 m grid in the
	// 2026-11-03 Keel comparison (R41), for about half the lamps and roughly 5 FPS back.
	float Spacing = bSpots ? 2400.f : 1300.f, Candelas = bSpots ? 250.f : 90.f;
	// Keel beauty pass (2026-12-23): a slightly tighter, stronger grid with a wide soft cone, so pools overlap into readable
	// rooms instead of hard discs on a black deck. -SBKeelOldLamps keeps the earlier lamps.
	const bool bKeelSoftLamps = bSpots && MapId == FName(TEXT("Keel")) && ShieldbreakArenaPrivate::KeelShellOn(MapId)
		&& !FParse::Param(FCommandLine::Get(), TEXT("SBKeelOldLamps"));
	if (bKeelSoftLamps)
	{
		Spacing = 2100.f;
		Candelas = 420.f;
	}
	const bool bSpireLighting = MapId == FName(TEXT("Spire")) && bSpots
		&& !FParse::Param(FCommandLine::Get(), TEXT("SBLegacySpirePanels"));
	if (bSpireLighting) Candelas = 2200.f;
	FParse::Value(FCommandLine::Get(), TEXT("SBLampSpacing="), Spacing);
	FParse::Value(FCommandLine::Get(), TEXT("SBLampCd="), Candelas);
	// How strongly each lamp lights the volumetric haze (its visible cone). -SBLampVol= to compare the cost.
	float VolumetricScattering = bSpots ? 1.5f : 0.f;
	FParse::Value(FCommandLine::Get(), TEXT("SBLampVol="), VolumetricScattering);
	// Spire's 22 m ceiling put the floor beyond the old 18 m lamp radius, leaving the cyan core to light
	// the whole room. Its neutral key light must actually reach the lower routes.
	float Reach = bSpireLighting ? 2800.f : bSpots ? 1800.f : Spacing * 1.9f;
	FParse::Value(FCommandLine::Get(), TEXT("SBLampRadius="), Reach);
	Spacing = FMath::Max(Spacing, 400.f);
	const float CeilingZ = static_cast<float>(Ceiling->Bounds.GetBox().Min.Z - GetActorLocation().Z);
	const float LampZ = CeilingZ - (bSpots ? 40.f : 120.f);
	const int32 CountX = FMath::Max(1, FMath::RoundToInt(2.0 * Layout.HalfExtent.X / Spacing));
	const int32 CountY = FMath::Max(1, FMath::RoundToInt(2.0 * Layout.HalfExtent.Y / Spacing));
	const bool bAdjustBreach = bKeelSoftLamps && CountX == 5 && CountY == 3 && ShieldbreakArenaPrivate::KeelRoughFixOn();
	UInstancedStaticMeshComponent* Fixtures = nullptr;
	UInstancedStaticMeshComponent* LampHousings = nullptr;
	bool bPackLampFixtures = false;
	// Loop 5: slim warm panels, all along the ship, and none glowing behind a landmark. Every light stays.
	const bool bDeclutter = ShieldbreakKeelLoop5Declutter::IsOn(MapId);
	const bool bArtifacts = ShieldbreakKeelArtifacts::IsOn(MapId);
	if (bSpots && CubeMesh && GlowMaterial)
	{
		Fixtures = AddDecoration<UInstancedStaticMeshComponent>(TEXT("LampFixture"), CubeMesh);
		Fixtures->SetCastShadow(false);
		if (UMaterialInstanceDynamic* MID = ApplySurface(Fixtures, TEXT("glow"), bDeclutter ? FLinearColor(1.f, 0.88f, 0.74f) : Look.InteriorLight))
		{
			// Restore the original output per unit area on the surviving slim panels.
			const bool bDimPanels = bDeclutter && !ShieldbreakKeelLoop5Visuals::BrightnessOn();
			MID->SetScalarParameterValue(TEXT("EmissiveStrength"), bDimPanels ? 3.5f : 9.f);
		}
		if (MapId == FName(TEXT("Spire")) && !FParse::Param(FCommandLine::Get(), TEXT("SBNoSpireArchitecture")))
		{
			if (UStaticMesh* Housing = ShieldbreakArt::Load<UStaticMesh>(TEXT("/Game/Shieldbreak/Art/Spire/SM_SB_Spire_LampHousing.SM_SB_Spire_LampHousing")))
			{
				LampHousings = AddDecoration<UInstancedStaticMeshComponent>(TEXT("LampHousing"), Housing);
				LampHousings->SetCastShadow(false);
				if (UMaterialInterface* Inset = ShieldbreakArt::Load<UMaterialInterface>(TEXT("/Game/Shieldbreak/Art/Spire/MI_SB_SpireInset.MI_SB_SpireInset")))
				{
					LampHousings->SetMaterial(0, Inset);
				}
			}
		}
		// Keel with the Fab Mechanic Base pack on this machine (local only, git-ignored): its ceiling lamp, with its own
		// emissive panel, replaces the plain glow slab. Without the pack (or -SBNoKeelPacks) the slab stays.
		if (MapId == FName(TEXT("Keel")) && !FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelPacks")))
		{
			if (UStaticMesh* PackLamp = ShieldbreakArt::Load<UStaticMesh>(
				TEXT("/Game/Modular_Scifi_Mechanic_Base/Mesh/SM/PROP/LAMP/SM_LAMP_01.SM_LAMP_01")))
			{
				LampHousings = AddDecoration<UInstancedStaticMeshComponent>(TEXT("LampHousing"), PackLamp);
				LampHousings->SetCastShadow(false);
				bPackLampFixtures = true;
			}
		}
	}
	int32 Lamps = 0;
	for (int32 IX = 0; IX < CountX; ++IX)
	{
		for (int32 IY = 0; IY < CountY; ++IY)
		{
			FVector At(-Layout.HalfExtent.X + (IX + 0.5) * 2.0 * Layout.HalfExtent.X / CountX,
				-Layout.HalfExtent.Y + (IY + 0.5) * 2.0 * Layout.HalfExtent.Y / CountY, LampZ);
			// View 23: the lamps at (+/-2080, 2400) graze the flared column heads and wash out the
			// wall at Y=2030. Move both fixtures and sources into the gaps between columns and torn ribs.
			const bool bBreachPair = bAdjustBreach && IY == 2 && (IX == 1 || IX == 3);
			if (bBreachPair)
			{
				At = FVector(IX == 1 ? -2400.0 : 2400.0, 2600.0, LampZ);
			}
			else if (bAdjustBreach && IX == 2 && IY == 2)
			{
				// Move the fixture and its spot together, clear of the Tourniquet hinge in a03 and a04.
				At.X -= 240.0;
			}
			// No margin on Z: the lamps hang 40 cm under the ceiling slab, so a 50 cm margin counted every lamp as inside
			// the ceiling and Keel had none at all (R38: "0 interior spot lamps"; its halls were lit only by the amber
			// trim's bounce light, which is why they read orange).
			const bool bInside = Layout.Blocks.ContainsByPredicate([&At](const FShieldbreakMapBlock& Block)
			{
				return At.X > Block.Min.X - 50.0 && At.X < Block.Max.X + 50.0 && At.Y > Block.Min.Y - 50.0 && At.Y < Block.Max.Y + 50.0
					&& At.Z > Block.Min.Z && At.Z < Block.Max.Z;
			});
			// Keel depth pass: the command canopies (x +-4300, y 0) hang a glossy lens 2-2.6 m under the ceiling, right under
			// a lamp; the lamp's source showed in it as a blown-out pink disc (batch 3-5 shots). The canopy's own downlights
			// light the flag deck instead.
			const bool bUnderCanopy = MapId == FName(TEXT("Keel")) && FMath::Abs(FMath::Abs(At.X) - 4300.0) < 600.0 && FMath::Abs(At.Y) < 700.0
				&& ShieldbreakArenaPrivate::KeelShellOn(MapId) && !FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelDepth"))
				&& ShieldbreakArenaPrivate::LoadKeelShell(TEXT("CommandCanopy")) != nullptr;
			// Keep the original light exclusions when B2 relocates the columns.
			// Otherwise the default grid gains two movable lights over Galleries.
			const bool bFormerColumn = (KeelLayoutFlags & SBKeelBit_B2_FlankBalcony)
				&& ((FMath::Abs(FMath::Abs(At.X) - 2050.0) < 200.0 && FMath::Abs(At.Y + 2500.0) < 200.0)
					|| (FMath::Abs(FMath::Abs(At.X) - 1800.0) < 250.0 && FMath::Abs(At.Y - 2450.0) < 200.0));
			if (bInside || bUnderCanopy || bFormerColumn)
			{
				continue;
			}
			ULocalLightComponent* Lamp = nullptr;
			if (bSpots)
			{
				USpotLightComponent* Spot = NewObject<USpotLightComponent>(this);
				Spot->SetRelativeRotation(FRotator(-90.f, 0.f, 0.f));
				Spot->SetInnerConeAngle(bKeelSoftLamps ? 4.f : 28.f);
				Spot->SetOuterConeAngle(bBreachPair ? 54.f : bKeelSoftLamps ? 72.f : 58.f);
				Spot->SetSourceRadius(bKeelSoftLamps ? 25.f : 60.f);
				if (bKeelSoftLamps)
				{
					// The source's own mirror image was the hard white disc on the deck and in the window glass; Lumen already
					// reflects the visible fixture.
					Spot->SetSoftSourceRadius(80.f);
					Spot->SetSpecularScale(bBreachPair ? 0.08f : 0.25f);
				}
				Lamp = Spot;
				if (Fixtures && !(bDeclutter && ShieldbreakKeelLoop5Declutter::HidesLampPanel(At, bArtifacts)))
				{
					const FRotator PanelTurn(0.f, !bDeclutter && (IX + IY) % 2 ? 90.f : 0.f, 0.f);
					// A 1.6 x 0.5 m light panel flush under the ceiling, turned a quarter on alternate rows.
					if (!bPackLampFixtures)
					{
						Fixtures->AddInstance(FTransform(PanelTurn, FVector(At.X, At.Y, CeilingZ - (bDeclutter ? 3.f : 6.f)),
							bDeclutter ? FVector(2.4f, 0.18f, 0.03f) : FVector(1.6f, 0.5f, 0.06f)));
					}
					if (LampHousings)
					{
						LampHousings->AddInstance(FTransform(PanelTurn,
							FVector(At.X, At.Y, CeilingZ - (bPackLampFixtures ? 61.f : 22.f)), FVector(1.f)));
					}
				}
			}
			else
			{
				UPointLightComponent* Point = NewObject<UPointLightComponent>(this);
				Point->SetSourceRadius(120.f);
				Lamp = Point;
			}
			Lamp->SetupAttachment(Root);
			Lamp->SetMobility(EComponentMobility::Movable);
			Lamp->SetRelativeLocation(At);
			Lamp->SetIntensityUnits(ELightUnits::Candelas);
			Lamp->SetIntensity(bBreachPair ? Candelas * 0.8f : Candelas);
			Lamp->SetAttenuationRadius(Reach);
			// Warm key against the cool fill and blue edge lines.
			Lamp->SetLightColor(bKeelSoftLamps ? FLinearColor(1.f, 0.88f, 0.74f) : Look.InteriorLight);
			const bool bSpireKeyShadow = bSpireLighting && !FParse::Param(FCommandLine::Get(), TEXT("SBLegacySpireCondenser"))
				&& !FParse::Param(FCommandLine::Get(), TEXT("SBNoSpireKeyShadows"))
				&& IY == CountY / 2 && (IX == CountX / 2 || IX + 1 == CountX / 2);
			Lamp->SetCastShadows(bSpireKeyShadow);
			Lamp->SetVolumetricScatteringIntensity(VolumetricScattering);
			Lamp->RegisterComponent();
			++Lamps;
		}
	}
	if (Fixtures)
	{
		Fixtures->RegisterComponent();
		AddInstanceComponent(Fixtures);
	}
	if (LampHousings)
	{
		LampHousings->RegisterComponent();
		AddInstanceComponent(LampHousings);
	}
	UE_LOG(LogShieldbreak, Log, TEXT("%s: enclosed, %d interior %s (%.0f cm grid, %.0f cd)."), *Layout.DisplayName, Lamps,
		bSpots ? TEXT("spot lamps") : TEXT("point lamps"), Spacing, Candelas);
}

void AShieldbreakArena::BuildSpireHeroLights()
{
	if (MapId != FName(TEXT("Spire")) || !Ceiling || GetNetMode() == NM_DedicatedServer
		|| FParse::Param(FCommandLine::Get(), TEXT("SBLegacySpireCondenser"))
		|| FParse::Param(FCommandLine::Get(), TEXT("SBNoSpireHeroLights"))
		|| FParse::Param(FCommandLine::Get(), TEXT("SBNoMapArt")))
	{
		return;
	}
	const double CeilingZ = Ceiling->Bounds.GetBox().Min.Z - GetActorLocation().Z;
	for (const double Angle : { 0.0, 120.0, 240.0 })
	{
		const double Radians = FMath::DegreesToRadians(Angle);
		const FVector Housing(840.0 * FMath::Cos(Radians), 840.0 * FMath::Sin(Radians), CeilingZ - 210.0);
		const FVector Direction = (FVector(0.0, 0.0, CeilingZ - 110.0) - Housing).GetSafeNormal();
		auto* Projector = NewObject<USpotLightComponent>(this);
		Projector->SetupAttachment(Root);
		Projector->SetMobility(EComponentMobility::Movable);
		// Forty cm puts the source just in front of the modeled barrel/lens, rather than inside its shadow.
		Projector->SetRelativeLocation(Housing + Direction * 40.0);
		Projector->SetRelativeRotation(Direction.Rotation());
		Projector->SetInnerConeAngle(24.f);
		Projector->SetOuterConeAngle(42.f);
		Projector->SetSourceRadius(8.f);
		Projector->SetIntensityUnits(ELightUnits::Candelas);
		Projector->SetIntensity(400.f);
		Projector->SetAttenuationRadius(1400.f);
		Projector->SetLightColor(FLinearColor(0.90f, 0.94f, 1.f));
		Projector->SetCastShadows(true);
		Projector->SetVolumetricScatteringIntensity(0.f);
		Projector->RegisterComponent();
		AddInstanceComponent(Projector);
	}
	UE_LOG(LogShieldbreak, Log, TEXT("Spire condenser V2: three shadowed practical projectors, 400 cd / 14 m, no volumetric scattering."));
}

void AShieldbreakArena::BuildSpawnPoints()
{
	const FTransform& ToWorld = GetActorTransform();
	SpawnTransforms.Reset();
	for (const FVector& Feet : Layout.Spawns)
	{
		// Face the middle of the map.
		const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(-Feet.Y, -Feet.X));
		SpawnTransforms.Add(FTransform(FRotator(0.f, Yaw, 0.f), ToWorld.TransformPosition(Feet)));
	}

	FlagLocations[0] = ToWorld.TransformPosition(Layout.FlagLocations[0]);
	FlagLocations[1] = ToWorld.TransformPosition(Layout.FlagLocations[1]);
	HillLocations.Reset();
	for (const FVector& Hill : Layout.HillLocations)
	{
		HillLocations.Add(ToWorld.TransformPosition(Hill));
	}
	BallLocation = ToWorld.TransformPosition(Layout.BallLocation);

	PickupLocations.Reset();
	for (const FShieldbreakMapWeapon& Weapon : Layout.Weapons)
	{
		PickupLocations.Add(ToWorld.TransformPosition(Weapon.Location));
	}
	for (const FShieldbreakMapPowerup& Powerup : Layout.Powerups)
	{
		PickupLocations.Add(ToWorld.TransformPosition(Powerup.Location));
	}
}

void AShieldbreakArena::SpawnLifts()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	for (const FShieldbreakMapLift& LiftData : Layout.Lifts)
	{
		const FVector Base = GetActorTransform().TransformPosition(LiftData.Base);
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Params.ObjectFlags |= RF_Transient;
		Params.bDeferConstruction = true;
		if (AShieldbreakGravLift* Lift = World->SpawnActor<AShieldbreakGravLift>(AShieldbreakGravLift::StaticClass(), Base + FVector(0.f, 0.f, 60.f), FRotator::ZeroRotator, Params))
		{
			Lift->SetTarget(GetActorTransform().TransformPosition(LiftData.Target));
			Lift->FinishSpawning(FTransform(FRotator::ZeroRotator, Base + FVector(0.f, 0.f, 60.f)));
		}
	}
}

// ---- Lighting ----

void AShieldbreakArena::SpawnLighting()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Params.ObjectFlags |= RF_Transient;
	// Owned by the arena so EndPlay can take them down when the menu backdrop swaps maps.
	Params.Owner = this;

	// Light levels, overridable on the command line (-SBSun= -SBFill= -SBSky=) so the PC can compare settings in one batch.
	// PC comparison (2026-10-22, Keel): sky 6 lifted the shaded walls from black to readable grey; a stronger fill (5) made
	// them darker (exposure adapts to the brighter lit faces), so the sky light carries the ambient.
	// Lumen (on by default since the desktop's RTX 2080 Ti became the build machine; -SBNoLumen for the old look) bounces
	// the sun itself, so the fill light goes and the sky light drops to a natural level.
	const bool bLumen = ShieldbreakArenaPrivate::UsesLumen();
	float SunIntensity = 8.f, FillIntensity = bLumen ? 0.f : 1.5f, SkyIntensity = bLumen ? 3.f : 6.f;
	// Keel's alien look: a dimmer sky light, so the rooms get depth from their own lamps and glows (lx1 comparison).
	// Keel shell look (2026-11-25): lower still, so a room with no lamp in it stays dark and the glows, lamps and glossy
	// highlights carry it (docs/KEEL_SHELL_KIT.md). -SBSky= still overrides; -SBNoKeelShell keeps 1.5.
	const bool bKeelShell = ShieldbreakArenaPrivate::KeelShellOn(MapId);
	if (MapId == FName(TEXT("Keel")) && bLumen && !FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelAlienSlice")))
	{
		SkyIntensity = bKeelShell ? 1.f : 1.5f;
	}
	FParse::Value(FCommandLine::Get(), TEXT("SBSun="), SunIntensity);
	FParse::Value(FCommandLine::Get(), TEXT("SBFill="), FillIntensity);
	FParse::Value(FCommandLine::Get(), TEXT("SBSky="), SkyIntensity);

	if (ADirectionalLight* Sun = World->SpawnActor<ADirectionalLight>(ADirectionalLight::StaticClass(), FVector(0.f, 0.f, 3000.f), Layout.SunRotation, Params))
	{
		if (UDirectionalLightComponent* SunLight = Cast<UDirectionalLightComponent>(Sun->GetLightComponent()))
		{
			SunLight->SetMobility(EComponentMobility::Movable);
			SunLight->SetIntensity(SunIntensity);
			SunLight->SetAtmosphereSunLight(true);
			SunLight->SetForwardShadingPriority(1); // the sun, not the fill, drives fog and translucency
			SunLight->SetCastShadows(true);
			// Enclosed maps: the roof keeps the sun out anyway; its shadows (cascades and distance-field shadows over
			// the whole interior) cost about 0.5 ms for no light. -SBIndoorSun keeps it for comparisons.
			if (Layout.bIndoor && !FParse::Param(FCommandLine::Get(), TEXT("SBIndoorSun")))
			{
				SunLight->SetIntensity(0.f);
				SunLight->SetCastShadows(false);
			}
			// Scanned-terrain maps: the fitted Nanite rocks in every cascade cost 1.1-1.3 ms of shadow depths (R15
			// profile). Two cascades over the arena itself, and distance-field shadows (Lumen already builds the
			// fields) past that. -SBSunCascades=, -SBSunShadowDist= and -SBNoSunDF for comparisons. The scanned-art
			// maps (Sanctum: Nanite cliffs, trees and carved blocks) had the same cost and more: 3.2 ms of shadow
			// depths on an 8192x2048 atlas (R44 profile). -SBFullSunShadows keeps the engine default there.
			else if (ShieldbreakMapArt::TerrainScanReady(MapId)
				|| (ShieldbreakMapArt::GetLook(MapId).bScan && !FParse::Param(FCommandLine::Get(), TEXT("SBNoScan"))
					&& !FParse::Param(FCommandLine::Get(), TEXT("SBFullSunShadows"))))
			{
				int32 Cascades = 2;
				float ShadowDistance = 6000.f;
				FParse::Value(FCommandLine::Get(), TEXT("SBSunCascades="), Cascades);
				FParse::Value(FCommandLine::Get(), TEXT("SBSunShadowDist="), ShadowDistance);
				SunLight->SetDynamicShadowCascades(Cascades);
				SunLight->SetDynamicShadowDistanceMovableLight(ShadowDistance);
				if (!FParse::Param(FCommandLine::Get(), TEXT("SBNoSunDF")))
				{
					SunLight->bUseRayTracedDistanceFieldShadows = true;
					SunLight->DistanceFieldShadowDistance = 25000.f;
					SunLight->MarkRenderStateDirty();
				}
			}
		}
	}

	// Fill light from the opposite side, no shadows: on low scalability (the Iris Xe laptop) Lumen GI and the sky
	// light's real-time capture contribute little, so faces turned away from the sun rendered nearly black.
	const FRotator FillRotation(-25.f, Layout.SunRotation.Yaw + 180.f, 0.f);
	if (ADirectionalLight* Fill = World->SpawnActor<ADirectionalLight>(ADirectionalLight::StaticClass(), FVector(0.f, 0.f, 3000.f), FillRotation, Params))
	{
		if (UDirectionalLightComponent* FillLight = Cast<UDirectionalLightComponent>(Fill->GetLightComponent()))
		{
			FillLight->SetMobility(EComponentMobility::Movable);
			FillLight->SetIntensity(FillIntensity);
			FillLight->SetLightColor(FLinearColor(0.75f, 0.85f, 1.f));
			FillLight->SetAtmosphereSunLight(false);
			FillLight->SetCastShadows(false);
		}
	}

	const bool bScannedSky = (ShieldbreakMapArt::GetLook(MapId).bScan && !FParse::Param(FCommandLine::Get(), TEXT("SBNoScan")))
		|| ShieldbreakMapArt::TerrainScanReady(MapId);
	const bool bWantClouds = bScannedSky && !FParse::Param(FCommandLine::Get(), TEXT("SBNoClouds"))
		&& (ShieldbreakMapArt::GetLook(MapId).bClouds || FParse::Param(FCommandLine::Get(), TEXT("SBClouds")));
	if (ASkyAtmosphere* Atmosphere = World->SpawnActor<ASkyAtmosphere>(ASkyAtmosphere::StaticClass(), FTransform::Identity, Params))
	{
		// A scanned map without clouds (Creekbed): more aerosol haze and a tighter sun glow, so the sky has a bright
		// band at the horizon and a halo round the sun instead of a flat gradient. Free next to the cloud layer.
		// -SBNoSkyHaze keeps the engine default for comparisons.
		USkyAtmosphereComponent* Air = Atmosphere->FindComponentByClass<USkyAtmosphereComponent>();
		if (Air && bScannedSky && !bWantClouds && !FParse::Param(FCommandLine::Get(), TEXT("SBNoSkyHaze")))
		{
			Air->SetMieScatteringScale(0.008f); // engine default 0.004
			Air->SetMieAnisotropy(0.85f);
			Air->SetMieExponentialDistribution(1.6f);
		}
	}

	// The scanned maps get a sky of real clouds (the engine's volumetric cloud layer) instead of a bare gradient,
	// except where the map's look turns them off. -SBNoClouds turns them off for comparisons, -SBClouds forces them on.
	if (bWantClouds)
	{
		if (AVolumetricCloud* Clouds = World->SpawnActor<AVolumetricCloud>(AVolumetricCloud::StaticClass(), FTransform::Identity, Params))
		{
			UVolumetricCloudComponent* CloudLayer = Clouds->FindComponentByClass<UVolumetricCloudComponent>();
			// Out of the real-time sky capture: rendering the clouds into the sky light's cube faces cost up to 1.5 ms
			// on the frames that recapture (R16 Creekbed profile); the sky light barely changes without them.
			// -SBCloudsInSkyLight keeps them in.
			if (CloudLayer && !FParse::Param(FCommandLine::Get(), TEXT("SBCloudsInSkyLight")))
			{
				CloudLayer->bVisibleInRealTimeSkyCaptures = false;
				CloudLayer->MarkRenderStateDirty();
			}
			UE_LOG(LogShieldbreak, Log, TEXT("Sky: volumetric clouds%s."), CloudLayer ? TEXT("") : TEXT(" (no component)"));
		}
	}

	if (ASkyLight* Sky = World->SpawnActor<ASkyLight>(ASkyLight::StaticClass(), FVector(0.f, 0.f, 2000.f), FRotator::ZeroRotator, Params))
	{
		if (USkyLightComponent* SkyComponent = Sky->GetLightComponent())
		{
			SkyComponent->SetMobility(EComponentMobility::Movable);
			SkyComponent->bRealTimeCapture = true;
			SkyComponent->SetIntensity(SkyIntensity);
			// The ground under the map is just as lit as the sky, so undersides and overhangs aren't black either.
			SkyComponent->bLowerHemisphereIsBlack = false;
			SkyComponent->SetLowerHemisphereColor(FLinearColor(0.35f, 0.33f, 0.3f));
			SkyComponent->RecaptureSky();

			// PC finding (2026-10-22): shaded walls stay near-black from startup, but turn a readable blue-grey as soon as
			// any renderer cvar with a recreate-render-state sink is set mid-match (even to its current value); timed
			// RecaptureSky() calls alone didn't help. So once the arena and the first players exist, recreate every
			// component's render state the way that cvar does, then recapture the sky. A one-off hitch at load.
			// -SBNoSkyRecapture keeps the old behaviour for comparison; -SBRecreateAt=<s> moves it (default 1.5 s).
			if (!FParse::Param(FCommandLine::Get(), TEXT("SBNoSkyRecapture")))
			{
				float RecreateDelay = 1.5f;
				FParse::Value(FCommandLine::Get(), TEXT("SBRecreateAt="), RecreateDelay);
				TWeakObjectPtr<USkyLightComponent> WeakSky = SkyComponent;
				FTimerHandle Handle;
				World->GetTimerManager().SetTimer(Handle, [WeakSky]()
				{
					{
						FGlobalComponentRecreateRenderStateContext Recreate;
					}
					if (USkyLightComponent* Component = WeakSky.Get())
					{
						Component->RecaptureSky();
					}
					UE_LOG(LogShieldbreak, Log, TEXT("Lighting: recreated render state and recaptured the sky."));
				}, FMath::Max(RecreateDelay, 0.1f), false);
			}
		}
	}

	if (AExponentialHeightFog* Fog = World->SpawnActor<AExponentialHeightFog>(AExponentialHeightFog::StaticClass(), FVector(0.f, 0.f, Layout.FloorZ - 200.f), FRotator::ZeroRotator, Params))
	{
		if (UExponentialHeightFogComponent* FogComponent = Fog->GetComponent())
		{
			FogComponent->SetFogDensity(Layout.FogDensity);
			// Haze starting past the arena so the playspace stays crisp and the backdrop fades.
			// Each map's own haze colour (ShieldbreakMapArt::GetLook).
			FogComponent->SetFogInscatteringColor(ShieldbreakMapArt::GetLook(MapId).Haze);
			FogComponent->SetFogHeightFalloff(0.08f);
			FogComponent->SetStartDistance(4000.f);
			// Enclosed maps: a thin volumetric haze from the start, so the lamps' cones show as shafts of light in the
			// dusty air. -SBNoVolFog for before/after and frame-time comparisons.
			if (Layout.bIndoor && !FParse::Param(FCommandLine::Get(), TEXT("SBNoVolFog")))
			{
				// Neutral, dim haze: the map's warm outdoor haze colour tinted every surface orange from start 0.
				FogComponent->SetFogInscatteringColor(FLinearColor(0.05f, 0.055f, 0.065f));
				FogComponent->SetVolumetricFogAlbedo(FColor(200, 205, 215));
				// The alien ship (default) also takes the violet haze: the glows and lamp cones read as purple air, as in
				// Midship. -SBKeelNeutralHaze keeps the grey haze.
				if (MapId == FName(TEXT("Keel")) && (FParse::Param(FCommandLine::Get(), TEXT("SBKeelAlienLook"))
					|| (!FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelAlienSlice")) && !FParse::Param(FCommandLine::Get(), TEXT("SBKeelNeutralHaze")))))
				{
					// Alien look: a violet haze that catches the teal lamps and the reactor glow as shafts.
					FogComponent->SetFogInscatteringColor(FLinearColor(0.045f, 0.02f, 0.07f));
					FogComponent->SetVolumetricFogAlbedo(FColor(185, 140, 235));
					FogComponent->SetVolumetricFogExtinctionScale(1.6f);
				}
				FogComponent->SetVolumetricFog(true);
				FogComponent->SetVolumetricFogScatteringDistribution(0.5f);
				FogComponent->SetVolumetricFogExtinctionScale(1.f);
				FogComponent->SetVolumetricFogDistance(5000.f);
				FogComponent->SetStartDistance(0.f);
				FogComponent->SetFogDensity(Layout.FogDensity * 1.5f);
				FogComponent->SetFogHeightFalloff(0.001f);
				// Keel's hull pass (2026-11-21): no volumetric haze on the alien ship. The purple air washed out the new
				// hull's contrast (a neon wash) and cost ~3% of the frame; a thin height fog keeps the depth.
				// -SBKeelVolumetricHaze brings it back.
				if (MapId == FName(TEXT("Keel")) && !FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelAlienSlice"))
					&& !FParse::Param(FCommandLine::Get(), TEXT("SBKeelVolumetricHaze")))
				{
					FogComponent->SetVolumetricFog(false);
					FogComponent->SetFogDensity(Layout.FogDensity * 0.8f);
					FogComponent->SetFogInscatteringColor(FLinearColor(0.02f, 0.012f, 0.03f));
					FogComponent->SetStartDistance(1500.f);
				}
			}
		}
	}

	// A light grade: some bloom for the trim and glow, a touch more saturation and contrast, and a soft vignette.
	// The same unbound volume switches on Lumen bounce light and reflections (the project default is off).
	if (APostProcessVolume* Grade = World->SpawnActor<APostProcessVolume>(APostProcessVolume::StaticClass(), FTransform::Identity, Params))
	{
		Grade->bUnbound = true;
		FPostProcessSettings& Settings = Grade->Settings;
		const bool bKeelFill = bLumen && bKeelShell && ShieldbreakKeelLoop5Declutter::IsOn(MapId) && ShieldbreakKeelLoop5Visuals::BrightnessOn();
		if (bLumen)
		{
			Settings.bOverride_DynamicGlobalIlluminationMethod = true;
			Settings.DynamicGlobalIlluminationMethod = EDynamicGlobalIlluminationMethod::Lumen;
			Settings.bOverride_ReflectionMethod = true;
			Settings.ReflectionMethod = EReflectionMethod::Lumen;
			// Keel FPS recovery (2026-12-28, docs/KEEL_FPS_RECOVERY.md). -SBNoKeelFpsTrim restores the engine defaults for both.
			if (bKeelShell && !FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelFpsTrim")))
			{
				// The graphite hull averages roughness 0.40, right on Lumen's default 0.4 cut-off, so about half of it traced
				// reflection rays that had mostly faded out. 0.38 drops most of those; the polished deck (0.28)
				// and purple armour (0.34) still trace. -SBKeelReflectRough=<x> to tune.
				float ReflectRough = 0.38f;
				FParse::Value(FCommandLine::Get(), TEXT("SBKeelReflectRough="), ReflectRough);
				Settings.bOverride_LumenMaxRoughnessToTraceReflections = true;
				Settings.LumenMaxRoughnessToTraceReflections = FMath::Clamp(ReflectRough, 0.f, 1.f);
				// Keel's lamps never move, so its bounce light can refresh at half rate. Direct light is unaffected; only the
				// bounce from flashes and explosions lags a little. -SBKeelBounceSpeed=<x> to tune (1 = engine default).
				float BounceSpeed = 0.5f;
				FParse::Value(FCommandLine::Get(), TEXT("SBKeelBounceSpeed="), BounceSpeed);
				Settings.bOverride_LumenSceneLightingUpdateSpeed = true;
				Settings.LumenSceneLightingUpdateSpeed = FMath::Clamp(BounceSpeed, 0.5f, 4.f);
				UE_LOG(LogShieldbreak, Log, TEXT("Keel FPS trim: reflections trace below roughness %.2f, bounce light speed %.2f."),
					Settings.LumenMaxRoughnessToTraceReflections, Settings.LumenSceneLightingUpdateSpeed);
			}
			// Boost bounce under overhangs on scanned maps and replace lost emissive area in Keel's
			// open vault. Keep the locked exposure and direct downlight pools. -SBIndirect=<scale> to tune.
			if (bKeelFill || (ShieldbreakMapArt::GetLook(MapId).bScan && !FParse::Param(FCommandLine::Get(), TEXT("SBNoScan")))
				|| ShieldbreakMapArt::TerrainScanReady(MapId))
			{
				float Indirect = 1.8f;
				FParse::Value(FCommandLine::Get(), TEXT("SBIndirect="), Indirect);
				Settings.bOverride_IndirectLightingIntensity = true;
				Settings.IndirectLightingIntensity = Indirect;
			}
		}
		if (!FParse::Param(FCommandLine::Get(), TEXT("SBNoGrade")))
		{
			Settings.bOverride_BloomIntensity = true;
			Settings.BloomIntensity = 0.9f;
			Settings.bOverride_BloomThreshold = true;
			Settings.BloomThreshold = 1.2f;
			Settings.bOverride_ColorSaturation = true;
			Settings.ColorSaturation = FVector4(1.12f, 1.12f, 1.12f, 1.f);
			Settings.bOverride_ColorContrast = true;
			Settings.ColorContrast = FVector4(1.06f, 1.06f, 1.06f, 1.f);
			Settings.bOverride_VignetteIntensity = true;
			Settings.VignetteIntensity = 0.35f;
			if (MapId == FName(TEXT("Keel")) && FParse::Param(FCommandLine::Get(), TEXT("SBKeelAlienLook")))
			{
				// Alien look: saturated and contrasty, shadows pushed toward violet and teal, highlights a touch warm,
				// and more bloom so the trim and glow read as light sources.
				Settings.ColorSaturation = FVector4(1.35f, 1.35f, 1.35f, 1.f);
				Settings.ColorContrast = FVector4(1.18f, 1.18f, 1.18f, 1.f);
				Settings.bOverride_ColorGammaShadows = true;
				Settings.ColorGammaShadows = FVector4(0.94f, 0.96f, 1.12f, 1.f);
				Settings.bOverride_ColorGainShadows = true;
				Settings.ColorGainShadows = FVector4(0.85f, 0.85f, 1.05f, 1.f);
				Settings.bOverride_ColorGainHighlights = true;
				Settings.ColorGainHighlights = FVector4(1.04f, 1.0f, 0.98f, 1.f);
				Settings.BloomIntensity = 1.4f;
				Settings.BloomThreshold = 0.8f;
				Settings.VignetteIntensity = 0.45f;
			}
			else if (bKeelFill)
			{
				// Lift detail between the pools without raising exposure on the lit deck or the trim.
				Settings.bOverride_ColorGammaShadows = true;
				Settings.ColorGammaShadows = FVector4(1.18f, 1.18f, 1.18f, 1.f);
			}
			// The first shots read washed out (pale walls and floors in full sun): pull exposure down a little.
			// -SBExposure=<stops> overrides it for comparisons.
			float ExposureBias = MapId == FName(TEXT("Keel")) && !FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelAlienSlice")) ? -1.1f : -0.4f;
			// Keel shell look: exposure locked (min = max), so the eye no longer lifts a dark room back to mid grey; dark
			// rooms stay dark and lit ones read brighter. -SBKeelShellEV=<EV100> sets the lock (-3 chosen on the desktop
			// 2026-11-25: 1.5 and -1 read near black), -SBKeelShellAutoExposure keeps
			// auto exposure with the shell. The lock replaces the -1.1 bias; -SBExposure= still adds one.
			const bool bLockExposure = bKeelShell && !FParse::Param(FCommandLine::Get(), TEXT("SBKeelShellAutoExposure"));
			if (bLockExposure)
			{
				float LockEV = -4.1f;   // beauty pass: graphite hull is darker than the old lilac
				FParse::Value(FCommandLine::Get(), TEXT("SBKeelShellEV="), LockEV);
				ExposureBias = 0.f;
				Settings.bOverride_AutoExposureMinBrightness = true;
				Settings.AutoExposureMinBrightness = LockEV;
				Settings.bOverride_AutoExposureMaxBrightness = true;
				Settings.AutoExposureMaxBrightness = LockEV;
			}
			FParse::Value(FCommandLine::Get(), TEXT("SBExposure="), ExposureBias);
			Settings.bOverride_AutoExposureBias = true;
			Settings.AutoExposureBias = ExposureBias;
			// -SBExposureMin=<EV100>: the darkest scene the eye adapts to, so stepping out from under cover does not
			// blow the daylight out (being tuned on Sanctum).
			float MinEV = 0.f;
			if (FParse::Value(FCommandLine::Get(), TEXT("SBExposureMin="), MinEV))
			{
				Settings.bOverride_AutoExposureMinBrightness = true;
				Settings.AutoExposureMinBrightness = MinEV;
			}
		}
	}
}

// ---- Pickups ----

void AShieldbreakArena::SpawnPickups()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Params.ObjectFlags |= RF_Transient;

	for (const FShieldbreakMapWeapon& Spot : Layout.Weapons)
	{
		const FVector Location = GetActorTransform().TransformPosition(Spot.Location);
		if (AShieldbreakWeaponPickup* Pickup = World->SpawnActor<AShieldbreakWeaponPickup>(AShieldbreakWeaponPickup::StaticClass(), Location, FRotator::ZeroRotator, Params))
		{
			Pickup->SetWeaponClass(Spot.WeaponClass);
			Pickup->RespawnTime = Spot.RespawnTime;
			if (Spot.AmmoGrant > 0)
			{
				Pickup->AmmoGrant = Spot.AmmoGrant;
			}
		}
	}

	for (const FShieldbreakMapPowerup& Spot : Layout.Powerups)
	{
		const FVector Location = GetActorTransform().TransformPosition(Spot.Location);
		if (AShieldbreakPowerup* Powerup = World->SpawnActor<AShieldbreakPowerup>(AShieldbreakPowerup::StaticClass(), Location, FRotator::ZeroRotator, Params))
		{
			Powerup->SetType(Spot.Type);
			Powerup->RespawnTime = Spot.RespawnTime;
		}
	}
}

// ---- Bot navigation ----

const TArray<int32>& AShieldbreakArena::GetWaypointNeighbors(int32 Index) const
{
	return WaypointLinks.IsValidIndex(Index) ? WaypointLinks[Index] : ShieldbreakArenaPrivate::EmptyNeighbors;
}

bool AShieldbreakArena::IsLinkWalkable(const FVector& From, const FVector& To) const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}

	// From/To are feet positions. Clear at knee and chest height...
	FCollisionQueryParams Params(SCENE_QUERY_STAT(ShieldbreakWaypointLink), false);
	FHitResult Hit;
	for (const float Lift : { 55.f, 130.f })
	{
		if (World->LineTraceSingleByObjectType(Hit, From + FVector(0.f, 0.f, Lift), To + FVector(0.f, 0.f, Lift), FCollisionObjectQueryParams(ECC_WorldStatic), Params))
		{
			return false;
		}
	}

	// ...and solid ground all along, never far below the straight line (no gaps or drops).
	const float Distance = static_cast<float>(FVector::Dist2D(From, To));
	const int32 Samples = FMath::Max(2, FMath::CeilToInt(Distance / 100.f));
	for (int32 Step = 1; Step < Samples; ++Step)
	{
		const FVector Point = FMath::Lerp(From, To, static_cast<float>(Step) / Samples);
		if (!World->LineTraceSingleByObjectType(Hit, Point + FVector(0.f, 0.f, 60.f), Point - FVector(0.f, 0.f, 90.f), FCollisionObjectQueryParams(ECC_WorldStatic), Params))
		{
			return false;
		}
	}
	return true;
}

bool AShieldbreakArena::IsDropLink(const FVector& From, const FVector& To) const
{
	const UWorld* World = GetWorld();
	const float Drop = static_cast<float>(From.Z - To.Z);
	if (!World || Drop < 60.f || Drop > ShieldbreakArenaPrivate::MaxDropHeight || FVector::Dist2D(From, To) > 500.f)
	{
		return false;
	}

	// Walk off at chest height toward the spot above To, then fall straight down onto it.
	FCollisionQueryParams Params(SCENE_QUERY_STAT(ShieldbreakWaypointDrop), false);
	FHitResult Hit;
	const FVector Above(To.X, To.Y, From.Z + 130.f);
	if (World->LineTraceSingleByObjectType(Hit, From + FVector(0.f, 0.f, 130.f), Above, FCollisionObjectQueryParams(ECC_WorldStatic), Params))
	{
		return false;
	}
	return !World->LineTraceSingleByObjectType(Hit, Above, To + FVector(0.f, 0.f, 40.f), FCollisionObjectQueryParams(ECC_WorldStatic), Params);
}

void AShieldbreakArena::AddLink(int32 From, int32 To)
{
	WaypointLinks[From].AddUnique(To);
}

void AShieldbreakArena::BuildWaypointGraph()
{
	using namespace ShieldbreakArenaPrivate;

	if (bGraphBuilt)
	{
		return;
	}
	bGraphBuilt = true;

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	// Scan a grid over the map and drop a node on every walkable surface in each column (floor, platforms,
	// bridges, ramps), as long as a standing capsule fits. Works for any layout without hand-placed nodes.
	const FTransform& ToWorld = GetActorTransform();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(ShieldbreakWaypointGrid), false);
	const FCollisionShape Capsule = FCollisionShape::MakeCapsule(38.f, 90.f);
	TArray<FVector> Feet;

	// Bots choose random waypoints to roam to, but cannot plan a skill jump.
	// Keep scanning below cover without making its top a destination.
	TArray<const UPrimitiveComponent*> JumpCover;
	if (KeelLayoutFlags & (SBKeelBit_B4_CoverFlag | SBKeelBit_B5_SkillJumps))
	{
		for (int32 Index = 0; Index < Layout.Blocks.Num(); ++Index)
		{
			if (Layout.Blocks[Index].Style == FName(TEXT("cover")) && Pieces.IsValidIndex(Index))
			{
				JumpCover.Add(Pieces[Index].Get());
			}
		}
	}

	const float HalfX = static_cast<float>(Layout.HalfExtent.X) - 120.f;
	const float HalfY = static_cast<float>(Layout.HalfExtent.Y) - 120.f;
	// Center Keel's grid to sample the middle of both narrow crane arms at Y = 0.
	const bool bCenterGrid = MapId == FName(TEXT("Keel")) && !FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelCenteredNav"));
	const float GridHalfX = bCenterGrid ? FMath::FloorToInt(HalfX / NavGridStep) * NavGridStep : HalfX;
	const float GridHalfY = bCenterGrid ? FMath::FloorToInt(HalfY / NavGridStep) * NavGridStep : HalfY;
	for (float X = -GridHalfX; X <= GridHalfX; X += NavGridStep)
	{
		for (float Y = -GridHalfY; Y <= GridHalfY; Y += NavGridStep)
		{
			float TopZ = Layout.MaxZ;
			for (int32 Guard = 0; Guard < 200 && TopZ > Layout.FloorZ - 50.f; ++Guard)
			{
				FHitResult Hit;
				const FVector Start = ToWorld.TransformPosition(FVector(X, Y, TopZ));
				const FVector End = ToWorld.TransformPosition(FVector(X, Y, Layout.FloorZ - 60.f));
				if (!World->LineTraceSingleByObjectType(Hit, Start, End, FCollisionObjectQueryParams(ECC_WorldStatic), Params))
				{
					break;
				}
				if (Hit.bStartPenetrating)
				{
					TopZ -= 20.f; // started inside a block: step down through it
					continue;
				}

				const FVector Surface = Hit.ImpactPoint;
				const bool bWalkable = Hit.ImpactNormal.Z >= 0.7f;
				const bool bFits = !World->OverlapAnyTestByObjectType(Surface + FVector(0.f, 0.f, 97.f), FQuat::Identity,
					FCollisionObjectQueryParams(ECC_WorldStatic), Capsule, Params);
				if (bWalkable && bFits && !JumpCover.Contains(Hit.GetComponent()))
				{
					Feet.Add(Surface);
				}
				TopZ = static_cast<float>(ToWorld.InverseTransformPosition(Surface).Z) - 5.f;
			}
		}
	}

	// The 300 cm rear deck lies entirely beyond the last centered grid column
	// (|x| = 4800). Sample its spine on both sides of the shared landing.
	if (KeelLayoutFlags & SBKeelBit_B1_Overwatch)
	{
		for (const double X : { -1.0, 1.0 })
		{
			for (int32 Row = -6; Row <= 6; ++Row)
			{
				const FVector Foot = ToWorld.TransformPosition(FVector(X * 5050, Row * NavGridStep, 700));
				if (!World->OverlapAnyTestByObjectType(Foot + FVector(0, 0, 97), FQuat::Identity,
					FCollisionObjectQueryParams(ECC_WorldStatic), Capsule, Params))
				{
					Feet.Add(Foot);
				}
			}
		}
	}

	// Lift pads and landings are nodes too, so lifts can be one-way links.
	TArray<TPair<int32, int32>> LiftNodes;
	for (const FShieldbreakMapLift& LiftData : Layout.Lifts)
	{
		const int32 BaseIndex = Feet.Add(ToWorld.TransformPosition(LiftData.Base));
		const int32 TargetIndex = Feet.Add(ToWorld.TransformPosition(LiftData.Target));
		LiftNodes.Add(TPair<int32, int32>(BaseIndex, TargetIndex));
	}

	Waypoints.Reset(Feet.Num());
	for (const FVector& Foot : Feet)
	{
		Waypoints.Add(Foot + FVector(0.f, 0.f, WaypointLift));
	}

	WaypointLinks.Reset();
	WaypointLinks.SetNum(Waypoints.Num());
	int32 WalkLinks = 0;
	int32 DropLinks = 0;
	for (int32 A = 0; A < Feet.Num(); ++A)
	{
		for (int32 B = A + 1; B < Feet.Num(); ++B)
		{
			const double Distance2D = FVector::Dist2D(Feet[A], Feet[B]);
			if (Distance2D > MaxLinkDistance)
			{
				continue;
			}
			const double Rise = FMath::Abs(Feet[A].Z - Feet[B].Z);
			// Walkable both ways: no steeper than ~33 degrees on average and clear all along.
			if (Rise <= 0.65 * Distance2D + 20.0 && IsLinkWalkable(Feet[A], Feet[B]))
			{
				AddLink(A, B);
				AddLink(B, A);
				++WalkLinks;
				continue;
			}
			// Otherwise, possibly a one-way drop off a ledge.
			if (IsDropLink(Feet[A], Feet[B]))
			{
				AddLink(A, B);
				++DropLinks;
			}
			else if (IsDropLink(Feet[B], Feet[A]))
			{
				AddLink(B, A);
				++DropLinks;
			}
		}
	}
	for (const TPair<int32, int32>& Lift : LiftNodes)
	{
		AddLink(Lift.Key, Lift.Value);
	}

	UE_LOG(LogShieldbreak, Log, TEXT("%s waypoint graph: %d nodes, %d walk links, %d drop links, %d lifts."),
		*Layout.DisplayName, Waypoints.Num(), WalkLinks, DropLinks, LiftNodes.Num());
}

int32 AShieldbreakArena::FindNearestWaypoint(const FVector& Location, bool bRequireLineOfSight) const
{
	const UWorld* World = GetWorld();
	int32 Best = INDEX_NONE;
	double BestScore = TNumericLimits<double>::Max();

	for (int32 Index = 0; Index < Waypoints.Num(); ++Index)
	{
		const FVector Delta = Waypoints[Index] - Location;
		// Height differences count triple so we prefer nodes on our own level.
		const double Score = FVector(Delta.X, Delta.Y, Delta.Z * 3.0).SizeSquared();
		if (Score >= BestScore)
		{
			continue;
		}
		if (bRequireLineOfSight && World)
		{
			FHitResult Hit;
			FCollisionQueryParams Params(SCENE_QUERY_STAT(ShieldbreakNearestWaypoint), false);
			if (World->LineTraceSingleByObjectType(Hit, Location, Waypoints[Index], FCollisionObjectQueryParams(ECC_WorldStatic), Params))
			{
				continue;
			}
		}
		Best = Index;
		BestScore = Score;
	}

	if (Best == INDEX_NONE && bRequireLineOfSight)
	{
		return FindNearestWaypoint(Location, false);
	}
	return Best;
}

bool AShieldbreakArena::FindPath(int32 FromIndex, int32 ToIndex, TArray<int32>& OutPath) const
{
	OutPath.Reset();
	if (!Waypoints.IsValidIndex(FromIndex) || !Waypoints.IsValidIndex(ToIndex))
	{
		return false;
	}
	if (FromIndex == ToIndex)
	{
		OutPath.Add(FromIndex);
		return true;
	}

	const int32 Count = Waypoints.Num();
	TArray<float> GScore;
	TArray<int32> CameFrom;
	TArray<bool> Closed;
	GScore.Init(TNumericLimits<float>::Max(), Count);
	CameFrom.Init(INDEX_NONE, Count);
	Closed.Init(false, Count);

	struct FOpenEntry
	{
		int32 Index;
		float F;
		bool operator<(const FOpenEntry& Other) const { return F < Other.F; }
	};

	TArray<FOpenEntry> Open;
	GScore[FromIndex] = 0.f;
	Open.HeapPush({ FromIndex, static_cast<float>(FVector::Dist(Waypoints[FromIndex], Waypoints[ToIndex])) });

	while (Open.Num() > 0)
	{
		FOpenEntry Current;
		Open.HeapPop(Current);
		if (Closed[Current.Index])
		{
			continue;
		}
		if (Current.Index == ToIndex)
		{
			for (int32 Walk = ToIndex; Walk != INDEX_NONE; Walk = CameFrom[Walk])
			{
				OutPath.Insert(Walk, 0);
			}
			return true;
		}
		Closed[Current.Index] = true;

		for (const int32 Next : WaypointLinks[Current.Index])
		{
			if (Closed[Next])
			{
				continue;
			}
			const float Tentative = GScore[Current.Index] + static_cast<float>(FVector::Dist(Waypoints[Current.Index], Waypoints[Next]));
			if (Tentative < GScore[Next])
			{
				GScore[Next] = Tentative;
				CameFrom[Next] = Current.Index;
				Open.HeapPush({ Next, Tentative + static_cast<float>(FVector::Dist(Waypoints[Next], Waypoints[ToIndex])) });
			}
		}
	}
	return false;
}

FVector AShieldbreakArena::GetFlagLocation(uint8 Team) const
{
	return Team < 2 ? FlagLocations[Team] : GetActorLocation();
}
// ---- Scanned art ----

namespace ShieldbreakScanPrivate
{
	/** A Megascans mesh copied by Tools/GetScanArt.bat, e.g. Mesh(TEXT("3D_Assets/MossyForestBoulder"), TEXT("SM_MossyForestBoulder_01")). */
	UStaticMesh* Mesh(const TCHAR* Folder, const TCHAR* Name)
	{
		return ShieldbreakArt::Load<UStaticMesh>(*FString::Printf(TEXT("/Game/Megascans/%s/%s.%s"), Folder, Name, Name));
	}

	/** Every mesh of a numbered family that loaded (names Prefix + two-digit number, e.g. SM_MossyRockFace_01). */
	TArray<UStaticMesh*> Family(const TCHAR* Folder, const TCHAR* Prefix, std::initializer_list<int32> Numbers)
	{
		TArray<UStaticMesh*> Out;
		for (const int32 Number : Numbers)
		{
			if (UStaticMesh* Found = Mesh(Folder, *FString::Printf(TEXT("%s%02d"), Prefix, Number)))
			{
				Out.Add(Found);
			}
		}
		return Out;
	}

	/** The axis-aligned box (arena space) of Mesh's bounds under Transform. */
	FBox PlacedBounds(const UStaticMesh* Mesh, const FTransform& Transform)
	{
		return Mesh->GetBoundingBox().TransformBy(Transform);
	}

	bool InsideBlock(const FShieldbreakMapLayout& Layout, const FVector& Point)
	{
		for (const FShieldbreakMapBlock& Block : Layout.Blocks)
		{
			if (Point.X > Block.Min.X && Point.X < Block.Max.X && Point.Y > Block.Min.Y && Point.Y < Block.Max.Y
				&& Point.Z > Block.Min.Z && Point.Z < Block.Max.Z)
			{
				return true;
			}
		}
		return false;
	}

	/** Something walkable right under Point: the floor or a block top at its height. */
	bool OnSurface(const FShieldbreakMapLayout& Layout, const FVector& Point)
	{
		for (const FShieldbreakMapBlock& Block : Layout.Blocks)
		{
			if (Point.X > Block.Min.X && Point.X < Block.Max.X && Point.Y > Block.Min.Y && Point.Y < Block.Max.Y
				&& FMath::Abs(Point.Z - Block.Max.Z) < 5.0)
			{
				return true;
			}
		}
		return false;
	}
}

namespace ShieldbreakScanPrivate
{
	/** A perimeter wall: a block standing outside the playable half extent (the map's boundary). */
	bool IsPerimeter(const FShieldbreakMapLayout& Layout, const FShieldbreakMapBlock& Block)
	{
		return Block.Max.Z > Layout.FloorZ + 1.0 && (Block.Min.X <= -Layout.HalfExtent.X - 50.0 || Block.Max.X >= Layout.HalfExtent.X + 50.0
			|| Block.Min.Y <= -Layout.HalfExtent.Y - 50.0 || Block.Max.Y >= Layout.HalfExtent.Y + 50.0);
	}

	/** The altar hero piece, for a 600 x 600 x 320 cm stone plinth standing on the floor (Sanctum's centre, the
	 *  rockets): it is the plinth's shell, with its own light channels. Null for any other block, or with -SBNoAltar. */
	UStaticMesh* AltarFor(const FShieldbreakMapLayout& Layout, const FShieldbreakMapBlock& Block)
	{
		const FVector Size = Block.Max - Block.Min;
		if (Block.Style != FName(TEXT("stone")) || !FMath::IsNearlyEqual(Size.X, 600.0, 1.0) || !FMath::IsNearlyEqual(Size.Y, 600.0, 1.0)
			|| !FMath::IsNearlyEqual(Size.Z, 320.0, 1.0) || !FMath::IsNearlyEqual(Block.Min.Z, static_cast<double>(Layout.FloorZ), 1.0)
			|| FParse::Param(FCommandLine::Get(), TEXT("SBNoAltar")))
		{
			return nullptr;
		}
		return ShieldbreakArt::Load<UStaticMesh>(TEXT("/Game/Shieldbreak/Art/MapKit/SM_SB_Kit_Altar.SM_SB_Kit_Altar"));
	}

	/** One horizontal ring of a carved block's outline: height above the block's foot and how far the face sits out
	 *  from the collision box (negative = inset). */
	struct FRing { double Z; double Out; };

	/**
	 * The profile of a Forerunner-style carved block of Size (cm): a raised base, walls that lean in over the lower
	 * half (a battered wall), a recessed channel under the top where the light trim sits (Arena BuildTrim puts it
	 * 30 cm below the top), and a bevelled cap. Features shrink on thin or short blocks so they never eat the shape.
	 */
	TArray<FRing> CarvedProfile(const FVector& Size)
	{
		const double H = Size.Z;
		const double S = FMath::Clamp(FMath::Min(Size.X, Size.Y) / 150.0, 0.35, 1.0);
		const double Batter = FMath::Clamp(H * 0.05, 0.0, 30.0) * S;
		const double Plinth = 14.0 * S;
		const double Bevel = FMath::Min(10.0 * S, H * 0.08);
		TArray<FRing> Rings;
		Rings.Add({ 0.0, Plinth + Batter });
		if (H >= 160.0)
		{
			Rings.Add({ 40.0, Plinth + Batter });
			Rings.Add({ 55.0, Batter });
			Rings.Add({ FMath::Max(H * 0.55, 60.0), 0.0 });
			const double Depth = 7.0 * S;
			const double Low = H - 30.0 - 11.0, High = H - 30.0 + 11.0;
			Rings.Add({ Low, 0.0 });
			Rings.Add({ Low, -Depth });
			Rings.Add({ High, -Depth });
			Rings.Add({ High, 0.0 });
		}
		else
		{
			Rings.Add({ FMath::Min(25.0, H * 0.2), Plinth * 0.5 + Batter });
			Rings.Add({ FMath::Min(45.0, H * 0.35), 0.0 });
		}
		Rings.Add({ H - Bevel, 0.0 });
		Rings.Add({ H, -Bevel });
		return Rings;
	}

	/** The eight corners of a box outline Out cm proud of the half extents, the vertical edges cut by Chamfer. */
	void Outline(const FVector& Half, double Out, double Chamfer, FVector2D (&Points)[8])
	{
		const double X = Half.X + Out, Y = Half.Y + Out;
		const double C = FMath::Min(Chamfer, FMath::Min(X, Y) * 0.45);
		Points[0] = FVector2D(X, -Y + C); Points[1] = FVector2D(X, Y - C);
		Points[2] = FVector2D(X - C, Y); Points[3] = FVector2D(-X + C, Y);
		Points[4] = FVector2D(-X, Y - C); Points[5] = FVector2D(-X, -Y + C);
		Points[6] = FVector2D(-X + C, -Y); Points[7] = FVector2D(X - C, -Y);
	}

	/**
	 * A carved block mesh (local space, origin at the block's centre), flat-shaded. Each face is emitted in both
	 * windings with its outward normal, so it renders right whichever winding the renderer treats as front.
	 */
	/** Carved blocks sharing one material, merged into one mesh section (one draw per material, not per block). */
	struct FCarvedMesh
	{
		TArray<FVector> Vertices;
		TArray<int32> Triangles;
		TArray<FVector> Normals;
		TArray<FVector2D> UVs;
	};

	void AppendCarvedBlock(FCarvedMesh& Out, const FVector& Size, const FVector& Center)
	{
		const FVector Half = Size * 0.5;
		const double Chamfer = FMath::Clamp(FMath::Min(Size.X, Size.Y) * 0.12, 6.0, 35.0);
		const TArray<FRing> Rings = CarvedProfile(Size);
		TArray<FVector>& Vertices = Out.Vertices;
		TArray<int32>& Triangles = Out.Triangles;
		TArray<FVector>& Normals = Out.Normals;
		TArray<FVector2D>& UVs = Out.UVs;
		auto Face = [&](TConstArrayView<FVector> Corners, const FVector& Outward)
		{
			const int32 First = Vertices.Num();
			for (const FVector& Corner : Corners)
			{
				Vertices.Add(Corner + Center);
				Normals.Add(Outward);
				UVs.Add(FVector2D(Corner.X + Corner.Y, Corner.Z) / 100.0);
			}
			for (int32 Index = 1; Index + 1 < Corners.Num(); ++Index)
			{
				Triangles.Append({ First, First + Index, First + Index + 1 });
				Triangles.Append({ First, First + Index + 1, First + Index });
			}
		};
		FVector2D Lower[8], Upper[8];
		for (int32 Ring = 0; Ring + 1 < Rings.Num(); ++Ring)
		{
			Outline(Half, Rings[Ring].Out, Chamfer, Lower);
			Outline(Half, Rings[Ring + 1].Out, Chamfer, Upper);
			const double Z0 = Rings[Ring].Z - Half.Z, Z1 = Rings[Ring + 1].Z - Half.Z;
			for (int32 Side = 0; Side < 8; ++Side)
			{
				const int32 Next = (Side + 1) % 8;
				const FVector A(Lower[Side], Z0), B(Lower[Next], Z0), C(Upper[Next], Z1), D(Upper[Side], Z1);
				const FVector2D Edge = (Lower[Next] - Lower[Side]).GetSafeNormal();
				// The band's plane normal, turned to face out of the block; a ledge (both rings at one height) faces up
				// where the outline steps in going up (the channel's lower lip) and down where it steps out.
				const FVector Horizontal(Edge.Y, -Edge.X, 0.0);
				FVector Outward = FVector::CrossProduct(B - A, D - A).GetSafeNormal();
				if (FMath::IsNearlyEqual(Z0, Z1))
				{
					Outward = FVector(0, 0, Rings[Ring + 1].Out < Rings[Ring].Out ? 1.0 : -1.0);
				}
				else if (FVector::DotProduct(Outward, Horizontal) < 0.0)
				{
					Outward = -Outward;
				}
				Face({ A, B, C, D }, Outward);
			}
		}
		Outline(Half, Rings.Last().Out, Chamfer, Upper);
		Outline(Half, Rings[0].Out, Chamfer, Lower);
		// The top only: the foot stands on the ground and is never seen.
		TArray<FVector, TInlineAllocator<8>> Top;
		for (int32 Side = 0; Side < 8; ++Side)
		{
			Top.Add(FVector(Upper[Side], Half.Z));
		}
		Face(Top, FVector(0, 0, 1));
	}
}

void AShieldbreakArena::BuildScanArt()
{
	using namespace ShieldbreakScanPrivate;
	const FShieldbreakMapLook& Look = ShieldbreakMapArt::GetLook(MapId);
	// -SBNoScan keeps the old surfaces, for before/after shots and performance comparisons.
	if (!Look.bScan || GetNetMode() == NM_DedicatedServer || FParse::Param(FCommandLine::Get(), TEXT("SBNoScan")))
	{
		return;
	}
	auto Material = [](const TCHAR* Kind)
	{
		return ShieldbreakArt::Load<UMaterialInterface>(*FString::Printf(TEXT("/Game/Shieldbreak/Art/Scan/MI_SB_Scan_%s.MI_SB_Scan_%s"), Kind, Kind));
	};
	UMaterialInterface* Ground = Material(TEXT("Ground"));
	UMaterialInterface* Stone = Material(TEXT("Stone"));
	UMaterialInterface* Path = Material(TEXT("Path"));
	UMaterialInterface* Dark = Material(TEXT("Dark"));
	if (!Ground || !Stone || !Path || !Dark)
	{
		UE_LOG(LogShieldbreak, Warning, TEXT("%s: no scanned materials (run Tools/GetScanArt.bat and Tools/MakeScanArt.bat); keeping the old surfaces."), *Layout.DisplayName);
		return;
	}
	const bool bLumen = ShieldbreakArenaPrivate::UsesLumen();
	FRandomStream Random(static_cast<int32>(GetTypeHash(MapId.ToString())) ^ 0x5CA9);
	const TArray<UStaticMesh*> Boulders = Family(TEXT("3D_Assets/MossyForestBoulder"), TEXT("SM_MossyForestBoulder_"), { 1, 2, 3, 4, 5, 6, 7 });

	// 1. The blocks and ramps: scanned stone with moss on top, earth and grass underfoot, worn paving on walkways.
	static const FName Floor(TEXT("floor")), Sand(TEXT("sand")), Grass(TEXT("grass")), Bridge(TEXT("bridge")), Ramp(TEXT("ramp"));
	static const FName RockStyle(TEXT("rock")), DarkStyle(TEXT("dark"));
	const int32 NumBlocks = Layout.Blocks.Num();
	TArray<int32> RockBlocks;
	TArray<int32> AltarBlocks;
	// -SBNoCarve keeps the plain boxes (with the scanned materials) for comparisons.
	const bool bCarve = !FParse::Param(FCommandLine::Get(), TEXT("SBNoCarve"));
	// -SBScanRockOwn keeps the scanned rocks' own materials (they come out black; see Place).
	const bool bRockOverride = !FParse::Param(FCommandLine::Get(), TEXT("SBScanRockOwn"));
	int32 CarvedCount = 0;
	TMap<int32, TMap<TPair<UMaterialInterface*, int32>, FCarvedMesh>> CarvedMeshes;
	for (int32 Index = 0; Index < Pieces.Num(); ++Index)
	{
		UStaticMeshComponent* Piece = Pieces[Index];
		const FName Style = Index < NumBlocks ? Layout.Blocks[Index].Style
			: Layout.Ramps.IsValidIndex(Index - NumBlocks) ? Layout.Ramps[Index - NumBlocks].Style : NAME_None;
		if (!Piece || Style == FName(TEXT("glow")) || Style == FName(TEXT("water")))
		{
			continue;
		}
		if (Index < NumBlocks && IsPerimeter(Layout, Layout.Blocks[Index]))
		{
			// The boundary is the canyon itself (cliffs, terraces and gates below): the wall stays only as an
			// invisible barrier and Lumen occluder.
			Piece->bAffectIndirectLightingWhileHidden = true;
			Piece->SetVisibility(false);
			continue;
		}
		if (Index < NumBlocks && AltarFor(Layout, Layout.Blocks[Index]))
		{
			// The centre plinth: the Blender altar (placed with the hero pieces below) is its shell.
			Piece->bAffectIndirectLightingWhileHidden = true;
			Piece->SetVisibility(false);
			AltarBlocks.Add(Index);
			continue;
		}
		if (Style == RockStyle && Index < NumBlocks && Boulders.Num() > 0)
		{
			// The box keeps its collision; a boulder fitted over it is what players see.
			Piece->SetVisibility(false);
			RockBlocks.Add(Index);
			continue;
		}
		UMaterialInterface* Surface = (Style == Floor || Style == Sand || Style == Grass) ? Ground
			: (Style == Bridge || Style == Ramp || Index >= NumBlocks) ? Path
			: Style == DarkStyle ? Dark : Stone;
		UMeshComponent* Shown = Piece;
		const uint8 Team = Index < NumBlocks ? ShieldbreakArenaPrivate::TeamForBlockStyle(Style,
			(Layout.Blocks[Index].Min.X + Layout.Blocks[Index].Max.X) * 0.5) : ShieldbreakTeams::NoTeam;
		if (Index < NumBlocks && Surface != Ground && Surface != Path && bCarve)
		{
			const FShieldbreakMapBlock& Block = Layout.Blocks[Index];
			const FVector Size = Block.Max - Block.Min;
			if (Size.Z >= 120.0 && FMath::Min(Size.X, Size.Y) >= 40.0)
			{
				// Carved stone in place of the box; the box stays as the (hidden) collision and Lumen occluder. Blocks
				// are merged per material (team tint included) and built as one mesh after this loop.
				// Also split into 40 m cells, so each part still culls and gets its own Lumen cards.
				const FVector Center = (Block.Min + Block.Max) * 0.5;
				const int32 Cell = (FMath::FloorToInt32(Center.X / 4000.0) + 64) * 128 + FMath::FloorToInt32(Center.Y / 4000.0) + 64;
				const int32 Tint = Team < ShieldbreakTeams::NumTeams ? Team + 1 : 0;
				AppendCarvedBlock(CarvedMeshes.FindOrAdd(Cell).FindOrAdd(TPair<UMaterialInterface*, int32>(Surface, Tint)), Size, Center);
				Piece->bAffectIndirectLightingWhileHidden = true;
				Piece->SetVisibility(false);
				++CarvedCount;
				continue;
			}
		}
		Shown->SetMaterial(0, Surface);
		if (Team < ShieldbreakTeams::NumTeams)
		{
			if (UMaterialInstanceDynamic* MID = Shown->CreateDynamicMaterialInstance(0))
			{
				MID->SetVectorParameterValue(TEXT("Tint"), ShieldbreakArenaPrivate::TeamStoneTints[Team]);
			}
		}
	}

	// The merged carved stone: one component per cell, one section per material.
	for (const TPair<int32, TMap<TPair<UMaterialInterface*, int32>, FCarvedMesh>>& CellEntry : CarvedMeshes)
	{
		UProceduralMeshComponent* Carved = NewObject<UProceduralMeshComponent>(this, FName(TEXT("Carved"), CellEntry.Key), RF_Transient);
		Carved->SetNetAddressable();
		Carved->SetMobility(EComponentMobility::Static);
		Carved->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Carved->SetCanEverAffectNavigation(false);
		Carved->SetupAttachment(Root);
		int32 Section = 0;
		for (const TPair<TPair<UMaterialInterface*, int32>, FCarvedMesh>& Entry : CellEntry.Value)
		{
			const FCarvedMesh& Mesh = Entry.Value;
			Carved->CreateMeshSection(Section, Mesh.Vertices, Mesh.Triangles, Mesh.Normals, Mesh.UVs, TArray<FColor>(), TArray<FProcMeshTangent>(), false);
			Carved->SetMaterial(Section, Entry.Key.Key);
			if (Entry.Key.Value != 0)
			{
				if (UMaterialInstanceDynamic* MID = Carved->CreateDynamicMaterialInstance(Section))
				{
					MID->SetVectorParameterValue(TEXT("Tint"), ShieldbreakArenaPrivate::TeamStoneTints[Entry.Key.Value - 1]);
				}
			}
			++Section;
		}
		Carved->RegisterComponent();
		AddInstanceComponent(Carved);
		Decorations.Add(Carved);
	}

	auto Instanced = [this, bLumen](UStaticMesh* Mesh, bool bShadow)
	{
		auto* Instances = AddDecoration<UInstancedStaticMeshComponent>(TEXT("Scan"), Mesh);
		Instances->SetCastShadow(bShadow);
		Instances->bAffectDistanceFieldLighting = bLumen;
		return Instances;
	};
	TMap<UStaticMesh*, UInstancedStaticMeshComponent*> Groups;
	auto Place = [&](UStaticMesh* Mesh, const FTransform& Transform, bool bShadow = true, int32 CullDistance = 0, UMaterialInterface* Override = nullptr)
	{
		UInstancedStaticMeshComponent*& Instances = Groups.FindOrAdd(Mesh);
		if (!Instances)
		{
			Instances = Instanced(Mesh, bShadow);
			if (Override)
			{
				// The scanned rocks' own master material renders black in this project: they take the scanned stone
				// (their modelled shape is what matters; the world-space stone and moss match the structures).
				for (int32 Slot = 0; Slot < Mesh->GetStaticMaterials().Num(); ++Slot)
				{
					Instances->SetMaterial(Slot, Override);
				}
			}
			if (CullDistance > 0)
			{
				// Small plants fade out past this distance (cm); they are noise from further away.
				Instances->SetCullDistances(CullDistance * 3 / 4, CullDistance);
			}
		}
		Instances->AddInstance(Transform);
	};

	// 2. Boulders over the rock cover, squared to the box (yaw in quarter turns) and a little proud of it.
	for (const int32 Index : RockBlocks)
	{
		const FShieldbreakMapBlock& Block = Layout.Blocks[Index];
		UStaticMesh* Mesh = Boulders[Random.RandRange(0, Boulders.Num() - 1)];
		const int32 Quarter = Random.RandRange(0, 3);
		const FBox Local = Mesh->GetBoundingBox();
		FVector Extent = Local.GetSize();
		if (Quarter % 2)
		{
			Swap(Extent.X, Extent.Y);
		}
		const FVector Size = Block.Max - Block.Min;
		const FVector Scale(Size.X * 1.12 / FMath::Max(Extent.X, 1.0), Size.Y * 1.12 / FMath::Max(Extent.Y, 1.0), Size.Z * 1.08 / FMath::Max(Extent.Z, 1.0));
		const FRotator Yaw(0.f, Quarter * 90.f, 0.f);
		FTransform Transform(Yaw, FVector::ZeroVector, FVector(Scale.X, Scale.Y, Scale.Z));
		if (Quarter % 2)
		{
			Transform.SetScale3D(FVector(Scale.Y, Scale.X, Scale.Z));
		}
		const FBox Placed = PlacedBounds(Mesh, Transform);
		const FVector Center = (Block.Min + Block.Max) * 0.5;
		Transform.SetTranslation(FVector(Center.X - Placed.GetCenter().X, Center.Y - Placed.GetCenter().Y, Block.Min.Z - 15.0 - Placed.Min.Z));
		Place(Mesh, Transform, true, 0, bRockOverride ? Dark : nullptr);
	}

	// 3. The boundary: a canyon. Each short side (a team's back) gets a Forerunner gate standing in the barrier line,
	// each long side two stepped terraces, and scanned cliffs fill everything else in two rows, the near row's inner
	// edge right on the barrier so no wall shows. Nothing reaches into the playable area.
	struct FHero { int32 Side; double Along; double HalfSpan; };
	TArray<FHero> Heroes;
	auto Kit = [](const TCHAR* Name) { return ShieldbreakArt::Load<UStaticMesh>(*FString::Printf(TEXT("/Game/Shieldbreak/Art/MapKit/SM_SB_Kit_%s.SM_SB_Kit_%s"), Name, Name)); };
	UStaticMesh* GateMesh = Kit(TEXT("Gate"));
	UStaticMesh* TerraceMesh = Kit(TEXT("Terrace"));
	UStaticMesh* ShardMesh = Kit(TEXT("Shard"));
	const FVector2D Half = Layout.HalfExtent;
	struct FSide { FVector Out; FVector Along; double Wall; double Length; };
	const FSide Sides[4] = {
		{ FVector(1, 0, 0), FVector(0, 1, 0), Half.X, Half.Y }, { FVector(-1, 0, 0), FVector(0, 1, 0), Half.X, Half.Y },
		{ FVector(0, 1, 0), FVector(1, 0, 0), Half.Y, Half.X }, { FVector(0, -1, 0), FVector(1, 0, 0), Half.Y, Half.X } };
	auto Facing = [](const FSide& Side, double Out, double Along, double Z)
	{
		// Kit pieces face +X: turn that to look back into the arena.
		const FRotator Yaw(0.f, static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(-Side.Out.Y, -Side.Out.X))), 0.f);
		return FTransform(Yaw, Side.Out * Out + Side.Along * Along + FVector(0, 0, Z));
	};
	auto KitMaterials = [&](UInstancedStaticMeshComponent* Instances, UStaticMesh* Mesh)
	{
		const TArray<FStaticMaterial>& Slots = Mesh->GetStaticMaterials();
		for (int32 Slot = 0; Slot < Slots.Num(); ++Slot)
		{
			const FString Name = Slots[Slot].MaterialSlotName.ToString();
			if (Name.StartsWith(TEXT("M_Ivory")))
			{
				Instances->SetMaterial(Slot, Stone);
			}
			else if (Name.StartsWith(TEXT("M_Sand")))
			{
				Instances->SetMaterial(Slot, Path);
			}
		}
	};
	auto PlaceHero = [&](UStaticMesh* Mesh, const FTransform& Transform)
	{
		const bool bNew = !Groups.Contains(Mesh);
		Place(Mesh, Transform);
		if (bNew)
		{
			KitMaterials(Groups[Mesh], Mesh);
		}
	};
	for (int32 SideIndex = 0; SideIndex < 4; ++SideIndex)
	{
		const FSide& Side = Sides[SideIndex];
		const bool bShort = Side.Out.X != 0.0;
		if (bShort && GateMesh)
		{
			// The gate's front face (local +X 500) on the barrier line; its plinth sunk into the outer ground.
			PlaceHero(GateMesh, Facing(Side, Side.Wall + 500.0, 0.0, Layout.FloorZ - 200.0));
			Heroes.Add({ SideIndex, 0.0, 1800.0 });
		}
		if (!bShort && TerraceMesh)
		{
			for (const double Along : { -0.55, 0.55 })
			{
				PlaceHero(TerraceMesh, Facing(Side, Side.Wall + 60.0, Along * Side.Length, Layout.FloorZ - 350.0));
				Heroes.Add({ SideIndex, Along * Side.Length, 2000.0 });
			}
		}
		if (!bShort && ShardMesh)
		{
			// A levitating obelisk far out past the middle of each long side: the skyline landmark.
			PlaceHero(ShardMesh, Facing(Side, Side.Wall + 4200.0, (SideIndex == 2 ? 0.2 : -0.2) * Side.Length, Layout.FloorZ - 350.0));
		}
	}

	// Angled crowns (the Blender Cap) on the tops of the tall blocks, high out of reach: towers, temple fins, the
	// tall stones. They break the flat box tops into Forerunner-style silhouettes. Visual only. -SBNoCaps.
	int32 CapCount = 0;
	if (UStaticMesh* CapMesh = FParse::Param(FCommandLine::Get(), TEXT("SBNoCaps")) ? nullptr : Kit(TEXT("Cap")))
	{
		for (const FShieldbreakMapBlock& Block : Layout.Blocks)
		{
			const FVector Size = Block.Max - Block.Min;
			const bool bGround = Block.Style == Floor || Block.Style == Sand || Block.Style == Grass || Block.Style == FName(TEXT("glow"));
			if (bGround || IsPerimeter(Layout, Block) || Block.Max.Z < Layout.FloorZ + 1050.0 || FMath::Max(Size.X, Size.Y) > 800.0
				|| FMath::Min(Size.X, Size.Y) < 150.0)
			{
				continue;
			}
			// The blades run along the cap's X: turn it so they follow the block's long side.
			const bool bAlongY = Size.Y > Size.X;
			const double Long = bAlongY ? Size.Y : Size.X, Short = bAlongY ? Size.X : Size.Y;
			const double Height = FMath::Clamp(Short * 1.1, 180.0, 360.0);
			const FVector Center = (Block.Min + Block.Max) * 0.5;
			PlaceHero(CapMesh, FTransform(FRotator(0.f, bAlongY ? 90.f : 0.f, 0.f), FVector(Center.X, Center.Y, Block.Max.Z - 4.0),
				FVector(Long / 100.0, Short / 100.0, Height / 100.0)));
			++CapCount;
		}
	}
	UE_LOG(LogShieldbreak, Log, TEXT("%s: %d angled caps."), *Layout.DisplayName, CapCount);

	// Buttress fins (the Blender Fin) leaning out from the upper part of the tall walls, every few metres along each
	// face, so the temples and towers read as angled Forerunner masonry instead of boxes. Visual only, so each fin
	// stays well above anything a player can stand on in front of it (3.3 m of clearance under its foot). -SBNoFins.
	int32 FinCount = 0;
	if (UStaticMesh* FinMesh = FParse::Param(FCommandLine::Get(), TEXT("SBNoFins")) ? nullptr : Kit(TEXT("Fin")))
	{
		for (const FShieldbreakMapBlock& Block : Layout.Blocks)
		{
			const FVector Size = Block.Max - Block.Min;
			const bool bGround = Block.Style == Floor || Block.Style == Sand || Block.Style == Grass || Block.Style == FName(TEXT("glow"));
			if (bGround || IsPerimeter(Layout, Block) || Size.Z < 500.0 || AltarFor(Layout, Block))
			{
				continue;
			}
			const FVector Center = (Block.Min + Block.Max) * 0.5;
			const FVector Normals[4] = { FVector(1, 0, 0), FVector(-1, 0, 0), FVector(0, 1, 0), FVector(0, -1, 0) };
			for (const FVector& Normal : Normals)
			{
				const bool bAlongY = Normal.X != 0.0;
				const double FaceLength = bAlongY ? Size.Y : Size.X;
				const double Offset = bAlongY ? Size.X * 0.5 : Size.Y * 0.5;
				if (FaceLength < 380.0)
				{
					continue;
				}
				const double Height = FMath::Min(Size.Z * 0.55, 650.0);
				const double Foot = Block.Max.Z - Height;
				const int32 Count = FMath::Clamp(FMath::FloorToInt32(FaceLength / 450.0), 1, 8);
				const FVector Tangent = bAlongY ? FVector(0, 1, 0) : FVector(1, 0, 0);
				for (int32 Index = 0; Index < Count; ++Index)
				{
					const double Along = (Count == 1) ? 0.0 : -FaceLength * 0.5 + 120.0 + (FaceLength - 240.0) * Index / (Count - 1);
					const FVector At = FVector(Center.X, Center.Y, Foot) + Normal * Offset + Tangent * Along;
					// In front of the fin (it juts about 1.3 m): not inside another block, and nothing to stand on within 3.3 m below its foot.
					const FVector Probe = At + Normal * 90.0;
					if (InsideBlock(Layout, Probe + FVector(0, 0, 10.0)) || FMath::Abs(Probe.X) > Half.X || FMath::Abs(Probe.Y) > Half.Y)
					{
						continue;
					}
					double Stand = Layout.FloorZ;
					for (const FShieldbreakMapBlock& Other : Layout.Blocks)
					{
						if (Probe.X > Other.Min.X - 200.0 && Probe.X < Other.Max.X + 200.0 && Probe.Y > Other.Min.Y - 200.0 && Probe.Y < Other.Max.Y + 200.0
							&& Other.Max.Z <= Foot + 1.0 && &Other != &Block)
						{
							Stand = FMath::Max(Stand, static_cast<double>(Other.Max.Z));
						}
					}
					for (const FShieldbreakMapRamp& Slope : Layout.Ramps)
					{
						const FVector2D A(Slope.Start), B(Slope.End), P(Probe);
						const double T = FMath::Clamp(FVector2D::DotProduct(P - A, B - A) / FMath::Max((B - A).SizeSquared(), 1.0), 0.0, 1.0);
						if (FVector2D::Distance(P, A + (B - A) * T) < Slope.Width * 0.5 + 200.0)
						{
							Stand = FMath::Max(Stand, FMath::Max(Slope.Start.Z, Slope.End.Z));
						}
					}
					if (Foot - Stand < 330.0)
					{
						continue;
					}
					const FRotator Yaw(0.f, static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(Normal.Y, Normal.X))), 0.f);
					PlaceHero(FinMesh, FTransform(Yaw, At - Normal * 4.0, FVector(3.0, 2.6, Height / 100.0)));
					++FinCount;
				}
			}
		}
	}
	UE_LOG(LogShieldbreak, Log, TEXT("%s: %d buttress fins."), *Layout.DisplayName, FinCount);

	// Angled cornices (the Blender Eave) along the top of the walls, in runs of up to 6 m: a steep chamfered lip just
	// under each roof edge, so the flat-topped temples get a Forerunner profile. The lip falls away from the roof line,
	// so it never reads as a ledge, and it is only placed where nothing stands near it (2.6 m clear under it, and no
	// block or ramp beside it at that height). Visual only. -SBNoEaves.
	int32 EaveCount = 0;
	if (UStaticMesh* EaveMesh = FParse::Param(FCommandLine::Get(), TEXT("SBNoEaves")) ? nullptr : Kit(TEXT("Eave")))
	{
		for (const FShieldbreakMapBlock& Block : Layout.Blocks)
		{
			const FVector Size = Block.Max - Block.Min;
			const bool bGround = Block.Style == Floor || Block.Style == Sand || Block.Style == Grass || Block.Style == FName(TEXT("glow"));
			if (bGround || IsPerimeter(Layout, Block) || Size.Z < 380.0 || AltarFor(Layout, Block))
			{
				continue;
			}
			const FVector Center = (Block.Min + Block.Max) * 0.5;
			const double Under = Block.Max.Z - 110.0;
			const FVector Normals[4] = { FVector(1, 0, 0), FVector(-1, 0, 0), FVector(0, 1, 0), FVector(0, -1, 0) };
			for (const FVector& Normal : Normals)
			{
				const bool bAlongY = Normal.X != 0.0;
				const double FaceLength = bAlongY ? Size.Y : Size.X;
				const double Offset = bAlongY ? Size.X * 0.5 : Size.Y * 0.5;
				if (FaceLength < 300.0)
				{
					continue;
				}
				const int32 Runs = FMath::CeilToInt32(FaceLength / 600.0);
				const double Pitch = FaceLength / Runs;
				const FVector Tangent = bAlongY ? FVector(0, 1, 0) : FVector(1, 0, 0);
				for (int32 Index = 0; Index < Runs; ++Index)
				{
					const double Along = -FaceLength * 0.5 + Pitch * (Index + 0.5);
					const FVector At = FVector(Center.X, Center.Y, Block.Max.Z) + Normal * Offset + Tangent * Along;
					bool bClear = true;
					// Check the run's middle and both ends, 40 cm out.
					for (const double Step : { -0.5, 0.0, 0.5 })
					{
						const FVector Probe = At + Normal * 40.0 + Tangent * (Pitch - 40.0) * Step;
						if (FMath::Abs(Probe.X) > Half.X || FMath::Abs(Probe.Y) > Half.Y || InsideBlock(Layout, FVector(Probe.X, Probe.Y, Under)))
						{
							bClear = false;
							break;
						}
						for (const FShieldbreakMapBlock& Other : Layout.Blocks)
						{
							if (&Other != &Block && Probe.X > Other.Min.X - 150.0 && Probe.X < Other.Max.X + 150.0
								&& Probe.Y > Other.Min.Y - 150.0 && Probe.Y < Other.Max.Y + 150.0 && Other.Max.Z > Under - 260.0)
							{
								bClear = false;
								break;
							}
						}
						for (const FShieldbreakMapRamp& Slope : Layout.Ramps)
						{
							const FVector2D A(Slope.Start), B(Slope.End), P(Probe);
							const double T = FMath::Clamp(FVector2D::DotProduct(P - A, B - A) / FMath::Max((B - A).SizeSquared(), 1.0), 0.0, 1.0);
							if (FVector2D::Distance(P, A + (B - A) * T) < Slope.Width * 0.5 + 150.0
								&& FMath::Max(Slope.Start.Z, Slope.End.Z) > Under - 260.0)
							{
								bClear = false;
							}
						}
						if (!bClear)
						{
							break;
						}
					}
					if (!bClear || Under - Layout.FloorZ < 260.0)
					{
						continue;
					}
					const FRotator Yaw(0.f, static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(Normal.Y, Normal.X))), 0.f);
					PlaceHero(EaveMesh, FTransform(Yaw, At - Normal * 2.0, FVector(1.0, (Pitch - 30.0) / 100.0, 1.0)));
					++EaveCount;
				}
			}
		}
	}
	UE_LOG(LogShieldbreak, Log, TEXT("%s: %d angled eaves."), *Layout.DisplayName, EaveCount);

	for (const int32 Index : AltarBlocks)
	{
		const FShieldbreakMapBlock& Block = Layout.Blocks[Index];
		const FVector Center = (Block.Min + Block.Max) * 0.5;
		PlaceHero(AltarFor(Layout, Block), FTransform(FVector(Center.X, Center.Y, Block.Min.Z)));
	}

	// Lamps under the roofs over spawns: the temple interiors are lit only by bounce, so the eye adapted to them
	// blew the sunlit courts outside to white. A soft unshadowed light under each roof evens that out.
	// -SBNoRoofLights turns them off.
	int32 RoofLights = 0;
	if (!FParse::Param(FCommandLine::Get(), TEXT("SBNoRoofLights")))
	{
		TArray<FVector> Lamps;
		for (const FVector& Feet : Layout.Spawns)
		{
			double Roof = TNumericLimits<double>::Max();
			for (const FShieldbreakMapBlock& Block : Layout.Blocks)
			{
				if (Feet.X > Block.Min.X && Feet.X < Block.Max.X && Feet.Y > Block.Min.Y && Feet.Y < Block.Max.Y
					&& Block.Min.Z >= Feet.Z + 220.0 && Block.Min.Z <= Feet.Z + 900.0)
				{
					Roof = FMath::Min(Roof, Block.Min.Z);
				}
			}
			const FVector At(Feet.X, Feet.Y, Roof - 80.0);
			if (Roof == TNumericLimits<double>::Max() || Lamps.ContainsByPredicate([&At](const FVector& Other) { return FVector::Dist(Other, At) < 800.0; }))
			{
				continue;
			}
			Lamps.Add(At);
			UPointLightComponent* Lamp = NewObject<UPointLightComponent>(this);
			Lamp->SetupAttachment(Root);
			Lamp->SetMobility(EComponentMobility::Movable);
			Lamp->SetWorldLocation(At);
			Lamp->SetIntensityUnits(ELightUnits::Candelas);
			Lamp->SetIntensity(60.f);
			Lamp->SetAttenuationRadius(1500.f);
			Lamp->SetSourceRadius(150.f);
			Lamp->SetLightColor(FLinearColor(1.f, 0.92f, 0.82f));
			Lamp->SetCastShadows(false);
			Lamp->RegisterComponent();
			++RoofLights;
		}
	}
	UE_LOG(LogShieldbreak, Log, TEXT("%s: %d roof lights over spawns."), *Layout.DisplayName, RoofLights);

	TArray<UStaticMesh*> Cliffs = Family(TEXT("3D_Assets/MossyRockFace"), TEXT("SM_MossyRockFace_"), { 1, 2, 3 });
	Cliffs.Append(Family(TEXT("3D_Assets/ForestRockFormation"), TEXT("SM_ForestRockFormation_"), { 1, 2, 4, 5, 6 }));
	Cliffs.Append(Family(TEXT("3D_Assets/QuarryCliff"), TEXT("SM_QuarryCliff_"), { 1, 2 }));
	int32 CliffCount = 0;
	if (Cliffs.Num() > 0)
	{
		for (int32 SideIndex = 0; SideIndex < 4; ++SideIndex)
		{
			const FSide& Side = Sides[SideIndex];
			// Three rows: on the barrier, just behind it, and a far ring of giant crags that is the skyline.
			for (int32 Row = 0; Row < 3; ++Row)
			{
				const double Gap = Row == 0 ? 10.0 : Row == 1 ? 1500.0 : 6500.0;
				const double Reach = Side.Length + (Row == 0 ? 1800.0 : Row == 1 ? 3500.0 : 9000.0);
				double Along = -Reach;
				while (Along < Reach)
				{
					UStaticMesh* Mesh = Cliffs[Random.RandRange(0, Cliffs.Num() - 1)];
					const FVector Extent = Mesh->GetBoundingBox().GetSize();
					const double Height = Row == 0 ? Random.FRandRange(2000.f, 3000.f) : Row == 1 ? Random.FRandRange(3200.f, 5200.f)
						: Random.FRandRange(7000.f, 11000.f);
					// Fitted, not just scaled up: a set width along the barrier and its own height, so the near row is a
					// continuous rock face of many pieces rather than a few giant ones.
					const double Width = Row == 0 ? Random.FRandRange(1200.f, 2000.f) : Row == 1 ? Random.FRandRange(2200.f, 3500.f)
						: Random.FRandRange(5000.f, 8000.f);
					const double Flat = FMath::Clamp(Width / FMath::Max(FMath::Max(Extent.X, Extent.Y), 1.0), 0.5, 60.0);
					const double Tall = FMath::Clamp(Height / FMath::Max(Extent.Z, 1.0), 0.5, 60.0);
					FTransform Transform(FRotator(0.f, Random.FRandRange(0.f, 360.f), 0.f), FVector::ZeroVector, FVector(Flat, Flat, Tall));
					const FBox Placed = PlacedBounds(Mesh, Transform);
					const double Spread = FVector::DotProduct(Side.Along, Placed.GetSize());
					// The near row leaves the gates and terraces their stretch of the barrier.
					const double Middle = Along + Spread * 0.5;
					const bool bBlocked = Row == 0 && Heroes.ContainsByPredicate([&](const FHero& Hero)
					{
						return Hero.Side == SideIndex && FMath::Abs(Middle - Hero.Along) < Hero.HalfSpan + Spread * 0.3;
					});
					if (!bBlocked)
					{
						// Push out until the side of the rock that faces the arena sits Gap behind the barrier.
						const bool bPositive = Side.Out.X + Side.Out.Y > 0.0;
						const double Inner = FVector::DotProduct(Side.Out, bPositive ? Placed.Min : Placed.Max);
						const double Offset = Side.Wall + Gap - Inner;
						const FVector At = Side.Out * Offset + Side.Along * (Middle - FVector::DotProduct(Side.Along, Placed.GetCenter()));
						Transform.SetTranslation(FVector(At.X, At.Y, Layout.FloorZ - 350.0 - Placed.Min.Z));
						Place(Mesh, Transform, true, 0, bRockOverride ? Dark : nullptr);
						++CliffCount;
					}
					// The near row overlaps well so no gap shows the outside through it.
					Along += FMath::Max(Spread * (Row == 0 ? 0.45 : Row == 1 ? 0.62 : 0.7), 500.0);
				}
			}
		}
	}

	// 4. Trees rooted on the ground outside the walls, among the cliffs, tall enough for their crowns to show over the rim.
	const TArray<UStaticMesh*> Trees = Family(TEXT("3D_Plants/EuropeanHornbeam/Geometry/SimpleWind"), TEXT("SM_EuropeanHornbeam_Forest_"), { 1, 2, 3, 4, 5, 7, 8 });
	int32 TreeCount = 0;
	if (Trees.Num() > 0)
	{
		for (int32 Index = 0; Index < 90; ++Index)
		{
			const double Angle = Random.FRandRange(0.f, static_cast<float>(UE_TWO_PI));
			const FVector2D Dir(FMath::Cos(Angle), FMath::Sin(Angle));
			// Out along the direction to just past the walls, then further.
			const double ToWall = FMath::Min(Layout.HalfExtent.X / FMath::Max(FMath::Abs(Dir.X), 1e-3), Layout.HalfExtent.Y / FMath::Max(FMath::Abs(Dir.Y), 1e-3));
			const double Distance = ToWall + Random.FRandRange(900.f, 4500.f);
			UStaticMesh* Mesh = Trees[Random.RandRange(0, Trees.Num() - 1)];
			const double Height = Random.FRandRange(2600.f, 4000.f);
			const double Scale = FMath::Clamp(Height / FMath::Max(Mesh->GetBoundingBox().GetSize().Z, 1.0), 0.3, 6.0);
			FTransform Transform(FRotator(0.f, Random.FRandRange(0.f, 360.f), 0.f), FVector::ZeroVector, FVector(Scale));
			const FBox Placed = PlacedBounds(Mesh, Transform);
			// The backdrop ground's top, where the cliffs stand too.
			Transform.SetTranslation(FVector(Dir.X * Distance, Dir.Y * Distance, Layout.FloorZ - 350.0 - Placed.Min.Z));
			Place(Mesh, Transform);
			++TreeCount;
		}
		// Brighter leaves (MakeScanArt's MI_SB_Leaves: more light through the leaf, lighter albedo); the stock leaf
		// material reads near black in the shade under Lumen.
		if (UMaterialInterface* Leaves = ShieldbreakArt::Load<UMaterialInterface>(TEXT("/Game/Shieldbreak/Art/Scan/MI_SB_Leaves.MI_SB_Leaves")))
		{
			for (UStaticMesh* Mesh : Trees)
			{
				if (UInstancedStaticMeshComponent** Instances = Groups.Find(Mesh))
				{
					// Out of the distance fields: a crown's own field shades its leaves near black under Lumen.
					(*Instances)->bAffectDistanceFieldLighting = false;
					const TArray<FStaticMaterial>& Slots = Mesh->GetStaticMaterials();
					for (int32 Slot = 0; Slot < Slots.Num(); ++Slot)
					{
						if (Slots[Slot].MaterialSlotName == FName(TEXT("TwoSided")))
						{
							(*Instances)->SetMaterial(Slot, Leaves);
						}
					}
				}
			}
		}
	}

	// 5. Long grass and loose stones at the foot of the walls and structures, where the ground meets the stone. (The
	// fern scans read as solid green mounds at this size, and the stones' own material as moss blobs: grass, and the
	// stones take the dark scanned stone.)
	// Kikuyu grass. -SBGroundCover tries the leafy ground cover instead (its Megascans foliage material renders near
	// black here, like the scanned rocks' own, so it is off by default).
	const bool bKikuyu = !FParse::Param(FCommandLine::Get(), TEXT("SBGroundCover"));
	TArray<UStaticMesh*> Plants = bKikuyu ? TArray<UStaticMesh*>() : Family(TEXT("3D_Plants/GroundCover"), TEXT("SM_GroundCover_"), { 1, 6, 7, 8 });
	if (Plants.Num() == 0)
	{
		Plants = Family(TEXT("3D_Plants/KikuyuGrass"), TEXT("SM_KikuyuGrass_"), { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10 });
	}
	const TArray<UStaticMesh*> Stones = Family(TEXT("3D_Assets/SmallStonesPack"), TEXT("SM_SmallStonesPack_"), { 1, 2, 3, 4, 5, 6, 7 });
	int32 PlantCount = 0;
	if (Plants.Num() > 0)
	{
		for (const FShieldbreakMapBlock& Block : Layout.Blocks)
		{
			const FVector Size = Block.Max - Block.Min;
			if (Size.Z < 120.0 || Block.Style == Floor || Block.Style == FName(TEXT("glow")) || IsPerimeter(Layout, Block))
			{
				continue;
			}
			const FVector Center = (Block.Min + Block.Max) * 0.5;
			const FVector Normals[4] = { FVector(1, 0, 0), FVector(-1, 0, 0), FVector(0, 1, 0), FVector(0, -1, 0) };
			for (const FVector& Normal : Normals)
			{
				const bool bAlongY = Normal.X != 0.0;
				const double FaceLength = bAlongY ? Size.Y : Size.X;
				const double Offset = bAlongY ? Size.X * 0.5 : Size.Y * 0.5;
				for (double Along = -FaceLength * 0.5 + 60.0; Along < FaceLength * 0.5 - 60.0; Along += 170.0)
				{
					if (Random.FRand() > 0.6f)
					{
						continue;
					}
					const FVector Tangent = bAlongY ? FVector(0, 1, 0) : FVector(1, 0, 0);
					const FVector Foot = FVector(Center.X, Center.Y, Block.Min.Z) + Normal * (Offset + Random.FRandRange(35.f, 85.f)) + Tangent * (Along + Random.FRandRange(-50.f, 50.f));
					if (FMath::Abs(Foot.X) > Half.X - 30.0 || FMath::Abs(Foot.Y) > Half.Y - 30.0)
					{
						continue;
					}
					const FVector Probe(Foot.X, Foot.Y, Foot.Z + 20.0);
					if (InsideBlock(Layout, Probe) || !(OnSurface(Layout, Foot) || FMath::Abs(Foot.Z - Layout.FloorZ) < 5.0))
					{
						continue;
					}
					const bool bStone = Stones.Num() > 0 && Random.FRand() < 0.25f;
					UStaticMesh* Mesh = bStone ? Stones[Random.RandRange(0, Stones.Num() - 1)] : Plants[Random.RandRange(0, Plants.Num() - 1)];
					const FVector Extent = Mesh->GetBoundingBox().GetSize();
					const double Target = bStone ? Random.FRandRange(22.f, 48.f) : Random.FRandRange(45.f, 75.f);
					const double Scale = FMath::Clamp(Target / FMath::Max(bStone ? FMath::Max(Extent.X, Extent.Y) : Extent.Z, 1.0), 0.05, 8.0);
					FTransform Transform(FRotator(0.f, Random.FRandRange(0.f, 360.f), 0.f), FVector::ZeroVector, FVector(Scale));
					const FBox Placed = PlacedBounds(Mesh, Transform);
					Transform.SetTranslation(FVector(Foot.X, Foot.Y, Foot.Z - Placed.Min.Z - (bStone ? 6.0 : 7.0)));
					Place(Mesh, Transform, false, bStone ? 0 : 6000, bStone ? Dark : nullptr);
					++PlantCount;
				}
			}
		}
	}

	// 6. Ivy hanging over the tops of the taller walls and structures, on faces that open onto the map.
	TArray<UStaticMesh*> Ivy = Family(TEXT("3D_Plants/Ivy"), TEXT("SM_Ivy_"), { 9, 10, 11, 12, 13, 14, 15, 16, 18, 20, 21, 22, 23, 24, 25 });
	int32 IvyCount = 0;
	if (Ivy.Num() > 0)
	{
		for (const FShieldbreakMapBlock& Block : Layout.Blocks)
		{
			const FVector Size = Block.Max - Block.Min;
			if (Size.Z < 300.0 || Block.Style == Floor || Block.Style == FName(TEXT("glow")) || Block.Style == RockStyle || IsPerimeter(Layout, Block))
			{
				continue;
			}
			const FVector Center = (Block.Min + Block.Max) * 0.5;
			const FVector Normals[4] = { FVector(1, 0, 0), FVector(-1, 0, 0), FVector(0, 1, 0), FVector(0, -1, 0) };
			for (const FVector& Normal : Normals)
			{
				const bool bAlongY = Normal.X != 0.0;
				const double FaceLength = bAlongY ? Size.Y : Size.X;
				const double Offset = bAlongY ? Size.X * 0.5 : Size.Y * 0.5;
				const FVector Tangent = bAlongY ? FVector(0, 1, 0) : FVector(1, 0, 0);
				for (double Along = -FaceLength * 0.5 + 80.0; Along < FaceLength * 0.5 - 80.0; Along += 230.0)
				{
					if (Random.FRand() > 0.38f)
					{
						continue;
					}
					const FVector Lip = FVector(Center.X, Center.Y, Block.Max.Z - 4.0) + Normal * (Offset + 2.0) + Tangent * (Along + Random.FRandRange(-60.f, 60.f));
					// Only faces that open onto the map: not outside the walls, not pressed against another block.
					if (FMath::Abs(Lip.X) > Half.X - 20.0 || FMath::Abs(Lip.Y) > Half.Y - 20.0
						|| InsideBlock(Layout, Lip + Normal * 40.0 - FVector(0, 0, 60.0)))
					{
						continue;
					}
					UStaticMesh* Mesh = Ivy[Random.RandRange(0, Ivy.Num() - 1)];
					const double Length = FMath::Max(Mesh->GetBoundingBox().GetSize().Z, 1.0);
					const double Scale = FMath::Min(Random.FRandRange(0.8f, 1.4f), (Size.Z - 40.0) / Length);
					// The ivy's leaves grow toward its +Y: turn that to face out of the wall.
					const double Yaw = FMath::RadiansToDegrees(FMath::Atan2(-Normal.X, Normal.Y));
					FTransform Transform(FRotator(0.f, static_cast<float>(Yaw), 0.f), Lip, FVector(Scale));
					Place(Mesh, Transform, false, 9000);
					++IvyCount;
				}
			}
		}
	}

	// 7. Grass in drifts across the ground, short enough not to hide a crouching player.
	TArray<UStaticMesh*> GrassMeshes = Plants;
	int32 GrassCount = 0;
	if (GrassMeshes.Num() > 0)
	{
		const int32 Drifts = FMath::Clamp(static_cast<int32>(Half.X * Half.Y / 250000.0), 40, 160);
		for (int32 Drift = 0; Drift < Drifts; ++Drift)
		{
			const FVector2D Middle(Random.FRandRange(-Half.X, Half.X), Random.FRandRange(-Half.Y, Half.Y));
			const int32 Tufts = Random.RandRange(12, 22);
			for (int32 Tuft = 0; Tuft < Tufts; ++Tuft)
			{
				const FVector2D At = Middle + FVector2D(Random.FRandRange(-1.f, 1.f), Random.FRandRange(-1.f, 1.f)) * Random.FRandRange(40.f, 320.f);
				if (FMath::Abs(At.X) > Half.X - 40.0 || FMath::Abs(At.Y) > Half.Y - 40.0)
				{
					continue;
				}
				// The ground here: the highest floor, sand or grass top under the point (Sanctum's courts are raised).
				double GroundZ = Layout.FloorZ;
				for (const FShieldbreakMapBlock& Block : Layout.Blocks)
				{
					if ((Block.Style == Floor || Block.Style == Sand || Block.Style == Grass) && At.X > Block.Min.X && At.X < Block.Max.X
						&& At.Y > Block.Min.Y && At.Y < Block.Max.Y)
					{
						GroundZ = FMath::Max(GroundZ, Block.Max.Z);
					}
				}
				const FVector Foot(At.X, At.Y, GroundZ);
				if (InsideBlock(Layout, Foot + FVector(0, 0, 20.0)))
				{
					continue;
				}
				UStaticMesh* Mesh = GrassMeshes[Random.RandRange(0, GrassMeshes.Num() - 1)];
				const double Height = FMath::Max(Mesh->GetBoundingBox().GetSize().Z, 1.0);
				const double Scale = FMath::Clamp(Random.FRandRange(25.f, 45.f) / Height, 0.2, 3.0);
				FTransform Transform(FRotator(0.f, Random.FRandRange(0.f, 360.f), 0.f), FVector::ZeroVector, FVector(Scale));
				const FBox Placed = PlacedBounds(Mesh, Transform);
				Transform.SetTranslation(FVector(At.X, At.Y, GroundZ - Placed.Min.Z - 7.0));
				Place(Mesh, Transform, false, 5000);
				++GrassCount;
			}
		}
	}

	// The grass tufts (sections 5 and 7): out of the distance fields, which shade them near black under Lumen like
	// the tree crowns, and on MakeScanArt's lighter MI_SB_Grass.
	{
		// MI_SB_Grass is a Kikuyu instance: only for those meshes.
		const bool bKikuyuMeshes = GrassMeshes.Num() > 0 && GrassMeshes[0]->GetName().StartsWith(TEXT("SM_KikuyuGrass_"));
		// M_SB_Grass (our own masked material on the grass's albedo) when MakeScanArt has built it: the Megascans
		// foliage master renders the tufts near black. -SBGrassMI keeps the instance of that master.
		UMaterialInterface* GrassSurface = nullptr;
		if (bKikuyuMeshes)
		{
			if (!FParse::Param(FCommandLine::Get(), TEXT("SBGrassMI")))
			{
				GrassSurface = ShieldbreakArt::Load<UMaterialInterface>(TEXT("/Game/Shieldbreak/Art/Scan/M_SB_Grass.M_SB_Grass"));
			}
			if (!GrassSurface)
			{
				GrassSurface = ShieldbreakArt::Load<UMaterialInterface>(TEXT("/Game/Shieldbreak/Art/Scan/MI_SB_Grass.MI_SB_Grass"));
			}
		}
		TSet<UStaticMesh*> GrassSet(GrassMeshes);
		GrassSet.Append(Plants);
		for (UStaticMesh* Mesh : GrassSet)
		{
			if (UInstancedStaticMeshComponent** Instances = Groups.Find(Mesh))
			{
				(*Instances)->bAffectDistanceFieldLighting = false;
				for (int32 Slot = 0; GrassSurface && Slot < Mesh->GetStaticMaterials().Num(); ++Slot)
				{
					(*Instances)->SetMaterial(Slot, GrassSurface);
				}
			}
		}
	}

	// 8. Old paving: worn stone slabs round the middle of the map, thinning out toward the edges with grass between
	// and gaps where slabs are missing. Visual only and 5 cm proud, so movement is untouched.
	int32 SlabCount = 0;
	if (CubeMesh)
	{
		UInstancedStaticMeshComponent* Slabs = AddDecoration<UInstancedStaticMeshComponent>(TEXT("Scan"), CubeMesh);
		Slabs->SetCastShadow(false);
		Slabs->bAffectDistanceFieldLighting = false;
		Slabs->SetMaterial(0, Path);
		constexpr double Tile = 190.0, Joint = 14.0;
		const double Radius = FMath::Min(Half.X, Half.Y) * 0.75;
		for (double X = -Half.X + Tile; X < Half.X - Tile; X += Tile)
		{
			for (double Y = -Half.Y + Tile; Y < Half.Y - Tile; Y += Tile)
			{
				// Denser near the middle, broken up by a coarse pattern of patches so it reads as worn, not tiled.
				const double Falloff = 1.0 - FVector2D(X / Half.X, Y / Half.Y).Size() * 0.85;
				const double Patch = FMath::PerlinNoise2D(FVector2D(X, Y) / 1700.0) * 0.9;
				if (Falloff + Patch < 0.45 || Random.FRand() < 0.12f)
				{
					continue;
				}
				double GroundZ = Layout.FloorZ;
				for (const FShieldbreakMapBlock& Block : Layout.Blocks)
				{
					if ((Block.Style == Floor || Block.Style == Sand || Block.Style == Grass) && X > Block.Min.X && X < Block.Max.X
						&& Y > Block.Min.Y && Y < Block.Max.Y)
					{
						GroundZ = FMath::Max(GroundZ, Block.Max.Z);
					}
				}
				// Clear of every block's footprint (with a margin), so slabs never poke out of a wall's foot.
				const FVector Probe(X, Y, GroundZ + 20.0);
				bool bClear = true;
				for (const FShieldbreakMapBlock& Block : Layout.Blocks)
				{
					if (Probe.Z > Block.Min.Z && Probe.Z < Block.Max.Z + 30.0 && X > Block.Min.X - Tile && X < Block.Max.X + Tile
						&& Y > Block.Min.Y - Tile && Y < Block.Max.Y + Tile && Block.Style != Floor && Block.Style != Sand && Block.Style != Grass)
					{
						bClear = false;
						break;
					}
				}
				if (!bClear)
				{
					continue;
				}
				const double Rise = Random.FRandRange(1.5f, 3.5f);
				const FVector Size(Tile - Joint, Tile - Joint, Rise + 10.0);
				const FRotator Tilt(Random.FRandRange(-0.3f, 0.3f), Random.FRandRange(-2.f, 2.f), Random.FRandRange(-0.3f, 0.3f));
				Slabs->AddInstance(FTransform(Tilt, FVector(X, Y, GroundZ + Rise - Size.Z * 0.5), Size / 100.0));
				++SlabCount;
			}
		}
		Slabs->RegisterComponent();
		AddInstanceComponent(Slabs);
	}

	for (const TPair<UStaticMesh*, UInstancedStaticMeshComponent*>& Group : Groups)
	{
		Group.Value->RegisterComponent();
		AddInstanceComponent(Group.Value);
	}
	UE_LOG(LogShieldbreak, Log, TEXT("%s scanned art: %d carved blocks, %d rock cover boulders, %d cliffs, %d trees, %d plants and stones, %d ivy, %d grass, %d paving slabs, %d meshes."),
		*Layout.DisplayName, CarvedCount, RockBlocks.Num(), CliffCount, TreeCount, PlantCount, IvyCount, GrassCount, SlabCount, Groups.Num());
}

// ---- Scanned terrain (Creekbed, Bastion) ----

namespace ShieldbreakTerrainScanPrivate
{
	/** A family of Megascans meshes in 3D_Assets/<Folder>, named SM_<Folder>_01 .. SM_<Folder>_<Count> (missing ones skipped). */
	struct FFamily { const TCHAR* Folder; int32 Count; };

	/** What a scan set draws: rock fitted over the rock blocks, the cliff rows round the map, and stones at block feet. */
	struct FTerrainSet
	{
		TArray<FFamily> Rocks;
		TArray<FFamily> Cliffs;
		TArray<FFamily> Giants;
		/** The perimeter walls give way to the canyon (hidden, still the barrier), or stay (Bastion's fortress walls). */
		bool bHidePerimeter = true;
		/** Cliff rows: 0 on the barrier, 1 just behind, 2 the far skyline. */
		bool bRow0 = true;
		bool bStones = true;
		/** Lush (Creekbed): grass drifts on the ground, trees along the rim, a running creek and a waterfall. */
		bool bLush = false;
		/** The skyline row of giant crags (row 2). */
		bool bGiants = true;
		/** Stone slabs up to 4 m tall take the ground material (a walkable snowfield, not quarry stone). */
		bool bStoneSlabsAsGround = false;
	};

	const FTerrainSet* SetFor(FName Set)
	{
		static const TMap<FName, FTerrainSet> Sets = []
		{
			TMap<FName, FTerrainSet> Out;
			FTerrainSet& Canyon = Out.Add(FName(TEXT("Canyon")));
			Canyon.Rocks = { { TEXT("SandstoneBoulder"), 10 }, { TEXT("CanyonSandstoneRidge"), 6 } };
			Canyon.Cliffs = { { TEXT("HugeSandstoneCliff"), 6 }, { TEXT("CanyonSandstoneRidge"), 6 },
				{ TEXT("MassiveSandstoneCliff"), 6 } };
			Canyon.Giants = { { TEXT("MassiveCanyonSandstoneMesa"), 6 }, { TEXT("MassiveSandstoneCliff"), 6 } };
			// Creek: the canyon's sandstone gone green (a creek-fed valley, grass on the ground and on the rock tops).
			// The ridge scans are 1-3 m pieces: boulders only, never stretched into cliffs.
			FTerrainSet& Creek = Out.Add(FName(TEXT("Creek")));
			Creek.Rocks = Canyon.Rocks;
			Creek.Cliffs = { { TEXT("HugeSandstoneCliff"), 6 }, { TEXT("MassiveSandstoneCliff"), 6 } };
			// No skyline row: at 70-110 m the sandstone cliffs tore into floating flakes over the canyon (R19 isolated it to
			// row 2), and the row cost 8 FPS. The trees and the two near rows close the valley on their own.
			Creek.bGiants = false;
			Creek.bLush = true;
			FTerrainSet& Tundra = Out.Add(FName(TEXT("Tundra")));
			Tundra.Rocks = { { TEXT("NordicBoulder"), 8 }, { TEXT("TundraMossyBoulder"), 8 },
				{ TEXT("NordicBeachRock"), 6 } };
			Tundra.Cliffs = { { TEXT("MassiveTundraRockFormation"), 6 }, { TEXT("HugeNordicCoastalCliff"), 6 } };
			Tundra.Giants = { { TEXT("MassiveNordicCoastalCliff"), 6 }, { TEXT("MassiveTundraRockFormation"), 6 } };
			Tundra.bHidePerimeter = false;
			Tundra.bRow0 = false;
			Tundra.bStoneSlabsAsGround = !FParse::Param(FCommandLine::Get(), TEXT("SBStoneSlabs"));
			return Out;
		}();
		return Sets.Find(Set);
	}

	// Some scans carry extra non-opaque slots (dust and debris cards). With the
	// set's opaque rock forced on every slot they rendered as torn, floating streaks in front of the sky (R13, R14).
	// Those scans stay out; -SBAllTerrainScans keeps them for comparison. Each scan is logged once.
	bool UsableScan(UStaticMesh* Mesh)
	{
		const TArray<FStaticMaterial>& Slots = Mesh->GetStaticMaterials();
		FString Detail;
		bool bUsable = true;
		for (const FStaticMaterial& Slot : Slots)
		{
			const EBlendMode Blend = Slot.MaterialInterface ? Slot.MaterialInterface->GetBlendMode() : BLEND_Opaque;
			Detail += FString::Printf(TEXT(" [%s %s %d]"), *Slot.MaterialSlotName.ToString(),
				Slot.MaterialInterface ? *Slot.MaterialInterface->GetName() : TEXT("none"), static_cast<int32>(Blend));
			bUsable &= Blend == BLEND_Opaque;
		}
		bUsable &= Slots.Num() <= 1;
		const FVector Size = Mesh->GetBoundingBox().GetSize();
		// SM_MassiveSandstoneCliff_06 is a 220 m vista piece with no material of its own: not a cliff to place.
		bUsable &= Size.GetMax() < 10000.0;
		UE_LOG(LogShieldbreak, Log, TEXT("terrain scan %s: %s, %d slots, %.0fx%.0fx%.0f cm,%s"), *Mesh->GetName(),
			bUsable ? TEXT("used") : TEXT("SKIPPED"), Slots.Num(), Size.X, Size.Y, Size.Z, *Detail);
		return bUsable || FParse::Param(FCommandLine::Get(), TEXT("SBAllTerrainScans"));
	}

	TArray<UStaticMesh*> LoadFamilies(const TArray<FFamily>& Families)
	{
		TArray<UStaticMesh*> Out;
		for (const FFamily& Family : Families)
		{
			for (int32 Number = 1; Number <= Family.Count; ++Number)
			{
				if (UStaticMesh* Found = ShieldbreakScanPrivate::Mesh(*FString::Printf(TEXT("3D_Assets/%s"), Family.Folder),
					*FString::Printf(TEXT("SM_%s_%02d"), Family.Folder, Number)))
				{
					if (UsableScan(Found))
					{
						Out.Add(Found);
					}
				}
			}
		}
		return Out;
	}

	UMaterialInterface* SetMaterial(FName Set, const TCHAR* Kind)
	{
		const FString Name = FString::Printf(TEXT("MI_SB_Scan_%s%s"), *Set.ToString(), Kind);
		return ShieldbreakArt::Load<UMaterialInterface>(*FString::Printf(TEXT("/Game/Shieldbreak/Art/Scan/%s.%s"), *Name, *Name));
	}
}

bool ShieldbreakMapArt::TerrainScanReady(FName MapId)
{
	const FShieldbreakMapLook& Look = GetLook(MapId);
	if (Look.ScanSet.IsNone() || FParse::Param(FCommandLine::Get(), TEXT("SBNoTerrainScan")) || IsRunningDedicatedServer())
	{
		return false;
	}
	return ShieldbreakTerrainScanPrivate::SetFor(Look.ScanSet) && ShieldbreakTerrainScanPrivate::SetMaterial(Look.ScanSet, TEXT("Ground"))
		&& ShieldbreakTerrainScanPrivate::SetMaterial(Look.ScanSet, TEXT("Rock"));
}

void AShieldbreakArena::BuildTerrainScan()
{
	using namespace ShieldbreakScanPrivate;
	using namespace ShieldbreakTerrainScanPrivate;
	if (GetNetMode() == NM_DedicatedServer || !ShieldbreakMapArt::TerrainScanReady(MapId))
	{
		return;
	}
	const FShieldbreakMapLook& Look = ShieldbreakMapArt::GetLook(MapId);
	const FTerrainSet& Set = *SetFor(Look.ScanSet);
	UMaterialInterface* Ground = SetMaterial(Look.ScanSet, TEXT("Ground"));
	UMaterialInterface* Rock = SetMaterial(Look.ScanSet, TEXT("Rock"));
	UMaterialInterface* Stone = SetMaterial(Look.ScanSet, TEXT("Stone"));
	const bool bLumen = ShieldbreakArenaPrivate::UsesLumen();
	FRandomStream Random(static_cast<int32>(GetTypeHash(MapId.ToString())) ^ 0x7E44);
	const TArray<UStaticMesh*> Rocks = LoadFamilies(Set.Rocks);
	const TArray<UStaticMesh*> Cliffs = LoadFamilies(Set.Cliffs);
	const TArray<UStaticMesh*> Giants = LoadFamilies(Set.Giants);

	// Grouped by mesh AND shadow casting: Canyon uses CanyonSandstoneRidge both as fitted rock (shadowed) and as
	// cliff (unshadowed); keyed by mesh alone, the first rock turned every ridge cliff into a shadow caster
	// (R14: Nanite shadows 1.4 ms, Creekbed 123 FPS against 179 without the scans).
	TMap<TTuple<UStaticMesh*, bool>, UInstancedStaticMeshComponent*> Groups;
	auto Place = [&](UStaticMesh* Mesh, const FTransform& Transform, bool bShadow, int32 CullDistance = 0)
	{
		UInstancedStaticMeshComponent*& Instances = Groups.FindOrAdd(MakeTuple(Mesh, bShadow));
		if (!Instances)
		{
			Instances = AddDecoration<UInstancedStaticMeshComponent>(TEXT("Terrain"), Mesh);
			Instances->SetCastShadow(bShadow);
			Instances->bAffectDistanceFieldLighting = bLumen;
			// The scans' own master material renders black in this project: the set's world-projected rock instead.
			for (int32 Slot = 0; Slot < Mesh->GetStaticMaterials().Num(); ++Slot)
			{
				Instances->SetMaterial(Slot, Rock);
			}
			if (CullDistance > 0)
			{
				Instances->SetCullDistances(CullDistance * 3 / 4, CullDistance);
			}
		}
		Instances->AddInstance(Transform);
	};

	// 1. Surfaces: scanned ground underfoot (floor, sand banks, the creek's slopes), scanned rock on the rock blocks
	// (hidden under their fitted rock below, as on Sanctum: drawn, the flat box faces showed through everywhere),
	// scanned stone on the stone.
	static const FName Floor(TEXT("floor")), Sand(TEXT("sand")), RockStyle(TEXT("rock")), StoneStyle(TEXT("stone"));
	const int32 NumBlocks = Layout.Blocks.Num();
	TArray<int32> RockBlocks;
	int32 Surfaced = 0;
	for (int32 Index = 0; Index < Pieces.Num(); ++Index)
	{
		UStaticMeshComponent* Piece = Pieces[Index];
		const bool bBlock = Index < NumBlocks;
		const FName Style = bBlock ? Layout.Blocks[Index].Style
			: Layout.Ramps.IsValidIndex(Index - NumBlocks) ? Layout.Ramps[Index - NumBlocks].Style : NAME_None;
		if (!Piece)
		{
			continue;
		}
		if (bBlock && Set.bHidePerimeter && IsPerimeter(Layout, Layout.Blocks[Index]))
		{
			Piece->bAffectIndirectLightingWhileHidden = true;
			Piece->SetVisibility(false);
			continue;
		}
		// Low stone slabs are ground to walk on (Bastion's plateau): the set's ground, which on the tundra carries the
		// snow the pit floor shows; the quarry-stone instance stays on the taller stone (walls, plinths).
		const bool bLowSlab = bBlock && Style == StoneStyle && Set.bStoneSlabsAsGround
			&& Layout.Blocks[Index].Max.Z - Layout.Blocks[Index].Min.Z <= 400.0;
		UMaterialInterface* Surface = (Style == Floor || Style == Sand || bLowSlab) ? Ground
			: Style == RockStyle ? (bBlock ? Rock : Ground)
			: (Style == StoneStyle && Stone) ? Stone : nullptr;
		if (!Surface)
		{
			continue;
		}
		Piece->SetMaterial(0, Surface);
		++Surfaced;
		if (bBlock && Style == RockStyle)
		{
			RockBlocks.Add(Index);
		}
	}
	if (Rocks.Num() > 0)
	{
		for (const int32 Index : RockBlocks)
		{
			Pieces[Index]->bAffectIndirectLightingWhileHidden = true;
			Pieces[Index]->SetVisibility(false);
		}
	}

	// 2. Scanned rock fitted over each rock block. Long blocks are split into pieces no more than twice as long as
	// they are deep, each fitted to the scan whose proportions match best, so a mesa reads as a run of rock, not one
	// stretched boulder. The fit stands 30 cm proud of the box at most, so cover and footing stay where they look.
	int32 RockCount = 0;
	if (Rocks.Num() > 0)
	{
		for (const int32 Index : RockBlocks)
		{
			const FShieldbreakMapBlock& Block = Layout.Blocks[Index];
			const FVector Size = Block.Max - Block.Min;
			const bool bAlongX = Size.X >= Size.Y;
			const double Long = bAlongX ? Size.X : Size.Y, Deep = bAlongX ? Size.Y : Size.X;
			const int32 Count = FMath::Clamp(FMath::CeilToInt32(Long / FMath::Max(Deep * 2.0, 300.0)), 1, 12);
			const double Step = Long / Count;
			for (int32 Part = 0; Part < Count; ++Part)
			{
				const double PartLong = Step + (Count > 1 ? 80.0 : 0.0);
				const FVector PartSize = bAlongX ? FVector(PartLong, Size.Y, Size.Z) : FVector(Size.X, PartLong, Size.Z);
				FVector Center = (Block.Min + Block.Max) * 0.5;
				(bAlongX ? Center.X : Center.Y) = (bAlongX ? Block.Min.X : Block.Min.Y) + Step * (Part + 0.5);
				// Best proportions (footprint aspect and height to depth), from a random two of the best three.
				const double Aspect = FMath::Max(PartSize.X, PartSize.Y) / FMath::Max(FMath::Min(PartSize.X, PartSize.Y), 1.0);
				const double Rise = PartSize.Z / FMath::Max(FMath::Min(PartSize.X, PartSize.Y), 1.0);
				TArray<TPair<double, UStaticMesh*>> Ranked;
				for (UStaticMesh* Mesh : Rocks)
				{
					const FVector E = Mesh->GetBoundingBox().GetSize();
					const double MA = FMath::Max(E.X, E.Y) / FMath::Max(FMath::Min(E.X, E.Y), 1.0);
					const double MR = E.Z / FMath::Max(FMath::Min(E.X, E.Y), 1.0);
					Ranked.Add({ FMath::Abs(FMath::Loge(MA / Aspect)) + 0.6 * FMath::Abs(FMath::Loge(FMath::Max(MR, 0.05) / FMath::Max(Rise, 0.05))), Mesh });
				}
				Ranked.Sort([](const TPair<double, UStaticMesh*>& A, const TPair<double, UStaticMesh*>& B) { return A.Key < B.Key; });
				UStaticMesh* Mesh = Ranked[Random.RandRange(0, FMath::Min(2, Ranked.Num() - 1))].Value;
				const FVector E = Mesh->GetBoundingBox().GetSize();
				// Turn the mesh so its long side follows the part's long side (and sometimes flip it end for end).
				const bool bMeshAlongX = E.X >= E.Y;
				const bool bPartAlongX = PartSize.X >= PartSize.Y;
				const float Yaw = (bMeshAlongX == bPartAlongX ? 0.f : 90.f) + (Random.FRand() < 0.5f ? 180.f : 0.f);
				const FVector Turned = FMath::IsNearlyEqual(FMath::Fmod(Yaw, 180.f), 90.f) ? FVector(E.Y, E.X, E.Z) : E;
				// A scan is rounder than its bounds: 18% over the box (at most 1.2 m a side) so it wraps the collision.
				const FVector Fit((PartSize.X + FMath::Min(PartSize.X * 0.18, 240.0)) / FMath::Max(Turned.X, 1.0),
					(PartSize.Y + FMath::Min(PartSize.Y * 0.18, 240.0)) / FMath::Max(Turned.Y, 1.0), (PartSize.Z * 1.08 + 20.0) / FMath::Max(Turned.Z, 1.0));
				const FVector Scale = FMath::IsNearlyEqual(FMath::Fmod(Yaw, 180.f), 90.f) ? FVector(Fit.Y, Fit.X, Fit.Z) : Fit;
				FTransform Transform(FRotator(0.f, Yaw, 0.f), FVector::ZeroVector, Scale);
				const FBox Placed = PlacedBounds(Mesh, Transform);
				Transform.SetTranslation(FVector(Center.X - Placed.GetCenter().X, Center.Y - Placed.GetCenter().Y, Block.Min.Z - 15.0 - Placed.Min.Z));
				Place(Mesh, Transform, true);
				++RockCount;
			}
		}
	}

	// 3. Stones at the feet of the rock blocks, where the rock meets the ground. Low (under 45 cm), so never cover.
	const TArray<UStaticMesh*> Stones = Family(TEXT("3D_Assets/SmallStonesPack"), TEXT("SM_SmallStonesPack_"), { 1, 2, 3, 4, 5, 6, 7 });
	const FVector2D Half = Layout.HalfExtent;
	int32 StoneCount = 0;
	if (Set.bStones && Stones.Num() > 0 && !FParse::Param(FCommandLine::Get(), TEXT("SBNoStones"))) // -SBNoStones: diagnosis
	{
		for (const int32 Index : RockBlocks)
		{
			const FShieldbreakMapBlock& Block = Layout.Blocks[Index];
			const FVector Size = Block.Max - Block.Min;
			const FVector Center = (Block.Min + Block.Max) * 0.5;
			const FVector Normals[4] = { FVector(1, 0, 0), FVector(-1, 0, 0), FVector(0, 1, 0), FVector(0, -1, 0) };
			for (const FVector& Normal : Normals)
			{
				const bool bAlongY = Normal.X != 0.0;
				const double FaceLength = bAlongY ? Size.Y : Size.X;
				const double Offset = bAlongY ? Size.X * 0.5 : Size.Y * 0.5;
				const FVector Tangent = bAlongY ? FVector(0, 1, 0) : FVector(1, 0, 0);
				for (double Along = -FaceLength * 0.5 + 60.0; Along < FaceLength * 0.5 - 60.0; Along += 220.0)
				{
					if (Random.FRand() > 0.45f)
					{
						continue;
					}
					const FVector Foot = FVector(Center.X, Center.Y, Block.Min.Z) + Normal * (Offset + Random.FRandRange(40.f, 90.f)) + Tangent * (Along + Random.FRandRange(-60.f, 60.f));
					if (FMath::Abs(Foot.X) > Half.X - 30.0 || FMath::Abs(Foot.Y) > Half.Y - 30.0)
					{
						continue;
					}
					if (InsideBlock(Layout, Foot + FVector(0, 0, 20.0)) || !(OnSurface(Layout, Foot) || FMath::Abs(Foot.Z - Layout.FloorZ) < 5.0))
					{
						continue;
					}
					UStaticMesh* Mesh = Stones[Random.RandRange(0, Stones.Num() - 1)];
					const FVector Extent = Mesh->GetBoundingBox().GetSize();
					const double Scale = FMath::Clamp(Random.FRandRange(25.f, 55.f) / FMath::Max(FMath::Max(Extent.X, Extent.Y), 1.0), 0.05, 8.0);
					FTransform Transform(FRotator(0.f, Random.FRandRange(0.f, 360.f), 0.f), FVector::ZeroVector, FVector(Scale));
					const FBox Placed = PlacedBounds(Mesh, Transform);
					if (Placed.GetSize().Z > 45.0)
					{
						continue;
					}
					Transform.SetTranslation(FVector(Foot.X, Foot.Y, Foot.Z - Placed.Min.Z - 6.0));
					Place(Mesh, Transform, false, 6000);
					++StoneCount;
				}
			}
		}
	}

	// 4. Cliffs round the map: rows on the barrier (the canyon walls), just behind it, and giant crags for the skyline.
	// The landmark side (the arch, the watchtower) leaves its middle open in the near rows so the landmark shows.
	// The cliffs stand beyond the walls; Lumen lights them, so they cast no sun shadows (see below).
	int32 CliffCount = 0;
	struct FSide { FVector Out; FVector Along; double Wall; double Length; };
	const FSide Sides[4] = {
		{ FVector(1, 0, 0), FVector(0, 1, 0), Half.X, Half.Y }, { FVector(-1, 0, 0), FVector(0, 1, 0), Half.X, Half.Y },
		{ FVector(0, 1, 0), FVector(1, 0, 0), Half.Y, Half.X }, { FVector(0, -1, 0), FVector(1, 0, 0), Half.Y, Half.X } };
	const double BackdropZ = Layout.FloorZ - 400.0;
	int32 RowMask = 7; // -SBTerrainRows=<bits>: which cliff rows to place (1 barrier, 2 behind it, 4 giants), for diagnosis
	FParse::Value(FCommandLine::Get(), TEXT("SBTerrainRows="), RowMask);
	for (int32 SideIndex = 0; SideIndex < 4; ++SideIndex)
	{
		const FSide& Side = Sides[SideIndex];
		// Creekbed's arch stands past the south (-Y) side, Bastion's watchtower past the north (+Y).
		const bool bCanyon = Look.ScanSet == FName(TEXT("Canyon")) || Look.ScanSet == FName(TEXT("Creek"));
		const bool bLandmarkSide = (bCanyon && Side.Out.Y < 0.0) || (Look.ScanSet == FName(TEXT("Tundra")) && Side.Out.Y > 0.0);
		const double LandmarkAlong = bCanyon ? 600.0 : 0.0;
		for (int32 Row = Set.bRow0 ? 0 : 1; Row < (Set.bGiants ? 3 : 2); ++Row)
		{
			if (!(RowMask & (1 << Row)))
			{
				continue;
			}
			const TArray<UStaticMesh*>& Pool = (Row == 2 && Giants.Num() > 0) ? Giants : Cliffs;
			if (Pool.Num() == 0)
			{
				continue;
			}
			const double Gap = Row == 0 ? 10.0 : Row == 1 ? 1500.0 : 6500.0;
			const double Reach = Side.Length + (Row == 0 ? 1800.0 : Row == 1 ? 3500.0 : 9000.0);
			double Along = -Reach;
			while (Along < Reach)
			{
				UStaticMesh* Mesh = Pool[Random.RandRange(0, Pool.Num() - 1)];
				const FVector Extent = Mesh->GetBoundingBox().GetSize();
				const double Height = Row == 0 ? Random.FRandRange(1800.f, 2800.f) : Row == 1 ? Random.FRandRange(3000.f, 5000.f) : Random.FRandRange(7000.f, 11000.f);
				const double Width = Row == 0 ? Random.FRandRange(1200.f, 2000.f) : Row == 1 ? Random.FRandRange(2200.f, 3500.f) : Random.FRandRange(5000.f, 8000.f);
				double Flat = FMath::Clamp(Width / FMath::Max(FMath::Max(Extent.X, Extent.Y), 1.0), 0.3, 60.0);
				double Tall = FMath::Clamp(Height / FMath::Max(Extent.Z, 1.0), 0.3, 60.0);
				// A flat scan stretched 5-30x upward (a ridge or a low formation made into a cliff) tore into streaks
				// against the sky (R13-R15). Height may be at most twice the width's scale: past that, the two meet
				// halfway (wider and lower).
				if (Tall > Flat * 2.0)
				{
					const double Meet = FMath::Sqrt(Tall / (Flat * 2.0));
					Flat *= Meet;
					Tall /= Meet;
				}
				FTransform Transform(FRotator(0.f, Random.FRandRange(0.f, 360.f), 0.f), FVector::ZeroVector, FVector(Flat, Flat, Tall));
				const FBox Placed = PlacedBounds(Mesh, Transform);
				const double Spread = FVector::DotProduct(Side.Along, Placed.GetSize());
				const double Middle = Along + Spread * 0.5;
				const bool bOpen = bLandmarkSide && Row < 2 && FMath::Abs(Middle - LandmarkAlong) < 1800.0 + Spread * 0.3;
				if (!bOpen)
				{
					const bool bPositive = Side.Out.X + Side.Out.Y > 0.0;
					const double Inner = FVector::DotProduct(Side.Out, bPositive ? Placed.Min : Placed.Max);
					const double Offset = Side.Wall + Gap - Inner;
					const FVector At = Side.Out * Offset + Side.Along * (Middle - FVector::DotProduct(Side.Along, Placed.GetCenter()));
					Transform.SetTranslation(FVector(At.X, At.Y, BackdropZ + 50.0 - Placed.Min.Z));
					// No shadows from the cliffs: Nanite cliffs in the sun's cascades cost 1.3 ms (R13 GPU profile).
					Place(Mesh, Transform, false);
					++CliffCount;
				}
				Along += FMath::Max(Spread * (Row == 0 ? 0.45 : Row == 1 ? 0.62 : 0.7), 500.0);
			}
		}
	}


	// 5. Lush sets (Creekbed): the creek's water and its waterfall, trees along the rim, grass drifts on the banks.
	// Plants keep their own materials (or ours below), so they are grouped apart from the rock.
	int32 TreeCount = 0, GrassCount = 0, WaterCount = 0;
	TMap<UStaticMesh*, UInstancedStaticMeshComponent*> PlantGroups;
	auto PlacePlant = [&](UStaticMesh* Mesh, const FTransform& Transform, int32 CullDistance)
	{
		UInstancedStaticMeshComponent*& Instances = PlantGroups.FindOrAdd(Mesh);
		if (!Instances)
		{
			Instances = AddDecoration<UInstancedStaticMeshComponent>(TEXT("Terrain"), Mesh);
			Instances->SetCastShadow(false);
			// Out of the distance fields: a crown's or a tuft's own field shades it near black under Lumen.
			Instances->bAffectDistanceFieldLighting = false;
			if (CullDistance > 0)
			{
				Instances->SetCullDistances(CullDistance * 3 / 4, CullDistance);
			}
		}
		Instances->AddInstance(Transform);
	};
	if (Set.bLush && !FParse::Param(FCommandLine::Get(), TEXT("SBNoLush")))
	{
		// 5a. Water: a sheet just over the creek bed (ankle deep: feet stay on the bed, no collision), and a
		// waterfall down the north cliff into the gorge under the arch. MakeScanArt's MI_SB_Water / MI_SB_Waterfall.
		UStaticMesh* Plane = ShieldbreakArt::Load<UStaticMesh>(TEXT("/Engine/BasicShapes/Plane.Plane"));
		UMaterialInterface* Water = ShieldbreakArt::Load<UMaterialInterface>(TEXT("/Game/Shieldbreak/Art/Scan/MI_SB_Water.MI_SB_Water"));
		UMaterialInterface* Fall = ShieldbreakArt::Load<UMaterialInterface>(TEXT("/Game/Shieldbreak/Art/Scan/MI_SB_Waterfall.MI_SB_Waterfall"));
		if (Plane && Water)
		{
			for (const FBox& Block : Look.Water)
			{
				UStaticMeshComponent* Sheet = AddDecoration<UStaticMeshComponent>(TEXT("Water"), Plane);
				const FVector Size = Block.Max - Block.Min;
				const bool bFall = Size.Z > 300.0 && Fall;
				Sheet->SetCastShadow(false);
				Sheet->bAffectDistanceFieldLighting = false;
				Sheet->SetMaterial(0, bFall ? Fall : Water);
				if (bFall)
				{
					// Upright, across the block's long side.
					const bool bAlongX = Size.X >= Size.Y;
					const FVector Center((Block.Min.X + Block.Max.X) * 0.5, (Block.Min.Y + Block.Max.Y) * 0.5, (Block.Min.Z + Block.Max.Z) * 0.5);
					Sheet->SetRelativeTransform(FTransform(bAlongX ? FRotator(0.f, 0.f, 90.f) : FRotator(0.f, 90.f, 90.f), Center,
						FVector((bAlongX ? Size.X : Size.Y) / 100.0, Size.Z / 100.0, 1.0)));
				}
				else
				{
					Sheet->SetRelativeTransform(FTransform(FRotator::ZeroRotator, FVector((Block.Min.X + Block.Max.X) * 0.5, (Block.Min.Y + Block.Max.Y) * 0.5, Block.Max.Z),
						FVector(Size.X / 100.0, Size.Y / 100.0, 1.0)));
				}
				Sheet->RegisterComponent();
				AddInstanceComponent(Sheet);
				++WaterCount;
			}
		}

		// 5b. Trees along the rim, rooted on the backdrop ground between the barrier cliffs and the next row; crowns
		// show over the rim. Visual only, outside the play space.
		const TArray<UStaticMesh*> Trees = Family(TEXT("3D_Plants/EuropeanHornbeam/Geometry/SimpleWind"), TEXT("SM_EuropeanHornbeam_Forest_"), { 1, 2, 3, 4, 5, 7, 8 });
		// The Megascans foliage master renders black here (like the grass): MakeScanArt's own M_SB_Leaves on the leaf
		// cards, the mossy creek rock (world projected, so it reads as bark at this range) on the trunks.
		UMaterialInterface* Leaves = ShieldbreakArt::Load<UMaterialInterface>(TEXT("/Game/Shieldbreak/Art/Scan/M_SB_Leaves.M_SB_Leaves"));
		if (!Leaves)
		{
			Leaves = ShieldbreakArt::Load<UMaterialInterface>(TEXT("/Game/Shieldbreak/Art/Scan/MI_SB_Leaves.MI_SB_Leaves"));
		}
		UMaterialInterface* Bark = ShieldbreakArt::Load<UMaterialInterface>(TEXT("/Game/Shieldbreak/Art/Scan/MI_SB_Scan_CreekRock.MI_SB_Scan_CreekRock"));
		int32 TreeTotal = 50; // 70 cost about 8 FPS (R19)
		FParse::Value(FCommandLine::Get(), TEXT("SBTrees="), TreeTotal);
		for (int32 Index = 0; Trees.Num() > 0 && Index < TreeTotal; ++Index)
		{
			const double Angle = Random.FRandRange(0.f, static_cast<float>(UE_TWO_PI));
			const FVector2D Dir(FMath::Cos(Angle), FMath::Sin(Angle));
			const double ToWall = FMath::Min(Half.X / FMath::Max(FMath::Abs(Dir.X), 1e-3), Half.Y / FMath::Max(FMath::Abs(Dir.Y), 1e-3));
			const double Distance = ToWall + Random.FRandRange(1600.f, 4200.f); // crowns clear of the corner cameras and the rim
			UStaticMesh* Mesh = Trees[Random.RandRange(0, Trees.Num() - 1)];
			const double Height = Random.FRandRange(2400.f, 3800.f);
			const double Scale = FMath::Clamp(Height / FMath::Max(Mesh->GetBoundingBox().GetSize().Z, 1.0), 0.3, 6.0);
			FTransform Transform(FRotator(0.f, Random.FRandRange(0.f, 360.f), 0.f), FVector::ZeroVector, FVector(Scale));
			const FBox Placed = PlacedBounds(Mesh, Transform);
			Transform.SetTranslation(FVector(Dir.X * Distance, Dir.Y * Distance, BackdropZ + 50.0 - Placed.Min.Z));
			PlacePlant(Mesh, Transform, 0);
			++TreeCount;
		}
		for (UStaticMesh* Mesh : Trees)
		{
			UInstancedStaticMeshComponent** Instances = PlantGroups.Find(Mesh);
			for (int32 Slot = 0; Instances && Slot < Mesh->GetStaticMaterials().Num(); ++Slot)
			{
				const bool bLeafSlot = Mesh->GetStaticMaterials()[Slot].MaterialSlotName == FName(TEXT("TwoSided"));
				if (UMaterialInterface* Surface = bLeafSlot ? Leaves : Bark)
				{
					(*Instances)->SetMaterial(Slot, Surface);
				}
			}
		}

		// 5c. Grass in drifts on the banks and ledges (never in the water), short enough not to hide a crouching
		// player, on our own M_SB_Grass (the Megascans foliage master renders it near black).
		const TArray<UStaticMesh*> Grass = Family(TEXT("3D_Plants/KikuyuGrass"), TEXT("SM_KikuyuGrass_"), { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10 });
		UMaterialInterface* GrassSurface = ShieldbreakArt::Load<UMaterialInterface>(TEXT("/Game/Shieldbreak/Art/Scan/M_SB_Grass.M_SB_Grass"));
		const int32 Drifts = FMath::Clamp(static_cast<int32>(Half.X * Half.Y / 440000.0), 30, 90);
		for (int32 Drift = 0; Grass.Num() > 0 && GrassSurface && Drift < Drifts; ++Drift)
		{
			const FVector2D Middle(Random.FRandRange(-Half.X, Half.X), Random.FRandRange(-Half.Y, Half.Y));
			const int32 Tufts = Random.RandRange(14, 26);
			for (int32 Tuft = 0; Tuft < Tufts; ++Tuft)
			{
				const FVector2D At = Middle + FVector2D(Random.FRandRange(-1.f, 1.f), Random.FRandRange(-1.f, 1.f)) * Random.FRandRange(40.f, 340.f);
				if (FMath::Abs(At.X) > Half.X - 40.0 || FMath::Abs(At.Y) > Half.Y - 40.0)
				{
					continue;
				}
				double GroundZ = Layout.FloorZ;
				for (const FShieldbreakMapBlock& Block : Layout.Blocks)
				{
					if ((Block.Style == Floor || Block.Style == Sand) && At.X > Block.Min.X && At.X < Block.Max.X && At.Y > Block.Min.Y && At.Y < Block.Max.Y)
					{
						GroundZ = FMath::Max(GroundZ, Block.Max.Z);
					}
				}
				bool bWet = false;
				for (const FBox& Sheet : Look.Water)
				{
					bWet |= At.X > Sheet.Min.X - 60.0 && At.X < Sheet.Max.X + 60.0 && At.Y > Sheet.Min.Y - 60.0 && At.Y < Sheet.Max.Y + 60.0
						&& GroundZ < Sheet.Max.Z + 20.0;
				}
				const FVector Foot(At.X, At.Y, GroundZ);
				if (bWet || InsideBlock(Layout, Foot + FVector(0, 0, 20.0)))
				{
					continue;
				}
				UStaticMesh* Mesh = Grass[Random.RandRange(0, Grass.Num() - 1)];
				const double Height = FMath::Max(Mesh->GetBoundingBox().GetSize().Z, 1.0);
				const double Scale = FMath::Clamp(Random.FRandRange(28.f, 50.f) / Height, 0.2, 3.0);
				FTransform Transform(FRotator(0.f, Random.FRandRange(0.f, 360.f), 0.f), FVector::ZeroVector, FVector(Scale));
				const FBox Placed = PlacedBounds(Mesh, Transform);
				Transform.SetTranslation(FVector(At.X, At.Y, GroundZ - Placed.Min.Z - 7.0));
				PlacePlant(Mesh, Transform, 4000);
				++GrassCount;
			}
		}
		for (UStaticMesh* Mesh : Grass)
		{
			UInstancedStaticMeshComponent** Instances = PlantGroups.Find(Mesh);
			for (int32 Slot = 0; Instances && GrassSurface && Slot < Mesh->GetStaticMaterials().Num(); ++Slot)
			{
				(*Instances)->SetMaterial(Slot, GrassSurface);
			}
		}
	}
	for (const TPair<UStaticMesh*, UInstancedStaticMeshComponent*>& Group : PlantGroups)
	{
		Group.Value->RegisterComponent();
		AddInstanceComponent(Group.Value);
	}

	for (const TPair<TTuple<UStaticMesh*, bool>, UInstancedStaticMeshComponent*>& Group : Groups)
	{
		Group.Value->RegisterComponent();
		AddInstanceComponent(Group.Value);
	}
	UE_LOG(LogShieldbreak, Log, TEXT("%s scanned terrain (%s): %d surfaces, %d fitted rocks over %d rock blocks, %d stones, %d cliffs, %d meshes (%d rock, %d cliff, %d giant scans loaded); %d water sheets, %d trees, %d grass tufts."),
		*Layout.DisplayName, *Look.ScanSet.ToString(), Surfaced, RockCount, RockBlocks.Num(), StoneCount, CliffCount, Groups.Num(), Rocks.Num(), Cliffs.Num(), Giants.Num(),
		WaterCount, TreeCount, GrassCount);
}
