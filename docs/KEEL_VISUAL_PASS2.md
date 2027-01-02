# Keel visual pass 2

Pass 2 is on by default. Launch with `-SBNoKeelPass2` to restore the Gate 1 look with
the same rough-fix and Lumen settings. No reimport is needed. **Visual acceptance and FPS
measurements are pending.**

## Four changes

All RGB values below are linear. The goal is to separate both armour values from their
background while keeping the amber visor and suit trim distinct.

| Surface | Change | Readability and cost |
|---|---|---|
| Graphite wall plates | Move the four panels’ shared `M_AlienHull` tint from (0.082, 0.085, 0.099) to (0.104, 0.108, 0.122). Raise roughness from 0.41–0.52 to 0.46–0.56. | The lighter background should separate black shoulders from the wall. Broader highlights should help keep white plates distinct under lamps. The same single wall material covers all four variants. Recesses, cover faces and ceilings keep their darker values. |
| Brushed steel | On the command canopy, raise minimum roughness from 0.20 to 0.41 and reduce scan contrast from 1.15 to 0.55. On the torn ribs and catwalk trusses, change 0.21 to 0.41 and 1.18 to 0.55 respectively. Keep the maxima at 0.48 and 0.44. | The existing steel slots retain tighter highlights than the wall field. Less grain and fewer sharp glints should help white silhouettes read against the bridge and Breach structure. Only two scalar values change per existing steel instance. |
| Bridge trim | Both legacy team slots use silver (0.44, 0.44, 0.44) at roughness 0.45. Keep the existing strip strength and neutral slot. | Both bridges use the same legacy `red` block style. Equal trim removes the misleading team tint and coloured bounce while reusing the same strip groups. The old full-colour diagnostic requires both `-SBNoKeelPass2` and `-SBKeelTeamTrim`. **Loop 3 (2027-01-02):** both slots are now amber at 44%, same strength and roughness. |
| Wall and column seams | Replace the saturated blue wall-foot line with pearl (0.125, 0.115, 0.145) at roughness 0.45. Share that material with the deck and tall columns’ `M_ShellGlowBlue` slots. | Quieter lines at torso height should draw less attention from armour edges. The existing wall-line material also drives the column seams at its usual strength of 4. Missing slots are skipped. `-SBKeelPurpleLines` keeps the old purple wall line and authored columns. |

The trim audit also found blue/cyan architectural lights elsewhere in the shell kit and
red-orange and blue paint in the 01/02 bridge decal assets. Those fixtures and number
decals remain unchanged. This pass leaves space windows, `KeelShippingSpace`, player
materials, HUD and lighting settings alone.

## Frame budget

The target is **0 FPS loss**. The arena sets these values once during construction.
There are no new meshes, light sources, translucent surfaces, material sets, shader
samples, per-frame updates or changes to layout or collision. The lowest adjusted
roughness is 0.41, above both the 0.38 [Lumen trim](KEEL_FPS_RECOVERY.md) and the
0.40 default with that trim disabled. A custom reflection cutoff can invalidate this
comparison. Only a paired run can establish the frame-rate result.

The wall and seam changes require the scanned shell and local pack kit. Use the same
packs on both sides of the comparison and check the log for `Keel shell kit:`.
The steel changes use the existing depth pieces. With `-SBNoKeelRoughFix`, Pass 2
still uses one shared wall override with the new tint and roughness, inheriting the
source scan contrast instead of the rough fix’s 0.20. Disabling both restores the
source wall material. `-SBNoKeelFpsTrim` only affects the separate Lumen comparison.

## Paired desktop check

After building the integrated editor, run from the checkout root. The requested
`MeasureKeelWindows.ps1 -Case pass2` refers to the **pass2** case. The
[Gate 1 script](../Tools/MeasureKeelWindows.ps1) exposes `-Mode Pass2` and has no
`-Case` parameter. This command runs both cases in alternating order.

```powershell
powershell -ExecutionPolicy Bypass -File Tools\MeasureKeelWindows.ps1 -Mode Pass2 -Runs 3 -ArmorShots
```

1. Compare `pass2` (default) with `nopass2` (only `-SBNoKeelPass2`). Both use the same
   Keel Slayer URL, `-SBSelfTest`, 1920×1080 fixed view and window selection. The armour
   pairs appear after the timed view.
2. Use the `Tag` column in `Saved\Logs\Keel-Pass2-<timestamp>\runs.csv` to pair
   `Saved\Screenshots\Shots\keel_<tag>_*.png`. Inspect `37_armor_deck` for column seams
   crossing suits, `38_armor_trench` for lost black helmet and shoulder edges, and
   `39_armor_bridge` for clipped white plates and visible amber visors. Check the wall
   panels in 7 and 18, canopy in 13 and 18, and Breach steel and columns in 22 and 23.
3. Compare `CleanMedian`, `Low1PctMed` and `GpuMs` in `medians.csv`. Repeat noisy
   pairs or missing captures. Check both engine logs for matching instance counts.
   See [Keel measuring](KEEL_MEASURING.md) for screenshot comparison and noise flags.
4. Also alternate three four-bot runs per case. The script’s `-Mode Bots` measures
   only the default. For a paired check use the same editor executable and project
   with the arguments below, appending `-SBNoKeelPass2` on alternate launches.
   Record the four-bot average from `Saved\Logs\SelfTest-Filtered.txt` before each
   new launch. Investigate any repeatable regression in either fixture.

```text
"/Engine/Maps/Entry?Map=Keel?Mode=Slayer" -game -log -SBSelfTest -windowed -ResX=1280 -ResY=720 -ForceRes -SBTestFilter="Bot match sanity"
```
