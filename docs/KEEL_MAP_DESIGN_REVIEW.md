# Keel Map-Design Review

> **Status (updated 2027-01-02):** the review was written without running Unreal. Some of its fixes, and the door/stair work, were then built and tested in PR #47 (section 5). Vincent has since approved all five bigger suggestions, B1-B5 (section 4), for the next pass; that work is not covered by any result here.
>
> **As written:** nothing in the review itself was built, launched, or playtested in Unreal Engine. All findings come from reading the Keel layout generator, C++ arena/movement/mode code, and Blender kit scripts at base `02382331` (draft PR #44 merged with #41's desktop fixes). The one exception is the ramp-top collision bump, which matches existing Dec 8 desktop telemetry (`docs/playtests/2026-12-08_physics_pass7/Phys7Walk-Keel.csv`).
>
> *Sources merged:* Gemini 4 Neon's door/stair traversal audit (`A1`) and Gemini 4 Carbon's map-design review (`A2`).

---

## 1. Short Answer: Does Keel's Design Make Sense?

**Overall layout: yes.** Keel's macro concept is solid for a Halo 2/3-style 4v4 arena FPS:
- A compact, enclosed `104 × 72 m` mirror-symmetric loop (`-X` White team vs `+X` Black team) around a clear central centerpiece (**the Cradle**: Rocket pod hung at `6.5 m` over the `0 m` Overshield trench).
- Two shared flank lanes equidistant from both bases: **North / Breach** (long-range `6.5 m` catwalk with Rail Lance) and **South / Galleries** (intended close-range reactor-pylon ring with Active Camo).
- Buffered **Approach Decks** (per-team Aegis equipment) in front of two-tier **Command Bridges** (`3.5 m` flag deck + `7.0 m` overwatch).
- All 12 deck doors (`500 × 350 cm`) easily fit the player capsule (`80 × 184 cm` standing, `80 × 116 cm` crouched/sliding), and all 22 ramps (`23.2°–26.6°`) sit well below Unreal's walkable slope limit (`44.8°`).

**In practice right now: not yet.** Both reviews found real, concrete problems that explain why the map can feel awkward to move and fight through:
1. **Awkward doors and staircases** (visual dressing clipping into stairs/doors, collision humps on ramp tops, cramped landings, and zero-apron door exits).
2. **Broken spawn safety** (`50 m` / `60 m` sightline checks miss Keel's `60–102 m` lanes, and opening/wipe spawns can leak into the enemy base).
3. **Unintended dead ends and long sightlines** (large crawlspace caves under the Galleries walkways, `102 m` sightlines through the "close-range" Galleries, and a `102 m` door-to-door sniping corridor).
4. **Objective bugs** (CTF flag exposed from the Pod through the open window; KOTH hills clipping pylons/crates and favoring `-X` first; Oddball offset toward the North Trench).

---

## 2. Doors and Stairs: What Is Awkward and Why

Nothing physically blocks a player capsule from fitting through a door or climbing a ramp. The awkward feel comes from **stacked visual-clipping, collision-seam, and landing-space issues**.

### Where both audits agree

| Location | What feels awkward | Both audits agree on why |
|---|---|---|
| **Bridge Overwatch stairs** (`R00–R03`, `±4100 → ±4800, y = ±1250`) | Descending dumps you straight into a wall; climbing goes backward toward the rear hull. | Only **`170 cm`** from the bottom step to the solid window pier (`~142 cm` clear of wall panels, `108 cm` clear of the overlapping portal cowl). At sprint/slide speed that is **0.10–0.17 s** before a blind 90° turn. |
| **Dock-to-Bridge doors** (`D06/D07/D12/D13`, `y = ±2000, x = ±4200..4700`) | Entering the Bridge hits a wall straight ahead; exiting faces the outer hull. | The Overwatch stair side wall (`z = 350..650`) blocks **100%** of the doorway `5.7 m` ahead, forcing a sideways jog. Exiting forces a 90° turn along the Dock toward unguarded `3.5 m` drops. |
| **Approach-Deck flank doors** (`D08/D09/D14/D15`, `y = ±2000, x = ±2300..2800`) & stairs (`R12/R13/R16/R17`) | No breathing room exiting the door; straight chute down. | **Zero exterior landing apron** — stairs drop immediately at the wall face with open `3.5 m` drops on both sides, a `3.5 m` lintel that bonks jumps on the top steps, and only `2.7 m` at the bottom before the catwalk/walkway overhang. |
| **Bridge window-wall side doors** (`D00/D01/D04/D05`, `x = ±3900, y = ±1400..1900`) | Awkward corner pocket inside the Bridge. | Outer half of the doorway points into a **`270 × 400 cm` dead-end alcove** behind the Overwatch block, while the Overwatch stairs block cutting inward toward the flag. |
| **Ramp-top collision overhang** (all 22 ramps) | Subtle bump/hop at the top of ramps (and slides can pop airborne). | `AddRamp` extends every ramp box `+15 cm` past **both** ends along the slope. A1 quantifies the upper end as a **`+5.91 to +6.71 cm` ridge** above the flat deck (confirmed in `Phys7Walk-Keel.csv`: `+6.00 cm` on Ramp A, `+6.71 cm` on Ramp B). |
| **Automated door check gap** | Checks reported 0 door errors despite these issues. | `door_clearance()` only checks a **`3.5 m` apron** (missing the stairs `5.7 m` away) and only reads greybox blocks/ramps — not C++ runtime extensions or Blender wall dressing. |

### Where the audits differ or catch different layers

- **Phantom walls slicing through Breach Catwalk stairs (`R18/R19`) — Neon (A1) only.** Carbon (A2) did not audit visual shell dressing. Neon found that `BuildKeelPackKit` ignores `Layout.Ramps` when placing wall bays, so a **`WallBay` (`43–91 cm` deep)** and **two `ShellRib`s (`77–124 cm` deep)** cut directly across the walkable treads at feet-to-head height (`NoCollision`, so players walk through solid-looking armor).
- **Global visual-vs-collision mismatches — Neon (A1) only:**
  - **Doorway jamb panels:** Full-depth `28.5 cm` wall panels (plus `25 cm` leaning skirting) are stamped inside all 18 doorway/window jambs, narrowing doorways visually by **`57 cm`**. On the Bridge windows (`D02/D03`), skirting and `Underglow` float **`+8 cm` in mid-air** above the sill.
  - **Floating `D08/D09/D14/D15` portal sill & `EdgeStrip`:** The outer portal cowl's `60 cm` flat sill hangs **`26 cm` above the descending stairs**, and a **`+4.5 cm` curb strip** crosses the doorway threshold (and 16 ramp ends across the map).
  - **Perpendicular `ShellRib` outside `D00/D01/D04/D05`:** A rib only **`20 cm` outside the doorway** juts **`55 cm`** across the outer edge of the exit, and the portal cowl clips `20 cm` into the band wall and `90 cm` across `R00–R03`.
  - **Floating stair treads (all 20 flights):** Visual `AlienStep` treads sit entirely above the collision ramp (`+0.5 cm` at back edge, **`+15.1–15.5 cm` at step nose**), making feet sink mid-calf deep into stairs and showing a `15 cm` bottom step over flat ground.
- **Dock stair / Band-Wall blind slot — Carbon (A2) only.** Centering the Dock flank stairs (`R10/R11/R14/R15`) at `|y| = 2500` leaves a **`2.2 × 7.0 m` sheer-drop / dead-end slot** along the Band Wall (`|y| = 2030..2250`).
- **Trench Mouth center cover & Gravity Lift pads — mild framing difference.** Neon (A1) treats the Breach Trench Mouth cover plinth (`270 cm` in front of `D10+D11`) and Galleries `TallColumn` beside `R16/R17` (`65 cm` visual gap) as intentional/minor. Carbon (A2) highlights that the Gravity Lift pads sit close to the Trench Mouth center line (`270 cm` to pad center / `180 cm` to pad edge), risking accidental launches when cutting dead center.
- **How far to go on Overwatch stairs — Neon (A1) vs Carbon (A2).** Neon favors a minimal **Tier A** visual cleanup plus an optional **Tier B** (`100 cm` shift). Carbon recommends bigger Bridge rework options (**B1a / B1b** in Section 4).

> **Note:** The pure visual/collision door and stair fixes from Neon's audit (`R18/R19` wall-bay skip, `AddRamp` low-end-only extension, floating portal sill, `EdgeStrip`, jamb panel skip, `ShellRib` clearance, and centered stair treads) are **being handled separately** by the door/stair fix track. Section 3 below focuses strictly on the **other** clear problems that need no layout changes.

---

## 3. Clear Problems Fixable Minimally (No Layout Changes)

These fixes come from Carbon's audit (`A2`) and are **separate from the door/stair fixes being implemented now**. None change Keel's rooms, lanes, or door locations, and none add new lights or materials (zero expected FPS cost).

1. **Close the dead-end caves under the Galleries Upper Walkways (`M1`)**
   - *Problem:* Both `Z = 310..350` walkway slabs leave **`25.5 × 5.0 m` dead-end caves** (`255 m²` total) directly ahead of the South Approach-Deck stairs, trapping **40 bot roam waypoints**.
   - *Fix:* Solidify both walkway blocks down to `Z = 0` (`shieldbreak_maps.py:296`) and slide the adjacent `300 × 100 × 130` stepping crates `100 cm` south flush against the wall (`line 329`), keeping their exact kit dimensions and turning them into clean jump-up steps.

2. **Fix spawn sightline blind spot and enemy-base spawn leaks (`M2`)**
   - *Problem:* `analyze.py` (`50 m`) and `ChooseSpawnTransform` (`60 m`) stop checking enemy sightlines too early — Keel has **unobstructed `60–102 m` lanes** well inside Battle Rifle (`90 m` magnetism / `120 m` max) and Rail Lance (`120 m` / `150 m`) range. Also, when no enemies are alive (match start, reset, mutual wipe), `ChooseSpawnTransform` gives enemy-half spawns roughly a **13% chance** to be picked — and in CTF a heavy push can flip defenders into the attacker's flag room.
   - *Fix:* Raise `SpawnSightRange` from `6000` to `10500` cm (`ShieldbreakGameMode.cpp:52`). In team games, lock candidates to own half in CTF, when `EnemyLocations.Num() == 0`, or whenever any own-half spawn is unseen.

3. **Tuck exposed spawns behind existing Bridge/Overwatch piers (`M3`)**
   - *Problem:* All 5 spawns per side are visible from `271–562` enemy-half points (`≤120 m`), including `93 m` spawn-to-spawn sightlines through the Bridge side doors and `100 m` Dock-to-Dock lines. Dock spawns also face diagonally into the Band Wall.
   - *Fix:* **First pin the `3_spawn` benchmark camera** in `ShieldbreakSelfTest.cpp:4858-4864` so FPS comparisons never shift. Then move the Bridge spawns behind the solid window piers (`(±4180, ±1020, 350)`), split the center Overwatch spawn into two sheltered wings (`(±5000, ±1450, 700)` — **6 spawns per team, 12 total**, cutting `≤60 m` exposure by **~97%**), and point Dock spawns straight down the lane (`Yaw = 0° / 180°`).

4. **Break the `102.7 m` sightline along the Galleries Upper Walkways (`M4`)**
   - *Problem:* The `21 m` upper walkways have zero cover, turning the "close-range" flank into the longest sightline on Keel.
   - *Fix:* Place one symmetric pair of existing `200 × 300 × 130` plinths at `(±2900..2700, -3600..-3300, 350..480)` — leaves a `2.0 m` passage, needs no new asset.

5. **Center the bot waypoint grid so bots stop walking `5 cm` from the Crane Arm drop (`M5`)**
   - *Problem:* `BuildWaypointGraph()` offsets its `300 cm` grid from `-HalfExtent + 120`, so `Y = 0` is never sampled. All 4 Crane Arm waypoints sit at `Y = +120 cm` — **`5 cm` from a `6.5 m` cliff drop**.
   - *Fix:* Scan symmetrically from `-Steps..+Steps` around `(0, 0)` (`ShieldbreakArena.cpp:4119-4123`), putting all 4 waypoints dead-center (`Y = 0`).

6. **Fix KOTH hill clipping and side-hill tiebreaker bias (`M6`)**
   - *Problem:* Hill 3 (`(0, -2300, 220)`) clips through two Reactor Pylons; Hills 4 & 5 (`(±2600, 0, 570)`) clip `100 cm` into Approach-Deck crates, and `-X` always gets its home-deck hill a full `60 s` before `+X`.
   - *Fix:* Move Hill 3 to `(0, -2800, 220)` (center of the reactor ring) and Hills 4 & 5 to `(±2450, 0, 570)`. Randomize 50/50 at match start which side hill goes first.

7. **Pull Trench coolant plinths `100 cm` outward for crouch-jump escapes (`M7`)**
   - *Problem:* The four `130 cm` blocks sit `3.0 m` from the `3.5 m` Approach Deck walls — slightly too far for reliable crouch-jumps out of the Trench under fire.
   - *Fix:* Slide them from `|x| = 800..1000` to `900..1100` (`2.0 m` gap, still passes `MIN_GAP`), enabling a clean crouch-jump out of the Trench.

---

## 4. Bigger Suggestions for Vincent to Decide

Each option below changes room geometry, stair orientation, or lane cover enough that it needed Vincent's call first. **Vincent approved B1-B5 for the next pass** (B1 Overwatch stairs, B2 flank doors, B3 Dock stairs, B4 sightline and flag cover, B5 crouch-jump routes and cover). The text below is the proposal as written; its numbers describe the layout before that pass.

### 1. Overwatch stairs & Bridge corner pockets
*Why:* The two Overwatch stairs are the #1 reason the Bridge doors feel boxed in and descending feels like hitting a wall.

| Option | What changes | Trade-off |
|---|---|---|
| **Neon's optional Tier B** (smallest shift) | Pull Overwatch front edge back `100 cm` (`±4800 → ±4900`) and shift `R00–R03` back `100 cm` (`±4200 → ±4900`). Optionally extend Overwatch to `±1970` to close the four `2.7 × 4.0 m` dead-end pockets. | **Pros:** Widens bottom stair landing from `170 → 270 cm` (`+59%`), clears the portal cowl overlap, keeps identical stair run/slope and lanes. **Cons:** Dock doors still face the side of the stairs `5.7 m` ahead. |
| **B1a: Lateral rear stairs** | Extend Overwatch to `±2000` and run two shorter stairs *along the back/side* (or turn them inward) facing the open Bridge deck. | **Pros:** Opens all four Bridge doors completely and kills the rear pockets. **Cons:** Larger Bridge geometry edit and kit re-dress. |
| **B1b: Replace stairs with rear lift** | Remove both `7 × 3 m` staircases and use a compact rear gravity lift (matching the original Midship-study brief) plus the console crouch-jump. | **Pros:** Frees `42 m²` around the flag and removes every stair obstruction. **Cons:** Less forgiving for players who miss the lift; loud/predictable vertical travel. |

### 2. Approach-Deck flank doors (`D08/D09/D14/D15`)
*Why:* Even after the C++ fix removes the `+6 cm` hump and floating portal sill, exiting still drops straight onto stairs with zero balcony space and sheer drops on both sides.
- **Option B2a (Exterior balcony + parallel stairs):** Add a `5 × 3 m` flat balcony (`z = 350`) outside each door and turn the stairs 90° toward mid along the Band Wall. *Trade-off:* Gives real decision space and stops players firing straight into the outer wall, but changes the upper Breach/Galleries silhouette and needs careful portal/kit dressing.
- **Option B2b (Raise lintel `z = 700 → 820` + `1.5 m` threshold pad):** Keeps the perpendicular stair direction while eliminating head-bonks and adding a small landing. *Trade-off:* Smaller layout change, but `KeelShell_Portal` is authored for `500 × 350` and would need scaling or adjustment.

### 3. Slide Dock flank stairs flush against the Band Wall (`B3`)
- *What:* Move `R10/R11/R14/R15` from `|y| = 2500` to `|y| = 2280` (flush with `|y| = 2030`).
- *Why:* Eliminates all four `2.2 × 7.0 m` blind drop slots and lines the stairs up directly with players turning out of the Bridge Dock doors.
- *Trade-off:* Small local shift with huge flow payoff. Requires updating two `Y = 2500` test coordinates in `Phys7Walk` (`ShieldbreakSelfTest.cpp:6508-6509`).

### 4. Break the `102 m` Approach-Deck lane & shelter the CTF flag (`B4`)
- *Outer lane cover:* Place a pair of `2.0–2.2 m` bulkhead baffles near `(±3250, ±1550, 350)` to stop spawn-to-spawn sniping between Window-Wall doors. *Trade-off:* Adds silhouette clutter on the Approach Deck, though kept outside the `3.5 m` door apron.
- *CTF flag shelter:* Either add a `110–130 cm` command dais/holotable around `(±4150, 0, 350)` or tuck the flag deeper under Overwatch (`(±4650, 0, 440)`). *Trade-off:* Fulfils the Midship-study goal of defending the flag inside out of direct Pod fire (`298` enemy sightlines today), at the cost of slightly slower defender visibility toward mid.

### 5. Restore crouch-jump skill routes & low Pod/Catwalk cover (`B5`)
- *Pod corner lips:* Two small `200 × 100 × 90–110 cm` low rims on the Pod's `±Y` flanks so KOTH Hill 1 isn't a pure firing squad. *Trade-off:* Slightly softens the Pod's total-exposure risk/reward.
- *Breach Catwalk baffle:* One staggered `200 × 150 × 110` plinth per side on the inner edge (`(±1100, 3100..3250)`) to break the `63 m` straight lane into `~35–40 m` BR fights. *Trade-off:* Slightly narrows the catwalk sightline around the Rail Lance.
- *Trench-to-Pod/Deck skill route:* Stepped `180–220 cm` crane-footing blocks near `(±750, ±500, 0)` so skilled players can crouch-jump or Power Jump up without using the loud Gravity Lifts. *Trade-off:* Adds a third vertical threat angle onto the Pod/decks that defenders must watch.

---

## 5. Verification Status

- **The review's findings** come from reading code; they were not each reproduced in the engine.
- **Built and tested in PR #47** (`5a2840c0`, then `7071763b`; DESKTOP-888HMR5, UE 5.8.4, details in [COORDINATION.md](COORDINATION.md)): the door landings and traversal fixes, and the map fixes for spawn sightlines, the centred bot grid and the Keel hill shuffle.
  - `7071763b`: build OK; full suite `229/229`; Keel tour `67/67`; traversal `16/16`; 1080p fixed view `83.5` and `83.5 FPS`.
  - `5a2840c0`: full suite `229/229`; Keel tour `67/67` twice; traversal `16/16` twice; 1080p fixed-view median `83.4 FPS` against the **78.1 FPS** target.
- **Not done:** no human play test and no online test. B1-B5 are written on `mm/keel-loop2/merged` but not built or tested in Unreal; see [COORDINATION.md](COORDINATION.md).
