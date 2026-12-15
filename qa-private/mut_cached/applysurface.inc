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
	// panel-pattern block shows between the plating. Team blocks keep a muted hue of their colour over the scanned
	// steel; ramps get the hazard paint. -SBLegacyKeelHull keeps the world materials.
	if (MapId == FName(TEXT("Keel")) && !FParse::Param(FCommandLine::Get(), TEXT("SBLegacyKeelHull")))
	{
		const FString Name = Style.ToString();
		// With the Fab pack grid on (pack tiles on the ramp tops), the ramp slabs' sides and undersides go dark steel.
		// Evaluated only where it is read (-SBNoKeelAlienSlice ramp/slide), so other faces never probe the pack.
		const auto PackRamps = []
		{
			return !FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelPacks")) && !FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelPackKit"))
				&& FPackageName::DoesPackageExist(TEXT("/Game/Modular_Scifi_Mechanic_Base/Mesh/SM/SRTUCTURE/FLOOR/SM_FLOOR_08"));
		};
		const TCHAR* Kind = Name == TEXT("floor") ? TEXT("Deck") : (Name == TEXT("ramp") || Name == TEXT("slide")) ? (!FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelAlienSlice")) ? TEXT("MauveDark") : ([](auto Probe){ static const bool Cached=Probe(); return Cached; })(PackRamps) ? TEXT("Frame") : TEXT("Hazard"))
			: (Name == TEXT("red") || Name == TEXT("blue") || Name == TEXT("wall") || Name == TEXT("metal") || Name == TEXT("bridge")
				|| Name == TEXT("dark") || Name == TEXT("cover")) ? TEXT("Plate") : nullptr;
		if (Kind && FCString::Strcmp(Kind, TEXT("Plate")) == 0 && !FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelAlienSlice")))
		{
			Kind = (Name == TEXT("bridge") || Name == TEXT("cover") || Name == TEXT("metal")) ? TEXT("MauveDark") : TEXT("Mauve");
		}
		if (UMaterialInterface* Hull = Kind ? ShieldbreakArt::Load<UMaterialInterface>(*FString::Printf(
			TEXT("/Game/Shieldbreak/Art/Keel/MI_SB_Keel%s.MI_SB_Keel%s"), Kind, Kind)) : nullptr)
		{
			Mesh->SetMaterial(0, Hull);
			if (FCString::Strcmp(Kind, TEXT("Plate")) == 0 && (Name == TEXT("red") || Name == TEXT("blue") || Name == TEXT("dark") || Name == TEXT("wall")))
			{
				if (UMaterialInstanceDynamic* MID = Mesh->CreateDynamicMaterialInstance(0))
				{
					// Team blocks: only a hint of the team colour over the gunmetal. At full strength the red side's pillars
					// read as terracotta brick (k10 shots); the team colour belongs to the lights and accents.
					const FLinearColor Hue = Name == TEXT("red") ? FLinearColor(0.165f, 0.13f, 0.125f)
						: Name == TEXT("blue") ? FLinearColor(0.12f, 0.135f, 0.165f) : FLinearColor(0.08f, 0.085f, 0.095f);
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

