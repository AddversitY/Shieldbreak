#include "Game/ShieldbreakKeelLoop5StructKit.h"

#include "Shieldbreak.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Game/ShieldbreakArena.h"
#include "Game/ShieldbreakKeelLoop5Declutter.h"
#include "Game/ShieldbreakMaps.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Visuals/ShieldbreakArt.h"

// PLAN BEGIN. Tools/check_keel_loop5_struct_kit.py repeats this planning in Python to check clearances, and reads the numbers
// below from here. Change both together.
namespace ShieldbreakKeelLoop5StructKitPrivate
{
	using namespace ShieldbreakKeelLoop5StructKit;

	// The pieces' authored sizes in cm. Depth is never scaled.
	constexpr double StringerLength = 200.0;
	constexpr double ArmorWidth = 150.0, ArmorHeight = 160.0;
	constexpr double FasciaLength = 200.0, FasciaHeight = 58.0;
	constexpr double ButtressWidth = 160.0, ButtressHeight = 380.0;
	/** A pilaster starts another course above this height: few, tall courses keep a pillar calm. */
	constexpr double TallestCourse = 460.0;
	constexpr double CapHeight = 160.0;
	/** How far the fascia stands out, and the room a ramp's stringer needs beside the ramp. */
	constexpr double FasciaDepth = 20.0, RampMargin = 24.0;
	/** The pod's end plating stands this far off its block. */
	constexpr double PodSkin = 9.0;
	/** The highest ceiling a pillar reaches. */
	constexpr double CeilingZ = 1500.0;

	/** One vertical side of a block. */
	struct FSide
	{
		bool bAlongX;     // the face runs along X, so it looks along Y
		double Out;       // +1 or -1 on the axis it looks along
		double Plane;     // where it stands on that axis
		double From, To;  // its run
	};

	struct FSpan
	{
		double From, To;
		double Length() const { return To - From; }
		double Middle() const { return (From + To) * 0.5; }
	};

	using FSpans = TArray<FSpan, TInlineAllocator<4>>;

	void Sides(const FShieldbreakMapBlock& Block, FSide (&Out)[4])
	{
		Out[0] = { false, 1.0, Block.Max.X, Block.Min.Y, Block.Max.Y };
		Out[1] = { false, -1.0, Block.Min.X, Block.Min.Y, Block.Max.Y };
		Out[2] = { true, 1.0, Block.Max.Y, Block.Min.X, Block.Max.X };
		Out[3] = { true, -1.0, Block.Min.Y, Block.Min.X, Block.Max.X };
	}

	void Cut(FSpans& Spans, double From, double To)
	{
		FSpans Left;
		for (const FSpan& Span : Spans)
		{
			if (To <= Span.From || From >= Span.To)
			{
				Left.Add(Span);
				continue;
			}
			if (From > Span.From) { Left.Add({ Span.From, From }); }
			if (To < Span.To) { Left.Add({ To, Span.To }); }
		}
		Spans = Left;
	}

	/** The blocks standing against a side between Z0 and Z1: Visit(along from, along to, bottom, top). */
	template <typename TVisit>
	void Against(const FShieldbreakMapLayout& Layout, const FSide& Side, double Z0, double Z1, TVisit Visit)
	{
		const double Probe = Side.Plane + Side.Out * 8.0;
		for (const FShieldbreakMapBlock& Block : Layout.Blocks)
		{
			const double Near = Side.bAlongX ? Block.Min.Y : Block.Min.X, Far = Side.bAlongX ? Block.Max.Y : Block.Max.X;
			if (Probe > Near && Probe < Far && Block.Min.Z < Z1 - 1.0 && Block.Max.Z > Z0 + 1.0)
			{
				Visit(Side.bAlongX ? Block.Min.X : Block.Min.Y, Side.bAlongX ? Block.Max.X : Block.Max.Y, Block.Min.Z, Block.Max.Z);
			}
		}
	}

	/** The parts of a side that show between Z0 and Z1, with room left for the stringers of the ramps that meet it. */
	FSpans Showing(const FShieldbreakMapLayout& Layout, const FSide& Side, double Z0, double Z1, double Shortest)
	{
		FSpans Spans;
		Spans.Add({ Side.From, Side.To });
		Against(Layout, Side, Z0, Z1, [&Spans](double From, double To, double, double) { Cut(Spans, From, To); });
		const double Probe = Side.Plane + Side.Out * 8.0;
		for (const FShieldbreakMapRamp& Ramp : Layout.Ramps)
		{
			const bool bRunsAlongX = FMath::Abs(Ramp.End.X - Ramp.Start.X) > FMath::Abs(Ramp.End.Y - Ramp.Start.Y);
			const double HalfX = bRunsAlongX ? 0.0 : Ramp.Width * 0.5, HalfY = bRunsAlongX ? Ramp.Width * 0.5 : 0.0;
			const double X0 = FMath::Min(Ramp.Start.X, Ramp.End.X) - HalfX, X1 = FMath::Max(Ramp.Start.X, Ramp.End.X) + HalfX;
			const double Y0 = FMath::Min(Ramp.Start.Y, Ramp.End.Y) - HalfY, Y1 = FMath::Max(Ramp.Start.Y, Ramp.End.Y) + HalfY;
			const double Low = FMath::Min(Ramp.Start.Z, Ramp.End.Z) - Ramp.Thickness, High = FMath::Max(Ramp.Start.Z, Ramp.End.Z);
			if (Probe > (Side.bAlongX ? Y0 : X0) && Probe < (Side.bAlongX ? Y1 : X1) && Low < Z1 - 1.0 && High > Z0 + 1.0)
			{
				Cut(Spans, (Side.bAlongX ? X0 : Y0) - RampMargin, (Side.bAlongX ? X1 : Y1) + RampMargin);
			}
		}
		Spans.RemoveAll([Shortest](const FSpan& Span) { return Span.Length() < Shortest; });
		return Spans;
	}

	/** Where a side starts to show: the top of whatever stands against all of its foot. */
	double Foot(const FShieldbreakMapLayout& Layout, const FSide& Side, double Z0, double Z1)
	{
		for (bool bRaised = true; bRaised;)
		{
			bRaised = false;
			Against(Layout, Side, Z0, Z1, [&](double From, double To, double Bottom, double Top)
			{
				if (From <= Side.From + 1.0 && To >= Side.To - 1.0 && Bottom <= Z0 + 1.0 && Top > Z0 + 1.0)
				{
					Z0 = Top;
					bRaised = true;
				}
			});
		}
		return Z0;
	}

	struct FBuilder
	{
		TArray<FPlacement> Out;

		void Add(int32 Kind, const FTransform& At)
		{
			Out.Add({ Kind, At, At.GetLocation().X < 0.0 ? 0 : 1 });
		}

		/** The pieces face along +Y: turn that to look out of the side. */
		void OnSide(int32 Kind, const FSide& Side, double Along, double Z, const FVector& Scale)
		{
			const double Yaw = Side.bAlongX ? (Side.Out > 0.0 ? 0.0 : 180.0) : (Side.Out > 0.0 ? -90.0 : 90.0);
			const FVector Spot = Side.bAlongX ? FVector(Along, Side.Plane, Z) : FVector(Side.Plane, Along, Z);
			Add(Kind, FTransform(FRotator(0.0, Yaw, 0.0), Spot, Scale));
		}

		/** A row of one piece that fills the span exactly. Where the span crosses the middle of the map the count is even, so a
		 *  joint falls on the line between the two halves. */
		void Row(int32 Kind, const FSide& Side, const FSpan& Span, double Length, double Z, double ScaleZ)
		{
			int32 Count = FMath::Max(1, FMath::RoundToInt32(Span.Length() / Length));
			if (Side.bAlongX && FMath::Abs(Span.Middle()) < 1.0 && Count % 2)
			{
				++Count;
			}
			const double Step = Span.Length() / Count;
			for (int32 Index = 0; Index < Count; ++Index)
			{
				OnSide(Kind, Side, Span.From + (Index + 0.5) * Step, Z, FVector(Step / Length, 1.0, ScaleZ));
			}
		}

		/** Courses of pilaster from Z0 to Z1. */
		void Pilaster(const FSide& Side, double Along, double Z0, double Z1, double ScaleX)
		{
			const int32 Courses = FMath::Max(1, FMath::CeilToInt32((Z1 - Z0) / TallestCourse));
			const double Course = (Z1 - Z0) / Courses;
			for (int32 Index = 0; Index < Courses; ++Index)
			{
				OnSide(WallButtress, Side, Along, Z0 + Index * Course, FVector(ScaleX, 1.0, Course / ButtressHeight));
			}
		}

		/** A bumper on the block's corner at the given signs of X and Y. */
		void Corner(const FShieldbreakMapBlock& Block, double X, double Y, double Z0, double Z1)
		{
			const double Yaw = X > 0.0 ? (Y > 0.0 ? 0.0 : -90.0) : (Y > 0.0 ? 90.0 : 180.0);
			Add(CornerCap, FTransform(FRotator(0.0, Yaw, 0.0),
				FVector(X > 0.0 ? Block.Max.X : Block.Min.X, Y > 0.0 ? Block.Max.Y : Block.Min.Y, Z0), FVector(1.0, 1.0, (Z1 - Z0) / CapHeight)));
		}
	};

	/** Low cover, helm consoles, steps and the crane's stepped feet: anything a player fights round. */
	bool IsCover(const FVector& Size)
	{
		const double Long = FMath::Max(Size.X, Size.Y), Short = FMath::Min(Size.X, Size.Y);
		return Short >= 90.0 && Size.Z >= 90.0 && ((Size.Z <= 260.0 && Long <= 900.0) || (Size.Z <= 450.0 && Long <= 400.0));
	}

	/** Floor-to-ceiling pillars. */
	bool IsPillar(const FShieldbreakMapBlock& Block, const FVector& Size)
	{
		return Block.Max.Z >= CeilingZ - 1.0 && Block.Min.Z < CeilingZ - 400.0 && FMath::Min(Size.X, Size.Y) >= 150.0 && FMath::Max(Size.X, Size.Y) <= 600.0;
	}

	/** The cargo pod. Its long sides wear the hero mesh. */
	bool IsPod(const FShieldbreakMapBlock& Block, const FVector& Size)
	{
		return Size.Equals(FVector(1400.0, 800.0, 250.0), 1.0) && FMath::Abs(Block.Min.X + Block.Max.X) < 1.0;
	}

	/** Decks, landings, balconies and walkways. */
	bool IsDeck(const FShieldbreakMapBlock& Block, const FVector& Size)
	{
		return Block.Max.Z >= 300.0 && Block.Max.Z <= 720.0 && FMath::Min(Size.X, Size.Y) >= 90.0 && FMath::Max(Size.X, Size.Y) >= 700.0;
	}

	void DressCover(const FShieldbreakMapLayout& Layout, const FShieldbreakMapBlock& Block, FBuilder& Work)
	{
		FSide All[4];
		Sides(Block, All);
		double Feet[4];
		FSpans Shown[4];
		for (int32 Index = 0; Index < 4; ++Index)
		{
			const FSide& Side = All[Index];
			Feet[Index] = Foot(Layout, Side, Block.Min.Z, Block.Max.Z);
			// The flag screens stand against the bridge windows: nothing may reach into the glass.
			if (Block.Max.Z - Feet[Index] < 60.0 || (!Side.bAlongX && FMath::IsNearlyEqual(FMath::Abs(Side.Plane), 3930.0, 1.0)))
			{
				continue;
			}
			Shown[Index] = Showing(Layout, Side, Feet[Index], Block.Max.Z, 60.0);
			const double Height = Block.Max.Z - Feet[Index];
			const int32 Rows = Height <= 260.0 ? 1 : 2;
			for (const FSpan& Span : Shown[Index])
			{
				for (int32 Row = 0; Row < Rows; ++Row)
				{
					Work.Row(CoverArmor, Side, Span, ArmorWidth, Feet[Index] + Row * Height / Rows, Height / Rows / ArmorHeight);
				}
			}
		}
		for (int32 X = 0; X < 2; ++X)
		{
			for (int32 Y = 2; Y < 4; ++Y)
			{
				const double CornerX = All[X].Plane, CornerY = All[Y].Plane;
				const bool bMeet = Shown[X].ContainsByPredicate([CornerY](const FSpan& Span) { return FMath::Abs(Span.From - CornerY) < 1.0 || FMath::Abs(Span.To - CornerY) < 1.0; })
					&& Shown[Y].ContainsByPredicate([CornerX](const FSpan& Span) { return FMath::Abs(Span.From - CornerX) < 1.0 || FMath::Abs(Span.To - CornerX) < 1.0; });
				if (bMeet)
				{
					const double Base = FMath::Max(Feet[X], Feet[Y]), Height = Block.Max.Z - Base;
					const int32 Rows = Height <= 260.0 ? 1 : 2;
					for (int32 Row = 0; Row < Rows; ++Row)
					{
						Work.Corner(Block, All[X].Out, All[Y].Out, Base + Row * Height / Rows, Base + (Row + 1) * Height / Rows);
					}
				}
			}
		}
	}

	void DressPillar(const FShieldbreakMapLayout& Layout, const FShieldbreakMapBlock& Block, FBuilder& Work)
	{
		FSide All[4];
		Sides(Block, All);
		const double Top = FMath::Min(Block.Max.Z, CeilingZ);
		for (const FSide& Side : All)
		{
			const double Width = Side.To - Side.From;
			if (Showing(Layout, Side, Block.Min.Z, Top, Width - 1.0).Num() == 1)
			{
				Work.Pilaster(Side, (Side.From + Side.To) * 0.5, Block.Min.Z, Top, FMath::Clamp(Width * 0.42 / ButtressWidth, 0.6, 1.25));
			}
		}
		// Bumpers at the foot, where players brush past, and at the head. Nothing in between.
		for (const double X : { 1.0, -1.0 })
		{
			for (const double Y : { 1.0, -1.0 })
			{
				Work.Corner(Block, X, Y, Block.Min.Z, Block.Min.Z + CapHeight);
				Work.Corner(Block, X, Y, Top - CapHeight, Top);
			}
		}
	}

	void DressDeck(const FShieldbreakMapLayout& Layout, const FShieldbreakMapBlock& Block, FBuilder& Work)
	{
		FSide All[4];
		Sides(Block, All);
		const double Top = Block.Max.Z, Drop = FMath::Min(FasciaHeight, Top - Block.Min.Z + 4.0);
		FSpans Edges[4];
		for (int32 Index = 0; Index < 4; ++Index)
		{
			Edges[Index] = Showing(Layout, All[Index], Top - FMath::Min(Drop, Top - Block.Min.Z), Top, 90.0);
		}
		// At an outside corner the run along X carries on over the end of the other one.
		for (int32 X = 0; X < 2; ++X)
		{
			for (int32 Y = 2; Y < 4; ++Y)
			{
				const double CornerX = All[X].Plane, CornerY = All[Y].Plane;
				if (!Edges[X].ContainsByPredicate([CornerY](const FSpan& Span) { return FMath::Abs(Span.From - CornerY) < 1.0 || FMath::Abs(Span.To - CornerY) < 1.0; }))
				{
					continue;
				}
				for (FSpan& Span : Edges[Y])
				{
					if (FMath::Abs(Span.From - CornerX) < 1.0) { Span.From -= FasciaDepth; }
					else if (FMath::Abs(Span.To - CornerX) < 1.0) { Span.To += FasciaDepth; }
				}
			}
		}
		for (int32 Index = 0; Index < 4; ++Index)
		{
			for (const FSpan& Span : Edges[Index])
			{
				Work.Row(PlatformFascia, All[Index], Span, FasciaLength, Top, Drop / FasciaHeight);
			}
			// Under the edge, a pilaster every 7.5 m carries a tall deck's side to the floor.
			const double Under = Top - FasciaHeight, Base = Foot(Layout, All[Index], Block.Min.Z, Under);
			if (Under - Base < 200.0)
			{
				continue;
			}
			for (const FSpan& Span : Showing(Layout, All[Index], Base, Under, 260.0))
			{
				const int32 Count = FMath::Max(1, FMath::RoundToInt32(Span.Length() / 750.0));
				for (int32 Post = 0; Post < Count; ++Post)
				{
					Work.Pilaster(All[Index], Span.From + (Post + 0.5) * Span.Length() / Count, Base, Under, 1.0);
				}
			}
		}
	}

	/** The pod's two ends, either side of the crane arms. */
	void DressPod(const FShieldbreakMapLayout& Layout, const FShieldbreakMapBlock& Block, FBuilder& Work)
	{
		FSide All[4];
		Sides(Block, All);
		for (int32 Index = 0; Index < 2; ++Index)
		{
			FSide Side = All[Index];
			const FSpans Spans = Showing(Layout, Side, Block.Min.Z, Block.Max.Z, 120.0);
			Side.Plane += Side.Out * PodSkin;
			for (const FSpan& Span : Spans)
			{
				Work.Row(CoverArmor, Side, Span, ArmorWidth, Block.Min.Z, (Block.Max.Z - Block.Min.Z) / ArmorHeight);
			}
		}
	}

	void DressRamp(const FShieldbreakMapLayout& Layout, const FShieldbreakMapRamp& Ramp, FBuilder& Work)
	{
		const FVector Run = Ramp.End - Ramp.Start;
		const double Length = Run.Size();
		if (Length < 200.0)
		{
			return;
		}
		const FQuat Along = Run.Rotation().Quaternion();
		const FVector Across = Along.GetAxisY();
		const int32 Count = FMath::Max(1, FMath::RoundToInt32(Length / StringerLength));
		for (const double Out : { 1.0, -1.0 })
		{
			const FQuat Turn = Out > 0.0 ? Along : Along * FQuat(FVector::UpVector, UE_DOUBLE_PI);
			for (int32 Index = 0; Index < Count; ++Index)
			{
				const FVector Spot = Ramp.Start + Run * ((Index + 0.5) / Count) + Across * (Out * Ramp.Width * 0.5);
				// A side that runs along a wall or a deck has nothing to show.
				const FVector Probe = Spot + Across * (Out * 8.0) - FVector(0.0, 0.0, 20.0);
				if (!Layout.Blocks.ContainsByPredicate([&Probe](const FShieldbreakMapBlock& Block) { return FBox(Block.Min, Block.Max).IsInside(Probe); }))
				{
					Work.Add(RampStringer, FTransform(Turn, Spot, FVector(Length / Count / StringerLength, 1.0, 1.0)));
				}
			}
		}
	}

	/** Pilasters beside the trench mouths' portals, on both faces of the band walls. */
	struct FWallPost { double X, Y, Out, Z0, Z1; };
	const FWallPost WallPosts[] = {
		{ 1190.0, 1970.0, -1.0, 0.0, 900.0 },
		{ 1190.0, 2030.0, 1.0, 0.0, 900.0 },
	};

	/** Under a truss's two corbels, from the approach deck up. Only where the wall is bare: cover stands against part of it. */
	void DressCorbels(const FShieldbreakMapLayout& Layout, double X, FBuilder& Work)
	{
		constexpr double DeckEdge = 1300.0, WallY = 1970.0, DeckZ = 350.0, CorbelZ = 900.0;
		if (FMath::Abs(X) < DeckEdge)
		{
			return;   // over a trench mouth, which has its own pair
		}
		for (const double Y : { -1.0, 1.0 })
		{
			const FSide Side{ true, -Y, Y * WallY, X - ButtressWidth * 0.5, X + ButtressWidth * 0.5 };
			if (Showing(Layout, Side, DeckZ, CorbelZ, ButtressWidth).Num() == 1)
			{
				Work.Pilaster(Side, X, DeckZ, CorbelZ, 1.0);
			}
		}
	}
}

TArray<ShieldbreakKeelLoop5StructKit::FPlacement> ShieldbreakKeelLoop5StructKit::Plan(const FShieldbreakMapLayout& Layout, TConstArrayView<double> TrussX)
{
	using namespace ShieldbreakKeelLoop5StructKitPrivate;
	FBuilder Work;
	for (const FShieldbreakMapBlock& Block : Layout.Blocks)
	{
		const FVector Size = Block.Max - Block.Min;
		if (IsPod(Block, Size)) { DressPod(Layout, Block, Work); }
		else if (IsCover(Size)) { DressCover(Layout, Block, Work); }
		else if (IsPillar(Block, Size)) { DressPillar(Layout, Block, Work); }
		else if (IsDeck(Block, Size)) { DressDeck(Layout, Block, Work); }
	}
	for (const FShieldbreakMapRamp& Ramp : Layout.Ramps)
	{
		DressRamp(Layout, Ramp, Work);
	}
	for (const FWallPost& Post : WallPosts)
	{
		for (const double X : { -1.0, 1.0 })
		{
			for (const double Y : { -1.0, 1.0 })
			{
				Work.Pilaster({ true, Y * Post.Out, Y * Post.Y, 0.0, 0.0 }, X * Post.X, Post.Z0, Post.Z1, 1.0);
			}
		}
	}
	for (const double X : TrussX)
	{
		DressCorbels(Layout, X, Work);
	}
	return MoveTemp(Work.Out);
}
// PLAN END

const TCHAR* ShieldbreakKeelLoop5StructKit::KindName(int32 Kind)
{
	static const TCHAR* const Names[NumKinds] = { TEXT("RampStringer"), TEXT("CoverArmor"), TEXT("PlatformFascia"), TEXT("WallButtress"), TEXT("CornerCap") };
	return Kind >= 0 && Kind < NumKinds ? Names[Kind] : TEXT("");
}

bool ShieldbreakKeelLoop5StructKit::IsOn(FName MapId)
{
	if (MapId != FName(TEXT("Keel")))
	{
		return false;
	}
	for (const TCHAR* Off : { TEXT("SBNoKeelLoop5StructKit"), TEXT("SBNoMapArt"), TEXT("SBNoKeelShell") })
	{
		if (FParse::Param(FCommandLine::Get(), Off))
		{
			return false;
		}
	}
	return true;
}

int32 ShieldbreakKeelLoop5StructKit::CountComponents(const AShieldbreakArena& Arena)
{
	TArray<UInstancedStaticMeshComponent*> Sets;
	Arena.GetComponents(Sets);
	int32 Count = 0;
	for (const UInstancedStaticMeshComponent* Set : Sets)
	{
		const UStaticMesh* Mesh = Set->GetStaticMesh();
		if (Mesh && Set->GetInstanceCount() > 0 && Mesh->GetName().StartsWith(TEXT("SM_SB_Kit_KeelLoop5_")))
		{
			++Count;
		}
	}
	return Count;
}

bool ShieldbreakKeelLoop5StructKit::IsReplacedByPackGrid(const AShieldbreakArena& Arena)
{
	TArray<UInstancedStaticMeshComponent*> Sets;
	Arena.GetComponents(Sets);
	return Sets.ContainsByPredicate([](const UInstancedStaticMeshComponent* Set) { return Set->GetName().StartsWith(TEXT("KeelPackKit")); });
}

void ShieldbreakKeelLoop5StructKit::Spawn(AShieldbreakArena& Arena)
{
	if (Arena.GetNetMode() == NM_DedicatedServer || !IsOn(Arena.GetMapId()))
	{
		return;
	}
	// The pack grid already puts sculpted plinths, columns, ramp edges and deck strips on these same faces. The two would stand
	// inside each other, so the kit dresses only the hull cladding everyone else sees.
	if (IsReplacedByPackGrid(Arena))
	{
		UE_LOG(LogShieldbreak, Log, TEXT("Keel loop 5 structural kit: left out, the local pack grid dresses these blocks."));
		return;
	}

	UStaticMesh* Meshes[NumKinds] = {};
	int32 Found = 0;
	for (int32 Kind = 0; Kind < NumKinds; ++Kind)
	{
		const FString Name = FString::Printf(TEXT("SM_SB_Kit_KeelLoop5_%s"), KindName(Kind));
		Meshes[Kind] = ShieldbreakArt::Load<UStaticMesh>(*FString::Printf(TEXT("/Game/Shieldbreak/Art/MapKit/%s.%s"), *Name, *Name));
		Found += Meshes[Kind] ? 1 : 0;
	}
	if (Found < NumKinds)
	{
		// The pieces finish each other's edges, so part of the kit looks worse than none of it.
		UE_LOG(LogShieldbreak, Warning, TEXT("Keel loop 5 structural kit: %d of %d meshes are not imported, so it is left out. Run Tools\\ImportKeelLoop5StructKit.bat."),
			NumKinds - Found, static_cast<int32>(NumKinds));
		return;
	}

	auto Material = [](const TCHAR* Path) { return ShieldbreakArt::Load<UMaterialInterface>(Path); };
	UMaterialInterface* Plate = Material(TEXT("/Game/Shieldbreak/Art/Keel/MI_SB_KeelPlate.MI_SB_KeelPlate"));
	UMaterialInterface* Frame = Material(TEXT("/Game/Shieldbreak/Art/Keel/MI_SB_KeelFrame.MI_SB_KeelFrame"));
	UMaterialInterface* Dark = Material(TEXT("/Game/Shieldbreak/Art/Keel/MI_SB_KeelMauveDark.MI_SB_KeelMauveDark"));
	UMaterialInterface* Line = Material(TEXT("/Game/Shieldbreak/Art/Materials/MI_SB_HullAmber.MI_SB_HullAmber"));
	// The plate scan in another finish. Four of these are shared by the whole kit.
	auto Coat = [&Arena, Plate](const FLinearColor& Color, float Metallic, float RoughnessMin, float RoughnessMax) -> UMaterialInterface*
	{
		UMaterialInstanceDynamic* Made = Plate ? UMaterialInstanceDynamic::Create(Plate, &Arena) : nullptr;
		if (Made)
		{
			Made->SetVectorParameterValue(TEXT("BaseColor"), Color);
			Made->SetScalarParameterValue(TEXT("Metallic"), Metallic);
			Made->SetScalarParameterValue(TEXT("RoughnessMin"), RoughnessMin);
			Made->SetScalarParameterValue(TEXT("RoughnessMax"), RoughnessMax);
			Made->SetScalarParameterValue(TEXT("DetailContrast"), 0.35f);
		}
		return Made;
	};
	// The same two finishes as the loop 3 set pieces (the black is loop 4's obsidian), a little quieter: these edges are all
	// round the player, and a full ivory would compete with the white armour.
	UMaterialInterface* Team[2] = { Coat(FLinearColor(0.40f, 0.395f, 0.375f), 0.1f, 0.44f, 0.64f), Coat(FLinearColor(0.032f, 0.032f, 0.033f), 0.82f, 0.18f, 0.32f) };
	// The canopy's purple, unlit.
	UMaterialInterface* Purple = Coat(FLinearColor(0.11f, 0.042f, 0.17f), 0.85f, 0.41f, 0.52f);
	// The amber at a fifth of its authored glow. There are hundreds of metres of this line: it has to read as an inlay, not light
	// the hull orange or bloom like the white strips it covers.
	if (UMaterialInstanceDynamic* Dim = Line ? UMaterialInstanceDynamic::Create(Line, &Arena) : nullptr)
	{
		Dim->SetVectorParameterValue(TEXT("BaseColor"), FLinearColor(0.22f, 0.11f, 0.03f));
		Dim->SetScalarParameterValue(TEXT("EmissiveStrength"), 0.3f);
		Line = Dim;
	}

	UInstancedStaticMeshComponent* Sets[NumKinds][2] = {};
	for (int32 Kind = 0; Kind < NumKinds; ++Kind)
	{
		for (int32 Half = 0; Half < 2; ++Half)
		{
			// The same settings as the loop 3 set pieces: a stable name on every machine, static, no collision, navigation or
			// shadow, and out of Lumen's scene (the blocks underneath are already in it).
			auto* Set = NewObject<UInstancedStaticMeshComponent>(&Arena,
				FName(*FString::Printf(TEXT("KeelLoop5_%s%s"), KindName(Kind), Half == 0 ? TEXT("_White") : TEXT("_Black"))), RF_Transient);
			Set->SetNetAddressable();
			Set->SetMobility(EComponentMobility::Static);
			Set->SetStaticMesh(Meshes[Kind]);
			Set->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Set->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
			Set->SetGenerateOverlapEvents(false);
			Set->SetCanEverAffectNavigation(false);
			Set->SetCastShadow(false);
			Set->bAffectDistanceFieldLighting = false;
			Set->bAffectDynamicIndirectLighting = false;
			Set->SetupAttachment(Arena.GetRootComponent());
			const TArray<FStaticMaterial>& Slots = Meshes[Kind]->GetStaticMaterials();
			for (int32 Index = 0; Index < Slots.Num(); ++Index)
			{
				const FString Slot = Slots[Index].MaterialSlotName.ToString();
				UMaterialInterface* Use = Slot.StartsWith(TEXT("M_HullPlate")) ? Plate : Slot.StartsWith(TEXT("M_HullFrame")) ? Frame
					: Slot.StartsWith(TEXT("M_AlienDark")) ? Dark : Slot.StartsWith(TEXT("M_HullAmber")) ? Line
					: Slot.StartsWith(TEXT("M_Ivory")) ? Team[Half] : Slot.StartsWith(TEXT("M_ShellPlate")) ? Purple : nullptr;
				if (Use)
				{
					Set->SetMaterial(Index, Use);
				}
			}
			Sets[Kind][Half] = Set;
		}
	}
	const TArray<FPlacement> Placements = Plan(Arena.GetLayout(),
		ShieldbreakKeelLoop5Declutter::TrussX(ShieldbreakKeelLoop5Declutter::IsOn(Arena.GetMapId())));
	for (const FPlacement& Placement : Placements)
	{
		Sets[Placement.Kind][Placement.Team]->AddInstance(Placement.At);
	}
	for (int32 Kind = 0; Kind < NumKinds; ++Kind)
	{
		for (UInstancedStaticMeshComponent* Set : Sets[Kind])
		{
			Set->RegisterComponent();
			Arena.AddInstanceComponent(Set);
		}
	}
	UE_LOG(LogShieldbreak, Log, TEXT("Keel loop 5 structural kit: %d pieces in %d sets (visual only)."), Placements.Num(), CountComponents(Arena));
}
