# Asset Credits and Imported Content Paths

## Full-body soldier, Tripo3D (2026-12-07)

Vincent generated `armored_soldier_H3.5_2.glb` with Tripo3D (`tripo3d.ai`; the GLB's generator field) and asked for it
to be Shieldbreak's soldier for both teams. The raw GLB (160 MB, 4.9M triangles) stays on the desktop, outside the repo.
`Art/blender/import_tripo_soldier.py` converts it: reposed to the mannequin's reference pose, reduced to the game mesh
`Art/Export/Armor/SM_SB_Soldier2.fbx`, normal map re-baked, red eye lenses recoloured amber, the blue chest badge
desaturated, and the bare-metal plates turned into a team-paint mask (`T_SB_Soldier2_*`). In Unreal it becomes
`/Game/Shieldbreak/Art/Armor/SK_SB_Soldier2` (`Tools/MakeSoldier2.bat`).

The design is a generic armoured trooper with a full face mask, not a copy of a franchise character. **Licence:** Vincent made it on a paid Tripo plan (confirmed 2026-12-08), which gives private models with commercial
use. The converted game files are committed; the raw GLB is not.

## Original Spire architectural surfaces (2026-11-03)

`Art/textures/make_spire_surfaces.py` authors `T_SB_SpireSurfaceMasks.png` from seeded numerical noise,
without source photographs or external textures. `Tools/create_spire_surfaces.py` builds the world-projected
`M_SB_SpireSurface` and `MI_SB_SpireAlloy`, `MI_SB_SpireInset`, `MI_SB_SpireDeck` under
`/Game/Shieldbreak/Art/Spire`. The packed colour/roughness/height texture and shader are Shieldbreak originals.

## Original Spire induction condenser V2 (2026-11-03)

`Art/blender/build_spire_hero.py` authors `SM_SB_Kit_CondenserV2`, including the iris, swept vanes, curved conduits,
retainers and practical housings. It is original scripted geometry with no external model or texture source.
The new `SpireBronze` and `SpireLamp` palette materials are also originals. Source FBX/report are under
`Art/Export/MapKit`; the imported mesh is `/Game/Shieldbreak/Art/MapKit/SM_SB_Kit_CondenserV2`.
Claude's earlier `SM_SB_Kit_Condenser` and its authoring source are retained.

## Original Spire ceiling framework (2026-11-03)

Alloy ribs, inset webs, longitudinal spines and recessed lamp housings are original scripted geometry from
`Art/build_spire_architecture.py` and the shared standard-Python mesh helper. Source OBJ files and the dimension
manifest are in `Art/Export/SpireArchitecture`; four imported meshes live under `/Game/Shieldbreak/Art/Spire`.
They use the original Spire surface materials above, without external models or textures.

## Original shield-hit material (2026-10-27)

`/Game/Shieldbreak/Art/Materials/M_SB_ShieldImpact` is an original procedural
additive Fresnel material created by `Tools/create_shield_material.py`.
No external textures, models or generation service are used. It renders short
shield/overshield impact pulses over the existing character and armor meshes.

## Original Spire modules (2026-10-27)

Collector fin, service panel and segmented lift collar authored for Shieldbreak
with `Art/build_spire_modules.py`; generated source is in `Art/Export/Spire`.
Imported assets: `/Game/Shieldbreak/Art/Spire/SM_SB_Spire_Collector`,
`SM_SB_Spire_ServicePanel`, `SM_SB_Spire_LiftCollar`. No third-party mesh,
texture or paid generation service used. These reuse Shieldbreak's existing
world/surface materials. See `SPIRE_ART_PASS.md` for placement and limitations.

## Sources

| Source | Publisher | License | Where it lives |
|---|---|---|---|
| Shieldbreak originals: menu music (`Art/audio/make_music.py`), textures, weapon/armor/environment meshes (`Art/blender/`) | Shieldbreak (synthesized/scripted from scratch, no samples) | Ours | `Art/Export/`, imported to `/Game/Shieldbreak/Art/` |
| Modular Sci-Fi MegaKit, free Standard edition (itch.io `quaternius.itch.io/modular-sci-fi-megakit`, fetched by `Tools/GetSciFiKit.ps1`) | Quaternius | CC0 1.0 (public domain; credit given as a courtesy) | 27 pieces converted by `Art/blender/build_scifi_kit.py` to `Art/Export/SciFiKit`, imported with the kit's trim-sheet textures to `/Game/Shieldbreak/Art/SciFiKit` (material `M_SB_Trim`) |
| Poly Haven texture scans `blue_metal_plate`, `metal_plate`, `metal_plate_02` (polyhaven.com, 2K, fetched by `Art/textures/make_keel_surfaces.py`) | Poly Haven (Rob Tuytel and others) | CC0 1.0 (public domain) | Packed into `Art/Export/Textures/T_SB_Keel*Masks.png` (wear, roughness and height only; tinted in game), materials in `/Game/Shieldbreak/Art/Keel` |
| Electric Dreams Env (Fab, Epic's free UE 5.8 sample; Megascans rocks, cliffs, plants and surfaces) | Epic Games / Quixel | Fab Standard License, Epic content for Unreal Engine projects | Copied locally by `Tools/GetScanArt.bat` to `Content/Megascans` and `Content/MSPresets` (not in git); materials built from them in `/Game/Shieldbreak/Art/Scan` |
| Lyra Starter Game (Fab listing `93faede1-4434-47c0-85f1-bf27c0820ad0`, UE 5.8 build, published 2026-09-30) | Epic Games | Fab Standard License, "UE-Only Content": licensed for use only in Unreal Engine-based products | `Content/Characters/Heroes/`, `Content/Weapons/`, `Content/Effects/`, `Content/Audio/`, `Content/PhysicsMaterials/` |

Phase 1 note: the assets were copied file-for-file from the Lyra download **at their original Lyra
paths** (`/Game/Characters/...`, `/Game/Weapons/...`, etc.) instead of being migrated under
`/Game/Shieldbreak/Imported/Lyra/`. Unreal assets reference each other by package path, so keeping the
paths means nothing had to be re-saved in the editor (this PC has 8 GB RAM and cannot comfortably open
Lyra). They can be moved later inside the editor with redirector fix-up.

Removed after copying (not needed, saves Git LFS space): `Weapons/Healthpack`, `Weapons/Tests`,
`Weapons/Spawnpad`, `Audio/Sounds/Music`, `Audio/Blueprints`.

Verified with `Tools/CheckImports.bat` (headless `Tools/check_imported_assets.py`): **1,512 meshes,
skeletons, animations, Niagara systems and sounds, 0 load failures.**

### Things that do NOT work outside Lyra (ignore them)
Lyra Blueprints and data assets that depend on Lyra C++ (`/Script/LyraGame`, GAS gameplay abilities and
effects) load with errors and must not be used: `Weapons/B_Weapon`, `Weapons/GA_*`, `Weapons/*/B_*`,
`Weapons/*/ID_*`, `Weapons/*/WID_*`, `Weapons/*/GE_*`, `Characters/Heroes/Mannequin/Animations/ABP_*`
(the Lyra anim blueprints), `.../Animations/LinkedLayers/*`, `.../Animations/AnimModifiers/*`,
`Effects/Blueprints/*`. Anim notifies inside montages that point at Lyra classes are simply skipped.

Plugins the content uses (all ship with UE 5.8): Niagara, MetaSound, ControlRig, IKRig,
AnimationWarping, AnimationLocomotionLibrary, AudioModulation (only `Audio/Modulation` control buses).

## Exact paths for the C++ hookup

### Characters
| What | Path |
|---|---|
| Skeleton | `/Game/Characters/Heroes/Mannequin/Meshes/SK_Mannequin.SK_Mannequin` |
| Body mesh (male) | `/Game/Characters/Heroes/Mannequin/Meshes/SKM_Manny.SKM_Manny` |
| Body mesh (female) | `/Game/Characters/Heroes/Mannequin/Meshes/SKM_Quinn.SKM_Quinn` |
| Physics asset | `/Game/Characters/Heroes/Mannequin/Rig/PA_Mannequin.PA_Mannequin` |
| Mannequin material | `/Game/Characters/Heroes/Mannequin/Materials/M_Mannequin.M_Mannequin` (instances in `Materials/Instances/Manny`, `/Quinn`) |

Locomotion (`/Game/Characters/Heroes/Mannequin/Animations/Locomotion/Rifle/`, prefix `MM_Rifle_`):
`Idle_Hipfire`, `Idle_ADS`, `Jog_Fwd`, `Jog_Bwd`, `Jog_Left`, `Jog_Right` (+ `_Start`/`_Stop`/`_Pivot`),
`Walk_Fwd/Bwd/Left/Right`, `Crouch_Idle`, `Crouch_Walk_Fwd/Bwd/Left/Right`, `Jump_Start`,
`Jump_Start_Loop`, `Jump_Apex`, `Jump_Fall_Loop`, `Jump_Fall_Land`, `Jump_RecoveryAdditive`,
`TurnLeft_90/180`, `TurnRight_90/180`.
Same set exists under `.../Locomotion/Unarmed/` (prefix `MM_Unarmed_`) and `.../Locomotion/Pistol/`.
Blend spaces: `.../Locomotion/Rifle/BS_MM_Rifle_Jog_Leans`, `BS_MM_Rifle_Crouch_Walk`,
`.../Locomotion/Unarmed/BS_MM_Unarmed_Jog_Walk`.
Aim offsets: `/Game/Characters/Heroes/Mannequin/Animations/AimOffsets/AO_MM_Rifle_Idle_Hipfire`,
`AO_MM_Rifle_Idle_ADS`, `AO_MM_Rifle_Crouch_Idle`, `AO_MM_Pistol_Idle_ADS`, `AO_MM_Unarmed_Idle_Ready`.

Action montages (`/Game/Characters/Heroes/Mannequin/Animations/Actions/`):
`AM_MM_Rifle_Melee`, `AM_MM_Pistol_Melee`, `AM_MM_Shotgun_Melee`, `AM_MM_Rifle_GrenadeToss`,
`AM_MM_Death_Front_01..03`, `AM_MM_Death_Back_01`, `AM_MM_Death_Left_01`, `AM_MM_Death_Right_01`,
`AM_MM_HitReact_{Front,Back,Left,Right}_{Lgt,Med}_01` (+ `Front_Lgt_02..04`, `Front_Med_02`, `Front_Hvy_01`).

### Weapons
| Weapon | Skeletal mesh | Static mesh | Character montages | Weapon montages |
|---|---|---|---|---|
| Rifle | `/Game/Weapons/Rifle/Mesh/SK_Rifle` | `/Game/Weapons/Rifle/Mesh/SM_Rifle` | `/Game/Weapons/Rifle/Animations/AM_MM_Rifle_{Fire,Reload,Equip,DryFire}` | `AM_Weap_Rifle_{Fire,Reload}` |
| Pistol | `/Game/Weapons/Pistol/Mesh/SK_Pistol` | `/Game/Weapons/Pistol/Mesh/SM_Pistol` | `/Game/Weapons/Pistol/Animations/AM_MM_Pistol_{Fire,Reload,Equip,DryFire}` | `AM_Weap_Pistol_{Fire,Reload}` |
| Shotgun | `/Game/Weapons/Shotgun/Mesh/SKM_Shotgun` | `/Game/Weapons/Shotgun/Mesh/SM_Shotgun` | `/Game/Weapons/Shotgun/Animations/AM_MM_Shotgun_{Fire,Reload}` | `AM_Weap_Shotgun_{Fire,Reload}` |
| Grenade | — | `/Game/Weapons/Grenade/Mesh/SM_grenade` | `AM_MM_Rifle_GrenadeToss` (above) | — |

Sockets and bounds (read with `Tools/ListSockets.bat`, 2026-10-21):

| Mesh | Sockets | Bounds (local) |
|---|---|---|
| `SM_Rifle` | **none** (static meshes carry no sockets) | X -3.2..2.8, **Y -44.8..52.3** (barrel along +Y, muzzle near Y=52), Z -18.1..10.9 |
| `SM_Pistol` | none | X -2.6..2.6, **Y -12.1..12.1**, Z -12.8..5.6 |
| `SM_Shotgun` | none | X -9.4..9.4, **Y -38.2..34.1**, Z -22.4..8.5 |
| `SM_grenade` | none | X -4.5..4.5, Y -4.3..4.3, Z -0.2..15.6 |
| `SK_Rifle` | `Muzzle` (bone `Barrel`, +31.3 X), `ShellEject`, `ShellEject_0` | barrel bone points +X in bone space |
| `SK_Pistol` | `Muzzle` (bone `Barrel`, +12.0 X), `ShellEject` | |
| `SKM_Shotgun` | `Muzzle` (bone `Barrel`, +4.6 X), `ShellEject`, `ShellEject_0` | |
| `SKM_Manny` | `weapon_r_muzzle` (bone `weapon_r`, offset (45, 0, 25)), `foot_r_Socket`, `foot_l_Socket` | |

So: the static weapon meshes point down **+Y**, and their muzzle is at the +Y end of the bounds. Lyra holds
guns by attaching to the mannequin's **`weapon_r` bone** (there is no `weapon_r` socket on the mesh,
only the bone). For a muzzle on the static meshes use `(0, Bounds.Max.Y, ~0)` in mesh space, or switch to
the `SK_*` meshes and their `Muzzle` socket.

### Mannequin materials and team colors
(read with `Tools/ListSockets.bat`, 2026-10-21)

| Mesh | Slot 0 | Slot 1 |
|---|---|---|
| `SKM_Manny` | `M_torso` → `MI_Manny_02_Blue` | `M_HeadLegs` → `MI_Manny_01_Blue` |
| `SKM_Quinn` | `Quinn_01` → `MI_Quinn_01_Blue` | `Quinn_02` → `MI_Quinn_02_Blue` |

All of them derive from `/Game/Characters/Heroes/Mannequin/Materials/M_Mannequin`. Its **vector parameters**
are `TeamColor` (the armor base color; Blue instances use (0.055, 0.36, 0.97)), `EmissiveColor`,
`EmissiveColor2`, `EmissiveColor3` (the glowing strips; blue/cyan on the `_02` and Quinn instances),
`EdgeGlowColor`, `CarbonfiberTint` (0.27 grey) and `HitPosition0`.

To tint a team, set **`TeamColor`** and the three **`EmissiveColor*`** parameters on dynamic instances of
both slots. Ready-made red and blue instances also exist: `Materials/Instances/Manny/MI_Manny_0{1,2}_{Red,Blue}`
and `Materials/Instances/Quinn/MI_Quinn_0{1,2}_{Red,Blue}` (plus neutral `MI_Manny_01`, `MI_Manny_02`), so
`SetMaterial` with the `_Red` instances is the simplest option.

### Effects (Niagara)
| Use | Path |
|---|---|
| Muzzle flash (rifle) | `/Game/Effects/Particles/Weapons/NS_WeaponFire_MuzzleFlash_Rifle` |
| Generic weapon fire (flash + tracer + shell) | `/Game/Effects/Particles/Weapons/NS_WeaponFire` |
| Tracer | `/Game/Effects/Particles/Weapons/NS_WeaponFire_Tracer` (shotgun: `NS_WeaponFire_Tracer_Shotgun`) |
| Shell eject | `/Game/Effects/Particles/Weapons/NS_WeaponFire_ShellEject` |
| Impacts | `/Game/Effects/Particles/Impacts/NS_ImpactConcrete`, `NS_ImpactGlass`, `NS_ImactSparksCharacter` (sic), `NS_ImpactDecals` |
| Grenade | `/Game/Effects/Particles/Explosion/NS_Grenade_Explosion`, `NS_Grenade_Trail` |
| Death | `/Game/Effects/Particles/Impacts/NS_DeathCubes` |
| Spawn-in | `/Game/Effects/Particles/Environmental/NS_CharacterSpawnIn` |
| Damage direction (screen) | `/Game/Effects/Camera/Damage/NS_Screen_DamageDirection` |
| Footsteps / dash | `/Game/Effects/Particles/Footsteps/NS_Footsteps`, `/Game/Effects/Particles/Environmental/NS_CharacterDash` |
| Pickup pad | `/Game/Effects/Particles/Item/NS_GunPad`, `NS_GunPad_Pickup` |

Lyra's Niagara systems expose user parameters (tracer end points, impact normals, etc.); inspect them with
`UNiagaraComponent::GetOverrideParameters()` before relying on names.

### Audio (MetaSound sources, play with `UGameplayStatics::PlaySoundAtLocation`)
| Use | Path |
|---|---|
| Rifle fire | `/Game/Audio/Sounds/Weapons/Rifle/MSS_Weapons_Rifle_Fire` (alt: `/Game/Audio/Sounds/Weapons/Rifle2/MSS_Weapons_Rifle2_Fire`, preset `/Game/Audio/MetaSounds/sfx_Weapon_SemiAutomaticRifle_nl_metaPreset`) |
| Pistol fire | `/Game/Audio/Sounds/Weapons/Pistol/MSS_Weapons_Pistol_Fire` |
| Shotgun fire | `/Game/Audio/Sounds/Weapons/Shotgun/MSS_Weapons_Shotgun_Fire` |
| Grenade explosion | `/Game/Audio/Sounds/Explosions/MSS_Explosions_Grenade` (or `/Game/Audio/MetaSounds/sfx_Weapon_GrenadeExplosion_nl_meta`) |
| Grenade bounce | `/Game/Audio/MetaSounds/sfx_Weapon_GrenadeImpact_nl_meta` |
| Melee swing / hit | `/Game/Audio/MetaSounds/sfx_MeleeWhoosh_nl_meta_Preset`, `sfx_Weapon_MeleeImpact_nl_meta` |
| Bullet impacts | `/Game/Audio/MetaSounds/sfx_ImpactDefault_nl_meta_Preset`, `sfx_ImpactCharacter_nl_meta_Preset`, `sfx_ImpactGlass_nl_meta_Preset` |
| Whiz-bys | `/Game/Audio/MetaSounds/sfx_WhizBys_nl_meta` |
| Zoom in/out | `/Game/Audio/MetaSounds/sfx_ZoomIn_nl_meta_Preset`, `sfx_ZoomOut_nl_meta_Preset` |
| More | `/Game/Audio/Sounds/{Weapons,Impacts,Explosions,WhizBys,Movement,Footsteps,UI,Grenade,SFX}/` |

## Git LFS budget
The imported content is about 1.45 GB of `.uasset` files in Git LFS. GitHub Free includes 10 GiB of LFS
storage and 10 GiB of download bandwidth per month, so each full clone with LFS costs ~1.45 GB of that.
Cloud sessions that only need the code should clone with `GIT_LFS_SKIP_SMUDGE=1`.

## Grenade pass (2026-11-05)

`SM_SB_FragGrenade` is original (`Art/blender/build_grenade.py`). The explosion's materials (`M_SB_FXFire`, `M_SB_FXSmoke`,
`M_SB_Scorch`, built by `Tools/create_grenade_fx_materials.py`) are ours; they sample two Lyra Starter Game textures,
`/Game/Effects/Textures/Flipbooks/T_Explosion_Areal_E64` and `/Game/Effects/Textures/General/Good64x64TilingNoiseHighFreq`.

## Keel window views (2026-12-30)

The opt-in `M_SB_KeelPhotoSpace` material and textures are in Git LFS. For re-import,
`Tools/DownloadSpacePhotos.ps1` fetches the originals into `Art/Export/Textures/Space/`.

- `T_SB_SpaceStars` uses the 8K celestial map from [Deep Star Maps 2020, SVS 4851](https://science.nasa.gov/svs/deep-star-maps-2020/).
  NASA Goddard Scientific Visualization Studio, Ernie Wright (USRA). Catalogue data include
  Gaia DR2 (Gaia team/ESA), Hipparcos-2 and Tycho-2. The texture is the NASA rendering.
- `T_SB_SpacePlanet` uses [Cassini's cylindrical map of Jupiter, PIA07782](https://www.jpl.nasa.gov/images/pia07782-cassinis-best-maps-of-jupiter-cylindrical-map/).
  Credit NASA/JPL/Space Science Institute. Resized to 4096 by 2048 for mipmaps.
- `T_SB_SpaceMoon` uses the 4K LRO wide-angle colour mosaic from [CGI Moon Kit, SVS 4720](https://science.nasa.gov/svs/cgi-moon-kit/).
  NASA Goddard Scientific Visualization Studio, Ernie Wright (USRA), with LROC data from NASA/GSFC/Arizona State University.

The [SVS FAQ](https://science.nasa.gov/svs/svs-faq/) permits redistribution of its public-domain renderings.
Jupiter is used under the [JPL image policy](https://www.jpl.nasa.gov/jpl-image-use-policy/).
No endorsement is implied.
