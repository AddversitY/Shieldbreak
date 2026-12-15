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
	this->Walls=Walls.Num(); this->Floors=Floors.Num(); Season=bUsingSeasonFloors; ++Attempts;
	if (Walls.Num() == 0 || Floors.Num() == 0)
	{
		return false;
	}
	return Pack=true;
}
void AShieldbreakArena::BuildCladding()
{
	// -SBNoCladding leaves the blocks bare, for before/after shots and performance comparisons.
	if (GetNetMode() == NM_DedicatedServer || FParse::Param(FCommandLine::Get(), TEXT("SBNoCladding")))
	{
		return;
	}
	// Keel on the Fab pack's grid replaces the hull-kit cladding (local pack only; -SBNoKeelPackKit keeps the hull kit).
	const bool bTriedKeelPacks = MapId == FName(TEXT("Keel")) && !FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelPacks"))
		&& !FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelPackKit"));
	if (bTriedKeelPacks && BuildKeelPackKit())
	{
		return;
	}
	const FShieldbreakMapLook& Look = ShieldbreakMapArt::GetLook(MapId);
	// -SBKeelFallbackDeck (opt-in, 2026-12-12): when the local Fab packs are missing, the hull kit's top plates on Keel's
	// two mirrored approach slabs are replaced (never overlaid) by the shell kit's FloorPlate, as on the pack grid: its
	// own glossy slots, top 1.4 cm over the collision, no shadows or distance field, visual only. Off with the explicit
	// pack or shell opt-outs, -SBKeelAlienBridgesOnly, the Quaternius panels, a missing FloorPlate or hull tile, or any other
	// slab layout.
	const bool bDeckRequested = FParse::Param(FCommandLine::Get(), TEXT("SBKeelFallbackDeck"));
	const TCHAR* DeckOff = nullptr;
	UStaticMesh* DeckPlate = nullptr;
	TArray<FBox> DeckSlabs;
	if (bDeckRequested)
	{
		if (!bTriedKeelPacks)
		{
			DeckOff = TEXT("off: not Keel, or packs explicitly off");
		}
		else if (Look.CladKit != FName(TEXT("H")) || FParse::Param(FCommandLine::Get(), TEXT("SBQuaterniusClad")))
		{
			DeckOff = TEXT("off: not the hull kit");
		}
		else if (FParse::Param(FCommandLine::Get(), TEXT("SBKeelAlienBridgesOnly")))
		{
			// The shell look stays inside the two bridges (InSlice); the approach slabs lie outside them.
			DeckOff = TEXT("off: -SBKeelAlienBridgesOnly keeps the shell deck to the bridges");
		}
		else
		{
			DeckPlate = ShieldbreakArenaPrivate::KeelShellOn(MapId) ? ShieldbreakArenaPrivate::LoadKeelShell(TEXT("FloorPlate")) : nullptr;
			DeckSlabs = DeckPlate ? ShieldbreakArenaPrivate::KeelFallbackDeckSlabs(Layout) : TArray<FBox>();
			DeckOff = !DeckPlate ? TEXT("off: shell kit or FloorPlate missing") : DeckSlabs.Num() != 2 ? TEXT("off: approach slabs not found") : nullptr;
		}
	}
	UInstancedStaticMeshComponent* FallbackDeck = nullptr;
	int32 DeckCount = 0;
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
		// -SBKeelFallbackDeck: this group's top plates on an approach slab (CladTop lays them flat, 1 cm over the top)
		// become FloorPlate decks with the same centre and footprint; every other plate stays as it was.
		const TArray<FTransform>* Plates = &Group.Instances;
		TArray<FTransform> Kept;
		if (!DeckOff && DeckPlate && Group.Piece.ToString().StartsWith(TEXT("Floor")) && Group.Piece != FName(TEXT("FloorDark")))
		{
			for (const FTransform& Instance : Group.Instances)
			{
				const FVector At = Instance.GetLocation();
				const FBox* Slab = DeckSlabs.FindByPredicate([&At,&Group,&Instance](const FBox& S)
				{
					return (Group.Piece == FName(TEXT("FloorMetal2")) && Instance.Rotator().Pitch != 0) || At.X > S.Min.X && At.X < S.Max.X && At.Y > S.Min.Y && At.Y < S.Max.Y && FMath::IsNearlyEqual(At.Z, S.Max.Z + 1.0, 0.05);
				});
				if (!Slab || (Group.Piece != FName(TEXT("FloorMetal2")) && Instance.GetUnitAxis(EAxis::Z).Z < 0.999))
				{
					Kept.Add(Instance);
					continue;
				}
				if (!FallbackDeck)
				{
					FallbackDeck = AddDecoration<UInstancedStaticMeshComponent>(TEXT("KeelFallbackDeck"), DeckPlate);
					FallbackDeck->SetCastShadow(false);
					FallbackDeck->bAffectDistanceFieldLighting = false;
				}
				// The FloorPlate is a 400 cm square laid unturned (like the pack grid's): swap the scales of a turned plate.
				const FVector Scale = Instance.GetScale3D();
				const bool bTurned = FMath::Abs(Instance.GetUnitAxis(EAxis::X).X) < 0.5;
				FallbackDeck->AddInstance(FTransform(FRotator::ZeroRotator, FVector(At.X, At.Y, Slab->Max.Z + 0.6),
					bTurned ? FVector(Scale.Y, Scale.X, 1.0) : FVector(Scale.X, Scale.Y, 1.0)));
				++DeckCount;
			}
			Plates = &Kept;
			if (Kept.Num() == 0)
			{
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
		for (const FTransform& Instance : *Plates)
		{
			Instances->AddInstance(Instance);
		}
		Instances->RegisterComponent();
		AddInstanceComponent(Instances);
		++Kinds;
		Placed += Plates->Num();
	}
	UE_LOG(LogShieldbreak, Log, TEXT("%s cladding: %d kit pieces, %d instances (visual only)."), *Layout.DisplayName, Kinds, Placed);
	if (FallbackDeck)
	{
		FallbackDeck->RegisterComponent();
		AddInstanceComponent(FallbackDeck);
	}
	if (bDeckRequested)
	{
		// Compact QA line: the actual replacement count (2 slabs x 10 x 7 = 140 on the current layout).
		UE_LOG(LogShieldbreak, Log, TEXT("Keel fallback deck: %d approach-slab top plates replaced by shell FloorPlate on %d slabs (%s)."),
			DeckCount, DeckSlabs.Num(), DeckOff ? DeckOff : DeckCount == 0 ? TEXT("off: no hull top plates there") : TEXT("visual only"));
	}
}
