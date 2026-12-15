// cut from Source/Shieldbreak/Game/ShieldbreakMapArt.cpp lines 503-698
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


