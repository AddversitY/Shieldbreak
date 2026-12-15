# t_adffacbc run #99 — verified one-file pilot; 26 GiB target not met

Only Windows write: `compact.exe /C` received one literal file in retired `Shieldbreak-qa-f48c304`. Both original cards were reread immediately before it; Grip #100 was parked until 09:05 EST and Keel #97 until 08:55 EST, both without an active launch. Windows process snapshots were clear of Unreal, builds, Blender workers and compact before the operation; the two Python matches were identified by command marker and parent chain as `mcp-for-blender.exe` proxies, not renderer workers. The Windows lease and both claims were read as released, never acquired. Ubuntu was the only running WSL distribution; no WSL build process was found and `lsof` returned 1/no output for the exact path. Windows exclusive read opened the file both before and after. No editor or Blender launch, no project or Git edits, no deletion, no other cache or live checkout changes by this task.

## Pilot evidence

* Windows HEAD before/after: `f48c3047c2a64c3b94b6e4c111f31047220da151`; Windows porcelain v1 (with untracked files) stayed empty, `git.exe check-ignore -v` confirmed `.gitignore:4:Intermediate/`, and the path was untracked.
* File and ancestors passed no-reparse checks. The file was regular, unencrypted, ordinary and single-link. Windows file identity `[1513138174,786432,1354407]` and length `2,575,237,088 B` matched. Only the compression bit changed, from attributes `32` to `2080`.
* SHA-256 both times: `04bd66f333765ed829c169f73bd84d1c69e2bb9b5f9389e9bc8108c51a2aa8c5`.
* `compact.exe` exit 0 and one file reported compressed. Native standard allocation `2,575,237,120 → 926,941,184 B`; post-compression native compressed-size API and compact agreed. **1,648,295,936 B of file allocation recovered.**
* No rollback performed. Later rollback requires adequate free space and fresh occupancy checks:

```cmd
compact.exe /U "C:\Users\addve\Documents\ChatGPT\Shieldbreak-qa-f48c304\Intermediate\Build\Win64\x64\ShieldbreakEditor\Development\UnrealEd\SharedPCH.UnrealEd.Project.ValApi.ValExpApi.Cpp20.h.pch"
```

## Physical C: available bytes (GetDiskFreeSpaceExW)

| Sample | Available bytes |
|---|---:|
| Immediately before compact | 24,734,961,664 |
| Compact exit | 26,142,519,296 |
| Post-hash and status check | 23,558,144,000 |
| Passive follow-up #1 | 23,546,097,664 |
| Passive follow-up #2 | 23,546,073,088 |
| Passive follow-up #3 (~08:46:58 EST) | 23,546,073,088 |

The C: reading initially rose by 1,407,557,632 B but fell by 2,584,375,296 B between compact exit and post-verification. No cause is assigned to the volume-wide change, and the file allocation gain is not a sustained volume gain. Stopped on ambiguous/volatile drive-wide headroom; no work on `18341cb`, `v11-base`, `v11-ad69`, or `v11b`. Last reading was **4,371,214,336 B short of 26 GiB**, only **2,071,236,608 B above the unchanged 20 GiB floor**. This is not runtime clearance. Both original cards retain independent gates, including sustainable disk and commit headroom, lease/process/build checks and quiet/telemetry.

## Raw WSL evidence

Directory: `/home/addversity/projects/Shieldbreak-fps-precision/qa-capacity/` (detached `c91559ef1c7d29367ad0064d3cd1bf9396abd9c8`). Evidence file SHA-256:

* `qa-capacity-f48c304-pilot-preflight.log`: `0b31a99d07f2f2227822799eba766890f285c06d6a921da46f76ac3da1529dc1`
* `qa-capacity-f48c304-pilot.log`: `fd2177632f60a646f154cdcf8ab38400b71e65f2291ad8782772af402a79822c`
* `qa-capacity-postpilot-stability.log`: `eadb135551ab350ab46261bdbea5078856eaa5416d6a9813d1158d8b7c516f26`
