struct FShieldbreakMapLook
{
	/** Surface kind of the ground outside the walls (Grass or Stone) and its tint. */
	FName GroundStyle = TEXT("grass");
	FLinearColor Ground = FLinearColor(0.20f, 0.27f, 0.15f);
	/** Rocks, cliffs and the mountain ring. */
	FLinearColor Rock = FLinearColor(0.30f, 0.29f, 0.27f);
	/** Kit slots: main metal (M_Steel), dark metal (M_Gunmetal), carved stone (M_Ivory / M_Sand), bark and foliage. */
	FLinearColor Metal = FLinearColor(0.32f, 0.36f, 0.40f);
	FLinearColor DarkMetal = FLinearColor(0.12f, 0.14f, 0.17f);
	FLinearColor Carved = FLinearColor(0.55f, 0.52f, 0.46f);
	FLinearColor Bark = FLinearColor(0.20f, 0.13f, 0.08f);
	FLinearColor Foliage = FLinearColor(0.10f, 0.22f, 0.08f);
	/** Height-fog inscattering colour. */
	FLinearColor Haze = FLinearColor(0.32f, 0.43f, 0.6f);
	/** Sci-fi kit cladding over the blocks inside the walls (ShieldbreakMapArt::Cladding): off on maps still greyboxed. */
	bool bClad = false;
	/** Multiplies the kit's neutral trim-sheet metal (0.5 keeps it as authored). */
	FLinearColor CladTint = FLinearColor(0.5f, 0.5f, 0.5f);
	/** The kit's accent stripes and small lights. */
	FLinearColor CladAccent = FLinearColor(1.0f, 0.5f, 0.12f);
	/** Which cladding kit dresses the blocks: "Q" the panelled Quaternius-based set (SM_Q_<piece>, Art/SciFiKit), "F"
	 *  Spire's own smooth Forerunner plates (SM_F_<piece>, Art/MapKit, build_forerunner_kit.py), same pieces. */
	FName CladKit = TEXT("Q");
	/** Scanned art (AShieldbreakArena::BuildScanArt): Megascans stone, moss and earth on the blocks, a canyon of
	 *  cliffs round the walls, boulders for rock cover, ferns and trees. Needs Tools/GetScanArt.bat and MakeScanArt.bat. */
	bool bScan = false;
	/** Scanned terrain set for an outdoor map (AShieldbreakArena::BuildTerrainScan): "Canyon" (Creekbed's sandstone) or
	 *  "Tundra" (Bastion's snowy rock). Scanned ground, rock fitted over the rock blocks, scanned stone on the stone
	 *  blocks, cliffs and crags for the skyline. None keeps the kit look; so does a missing set (the procedural rock
	 *  skin stays as the fallback). Needs Tools/GetScanArt.bat and MakeScanArt.bat. */
	FName ScanSet;
	/** Water sheets (lush terrain sets): flat boxes are a water surface at their top, boxes taller than 3 m a waterfall
	 * across their long side. Visual only. */
	TArray<FBox> Water;
	/** Sandstone skin (Art/blender/build_rock_skin.py) over the faces of the rock and sand blocks inside the walls, and
	 *  domed caps on the small ones (ShieldbreakMapArt::Plan). Visual only; the blocks keep their collision. */
	bool bRockSkin = false;
	/** Dressed-stone (ashlar) skin over the stone blocks' faces (Art/blender/build_rock_skin.py StoneFace tiles). */
	bool bStoneSkin = false;
	/** Glowing trim lines along built structures (team-coloured structures keep red and blue). */
	FLinearColor Trim = FLinearColor(0.25f, 0.8f, 1.f);
	/** Recolours the kit's M_Glow* slots (cyan or amber as modelled) to this colour; alpha 0 keeps them as modelled. */
	FLinearColor KitGlow = FLinearColor::Transparent;
	/** Energy emission on the kit's M_Glow slots; ordinary architectural panels should not become room lights. */
	float KitGlowStrength = 6.f;
	/** Volumetric cloud layer over the scanned maps. Creekbed goes without (about 8 FPS, Vincent 2026-11-03) and gets a
	 *  hazier sky instead. */
	bool bClouds = true;
	/** Enclosed maps: the colour of the lamps under the ceiling (AShieldbreakArena::BuildInteriorLights). */
	FLinearColor InteriorLight = FLinearColor(1.f, 0.93f, 0.84f);
};
struct FShieldbreakArtGroup
{
	FName Piece;
	TArray<FTransform> Instances;
	/** Colour for the mesh's M_TeamGlow slots (team sigils); alpha 0 keeps the imported glow. */
	FLinearColor TeamTint = FLinearColor::Transparent;
	/** Tint for the mesh's stone slots (M_Sand, M_Ivory) instead of the map's: the rock skin takes its block's colour. */
	FLinearColor SurfaceTint = FLinearColor::Transparent;
};
namespace ShieldbreakMapArt { const FShieldbreakMapLook& GetLook(FName); TArray<FShieldbreakArtGroup> Cladding(FName, const FShieldbreakMapLayout&); }
namespace ShieldbreakMapArtPrivate {
	TArray<FTransform>& Group(TArray<FShieldbreakArtGroup>& Groups, const TCHAR* Piece, const FLinearColor& TeamTint = FLinearColor::Transparent)
	{
		const FName Name(Piece);
		for (FShieldbreakArtGroup& Existing : Groups)
		{
			if (Existing.Piece == Name && Existing.TeamTint == TeamTint)
			{
				return Existing.Instances;
			}
		}
		FShieldbreakArtGroup& Added = Groups.AddDefaulted_GetRef();
		Added.Piece = Name;
		Added.TeamTint = TeamTint;
		return Added.Instances;
	}
	struct FCladRecipe
	{
		const TCHAR* Base;
		const TCHAR* Main[2];
		const TCHAR* Top;
		const TCHAR* Edge;
		const TCHAR* Floor[2];
		/** Tint for the plates instead of the map's (alpha 0: the map's CladTint). */
		FLinearColor FloorTint = FLinearColor::Transparent;
	};

	const FCladRecipe& CladRecipe(FName Style)
	{
		struct FEntry { const TCHAR* Style; FCladRecipe Recipe; };
		static const FEntry Entries[] = {
			{ TEXT("stone"), { TEXT("BandPlates"), { TEXT("WallMetal"), TEXT("WallBand") }, TEXT("BandAccent"), TEXT("BandAccent"), { TEXT("FloorMetal"), TEXT("FloorMetal2") } } },
			{ TEXT("floor"), { TEXT("BandDark"), { TEXT("WallDark"), TEXT("WallDark") }, TEXT("BandDark"), TEXT("BandDark"), { TEXT("FloorMetal2"), TEXT("FloorMetal2") } } },
			{ TEXT("wall"), { TEXT("BandTriangles"), { TEXT("WallDark"), TEXT("WallMetal") }, TEXT("BandAccent"), TEXT("BandAccent"), { nullptr, nullptr } } },
			// The plateaus are paved in sandstone-tinted plates, so the courtyards read as built, not as greybox.
			{ TEXT("sand"), { TEXT("BandTriangles"), { TEXT("WallMetal"), TEXT("WallMetal") }, TEXT("BandPlates"), TEXT("BandPlates"),
				{ TEXT("FloorSquares"), TEXT("FloorSquares") }, FLinearColor(0.64f, 0.55f, 0.42f) } },
			{ TEXT("red"), { TEXT("BandDark"), { TEXT("WallPlate"), TEXT("WallPlate") }, TEXT("BandAccent"), TEXT("BandAccent"), { TEXT("FloorCenter"), TEXT("FloorCenter") } } },
			{ TEXT("blue"), { TEXT("BandDark"), { TEXT("WallPlate"), TEXT("WallPlate") }, TEXT("BandAccent"), TEXT("BandAccent"), { TEXT("FloorCenter"), TEXT("FloorCenter") } } },
			{ TEXT("tower"), { TEXT("BandDark"), { TEXT("WallDark"), TEXT("WallMetal") }, TEXT("BandAccent"), TEXT("BandAccent"), { TEXT("FloorX"), TEXT("FloorX") } } },
			{ TEXT("dark"), { TEXT("BandDark"), { TEXT("WallDark"), TEXT("WallDark") }, TEXT("BandDark"), TEXT("BandDark"), { TEXT("FloorDark"), TEXT("FloorDark") } } },
			{ TEXT("bridge"), { TEXT("BandPlates"), { TEXT("WallMetal"), TEXT("WallMetal") }, TEXT("BandAccent"), TEXT("BandAccent"), { TEXT("FloorPlates"), TEXT("FloorPlates") } } },
			{ TEXT("rock"), { TEXT("BandDark"), { TEXT("WallDark"), TEXT("WallDark") }, TEXT("BandTriangles"), TEXT("BandDark"), { TEXT("FloorDark"), TEXT("FloorDark") } } },
			{ TEXT("ramp"), { TEXT("BandDark"), { TEXT("WallDark"), TEXT("WallDark") }, TEXT("BandDark"), TEXT("BandDark"), { TEXT("FloorMetal2"), TEXT("FloorMetal2") } } },
		};
		for (const FEntry& Entry : Entries)
		{
			if (Style == FName(Entry.Style))
			{
				return Entry.Recipe;
			}
		}
		return Entries[0].Recipe; // anything else clads like stone
	}

	/** Spire's structure reads in long vertical bays, with quiet decks. The generic recipe deliberately
	 *  alternates service bands for Keel; using it here turned every pier into a stack of glowing tiles. */
	const FCladRecipe& SpireCladRecipe(FName Style)
	{
		static const FCladRecipe Structure = { TEXT("BandDark"), { TEXT("WallMetal"), TEXT("WallMetal") },
			TEXT("BandDark"), TEXT("BandDark"), { TEXT("FloorMetal2"), TEXT("FloorMetal2") } };
		static const FCladRecipe Deck = { TEXT("BandDark"), { TEXT("WallDark"), TEXT("WallDark") },
			TEXT("BandDark"), TEXT("BandDark"), { TEXT("FloorMetal2"), TEXT("FloorMetal2") } };
		return Style == FName(TEXT("floor")) || Style == FName(TEXT("dark")) || Style == FName(TEXT("bridge"))
			|| Style == FName(TEXT("ramp")) ? Deck : Structure;
	}

	double CladRowHeight(const TCHAR* Piece) { return FCString::Strncmp(Piece, TEXT("Band"), 4) == 0 ? 100.0 : 200.0; }

	/** Panels over one wall face (At: the face's centre on the ground plan, Normal: out of the face), in rows from
	 *  Bottom up, stretched a little so whole rows and whole tiles fill the face exactly. */
	void CladFace(TArray<FShieldbreakArtGroup>& Groups, const FCladRecipe& Recipe, const FVector2D& At, const FVector2D& Normal,
		double Width, double Bottom, double Height, bool bStructuralBays = false)
	{
		constexpr double Proud = 2.0;
		const double TileWidth = bStructuralBays ? 800.0 : 400.0;
		TArray<const TCHAR*, TInlineAllocator<12>> Rows;
		if (bStructuralBays && Height > 150.0)
		{
			// Whole-height panels on the freestanding piers; large bays on broad walls. Keep the bevel depth
			// in X unchanged, so this surface change does not encroach farther into routes or conceal players.
			const int32 Panels = Width < 650.0 ? 1 : FMath::Max(1, FMath::RoundToInt(Height / 650.0));
			for (int32 Index = 0; Index < Panels; ++Index)
			{
				Rows.Add(Recipe.Main[0]);
			}
		}
		else if (Height <= 70.0)
		{
			Rows.Add(Recipe.Edge);
		}
		else if (Height <= 150.0)
		{
			Rows.Add(Recipe.Top);
		}
		else if (Height <= 250.0)
		{
			Rows.Add(Recipe.Base);
			Rows.Add(Recipe.Top);
		}
		else
		{
			Rows.Add(Recipe.Base);
			const int32 Panels = FMath::Max(1, FMath::RoundToInt((Height - 200.0) / 200.0));
			for (int32 Index = 0; Index < Panels; ++Index)
			{
				Rows.Add(Recipe.Main[Index % 2]);
			}
			Rows.Add(Recipe.Top);
		}
		double Nominal = 0.0;
		for (const TCHAR* Row : Rows)
		{
			Nominal += CladRowHeight(Row);
		}
		const double Stretch = Height / Nominal;
		const int32 Tiles = FMath::Max(1, FMath::RoundToInt(Width / TileWidth));
		const double Tile = Width / Tiles;
		const FVector2D Tangent(-Normal.Y, Normal.X);
		const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(Normal.Y, Normal.X));
		double Z = Bottom;
		for (const TCHAR* Row : Rows)
		{
			const double RowHeight = CladRowHeight(Row) * Stretch;
			TArray<FTransform>& Instances = Group(Groups, Row);
			for (int32 Index = 0; Index < Tiles; ++Index)
			{
				const FVector2D P = At + Normal * Proud + Tangent * (-Width * 0.5 + Tile * (Index + 0.5));
				Instances.Add(FTransform(FRotator(0.f, Yaw, 0.f), FVector(P.X, P.Y, Z), FVector(1.0, Tile / 400.0, Stretch)));
			}
			Z += RowHeight;
		}
	}

	/** Plates over a block's top, Lift above it, run along its long side and checkered between the recipe's two. */
	void CladTop(TArray<FShieldbreakArtGroup>& Groups, const FCladRecipe& Recipe, const FVector& Min, const FVector& Max,
		const TCHAR* Piece = nullptr, double Z = 0.0, double TileSize = 400.0)
	{
		// The plates are two-sided (M_SB_Trim), so the same piece also lines an underside.
		constexpr double Lift = 1.0;
		const bool bUnder = Piece != nullptr;
		const FVector Size = Max - Min;
		const bool bAlongX = Size.X >= Size.Y;
		const double Long = bAlongX ? Size.X : Size.Y, Short = bAlongX ? Size.Y : Size.X;
		const int32 LongTiles = FMath::Max(1, FMath::RoundToInt(Long / TileSize)), ShortTiles = FMath::Max(1, FMath::RoundToInt(Short / TileSize));
		const double TileLong = Long / LongTiles, TileShort = Short / ShortTiles;
		const FVector Center = (Min + Max) * 0.5;
		for (int32 I = 0; I < LongTiles; ++I)
		{
			for (int32 J = 0; J < ShortTiles; ++J)
			{
				const double U = -Long * 0.5 + TileLong * (I + 0.5), V = -Short * 0.5 + TileShort * (J + 0.5);
				const FVector2D Offset = bAlongX ? FVector2D(U, V) : FVector2D(V, U);
				Group(Groups, bUnder ? Piece : Recipe.Floor[(I + J) % 2], bUnder ? FLinearColor::Transparent : Recipe.FloorTint).Add(
					FTransform(FRotator(0.f, bAlongX ? 0.f : 90.f, 0.f),
						FVector(Center.X + Offset.X, Center.Y + Offset.Y, bUnder ? Z - Lift : Max.Z + Lift), FVector(TileLong / 400.0, TileShort / 400.0, 1.0)));
			}
		}
	}

}
const FShieldbreakMapLook& ShieldbreakMapArt::GetLook(FName MapId)
{
	static const TMap<FName, FShieldbreakMapLook> Looks = []
	{
		TMap<FName, FShieldbreakMapLook> Out;
		// Keel: the inside of a derelict warship. Gunmetal hull, hazard-orange accents, sodium work lamps, smoky haze.
		FShieldbreakMapLook& Keel = Out.Add(FName(TEXT("Keel")));
		Keel.GroundStyle = TEXT("stone");
		Keel.Ground = FLinearColor(0.14f, 0.15f, 0.16f);
		Keel.Rock = FLinearColor(0.22f, 0.22f, 0.23f);
		Keel.Metal = FLinearColor(0.30f, 0.32f, 0.35f);
		Keel.DarkMetal = FLinearColor(0.09f, 0.10f, 0.12f);
		Keel.Haze = FLinearColor(0.30f, 0.32f, 0.36f); // cool: was warm, and the hull still read orange (R34)
		// Cool white trim strips: they light the halls as much as the lamps do, and in amber they turned the whole hull
		// orange (R47: the same camera with the strips off reads gunmetal). Amber stays on the hull kit's thin accents.
		Keel.Trim = FLinearColor(0.45f, 0.52f, 0.62f);
		// Cool white kit glow (2026-11-03, R33): with amber glow strips everywhere the Lumen bounce turned the whole hull
		// orange; amber stays on the trim, accents and the hull kit's rail lines.
		Keel.KitGlow = FLinearColor(0.72f, 0.84f, 1.0f);
		Keel.CladAccent = FLinearColor(1.0f, 0.45f, 0.08f);
		// Its own hull plating kit (2026-11-03, build_hull_kit.py): heavy gunmetal plates and frames with louvred amber
		// light slots, so Keel reads as a warship's insides against Spire's white plates. Its colours are fixed in the
		// kit's own palette slots (M_Hull*): the per-map tints set on the cladding at runtime showed no visible effect
		// (R25-R28). -SBQuaterniusClad shows the old panels.
		Keel.CladKit = TEXT("H");
		Keel.bClad = true; // panelled hull plating, bands and deck plates (Quaternius kit) over every block
		// Cool white work lamps, so the hull reads as gunmetal in pools of light and the amber trim and hazard ramps
		// carry the warmth (sodium-orange lamps turned every surface the same orange).
		Keel.InteriorLight = FLinearColor(0.86f, 0.9f, 1.f);
		// The alien ship (default since 2026-11-16, -SBNoKeelAlienSlice for the old look): lamps a pale lavender, so the
		// pools of light belong to the purple ship instead of reading as a human work-lamp white.
		if (!FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelAlienSlice")) && !FParse::Param(FCommandLine::Get(), TEXT("SBKeelWhiteLamps")))
		{
			// Hull pass (2026-11-21): near-neutral, slightly cool lamps so the hull's own mauve and rose read as material
			// and the colour comes from the glows, instead of a violet light wash over everything.
			Keel.InteriorLight = FParse::Param(FCommandLine::Get(), TEXT("SBKeelLavenderLamps")) ? FLinearColor(0.84f, 0.74f, 1.f) : FLinearColor(0.88f, 0.89f, 1.f);
		}
		// 2026-11-16, Vincent: "make it look like the inside of an alien spaceship". The alien look (on unless
		// off by default since 2026-11-16, -SBKeelAlienLook): teal trim, violet lamps, kit glow and haze.
		if (FParse::Param(FCommandLine::Get(), TEXT("SBKeelAlienLook")))
		{
			Keel.Trim = FLinearColor(0.10f, 1.0f, 0.82f);
			Keel.KitGlow = FLinearColor(0.62f, 0.28f, 1.0f);
			Keel.InteriorLight = FLinearColor(0.72f, 0.55f, 1.0f);   // violet-white lamps against the teal trim
			Keel.Haze = FLinearColor(0.20f, 0.10f, 0.32f);
		}
		// Bastion: a snowbound fortress at dusk. Snow-pale ground and stone, dark rock, lavender-orange dusk haze.
		FShieldbreakMapLook& Bastion = Out.Add(FName(TEXT("Bastion")));
		Bastion.GroundStyle = TEXT("stone");
		Bastion.Ground = FLinearColor(0.80f, 0.82f, 0.87f);
		Bastion.Rock = FLinearColor(0.24f, 0.24f, 0.28f);
		Bastion.Metal = FLinearColor(0.30f, 0.33f, 0.38f);
		Bastion.DarkMetal = FLinearColor(0.19f, 0.20f, 0.24f);
		Bastion.Haze = FLinearColor(0.66f, 0.54f, 0.56f);
		Bastion.Trim = FLinearColor(1.0f, 0.62f, 0.26f);
		Bastion.KitGlow = FLinearColor(1.0f, 0.6f, 0.25f);
		Bastion.bRockSkin = true;
		Bastion.bStoneSkin = true;
		Bastion.ScanSet = TEXT("Tundra");
		// Sanctum: an overgrown Forerunner-style sanctuary in a canyon. Scanned stone with moss on top, grassy earth,
		// cliffs and hornbeams round the walls, soft blue-green haze (BuildScanArt).
		FShieldbreakMapLook& Sanctum = Out.Add(FName(TEXT("Sanctum")));
		Sanctum.GroundStyle = TEXT("grass");
		Sanctum.Ground = FLinearColor(0.20f, 0.26f, 0.13f);
		Sanctum.Rock = FLinearColor(0.34f, 0.33f, 0.30f);
		Sanctum.Carved = FLinearColor(0.62f, 0.56f, 0.46f);
		Sanctum.Haze = FLinearColor(0.50f, 0.58f, 0.62f);
		Sanctum.bScan = true;
		// Creekbed (2026-11-02 rework): a green, creek-fed sandstone canyon in warm low sun. Grass on the banks and on
		// the rock tops, tan sandstone, a running creek and a waterfall under the arch, trees along the rim, blue haze.
		FShieldbreakMapLook& Creekbed = Out.Add(FName(TEXT("Creekbed")));
		Creekbed.GroundStyle = TEXT("stone");
		Creekbed.Ground = FLinearColor(0.30f, 0.36f, 0.20f);
		Creekbed.Rock = FLinearColor(0.58f, 0.47f, 0.34f);
		Creekbed.Foliage = FLinearColor(0.22f, 0.30f, 0.12f);
		Creekbed.Haze = FLinearColor(0.60f, 0.70f, 0.82f);
		// Forerunner blue on silver metal against the warm rock (the reference's strongest contrast).
		Creekbed.Trim = FLinearColor(0.30f, 0.75f, 1.0f);
		Creekbed.KitGlow = FLinearColor(0.30f, 0.72f, 1.0f);
		Creekbed.bRockSkin = true;
		Creekbed.bClouds = false;
		Creekbed.ScanSet = TEXT("Creek");
		// The creek over the bed between the banks (ankle deep), through the gorge under the arch, and the waterfall
		// down the north cliff behind it.
		Creekbed.Water = { FBox(FVector(-760.0, -2700.0, 0.0), FVector(760.0, 4000.0, 22.0)) };
		// Spire: the hollow inside of a Forerunner tower. Silver-white metal, blue hard light, cool pale haze.
		FShieldbreakMapLook& Spire = Out.Add(FName(TEXT("Spire")));
		Spire.GroundStyle = TEXT("stone");
		Spire.Ground = FLinearColor(0.36f, 0.38f, 0.42f);
		Spire.Rock = FLinearColor(0.40f, 0.42f, 0.46f);
		Spire.Metal = FLinearColor(0.46f, 0.51f, 0.56f); // satin alloy: highlights carry the silver, not a near-white albedo
		Spire.DarkMetal = FLinearColor(0.10f, 0.13f, 0.16f);
		Spire.Haze = FLinearColor(0.55f, 0.66f, 0.80f);
		Spire.Trim = FLinearColor(0.22f, 0.62f, 1.0f);
		Spire.KitGlow = FLinearColor(0.3f, 0.7f, 1.0f);
		Spire.KitGlowStrength = 0.8f;
		Spire.CladAccent = FLinearColor(0.2f, 0.6f, 1.0f);
		Spire.bClad = true;
		// Its own kit (2026-11-02): large silver plates split by angled seams, so it no longer reads as Keel in blue.
		Spire.CladKit = TEXT("F");
		Spire.InteriorLight = FLinearColor(0.90f, 0.94f, 1.f); // near-neutral key; cyan belongs to the energy mechanism
		return Out;
	}();
	static const FShieldbreakMapLook Default;
	const FShieldbreakMapLook* Look = Looks.Find(MapId);
	return Look ? *Look : Default;
}
TArray<FShieldbreakArtGroup> ShieldbreakMapArt::Cladding(FName MapId, const FShieldbreakMapLayout& Layout)
{
	using namespace ShieldbreakMapArtPrivate;
	TArray<FShieldbreakArtGroup> Groups;
	// -SBClad forces the kit on (comparison shots of a map that does not use it yet).
	if (!GetLook(MapId).bClad && !FParse::Param(FCommandLine::Get(), TEXT("SBClad")))
	{
		return Groups;
	}
	const FVector2D Half = Layout.HalfExtent;
	const bool bSpireBays = MapId == FName(TEXT("Spire")) && !FParse::Param(FCommandLine::Get(), TEXT("SBLegacySpirePanels"));
	auto Inside = [&Half](const FVector2D& P) { return FMath::Abs(P.X) < Half.X - 1.0 && FMath::Abs(P.Y) < Half.Y - 1.0; };
	for (const FShieldbreakMapBlock& Block : Layout.Blocks)
	{
		const FCladRecipe& Recipe = bSpireBays ? SpireCladRecipe(Block.Style) : CladRecipe(Block.Style);
		const FVector Size = Block.Max - Block.Min;
		const FVector2D Center((Block.Min.X + Block.Max.X) * 0.5, (Block.Min.Y + Block.Max.Y) * 0.5);
		const double Bottom = FMath::Max(Block.Min.Z, static_cast<double>(Layout.FloorZ));
		const double Height = Block.Max.Z - Bottom;
		struct FFace { FVector2D Normal; double Offset; double Width; };
		const FFace Faces[4] = { { FVector2D(1.0, 0.0), Size.X * 0.5, Size.Y }, { FVector2D(-1.0, 0.0), Size.X * 0.5, Size.Y },
			{ FVector2D(0.0, 1.0), Size.Y * 0.5, Size.X }, { FVector2D(0.0, -1.0), Size.Y * 0.5, Size.X } };
		for (const FFace& Face : Faces)
		{
			const FVector2D At = Center + Face.Normal * Face.Offset;
			// Faces inside the map, and the perimeter walls' inner faces (on the edge, looking in). Not the backs of the
			// walls, nor block faces pressed against them.
			const bool bOnEdge = FMath::Abs(At.X) <= Half.X + 1.0 && FMath::Abs(At.Y) <= Half.Y + 1.0 && !Inside(At);
			const bool bLooksIn = FVector2D::DotProduct(Face.Normal, At) < 0.0;
			if (Height < 25.0 || Face.Width < 30.0 || !(Inside(At) || (bOnEdge && bLooksIn)))
			{
				continue;
			}
			CladFace(Groups, Recipe, At, Face.Normal, Face.Width, Bottom, Height, bSpireBays);
		}
		if (Recipe.Floor[0] && Inside(Center))
		{
			CladTop(Groups, Recipe, Block.Min, Block.Max, nullptr, 0.0, bSpireBays ? 800.0 : 400.0);
		}
		// Raised slabs (roofs, walkways) are seen from below too.
		if (Inside(Center) && Block.Min.Z - Layout.FloorZ >= 150.0 && Size.Z <= 100.0)
		{
			CladTop(Groups, Recipe, Block.Min, Block.Max, TEXT("FloorDark"), Block.Min.Z, bSpireBays ? 800.0 : 400.0);
		}
	}
	for (const FShieldbreakMapRamp& Ramp : Layout.Ramps)
	{
		const FCladRecipe& Recipe = bSpireBays ? SpireCladRecipe(Ramp.Style) : CladRecipe(Ramp.Style);
		if (!Recipe.Floor[0])
		{
			continue;
		}
		// The ramp's top surface runs along the centreline from Start to End (AShieldbreakArena::AddRamp).
		constexpr double Lift = 1.0;
		const double TileSize = bSpireBays ? 800.0 : 400.0;
		const FVector Delta = Ramp.End - Ramp.Start;
		const double Length = Delta.Size();
		const FRotator Rotation = Delta.Rotation();
		const FRotationMatrix Axes(Rotation);
		const FVector Along = Axes.GetUnitAxis(EAxis::X), Across = Axes.GetUnitAxis(EAxis::Y), Up = Axes.GetUnitAxis(EAxis::Z);
		const int32 LongTiles = FMath::Max(1, FMath::RoundToInt(Length / TileSize)), ShortTiles = FMath::Max(1, FMath::RoundToInt(Ramp.Width / TileSize));
		const double TileLong = Length / LongTiles, TileShort = Ramp.Width / ShortTiles;
		for (int32 I = 0; I < LongTiles; ++I)
		{
			for (int32 J = 0; J < ShortTiles; ++J)
			{
				const FVector P = Ramp.Start + Along * (TileLong * (I + 0.5)) + Across * (-Ramp.Width * 0.5 + TileShort * (J + 0.5));
				const FVector Scale(TileLong / 400.0, TileShort / 400.0, 1.0);
				Group(Groups, Recipe.Floor[(I + J) % 2], Recipe.FloorTint).Add(FTransform(Rotation, P + Up * Lift, Scale));
				Group(Groups, TEXT("FloorDark")).Add(FTransform(Rotation, P - Up * (Ramp.Thickness + Lift), Scale));
			}
		}
		// Both edges: one band row, standing on the slab's underside and tilted with it.
		for (const double Side : { -1.0, 1.0 })
		{
			const FVector Normal = Across * Side;
			const FRotator EdgeRotation = FRotationMatrix::MakeFromXZ(Normal, Up).Rotator();
			for (int32 I = 0; I < LongTiles; ++I)
			{
				const FVector P = Ramp.Start + Along * (TileLong * (I + 0.5)) + Normal * (Ramp.Width * 0.5 + 2.0) - Up * Ramp.Thickness;
				Group(Groups, Recipe.Edge).Add(FTransform(EdgeRotation, P, FVector(1.0, TileLong / 400.0, Ramp.Thickness / 100.0)));
			}
		}
	}
	return Groups;
}
namespace ShieldbreakArenaPrivate {
	bool UsesLumen()
	{
		return !FParse::Param(FCommandLine::Get(), TEXT("SBNoLumen"));
	}
	UStaticMesh* LoadKeelShell(const TCHAR* Piece)
	{
		return ShieldbreakArt::Load<UStaticMesh>(*FString::Printf(TEXT("/Game/Shieldbreak/Art/MapKit/SM_SB_Kit_KeelShell_%s.SM_SB_Kit_KeelShell_%s"), Piece, Piece));
	}
	bool KeelShellOn(FName MapId)
	{
		return MapId == FName(TEXT("Keel")) && !FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelShell"))
			&& !FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelAlienSlice")) && LoadKeelShell(TEXT("WallBay")) != nullptr;
	}
	TArray<FBox> KeelFallbackDeckSlabs(const FShieldbreakMapLayout& Layout)
	{
		TArray<FBox> Slabs;
		for (const FShieldbreakMapBlock& Block : Layout.Blocks)
		{
			const FVector Size = Block.Max - Block.Min;
			if (Block.Style == FName(TEXT("metal")) && FMath::IsNearlyEqual(Block.Min.Z, static_cast<double>(Layout.FloorZ), 1.0)
				&& FMath::IsNearlyEqual(Block.Max.Z, Layout.FloorZ + 350.0, 1.0) && Size.X >= 2000.0 && Size.Y >= 2000.0)
			{
				Slabs.Add(FBox(Block.Min, Block.Max));
			}
		}
		const bool bMirroredPair = Slabs.Num() == 2 && FMath::IsNearlyEqual(Slabs[0].Min.X, -Slabs[1].Max.X, 1.0)
			&& FMath::IsNearlyEqual(Slabs[0].Max.X, -Slabs[1].Min.X, 1.0) && FMath::IsNearlyEqual(Slabs[0].Min.Y, Slabs[1].Min.Y, 1.0)
			&& FMath::IsNearlyEqual(Slabs[0].Max.Y, Slabs[1].Max.Y, 1.0);
		return bMirroredPair ? Slabs : TArray<FBox>();
	}
}
static void Populate(const std::string& m, FShieldbreakMapLayout& L) {
if (m=="Keel") {
		L.DisplayName = TEXT("Keel");
		L.HalfExtent = FVector2D(5200.0f, 3600.0f);
		L.FloorZ = 0.0f;
		L.MaxZ = 1440.0f;
		L.bIndoor = true;
		L.Blocks.Add({ FVector(-5300.0f, -3700.0f, -100.0f), FVector(5300.0f, 3700.0f, 0.0f), FLinearColor(0.14f, 0.15f, 0.16f), FName(TEXT("floor")) });
		L.Blocks.Add({ FVector(-5300.0f, 3600.0f, 0.0f), FVector(5300.0f, 3700.0f, 1500.0f), FLinearColor(0.10f, 0.11f, 0.12f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(-5300.0f, -3700.0f, 0.0f), FVector(5300.0f, -3600.0f, 1500.0f), FLinearColor(0.10f, 0.11f, 0.12f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(5200.0f, -3600.0f, 0.0f), FVector(5300.0f, 3600.0f, 1500.0f), FLinearColor(0.10f, 0.11f, 0.12f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(-5300.0f, -3600.0f, 0.0f), FVector(-5200.0f, 3600.0f, 1500.0f), FLinearColor(0.10f, 0.11f, 0.12f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(-5300.0f, -3700.0f, 1500.0f), FVector(5300.0f, 3700.0f, 1600.0f), FLinearColor(0.12f, 0.12f, 0.14f), FName(TEXT("dark")) });
		L.Blocks.Add({ FVector(-5200.0f, -2000.0f, 0.0f), FVector(-3900.0f, 2000.0f, 350.0f), FLinearColor(0.21f, 0.15f, 0.14f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(3900.0f, -2000.0f, 0.0f), FVector(5200.0f, 2000.0f, 350.0f), FLinearColor(0.21f, 0.15f, 0.14f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(-5200.0f, -1700.0f, 0.0f), FVector(-4800.0f, 1700.0f, 700.0f), FLinearColor(0.23f, 0.24f, 0.26f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(4800.0f, -1700.0f, 0.0f), FVector(5200.0f, 1700.0f, 700.0f), FLinearColor(0.23f, 0.24f, 0.26f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(-3930.0f, -2000.0f, 350.0f), FVector(-3870.0f, -1900.0f, 1500.0f), FLinearColor(0.21f, 0.15f, 0.14f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(3870.0f, -2000.0f, 350.0f), FVector(3930.0f, -1900.0f, 1500.0f), FLinearColor(0.21f, 0.15f, 0.14f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(-3930.0f, -1900.0f, 700.0f), FVector(-3870.0f, -1400.0f, 1500.0f), FLinearColor(0.21f, 0.15f, 0.14f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(3870.0f, -1900.0f, 700.0f), FVector(3930.0f, -1400.0f, 1500.0f), FLinearColor(0.21f, 0.15f, 0.14f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(-3930.0f, -1400.0f, 350.0f), FVector(-3870.0f, -900.0f, 1500.0f), FLinearColor(0.21f, 0.15f, 0.14f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(3870.0f, -1400.0f, 350.0f), FVector(3930.0f, -900.0f, 1500.0f), FLinearColor(0.21f, 0.15f, 0.14f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(-3930.0f, -900.0f, 350.0f), FVector(-3870.0f, 900.0f, 460.0f), FLinearColor(0.21f, 0.15f, 0.14f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(3870.0f, -900.0f, 350.0f), FVector(3930.0f, 900.0f, 460.0f), FLinearColor(0.21f, 0.15f, 0.14f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(-3930.0f, -900.0f, 820.0f), FVector(-3870.0f, 900.0f, 1500.0f), FLinearColor(0.21f, 0.15f, 0.14f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(3870.0f, -900.0f, 820.0f), FVector(3930.0f, 900.0f, 1500.0f), FLinearColor(0.21f, 0.15f, 0.14f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(-3930.0f, 900.0f, 350.0f), FVector(-3870.0f, 1400.0f, 1500.0f), FLinearColor(0.21f, 0.15f, 0.14f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(3870.0f, 900.0f, 350.0f), FVector(3930.0f, 1400.0f, 1500.0f), FLinearColor(0.21f, 0.15f, 0.14f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(-3930.0f, 1400.0f, 700.0f), FVector(-3870.0f, 1900.0f, 1500.0f), FLinearColor(0.21f, 0.15f, 0.14f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(3870.0f, 1400.0f, 700.0f), FVector(3930.0f, 1900.0f, 1500.0f), FLinearColor(0.21f, 0.15f, 0.14f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(-3930.0f, 1900.0f, 350.0f), FVector(-3870.0f, 2000.0f, 1500.0f), FLinearColor(0.21f, 0.15f, 0.14f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(3870.0f, 1900.0f, 350.0f), FVector(3930.0f, 2000.0f, 1500.0f), FLinearColor(0.21f, 0.15f, 0.14f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(-3900.0f, -2000.0f, 0.0f), FVector(-1300.0f, 2000.0f, 350.0f), FLinearColor(0.23f, 0.24f, 0.26f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(1300.0f, -2000.0f, 0.0f), FVector(3900.0f, 2000.0f, 350.0f), FLinearColor(0.23f, 0.24f, 0.26f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(-700.0f, -400.0f, 400.0f), FVector(700.0f, 400.0f, 650.0f), FLinearColor(0.27f, 0.28f, 0.30f), FName(TEXT("bridge")) });
		L.Blocks.Add({ FVector(-5200.0f, 1970.0f, 0.0f), FVector(-4700.0f, 2030.0f, 1500.0f), FLinearColor(0.10f, 0.11f, 0.12f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(4700.0f, 1970.0f, 0.0f), FVector(5200.0f, 2030.0f, 1500.0f), FLinearColor(0.10f, 0.11f, 0.12f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(-4700.0f, 1970.0f, 0.0f), FVector(-4200.0f, 2030.0f, 350.0f), FLinearColor(0.10f, 0.11f, 0.12f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(4200.0f, 1970.0f, 0.0f), FVector(4700.0f, 2030.0f, 350.0f), FLinearColor(0.10f, 0.11f, 0.12f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(-4700.0f, 1970.0f, 700.0f), FVector(-4200.0f, 2030.0f, 1500.0f), FLinearColor(0.10f, 0.11f, 0.12f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(4200.0f, 1970.0f, 700.0f), FVector(4700.0f, 2030.0f, 1500.0f), FLinearColor(0.10f, 0.11f, 0.12f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(-4200.0f, 1970.0f, 0.0f), FVector(-2800.0f, 2030.0f, 1500.0f), FLinearColor(0.10f, 0.11f, 0.12f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(2800.0f, 1970.0f, 0.0f), FVector(4200.0f, 2030.0f, 1500.0f), FLinearColor(0.10f, 0.11f, 0.12f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(-2800.0f, 1970.0f, 0.0f), FVector(-2300.0f, 2030.0f, 350.0f), FLinearColor(0.10f, 0.11f, 0.12f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(2300.0f, 1970.0f, 0.0f), FVector(2800.0f, 2030.0f, 350.0f), FLinearColor(0.10f, 0.11f, 0.12f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(-2800.0f, 1970.0f, 700.0f), FVector(-2300.0f, 2030.0f, 1500.0f), FLinearColor(0.10f, 0.11f, 0.12f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(2300.0f, 1970.0f, 700.0f), FVector(2800.0f, 2030.0f, 1500.0f), FLinearColor(0.10f, 0.11f, 0.12f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(-2300.0f, 1970.0f, 0.0f), FVector(-1000.0f, 2030.0f, 1500.0f), FLinearColor(0.10f, 0.11f, 0.12f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(1000.0f, 1970.0f, 0.0f), FVector(2300.0f, 2030.0f, 1500.0f), FLinearColor(0.10f, 0.11f, 0.12f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(-1000.0f, 1970.0f, 450.0f), FVector(0.0f, 2030.0f, 1500.0f), FLinearColor(0.10f, 0.11f, 0.12f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(0.0f, 1970.0f, 450.0f), FVector(1000.0f, 2030.0f, 1500.0f), FLinearColor(0.10f, 0.11f, 0.12f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(-5200.0f, -2030.0f, 0.0f), FVector(-4700.0f, -1970.0f, 1500.0f), FLinearColor(0.10f, 0.11f, 0.12f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(4700.0f, -2030.0f, 0.0f), FVector(5200.0f, -1970.0f, 1500.0f), FLinearColor(0.10f, 0.11f, 0.12f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(-4700.0f, -2030.0f, 0.0f), FVector(-4200.0f, -1970.0f, 350.0f), FLinearColor(0.10f, 0.11f, 0.12f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(4200.0f, -2030.0f, 0.0f), FVector(4700.0f, -1970.0f, 350.0f), FLinearColor(0.10f, 0.11f, 0.12f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(-4700.0f, -2030.0f, 700.0f), FVector(-4200.0f, -1970.0f, 1500.0f), FLinearColor(0.10f, 0.11f, 0.12f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(4200.0f, -2030.0f, 700.0f), FVector(4700.0f, -1970.0f, 1500.0f), FLinearColor(0.10f, 0.11f, 0.12f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(-4200.0f, -2030.0f, 0.0f), FVector(-2800.0f, -1970.0f, 1500.0f), FLinearColor(0.10f, 0.11f, 0.12f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(2800.0f, -2030.0f, 0.0f), FVector(4200.0f, -1970.0f, 1500.0f), FLinearColor(0.10f, 0.11f, 0.12f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(-2800.0f, -2030.0f, 0.0f), FVector(-2300.0f, -1970.0f, 350.0f), FLinearColor(0.10f, 0.11f, 0.12f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(2300.0f, -2030.0f, 0.0f), FVector(2800.0f, -1970.0f, 350.0f), FLinearColor(0.10f, 0.11f, 0.12f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(-2800.0f, -2030.0f, 700.0f), FVector(-2300.0f, -1970.0f, 1500.0f), FLinearColor(0.10f, 0.11f, 0.12f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(2300.0f, -2030.0f, 700.0f), FVector(2800.0f, -1970.0f, 1500.0f), FLinearColor(0.10f, 0.11f, 0.12f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(-2300.0f, -2030.0f, 0.0f), FVector(-1000.0f, -1970.0f, 1500.0f), FLinearColor(0.10f, 0.11f, 0.12f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(1000.0f, -2030.0f, 0.0f), FVector(2300.0f, -1970.0f, 1500.0f), FLinearColor(0.10f, 0.11f, 0.12f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(-1000.0f, -2030.0f, 450.0f), FVector(0.0f, -1970.0f, 1500.0f), FLinearColor(0.10f, 0.11f, 0.12f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(0.0f, -2030.0f, 450.0f), FVector(1000.0f, -1970.0f, 1500.0f), FLinearColor(0.10f, 0.11f, 0.12f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(-5200.0f, 2000.0f, 0.0f), FVector(-3900.0f, 3600.0f, 350.0f), FLinearColor(0.21f, 0.15f, 0.14f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(3900.0f, 2000.0f, 0.0f), FVector(5200.0f, 3600.0f, 350.0f), FLinearColor(0.21f, 0.15f, 0.14f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(-5200.0f, -3600.0f, 0.0f), FVector(-3900.0f, -2000.0f, 350.0f), FLinearColor(0.21f, 0.15f, 0.14f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(3900.0f, -3600.0f, 0.0f), FVector(5200.0f, -2000.0f, 350.0f), FLinearColor(0.21f, 0.15f, 0.14f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(-3200.0f, 3100.0f, 610.0f), FVector(3200.0f, 3600.0f, 650.0f), FLinearColor(0.23f, 0.24f, 0.26f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(-3900.0f, -3600.0f, 310.0f), FVector(-1800.0f, -3100.0f, 350.0f), FLinearColor(0.23f, 0.24f, 0.26f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(1800.0f, -3600.0f, 310.0f), FVector(3900.0f, -3100.0f, 350.0f), FLinearColor(0.23f, 0.24f, 0.26f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(-2300.0f, 450.0f, 350.0f), FVector(-1900.0f, 950.0f, 1500.0f), FLinearColor(0.23f, 0.24f, 0.26f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(1900.0f, 450.0f, 350.0f), FVector(2300.0f, 950.0f, 1500.0f), FLinearColor(0.23f, 0.24f, 0.26f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(-2300.0f, -950.0f, 350.0f), FVector(-1900.0f, -450.0f, 1500.0f), FLinearColor(0.23f, 0.24f, 0.26f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(1900.0f, -950.0f, 350.0f), FVector(2300.0f, -450.0f, 1500.0f), FLinearColor(0.23f, 0.24f, 0.26f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(-3400.0f, 1300.0f, 350.0f), FVector(-3100.0f, 1600.0f, 480.0f), FLinearColor(0.25f, 0.38f, 0.28f), FName(TEXT("cover")) });
		L.Blocks.Add({ FVector(3100.0f, 1300.0f, 350.0f), FVector(3400.0f, 1600.0f, 480.0f), FLinearColor(0.25f, 0.38f, 0.28f), FName(TEXT("cover")) });
		L.Blocks.Add({ FVector(-3400.0f, -1600.0f, 350.0f), FVector(-3100.0f, -1300.0f, 480.0f), FLinearColor(0.25f, 0.38f, 0.28f), FName(TEXT("cover")) });
		L.Blocks.Add({ FVector(3100.0f, -1600.0f, 350.0f), FVector(3400.0f, -1300.0f, 480.0f), FLinearColor(0.25f, 0.38f, 0.28f), FName(TEXT("cover")) });
		L.Blocks.Add({ FVector(-3000.0f, -200.0f, 350.0f), FVector(-2800.0f, 200.0f, 480.0f), FLinearColor(0.23f, 0.24f, 0.26f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(2800.0f, -200.0f, 350.0f), FVector(3000.0f, 200.0f, 480.0f), FLinearColor(0.23f, 0.24f, 0.26f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(-4600.0f, 600.0f, 350.0f), FVector(-4400.0f, 900.0f, 460.0f), FLinearColor(0.23f, 0.24f, 0.26f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(4400.0f, 600.0f, 350.0f), FVector(4600.0f, 900.0f, 460.0f), FLinearColor(0.23f, 0.24f, 0.26f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(-4600.0f, -900.0f, 350.0f), FVector(-4400.0f, -600.0f, 460.0f), FLinearColor(0.23f, 0.24f, 0.26f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(4400.0f, -900.0f, 350.0f), FVector(4600.0f, -600.0f, 460.0f), FLinearColor(0.23f, 0.24f, 0.26f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(-1000.0f, 500.0f, 0.0f), FVector(-800.0f, 800.0f, 130.0f), FLinearColor(0.23f, 0.24f, 0.26f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(800.0f, 500.0f, 0.0f), FVector(1000.0f, 800.0f, 130.0f), FLinearColor(0.23f, 0.24f, 0.26f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(-1000.0f, -800.0f, 0.0f), FVector(-800.0f, -500.0f, 130.0f), FLinearColor(0.23f, 0.24f, 0.26f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(800.0f, -800.0f, 0.0f), FVector(1000.0f, -500.0f, 130.0f), FLinearColor(0.23f, 0.24f, 0.26f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(-2000.0f, 2300.0f, 0.0f), FVector(-1600.0f, 2600.0f, 1500.0f), FLinearColor(0.23f, 0.24f, 0.26f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(1600.0f, 2300.0f, 0.0f), FVector(2000.0f, 2600.0f, 1500.0f), FLinearColor(0.23f, 0.24f, 0.26f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(-1000.0f, 2700.0f, 0.0f), FVector(-600.0f, 2900.0f, 1500.0f), FLinearColor(0.23f, 0.24f, 0.26f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(600.0f, 2700.0f, 0.0f), FVector(1000.0f, 2900.0f, 1500.0f), FLinearColor(0.23f, 0.24f, 0.26f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(-1530.0f, 3300.0f, 0.0f), FVector(-1470.0f, 3600.0f, 610.0f), FLinearColor(0.23f, 0.24f, 0.26f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(1470.0f, 3300.0f, 0.0f), FVector(1530.0f, 3600.0f, 610.0f), FLinearColor(0.23f, 0.24f, 0.26f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(-200.0f, 2300.0f, 0.0f), FVector(200.0f, 2500.0f, 130.0f), FLinearColor(0.23f, 0.24f, 0.26f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(-2000.0f, 3450.0f, 650.0f), FVector(-1800.0f, 3600.0f, 760.0f), FLinearColor(0.23f, 0.24f, 0.26f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(1800.0f, 3450.0f, 650.0f), FVector(2000.0f, 3600.0f, 760.0f), FLinearColor(0.23f, 0.24f, 0.26f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(400.0f, -2900.0f, 0.0f), FVector(600.0f, -2700.0f, 600.0f), FLinearColor(0.23f, 0.24f, 0.26f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(150.0f, -2467.0f, 0.0f), FVector(350.0f, -2267.0f, 600.0f), FLinearColor(0.23f, 0.24f, 0.26f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(-350.0f, -2467.0f, 0.0f), FVector(-150.0f, -2267.0f, 600.0f), FLinearColor(0.23f, 0.24f, 0.26f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(-600.0f, -2900.0f, 0.0f), FVector(-400.0f, -2700.0f, 600.0f), FLinearColor(0.23f, 0.24f, 0.26f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(-350.0f, -3333.0f, 0.0f), FVector(-150.0f, -3133.0f, 600.0f), FLinearColor(0.23f, 0.24f, 0.26f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(150.0f, -3333.0f, 0.0f), FVector(350.0f, -3133.0f, 600.0f), FLinearColor(0.23f, 0.24f, 0.26f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(-3300.0f, -3000.0f, 0.0f), FVector(-3000.0f, -2900.0f, 130.0f), FLinearColor(0.25f, 0.38f, 0.28f), FName(TEXT("cover")) });
		L.Blocks.Add({ FVector(3000.0f, -3000.0f, 0.0f), FVector(3300.0f, -2900.0f, 130.0f), FLinearColor(0.25f, 0.38f, 0.28f), FName(TEXT("cover")) });
		L.Blocks.Add({ FVector(-1700.0f, -2900.0f, 0.0f), FVector(-1300.0f, -2700.0f, 130.0f), FLinearColor(0.23f, 0.24f, 0.26f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(1300.0f, -2900.0f, 0.0f), FVector(1700.0f, -2700.0f, 130.0f), FLinearColor(0.23f, 0.24f, 0.26f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(-2200.0f, -2650.0f, 0.0f), FVector(-1900.0f, -2350.0f, 1500.0f), FLinearColor(0.23f, 0.24f, 0.26f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(1900.0f, -2650.0f, 0.0f), FVector(2200.0f, -2350.0f, 1500.0f), FLinearColor(0.23f, 0.24f, 0.26f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(570.0f, -3600.0f, 0.0f), FVector(630.0f, -3400.0f, 1500.0f), FLinearColor(0.23f, 0.24f, 0.26f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(-630.0f, -3600.0f, 0.0f), FVector(-570.0f, -3400.0f, 1500.0f), FLinearColor(0.23f, 0.24f, 0.26f), FName(TEXT("metal")) });
		L.Ramps.Add({ FVector(-4100.0f, 1250.0f, 350.0f), FVector(-4800.0f, 1250.0f, 700.0f), 300.0f, 40.0f, FLinearColor(0.78f, 0.42f, 0.08f), FName(TEXT("ramp")) });
		L.Ramps.Add({ FVector(4100.0f, 1250.0f, 350.0f), FVector(4800.0f, 1250.0f, 700.0f), 300.0f, 40.0f, FLinearColor(0.78f, 0.42f, 0.08f), FName(TEXT("ramp")) });
		L.Ramps.Add({ FVector(-4100.0f, -1250.0f, 350.0f), FVector(-4800.0f, -1250.0f, 700.0f), 300.0f, 40.0f, FLinearColor(0.78f, 0.42f, 0.08f), FName(TEXT("ramp")) });
		L.Ramps.Add({ FVector(4100.0f, -1250.0f, 350.0f), FVector(4800.0f, -1250.0f, 700.0f), 300.0f, 40.0f, FLinearColor(0.78f, 0.42f, 0.08f), FName(TEXT("ramp")) });
		L.Ramps.Add({ FVector(-1300.0f, 1250.0f, 350.0f), FVector(-500.0f, 1250.0f, 0.0f), 400.0f, 40.0f, FLinearColor(0.78f, 0.42f, 0.08f), FName(TEXT("ramp")) });
		L.Ramps.Add({ FVector(1300.0f, 1250.0f, 350.0f), FVector(500.0f, 1250.0f, 0.0f), 400.0f, 40.0f, FLinearColor(0.78f, 0.42f, 0.08f), FName(TEXT("ramp")) });
		L.Ramps.Add({ FVector(-1300.0f, -1250.0f, 350.0f), FVector(-500.0f, -1250.0f, 0.0f), 400.0f, 40.0f, FLinearColor(0.78f, 0.42f, 0.08f), FName(TEXT("ramp")) });
		L.Ramps.Add({ FVector(1300.0f, -1250.0f, 350.0f), FVector(500.0f, -1250.0f, 0.0f), 400.0f, 40.0f, FLinearColor(0.78f, 0.42f, 0.08f), FName(TEXT("ramp")) });
		L.Ramps.Add({ FVector(-1300.0f, 0.0f, 350.0f), FVector(-700.0f, 0.0f, 650.0f), 250.0f, 40.0f, FLinearColor(0.27f, 0.28f, 0.30f), FName(TEXT("bridge")) });
		L.Ramps.Add({ FVector(1300.0f, 0.0f, 350.0f), FVector(700.0f, 0.0f, 650.0f), 250.0f, 40.0f, FLinearColor(0.27f, 0.28f, 0.30f), FName(TEXT("bridge")) });
		L.Ramps.Add({ FVector(-3900.0f, 2500.0f, 350.0f), FVector(-3200.0f, 2500.0f, 0.0f), 500.0f, 40.0f, FLinearColor(0.78f, 0.42f, 0.08f), FName(TEXT("ramp")) });
		L.Ramps.Add({ FVector(3900.0f, 2500.0f, 350.0f), FVector(3200.0f, 2500.0f, 0.0f), 500.0f, 40.0f, FLinearColor(0.78f, 0.42f, 0.08f), FName(TEXT("ramp")) });
		L.Ramps.Add({ FVector(-2550.0f, 2030.0f, 350.0f), FVector(-2550.0f, 2830.0f, 0.0f), 500.0f, 40.0f, FLinearColor(0.78f, 0.42f, 0.08f), FName(TEXT("ramp")) });
		L.Ramps.Add({ FVector(2550.0f, 2030.0f, 350.0f), FVector(2550.0f, 2830.0f, 0.0f), 500.0f, 40.0f, FLinearColor(0.78f, 0.42f, 0.08f), FName(TEXT("ramp")) });
		L.Ramps.Add({ FVector(-3900.0f, -2500.0f, 350.0f), FVector(-3200.0f, -2500.0f, 0.0f), 500.0f, 40.0f, FLinearColor(0.78f, 0.42f, 0.08f), FName(TEXT("ramp")) });
		L.Ramps.Add({ FVector(3900.0f, -2500.0f, 350.0f), FVector(3200.0f, -2500.0f, 0.0f), 500.0f, 40.0f, FLinearColor(0.78f, 0.42f, 0.08f), FName(TEXT("ramp")) });
		L.Ramps.Add({ FVector(-2550.0f, -2030.0f, 350.0f), FVector(-2550.0f, -2830.0f, 0.0f), 500.0f, 40.0f, FLinearColor(0.78f, 0.42f, 0.08f), FName(TEXT("ramp")) });
		L.Ramps.Add({ FVector(2550.0f, -2030.0f, 350.0f), FVector(2550.0f, -2830.0f, 0.0f), 500.0f, 40.0f, FLinearColor(0.78f, 0.42f, 0.08f), FName(TEXT("ramp")) });
		L.Ramps.Add({ FVector(-3900.0f, 3350.0f, 350.0f), FVector(-3200.0f, 3350.0f, 650.0f), 500.0f, 40.0f, FLinearColor(0.78f, 0.42f, 0.08f), FName(TEXT("ramp")) });
		L.Ramps.Add({ FVector(3900.0f, 3350.0f, 350.0f), FVector(3200.0f, 3350.0f, 650.0f), 500.0f, 40.0f, FLinearColor(0.78f, 0.42f, 0.08f), FName(TEXT("ramp")) });
		L.Ramps.Add({ FVector(-1800.0f, -3350.0f, 350.0f), FVector(-1100.0f, -3350.0f, 0.0f), 500.0f, 40.0f, FLinearColor(0.78f, 0.42f, 0.08f), FName(TEXT("ramp")) });
		L.Ramps.Add({ FVector(1800.0f, -3350.0f, 350.0f), FVector(1100.0f, -3350.0f, 0.0f), 500.0f, 40.0f, FLinearColor(0.78f, 0.42f, 0.08f), FName(TEXT("ramp")) });
return; }
if (m=="Spire") {
		L.DisplayName = TEXT("Spire");
		L.HalfExtent = FVector2D(7200.0f, 3600.0f);
		L.FloorZ = 0.0f;
		L.MaxZ = 2140.0f;
		L.bIndoor = true;
		L.Blocks.Add({ FVector(-7300.0f, -3700.0f, -100.0f), FVector(7300.0f, 3700.0f, 0.0f), FLinearColor(0.36f, 0.38f, 0.42f), FName(TEXT("floor")) });
		L.Blocks.Add({ FVector(-7300.0f, 3600.0f, 0.0f), FVector(7300.0f, 3700.0f, 2200.0f), FLinearColor(0.50f, 0.52f, 0.56f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(-7300.0f, -3700.0f, 0.0f), FVector(7300.0f, -3600.0f, 2200.0f), FLinearColor(0.50f, 0.52f, 0.56f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(7200.0f, -3600.0f, 0.0f), FVector(7300.0f, 3600.0f, 2200.0f), FLinearColor(0.50f, 0.52f, 0.56f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(-7300.0f, -3600.0f, 0.0f), FVector(-7200.0f, 3600.0f, 2200.0f), FLinearColor(0.50f, 0.52f, 0.56f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(-7300.0f, -3700.0f, 2200.0f), FVector(7300.0f, 3700.0f, 2300.0f), FLinearColor(0.12f, 0.12f, 0.14f), FName(TEXT("dark")) });
		L.Blocks.Add({ FVector(-7200.0f, -3600.0f, 660.0f), FVector(-5800.0f, 3600.0f, 700.0f), FLinearColor(0.21f, 0.15f, 0.14f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(5800.0f, -3600.0f, 660.0f), FVector(7200.0f, 3600.0f, 700.0f), FLinearColor(0.21f, 0.15f, 0.14f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(-5830.0f, -3600.0f, 0.0f), FVector(-5770.0f, -2400.0f, 660.0f), FLinearColor(0.21f, 0.15f, 0.14f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(5770.0f, 2400.0f, 0.0f), FVector(5830.0f, 3600.0f, 660.0f), FLinearColor(0.21f, 0.15f, 0.14f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(-5830.0f, -2400.0f, 400.0f), FVector(-5770.0f, -1600.0f, 660.0f), FLinearColor(0.21f, 0.15f, 0.14f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(5770.0f, 1600.0f, 400.0f), FVector(5830.0f, 2400.0f, 660.0f), FLinearColor(0.21f, 0.15f, 0.14f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(-5830.0f, -1600.0f, 0.0f), FVector(-5770.0f, -400.0f, 660.0f), FLinearColor(0.21f, 0.15f, 0.14f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(5770.0f, 400.0f, 0.0f), FVector(5830.0f, 1600.0f, 660.0f), FLinearColor(0.21f, 0.15f, 0.14f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(-5830.0f, -400.0f, 400.0f), FVector(-5770.0f, 400.0f, 660.0f), FLinearColor(0.21f, 0.15f, 0.14f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(5770.0f, -400.0f, 400.0f), FVector(5830.0f, 400.0f, 660.0f), FLinearColor(0.21f, 0.15f, 0.14f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(-5830.0f, 400.0f, 0.0f), FVector(-5770.0f, 1600.0f, 660.0f), FLinearColor(0.21f, 0.15f, 0.14f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(5770.0f, -1600.0f, 0.0f), FVector(5830.0f, -400.0f, 660.0f), FLinearColor(0.21f, 0.15f, 0.14f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(-5830.0f, 1600.0f, 400.0f), FVector(-5770.0f, 2400.0f, 660.0f), FLinearColor(0.21f, 0.15f, 0.14f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(5770.0f, -2400.0f, 400.0f), FVector(5830.0f, -1600.0f, 660.0f), FLinearColor(0.21f, 0.15f, 0.14f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(-5830.0f, 2400.0f, 0.0f), FVector(-5770.0f, 3600.0f, 660.0f), FLinearColor(0.21f, 0.15f, 0.14f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(5770.0f, -3600.0f, 0.0f), FVector(5830.0f, -2400.0f, 660.0f), FLinearColor(0.21f, 0.15f, 0.14f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(-5830.0f, -900.0f, 700.0f), FVector(-5770.0f, 900.0f, 810.0f), FLinearColor(0.21f, 0.15f, 0.14f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(5770.0f, -900.0f, 700.0f), FVector(5830.0f, 900.0f, 810.0f), FLinearColor(0.21f, 0.15f, 0.14f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(-5830.0f, -3600.0f, 700.0f), FVector(-5770.0f, -3400.0f, 2200.0f), FLinearColor(0.50f, 0.52f, 0.56f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(5770.0f, 3400.0f, 700.0f), FVector(5830.0f, 3600.0f, 2200.0f), FLinearColor(0.50f, 0.52f, 0.56f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(-5830.0f, -3400.0f, 1100.0f), FVector(-5770.0f, -2800.0f, 2200.0f), FLinearColor(0.50f, 0.52f, 0.56f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(5770.0f, 2800.0f, 1100.0f), FVector(5830.0f, 3400.0f, 2200.0f), FLinearColor(0.50f, 0.52f, 0.56f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(-5830.0f, -2800.0f, 700.0f), FVector(-5770.0f, -700.0f, 2200.0f), FLinearColor(0.50f, 0.52f, 0.56f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(5770.0f, 700.0f, 700.0f), FVector(5830.0f, 2800.0f, 2200.0f), FLinearColor(0.50f, 0.52f, 0.56f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(-5830.0f, -700.0f, 1100.0f), FVector(-5770.0f, 700.0f, 2200.0f), FLinearColor(0.50f, 0.52f, 0.56f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(5770.0f, -700.0f, 1100.0f), FVector(5830.0f, 700.0f, 2200.0f), FLinearColor(0.50f, 0.52f, 0.56f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(-5830.0f, 700.0f, 700.0f), FVector(-5770.0f, 950.0f, 2200.0f), FLinearColor(0.50f, 0.52f, 0.56f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(5770.0f, -950.0f, 700.0f), FVector(5830.0f, -700.0f, 2200.0f), FLinearColor(0.50f, 0.52f, 0.56f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(-5830.0f, 950.0f, 1400.0f), FVector(-5770.0f, 1450.0f, 2200.0f), FLinearColor(0.50f, 0.52f, 0.56f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(5770.0f, -1450.0f, 1400.0f), FVector(5830.0f, -950.0f, 2200.0f), FLinearColor(0.50f, 0.52f, 0.56f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(-5830.0f, 1450.0f, 700.0f), FVector(-5770.0f, 2800.0f, 2200.0f), FLinearColor(0.50f, 0.52f, 0.56f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(5770.0f, -2800.0f, 700.0f), FVector(5830.0f, -1450.0f, 2200.0f), FLinearColor(0.50f, 0.52f, 0.56f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(-5830.0f, 2800.0f, 1100.0f), FVector(-5770.0f, 3400.0f, 2200.0f), FLinearColor(0.50f, 0.52f, 0.56f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(5770.0f, -3400.0f, 1100.0f), FVector(5830.0f, -2800.0f, 2200.0f), FLinearColor(0.50f, 0.52f, 0.56f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(-5830.0f, 3400.0f, 700.0f), FVector(-5770.0f, 3600.0f, 2200.0f), FLinearColor(0.50f, 0.52f, 0.56f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(5770.0f, -3600.0f, 700.0f), FVector(5830.0f, -3400.0f, 2200.0f), FLinearColor(0.50f, 0.52f, 0.56f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(-5800.0f, -250.0f, 660.0f), FVector(-1400.0f, 250.0f, 700.0f), FLinearColor(0.60f, 0.62f, 0.66f), FName(TEXT("bridge")) });
		L.Blocks.Add({ FVector(1400.0f, -250.0f, 660.0f), FVector(5800.0f, 250.0f, 700.0f), FLinearColor(0.60f, 0.62f, 0.66f), FName(TEXT("bridge")) });
		L.Blocks.Add({ FVector(-1400.0f, 600.0f, 660.0f), FVector(1400.0f, 1400.0f, 700.0f), FLinearColor(0.60f, 0.62f, 0.66f), FName(TEXT("bridge")) });
		L.Blocks.Add({ FVector(-1400.0f, -1400.0f, 660.0f), FVector(1400.0f, -600.0f, 700.0f), FLinearColor(0.60f, 0.62f, 0.66f), FName(TEXT("bridge")) });
		L.Blocks.Add({ FVector(-1400.0f, -600.0f, 660.0f), FVector(-600.0f, 600.0f, 700.0f), FLinearColor(0.60f, 0.62f, 0.66f), FName(TEXT("bridge")) });
		L.Blocks.Add({ FVector(600.0f, -600.0f, 660.0f), FVector(1400.0f, 600.0f, 700.0f), FLinearColor(0.60f, 0.62f, 0.66f), FName(TEXT("bridge")) });
		L.Blocks.Add({ FVector(-4600.0f, -250.0f, 0.0f), FVector(-4400.0f, 250.0f, 660.0f), FLinearColor(0.66f, 0.68f, 0.71f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(4400.0f, -250.0f, 0.0f), FVector(4600.0f, 250.0f, 660.0f), FLinearColor(0.66f, 0.68f, 0.71f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(-2400.0f, -250.0f, 0.0f), FVector(-2200.0f, 250.0f, 660.0f), FLinearColor(0.66f, 0.68f, 0.71f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(2200.0f, -250.0f, 0.0f), FVector(2400.0f, 250.0f, 660.0f), FLinearColor(0.66f, 0.68f, 0.71f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(-4300.0f, 2000.0f, 0.0f), FVector(-4000.0f, 2300.0f, 2200.0f), FLinearColor(0.66f, 0.68f, 0.71f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(4000.0f, -2300.0f, 0.0f), FVector(4300.0f, -2000.0f, 2200.0f), FLinearColor(0.66f, 0.68f, 0.71f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(-500.0f, 1800.0f, 0.0f), FVector(-200.0f, 2100.0f, 2200.0f), FLinearColor(0.66f, 0.68f, 0.71f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(200.0f, -2100.0f, 0.0f), FVector(500.0f, -1800.0f, 2200.0f), FLinearColor(0.66f, 0.68f, 0.71f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(-2300.0f, -2100.0f, 0.0f), FVector(-2000.0f, -1800.0f, 2200.0f), FLinearColor(0.66f, 0.68f, 0.71f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(2000.0f, 1800.0f, 0.0f), FVector(2300.0f, 2100.0f, 2200.0f), FLinearColor(0.66f, 0.68f, 0.71f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(-3300.0f, 700.0f, 0.0f), FVector(-3000.0f, 1000.0f, 2200.0f), FLinearColor(0.66f, 0.68f, 0.71f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(3000.0f, -1000.0f, 0.0f), FVector(3300.0f, -700.0f, 2200.0f), FLinearColor(0.66f, 0.68f, 0.71f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(-1300.0f, -1350.0f, 0.0f), FVector(-1000.0f, -1050.0f, 2200.0f), FLinearColor(0.66f, 0.68f, 0.71f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(1000.0f, 1050.0f, 0.0f), FVector(1300.0f, 1350.0f, 2200.0f), FLinearColor(0.66f, 0.68f, 0.71f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(-150.0f, -1350.0f, 0.0f), FVector(150.0f, -1050.0f, 2200.0f), FLinearColor(0.66f, 0.68f, 0.71f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(-150.0f, 1050.0f, 0.0f), FVector(150.0f, 1350.0f, 2200.0f), FLinearColor(0.66f, 0.68f, 0.71f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(-600.0f, -600.0f, 0.0f), FVector(-540.0f, -200.0f, 1060.0f), FLinearColor(0.22f, 0.62f, 1.00f), FName(TEXT("glow")) });
		L.Blocks.Add({ FVector(540.0f, 200.0f, 0.0f), FVector(600.0f, 600.0f, 1060.0f), FLinearColor(0.22f, 0.62f, 1.00f), FName(TEXT("glow")) });
		L.Blocks.Add({ FVector(-600.0f, -200.0f, 400.0f), FVector(-540.0f, 200.0f, 1060.0f), FLinearColor(0.22f, 0.62f, 1.00f), FName(TEXT("glow")) });
		L.Blocks.Add({ FVector(540.0f, -200.0f, 400.0f), FVector(600.0f, 200.0f, 1060.0f), FLinearColor(0.22f, 0.62f, 1.00f), FName(TEXT("glow")) });
		L.Blocks.Add({ FVector(-600.0f, 200.0f, 0.0f), FVector(-540.0f, 600.0f, 1060.0f), FLinearColor(0.22f, 0.62f, 1.00f), FName(TEXT("glow")) });
		L.Blocks.Add({ FVector(540.0f, -600.0f, 0.0f), FVector(600.0f, -200.0f, 1060.0f), FLinearColor(0.22f, 0.62f, 1.00f), FName(TEXT("glow")) });
		L.Blocks.Add({ FVector(-540.0f, 540.0f, 0.0f), FVector(-200.0f, 600.0f, 1060.0f), FLinearColor(0.22f, 0.62f, 1.00f), FName(TEXT("glow")) });
		L.Blocks.Add({ FVector(200.0f, -600.0f, 0.0f), FVector(540.0f, -540.0f, 1060.0f), FLinearColor(0.22f, 0.62f, 1.00f), FName(TEXT("glow")) });
		L.Blocks.Add({ FVector(-200.0f, 540.0f, 400.0f), FVector(200.0f, 600.0f, 1060.0f), FLinearColor(0.22f, 0.62f, 1.00f), FName(TEXT("glow")) });
		L.Blocks.Add({ FVector(-200.0f, -600.0f, 400.0f), FVector(200.0f, -540.0f, 1060.0f), FLinearColor(0.22f, 0.62f, 1.00f), FName(TEXT("glow")) });
		L.Blocks.Add({ FVector(200.0f, 540.0f, 0.0f), FVector(540.0f, 600.0f, 1060.0f), FLinearColor(0.22f, 0.62f, 1.00f), FName(TEXT("glow")) });
		L.Blocks.Add({ FVector(-540.0f, -600.0f, 0.0f), FVector(-200.0f, -540.0f, 1060.0f), FLinearColor(0.22f, 0.62f, 1.00f), FName(TEXT("glow")) });
		L.Blocks.Add({ FVector(-600.0f, -600.0f, 1060.0f), FVector(600.0f, 600.0f, 1100.0f), FLinearColor(0.22f, 0.62f, 1.00f), FName(TEXT("glow")) });
		L.Blocks.Add({ FVector(-5200.0f, 2600.0f, 310.0f), FVector(-800.0f, 3600.0f, 350.0f), FLinearColor(0.66f, 0.68f, 0.71f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(800.0f, -3600.0f, 310.0f), FVector(5200.0f, -2600.0f, 350.0f), FLinearColor(0.66f, 0.68f, 0.71f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(-5200.0f, -3600.0f, 0.0f), FVector(-3200.0f, -2600.0f, 350.0f), FLinearColor(0.66f, 0.68f, 0.71f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(3200.0f, 2600.0f, 0.0f), FVector(5200.0f, 3600.0f, 350.0f), FLinearColor(0.66f, 0.68f, 0.71f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(-4600.0f, -250.0f, 700.0f), FVector(-4400.0f, -100.0f, 810.0f), FLinearColor(0.66f, 0.68f, 0.71f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(4400.0f, 100.0f, 700.0f), FVector(4600.0f, 250.0f, 810.0f), FLinearColor(0.66f, 0.68f, 0.71f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(-2600.0f, 100.0f, 700.0f), FVector(-2400.0f, 250.0f, 810.0f), FLinearColor(0.66f, 0.68f, 0.71f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(2400.0f, -250.0f, 700.0f), FVector(2600.0f, -100.0f, 810.0f), FLinearColor(0.66f, 0.68f, 0.71f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(-500.0f, -500.0f, 1100.0f), FVector(-300.0f, -300.0f, 1210.0f), FLinearColor(0.66f, 0.68f, 0.71f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(300.0f, 300.0f, 1100.0f), FVector(500.0f, 500.0f, 1210.0f), FLinearColor(0.66f, 0.68f, 0.71f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(550.0f, 1200.0f, 700.0f), FVector(700.0f, 1350.0f, 810.0f), FLinearColor(0.66f, 0.68f, 0.71f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(-700.0f, -1350.0f, 700.0f), FVector(-550.0f, -1200.0f, 810.0f), FLinearColor(0.66f, 0.68f, 0.71f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(-4800.0f, 1400.0f, 0.0f), FVector(-4500.0f, 1700.0f, 130.0f), FLinearColor(0.25f, 0.38f, 0.28f), FName(TEXT("cover")) });
		L.Blocks.Add({ FVector(4500.0f, -1700.0f, 0.0f), FVector(4800.0f, -1400.0f, 130.0f), FLinearColor(0.25f, 0.38f, 0.28f), FName(TEXT("cover")) });
		L.Blocks.Add({ FVector(-4400.0f, -1800.0f, 0.0f), FVector(-4100.0f, -1500.0f, 130.0f), FLinearColor(0.25f, 0.38f, 0.28f), FName(TEXT("cover")) });
		L.Blocks.Add({ FVector(4100.0f, 1500.0f, 0.0f), FVector(4400.0f, 1800.0f, 130.0f), FLinearColor(0.25f, 0.38f, 0.28f), FName(TEXT("cover")) });
		L.Blocks.Add({ FVector(-2600.0f, 900.0f, 0.0f), FVector(-2300.0f, 1200.0f, 130.0f), FLinearColor(0.25f, 0.38f, 0.28f), FName(TEXT("cover")) });
		L.Blocks.Add({ FVector(2300.0f, -1200.0f, 0.0f), FVector(2600.0f, -900.0f, 130.0f), FLinearColor(0.25f, 0.38f, 0.28f), FName(TEXT("cover")) });
		L.Blocks.Add({ FVector(-2000.0f, -1500.0f, 0.0f), FVector(-1700.0f, -1200.0f, 450.0f), FLinearColor(0.66f, 0.68f, 0.71f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(1700.0f, 1200.0f, 0.0f), FVector(2000.0f, 1500.0f, 450.0f), FLinearColor(0.66f, 0.68f, 0.71f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(-2000.0f, 1100.0f, 0.0f), FVector(-1700.0f, 1600.0f, 450.0f), FLinearColor(0.66f, 0.68f, 0.71f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(1700.0f, -1600.0f, 0.0f), FVector(2000.0f, -1100.0f, 450.0f), FLinearColor(0.66f, 0.68f, 0.71f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(-5300.0f, -500.0f, 0.0f), FVector(-5000.0f, 500.0f, 450.0f), FLinearColor(0.66f, 0.68f, 0.71f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(5000.0f, -500.0f, 0.0f), FVector(5300.0f, 500.0f, 450.0f), FLinearColor(0.66f, 0.68f, 0.71f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(-3000.0f, -2400.0f, 0.0f), FVector(-2700.0f, -2100.0f, 130.0f), FLinearColor(0.25f, 0.38f, 0.28f), FName(TEXT("cover")) });
		L.Blocks.Add({ FVector(2700.0f, 2100.0f, 0.0f), FVector(3000.0f, 2400.0f, 130.0f), FLinearColor(0.25f, 0.38f, 0.28f), FName(TEXT("cover")) });
		L.Blocks.Add({ FVector(-4200.0f, 3000.0f, 350.0f), FVector(-4000.0f, 3300.0f, 460.0f), FLinearColor(0.66f, 0.68f, 0.71f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(4000.0f, -3300.0f, 350.0f), FVector(4200.0f, -3000.0f, 460.0f), FLinearColor(0.66f, 0.68f, 0.71f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(-1500.0f, 2900.0f, 350.0f), FVector(-1300.0f, 3100.0f, 460.0f), FLinearColor(0.66f, 0.68f, 0.71f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(1300.0f, -3100.0f, 350.0f), FVector(1500.0f, -2900.0f, 460.0f), FLinearColor(0.66f, 0.68f, 0.71f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(-4600.0f, -3100.0f, 350.0f), FVector(-4400.0f, -2700.0f, 460.0f), FLinearColor(0.66f, 0.68f, 0.71f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(4400.0f, 2700.0f, 350.0f), FVector(4600.0f, 3100.0f, 460.0f), FLinearColor(0.66f, 0.68f, 0.71f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(-6900.0f, 2100.0f, 700.0f), FVector(-6600.0f, 2400.0f, 810.0f), FLinearColor(0.66f, 0.68f, 0.71f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(6600.0f, -2400.0f, 700.0f), FVector(6900.0f, -2100.0f, 810.0f), FLinearColor(0.66f, 0.68f, 0.71f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(-6900.0f, -2400.0f, 700.0f), FVector(-6600.0f, -2100.0f, 810.0f), FLinearColor(0.66f, 0.68f, 0.71f), FName(TEXT("metal")) });
		L.Blocks.Add({ FVector(6600.0f, 2100.0f, 700.0f), FVector(6900.0f, 2400.0f, 810.0f), FLinearColor(0.66f, 0.68f, 0.71f), FName(TEXT("metal")) });
		L.Ramps.Add({ FVector(-3200.0f, 1800.0f, 0.0f), FVector(-3200.0f, 2600.0f, 350.0f), 500.0f, 40.0f, FLinearColor(0.52f, 0.60f, 0.70f), FName(TEXT("ramp")) });
		L.Ramps.Add({ FVector(3200.0f, -1800.0f, 0.0f), FVector(3200.0f, -2600.0f, 350.0f), 500.0f, 40.0f, FLinearColor(0.52f, 0.60f, 0.70f), FName(TEXT("ramp")) });
		L.Ramps.Add({ FVector(-5150.0f, 3100.0f, 350.0f), FVector(-5800.0f, 3100.0f, 700.0f), 500.0f, 40.0f, FLinearColor(0.52f, 0.60f, 0.70f), FName(TEXT("ramp")) });
		L.Ramps.Add({ FVector(5150.0f, -3100.0f, 350.0f), FVector(5800.0f, -3100.0f, 700.0f), 500.0f, 40.0f, FLinearColor(0.52f, 0.60f, 0.70f), FName(TEXT("ramp")) });
		L.Ramps.Add({ FVector(-1000.0f, 2700.0f, 350.0f), FVector(-1000.0f, 1400.0f, 700.0f), 400.0f, 40.0f, FLinearColor(0.52f, 0.60f, 0.70f), FName(TEXT("ramp")) });
		L.Ramps.Add({ FVector(1000.0f, -2700.0f, 350.0f), FVector(1000.0f, -1400.0f, 700.0f), 400.0f, 40.0f, FLinearColor(0.52f, 0.60f, 0.70f), FName(TEXT("ramp")) });
		L.Ramps.Add({ FVector(-2400.0f, -3100.0f, 0.0f), FVector(-3200.0f, -3100.0f, 350.0f), 500.0f, 40.0f, FLinearColor(0.52f, 0.60f, 0.70f), FName(TEXT("ramp")) });
		L.Ramps.Add({ FVector(2400.0f, 3100.0f, 0.0f), FVector(3200.0f, 3100.0f, 350.0f), 500.0f, 40.0f, FLinearColor(0.52f, 0.60f, 0.70f), FName(TEXT("ramp")) });
		L.Ramps.Add({ FVector(-5150.0f, -3100.0f, 350.0f), FVector(-5800.0f, -3100.0f, 700.0f), 500.0f, 40.0f, FLinearColor(0.52f, 0.60f, 0.70f), FName(TEXT("ramp")) });
		L.Ramps.Add({ FVector(5150.0f, 3100.0f, 350.0f), FVector(5800.0f, 3100.0f, 700.0f), 500.0f, 40.0f, FLinearColor(0.52f, 0.60f, 0.70f), FName(TEXT("ramp")) });
return; }
if (m=="Creekbed") {
		L.DisplayName = TEXT("Creekbed");
		L.HalfExtent = FVector2D(6000.0f, 4000.0f);
		L.FloorZ = 0.0f;
		L.MaxZ = 1300.0f;
		L.Blocks.Add({ FVector(-6100.0f, -4100.0f, -100.0f), FVector(6100.0f, 4100.0f, 0.0f), FLinearColor(0.20f, 0.21f, 0.23f), FName(TEXT("floor")) });
		L.Blocks.Add({ FVector(-6100.0f, 4000.0f, 0.0f), FVector(6100.0f, 4100.0f, 1500.0f), FLinearColor(0.16f, 0.17f, 0.19f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(-6100.0f, -4100.0f, 0.0f), FVector(6100.0f, -4000.0f, 1500.0f), FLinearColor(0.16f, 0.17f, 0.19f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(6000.0f, -4000.0f, 0.0f), FVector(6100.0f, 4000.0f, 1500.0f), FLinearColor(0.16f, 0.17f, 0.19f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(-6100.0f, -4000.0f, 0.0f), FVector(-6000.0f, 4000.0f, 1500.0f), FLinearColor(0.16f, 0.17f, 0.19f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(-6000.0f, -2700.0f, 0.0f), FVector(-1300.0f, 2600.0f, 300.0f), FLinearColor(0.30f, 0.36f, 0.20f), FName(TEXT("sand")) });
		L.Blocks.Add({ FVector(1300.0f, -2700.0f, 0.0f), FVector(6000.0f, 2600.0f, 300.0f), FLinearColor(0.30f, 0.36f, 0.20f), FName(TEXT("sand")) });
		L.Blocks.Add({ FVector(-6000.0f, 2600.0f, 0.0f), FVector(-4400.0f, 4000.0f, 300.0f), FLinearColor(0.30f, 0.36f, 0.20f), FName(TEXT("sand")) });
		L.Blocks.Add({ FVector(4400.0f, 2600.0f, 0.0f), FVector(6000.0f, 4000.0f, 300.0f), FLinearColor(0.30f, 0.36f, 0.20f), FName(TEXT("sand")) });
		L.Blocks.Add({ FVector(-4400.0f, 2600.0f, 0.0f), FVector(-600.0f, 4000.0f, 650.0f), FLinearColor(0.58f, 0.47f, 0.34f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(600.0f, 2600.0f, 0.0f), FVector(4400.0f, 4000.0f, 650.0f), FLinearColor(0.58f, 0.47f, 0.34f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(-600.0f, 2900.0f, 530.0f), FVector(600.0f, 3700.0f, 650.0f), FLinearColor(0.58f, 0.47f, 0.34f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(-6000.0f, -4000.0f, 0.0f), FVector(-600.0f, -2700.0f, 300.0f), FLinearColor(0.30f, 0.36f, 0.20f), FName(TEXT("sand")) });
		L.Blocks.Add({ FVector(600.0f, -4000.0f, 0.0f), FVector(6000.0f, -2700.0f, 300.0f), FLinearColor(0.30f, 0.36f, 0.20f), FName(TEXT("sand")) });
		L.Blocks.Add({ FVector(-600.0f, -4000.0f, 0.0f), FVector(600.0f, -2700.0f, 300.0f), FLinearColor(0.30f, 0.36f, 0.20f), FName(TEXT("sand")) });
		L.Blocks.Add({ FVector(-4400.0f, -4000.0f, 700.0f), FVector(0.0f, -2700.0f, 1500.0f), FLinearColor(0.58f, 0.47f, 0.34f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(0.0f, -4000.0f, 700.0f), FVector(4400.0f, -2700.0f, 1500.0f), FLinearColor(0.58f, 0.47f, 0.34f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(-4400.0f, -2900.0f, 300.0f), FVector(-3700.0f, -2700.0f, 700.0f), FLinearColor(0.58f, 0.47f, 0.34f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(3700.0f, -2900.0f, 300.0f), FVector(4400.0f, -2700.0f, 700.0f), FLinearColor(0.58f, 0.47f, 0.34f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(-3100.0f, -2900.0f, 300.0f), FVector(-2200.0f, -2700.0f, 700.0f), FLinearColor(0.58f, 0.47f, 0.34f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(2200.0f, -2900.0f, 300.0f), FVector(3100.0f, -2700.0f, 700.0f), FLinearColor(0.58f, 0.47f, 0.34f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(-1600.0f, -2900.0f, 300.0f), FVector(-500.0f, -2700.0f, 700.0f), FLinearColor(0.58f, 0.47f, 0.34f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(500.0f, -2900.0f, 300.0f), FVector(1600.0f, -2700.0f, 700.0f), FLinearColor(0.58f, 0.47f, 0.34f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(-3000.0f, -3600.0f, 300.0f), FVector(-2700.0f, -3300.0f, 700.0f), FLinearColor(0.58f, 0.47f, 0.34f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(2700.0f, -3600.0f, 300.0f), FVector(3000.0f, -3300.0f, 700.0f), FLinearColor(0.58f, 0.47f, 0.34f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(-1500.0f, -3500.0f, 300.0f), FVector(-1200.0f, -3200.0f, 700.0f), FLinearColor(0.58f, 0.47f, 0.34f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(1200.0f, -3500.0f, 300.0f), FVector(1500.0f, -3200.0f, 700.0f), FLinearColor(0.58f, 0.47f, 0.34f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(-5750.0f, -1350.0f, 300.0f), FVector(-5550.0f, -1150.0f, 700.0f), FLinearColor(0.44f, 0.40f, 0.40f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(5550.0f, -1350.0f, 300.0f), FVector(5750.0f, -1150.0f, 700.0f), FLinearColor(0.44f, 0.40f, 0.40f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(-5750.0f, 1150.0f, 300.0f), FVector(-5550.0f, 1350.0f, 700.0f), FLinearColor(0.44f, 0.40f, 0.40f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(5550.0f, 1150.0f, 300.0f), FVector(5750.0f, 1350.0f, 700.0f), FLinearColor(0.44f, 0.40f, 0.40f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(-4450.0f, -1350.0f, 300.0f), FVector(-4250.0f, -1150.0f, 700.0f), FLinearColor(0.44f, 0.40f, 0.40f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(4250.0f, -1350.0f, 300.0f), FVector(4450.0f, -1150.0f, 700.0f), FLinearColor(0.44f, 0.40f, 0.40f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(-4450.0f, 1150.0f, 300.0f), FVector(-4250.0f, 1350.0f, 700.0f), FLinearColor(0.44f, 0.40f, 0.40f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(4250.0f, 1150.0f, 300.0f), FVector(4450.0f, 1350.0f, 700.0f), FLinearColor(0.44f, 0.40f, 0.40f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(-5750.0f, -100.0f, 300.0f), FVector(-5550.0f, 100.0f, 700.0f), FLinearColor(0.44f, 0.40f, 0.40f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(5550.0f, -100.0f, 300.0f), FVector(5750.0f, 100.0f, 700.0f), FLinearColor(0.44f, 0.40f, 0.40f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(-4850.0f, -1250.0f, 300.0f), FVector(-4650.0f, -1050.0f, 700.0f), FLinearColor(0.44f, 0.40f, 0.40f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(4650.0f, -1250.0f, 300.0f), FVector(4850.0f, -1050.0f, 700.0f), FLinearColor(0.44f, 0.40f, 0.40f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(-4850.0f, 1050.0f, 300.0f), FVector(-4650.0f, 1250.0f, 700.0f), FLinearColor(0.44f, 0.40f, 0.40f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(4650.0f, 1050.0f, 300.0f), FVector(4850.0f, 1250.0f, 700.0f), FLinearColor(0.44f, 0.40f, 0.40f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(-5750.0f, -1500.0f, 700.0f), FVector(-4250.0f, -250.0f, 740.0f), FLinearColor(0.44f, 0.40f, 0.40f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(4250.0f, -1500.0f, 700.0f), FVector(5750.0f, -250.0f, 740.0f), FLinearColor(0.44f, 0.40f, 0.40f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(-5750.0f, 250.0f, 700.0f), FVector(-4250.0f, 1500.0f, 740.0f), FLinearColor(0.44f, 0.40f, 0.40f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(4250.0f, 250.0f, 700.0f), FVector(5750.0f, 1500.0f, 740.0f), FLinearColor(0.44f, 0.40f, 0.40f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(-5750.0f, -250.0f, 700.0f), FVector(-5250.0f, 250.0f, 740.0f), FLinearColor(0.44f, 0.40f, 0.40f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(5250.0f, -250.0f, 700.0f), FVector(5750.0f, 250.0f, 740.0f), FLinearColor(0.44f, 0.40f, 0.40f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(-4750.0f, -250.0f, 700.0f), FVector(-4250.0f, 250.0f, 740.0f), FLinearColor(0.44f, 0.40f, 0.40f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(4250.0f, -250.0f, 700.0f), FVector(4750.0f, 250.0f, 740.0f), FLinearColor(0.44f, 0.40f, 0.40f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(-4400.0f, -900.0f, 300.0f), FVector(-4300.0f, -350.0f, 410.0f), FLinearColor(0.44f, 0.40f, 0.40f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(4300.0f, -900.0f, 300.0f), FVector(4400.0f, -350.0f, 410.0f), FLinearColor(0.44f, 0.40f, 0.40f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(-4400.0f, 350.0f, 300.0f), FVector(-4300.0f, 900.0f, 410.0f), FLinearColor(0.44f, 0.40f, 0.40f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(4300.0f, 350.0f, 300.0f), FVector(4400.0f, 900.0f, 410.0f), FLinearColor(0.44f, 0.40f, 0.40f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(-5700.0f, -800.0f, 300.0f), FVector(-5600.0f, -400.0f, 410.0f), FLinearColor(0.44f, 0.40f, 0.40f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(5600.0f, -800.0f, 300.0f), FVector(5700.0f, -400.0f, 410.0f), FLinearColor(0.44f, 0.40f, 0.40f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(-5700.0f, 400.0f, 300.0f), FVector(-5600.0f, 800.0f, 410.0f), FLinearColor(0.44f, 0.40f, 0.40f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(5600.0f, 400.0f, 300.0f), FVector(5700.0f, 800.0f, 410.0f), FLinearColor(0.44f, 0.40f, 0.40f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(-5550.0f, -1150.0f, 300.0f), FVector(-5150.0f, -1050.0f, 410.0f), FLinearColor(0.44f, 0.40f, 0.40f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(5150.0f, -1150.0f, 300.0f), FVector(5550.0f, -1050.0f, 410.0f), FLinearColor(0.44f, 0.40f, 0.40f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(-5550.0f, 1050.0f, 300.0f), FVector(-5150.0f, 1150.0f, 410.0f), FLinearColor(0.44f, 0.40f, 0.40f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(5150.0f, 1050.0f, 300.0f), FVector(5550.0f, 1150.0f, 410.0f), FLinearColor(0.44f, 0.40f, 0.40f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(-4250.0f, -150.0f, 300.0f), FVector(-4000.0f, 150.0f, 510.0f), FLinearColor(0.58f, 0.47f, 0.34f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(4000.0f, -150.0f, 300.0f), FVector(4250.0f, 150.0f, 510.0f), FLinearColor(0.58f, 0.47f, 0.34f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(-430.0f, 2250.0f, 0.0f), FVector(-180.0f, 2500.0f, 250.0f), FLinearColor(0.58f, 0.47f, 0.34f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(180.0f, 2250.0f, 0.0f), FVector(430.0f, 2500.0f, 250.0f), FLinearColor(0.58f, 0.47f, 0.34f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(-480.0f, 2620.0f, 0.0f), FVector(-230.0f, 2840.0f, 470.0f), FLinearColor(0.58f, 0.47f, 0.34f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(230.0f, 2620.0f, 0.0f), FVector(480.0f, 2840.0f, 470.0f), FLinearColor(0.58f, 0.47f, 0.34f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(-500.0f, -500.0f, 0.0f), FVector(500.0f, 500.0f, 200.0f), FLinearColor(0.58f, 0.47f, 0.34f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(-2700.0f, -700.0f, 300.0f), FVector(-2300.0f, -300.0f, 1300.0f), FLinearColor(0.58f, 0.47f, 0.34f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(2300.0f, -700.0f, 300.0f), FVector(2700.0f, -300.0f, 1300.0f), FLinearColor(0.58f, 0.47f, 0.34f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(-3100.0f, 1000.0f, 300.0f), FVector(-2700.0f, 1400.0f, 1300.0f), FLinearColor(0.58f, 0.47f, 0.34f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(2700.0f, 1000.0f, 300.0f), FVector(3100.0f, 1400.0f, 1300.0f), FLinearColor(0.58f, 0.47f, 0.34f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(-3700.0f, 300.0f, 300.0f), FVector(-3400.0f, 600.0f, 440.0f), FLinearColor(0.58f, 0.47f, 0.34f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(3400.0f, 300.0f, 300.0f), FVector(3700.0f, 600.0f, 440.0f), FLinearColor(0.58f, 0.47f, 0.34f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(-2000.0f, -1800.0f, 300.0f), FVector(-1700.0f, -1500.0f, 440.0f), FLinearColor(0.58f, 0.47f, 0.34f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(1700.0f, -1800.0f, 300.0f), FVector(2000.0f, -1500.0f, 440.0f), FLinearColor(0.58f, 0.47f, 0.34f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(-2000.0f, 1000.0f, 300.0f), FVector(-1700.0f, 1300.0f, 440.0f), FLinearColor(0.58f, 0.47f, 0.34f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(1700.0f, 1000.0f, 300.0f), FVector(2000.0f, 1300.0f, 440.0f), FLinearColor(0.58f, 0.47f, 0.34f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(-3600.0f, -1900.0f, 300.0f), FVector(-3300.0f, -1600.0f, 700.0f), FLinearColor(0.58f, 0.47f, 0.34f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(3300.0f, -1900.0f, 300.0f), FVector(3600.0f, -1600.0f, 700.0f), FLinearColor(0.58f, 0.47f, 0.34f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(-500.0f, 1300.0f, 0.0f), FVector(-250.0f, 1600.0f, 140.0f), FLinearColor(0.58f, 0.47f, 0.34f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(250.0f, 1300.0f, 0.0f), FVector(500.0f, 1600.0f, 140.0f), FLinearColor(0.58f, 0.47f, 0.34f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(-700.0f, -1500.0f, 0.0f), FVector(-450.0f, -1200.0f, 450.0f), FLinearColor(0.58f, 0.47f, 0.34f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(450.0f, -1500.0f, 0.0f), FVector(700.0f, -1200.0f, 450.0f), FLinearColor(0.58f, 0.47f, 0.34f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(-2300.0f, 300.0f, 300.0f), FVector(-2000.0f, 600.0f, 440.0f), FLinearColor(0.58f, 0.47f, 0.34f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(2000.0f, 300.0f, 300.0f), FVector(2300.0f, 600.0f, 440.0f), FLinearColor(0.58f, 0.47f, 0.34f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(-3300.0f, -1000.0f, 300.0f), FVector(-3000.0f, -700.0f, 440.0f), FLinearColor(0.58f, 0.47f, 0.34f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(3000.0f, -1000.0f, 300.0f), FVector(3300.0f, -700.0f, 440.0f), FLinearColor(0.58f, 0.47f, 0.34f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(-2500.0f, -2400.0f, 300.0f), FVector(-2200.0f, -2100.0f, 440.0f), FLinearColor(0.58f, 0.47f, 0.34f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(2200.0f, -2400.0f, 300.0f), FVector(2500.0f, -2100.0f, 440.0f), FLinearColor(0.58f, 0.47f, 0.34f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(-2500.0f, 2000.0f, 300.0f), FVector(-2200.0f, 2300.0f, 700.0f), FLinearColor(0.58f, 0.47f, 0.34f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(2200.0f, 2000.0f, 300.0f), FVector(2500.0f, 2300.0f, 700.0f), FLinearColor(0.58f, 0.47f, 0.34f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(-1700.0f, -600.0f, 300.0f), FVector(-1450.0f, -300.0f, 440.0f), FLinearColor(0.58f, 0.47f, 0.34f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(1450.0f, -600.0f, 300.0f), FVector(1700.0f, -300.0f, 440.0f), FLinearColor(0.58f, 0.47f, 0.34f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(-1700.0f, 1900.0f, 300.0f), FVector(-1450.0f, 2200.0f, 440.0f), FLinearColor(0.58f, 0.47f, 0.34f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(1450.0f, 1900.0f, 300.0f), FVector(1700.0f, 2200.0f, 440.0f), FLinearColor(0.58f, 0.47f, 0.34f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(-3700.0f, 3500.0f, 650.0f), FVector(-3400.0f, 3700.0f, 780.0f), FLinearColor(0.58f, 0.47f, 0.34f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(3400.0f, 3500.0f, 650.0f), FVector(3700.0f, 3700.0f, 780.0f), FLinearColor(0.58f, 0.47f, 0.34f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(-1500.0f, 2900.0f, 650.0f), FVector(-1300.0f, 3200.0f, 780.0f), FLinearColor(0.58f, 0.47f, 0.34f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(1300.0f, 2900.0f, 650.0f), FVector(1500.0f, 3200.0f, 780.0f), FLinearColor(0.58f, 0.47f, 0.34f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(-2600.0f, 3200.0f, 650.0f), FVector(-2300.0f, 3500.0f, 780.0f), FLinearColor(0.58f, 0.47f, 0.34f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(2300.0f, 3200.0f, 650.0f), FVector(2600.0f, 3500.0f, 780.0f), FLinearColor(0.58f, 0.47f, 0.34f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(-3700.0f, -3300.0f, 300.0f), FVector(-3400.0f, -3100.0f, 430.0f), FLinearColor(0.58f, 0.47f, 0.34f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(3400.0f, -3300.0f, 300.0f), FVector(3700.0f, -3100.0f, 430.0f), FLinearColor(0.58f, 0.47f, 0.34f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(-4900.0f, 1700.0f, 300.0f), FVector(-4600.0f, 2000.0f, 440.0f), FLinearColor(0.58f, 0.47f, 0.34f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(4600.0f, 1700.0f, 300.0f), FVector(4900.0f, 2000.0f, 440.0f), FLinearColor(0.58f, 0.47f, 0.34f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(-4900.0f, -2000.0f, 300.0f), FVector(-4600.0f, -1700.0f, 440.0f), FLinearColor(0.58f, 0.47f, 0.34f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(4600.0f, -2000.0f, 300.0f), FVector(4900.0f, -1700.0f, 440.0f), FLinearColor(0.58f, 0.47f, 0.34f), FName(TEXT("rock")) });
		L.Ramps.Add({ FVector(-1300.0f, -50.0f, 300.0f), FVector(-700.0f, -50.0f, 0.0f), 5300.0f, 40.0f, FLinearColor(0.30f, 0.36f, 0.20f), FName(TEXT("sand")) });
		L.Ramps.Add({ FVector(1300.0f, -50.0f, 300.0f), FVector(700.0f, -50.0f, 0.0f), 5300.0f, 40.0f, FLinearColor(0.30f, 0.36f, 0.20f), FName(TEXT("sand")) });
		L.Ramps.Add({ FVector(-3600.0f, 1600.0f, 300.0f), FVector(-3600.0f, 2600.0f, 650.0f), 400.0f, 40.0f, FLinearColor(0.58f, 0.47f, 0.34f), FName(TEXT("rock")) });
		L.Ramps.Add({ FVector(3600.0f, 1600.0f, 300.0f), FVector(3600.0f, 2600.0f, 650.0f), 400.0f, 40.0f, FLinearColor(0.58f, 0.47f, 0.34f), FName(TEXT("rock")) });
		L.Ramps.Add({ FVector(-5400.0f, 3300.0f, 300.0f), FVector(-4400.0f, 3300.0f, 650.0f), 400.0f, 40.0f, FLinearColor(0.58f, 0.47f, 0.34f), FName(TEXT("rock")) });
		L.Ramps.Add({ FVector(5400.0f, 3300.0f, 300.0f), FVector(4400.0f, 3300.0f, 650.0f), 400.0f, 40.0f, FLinearColor(0.58f, 0.47f, 0.34f), FName(TEXT("rock")) });
		L.Ramps.Add({ FVector(0.0f, -1900.0f, 0.0f), FVector(0.0f, -2700.0f, 300.0f), 800.0f, 40.0f, FLinearColor(0.30f, 0.36f, 0.20f), FName(TEXT("sand")) });
		L.Ramps.Add({ FVector(-3500.0f, 1250.0f, 300.0f), FVector(-4250.0f, 1250.0f, 740.0f), 400.0f, 40.0f, FLinearColor(0.66f, 0.60f, 0.50f), FName(TEXT("ramp")) });
		L.Ramps.Add({ FVector(3500.0f, 1250.0f, 300.0f), FVector(4250.0f, 1250.0f, 740.0f), 400.0f, 40.0f, FLinearColor(0.66f, 0.60f, 0.50f), FName(TEXT("ramp")) });
		L.Ramps.Add({ FVector(-3500.0f, -1250.0f, 300.0f), FVector(-4250.0f, -1250.0f, 740.0f), 400.0f, 40.0f, FLinearColor(0.66f, 0.60f, 0.50f), FName(TEXT("ramp")) });
		L.Ramps.Add({ FVector(3500.0f, -1250.0f, 300.0f), FVector(4250.0f, -1250.0f, 740.0f), 400.0f, 40.0f, FLinearColor(0.66f, 0.60f, 0.50f), FName(TEXT("ramp")) });
		L.Ramps.Add({ FVector(0.0f, 1000.0f, 0.0f), FVector(0.0f, 500.0f, 200.0f), 400.0f, 40.0f, FLinearColor(0.58f, 0.47f, 0.34f), FName(TEXT("rock")) });
		L.Ramps.Add({ FVector(0.0f, -1000.0f, 0.0f), FVector(0.0f, -500.0f, 200.0f), 400.0f, 40.0f, FLinearColor(0.58f, 0.47f, 0.34f), FName(TEXT("rock")) });
return; }
if (m=="Crucible") {
		L.DisplayName = TEXT("Crucible");
		L.HalfExtent = FVector2D(3500.0f, 2500.0f);
		L.FloorZ = 0.0f;
		L.MaxZ = 1600.0f;
		L.Blocks.Add({ FVector(-3600.0f, -2600.0f, -100.0f), FVector(3600.0f, 2600.0f, 0.0f), FLinearColor(0.20f, 0.21f, 0.23f), FName(TEXT("floor")) });
		L.Blocks.Add({ FVector(-3600.0f, 2500.0f, 0.0f), FVector(3600.0f, 2600.0f, 900.0f), FLinearColor(0.16f, 0.17f, 0.19f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(-3600.0f, -2600.0f, 0.0f), FVector(3600.0f, -2500.0f, 900.0f), FLinearColor(0.16f, 0.17f, 0.19f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(3500.0f, -2500.0f, 0.0f), FVector(3600.0f, 2500.0f, 900.0f), FLinearColor(0.16f, 0.17f, 0.19f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(-3600.0f, -2500.0f, 0.0f), FVector(-3500.0f, 2500.0f, 900.0f), FLinearColor(0.16f, 0.17f, 0.19f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(-3500.0f, -700.0f, 0.0f), FVector(-2500.0f, 700.0f, 300.0f), FLinearColor(0.55f, 0.16f, 0.13f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(2500.0f, -700.0f, 0.0f), FVector(3500.0f, 700.0f, 300.0f), FLinearColor(0.13f, 0.24f, 0.55f), FName(TEXT("blue")) });
		L.Blocks.Add({ FVector(-2620.0f, -500.0f, 300.0f), FVector(-2580.0f, 100.0f, 410.0f), FLinearColor(0.55f, 0.16f, 0.13f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(2580.0f, -100.0f, 300.0f), FVector(2620.0f, 500.0f, 410.0f), FLinearColor(0.13f, 0.24f, 0.55f), FName(TEXT("blue")) });
		L.Blocks.Add({ FVector(-3500.0f, 1500.0f, 410.0f), FVector(-1600.0f, 2500.0f, 450.0f), FLinearColor(0.36f, 0.40f, 0.30f), FName(TEXT("sky")) });
		L.Blocks.Add({ FVector(1600.0f, -2500.0f, 410.0f), FVector(3500.0f, -1500.0f, 450.0f), FLinearColor(0.36f, 0.40f, 0.30f), FName(TEXT("sky")) });
		L.Blocks.Add({ FVector(1200.0f, -900.0f, 0.0f), FVector(1400.0f, -700.0f, 150.0f), FLinearColor(0.25f, 0.38f, 0.28f), FName(TEXT("cover")) });
		L.Blocks.Add({ FVector(-1400.0f, 700.0f, 0.0f), FVector(-1200.0f, 900.0f, 150.0f), FLinearColor(0.25f, 0.38f, 0.28f), FName(TEXT("cover")) });
		L.Blocks.Add({ FVector(825.0f, 1025.0f, 0.0f), FVector(975.0f, 1175.0f, 150.0f), FLinearColor(0.25f, 0.38f, 0.28f), FName(TEXT("cover")) });
		L.Blocks.Add({ FVector(-975.0f, -1175.0f, 0.0f), FVector(-825.0f, -1025.0f, 150.0f), FLinearColor(0.25f, 0.38f, 0.28f), FName(TEXT("cover")) });
		L.Blocks.Add({ FVector(1940.0f, 940.0f, 0.0f), FVector(2060.0f, 1060.0f, 600.0f), FLinearColor(0.16f, 0.17f, 0.19f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(-2060.0f, -1060.0f, 0.0f), FVector(-1940.0f, -940.0f, 600.0f), FLinearColor(0.16f, 0.17f, 0.19f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(1600.0f, 200.0f, 0.0f), FVector(1700.0f, 300.0f, 400.0f), FLinearColor(0.16f, 0.17f, 0.19f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(-1700.0f, -300.0f, 0.0f), FVector(-1600.0f, -200.0f, 400.0f), FLinearColor(0.16f, 0.17f, 0.19f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(-300.0f, 1120.0f, 0.0f), FVector(300.0f, 1180.0f, 110.0f), FLinearColor(0.25f, 0.38f, 0.28f), FName(TEXT("cover")) });
		L.Blocks.Add({ FVector(-300.0f, -1180.0f, 0.0f), FVector(300.0f, -1120.0f, 110.0f), FLinearColor(0.25f, 0.38f, 0.28f), FName(TEXT("cover")) });
		L.Blocks.Add({ FVector(-300.0f, -300.0f, 0.0f), FVector(300.0f, 300.0f, 350.0f), FLinearColor(0.62f, 0.62f, 0.58f), FName(TEXT("tower")) });
		L.Blocks.Add({ FVector(-300.0f, 0.0f, 350.0f), FVector(0.0f, 300.0f, 500.0f), FLinearColor(0.62f, 0.62f, 0.58f), FName(TEXT("tower")) });
		L.Ramps.Add({ FVector(-2500.0f, 450.0f, 300.0f), FVector(-1800.0f, 450.0f, 0.0f), 300.0f, 40.0f, FLinearColor(0.70f, 0.58f, 0.22f), FName(TEXT("ramp")) });
		L.Ramps.Add({ FVector(2500.0f, -450.0f, 300.0f), FVector(1800.0f, -450.0f, 0.0f), 300.0f, 40.0f, FLinearColor(0.70f, 0.58f, 0.22f), FName(TEXT("ramp")) });
		L.Ramps.Add({ FVector(-3000.0f, 700.0f, 300.0f), FVector(-3000.0f, 1500.0f, 450.0f), 300.0f, 40.0f, FLinearColor(0.70f, 0.58f, 0.22f), FName(TEXT("ramp")) });
		L.Ramps.Add({ FVector(3000.0f, -700.0f, 300.0f), FVector(3000.0f, -1500.0f, 450.0f), 300.0f, 40.0f, FLinearColor(0.70f, 0.58f, 0.22f), FName(TEXT("ramp")) });
		L.Ramps.Add({ FVector(-1600.0f, 1900.0f, 450.0f), FVector(1400.0f, 1900.0f, 0.0f), 400.0f, 40.0f, FLinearColor(0.85f, 0.40f, 0.08f), FName(TEXT("slide")) });
		L.Ramps.Add({ FVector(1600.0f, -1900.0f, 450.0f), FVector(-1400.0f, -1900.0f, 0.0f), 400.0f, 40.0f, FLinearColor(0.85f, 0.40f, 0.08f), FName(TEXT("slide")) });
		L.Ramps.Add({ FVector(300.0f, 175.0f, 350.0f), FVector(1100.0f, 175.0f, 0.0f), 250.0f, 40.0f, FLinearColor(0.70f, 0.58f, 0.22f), FName(TEXT("ramp")) });
		L.Ramps.Add({ FVector(-300.0f, -175.0f, 350.0f), FVector(-1100.0f, -175.0f, 0.0f), 250.0f, 40.0f, FLinearColor(0.70f, 0.58f, 0.22f), FName(TEXT("ramp")) });
		L.Ramps.Add({ FVector(-150.0f, -280.0f, 350.0f), FVector(-150.0f, 0.0f, 500.0f), 200.0f, 30.0f, FLinearColor(0.70f, 0.58f, 0.22f), FName(TEXT("ramp")) });
return; }
if (m=="Bastion") {
		L.DisplayName = TEXT("Bastion");
		L.HalfExtent = FVector2D(6400.0f, 5200.0f);
		L.FloorZ = 0.0f;
		L.MaxZ = 1800.0f;
		L.Blocks.Add({ FVector(-6500.0f, -5300.0f, -100.0f), FVector(6500.0f, 5300.0f, 0.0f), FLinearColor(0.20f, 0.21f, 0.23f), FName(TEXT("floor")) });
		L.Blocks.Add({ FVector(-6500.0f, 5200.0f, 0.0f), FVector(6500.0f, 5300.0f, 1300.0f), FLinearColor(0.16f, 0.17f, 0.19f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(-6500.0f, -5300.0f, 0.0f), FVector(6500.0f, -5200.0f, 1300.0f), FLinearColor(0.16f, 0.17f, 0.19f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(6400.0f, -5200.0f, 0.0f), FVector(6500.0f, 5200.0f, 1300.0f), FLinearColor(0.16f, 0.17f, 0.19f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(-6500.0f, -5200.0f, 0.0f), FVector(-6400.0f, 5200.0f, 1300.0f), FLinearColor(0.16f, 0.17f, 0.19f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(-6400.0f, 2000.0f, 0.0f), FVector(6400.0f, 5200.0f, 300.0f), FLinearColor(0.72f, 0.74f, 0.79f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(-6400.0f, -5200.0f, 0.0f), FVector(6400.0f, -2000.0f, 300.0f), FLinearColor(0.72f, 0.74f, 0.79f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(-6400.0f, -2000.0f, 0.0f), FVector(-2400.0f, 2000.0f, 300.0f), FLinearColor(0.72f, 0.74f, 0.79f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(2400.0f, -2000.0f, 0.0f), FVector(6400.0f, 2000.0f, 300.0f), FLinearColor(0.72f, 0.74f, 0.79f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(-250.0f, -2000.0f, 260.0f), FVector(250.0f, 2000.0f, 300.0f), FLinearColor(0.38f, 0.40f, 0.46f), FName(TEXT("bridge")) });
		L.Blocks.Add({ FVector(-5230.0f, -1200.0f, 300.0f), FVector(-5170.0f, -350.0f, 760.0f), FLinearColor(0.30f, 0.21f, 0.20f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(5170.0f, -1200.0f, 300.0f), FVector(5230.0f, -350.0f, 760.0f), FLinearColor(0.30f, 0.21f, 0.20f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(-5230.0f, -350.0f, 700.0f), FVector(-5170.0f, 350.0f, 760.0f), FLinearColor(0.30f, 0.21f, 0.20f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(5170.0f, -350.0f, 700.0f), FVector(5230.0f, 350.0f, 760.0f), FLinearColor(0.30f, 0.21f, 0.20f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(-5230.0f, 350.0f, 300.0f), FVector(-5170.0f, 1200.0f, 760.0f), FLinearColor(0.30f, 0.21f, 0.20f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(5170.0f, 350.0f, 300.0f), FVector(5230.0f, 1200.0f, 760.0f), FLinearColor(0.30f, 0.21f, 0.20f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(-6400.0f, 1170.0f, 300.0f), FVector(-6000.0f, 1230.0f, 760.0f), FLinearColor(0.30f, 0.21f, 0.20f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(6000.0f, 1170.0f, 300.0f), FVector(6400.0f, 1230.0f, 760.0f), FLinearColor(0.30f, 0.21f, 0.20f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(-6000.0f, 1170.0f, 700.0f), FVector(-5600.0f, 1230.0f, 760.0f), FLinearColor(0.30f, 0.21f, 0.20f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(5600.0f, 1170.0f, 700.0f), FVector(6000.0f, 1230.0f, 760.0f), FLinearColor(0.30f, 0.21f, 0.20f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(-5600.0f, 1170.0f, 300.0f), FVector(-5170.0f, 1230.0f, 760.0f), FLinearColor(0.30f, 0.21f, 0.20f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(5170.0f, 1170.0f, 300.0f), FVector(5600.0f, 1230.0f, 760.0f), FLinearColor(0.30f, 0.21f, 0.20f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(-6400.0f, -1230.0f, 300.0f), FVector(-6000.0f, -1170.0f, 760.0f), FLinearColor(0.30f, 0.21f, 0.20f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(6000.0f, -1230.0f, 300.0f), FVector(6400.0f, -1170.0f, 760.0f), FLinearColor(0.30f, 0.21f, 0.20f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(-6000.0f, -1230.0f, 700.0f), FVector(-5600.0f, -1170.0f, 760.0f), FLinearColor(0.30f, 0.21f, 0.20f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(5600.0f, -1230.0f, 700.0f), FVector(6000.0f, -1170.0f, 760.0f), FLinearColor(0.30f, 0.21f, 0.20f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(-5600.0f, -1230.0f, 300.0f), FVector(-5170.0f, -1170.0f, 760.0f), FLinearColor(0.30f, 0.21f, 0.20f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(5170.0f, -1230.0f, 300.0f), FVector(5600.0f, -1170.0f, 760.0f), FLinearColor(0.30f, 0.21f, 0.20f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(-6400.0f, -1230.0f, 760.0f), FVector(-5170.0f, 1230.0f, 800.0f), FLinearColor(0.72f, 0.74f, 0.79f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(5170.0f, -1230.0f, 760.0f), FVector(6400.0f, 1230.0f, 800.0f), FLinearColor(0.72f, 0.74f, 0.79f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(-4200.0f, -2000.0f, 300.0f), FVector(-3800.0f, -1550.0f, 800.0f), FLinearColor(0.30f, 0.21f, 0.20f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(3800.0f, -2000.0f, 300.0f), FVector(4200.0f, -1550.0f, 800.0f), FLinearColor(0.30f, 0.21f, 0.20f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(-4200.0f, -1550.0f, 700.0f), FVector(-3800.0f, -1050.0f, 800.0f), FLinearColor(0.30f, 0.21f, 0.20f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(3800.0f, -1550.0f, 700.0f), FVector(4200.0f, -1050.0f, 800.0f), FLinearColor(0.30f, 0.21f, 0.20f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(-4200.0f, -1050.0f, 300.0f), FVector(-3800.0f, -400.0f, 800.0f), FLinearColor(0.30f, 0.21f, 0.20f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(3800.0f, -1050.0f, 300.0f), FVector(4200.0f, -400.0f, 800.0f), FLinearColor(0.30f, 0.21f, 0.20f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(-4200.0f, -400.0f, 700.0f), FVector(-3800.0f, 400.0f, 800.0f), FLinearColor(0.30f, 0.21f, 0.20f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(3800.0f, -400.0f, 700.0f), FVector(4200.0f, 400.0f, 800.0f), FLinearColor(0.30f, 0.21f, 0.20f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(-4200.0f, 400.0f, 300.0f), FVector(-3800.0f, 1050.0f, 800.0f), FLinearColor(0.30f, 0.21f, 0.20f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(3800.0f, 400.0f, 300.0f), FVector(4200.0f, 1050.0f, 800.0f), FLinearColor(0.30f, 0.21f, 0.20f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(-4200.0f, 1050.0f, 700.0f), FVector(-3800.0f, 1550.0f, 800.0f), FLinearColor(0.30f, 0.21f, 0.20f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(3800.0f, 1050.0f, 700.0f), FVector(4200.0f, 1550.0f, 800.0f), FLinearColor(0.30f, 0.21f, 0.20f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(-4200.0f, 1550.0f, 300.0f), FVector(-3800.0f, 2000.0f, 800.0f), FLinearColor(0.30f, 0.21f, 0.20f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(3800.0f, 1550.0f, 300.0f), FVector(4200.0f, 2000.0f, 800.0f), FLinearColor(0.30f, 0.21f, 0.20f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(-5170.0f, 1200.0f, 760.0f), FVector(-4200.0f, 1700.0f, 800.0f), FLinearColor(0.72f, 0.74f, 0.79f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(4200.0f, 1200.0f, 760.0f), FVector(5170.0f, 1700.0f, 800.0f), FLinearColor(0.72f, 0.74f, 0.79f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(-5170.0f, -1700.0f, 760.0f), FVector(-4200.0f, -1200.0f, 800.0f), FLinearColor(0.72f, 0.74f, 0.79f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(4200.0f, -1700.0f, 760.0f), FVector(5170.0f, -1200.0f, 800.0f), FLinearColor(0.72f, 0.74f, 0.79f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(-3840.0f, -300.0f, 800.0f), FVector(-3800.0f, 300.0f, 910.0f), FLinearColor(0.72f, 0.74f, 0.79f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(3800.0f, -300.0f, 800.0f), FVector(3840.0f, 300.0f, 910.0f), FLinearColor(0.72f, 0.74f, 0.79f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(-2900.0f, 1700.0f, 300.0f), FVector(-2400.0f, 2300.0f, 1100.0f), FLinearColor(0.24f, 0.24f, 0.28f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(2400.0f, 1700.0f, 300.0f), FVector(2900.0f, 2300.0f, 1100.0f), FLinearColor(0.24f, 0.24f, 0.28f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(-2900.0f, -2300.0f, 300.0f), FVector(-2400.0f, -1700.0f, 1100.0f), FLinearColor(0.24f, 0.24f, 0.28f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(2400.0f, -2300.0f, 300.0f), FVector(2900.0f, -1700.0f, 1100.0f), FLinearColor(0.24f, 0.24f, 0.28f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(-3600.0f, 2900.0f, 300.0f), FVector(-2700.0f, 3900.0f, 650.0f), FLinearColor(0.24f, 0.24f, 0.28f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(2700.0f, 2900.0f, 300.0f), FVector(3600.0f, 3900.0f, 650.0f), FLinearColor(0.24f, 0.24f, 0.28f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(-700.0f, 3600.0f, 300.0f), FVector(700.0f, 4800.0f, 1000.0f), FLinearColor(0.44f, 0.46f, 0.52f), FName(TEXT("tower")) });
		L.Blocks.Add({ FVector(-5300.0f, 3300.0f, 300.0f), FVector(-4800.0f, 3800.0f, 1300.0f), FLinearColor(0.24f, 0.24f, 0.28f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(4800.0f, 3300.0f, 300.0f), FVector(5300.0f, 3800.0f, 1300.0f), FLinearColor(0.24f, 0.24f, 0.28f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(-2200.0f, 4400.0f, 300.0f), FVector(-1700.0f, 4900.0f, 1300.0f), FLinearColor(0.24f, 0.24f, 0.28f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(1700.0f, 4400.0f, 300.0f), FVector(2200.0f, 4900.0f, 1300.0f), FLinearColor(0.24f, 0.24f, 0.28f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(-4400.0f, -3200.0f, 300.0f), FVector(-2600.0f, -2800.0f, 650.0f), FLinearColor(0.72f, 0.74f, 0.79f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(2600.0f, -3200.0f, 300.0f), FVector(4400.0f, -2800.0f, 650.0f), FLinearColor(0.72f, 0.74f, 0.79f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(-4800.0f, -3830.0f, 300.0f), FVector(-4300.0f, -3770.0f, 700.0f), FLinearColor(0.72f, 0.74f, 0.79f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(4300.0f, -3830.0f, 300.0f), FVector(4800.0f, -3770.0f, 700.0f), FLinearColor(0.72f, 0.74f, 0.79f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(-3900.0f, -3830.0f, 300.0f), FVector(-3400.0f, -3770.0f, 700.0f), FLinearColor(0.72f, 0.74f, 0.79f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(3400.0f, -3830.0f, 300.0f), FVector(3900.0f, -3770.0f, 700.0f), FLinearColor(0.72f, 0.74f, 0.79f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(-4800.0f, -4930.0f, 300.0f), FVector(-3400.0f, -4870.0f, 700.0f), FLinearColor(0.72f, 0.74f, 0.79f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(3400.0f, -4930.0f, 300.0f), FVector(4800.0f, -4870.0f, 700.0f), FLinearColor(0.72f, 0.74f, 0.79f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(-4830.0f, -4900.0f, 300.0f), FVector(-4770.0f, -4600.0f, 700.0f), FLinearColor(0.72f, 0.74f, 0.79f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(4770.0f, -4900.0f, 300.0f), FVector(4830.0f, -4600.0f, 700.0f), FLinearColor(0.72f, 0.74f, 0.79f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(-4830.0f, -4100.0f, 300.0f), FVector(-4770.0f, -3800.0f, 700.0f), FLinearColor(0.72f, 0.74f, 0.79f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(4770.0f, -4100.0f, 300.0f), FVector(4830.0f, -3800.0f, 700.0f), FLinearColor(0.72f, 0.74f, 0.79f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(-3430.0f, -4900.0f, 300.0f), FVector(-3370.0f, -4600.0f, 700.0f), FLinearColor(0.72f, 0.74f, 0.79f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(3370.0f, -4900.0f, 300.0f), FVector(3430.0f, -4600.0f, 700.0f), FLinearColor(0.72f, 0.74f, 0.79f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(-3430.0f, -4100.0f, 300.0f), FVector(-3370.0f, -3800.0f, 700.0f), FLinearColor(0.72f, 0.74f, 0.79f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(3370.0f, -4100.0f, 300.0f), FVector(3430.0f, -3800.0f, 700.0f), FLinearColor(0.72f, 0.74f, 0.79f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(-1600.0f, -3430.0f, 300.0f), FVector(-1100.0f, -3370.0f, 860.0f), FLinearColor(0.16f, 0.17f, 0.19f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(-1100.0f, -3430.0f, 700.0f), FVector(-600.0f, -3370.0f, 860.0f), FLinearColor(0.16f, 0.17f, 0.19f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(-600.0f, -3430.0f, 300.0f), FVector(600.0f, -3370.0f, 860.0f), FLinearColor(0.16f, 0.17f, 0.19f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(600.0f, -3430.0f, 700.0f), FVector(1100.0f, -3370.0f, 860.0f), FLinearColor(0.16f, 0.17f, 0.19f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(1100.0f, -3430.0f, 300.0f), FVector(1600.0f, -3370.0f, 860.0f), FLinearColor(0.16f, 0.17f, 0.19f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(-1600.0f, -4830.0f, 300.0f), FVector(-300.0f, -4770.0f, 860.0f), FLinearColor(0.16f, 0.17f, 0.19f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(-300.0f, -4830.0f, 700.0f), FVector(300.0f, -4770.0f, 860.0f), FLinearColor(0.16f, 0.17f, 0.19f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(300.0f, -4830.0f, 300.0f), FVector(1600.0f, -4770.0f, 860.0f), FLinearColor(0.16f, 0.17f, 0.19f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(-1630.0f, -4800.0f, 300.0f), FVector(-1570.0f, -4300.0f, 860.0f), FLinearColor(0.16f, 0.17f, 0.19f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(1570.0f, -4800.0f, 300.0f), FVector(1630.0f, -4300.0f, 860.0f), FLinearColor(0.16f, 0.17f, 0.19f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(-1630.0f, -4300.0f, 700.0f), FVector(-1570.0f, -3800.0f, 860.0f), FLinearColor(0.16f, 0.17f, 0.19f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(1570.0f, -4300.0f, 700.0f), FVector(1630.0f, -3800.0f, 860.0f), FLinearColor(0.16f, 0.17f, 0.19f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(-1630.0f, -3800.0f, 300.0f), FVector(-1570.0f, -3400.0f, 860.0f), FLinearColor(0.16f, 0.17f, 0.19f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(1570.0f, -3800.0f, 300.0f), FVector(1630.0f, -3400.0f, 860.0f), FLinearColor(0.16f, 0.17f, 0.19f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(-1630.0f, -4830.0f, 860.0f), FVector(1630.0f, -3370.0f, 900.0f), FLinearColor(0.72f, 0.74f, 0.79f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(-1000.0f, -4400.0f, 300.0f), FVector(-800.0f, -4200.0f, 860.0f), FLinearColor(0.72f, 0.74f, 0.79f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(800.0f, -4400.0f, 300.0f), FVector(1000.0f, -4200.0f, 860.0f), FLinearColor(0.72f, 0.74f, 0.79f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(-1000.0f, -4000.0f, 300.0f), FVector(-800.0f, -3800.0f, 860.0f), FLinearColor(0.72f, 0.74f, 0.79f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(800.0f, -4000.0f, 300.0f), FVector(1000.0f, -3800.0f, 860.0f), FLinearColor(0.72f, 0.74f, 0.79f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(-250.0f, 700.0f, 300.0f), FVector(-150.0f, 900.0f, 410.0f), FLinearColor(0.38f, 0.40f, 0.46f), FName(TEXT("bridge")) });
		L.Blocks.Add({ FVector(150.0f, 700.0f, 300.0f), FVector(250.0f, 900.0f, 410.0f), FLinearColor(0.38f, 0.40f, 0.46f), FName(TEXT("bridge")) });
		L.Blocks.Add({ FVector(-250.0f, -900.0f, 300.0f), FVector(-150.0f, -700.0f, 410.0f), FLinearColor(0.38f, 0.40f, 0.46f), FName(TEXT("bridge")) });
		L.Blocks.Add({ FVector(150.0f, -900.0f, 300.0f), FVector(250.0f, -700.0f, 410.0f), FLinearColor(0.38f, 0.40f, 0.46f), FName(TEXT("bridge")) });
		L.Blocks.Add({ FVector(-1500.0f, -500.0f, 0.0f), FVector(-1200.0f, -200.0f, 140.0f), FLinearColor(0.24f, 0.24f, 0.28f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(1200.0f, -500.0f, 0.0f), FVector(1500.0f, -200.0f, 140.0f), FLinearColor(0.24f, 0.24f, 0.28f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(-950.0f, 400.0f, 0.0f), FVector(-550.0f, 800.0f, 1100.0f), FLinearColor(0.24f, 0.24f, 0.28f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(550.0f, 400.0f, 0.0f), FVector(950.0f, 800.0f, 1100.0f), FLinearColor(0.24f, 0.24f, 0.28f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(-950.0f, -900.0f, 0.0f), FVector(-550.0f, -500.0f, 1100.0f), FLinearColor(0.24f, 0.24f, 0.28f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(550.0f, -900.0f, 0.0f), FVector(950.0f, -500.0f, 1100.0f), FLinearColor(0.24f, 0.24f, 0.28f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(-2100.0f, -400.0f, 0.0f), FVector(-1800.0f, 400.0f, 450.0f), FLinearColor(0.24f, 0.24f, 0.28f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(1800.0f, -400.0f, 0.0f), FVector(2100.0f, 400.0f, 450.0f), FLinearColor(0.24f, 0.24f, 0.28f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(-800.0f, -1700.0f, 0.0f), FVector(-500.0f, -1400.0f, 140.0f), FLinearColor(0.24f, 0.24f, 0.28f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(500.0f, -1700.0f, 0.0f), FVector(800.0f, -1400.0f, 140.0f), FLinearColor(0.24f, 0.24f, 0.28f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(-3300.0f, -200.0f, 300.0f), FVector(-3100.0f, 600.0f, 750.0f), FLinearColor(0.72f, 0.74f, 0.79f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(3100.0f, -200.0f, 300.0f), FVector(3300.0f, 600.0f, 750.0f), FLinearColor(0.72f, 0.74f, 0.79f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(-2000.0f, 2700.0f, 300.0f), FVector(-1700.0f, 3000.0f, 430.0f), FLinearColor(0.24f, 0.24f, 0.28f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(1700.0f, 2700.0f, 300.0f), FVector(2000.0f, 3000.0f, 430.0f), FLinearColor(0.24f, 0.24f, 0.28f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(-3000.0f, 4500.0f, 300.0f), FVector(-2700.0f, 4800.0f, 430.0f), FLinearColor(0.24f, 0.24f, 0.28f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(2700.0f, 4500.0f, 300.0f), FVector(3000.0f, 4800.0f, 430.0f), FLinearColor(0.24f, 0.24f, 0.28f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(-5600.0f, 4200.0f, 300.0f), FVector(-5000.0f, 4500.0f, 750.0f), FLinearColor(0.24f, 0.24f, 0.28f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(5000.0f, 4200.0f, 300.0f), FVector(5600.0f, 4500.0f, 750.0f), FLinearColor(0.24f, 0.24f, 0.28f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(-1500.0f, 4900.0f, 300.0f), FVector(-1200.0f, 5200.0f, 430.0f), FLinearColor(0.24f, 0.24f, 0.28f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(1200.0f, 4900.0f, 300.0f), FVector(1500.0f, 5200.0f, 430.0f), FLinearColor(0.24f, 0.24f, 0.28f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(-700.0f, 3600.0f, 1000.0f), FVector(-450.0f, 3700.0f, 1110.0f), FLinearColor(0.72f, 0.74f, 0.79f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(450.0f, 3600.0f, 1000.0f), FVector(700.0f, 3700.0f, 1110.0f), FLinearColor(0.72f, 0.74f, 0.79f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(-3300.0f, 3700.0f, 650.0f), FVector(-3100.0f, 3900.0f, 760.0f), FLinearColor(0.24f, 0.24f, 0.28f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(3100.0f, 3700.0f, 650.0f), FVector(3300.0f, 3900.0f, 760.0f), FLinearColor(0.24f, 0.24f, 0.28f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(-6200.0f, -4600.0f, 300.0f), FVector(-5600.0f, -4300.0f, 750.0f), FLinearColor(0.72f, 0.74f, 0.79f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(5600.0f, -4600.0f, 300.0f), FVector(6200.0f, -4300.0f, 750.0f), FLinearColor(0.72f, 0.74f, 0.79f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(-2300.0f, -4600.0f, 300.0f), FVector(-2000.0f, -4300.0f, 430.0f), FLinearColor(0.72f, 0.74f, 0.79f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(2000.0f, -4600.0f, 300.0f), FVector(2300.0f, -4300.0f, 430.0f), FLinearColor(0.72f, 0.74f, 0.79f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(-3500.0f, -2900.0f, 650.0f), FVector(-3300.0f, -2800.0f, 760.0f), FLinearColor(0.72f, 0.74f, 0.79f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(3300.0f, -2900.0f, 650.0f), FVector(3500.0f, -2800.0f, 760.0f), FLinearColor(0.72f, 0.74f, 0.79f), FName(TEXT("stone")) });
		L.Ramps.Add({ FVector(-2400.0f, 1300.0f, 300.0f), FVector(-1600.0f, 1300.0f, 0.0f), 700.0f, 40.0f, FLinearColor(0.72f, 0.74f, 0.79f), FName(TEXT("stone")) });
		L.Ramps.Add({ FVector(2400.0f, 1300.0f, 300.0f), FVector(1600.0f, 1300.0f, 0.0f), 700.0f, 40.0f, FLinearColor(0.72f, 0.74f, 0.79f), FName(TEXT("stone")) });
		L.Ramps.Add({ FVector(-2400.0f, -1300.0f, 300.0f), FVector(-1600.0f, -1300.0f, 0.0f), 700.0f, 40.0f, FLinearColor(0.72f, 0.74f, 0.79f), FName(TEXT("stone")) });
		L.Ramps.Add({ FVector(2400.0f, -1300.0f, 300.0f), FVector(1600.0f, -1300.0f, 0.0f), 700.0f, 40.0f, FLinearColor(0.72f, 0.74f, 0.79f), FName(TEXT("stone")) });
		L.Ramps.Add({ FVector(-1300.0f, 2000.0f, 300.0f), FVector(-1300.0f, 1300.0f, 0.0f), 600.0f, 40.0f, FLinearColor(0.72f, 0.74f, 0.79f), FName(TEXT("stone")) });
		L.Ramps.Add({ FVector(1300.0f, 2000.0f, 300.0f), FVector(1300.0f, 1300.0f, 0.0f), 600.0f, 40.0f, FLinearColor(0.72f, 0.74f, 0.79f), FName(TEXT("stone")) });
		L.Ramps.Add({ FVector(-1300.0f, -2000.0f, 300.0f), FVector(-1300.0f, -1300.0f, 0.0f), 600.0f, 40.0f, FLinearColor(0.72f, 0.74f, 0.79f), FName(TEXT("stone")) });
		L.Ramps.Add({ FVector(1300.0f, -2000.0f, 300.0f), FVector(1300.0f, -1300.0f, 0.0f), 600.0f, 40.0f, FLinearColor(0.72f, 0.74f, 0.79f), FName(TEXT("stone")) });
		L.Ramps.Add({ FVector(-4450.0f, 350.0f, 300.0f), FVector(-4450.0f, 1300.0f, 800.0f), 400.0f, 40.0f, FLinearColor(0.30f, 0.32f, 0.36f), FName(TEXT("ramp")) });
		L.Ramps.Add({ FVector(4450.0f, 350.0f, 300.0f), FVector(4450.0f, 1300.0f, 800.0f), 400.0f, 40.0f, FLinearColor(0.30f, 0.32f, 0.36f), FName(TEXT("ramp")) });
		L.Ramps.Add({ FVector(-4450.0f, -350.0f, 300.0f), FVector(-4450.0f, -1300.0f, 800.0f), 400.0f, 40.0f, FLinearColor(0.30f, 0.32f, 0.36f), FName(TEXT("ramp")) });
		L.Ramps.Add({ FVector(4450.0f, -350.0f, 300.0f), FVector(4450.0f, -1300.0f, 800.0f), 400.0f, 40.0f, FLinearColor(0.30f, 0.32f, 0.36f), FName(TEXT("ramp")) });
		L.Ramps.Add({ FVector(-4000.0f, 2900.0f, 300.0f), FVector(-4000.0f, 2000.0f, 800.0f), 400.0f, 40.0f, FLinearColor(0.30f, 0.32f, 0.36f), FName(TEXT("ramp")) });
		L.Ramps.Add({ FVector(4000.0f, 2900.0f, 300.0f), FVector(4000.0f, 2000.0f, 800.0f), 400.0f, 40.0f, FLinearColor(0.30f, 0.32f, 0.36f), FName(TEXT("ramp")) });
		L.Ramps.Add({ FVector(-4000.0f, -2900.0f, 300.0f), FVector(-4000.0f, -2000.0f, 800.0f), 400.0f, 40.0f, FLinearColor(0.30f, 0.32f, 0.36f), FName(TEXT("ramp")) });
		L.Ramps.Add({ FVector(4000.0f, -2900.0f, 300.0f), FVector(4000.0f, -2000.0f, 800.0f), 400.0f, 40.0f, FLinearColor(0.30f, 0.32f, 0.36f), FName(TEXT("ramp")) });
		L.Ramps.Add({ FVector(-4650.0f, 3400.0f, 300.0f), FVector(-3600.0f, 3400.0f, 650.0f), 400.0f, 40.0f, FLinearColor(0.24f, 0.24f, 0.28f), FName(TEXT("rock")) });
		L.Ramps.Add({ FVector(4650.0f, 3400.0f, 300.0f), FVector(3600.0f, 3400.0f, 650.0f), 400.0f, 40.0f, FLinearColor(0.24f, 0.24f, 0.28f), FName(TEXT("rock")) });
		L.Ramps.Add({ FVector(-2700.0f, 3700.0f, 650.0f), FVector(-2100.0f, 3700.0f, 300.0f), 300.0f, 40.0f, FLinearColor(0.24f, 0.24f, 0.28f), FName(TEXT("rock")) });
		L.Ramps.Add({ FVector(2700.0f, 3700.0f, 650.0f), FVector(2100.0f, 3700.0f, 300.0f), 300.0f, 40.0f, FLinearColor(0.24f, 0.24f, 0.28f), FName(TEXT("rock")) });
		L.Ramps.Add({ FVector(-2100.0f, 4200.0f, 300.0f), FVector(-700.0f, 4200.0f, 1000.0f), 400.0f, 40.0f, FLinearColor(0.30f, 0.32f, 0.36f), FName(TEXT("ramp")) });
		L.Ramps.Add({ FVector(2100.0f, 4200.0f, 300.0f), FVector(700.0f, 4200.0f, 1000.0f), 400.0f, 40.0f, FLinearColor(0.30f, 0.32f, 0.36f), FName(TEXT("ramp")) });
		L.Ramps.Add({ FVector(-5050.0f, -3000.0f, 300.0f), FVector(-4400.0f, -3000.0f, 650.0f), 400.0f, 40.0f, FLinearColor(0.30f, 0.32f, 0.36f), FName(TEXT("ramp")) });
		L.Ramps.Add({ FVector(5050.0f, -3000.0f, 300.0f), FVector(4400.0f, -3000.0f, 650.0f), 400.0f, 40.0f, FLinearColor(0.30f, 0.32f, 0.36f), FName(TEXT("ramp")) });
		L.Ramps.Add({ FVector(-2600.0f, -3000.0f, 650.0f), FVector(-1950.0f, -3000.0f, 300.0f), 400.0f, 40.0f, FLinearColor(0.30f, 0.32f, 0.36f), FName(TEXT("ramp")) });
		L.Ramps.Add({ FVector(2600.0f, -3000.0f, 650.0f), FVector(1950.0f, -3000.0f, 300.0f), 400.0f, 40.0f, FLinearColor(0.30f, 0.32f, 0.36f), FName(TEXT("ramp")) });
		L.Ramps.Add({ FVector(-2900.0f, -3700.0f, 300.0f), FVector(-1630.0f, -3700.0f, 900.0f), 400.0f, 40.0f, FLinearColor(0.30f, 0.32f, 0.36f), FName(TEXT("ramp")) });
		L.Ramps.Add({ FVector(2900.0f, -3700.0f, 300.0f), FVector(1630.0f, -3700.0f, 900.0f), 400.0f, 40.0f, FLinearColor(0.30f, 0.32f, 0.36f), FName(TEXT("ramp")) });
return; }
if (m=="Sanctum") {
		L.DisplayName = TEXT("Sanctum");
		L.HalfExtent = FVector2D(7600.0f, 5200.0f);
		L.FloorZ = 0.0f;
		L.MaxZ = 1800.0f;
		L.Blocks.Add({ FVector(-7700.0f, -5300.0f, -100.0f), FVector(7700.0f, 5300.0f, 0.0f), FLinearColor(0.20f, 0.21f, 0.23f), FName(TEXT("floor")) });
		L.Blocks.Add({ FVector(-7700.0f, 5200.0f, 0.0f), FVector(7700.0f, 5300.0f, 1200.0f), FLinearColor(0.16f, 0.17f, 0.19f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(-7700.0f, -5300.0f, 0.0f), FVector(7700.0f, -5200.0f, 1200.0f), FLinearColor(0.16f, 0.17f, 0.19f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(7600.0f, -5200.0f, 0.0f), FVector(7700.0f, 5200.0f, 1200.0f), FLinearColor(0.16f, 0.17f, 0.19f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(-7700.0f, -5200.0f, 0.0f), FVector(-7600.0f, 5200.0f, 1200.0f), FLinearColor(0.16f, 0.17f, 0.19f), FName(TEXT("wall")) });
		L.Blocks.Add({ FVector(-7600.0f, -5200.0f, 0.0f), FVector(-2800.0f, 5200.0f, 200.0f), FLinearColor(0.62f, 0.55f, 0.40f), FName(TEXT("sand")) });
		L.Blocks.Add({ FVector(2800.0f, -5200.0f, 0.0f), FVector(7600.0f, 5200.0f, 200.0f), FLinearColor(0.62f, 0.55f, 0.40f), FName(TEXT("sand")) });
		L.Blocks.Add({ FVector(-2800.0f, 2000.0f, 0.0f), FVector(2800.0f, 5200.0f, 200.0f), FLinearColor(0.62f, 0.55f, 0.40f), FName(TEXT("sand")) });
		L.Blocks.Add({ FVector(-2800.0f, -5200.0f, 0.0f), FVector(2800.0f, -2000.0f, 200.0f), FLinearColor(0.62f, 0.55f, 0.40f), FName(TEXT("sand")) });
		L.Blocks.Add({ FVector(-300.0f, -300.0f, 0.0f), FVector(300.0f, 300.0f, 320.0f), FLinearColor(0.50f, 0.46f, 0.40f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(-7600.0f, 1700.0f, 200.0f), FVector(-6700.0f, 1800.0f, 510.0f), FLinearColor(0.55f, 0.16f, 0.13f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(6700.0f, -1800.0f, 200.0f), FVector(7600.0f, -1700.0f, 510.0f), FLinearColor(0.55f, 0.16f, 0.13f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(-6300.0f, 1700.0f, 200.0f), FVector(-5400.0f, 1800.0f, 510.0f), FLinearColor(0.55f, 0.16f, 0.13f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(5400.0f, -1800.0f, 200.0f), FVector(6300.0f, -1700.0f, 510.0f), FLinearColor(0.55f, 0.16f, 0.13f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(-7600.0f, -1800.0f, 200.0f), FVector(-6700.0f, -1700.0f, 510.0f), FLinearColor(0.55f, 0.16f, 0.13f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(6700.0f, 1700.0f, 200.0f), FVector(7600.0f, 1800.0f, 510.0f), FLinearColor(0.55f, 0.16f, 0.13f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(-6300.0f, -1800.0f, 200.0f), FVector(-5400.0f, -1700.0f, 510.0f), FLinearColor(0.55f, 0.16f, 0.13f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(5400.0f, 1700.0f, 200.0f), FVector(6300.0f, 1800.0f, 510.0f), FLinearColor(0.55f, 0.16f, 0.13f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(-5600.0f, 1200.0f, 200.0f), FVector(-5400.0f, 1800.0f, 510.0f), FLinearColor(0.55f, 0.16f, 0.13f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(5400.0f, -1800.0f, 200.0f), FVector(5600.0f, -1200.0f, 510.0f), FLinearColor(0.55f, 0.16f, 0.13f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(-5600.0f, -1800.0f, 200.0f), FVector(-5400.0f, -1200.0f, 510.0f), FLinearColor(0.55f, 0.16f, 0.13f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(5400.0f, 1200.0f, 200.0f), FVector(5600.0f, 1800.0f, 510.0f), FLinearColor(0.55f, 0.16f, 0.13f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(-5600.0f, -400.0f, 200.0f), FVector(-5400.0f, 400.0f, 510.0f), FLinearColor(0.55f, 0.16f, 0.13f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(5400.0f, -400.0f, 200.0f), FVector(5600.0f, 400.0f, 510.0f), FLinearColor(0.55f, 0.16f, 0.13f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(-7600.0f, -1800.0f, 510.0f), FVector(-6600.0f, 1800.0f, 550.0f), FLinearColor(0.50f, 0.46f, 0.40f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(6600.0f, -1800.0f, 510.0f), FVector(7600.0f, 1800.0f, 550.0f), FLinearColor(0.50f, 0.46f, 0.40f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(-6600.0f, 1000.0f, 510.0f), FVector(-5400.0f, 1800.0f, 550.0f), FLinearColor(0.50f, 0.46f, 0.40f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(5400.0f, -1800.0f, 510.0f), FVector(6600.0f, -1000.0f, 550.0f), FLinearColor(0.50f, 0.46f, 0.40f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(-6600.0f, -1800.0f, 510.0f), FVector(-5400.0f, -1000.0f, 550.0f), FLinearColor(0.50f, 0.46f, 0.40f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(5400.0f, 1000.0f, 510.0f), FVector(6600.0f, 1800.0f, 550.0f), FLinearColor(0.50f, 0.46f, 0.40f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(-6000.0f, 1800.0f, 510.0f), FVector(-5400.0f, 2400.0f, 550.0f), FLinearColor(0.50f, 0.46f, 0.40f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(5400.0f, -2400.0f, 510.0f), FVector(6000.0f, -1800.0f, 550.0f), FLinearColor(0.50f, 0.46f, 0.40f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(-6600.0f, 1000.0f, 550.0f), FVector(-5600.0f, 1050.0f, 660.0f), FLinearColor(0.50f, 0.46f, 0.40f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(5600.0f, -1050.0f, 550.0f), FVector(6600.0f, -1000.0f, 660.0f), FLinearColor(0.50f, 0.46f, 0.40f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(-6600.0f, -1050.0f, 550.0f), FVector(-5600.0f, -1000.0f, 660.0f), FLinearColor(0.50f, 0.46f, 0.40f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(5600.0f, 1000.0f, 550.0f), FVector(6600.0f, 1050.0f, 660.0f), FLinearColor(0.50f, 0.46f, 0.40f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(-5440.0f, -1800.0f, 550.0f), FVector(-5400.0f, -1000.0f, 660.0f), FLinearColor(0.50f, 0.46f, 0.40f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(5400.0f, 1000.0f, 550.0f), FVector(5440.0f, 1800.0f, 660.0f), FLinearColor(0.50f, 0.46f, 0.40f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(-5600.0f, 1200.0f, 550.0f), FVector(-5400.0f, 1800.0f, 1500.0f), FLinearColor(0.55f, 0.16f, 0.13f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(5400.0f, -1800.0f, 550.0f), FVector(5600.0f, -1200.0f, 1500.0f), FLinearColor(0.55f, 0.16f, 0.13f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(-5600.0f, -1800.0f, 550.0f), FVector(-5400.0f, -1200.0f, 1500.0f), FLinearColor(0.55f, 0.16f, 0.13f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(5400.0f, 1200.0f, 550.0f), FVector(5600.0f, 1800.0f, 1500.0f), FLinearColor(0.55f, 0.16f, 0.13f), FName(TEXT("red")) });
		L.Blocks.Add({ FVector(-7500.0f, -500.0f, 550.0f), FVector(-7000.0f, 500.0f, 900.0f), FLinearColor(0.62f, 0.62f, 0.58f), FName(TEXT("tower")) });
		L.Blocks.Add({ FVector(7000.0f, -500.0f, 550.0f), FVector(7500.0f, 500.0f, 900.0f), FLinearColor(0.62f, 0.62f, 0.58f), FName(TEXT("tower")) });
		L.Blocks.Add({ FVector(-7000.0f, -500.0f, 550.0f), FVector(-6800.0f, 500.0f, 725.0f), FLinearColor(0.62f, 0.62f, 0.58f), FName(TEXT("tower")) });
		L.Blocks.Add({ FVector(6800.0f, -500.0f, 550.0f), FVector(7000.0f, 500.0f, 725.0f), FLinearColor(0.62f, 0.62f, 0.58f), FName(TEXT("tower")) });
		L.Blocks.Add({ FVector(-4800.0f, 3800.0f, 510.0f), FVector(2000.0f, 4400.0f, 550.0f), FLinearColor(0.40f, 0.42f, 0.46f), FName(TEXT("bridge")) });
		L.Blocks.Add({ FVector(-2000.0f, -4400.0f, 510.0f), FVector(4800.0f, -3800.0f, 550.0f), FLinearColor(0.40f, 0.42f, 0.46f), FName(TEXT("bridge")) });
		L.Blocks.Add({ FVector(-4800.0f, 4360.0f, 550.0f), FVector(2000.0f, 4400.0f, 660.0f), FLinearColor(0.40f, 0.42f, 0.46f), FName(TEXT("bridge")) });
		L.Blocks.Add({ FVector(-2000.0f, -4400.0f, 550.0f), FVector(4800.0f, -4360.0f, 660.0f), FLinearColor(0.40f, 0.42f, 0.46f), FName(TEXT("bridge")) });
		L.Blocks.Add({ FVector(-1900.0f, -3800.0f, 510.0f), FVector(-1300.0f, 3800.0f, 550.0f), FLinearColor(0.40f, 0.42f, 0.46f), FName(TEXT("bridge")) });
		L.Blocks.Add({ FVector(1300.0f, -3800.0f, 510.0f), FVector(1900.0f, 3800.0f, 550.0f), FLinearColor(0.40f, 0.42f, 0.46f), FName(TEXT("bridge")) });
		L.Blocks.Add({ FVector(-1700.0f, -1100.0f, 0.0f), FVector(-1500.0f, -900.0f, 510.0f), FLinearColor(0.12f, 0.12f, 0.14f), FName(TEXT("dark")) });
		L.Blocks.Add({ FVector(1500.0f, 900.0f, 0.0f), FVector(1700.0f, 1100.0f, 510.0f), FLinearColor(0.12f, 0.12f, 0.14f), FName(TEXT("dark")) });
		L.Blocks.Add({ FVector(-1700.0f, 900.0f, 0.0f), FVector(-1500.0f, 1100.0f, 510.0f), FLinearColor(0.12f, 0.12f, 0.14f), FName(TEXT("dark")) });
		L.Blocks.Add({ FVector(1500.0f, -1100.0f, 0.0f), FVector(1700.0f, -900.0f, 510.0f), FLinearColor(0.12f, 0.12f, 0.14f), FName(TEXT("dark")) });
		L.Blocks.Add({ FVector(-800.0f, 2600.0f, 200.0f), FVector(-200.0f, 2700.0f, 510.0f), FLinearColor(0.50f, 0.46f, 0.40f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(200.0f, -2700.0f, 200.0f), FVector(800.0f, -2600.0f, 510.0f), FLinearColor(0.50f, 0.46f, 0.40f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(200.0f, 2600.0f, 200.0f), FVector(800.0f, 2700.0f, 510.0f), FLinearColor(0.50f, 0.46f, 0.40f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(-800.0f, -2700.0f, 200.0f), FVector(-200.0f, -2600.0f, 510.0f), FLinearColor(0.50f, 0.46f, 0.40f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(-800.0f, 3300.0f, 200.0f), FVector(800.0f, 3400.0f, 510.0f), FLinearColor(0.50f, 0.46f, 0.40f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(-800.0f, -3400.0f, 200.0f), FVector(800.0f, -3300.0f, 510.0f), FLinearColor(0.50f, 0.46f, 0.40f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(-800.0f, 2700.0f, 200.0f), FVector(-700.0f, 3300.0f, 510.0f), FLinearColor(0.50f, 0.46f, 0.40f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(700.0f, -3300.0f, 200.0f), FVector(800.0f, -2700.0f, 510.0f), FLinearColor(0.50f, 0.46f, 0.40f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(700.0f, 2700.0f, 200.0f), FVector(800.0f, 3100.0f, 510.0f), FLinearColor(0.50f, 0.46f, 0.40f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(-800.0f, -3100.0f, 200.0f), FVector(-700.0f, -2700.0f, 510.0f), FLinearColor(0.50f, 0.46f, 0.40f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(-800.0f, 2600.0f, 510.0f), FVector(800.0f, 3400.0f, 550.0f), FLinearColor(0.50f, 0.46f, 0.40f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(-800.0f, -3400.0f, 510.0f), FVector(800.0f, -2600.0f, 550.0f), FLinearColor(0.50f, 0.46f, 0.40f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(-300.0f, 3400.0f, 510.0f), FVector(300.0f, 3800.0f, 550.0f), FLinearColor(0.40f, 0.42f, 0.46f), FName(TEXT("bridge")) });
		L.Blocks.Add({ FVector(-300.0f, -3800.0f, 510.0f), FVector(300.0f, -3400.0f, 550.0f), FLinearColor(0.40f, 0.42f, 0.46f), FName(TEXT("bridge")) });
		L.Blocks.Add({ FVector(-5400.0f, -4800.0f, 200.0f), FVector(-5300.0f, -3500.0f, 510.0f), FLinearColor(0.50f, 0.46f, 0.40f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(5300.0f, 3500.0f, 200.0f), FVector(5400.0f, 4800.0f, 510.0f), FLinearColor(0.50f, 0.46f, 0.40f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(-5400.0f, -3600.0f, 200.0f), FVector(-4700.0f, -3500.0f, 510.0f), FLinearColor(0.50f, 0.46f, 0.40f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(4700.0f, 3500.0f, 200.0f), FVector(5400.0f, 3600.0f, 510.0f), FLinearColor(0.50f, 0.46f, 0.40f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(-4300.0f, -3600.0f, 200.0f), FVector(-3600.0f, -3500.0f, 510.0f), FLinearColor(0.50f, 0.46f, 0.40f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(3600.0f, 3500.0f, 200.0f), FVector(4300.0f, 3600.0f, 510.0f), FLinearColor(0.50f, 0.46f, 0.40f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(-3700.0f, -4800.0f, 200.0f), FVector(-3600.0f, -4500.0f, 510.0f), FLinearColor(0.50f, 0.46f, 0.40f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(3600.0f, 4500.0f, 200.0f), FVector(3700.0f, 4800.0f, 510.0f), FLinearColor(0.50f, 0.46f, 0.40f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(-5400.0f, -4800.0f, 510.0f), FVector(-3600.0f, -3500.0f, 550.0f), FLinearColor(0.50f, 0.46f, 0.40f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(3600.0f, 3500.0f, 510.0f), FVector(5400.0f, 4800.0f, 550.0f), FLinearColor(0.50f, 0.46f, 0.40f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(-5400.0f, -3540.0f, 550.0f), FVector(-4400.0f, -3500.0f, 660.0f), FLinearColor(0.50f, 0.46f, 0.40f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(4400.0f, 3500.0f, 550.0f), FVector(5400.0f, 3540.0f, 660.0f), FLinearColor(0.50f, 0.46f, 0.40f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(-3600.0f, -4300.0f, 510.0f), FVector(-2000.0f, -3900.0f, 550.0f), FLinearColor(0.40f, 0.42f, 0.46f), FName(TEXT("bridge")) });
		L.Blocks.Add({ FVector(2000.0f, 3900.0f, 510.0f), FVector(3600.0f, 4300.0f, 550.0f), FLinearColor(0.40f, 0.42f, 0.46f), FName(TEXT("bridge")) });
		L.Blocks.Add({ FVector(-1100.0f, 1200.0f, 0.0f), FVector(-700.0f, 1600.0f, 1300.0f), FLinearColor(0.62f, 0.62f, 0.58f), FName(TEXT("tower")) });
		L.Blocks.Add({ FVector(700.0f, -1600.0f, 0.0f), FVector(1100.0f, -1200.0f, 1300.0f), FLinearColor(0.62f, 0.62f, 0.58f), FName(TEXT("tower")) });
		L.Blocks.Add({ FVector(700.0f, 1200.0f, 0.0f), FVector(1100.0f, 1600.0f, 1300.0f), FLinearColor(0.62f, 0.62f, 0.58f), FName(TEXT("tower")) });
		L.Blocks.Add({ FVector(-1100.0f, -1600.0f, 0.0f), FVector(-700.0f, -1200.0f, 1300.0f), FLinearColor(0.62f, 0.62f, 0.58f), FName(TEXT("tower")) });
		L.Blocks.Add({ FVector(-4700.0f, -1500.0f, 200.0f), FVector(-4300.0f, -900.0f, 1100.0f), FLinearColor(0.50f, 0.46f, 0.40f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(4300.0f, 900.0f, 200.0f), FVector(4700.0f, 1500.0f, 1100.0f), FLinearColor(0.50f, 0.46f, 0.40f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(-4700.0f, 900.0f, 200.0f), FVector(-4300.0f, 1500.0f, 800.0f), FLinearColor(0.50f, 0.46f, 0.40f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(4300.0f, -1500.0f, 200.0f), FVector(4700.0f, -900.0f, 800.0f), FLinearColor(0.50f, 0.46f, 0.40f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(-3900.0f, -300.0f, 200.0f), FVector(-3500.0f, 300.0f, 330.0f), FLinearColor(0.33f, 0.30f, 0.27f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(3500.0f, -300.0f, 200.0f), FVector(3900.0f, 300.0f, 330.0f), FLinearColor(0.33f, 0.30f, 0.27f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(-5000.0f, -2900.0f, 200.0f), FVector(-4300.0f, -2780.0f, 520.0f), FLinearColor(0.50f, 0.46f, 0.40f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(4300.0f, 2780.0f, 200.0f), FVector(5000.0f, 2900.0f, 520.0f), FLinearColor(0.50f, 0.46f, 0.40f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(-3800.0f, -2500.0f, 200.0f), FVector(-3500.0f, -2200.0f, 330.0f), FLinearColor(0.33f, 0.30f, 0.27f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(3500.0f, 2200.0f, 200.0f), FVector(3800.0f, 2500.0f, 330.0f), FLinearColor(0.33f, 0.30f, 0.27f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(-6400.0f, -3300.0f, 200.0f), FVector(-6100.0f, -3000.0f, 330.0f), FLinearColor(0.33f, 0.30f, 0.27f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(6100.0f, 3000.0f, 200.0f), FVector(6400.0f, 3300.0f, 330.0f), FLinearColor(0.33f, 0.30f, 0.27f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(-2500.0f, -4950.0f, 200.0f), FVector(-2200.0f, -4650.0f, 330.0f), FLinearColor(0.33f, 0.30f, 0.27f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(2200.0f, 4650.0f, 200.0f), FVector(2500.0f, 4950.0f, 330.0f), FLinearColor(0.33f, 0.30f, 0.27f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(-6800.0f, 3200.0f, 200.0f), FVector(-6500.0f, 3500.0f, 330.0f), FLinearColor(0.33f, 0.30f, 0.27f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(6500.0f, -3500.0f, 200.0f), FVector(6800.0f, -3200.0f, 330.0f), FLinearColor(0.33f, 0.30f, 0.27f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(-4500.0f, 3000.0f, 200.0f), FVector(-4200.0f, 3300.0f, 330.0f), FLinearColor(0.33f, 0.30f, 0.27f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(4200.0f, -3300.0f, 200.0f), FVector(4500.0f, -3000.0f, 330.0f), FLinearColor(0.33f, 0.30f, 0.27f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(-2300.0f, 3000.0f, 200.0f), FVector(-2000.0f, 3300.0f, 330.0f), FLinearColor(0.33f, 0.30f, 0.27f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(2000.0f, -3300.0f, 200.0f), FVector(2300.0f, -3000.0f, 330.0f), FLinearColor(0.33f, 0.30f, 0.27f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(2200.0f, 2900.0f, 200.0f), FVector(2500.0f, 3200.0f, 330.0f), FLinearColor(0.33f, 0.30f, 0.27f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(-2500.0f, -3200.0f, 200.0f), FVector(-2200.0f, -2900.0f, 330.0f), FLinearColor(0.33f, 0.30f, 0.27f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(-1000.0f, -4800.0f, 200.0f), FVector(-700.0f, -4500.0f, 330.0f), FLinearColor(0.33f, 0.30f, 0.27f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(700.0f, 4500.0f, 200.0f), FVector(1000.0f, 4800.0f, 330.0f), FLinearColor(0.33f, 0.30f, 0.27f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(2200.0f, -4700.0f, 200.0f), FVector(2500.0f, -4400.0f, 330.0f), FLinearColor(0.33f, 0.30f, 0.27f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(-2500.0f, 4400.0f, 200.0f), FVector(-2200.0f, 4700.0f, 330.0f), FLinearColor(0.33f, 0.30f, 0.27f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(-2600.0f, -1700.0f, 0.0f), FVector(-2300.0f, -1400.0f, 130.0f), FLinearColor(0.33f, 0.30f, 0.27f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(2300.0f, 1400.0f, 0.0f), FVector(2600.0f, 1700.0f, 130.0f), FLinearColor(0.33f, 0.30f, 0.27f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(1400.0f, -1800.0f, 0.0f), FVector(1700.0f, -1500.0f, 130.0f), FLinearColor(0.33f, 0.30f, 0.27f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(-1700.0f, 1500.0f, 0.0f), FVector(-1400.0f, 1800.0f, 130.0f), FLinearColor(0.33f, 0.30f, 0.27f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(1000.0f, -600.0f, 0.0f), FVector(1300.0f, -300.0f, 130.0f), FLinearColor(0.33f, 0.30f, 0.27f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(-1300.0f, 300.0f, 0.0f), FVector(-1000.0f, 600.0f, 130.0f), FLinearColor(0.33f, 0.30f, 0.27f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(-2500.0f, 1000.0f, 0.0f), FVector(-2200.0f, 1300.0f, 130.0f), FLinearColor(0.33f, 0.30f, 0.27f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(2200.0f, -1300.0f, 0.0f), FVector(2500.0f, -1000.0f, 130.0f), FLinearColor(0.33f, 0.30f, 0.27f), FName(TEXT("rock")) });
		L.Blocks.Add({ FVector(-6300.0f, -800.0f, 200.0f), FVector(-6000.0f, -500.0f, 330.0f), FLinearColor(0.50f, 0.46f, 0.40f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(6000.0f, 500.0f, 200.0f), FVector(6300.0f, 800.0f, 330.0f), FLinearColor(0.50f, 0.46f, 0.40f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(-7300.0f, -1400.0f, 550.0f), FVector(-7000.0f, -1100.0f, 680.0f), FLinearColor(0.50f, 0.46f, 0.40f), FName(TEXT("stone")) });
		L.Blocks.Add({ FVector(7000.0f, 1100.0f, 550.0f), FVector(7300.0f, 1400.0f, 680.0f), FLinearColor(0.50f, 0.46f, 0.40f), FName(TEXT("stone")) });
		L.Ramps.Add({ FVector(-2800.0f, 0.0f, 200.0f), FVector(-2000.0f, 0.0f, 0.0f), 1000.0f, 40.0f, FLinearColor(0.50f, 0.46f, 0.40f), FName(TEXT("stone")) });
		L.Ramps.Add({ FVector(2800.0f, 0.0f, 200.0f), FVector(2000.0f, 0.0f, 0.0f), 1000.0f, 40.0f, FLinearColor(0.50f, 0.46f, 0.40f), FName(TEXT("stone")) });
		L.Ramps.Add({ FVector(600.0f, 2000.0f, 200.0f), FVector(600.0f, 1200.0f, 0.0f), 900.0f, 40.0f, FLinearColor(0.50f, 0.46f, 0.40f), FName(TEXT("stone")) });
		L.Ramps.Add({ FVector(-600.0f, -2000.0f, 200.0f), FVector(-600.0f, -1200.0f, 0.0f), 900.0f, 40.0f, FLinearColor(0.50f, 0.46f, 0.40f), FName(TEXT("stone")) });
		L.Ramps.Add({ FVector(-4300.0f, 2150.0f, 200.0f), FVector(-5400.0f, 2150.0f, 550.0f), 400.0f, 40.0f, FLinearColor(0.70f, 0.58f, 0.22f), FName(TEXT("ramp")) });
		L.Ramps.Add({ FVector(4300.0f, -2150.0f, 200.0f), FVector(5400.0f, -2150.0f, 550.0f), 400.0f, 40.0f, FLinearColor(0.70f, 0.58f, 0.22f), FName(TEXT("ramp")) });
		L.Ramps.Add({ FVector(-5650.0f, 0.0f, 200.0f), FVector(-6600.0f, 0.0f, 550.0f), 360.0f, 40.0f, FLinearColor(0.70f, 0.58f, 0.22f), FName(TEXT("ramp")) });
		L.Ramps.Add({ FVector(5650.0f, 0.0f, 200.0f), FVector(6600.0f, 0.0f, 550.0f), 360.0f, 40.0f, FLinearColor(0.70f, 0.58f, 0.22f), FName(TEXT("ramp")) });
		L.Ramps.Add({ FVector(-4800.0f, 4100.0f, 550.0f), FVector(-6000.0f, 4100.0f, 200.0f), 500.0f, 40.0f, FLinearColor(0.70f, 0.58f, 0.22f), FName(TEXT("ramp")) });
		L.Ramps.Add({ FVector(4800.0f, -4100.0f, 550.0f), FVector(6000.0f, -4100.0f, 200.0f), 500.0f, 40.0f, FLinearColor(0.70f, 0.58f, 0.22f), FName(TEXT("ramp")) });
		L.Ramps.Add({ FVector(-3300.0f, 3800.0f, 550.0f), FVector(-3300.0f, 2700.0f, 200.0f), 400.0f, 40.0f, FLinearColor(0.70f, 0.58f, 0.22f), FName(TEXT("ramp")) });
		L.Ramps.Add({ FVector(3300.0f, -3800.0f, 550.0f), FVector(3300.0f, -2700.0f, 200.0f), 400.0f, 40.0f, FLinearColor(0.70f, 0.58f, 0.22f), FName(TEXT("ramp")) });
		L.Ramps.Add({ FVector(-6500.0f, -4000.0f, 200.0f), FVector(-5400.0f, -4000.0f, 550.0f), 400.0f, 40.0f, FLinearColor(0.70f, 0.58f, 0.22f), FName(TEXT("ramp")) });
		L.Ramps.Add({ FVector(6500.0f, 4000.0f, 200.0f), FVector(5400.0f, 4000.0f, 550.0f), 400.0f, 40.0f, FLinearColor(0.70f, 0.58f, 0.22f), FName(TEXT("ramp")) });
return; }
throw std::runtime_error(m); }
