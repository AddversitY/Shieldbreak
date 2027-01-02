# Keel Loop 4 Sightlines & Capture HUD Polish (`L4-T3`)

Opt-in, default-OFF layout breathing room for Keel's bridge side-door exits and interior bridge helm consoles, plus suppression of the centered `RESPAWN IN N` countdown text during automated artifact/clean screenshot captures.

## 1. Opt-in Flag & Replication (`-SBKeelLoop4Sightlines`)

- **Flag:** `-SBKeelLoop4Sightlines` (default **OFF**).
- **Replicated bit:** `SBKeelBit_Loop4Sightlines = 1u << 7` in `Source/Shieldbreak/Game/ShieldbreakKeelLayout.h`, read in `ShieldbreakKeelLayout::FromCommandLine()` (`Source/Shieldbreak/Game/ShieldbreakArena.cpp`).
- **Default parity:** When `-SBKeelLoop4Sightlines` is omitted, `KeelLayoutFlags` stays `0x7F` (replicated `0x8000007F`), and default Keel collision, geometry, cladding, mesh offsets, and self-tests remain 100% identical to Loop 3.
- **Network parity when enabled:** Passing `-SBKeelLoop4Sightlines` on the server sets bit 7 (`0xFF`, replicated `0x800000FF`) via `AShieldbreakGameState::SetKeelLayoutFlags`, so all connected clients sync via `SyncKeelLayoutFlags` -> `ApplyKeelLayoutFlags` and build identical collision and dressing.
- **FPS cost:** `0.0 FPS` (identical block count, identical cladding panel count, identical `KeelShell_BridgeConsole` / plinth instance count, zero new lights or materials).

## 2. Geometry Changes (Symmetric Across `±X` and `±Y`)

Applied in `ShieldbreakArenaPrivate::ApplyLoop4Sightlines` (`Source/Shieldbreak/Game/ShieldbreakArena.cpp`) only when `SBKeelBit_Loop4Sightlines` is set:

| Target (4 mirrored blocks) | Loop 3 Default (`-SBKeelLoop4Sightlines` OFF) | Loop 4 Opt-In (`-SBKeelLoop4Sightlines` ON) | Effect |
| --- | --- | --- | --- |
| **Exterior bridge side-door baffle** (B4 ON, default) | `\|X\| = 3190..3390`, `\|Y\| = 1150..1970`, `Z = 350..560` (size `200 × 820 × 210`, center `(±3290, ±1560, 455)`) | `\|X\| = 3190..3390`, `\|Y\| = 1370..1970`, `Z = 350..560` (size `200 × 600 × 210`, center `(±3290, ±1670, 455)`) | Trims `220 cm` off the inboard edge (`120 cm` past the `1250` inner door jamb). Opens **34.8%** diagonal deck sightline in `27_hero_door_out` (up from 9.0%) while staying flush with the band wall at `\|Y\| = 1970` and keeping two `300 cm` cladding panels (`RoundToInt(600 / 400) = 2`). |
| **Exterior bridge side-door crate** (`-SBNoKeelB4` fallback) | `\|X\| = 3100..3400`, `\|Y\| = 1300..1600`, `Z = 350..480` (size `300 × 300 × 130`) | `\|X\| = 3100..3400`, `\|Y\| = 1450..1750`, `Z = 350..480` (size `300 × 300 × 130`) | Shifts `150 cm` outboard, opening a 44.1% inboard diagonal lane while preserving the 1:1 `SM_SB_Kit_AlienPlinth_300x300x130` mesh and `\|Y\| = 1500` cover. |
| **Interior bridge helm console** (B1 ON, default) | `\|X\| = 4370..4570`, `\|Y\| = 600..900`, `Z = 350..460` (size `200 × 300 × 110`, center `(±4470, ±750, 405)` + `-12 cm` mesh-only curb nudge) | `\|X\| = 4290..4490`, `\|Y\| = 600..900`, `Z = 350..460` (size `200 × 300 × 110`, center `(±4390, ±750, 405)`, `0 cm` mesh nudge) | Pulls `80 cm` inboard in `\|X\|` off the B1 overwatch stairs (`\|X\| = 4600..4900`). Expands collision gap to the stair stringer from `30 cm` to **`110 cm`** (walkable for an `80 cm`-diameter standing capsule) and opens a **`69.5 cm`** visual gap between the console rear lip (`4509`) and the stair curb (`4578.5`), while keeping mesh and collision centered. |
| **Interior bridge helm console** (`-SBNoKeelB1` fallback) | `\|X\| = 4400..4600`, `\|Y\| = 600..900`, `Z = 350..460` | `\|X\| = 4400..4600`, `\|Y\| = 550..850`, `Z = 350..460` | Pulls `50 cm` inboard in `\|Y\|`, widening clearance to the legacy window-side stairs (`\|Y\| = 1100..1400`) from `200 cm` to `250 cm`. |

## 3. Clearance, Sightline & Spawn-Peek Verification (Analytical)

Verified against `ShieldbreakMapsData.cpp`, `ShieldbreakArena.cpp`, and `ShieldbreakKeelTraversalSteps.cpp` (`CapsuleRadius = 40 cm`, `CapsuleHalfHeight = 92 cm`, `NavGridStep = 300 cm`):

| Check | Requirement | Value with `-SBKeelLoop4Sightlines` (B1–B5 ON) | Status |
| --- | --- | --- | --- |
| Bridge side-door apron (`\|X\| = 3870`, `\|Y\| = 1250..1750`) | `>= 280 cm` | **`480 cm`** (`3870` to baffle `3390`) | Pass |
| Flank band-wall door apron (`\|X\| = 2300..2800`, `\|Y\| = 1970`) | `>= 280 cm` | **`390 cm`** (`2800` to baffle `3190`) | Pass |
| Bridge–Dock door apron (`\|X\| = 4200..4700`, `\|Y\| = 1970`) | `>= 280 cm` | **`800 cm`** (`1700` apron edge to console `900`) | Pass |
| `27_hero_door_out` open diagonal lane (`(-4550, 1500, 520)`) | ~35–40% | **`34.8%`** of projected doorway (`[1073.5, 1370]` of `[1073.5, 1926.5]`) | Pass |
| Cross-mid spawn-peek (`(±4200, ±1500, 506)` -> `(0, ±1500, 506)`) | Screened | Hits baffle at `\|Y\| = 1500` (`130 cm` inside `[1370, 1970]`) | Pass |
| Enemy window -> side-door peek (`(∓3900, ±900, 506)` -> `(±4200, ±1500, 506)`) | Screened | Hits baffle at `\|Y\| = 1432.6` (`62.6 cm` inside `[1370, 1970]`) | Pass |
| Bridge console to B1 stair stringer (`\|X\| = 4600`) | Clear / spacious | **`110 cm`** block gap; **`69.5 cm`** lip (`4509`) to curb (`4578.5`) | Pass |
| Bridge console to window wall (`\|X\| = 3930`) | Unblocked lane | **`360 cm`** open deck | Pass |
| Bridge console to flag sweep (`\|X\| = 4300`, `Y = -500..500`, `r = 40`) | Clear (`\|Y\| > 540`) | **`60 cm`** margin (`\|Y\| = 600`) | Pass |
| Bridge console to dock entry sweep (`\|X\| = 4450`, `\|Y\| = 1000..2200`, `r = 40`) | Clear (`\|Y\| < 960`) | **`60 cm`** margin (`\|Y\| = 900`) | Pass |
| Bridge corner spawns (`(±4650, ±1750, 350)`) & overwatch spawns (`(±5000, 0, 700)`) | Clear | `850 cm` and `960 cm` from consoles | Pass |
| Bot nav grid (`300 cm` step) | No lost spine | Opens `(±3300, ±1200, 350)` (`170 cm` from baffle) and keeps `(±4200, ±600/±900, 350)` (`90 cm` from console) | Pass |
| Mirror symmetry across `X = 0` | Exact | All 4 quadrants constructed via `KeelBounds(±1, ±1, ...)` | Pass |

> **Self-test note for opt-in runs:** `Source/Shieldbreak/Test/ShieldbreakKeelTraversalSteps.cpp` lines 427 and 436 assert the Loop 3 hardcoded B1 console center `(4470, 750, 405)` and B4 baffle box `(3290, 1560, 455) / (200, 820, 210)`. Default runs (flag OFF) are unaffected; if desktop CI runs `-SBTestFilter=traversal -SBKeelLoop4Sightlines`, those two coordinate assertions should branch on `SBKeelBit_Loop4Sightlines`.

## 4. HUD Respawn Suppression During Captures

In `Source/Shieldbreak/UI/ShieldbreakHUD.cpp` (`AShieldbreakHUD::DrawRespawn`), the centered `RESPAWN IN %d` label is now gated behind the same capture flag check used by `DrawHUD()` for the controls panel:

```cpp
static const bool bSuppressRespawnForShots = FParse::Param(FCommandLine::Get(), TEXT("SBArtifactShots"))
	|| FParse::Param(FCommandLine::Get(), TEXT("SBCleanShots"));
```

When either `-SBArtifactShots` or `-SBCleanShots` is present, `DrawRespawn` returns early so showcase captures (`a01`–`a12` and clean hero/traversal shots) never stamp a respawn countdown across the center of the frame. Normal gameplay is unchanged.

## 5. Desktop Verification Commands (Pending Desktop Build)

Not yet compiled or executed in UE 5.8.4 on `DESKTOP-888HMR5`. Once built with `-MaxParallelActions=2`:

```text
# 1. Default parity (flag OFF): must match Loop 3 bitmask 0x7F and pass all traversal + self-tests
"/Engine/Maps/Entry?Map=Keel?Mode=Slayer" -game -windowed -ResX=1920 -ResY=1080 -log -SBSelfTest -SBTestFilter=traversal

# 2. A/B hero shots (27_hero_door_out, 18_hero_overwatch, 21_hero_canopy, 26_hero_door_in)
"/Engine/Maps/Entry?Map=Keel?Mode=Slayer" -game -windowed -ResX=1920 -ResY=1080 -log -SBSelfTest -SBHeroShots -SBCleanShots -SBShotTag=l4sight_off
"/Engine/Maps/Entry?Map=Keel?Mode=Slayer" -game -windowed -ResX=1920 -ResY=1080 -log -SBSelfTest -SBHeroShots -SBCleanShots -SBShotTag=l4sight_on -SBKeelLoop4Sightlines

# 3. Artifact tour clean HUD check (confirm no RESPAWN IN N on a01..a12)
"/Engine/Maps/Entry?Map=Keel?Mode=Slayer" -game -windowed -ResX=1920 -ResY=1080 -log -SBSelfTest -SBTestFilter=artifact -SBArtifactShots -SBShotTag=l4hud_check

# 4. Network flag parity check with -SBKeelLoop4Sightlines passed on listen server only
# Verify client logs "KeelLayoutFlags synced from server: 0x800000FF" and matching geometry CRC under -SBKeelFlagParityTest
```
