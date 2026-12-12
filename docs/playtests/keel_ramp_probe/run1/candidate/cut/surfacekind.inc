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

