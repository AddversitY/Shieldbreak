# Feel pass 4: desktop test (2026-12-08)

Claude ran this on DESKTOP-888HMR5 (UE 5.8), 2026-12-08 05:40 to 07:40 UTC. It tests branch
`claude/project-thread-lhufb5` (PR #32) at `8fc59df` (main `a82b871` plus spent casings) against main `a82b871`.
The results and fixes are on branch `claude/project-thread-lhufb5-desktop`.

The runs used the worktree `.claude/worktrees/hungry-ritchie-d938b5`, with the local-only content folders (Custom,
Megascans, Meshes, Modular_Scifi_Mechanic_Base, MSPresets, PhysicalMaterials, StarterBundle) junctioned in from the
main checkout, as in feel pass 3. SK_SB_Soldier2 came from Git (LFS). Builds used `-MaxParallelActions=2`. Nothing
else used Unreal during the run.

## Numbers

| | Baseline (`a82b871`) | Branch as authored (`8fc59df`) | Branch with desktop fixes |
|---|---|---|---|
| Build | succeeded | succeeded, no fixes needed | succeeded |
| Self-test | 208 / 209 | 210 / 211 | **211 / 212** |
| Self-test, 4-bot FPS | 159.5 | 152.6 | 155.6 |
| Keel first-person fixed view FPS (`VisualShots.bat FP`) | 115.1 | 120.9 | 122.8 |

- **Only failure left:** the known `Hands never pass through guns` (Sidearm 3, third-person BR 1; the final run also
  lists Sniper `index_03_l`, as some runs did before).
- **Baseline first run:** 202/207 at 110.1 FPS with the 3 reload "not sampled" checks (the known first-run flake in a
  fresh worktree) and the intermittent bot-match `camera never sits inside a character` (13 frames). The rerun above
  passed both.
- **FPS:** no measurable cost. The differences are desktop noise (the same build gave 110 and 160 FPS on two runs).
- **Casing cost:** a new desktop-only step fires Battle Rifle bursts nonstop for 4 x 12 s, casings on, off, on, off:
  on 162.3 / 164.2 FPS, off 163.5 / 165.9 FPS (average 163.2 vs 164.7). 93 casings thrown, at most 11 alive at once.
  Casings cost nothing measurable. `CasingCost.txt`.

## New checks

- `A Battle Rifle burst throws three casings`: **pass** (3 thrown, 3 in the air), in every run.
- `...and they are gone two seconds later`: **pass** (0 left), in every run.
- `A dead body lies still once it is down (no sliding off on its own)` (new, desktop): **pass**, 7.5-25.8 cm between
  2 and 4 s after a standing soldier is killed. Without the ragdoll fix below it fails: 248 cm and 748 cm.

## Casings: what the shots showed, and the fix

As authored, no casing was ever seen in first person. The test logs where the port is, in camera space: 43.6 cm
forward, 14.1 cm right, 15.3 cm down. That is the trigger's height plus 4 cm, which on these guns (trigger about 7 cm
below the bore) is inside the stock, below the receiver. The first-person gun fills the lower right of the screen
(it is drawn scaled toward the camera, `FirstPersonScale` 0.6), and a case thrown mostly sideways (150-230 cm/s right,
110-180 up) stayed behind the gun and left the screen without ever showing. `fp_casings_as_authored.png` (0.3 s):
none visible; the small orange dots near the crosshair are bullet sparks on the far wall.

Changes in `AShieldbreakWeapon::PlayShotEffects` and `EjectCasing`:

1. **Port:** on the bore line (the muzzle's height above the trigger) plus 1 cm, 3 cm out on the receiver's right face,
   still 0.2 of the trigger-to-muzzle distance ahead of the trigger. Now 43.5 forward, 15.6 right, 9.7 down.
2. **Toss:** mostly up: 200-260 cm/s up, 100-160 right (was 110-180 and 150-230), still 10-40 back. A case rises 20-35
   cm, clears the receiver and the scope, then falls away to the right.

After: `fp_casings_burst_0.2s.png` shows two brass cases climbing past the right of the scope; `fp_casings_0.3s.png`
one still in view right of the scope. They read as brass and their size looks right beside the gun (2.4 cm case).
For the first two or three frames a case is behind the receiver, which is correct for a right-side port seen from
the left. The test now also takes `fp_casings_early` and `fp_casings_burst` shots and logs the port position.

Not looked at: the Sniper and Sidearm casings, and casings in third person (a bot firing). The chase-camera shots in
the ragdoll runs did not happen to catch one.

## Ragdolls in a live bot match: a real bug, now fixed

New desktop-only step (`-SBRagdollWatch -SBTestFilter=Ragdoll`): it follows a bot in a 4-bot Crucible match; when the
bot dies it freezes a side-on camera on the body, shoots it at 0.15, 0.6, 1.5 and 3 s, and logs how far and fast the
pelvis travels and whether the skeleton stretches. `-SBRagdollSolo` instead kills a lone soldier standing still.

**Before the fix, dead bodies slid across the floor on their own and sped up.** In four runs of five deaths each, the
pelvis travelled 1.6 to 20.4 m in 3.2 s, at up to 15 m/s (20 m/s in the solo runs), mostly after the body was already lying flat (it would
slow to 1-2 m/s around 1 s, then accelerate again). `tp_ragdoll_before_1.5s.png` shows a body on its back beside a
crate; at 3 s (`tp_ragdoll_before_3s_gone.png`) it has slid out of the frame (8-10 m). `tp_ragdoll_before_slid_off.png`:
another one gone 10 m to the edge of the frame by 1.5 s.

Narrowing it down (`RagdollWatch-*.txt`):

- `sb.DeathPush 0` (no momentum, no killing-hit push): still 4.6-8.3 m. **Not the feel pass 3 push.**
- A lone soldier killed standing still, no bots: 1.8-22.4 m. Not bots shooting or walking into bodies.
- The pawn and its capsule never moved; the only colliding part was the ragdoll itself (PA_Mannequin, 22 bodies, all
  simulating, friction 0.7, on a floor with friction 0.7).
- Damping (1 linear / 2 angular), a 50 cm/s depenetration cap, pausing the body's animation or zeroing the joint
  drives: no cure (some deaths still went 9-24 m; one body was thrown 6.5 m up).
- **Turning off collision between the ragdoll's own bodies: fixed.** A standing kill crumples 1.1-1.5 m and lies still.

**Fix:** `StartRagdoll` sets the body's response to `ECC_PhysicsBody` to ignore. The ragdoll's bodies (all of that
object type) no longer collide with each other, so PA_Mannequin's overlapping bodies stop pushing one another apart
every frame. The world still blocks them. Side effects: dead bodies don't collide with other dead bodies, and a limb
can pass through the torso.

After (`RagdollWatch-after.txt`, live bot match): bots dying at a run (6.6 m/s) travel 2.3-4.2 m and **come to a
complete stop by 1.5-1.75 s** (pelvis speed 0-3 cm/s after that). `tp_ragdoll_after_0.15s.png` (falling),
`_0.6s.png` (down, on its side) and `_3s.png` (lying flat, still).

**Floaty, launched or stretched?** With the fix: not floaty and not launched; a runner's body skids 2-4 m, which is
about what a 6.6 m/s body with friction 0.7 would skid. Pelvis-to-head distance was 64-67 cm alive and at most 70-74 cm
as a ragdoll, so no visible stretching. **`sb.DeathPush` stays at 1.** A body killed mid-sprint (7.65 m/s) in the
self-test now goes 4.5 m (2.8-3.4 m before, when the drift was also acting); if that looks too far in play, try
`sb.DeathPush 0.7`. A standing kill takes about 1.5 s to crumple to the floor, which could read as slow.

## Other

- Vincent's message about being knocked out of zoom when shot: that is already in main (feel pass 2):
  `A shield hit while zoomed descopes` and `...and so does a health hit with the shield down` pass in every run here.

## Files

- Reports: `SelfTest-baseline.txt`, `SelfTest-branch-as-authored.txt`, `SelfTest-branch-final.txt`, `CasingCost.txt`,
  `RagdollWatch-before.txt` (bot match), `RagdollWatch-before-deathpush0.txt`, `RagdollWatch-solo-before.txt`,
  `RagdollWatch-after.txt`, `RagdollWatch-solo-after.txt`.
- Shots: `fp_casings_*.png`, `tp_ragdoll_before_*.png`, `tp_ragdoll_after_*.png` (Crucible).
- Build logs and the other runs are in the worktree's `Saved/Logs/fp4/` on the desktop (not committed).
