// Builds the match's map (see Game/ShieldbreakMaps.h) from engine cubes at construction time: geometry, gravity
// lifts, spawn points, weapon/power-up placements, objective spots, the bot waypoint graph and the sky/sun.
// Not replicated: every machine builds the same deterministic copy of the map id the GameState carries.
// The arena and its pieces get the same names on every machine and are net addressable, so a piece can be a
// character's replicated movement base.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Game/ShieldbreakMaps.h"
#include "ShieldbreakArena.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UMeshComponent;
class UMaterialInstanceDynamic;
class UStaticMesh;
class UStaticMeshComponent;

/** Wire values for the collision-changing Keel options. Keep bit assignments stable. */
enum EShieldbreakKeelLayoutBits : uint32
{
	SBKeelBit_TraversalFix = 1u << 0,
	SBKeelBit_DoorLandings = 1u << 1,
	SBKeelBit_B1_Overwatch = 1u << 2,
	SBKeelBit_B2_FlankBalcony = 1u << 3,
	SBKeelBit_B3_DockStairs = 1u << 4,
	SBKeelBit_B4_CoverFlag = 1u << 5,
	SBKeelBit_B5_SkillJumps = 1u << 6,
};

UCLASS(NotPlaceable)
class SHIELDBREAK_API AShieldbreakArena : public AActor
{
	GENERATED_BODY()

public:
	AShieldbreakArena();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	static AShieldbreakArena* Find(const UWorld* World);
	/** Spawns the arena for MapId at the origin on this machine if none exists (or replaces one built for another map). */
	static AShieldbreakArena* EnsureLocal(UWorld* World, FName MapId);

	/** Override the local default on the deferred arena before FinishSpawning. A different live layout
	 *  needs a replacement arena so movement-base names and the waypoint graph stay in sync. */
	static uint32 GetLocalKeelLayoutFlags();
	void ApplyKeelLayoutFlags(uint32 NewFlags);
	uint32 GetActiveKeelLayoutFlags() const { return ActiveKeelLayoutFlags; }

	FName GetMapId() const { return MapId; }
	const FShieldbreakMapLayout& GetLayout() const { return Layout; }

	/** Feet-height spawn points, yaw facing the center. */
	const TArray<FTransform>& GetSpawnTransforms() const { return SpawnTransforms; }

	/** Bot navigation nodes (feet height + 50). Built on the server in BeginPlay. */
	const TArray<FVector>& GetWaypoints() const { return Waypoints; }
	const TArray<int32>& GetWaypointNeighbors(int32 Index) const;
	int32 FindNearestWaypoint(const FVector& Location, bool bRequireLineOfSight = true) const;
	/** A* over the waypoint graph. OutPath includes both ends. */
	bool FindPath(int32 FromIndex, int32 ToIndex, TArray<int32>& OutPath) const;

	/** Objective modes: flag home for a team (ShieldbreakTeams::Red/Blue), hill rotation, ball spawn. */
	FVector GetFlagLocation(uint8 Team) const;
	const TArray<FVector>& GetHillLocations() const { return HillLocations; }
	FVector GetBallLocation() const { return BallLocation; }
	/** Locations of the map's weapon pickups and power-ups (for bots). */
	const TArray<FVector>& GetPickupLocations() const { return PickupLocations; }
	/** The floor, wall and ramp pieces (net addressable; see EnsureLocal). */
	const TArray<TObjectPtr<UStaticMeshComponent>>& GetPieces() const { return Pieces; }
	/** Keel: the material its space windows show, with the reason when the requested one was unusable. Empty on other maps. */
	const FString& GetKeelSpaceNote() const { return KeelSpaceNote; }
	bool DidKeelSpaceFallBack() const { return bKeelSpaceFellBack; }
	/** Enclosed maps (FShieldbreakMapLayout::bIndoor) have a ceiling over the whole map. */
	bool IsIndoor() const { return Layout.bIndoor; }
	/** Hide or show the ceiling of an enclosed map (overhead screenshots look in through it). No-op outdoors. */
	void SetCeilingHidden(bool bHideCeiling);
	/** Keel FPS pass 3: keeps a spinning pickup out of Lumen's distance field, as carried weapons already are. No-op
	 *  on other maps, before the arena exists, and with -SBNoKeelFpsPass3. */
	static void TrimKeelPickup(AActor* Pickup);

protected:
	virtual void BeginPlay() override;

private:
	void BuildGeometry();
	void BuildSpawnPoints();
	void SpawnLifts();
	void BuildWaypointGraph();
	void SpawnLighting();
	void SpawnPickups();
	/** Glowing trim lines along the top (and foot, on tall ones) of the structures' walls. Visual only. */
	void BuildTrim();
	/** Original Spire machinery outside the playable routes; no collision or nav influence. */
	void BuildSpireArt();
	/** The map's own set pieces outside the walls (ShieldbreakMapArt::Plan, Art/blender/build_map_kit.py). Visual only. */
	void BuildMapArt();
	/** Creekbed's Forerunner outposts: sculpted shells over the pavilion blocks (Art/blender/build_creekbed_outpost.py). Visual only. */
	void BuildCreekbedOutposts();
	/** Keel's overhead structure: vault trusses, cable drapes, catwalk trusses (Art/blender/build_keel_depth.py). Visual only. */
	void BuildKeelDepth();
	/** Sci-fi kit panels and plates over the map's own blocks and ramps (ShieldbreakMapArt::Cladding). Visual only. */
	void BuildCladding();
	/** Keel rebuilt on the Fab Mechanic Base grid (local pack): returns false (nothing built) when the pack is missing. */
	bool BuildKeelPackKit();
	/** Scanned materials on the blocks, cliffs, boulders, plants and trees for maps whose look has bScan. Visual only:
	 *  the blocks keep their collision (rock cover is hidden under its boulder). */
	void BuildScanArt();
	/** Scanned terrain for outdoor maps with a ScanSet (Creekbed's sandstone canyon, Bastion's tundra rock): scanned
	 *  ground and stone on the blocks, scanned rock fitted over the rock blocks, stones at their feet, cliffs and crags
	 *  round the map. Visual only: every block keeps its collision and stays drawn under the rock. -SBNoTerrainScan. */
	void BuildTerrainScan();
	/** Puts the tinted world materials on a kit mesh's solid slots by palette slot name; M_Glow* slots keep their emissive. */
	void ApplyKitSurfaces(UMeshComponent* Mesh, const struct FShieldbreakMapLook& Look, float SelfLight = 0.f) const;
	/** Ground and mountains outside the walls. Visual only. */
	void BuildBackdrop();

	/** Loads the world materials made by Tools/import_art.py (missing ones fall back to the flat palette colour). */
	void LoadSurfaceMaterials();
	/** Gives Mesh its surface for a palette style: a tinted world material, the glow, or the flat colour. */
	/** TileScale > 1 stretches the world material's texture (for the huge ground and mountains). Returns its instance. */
	UMaterialInstanceDynamic* ApplySurface(UMeshComponent* Mesh, FName Style, const FLinearColor& Color, float TileScale = 1.f) const;

	UStaticMeshComponent* AddBox(const FVector& Center, const FVector& Size, const FLinearColor& Color, FName Style, const FRotator& Rotation = FRotator::ZeroRotator);
	/** Box spanning Min..Max (axis aligned). */
	UStaticMeshComponent* AddBlock(const FVector& Min, const FVector& Max, const FLinearColor& Color, FName Style);
	/** Slab whose top surface runs along the centerline from Start to End. */
	UStaticMeshComponent* AddRamp(const FVector& Start, const FVector& End, float Width, float Thickness, const FLinearColor& Color, FName Style);
	/** A visual-only component (no collision). Its name is deterministic and net-addressable. */
	template <typename T>
	T* AddDecoration(const TCHAR* BaseName, UStaticMesh* Mesh);

	bool IsLinkWalkable(const FVector& From, const FVector& To) const;
	/** Enclosed maps: a grid of lamps under the ceiling (no sun or sky reaches the floor). -SBNoInteriorLights to compare. */
	void BuildInteriorLights();
	/** Three practical projectors integrated into the original Spire condenser V2; no per-frame gameplay work. */
	void BuildSpireHeroLights();
	/** One-way: dropping off a ledge from From lands at To. */
	bool IsDropLink(const FVector& From, const FVector& To) const;
	void AddLink(int32 From, int32 To);

	UPROPERTY(VisibleAnywhere, Category = "Arena")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> Pieces;

	/** The ceiling piece of an enclosed map (null outdoors). */
	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> Ceiling;

	UPROPERTY(Transient) TObjectPtr<UStaticMesh> CubeMesh;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> BaseMaterial;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> ConeMesh;
	/** World materials by surface kind (Panel, Tile, Stone, Grass), and the emissive surface for glow. */
	UPROPERTY(Transient) TMap<FName, TObjectPtr<UMaterialInterface>> SurfaceMaterials;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> GlowMaterial;
	UPROPERTY(Transient) TArray<TObjectPtr<UPrimitiveComponent>> Decorations;

	/** Which map to build; set before construction (deferred spawn in EnsureLocal). */
	UPROPERTY()
	FName MapId;

	uint32 ActiveKeelLayoutFlags = 0;
	FShieldbreakMapLayout Layout;

	TArray<FTransform> SpawnTransforms;
	TArray<FVector> Waypoints;
	TArray<TArray<int32>> WaypointLinks;
	TArray<FVector> HillLocations;
	FVector BallLocation = FVector::ZeroVector;
	FVector FlagLocations[2] = { FVector::ZeroVector, FVector::ZeroVector };
	TArray<FVector> PickupLocations;

	FString KeelSpaceNote;
	bool bKeelSpaceFellBack = false;

	bool bGeometryBuilt = false;
	bool bGraphBuilt = false;
};
