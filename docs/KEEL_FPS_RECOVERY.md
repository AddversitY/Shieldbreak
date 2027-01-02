# Keel fixed-view FPS recovery (2026-12-28)

Written in the cloud on 2026-12-28. The trim was built and measured on the desktop on 2026-12-30 (draft #41, `69ef2bef`): 1080p
fixed-view three-run medians 74.5 FPS by default and 71.9 with the trim off ([COORDINATION.md](COORDINATION.md)).

## Why the beauty pass got slower

Numbers from `playtests/2026-12-23_keel_beauty/README.md`, turned into frame time:

| Run | FPS | Frame | Captured GPU frame |
|---|---|---|---|
| Before | 78.1 | 12.80 ms | 12.73 ms |
| After | 69.5 / 69.7 / 74.1 | 14.39 / 14.35 / 13.50 ms | 12.93-13.05 ms |
| After, old lamps + sky + exposure | 76.0 | 13.16 ms | not recorded |

- **The captured GPU cost is only 0.2-0.3 ms**, about 1-2 FPS. The other 0.5-1.4 ms is not in the captured GPU frames.
  The README notes single runs and uncontrolled desktop load, so part of the drop may be noise.
- **Reflections:** Lumen traces a reflection ray for every pixel below roughness 0.4 (Epic's default). Keel's main hull
  (`MI_SB_KeelMauve`) averages 0.40, so 51% of its texture falls just under the line. The old hull was much the same
  (54%), so this is waste to win back, not the regression itself. What the pass did add under the line: `ShellSteel`
  (0.36) and `ShellPlate` (0.34) on the new panels, pod, plinths and columns, and a rougher deck (0.22 to 0.28), whose
  rays spread more.
- **Lamps:** 10 to 11 ceiling lamps with wider cones. In a rough offline model of the spawn view, lamps covering each
  pixel went from 0.80 to 0.96 on average. Small, and part of the look, so unchanged.
- **Geometry:** the pod went from 1.6k to 129k triangles, the deck column from 0.6k to 54k. Both use Nanite. Unchanged.

## What changed

`AShieldbreakArena::SpawnLighting`, Keel with the shell look and Lumen only. No light, material, mesh or exposure changed.

| Setting | Was | Now | Tune |
|---|---|---|---|
| Max roughness that traces reflections | 0.40 | 0.38 | `-SBKeelReflectRough=` |
| Lumen Scene lighting update speed | 1.0 | 0.5 | `-SBKeelBounceSpeed=` (0.5 to 4) |

`-SBNoKeelFpsTrim` turns both off. The log prints `Keel FPS trim: ...` when they are on.

- **0.38:** the hull's traced share falls from 51% to about 15% (computed from its roughness mask). The deck, armour, steel
  and glass still trace. Lumen fades reflections out near the cut-off, so armour and steel may look slightly softer.
- **0.5:** Keel's lamps are fixed, so bounce light can refresh more slowly. Flash and explosion bounce may lag a little.

## Unreal 5.8 names checked (2026-12-28)

Both settings exist in 5.8 under the names used, so no code changed. Source: Epic's 5.8 C++ reference for
[FPostProcessSettings](https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Runtime/Engine/FPostProcessSettings?application_version=5.8)
(`Engine/Scene.h`). Since compiled with the rest of #41 (2026-12-30).

| Property | Type | Allowed range | Switch |
|---|---|---|---|
| `LumenMaxRoughnessToTraceReflections` | float | 0 to 1 | `bOverride_LumenMaxRoughnessToTraceReflections` |
| `LumenSceneLightingUpdateSpeed` | float | 0.5 and up (slider to 4) | `bOverride_LumenSceneLightingUpdateSpeed` |

## Desktop A/B (needs Vincent's OK to run)

Alternate the two, at least three runs each, with nothing else running, at 1920x1080:

`"/Engine/Maps/Entry?Map=Keel?Mode=Slayer" -game -windowed -ResX=1920 -ResY=1080 -log -SBSelfTest -SBShots -SBHeroShots -SBCleanShots -SBShotTag=trim`

and the same with `-SBNoKeelFpsTrim -SBShotTag=notrim`. Each run logs the fixed-view FPS and a `ProfileGPU` tree: compare
the Lumen reflections and Lumen scene lighting passes.

- Compare views 6, 8, 13 and 23 for lost gloss. If armour looks flat, try `-SBKeelReflectRough=0.39`.
- If more speed is needed, try 0.37 (hull traced share about 4%).
- If GPU time falls but FPS does not, the rest is CPU or background load: capture `stat unit` next.
- Then run the 4-bot Keel match for FPS.

## FPS pass 3 (2027-01-01)

**Built and run on the desktop as part of `5a2840c0` (2027-01-01), before the setting rename below.** It has not been measured on
its own, so no separate gain is claimed. On by default; `-SBNoKeelFpsPass3` turns all of it off. It is separate from
`-SBNoKeelFpsTrim`, `-SBNoKeelRoughFix` and `-SBNoKeelPass2`.

| Change | Was | Now | What could look different |
|---|---|---|---|
| `r.Lumen.TranslucencyVolume.GridPixelSize` | 32 | 64 | Bounce light on glass and smoke is a little coarser |
| `r.Lumen.TranslucencyVolume.TraceFromVolume` | 1 | 0 | Same |
| `r.TranslucencyLightingVolume.Dim` | 64 | 48 | Lamp light on smoke puffs is a little coarser |
| Fan rotors, weapon pickups and power-ups in Lumen's distance field | in | out | They no longer block or bounce light; pickups may look slightly brighter |
| Fan rotors turning while nobody can see them | yes | no | Nothing |

- The first three are meant to match Unreal's own High quality values. The Epic values match the 5.8 reference; the High
  ones come from a copy of an older 5.x `BaseScalability.ini`, so check them in the installed engine.
- They apply only while Keel is loaded and only if they lower the cost, and are put back when Keel unloads. Changing the
  quality setting mid-match replaces them until Keel next loads. The log prints `Keel FPS pass 3: <name> was X, now Y.`
- `r.TranslucencyLightingVolume.Dim` was called `r.TranslucencyLightingVolumeDim` before UE 5.7. The first desktop run read the
  old name, which raised an engine error and held up loading Keel for 3.9 s. The code now uses the new name and tries the old
  one only if the new one does not exist. Same values. Desktop-tested in `7071763b`: the build passed, and the log shows the new
  name and no deprecated-setting error. The 1080p fixed view read 83.5 and 83.5 FPS on that build (the 83.4 median is from
  `5a2840c0`, before the rename).
- Code: the `Keel FPS pass 3` block at the top of `ShieldbreakArena.cpp`, `AShieldbreakArena::TrimKeelPickup`, and the fans
  in `BuildMapArt`.

Measure with `MeasureKeelWindows.ps1 -Mode FpsPass3`, then `-Mode FpsPass3Parts`. The second also tries two candidates that are
**not** in the build because they could change the look:

- `tsr`: `r.TSR.History.ScreenPercentage` 200 to 100. Probably the largest single saving, but fine detail may be softer in motion.
- `sky`: the sky light stops re-capturing the sky. Keel has no visible sky, but its wall brightness has depended on this capture before.
