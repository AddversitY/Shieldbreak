#include "Game/ShieldbreakKeelLoop5Visuals.h"

#include "Shieldbreak.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Game/ShieldbreakArena.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Visuals/ShieldbreakArt.h"

namespace ShieldbreakKeelLoop5VisualsPrivate
{
	UMaterialInterface* LoadFinish(const TCHAR* Kind)
	{
		const FString Name = FString(TEXT("MI_SB_KeelLoop5")) + Kind;
		return ShieldbreakArt::Load<UMaterialInterface>(*FString::Printf(TEXT("/Game/Shieldbreak/Art/Keel/%s.%s"), *Name, *Name));
	}

	UMaterialInstanceDynamic* TeamPlate(AShieldbreakArena& Arena, UMaterialInterface* Plate, const FLinearColor& Tint)
	{
		auto* Finish = UMaterialInstanceDynamic::Create(Plate, &Arena);
		if (Finish)
		{
			Finish->SetVectorParameterValue(TEXT("BaseColor"), Tint);
			Finish->SetScalarParameterValue(TEXT("RoughnessMin"), 0.46f);
		}
		return Finish;
	}

	// One profile per authored section, never one per instance. The shader reads world X for
	// side colour even where a single ISM spans both bases. Local Z is in unscaled mesh cm.
	UMaterialInstanceDynamic* Guide(AShieldbreakArena& Arena, UMaterialInterface* Trim, float Center, float HalfHeight, float Peak)
	{
		auto* Finish = UMaterialInstanceDynamic::Create(Trim, &Arena);
		if (Finish)
		{
			Finish->SetVectorParameterValue(TEXT("TrimProfile"),
				FLinearColor(Center, HalfHeight > 0.f ? 1.f / HalfHeight : 0.f, Peak));
		}
		return Finish;
	}
}

bool ShieldbreakKeelLoop5Visuals::BrightnessOn()
{
	return !FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelLoop5Brightness"));
}

void ShieldbreakKeelLoop5Visuals::Apply(AShieldbreakArena& Arena, UStaticMesh* Cube, UMaterialInterface* Surface)
{
	using namespace ShieldbreakKeelLoop5VisualsPrivate;
	if (Arena.GetMapId() != FName(TEXT("Keel")) || Arena.GetNetMode() == NM_DedicatedServer || !Cube || !Surface)
	{
		return;
	}
	const TCHAR* Cmd = FCommandLine::Get();
	for (const TCHAR* Off : { TEXT("SBNoKeelLoop5Materials"), TEXT("SBNoMapArt"), TEXT("SBLegacyKeelHull"),
		TEXT("SBNoKeelShell"), TEXT("SBNoKeelAlienSlice") })
	{
		if (FParse::Param(Cmd, Off))
		{
			UE_LOG(LogShieldbreak, Log, TEXT("Keel Loop 5 materials off (-%s)."), Off);
			return;
		}
	}

	// The old assets and all earlier passes stay usable before the editor import and for A/B.
	auto* Trim = LoadFinish(TEXT("Trim"));
	auto* Plate = LoadFinish(TEXT("Plate"));
	auto* Deck = LoadFinish(TEXT("Deck"));
	auto* Frame = LoadFinish(TEXT("Frame"));
	auto* Wall = LoadFinish(TEXT("Mauve"));
	auto* Dark = LoadFinish(TEXT("MauveDark"));
	if (!Trim || !Plate || !Deck || !Frame || !Wall || !Dark)
	{
		UE_LOG(LogShieldbreak, Warning, TEXT("Keel Loop 5 materials missing. Retaining Loop 4. Run Tools/MakeKeelSurfaces.bat."));
		return;
	}

	auto* White = TeamPlate(Arena, Plate, FLinearColor(0.36f, 0.355f, 0.335f));
	auto* Black = TeamPlate(Arena, Plate, FLinearColor(0.074f, 0.069f, 0.062f));
	// BuildTrim uses 100 cm cubes. Retain its explicit intensity override (including zero).
	float Glow = 7.f;
	FParse::Value(Cmd, TEXT("SBTrimGlow="), Glow);
	// The recessed slit emits across only 32% of the old wall strip. Recover some bounce
	// without widening the slit or brightening the smaller rail and cover inlays.
	const float BlockPeak = BrightnessOn() ? 1.4f : 0.36f;
	auto* BlockLine = Guide(Arena, Trim, 0.f, 50.f, BlockPeak * FMath::Max(Glow, 0.f) / 7.f);
	// build_hull_kit.py: louvres span Z 86..114, guide under the top rail 68..76.
	auto* Louvres = Guide(Arena, Trim, 100.f, 14.f, 0.19f);
	auto* Rail = Guide(Arena, Trim, 72.f, 4.f, 0.28f);
	// build_keel_columns.py: the fascia band runs from -38 to -26. Already narrow
	// shell fittings and pressure hatch lamps keep the full width of their housings.
	auto* RampLine = Guide(Arena, Trim, -32.f, 6.f, 0.23f);
	auto* Thin = Guide(Arena, Trim, 0.f, 0.f, 0.21f);
	if (!White || !Black || !BlockLine || !Louvres || !Rail || !RampLine || !Thin)
	{
		return;
	}

	// BuildGeometry creates the block bases first, followed by the ramps. Never touch the
	// ceiling, movement-base identity, transforms, visibility or any collision settings.
	const auto& Pieces = Arena.GetPieces();
	const auto& Blocks = Arena.GetLayout().Blocks;
	int32 Bases = 0;
	for (int32 Index = 0; Index < Pieces.Num(); ++Index)
	{
		UStaticMeshComponent* Piece = Pieces[Index];
		if (!Piece || Piece->GetStaticMesh() != Cube)
		{
			continue;
		}
		UMaterialInterface* Finish = nullptr;
		if (!Blocks.IsValidIndex(Index))
		{
			Finish = Frame;
		}
		else
		{
			const FShieldbreakMapBlock& Block = Blocks[Index];
			const FName Style = Block.Style;
			// Keel's generated team style is identical on both halves. White owns -X.
			if (Style == TEXT("red") || Style == TEXT("blue"))
			{
				Finish = Block.Min.X + Block.Max.X < 0.0 ? White : Black;
			}
			else if (Style == TEXT("wall")) { Finish = Wall; }
			else if (Style == TEXT("floor")) { Finish = Deck; }
			else if (Style == TEXT("cover")) { Finish = Plate; }
			else if (Style == TEXT("metal") || Style == TEXT("bridge")) { Finish = Dark; }
		}
		if (Finish)
		{
			Piece->SetMaterial(0, Finish);
			++Bases;
		}
	}

	int32 Slots = 0;
	TArray<UInstancedStaticMeshComponent*> Sets;
	Arena.GetComponents(Sets);
	for (UInstancedStaticMeshComponent* Set : Sets)
	{
		const UStaticMesh* Mesh = Set->GetStaticMesh();
		if (!Mesh || !Set->GetInstanceCount())
		{
			continue;
		}
		const FString Name = Mesh->GetName();
		auto Replace = [Set, &Slots](FName Slot, UMaterialInterface* Finish)
		{
			const int32 Index = Set->GetMaterialIndex(Slot);
			if (Index != INDEX_NONE)
			{
				Set->SetMaterial(Index, Finish);
				++Slots;
			}
		};
		if (Mesh == Cube)
		{
			const FString Batch = Set->GetName();
			if (Batch.StartsWith(TEXT("Trim_")))
			{
				Set->SetMaterial(0, BlockLine);
				++Slots;
			}
			else if (Batch == TEXT("KeelLoop3Platinum") || Batch == TEXT("KeelLoop3Amber"))
			{
				// The smooth ramp rails share these two arena-local MIDs with portal
				// markers and fan rims. Retain their side coding and painted bases.
				if (auto* Inlay = Cast<UMaterialInstanceDynamic>(Set->GetMaterial(0)))
				{
					Inlay->SetVectorParameterValue(TEXT("EmissiveColor"), Batch == TEXT("KeelLoop3Platinum")
						? FLinearColor(0.16f, 0.157f, 0.145f) : FLinearColor(0.31f, 0.155f, 0.045f));
					++Slots;
				}
			}
		}
		else if (Name.StartsWith(TEXT("SM_H_")))
		{
			// Cladding on machines without the optional local pack. These shared rows
			// also wrap the crane arms, low cover, raised decks and tall stacks.
			Replace(TEXT("M_HullPlate"), Name == TEXT("SM_H_WallMetal") ? Wall : Plate);
			Replace(TEXT("M_HullFrame"), Frame);
			Replace(TEXT("M_HullDeck"), Deck);
			if (Name == TEXT("SM_H_WallBand")) { Replace(TEXT("M_HullLight"), Louvres); }
			if (Name == TEXT("SM_H_BandAccent")) { Replace(TEXT("M_HullAmber"), Rail); }
			if (Name == TEXT("SM_H_WallPlate")) { Replace(TEXT("M_HullAmber"), Thin); }
		}
		else if (Name.StartsWith(TEXT("SM_SB_Kit_KeelLoop5_")))
		{
			// The structural kit sits on these same blocks, so its plain slots share their finish. Its team coats, amber
			// inlay and purple insets are its own (ShieldbreakKeelLoop5StructKit::Spawn).
			Replace(TEXT("M_HullPlate"), Plate);
			Replace(TEXT("M_HullFrame"), Frame);
			Replace(TEXT("M_AlienDark"), Dark);
		}
		else if (Name == TEXT("SM_SB_Kit_AlienRampEdge"))
		{
			Replace(TEXT("M_AlienHull"), Plate);
			Replace(TEXT("M_AlienDark"), RampLine);
		}
		else if (Name.StartsWith(TEXT("SM_SB_Kit_AlienPanel")) || Name.StartsWith(TEXT("SM_SB_Kit_AlienPlinth_"))
			|| Name.StartsWith(TEXT("SM_SB_Kit_AlienColumn_")))
		{
			Replace(TEXT("M_AlienHull"), Wall);
			Replace(TEXT("M_AlienDark"), Dark);
			Replace(TEXT("M_ShellLamp"), Thin);
			Replace(TEXT("M_ShellGlowBlue"), Thin);
		}
		else if (Name.StartsWith(TEXT("SM_SB_Kit_AlienDeck")) || Name == TEXT("SM_SB_Kit_AlienStep"))
		{
			Replace(TEXT("M_AlienHull"), Deck);
			// Deck tiles have only M_AlienDark, while the steps use it on the nose.
			Replace(TEXT("M_AlienDark"), Name == TEXT("SM_SB_Kit_AlienStep") ? Dark : Deck);
		}
		else if (Name == TEXT("SM_SB_Kit_KeelShell_EdgeStrip") || Name.StartsWith(TEXT("SM_SB_Kit_KeelShell_WallBay"))
			|| Name.StartsWith(TEXT("SM_SB_Kit_KeelShell_TallColumn_")))
		{
			// Keep the machine bays' purple armour, amber grille and the portal cues distinct.
			Replace(TEXT("M_ShellHull"), Frame);
			if (Name == TEXT("SM_SB_Kit_KeelShell_WallBay")) { Replace(TEXT("M_ShellPlate"), Wall); }
			Replace(TEXT("M_ShellGlowCyan"), Thin);
			Replace(TEXT("M_ShellGlowBlue"), Thin);
			Replace(TEXT("M_ShellLamp"), Thin);
		}
	}
	UE_LOG(LogShieldbreak, Log, TEXT("Keel Loop 5 materials on. %d bases, %d instanced slots."), Bases, Slots);
}
