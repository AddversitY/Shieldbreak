// cut from Source/Shieldbreak/Game/ShieldbreakMapArt.cpp lines 108-355
namespace ShieldbreakMapArtPrivate
{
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

	/** The kit pieces that clad one block style: the bottom band, the two main panels (alternating up the face), the
	 *  top band, the band for thin slab edges and the two plates (checkered) over the top; no plates leaves the top
	 *  bare. Bands are 100 cm tall, panels 200 cm, plates 400 x 400 cm (Art/blender/build_scifi_kit.py). */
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
			{ TEXT("stone"), { TEXT("BandPlates"), { TEXT("WallMetal"), TEXT("WallBand") }, TEXT("BandAccent"), TEXT("BandAccent"), { TEXT("FloorMetal"), TEXT("FloorMetal") } } },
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

