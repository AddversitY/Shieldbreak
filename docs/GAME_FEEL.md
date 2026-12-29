# Combat feel: no recoil, aim assist, hit markers, shield pop (2026-11-03)

Vincent's call: **no recoil**, and **Halo-style aim assist**. This pass also makes hits and shield pops read clearly.

## No recoil
- Shots never move the aim. `AShieldbreakWeapon::ApplyRecoil` and the character's eased view kick
  (`AddViewKick`) are gone.
- `RecoilPitch` is now cosmetic only: the gun model jumps in the first-person hands, and other players' upper
  bodies rock with the shot. Spread (the BR's small bloom, for example) is unchanged.
- Self-test: "Firing never moves the aim (no recoil)", two BR bursts with control rotation unchanged.

## Aim assist (setting: Gameplay > Aim assist, on by default; `sb.AimAssist 0` turns all of it off)
1. **Bullet magnetism** (every input, human players only; bots keep their own aim model).
   `AShieldbreakWeapon::ApplyMagnetism` runs on the shooter's machine after spread and before `ServerFireShot`.
   A shot that already hits a character is left exactly as aimed. A near miss on an enemy's body (the hips to the
   neck, not the head, so headshots still need aim) bends onto it, just inside the edge it passed. The extra reach
   is `MagnetismDegrees` wide, capped at 70 cm, at full strength out to half of `MagnetismRange` and fading to zero
   at it. The bent path must be clear of walls. The server's direction check allows `MagnetismDegrees` more.

   | Weapon | MagnetismDegrees | MagnetismRange |
   |---|---|---|
   | Battle Rifle | 2.0 | 90 m |
   | Sidearm | 2.3 | 60 m |
   | Sniper Rifle | 0.9 | 150 m |
   | Rail Lance | 1.2 | 120 m |
   | Rocket Launcher | none (projectile) | |

2. **Slowdown** over an enemy: on target the stick slows to 36%, the mouse to 60%.
3. **Follow and pull** (mouse and controller, since 2026-12-24, Vincent: "way more auto aim", then turned down a bit): the aim makes 40% (mouse)
   or 48% (stick) of the enemy's movement across the view, and pulls at 15 / 21 degrees per second. Only while the
   player is looking or moving; an idle view never moves. It aims at the nearest point from hips to head, so it
   doesn't drag a headshot down to the chest.

The cone is 135 cm either side of the body, never under 2 degrees (half that zoomed), out to 80 m, at full strength
over the inner 30%. Live tuning: `sb.AimAssistScale` (0 to 1.5) scales slowdown, follow and pull. The values are at the top of
`ShieldbreakCharacter.cpp`. This replaces the unmerged `claude/aim-assist` branch.

Self-tests: "Bullet magnetism bends a near miss onto the enemy" (plus a wide miss, a direct hit, and assist off),
"Mouse aim assist follows a strafing enemy" (and stays at head height), "Aim slowdown works with a mouse" (and never
moves an idle view), and the controller tracking test.

## Hit markers
- Every damage source now confirms hits from one place, `UShieldHealthComponent::ConfirmHit` (server), so
  rockets and grenades get markers too, not only bullets and melee. Hurting yourself or a teammate gives none.
- `ClientHitConfirmed(uint8 Flags)`, with `EShieldbreakHitFlags` Kill, Headshot (killing), Shield and ShieldBreak.
- HUD: the X pops out about a third bigger and settles while fading over 0.28 s. It is white on health, shield blue
  on a shielded hit, bigger and red on a kill. A shield pop adds a blue ring bursting outward (0.35 s).
- Sounds (synthesized, no assets): the old hit tick on health, a glassier tick on shield (`ShieldHitMarker`), a
  bright crack when you pop a shield (`ShieldBreakMarker`), and the kill tone.

## Shield pop
- Richer pop sound (`ShieldPop`): an electric crack, a falling two-tone note, and a low thump.
- Other players see sparks and a shell of shield energy burst outward from the body and fade (0.3 s). It is one
  reused engine sphere per character with `M_SB_ShieldImpact`. It has no collision and no shadow, it is hidden from
  its owner, and it only draws while bursting.
- Your own shield popping flashes the view blue for 0.3 s (one HUD tile).
- Self-test: "Hit markers report shield hits, shield pops and kills" (also checks the burst and self-damage).

## Sprint and slide from any angle (2026-12-24)
Vincent: "sprint into a slide from any angle". Players sprint at full speed in every direction (`bSprintAnyDirection`;
bots still only forward), and a slide goes where the movement input points with all of the run's speed, so a flick
sideways out of a forward sprint slides sideways. No input: straight on. Third-person bodies lean and lead with the foot
on the slide's side. Self-tests: "Any-angle slide" (45, 90, 135, 180, -90 and the flick), shots `tp_slide_left/right/back`.

## Sprint into slide (2026-12-05)

Vincent: sprinting and then sliding looked wrong. Causes found in code:
- **Third person:** the slide fell through to the crouch-walk cycle, played at up to 2x speed, so the legs pedalled
  through the whole slide. Now a `Slide` body pose holds `Crouch_Idle` and the anim instance tips the hips back
  and sinks the pelvis, brings the torso most of the way back up so the gun still faces ahead, and a leg IK keeps both
  feet on the floor with the left reaching out ahead, feet first. `sb.BodySlideLean` (default 22 degrees, 0 = plain
  crouch). Round 1 (hip tip only) read as a crouch; round 2 (rotating the leg bones) kicked the left boot to chest
  height, because the crouch thigh is already level. Hence the IK.
- **First person:** the slide's movement mode isn't "sprinting", so the sprint carry dropped away in about 0.1 s and
  the gun whipped back to the ready pose while the camera fell 34 cm; the stride bob froze mid-swing and drifted
  back. Now the gun eases from the carry into a low, slightly canted slide hold (still ready to fire), dips on entry,
  rumbles lightly with speed, and lifts a little on exit; the bob fades out fast. `sb.FPSlidePose` (1 on, 0 = old).
- Movement values are unchanged (sprint 1020, slide top 1450, ~1.3 s).

## Feel pass 1: weight, contact and reaction (2026-12-07)

Vincent: make the mechanics smoother, the combat crisper and the animations more realistic. Nothing here changes
gameplay numbers (sprint 1020, slide top 1450, jump, damage); no recoil, the aim never moves.

**Third-person bodies** (`UShieldbreakBodyAnimator::UpdateThirdPersonRealism`, applied in `ShieldbreakBodyAnimInstance`):
- **Foot placement** (`sb.FootIK`, `sb.FootIKRange` 35 m): each foot is traced to its own floor, the pelvis drops for
  the lower foot and a two-bone IK puts the other on its step, tipped to the slope (up to 30 degrees). Stairs, ramps
  and ledges no longer show one foot floating or sunk. Two short traces per body on screen within range; none for the
  local player's hidden body.
- **Landing**: the knees take the landing (pelvis drop ~0.8 cm per 100 uu/s of fall, up to 15 cm) and straighten in
  about 0.4 s, feet held on the floor by the same IK.
- **Lean into acceleration** (`sb.BodyLean`): up to 6 degrees forward when starting, back when braking, into the curve
  when turning or strafing; spread over the spine, springy, upright on a steady run.
- **Turn in place** (`sb.TurnInPlace`, 70 degrees): standing still, the feet stay planted while the chest follows the
  aim; past the limit the feet step round (one foot then the other lifts) to catch up. Before, the whole body swivelled
  on the spot with every mouse turn.
- **Hit flinch** (`sb.HitFlinch`): a bullet rocks the torso away from the hit about the hips (a chest hit tips it back,
  a shoulder hit twists it), about 3 degrees for a Battle Rifle round and 9 for a sniper round; a head hit snaps the
  head. It springs back in about half a second. The shooter sees it at once (from their own impact), everyone else
  with the replicated shot. Cosmetic: no gameplay or aim effect.

**First person** (local player):
- **Hit jolt**: being shot jolts the first-person gun along the hit; the view and aim never move.
- **Jump push-off**: the arms drop a touch as the legs push off, so a jump starts with weight.
- **Landing dip** (`sb.LandDip`): the eye drops 2-7 cm on touchdown (scaled by the fall) and is back in about 0.4 s.
  Height only, never rotation.
- **Speed FOV** (`sb.MotionFOV`): sprinting widens the hip-fire view by 3 degrees and sliding by 5, eased in and out;
  the first-person gun keeps its own FOV, and scopes are never touched.

**Movement**: a slide used to stop dead at a curb or a stair riser (or turn along it). It now steps up anything the
walk can (`bSlideStepUp`), keeping its speed, and the eye eases over the step as it does when walking.

Self-tests (`BuildFeelSteps`): slide over a 20 cm curb, landing dip, sprint FOV, chest and head flinch, turn in place,
feet at a step's edge, landing crouch, lean into a sprint start, and the hit jolt leaving the aim untouched.

## Feel pass 2: blows, blasts and the run (2026-12-07)

**Bodies reel from more than bullets** (cosmetic, `sb.HitFlinch`):
- **Melee**: the victim of a melee hit rocks away from the blow, as big as the melee damage allows (12 degrees at most).
- **Blasts**: a grenade or rocket explosion rocks every body within about 7 m away from the blast, stronger the
  closer it is. One actor loop per explosion, no traces.
- **Shield break**: when a shield pops, the body staggers (7 degrees along the last hit, or straight back) and the
  knees give about 5 cm before it recovers. The local player gets a gun jolt instead; the view never moves.

**Third-person sprint carry** (`sb.BodySprintCarry`, default -30 degrees): sprinting players now carry the rifle low
across the body and lean about 5 degrees into the run, easing back to the aim in under 0.1 s when the sprint ends.
Before, a sprinting body held the rifle at full aim, which read as gliding. Driven by speed, so it works for bots and
remote players without new replication.

**Descope on any hit** (Vincent, 2026-12-07): getting shot while zoomed always takes you out of the scope. Before,
only shield damage did; now health damage (shield down) and hits soaked by an overshield descope too. Zoom again with
the zoom button. The aim never moves.

Self-tests: "Getting shot while zoomed knocks you out of the scope", "A blast and a shield break make the body reel" and the lean step (now also checks the sprint carry).

## Feel pass 3: deaths and footsteps (2026-12-08)

- **Deaths fall the way they should** (`sb.DeathPush`, 0 = the old random shove): the ragdoll keeps the momentum the
  player had (a sprinter tumbles on), and the killing hit throws it along the shot: the struck bone hardest (a
  headshot snaps the head back), the whole body some. About 170 cm/s for a Battle Rifle round, up to 450 for a sniper
  round or a close blast; the whole body gets 0.8 of that (desktop 2026-12-08: 0.45 left a 60-damage kill crumpling in
  place, ~20 cm). A kill and its hit can reach a client in either order, so a hit up to 0.3 s after the
  ragdoll starts still pushes it, once.
- **Other players' footsteps land on their feet**: while a soldier's body is drawn, each footstep sound plays on a
  foot plant seen in its animation (the lower foot coming down and stopping). With the full-body soldier
  (`sb.Soldier2 1`) the hidden mannequin always poses, so plants drive the steps off screen too (desktop check: a
  runner behind the camera played 7 steps in 1.5 s, all on plants); with the old suit, off-screen steps keep the old
  distance cadence. Either way you still hear enemies behind you. Two bone reads per body, no traces.

Self-tests: "A killing shot and running momentum carry the body", "A running soldier's feet plant in step with its
footsteps".

## Feel pass 4: spent casings (2026-12-08)

- **Casings** (`sb.Casings`): the Battle Rifle, Sniper and Sidearm throw a spent case per round out of the right side
  of the receiver (an `Eject` socket wins where a gun has one; otherwise on the bore line, a little ahead of the
  trigger, on the receiver's right face). It is tossed mostly up (rising 20-35 cm) and out to the right, so it clears
  the first-person gun before it falls away; a flatter throw stayed hidden behind the gun. The shooter's own movement is
  added; it bounces once or twice off the floor below, lies there and shrinks away after about 1.5 s. One shared instanced mesh and material, at most 24 live, none past 25 m from the viewer,
  one short line trace per casing. Energy weapons and the rocket launcher throw none.

- **Ragdolls rest** (desktop fix): the ragdoll's own bodies no longer collide with each other. With PA_Mannequin's
  overlapping bodies colliding, a dead soldier slid across the floor on its own and sped up (1-22 m in 3 s, even killed
  standing still with `sb.DeathPush 0`). Bodies now stop within about 1.75 s; limbs can pass through the torso.

Self-tests: "A rifle burst throws spent casings that land and clear" (+ `fp_casings_early`, `fp_casings_burst`,
`fp_casings` shots), "A dead body comes to rest". Desktop-only looks: `-SBRagdollWatch -SBTestFilter=Ragdoll` (follows
bots in a 4-bot match and logs/shoots five deaths; add `-SBRagdollSolo` for a lone soldier killed standing) and
`-SBCasingFPS "-SBTestFilter=Casing cost"` (Battle Rifle nonstop, casings on/off).

## Feel pass 5: movement and brass sounds (2026-12-08)

Original, fully synthesized banks (`Art/audio/make_sfx.py`: `Slide`, `Jump`, `Casing`; no recorded layers):
- **Slide scrape**: armoured knees and boots grinding on metal, louder for a faster slide, faded out the moment the
  slide ends (a slide used to be silent). Follows the slider for everyone else.
- **Jump push-off**: a soft armour rattle and scuff when leaving the ground upward (not when walking off a ledge).
- **Casings ring**: a spent case's first touch on the floor rings quietly (at most one ring per 40 ms, none past 12 m).

Self-test: the "Sprint, slide and Momentum Carry" step also checks the slide and jump sounds start.
Desktop-only: `-SBFeel5Watch -SBTestFilter=Feel5` counts the playing `SFX_Slide/Jump/Casing` waves (and that the slide
scrape stops when a slide ends), then shoots Sniper, Sidearm and third-person Battle Rifle casings (`fp5_*`, `tp5_br_*`).

## Feel pass 6: near misses and casing tuning (2026-12-08)

- **Near misses** (`sb.NearMiss`, 140 cm): someone else's round passing close to your head (and not hitting you)
  cracks past your ear: a supersonic snap and a short falling whizz, louder the closer it went, placed where it
  passed (original synthesized bank `NearMiss`). One closest-point test per drawn shot, no traces.
- **Casings**: the Sidearm throws its case lower (`CasingThrow` 0.65) and the Battle Rifle's port sits a little
  further back on the receiver (`CasingPortForward` 0.12), from the feel pass 5 shots.

Self-test: "Rounds that just miss you crack past your ear".

## Physics pass 7: steps at any frame rate, bodies that pile up (2026-12-08)

- **Step smoothing at any frame rate**: the first-person eye used to treat any move that rose faster than 1.05 x its
  run as a step. That depended on the frame rate: at 30-60 FPS a frame runs 15-20 cm, so a 19 cm step-up frame passed
  as a "slope" and the eye snapped; at 144 FPS the capsule rides up a curb's edge over several short frames and most of
  them passed too (trail 8 cm of a 30 cm curb, the flaky "eye trails the step" check). Now each move is judged against
  the slope of the floor actually under the feet (its surface normal, before and after the move): only the rise beyond
  that floor's own slope is eased, so ramps never lag and every frame of a step-up is caught.
- **Bodies pile up** (`sb.RagdollPileUp`, 1): a dead body switches to a copy of its physics asset with every pair of
  its own bodies switched off (made once per asset), so its parts never push each other apart (the 1-22 m slide) while
  it still blocks other dead bodies. Soldiers killed together fall on each other instead of sinking through.
  0 = the old fallback (bodies ignore each other).

Self-tests: "The eye trails the step" (now expected to pass at every frame rate), "A body killed over another dead
body lands on it".

## Body contact with walls and railings

The capsule still decides where a soldier stops. Each machine uses short sweeps at two heights and along the
gun to pose the body locally. A hard stop at a wall rocks the chest back and dips the knees. At a low rail the
chest tips forward and the rifle stays up. Moving along a wall turns the near shoulder back.

When a wall blocks the rifle, both upper arms lower the muzzle together. The gun and support hand then fit
to that frame's pose. Sliding, playing an action or firing within the last half-second suppresses the tuck.
The spine and arm changes fade out as an action blends in. Once the reload fully takes over, contact
adds no rotation to the pose.
In first person, contact eases the sprint carry as speed drops, pulls the gun back and gives it a short jolt
on impact. First-person moves skip these offsets. Aim, camera, hitboxes and movement stay unchanged.

| Console variable | Default | Effect |
|---|---|---|
| `sb.BodyContact` | `1` | Set to `0` to disable contact in both views and skip its sweeps. |
| `sb.BodyContactScale` | `1.0` | Scales the reaction from 0 to 1.5. Use the master switch to measure sweep cost. |
| `sb.BodyContactRange` | `3500` | Maximum camera distance in cm for other soldiers. The local player stays active. |

Moving bodies refresh the obstacle plane at 10 Hz and use the cached plane between sweeps. Idle bodies
refresh once a second. Off-screen and distant remote bodies skip the work, as do dedicated servers.
The sweeps follow blocking geometry, so decorative surfaces that extend past it can still clip.

### Verification

**Pending desktop verification.** Use rendered Crucible Slayer with `-SBSelfTest -SBTestFilter=BodyContact`
and the default CVars. The seven checks share fixtures and log measurements in `Saved/Logs/SelfTest-Filtered.txt`.

| Check | Expected result |
|---|---|
| Sprint into a 300 cm wall | Wall, one impact, 2–9° back, more than 25° of tuck |
| Sprint into a 100 cm rail | Low cover, 2–9° forward, less than 5° of tuck |
| Approach at 45° | 4–13° of shoulder turn while moving along the wall |
| Repeat the wall sprint with `sb.BodyContact 0` | Neutral pose, zero sweeps, stop within 1 cm of the enabled run. The check restores the previous value. |
| Battle Rifle grip | Muzzle drops and `hand_l` shifts less than 0.5 cm in gun space |
| Reload at the wall | Tuck falls below 1° within 0.5 s of starting the clip |
| Stand still for one second | At most three sweeps after warm-up |

Check the first-person pullback, shadow and another soldier's grip by eye. Compare FPS with contact on and off
in the four-bot match and the Keel fixed first-person view. The sweep count alone cannot establish frame cost.

## Aim assist and shield performance
Aim slowdown uses one actor loop over the 8 players per frame, as before. Magnetism adds one trace per shot
and at most one more per nearby candidate. The pop shell draws for 0.3 s per pop. FPS was measured on the desktop
before and after; see `COORDINATION.md`.
