# Finish-Keel Plan — Shieldbreak (Keel vertical slice → Creekbed unlock)

**Prepared:** 2026-12-28 (America/New_York) · **Base commit:** `main` @ `43ea610` (per `BRIEF.md`, Dec 28, 2026)
**Sources used — and only these:** `PROMPT.md`, `BRIEF.md`, `HANDOFF.md`, `2026-12-23_keel_beauty_README.md`,
`CREEKBED_SLICE_PLAN.md`, `create_keel_photo_space.py`, `create_keel_deep_space.py`, `DownloadSpacePhotos.ps1`
(all from `Multi-model Muse Exchange/shieldbreak/shieldbreak-keel-next/in/`).

## 0. Source reconciliation — read this first

The input files disagree in places because they are snapshots from different dates. This plan resolves them
the way the files themselves instruct (`HANDOFF.md`: "where they disagree, this section wins" — and `BRIEF.md`
is the newer document, Dec 28 vs. Dec 9):

| Topic | Older snapshot (`HANDOFF.md`, Dec 9) | Current (`BRIEF.md`, Dec 28 + beauty README, Dec 23) | This plan uses |
|---|---|---|---|
| `main` head | `837e0ab` (PR #37) | `43ea610` (PR #40 merged) | **`43ea610`** |
| Keel fixed-view FPS, 1080p | ~115–120 (1280×720-era figures, not comparable) | **78.1 before beauty pass → 69.5–74.1 after** at 1920×1080 | **78.1 @ 1080p is the recovery target** |
| Self-test | 217/218 | Beauty pass 216/218; PR #40 **229/229, hands check passes** | 229/229 baseline; ragdoll pile-up remains intermittent/open |
| Desktop checkout | released clean Dec 9 | On `claude/project-thread-p53z0r` @ `150cf9f` (Dec 8), **not `main`** | Must be re-synced to `main` before any desktop verification (see §2.1, item A1) |
| Photo-space status | "Never run" | Still never run; download must happen on the desktop | Unchanged — it is a desktop gate, not a coding gap |

**Two tasks are already underway on `main` and are NOT re-planned here** (this plan supports and verifies them,
it does not duplicate them):

- **Claude Opus 5.6** — recovering the Keel fixed-view FPS lost in the Dec 23 beauty pass (78.1 → 69.5–74.1 @ 1080p).
- **GPT-6.3 Astra** — fixing the 4 visual rough spots from the Dec 23 pass: Breach wall lamp hotspot (view 23),
  canopy lens speckle (views 13 & 18), plain ramp sides (view 7), mottled walls under the bridge windows.

**Ownership rule for the next batch (avoid merge collisions):** Opus owns C++, toggles, tests and performance
tooling. Astra owns material/visual parameters. **Only one of them edits `Tools/create_keel_photo_space.py`
in a given batch — that is Astra**, with Opus reviewing the performance parameters in §3.2 before it runs.
Nobody else edits that file until the desktop shot sheet comes back.

---

# Part 1 — Hyper-Realistic Keel Space Windows

Vincent's standing rule: *"Hyper-realistic window views on Keel; if photoreal can't be achieved, use a
different approach."* Zero paid tools/packs, free assets OK with credits in `docs/ASSET_CREDITS.md`, no Halo
ring in the sky, original feel, **zero FPS regression** on the Keel 1080p fixed view, and explicit care with
Lumen reflection cost.

## 1.1 Why Keel's windows are a material problem, not a skybox problem

This is the single most important technical fact in Part 1, and both existing scripts already embody it:
Keel's windows are **panels on solid hull blocks**. There is no actual opening in the hull and no exterior
geometry behind the panel, so a conventional skybox, a Sky Atmosphere setup, a cubemap on a level sky sphere,
or an HDRI backdrop in the level **cannot be seen "through" the window at all** — the wall occludes it.

Both `M_SB_KeelDeepSpace` and `M_SB_KeelPhotoSpace` therefore do the right thing architecturally: each pixel of
the panel ray-casts the camera's ray, in the panel's own frame, into a small analytic 3D scene (sky at infinity
+ spheres at finite distances). That gives true perspective and true parallax from player movement, for the
cost of one unlit material on a limited number of screen pixels, with **no geometry, collision, layout or
lighting changes**. Any UE 5.8 alternative that abandons this — real hull openings, an exterior sky shell,
planet/moon meshes placed outside the ship — would need hull geometry rework, new collision/nav review, a
second lighting environment, and would break the "visual only, no layout/collision change" discipline the
beauty pass was merged under. **Do not go that way for the finish pass.**

So the real question is not "which rendering architecture?" — the ray-cast panel is correct and stays. The
question is **what the ray-cast samples**: painted/procedural sources (DeepSpace) vs. photographed sources
(PhotoSpace) vs. a hybrid.

## 1.2 Evaluation

### A. `M_SB_KeelPhotoSpace` — as written (`create_keel_photo_space.py`, Dec 7, never run)

What it does:

- **Sky:** NASA SVS 4851 "Deep Star Maps 2020" all-sky HDR star map (public domain), equirectangular lookup by
  world ray direction, tilted (`SkyTilt 0.9` rad) so the Milky Way crosses the windows diagonally, `SkyYaw 0.12`.
- **Gas giant:** NASA/JPL Cassini cylindrical map of Jupiter (PIA07782, public domain) on an analytic sphere,
  centre direction ≈ (0.30, 0.22, 1.0) × 1.2 km, radius 0.22 × distance (≈ 264 m, ≈ 23–25° apparent diameter),
  sun from the left `L = normalize(-0.80, 0.45, 0.15)`, soft terminator
  `smoothstep(-0.04, 0.22, ndl)`, limb darkening `pow(mu, 0.28)`, very slow rotation `T × 0.00015`.
- **Moon:** NASA LRO colour map (SVS 4720 CGI Moon Kit, public domain) on a sphere 250 m out in direction
  (-0.62, 0.48, 1.0), radius 0.03 × distance (7.5 m, ≈ 2.7° apparent — about 5× the real Moon, deliberate, so it
  reads at window scale), Lommel-Seeliger shading (correct for airless regolith: bright to the limb).
- Painted nebula, procedural stars and debris silhouettes are removed — the things that read as fake.
- Material is **Unlit**, output to Emissive. Textures imported at max 8192, `TEXTUREGROUP_WORLD`,
  `AddressY = Clamp`, stars non-sRGB (HDR), planet/moon sRGB.

Strengths: real photographed detail at every scale the player can inspect; correct parallax layering
(stars ∞ / planet 1.2 km / moon 250 m — walking a window visibly slides moon across planet across stars, which
is exactly what Vincent asked for on Dec 7); physically plausible terminators instead of painted rims; all
sources public-domain NASA, so the zero-paid rule and the credits rule are trivially satisfied; no new geometry.

Weaknesses / risks — **none of these are known yet, because it has never been run.** That is the headline risk.

1. **It has never been executed.** The download (`DownloadSpacePhotos.ps1`) has never run (cloud sessions
   cannot reach nasa.gov/eso.org), the `.bat` has never run, no texture has ever been imported, no frame has
   ever been captured. Every number below is a prediction, not a measurement.
2. **`Texture2DSampleLevel(..., 0)` on all three textures, every pixel.** Forcing mip 0 on an 8K star map means
   single-pixel stars alias and shimmer in motion, texture cache thrashes, and the sampler pays full-resolution
   cost even for distant/small windows. DeepSpace's nebula sampling uses implicit derivatives; PhotoSpace does
   not. This is the most likely reason PhotoSpace would look *worse* in motion than in a still, and the most
   likely source of an avoidable GPU cost. **Fix specified in §3.2 (sample with explicit gradients / mip bias —
   do not ship the `Level 0` version).**
3. **Jupiter is recognisably Jupiter, and the Moon is recognisably Earth's Moon.** Photoreal, yes — but Keel is
   an original alien ship in an original setting. A window that reads as "a tourism poster of the Solar System"
   risks breaking the original-design rule in spirit, and it will clash with Keel's graphite/violet art
   direction. This is a Vincent art call, not a coder call (see Decision D2, §1.4).
4. **HDR star map memory/compression is unverified.** An 8192×4096 EXR imported with default settings can land
   in an expensive format. Budget and required settings are specified in §3.2; the importer log line already
   prints the resulting compression settings — check it on the first run, do not assume it.
5. **Real space is mostly black.** With the nebula gone, most window area in most views will be near-black
   starfield. That is realistic, but it is a major look change from the beauty-pass nebula ("nebula has more
   contrast" was a Dec 23 *improvement*), and it may read as "empty/broken window" in views where neither the
   planet nor the moon is in frame. The shot sheet must include planet-free window views, not just hero views.
6. **Emissive → Lumen.** The panel is Unlit/Emissive. Emissive surfaces feed Lumen, and the beauty pass already
   showed the fixed-view GPU frame going 12.73 ms → 12.93–13.05 ms "mostly Lumen reflections." A brighter,
   higher-frequency emissive window (thousands of hard star points) is precisely the kind of source that makes
   Lumen reflection/specular work harder and can aggravate the canopy-lens speckle Astra is fixing in views
   13 & 18. Brightness must be capped and A/B-measured (§3.2, §3.5), not eyeballed.
7. **Seam and poles.** The script clamps Y (correct for equirect poles) but does not explicitly set X wrapping
   in code — the equirect seam at `SkyYaw`'s wrap point must be inspected in a view that crosses it (§3.5).
8. **Composition is shared with DeepSpace.** Planet/moon directions and the light direction are identical in
   both scripts, so switching materials does not change composition — good for A/B comparison, and it means a
   composition complaint is a complaint about both, to be fixed once in the shared constants (§3.2).

### B. `M_SB_KeelDeepSpace` — as written (`create_keel_deep_space.py`, Nov 26; current shipping look)

What it does: same ray-cast architecture; procedural point stars (two densities, with an explicit
anti-shimmer energy-preserving star function), a painted nebula texture sampled on a 3 km plane plus a fine
octave, a gas giant 4 km out with procedural cloud bands (`T_SB_KeelBands`), an atmosphere rim and an exterior
halo, a moon 1.6 km out whose albedo is faked from the nebula texture's alpha, wisp layer at 600 m, glint layer
at 120 m. Default `Brightness 0.20` (PhotoSpace defaults to 1.0 — the two are **not** brightness-matched, so a
naive A/B swap will look like a brightness change, not a source change; §3.5 fixes the comparison protocol).
It also builds `MI_SB_KeelWindowGlass` (child of `M_SB_TankGlass`: FacingOpacity 0.02, EdgeOpacity 0.10,
Roughness 0.10, Specular 0.02) — the glass layer is independent of which space material sits behind it.

Strengths: already integrated and run; cheap, small procedural textures; no downloads, no licences, no desktop
download gate; art-directable to Keel's violet-teal palette; its FPS/behaviour is part of the known baseline.

Weaknesses: it is, by construction, the thing Vincent's rule is aimed at — it reads as *painted*. The moon is
the weakest element (albedo borrowed from a nebula texture's alpha channel is not a surface), the planet bands
are procedural stripes, the nebula is uniform in a way real nebulae are not, and the atmosphere halo is a
painted rim effect. The Dec 23 pass already had to remove its debris layer ("flat cut-outs that read as
smudges on the glass") and its reflected disc. Polishing DeepSpace further has diminishing returns: each fix
makes it a better painting, not a photograph.

### C. Stronger UE 5.8 alternatives considered

| Alternative | Verdict | Reason |
|---|---|---|
| Level skybox / Sky Sphere + SkyAtmosphere + planet/moon meshes outside the hull | **Reject** | Invisible through solid window panels (§1.1); needs hull openings, collision/nav and lighting rework; Keel is enclosed — there is no exterior scene to light consistently. |
| Cubemap (`.hdr` → TextureCube) on the panels instead of equirect sampling | **Reject as a change, keep as an option** | Same source photos, different sampling. Cubemaps avoid the equirect pole pinch but complicate the existing, working panel-frame math and the tilt/yaw control, for no visible gain at window apertures. Equirect sampling by world direction *is* the standard sky lookup. |
| Higher-resolution / different all-sky surveys (e.g. a larger SVS star map render, ESA Gaia all-sky, JWST fields) | **Adopt selectively** | JWST imagery is deep-field, not all-sky — it cannot tile a sky. Gaia all-sky is real but lower apparent resolution and heavily Milky-Way-band dominated. SVS 4851 (already scripted) remains the best free, public-domain, equirect, HDR all-sky source. If the desktop download offers a larger SVS 4851 render at no cost, take it and cap import at 8192 (§3.2); do not add a second star source in this batch. |
| Real geometry planet/moon on a dedicated exterior layer, rendered only to windows | **Reject for this pass** | Re-invents the analytic spheres with real draw calls, sorting and shadowing problems, for identical visuals. The analytic spheres already give exact parallax. Revisit only if a future map needs a window you can fly out of. |
| **Hybrid: photo sources inside the existing ray-cast, with an optional, default-off faint nebula tint layer** | **Adopt — this is the recommendation** | Keeps the proven architecture and DeepSpace's art-direction safety net, replaces every surface that reads as fake with a photograph. See §1.3. |
| Architectural fallback: shrink the problem (shutters / slit windows / smoked lens + starfield only) | **Fallback only** | Guaranteed to look intentional and cheap, but it *removes* the feature Vincent asked for. Use only if desktop QA rejects both photo and hybrid (§1.3, Fallback). |

## 1.3 Recommendation

### Primary Path — "PhotoSpace v2" (hybridised PhotoSpace, one material, no third material)

**Evolve `M_SB_KeelPhotoSpace` in place. Do not create a third space material.** Specifically:

1. Keep PhotoSpace's architecture, sources, sphere distances, light direction and shading models unchanged
   for the first desktop run — change one variable at a time against the known DeepSpace baseline.
2. Apply **only** these corrections before that first run (full values in §3.2):
   - Replace all three `Texture2DSampleLevel(..., 0)` calls with derivative-aware sampling (explicit gradient
     from `fwidth` of the UVs, or `Texture2DSample` with a `StarMipBias`-style bias parameter). Mip 0 forcing
     is a defect, not a look.
   - Add a `NebulaGain` scalar parameter, **default 0.0**, wired to DeepSpace's existing nebula texture sampled
     exactly as DeepSpace samples it (3 km plane). This is a *dial Vincent can turn on the desktop*, not a
     default look: if pure photo space reads as empty in planet-free views, 0.10–0.25 of nebula tint restores
     Keel's identity without bringing back the painted surfaces. Shipping default stays 0.0 unless the shot
     sheet + Vincent say otherwise.
   - Add CLI/parameter A/B support so PhotoSpace, DeepSpace and Space-Off can be compared **in the same desktop
     session, brightness-matched** (§3.3, §3.5).
   - Cap emissive output (`Brightness` default and a hard clamp, §3.2) to protect the Lumen reflection budget.
3. Run it on the desktop **once**, as a batch, with the full verification protocol in §3.5 — download, import,
   build, self-test, fixed-view FPS (Photo / Deep / Off), 4-bot FPS, and a window shot sheet that includes
   hero views, planet-free views, the seam view, and a walk-past parallax check.
4. **Vincent approves or rejects from engine stills + the parallax walk, never from a mockup** (standing rule
   from the Creekbed plan, applied here: "Shots are shown to Vincent only from the engine").

Why this wins: it is the only option that can actually satisfy "hyper-realistic" (only photographs are
photoreal), it costs no money, it changes no geometry/collision/gameplay, its failure modes are all
*measurable on one desktop run*, and DeepSpace remains one flag away the whole time.

### Fallback Path — if desktop QA rejects Primary

Trigger: Vincent rejects PhotoSpace v2 stills, **or** fixed-view FPS cannot be held at/above the recovered
baseline with PhotoSpace on (§3.5), **or** the star map shimmers objectionably in motion after the sampling fix.

In order — stop at the first step that passes:

- **Fallback 1 — Hybrid DeepSpace-Photo ("stars & moon are real, planet is art-directed").** Keep DeepSpace as
  the shipping material. Replace only its two weakest, cheapest-to-replace elements with the already-downloaded
  photos: (a) its procedural star layers → the SVS 4851 photo star map (same equirect lookup as PhotoSpace);
  (b) its fake moon albedo → the LRO photo moon on DeepSpace's existing 1.6 km moon sphere. Keep DeepSpace's
  nebula and its art-directed procedural planet (recoloured away from Jupiter-recognisable banding is *not*
  needed here because the bands were never Jupiter). Result: nothing in frame is a recognisable Solar System
  tourist photo, the two most obviously fake surfaces are gone, and the look stays Keel's.
- **Fallback 2 — Architectural (the "different approach" Vincent's rule names).** If no space view passes,
  stop trying to show space: fit the worst-performing windows with in-fiction armoured shutters / narrowed
  slit apertures and a smoked, near-opaque lens (`MI_SB_KeelWindowGlass` opacity raised per §3.2), leaving
  **one** hero window (bridge) with Fallback 1's starfield-only view — stars are the one element that is
  unconditionally photoreal. This is a Blender/C++ placement batch of its own; it is **not** to be improvised
  inside the space-material batch.

### Explicitly not recommended

- Shipping PhotoSpace exactly as written (mip-0 sampling, unmatched brightness, no A/B flags).
- Any paid star/planet pack, any Fab/Megascans sky purchase, any AI-generated "photoreal space" texture
  (not a photograph, and it will read as painted at window scale — the exact failure mode being fixed).
- A Halo-style ring, a recognisable Earth, or any copied Halo sky element. None are in either script; keep it
  that way.

## 1.4 Decisions Vincent must make (they are art calls, not coder calls)

- **D1 — Empty-sky tolerance.** Pure photo space = mostly black windows outside hero views. Accept, or set
  `NebulaGain` 0.10–0.25? *Decide from the shot sheet, planet-free views specifically.*
- **D2 — Recognisable Jupiter / Earth's Moon.** Keep the real bodies (maximum photorealism, Solar-System
  read), or require Fallback 1's art-directed planet with photo stars/moon? *Coder recommendation: show him
  both in the same shot sheet — PhotoSpace v2 hero view vs. DeepSpace hero view — and let him pick with his
  eyes. Do not pre-decide this in code.*
- **D3 — Planet size.** At ≈ 23–25° the giant dominates every window it appears in. If it reads as "too big /
  too close" in stills, the one-number fix is `Rp 0.22 → 0.16` (§3.2). Not to be changed before the first
  shot sheet.

---

# Part 2 — Prioritized Pre-Creekbed Finish-Keel Checklist

Creekbed stays paused until every **P0** item below is closed and the Definition of Done (§2.4) is met.
`CREEKBED_SLICE_PLAN.md` Step 0 (Creekbed baseline) is a desktop run that happens *after* this checklist,
not as part of it.

## 2.1 (a) Desktop unblockers / Vincent review gates — nothing here can be done from the cloud

| # | Priority | Item | Owner | Exit evidence |
|---|---|---|---|---|
| A1 | **P0** | **Repair Visual Studio 2022 on DESKTOP-888HMR5.** Since Dec 23 the instance list is empty ("No valid Visual C++ toolchain"); `Tools\BuildEditor.bat` and `Tools\SelfTest.bat` fail until repaired. Not confirmed fixed since. | Vincent (desktop) | `Tools\BuildEditor.bat` completes on `main` @ current head. |
| A2 | **P0** | **Re-sync the desktop checkout to `main`.** It sits on `claude/project-thread-p53z0r` @ `150cf9f` (Dec 8), not `main` @ `43ea610`. Claim the desktop in `docs/COORDINATION.md` and push the claim *before* starting Unreal; release with "done, desktop released". Leave the local `Config/DefaultEngine.ini` edit and untracked `fx1run/` alone. | Vincent / desktop session | COORDINATION.md claim + release lines; `git status` clean except the two known local items. |
| A3 | **P0** | **Verify Opus's FPS recovery.** Re-measure the Keel fixed view @ 1920×1080 against the 78.1 pre-beauty figure, 3 runs, same protocol as the beauty README, plus ProfileGPU. Bisect only if it regresses. | Desktop run | Numbers recorded in COORDINATION.md; see DoD §2.4(1). |
| A4 | **P0** | **Verify Astra's 4 rough spots** in engine stills: view 23 (Breach lamp hotspot), views 13 & 18 (canopy lens speckle), view 7 (plain ramp sides), mottled walls under bridge windows. Compare against `playtests/2026-12-23_keel_beauty/` frames. | Desktop run → Vincent | Matched-camera before/after sheet; Vincent approves or sends back with view numbers. |
| A5 | **P0** | **Run the space-window batch once** (§3.5): `DownloadSpacePhotos.ps1` (desktop-only; cloud cannot reach the hosts) → `MakeKeelPhotoSpace.bat` → shot sheet + FPS A/B + parallax walk. Then Vincent decides D1/D2/D3. | Desktop run → Vincent | `Saved/Logs/KeelPhotoSpace.txt` ends `RESULT OK`; shot sheet in a new `playtests/` folder; decision recorded in COORDINATION.md. |
| A6 | **P1** | **Tripo Battle Rifle GLB.** Vincent called the current guns "awful" (Dec 8) and runs Tripo generation himself; **never spend his Tripo/Higgsfield credits**. Keel cannot be called fully "done" as a showcase while the hero gun is one he has rejected — but this gate is entirely in his hands and must not block the rest of the checklist from closing. | Vincent | GLB dropped in Documents → conversion becomes a new engineering batch (§2.2, B6). If Vincent defers it, record the deferral explicitly in HANDOFF.md so "Keel done" is an honest, stated exception, not a silent one. |
| A7 | **P1** | **Reload visual approval.** Reload visuals are technically done but **not approved by Vincent**; do not build on them without his review. | Vincent | Approve / reject-with-notes recorded. Until then: frozen (§2.3). |
| A8 | **P1** | **Look/feel checks already merged but unreviewed:** per-gun hand grips (PR #40; new/changed guns need `Tools/DumpGripData.bat` then `pose_grips.py`) and the Dec 24 aim assist (already turned down ~⅓ after merging). | Vincent | One pass/fail note each in COORDINATION.md. A fail becomes a P1 engineering batch, not a Creekbed blocker unless Vincent says so. |
| A9 | **P2** | **Known flaky/intermittent tests — disposition, not silent acceptance:** `A body killed over another dead body lands on it` (intermittent Dec 23: 1 pass / 2 fail in isolation; this pass touched no physics code, cause open); `A hit jolts the first-person gun` (0.45 vs 0.5°, frame-rate dependent); `The camera never sits inside a character` (intermittent). Note PR #40's run was 229/229 with the hands check passing — re-confirm on the A3 run. | Desktop run | Each flake is either reproduced-and-filed as a named open issue in HANDOFF.md, or passes twice consecutively on the final batch. No threshold may be relaxed to make a flake "pass". |

## 2.2 (b) Engineering / art tasks the coding models can do now (no desktop, no Vincent gate)

| # | Priority | Task | Owner |
|---|---|---|---|
| B1 | **P0** | Implement PhotoSpace v2 corrections from §3.2 (sampling fix, `NebulaGain`, brightness clamp, parameter set) — **Astra**, Opus reviews perf parameters. | Astra / Opus |
| B2 | **P0** | Implement the space A/B CLI toggles and the window-material selection point in C++ from §3.3 — **Opus**. First step is an audit: find where the Keel window material is assigned today and report it; do not guess the file. | Opus |
| B3 | **P0** | Support Opus's FPS-recovery batch with bisect tooling: per-flag on/off runs for the beauty-pass deltas (`-SBKeelOldLamps` already exists), a fixed-view capture script that records the 3-run median, and ProfileGPU capture naming — so the desktop run (A3) is one batch, not a fishing trip. | Opus |
| B4 | **P1** | Harden `Tools/DownloadSpacePhotos.ps1` per §3.4 (post-download size/extension sanity check + clear failure message). Do **not** run it from the cloud; do not change the three URLs or target filenames. | Astra |
| B5 | **P1** | Prepare the Creekbed Step 0 baseline *paperwork* only (shot-list, run order, flags list from `CREEKBED_SLICE_PLAN.md`) so the first Creekbed desktop run is ready the day Keel closes. **No Creekbed code, meshes or imports.** Creekbed Step 1 outpost tooling is already merged and stays untouched. | Either |
| B6 | **P1** | Write (do not run) the Tripo BR conversion checklist mirroring `Art/blender/import_tripo_soldier.py`, so A6 unblocks into a same-day batch when the GLB lands. Includes the grip step (`DumpGripData.bat` → `pose_grips.py`) — a new gun without grips regresses the hands check. | Either |
| B7 | **P2** | Docs hygiene in the same batch as B1/B2: `docs/ASSET_CREDITS.md` entries (§3.6), and a HANDOFF.md refresh draft that replaces the Dec 9 snapshot numbers with the Dec 28 state — **for Vincent/desktop session to commit after A1–A5**, not pushed as fact before the runs happen. | Either |
| B8 | **P2** | Shot-sheet template for Keel windows (view list in §3.5) as a repeatable list in the new playtests folder README — authored now, filled on the desktop run. | Astra |

## 2.3 (c) Do Not Touch / Out of Scope — later runs stay disciplined

- **Creekbed implementation** (all steps beyond the already-merged Step 1 outpost tooling) until §2.4 is met.
  No Bastion / Sanctum / Spire art passes either — one map at a time.
- **PR #12** (draft, old Keel blockout, superseded — leave alone) and the superseded branches:
  `claude/project-thread-e45jnz`, `claude/project-thread-sdxhnx` (PR #17, closed unmerged Dec 28),
  `claude/project-thread-jmd5ge`, and the unmerged `claude/aim-assist` (superseded by PR #40).
- **Reload visuals** — frozen pending A7. Do not build on them, re-key them, or "improve" them speculatively.
- **Gameplay constants and mechanics:** no recoil (ever); no grenade cooking; no new mechanic Halo never had;
  rocket jumps stay removed (grenade jumps stay); sprint 1020, slide top 1450, grenade throw 2500 unchanged;
  4v4 only; menu structure (Play / Join / Settings / Controls / Exit; Play → Multiplayer, Host Match,
  Practice, Back) unchanged.
- **Not in the game — do not add or describe as current:** Shield Shaping, the SMG, the Plasma Rifle.
- **Art rules:** no red or blue on teams or HUD (white vs. black armour, amber visor/trim, no emblem); no
  copied/traced Halo assets; **no ring/halo in the sky** (including in any space-window variant); never the
  name "Paragon"; never push Epic raw assets; map lights only from architecture; no paid tools/packs; no
  spending Vincent's money or Tripo/Higgsfield credits.
- **Desktop locals:** the local `Config/DefaultEngine.ini` edit and untracked `fx1run/` — leave alone; revert
  import noise (imports re-save unrelated assets and add an Android block to DefaultEngine.ini — commit only
  the assets you meant to change).
- **Workflow:** never force-push; push sparingly in batches; new work branches from `main` with its own PR;
  never claim online / internet / 8-human testing that was not done; **coders do not run Unreal** — builds and
  tests happen on the desktop, and per Vincent's Nov 25 rule, confirm with him before running test suites
  beyond the batch he has asked for.
- **The two in-flight tasks' lanes:** do not re-open Opus's FPS work or Astra's 4 rough spots with a third
  implementation. Review and verify them; don't fork them.

## 2.4 Definition of Done — Keel is "done" and Creekbed unlocks when ALL of these hold

1. **Performance:** Keel fixed view @ 1920×1080, 3-run median **≥ 78.1 FPS** (the pre-beauty figure) with the
   shipping window material enabled; 4-bot Keel FPS no worse than the beauty-pass run's comparable figure
   (124.0–127.6 @ 1280×720 self-test fixture) under the same fixture; ProfileGPU shows no single new line item
   (space material, Lumen reflections) accounting for a regression vs. the beauty-pass capture
   (12.93–13.05 ms GPU frame). A result achieved only by disabling the shipping windows does not count.
2. **Tests:** Editor build PASS via `Tools\BuildEditor.bat` on a repaired VS 2022; full self-test at least at
   the PR #40 standard (229/229, hands check passing) **or** every failure is a §2.1-A9 flake with a named,
   written disposition. No relaxed thresholds.
3. **Visual sign-off:** Astra's 4 rough spots (views 23, 13, 18, 7 + under-bridge walls) approved by Vincent
   from matched engine stills.
4. **Windows sign-off:** One space approach (Primary, Fallback 1, or Fallback 2) is selected by Vincent from
   engine stills + the parallax walk, is the default with no flag required, and D1/D2/D3 are recorded as
   decided in `docs/COORDINATION.md`.
5. **Toolchain & repo state:** VS 2022 repaired; desktop checkout on `main`; desktop claimed and released in
   COORDINATION.md; all Keel work merged to `main` via PRs from `main`-based branches; COORDINATION.md updated
   with the real final numbers (no claimed-but-unrun tests).
6. **Credits & docs:** `docs/ASSET_CREDITS.md` contains every external asset shipping in Keel, including the
   three NASA sources if any photo path ships; `docs/HANDOFF.md` top section reflects the final state.
7. **Explicit exceptions, if any, are written down:** e.g. if the Tripo BR (A6) is deferred past Keel, HANDOFF.md
   says so in Vincent's words. An unwritten exception = Keel is not done.

When 1–7 hold: record "Keel done" in COORDINATION.md, then start `CREEKBED_SLICE_PLAN.md` at **Step 0
(baseline)** — not Step 1 — on a new branch from `main`.

---

# Part 3 — Concrete Coder Implementation Spec (Next Batch)

Audience: Claude Opus 5.6 and GPT-6.3 Astra. **Neither coder runs Unreal.** Everything below is authored in
the cloud, pushed as one batch on one branch from `main` (`43ea610`) with its own PR, and verified in the
single desktop batch in §3.5. Keep the batch together; test once.

## 3.1 Files to create / modify — exact list

| File | Action | Owner | Notes |
|---|---|---|---|
| `Tools/create_keel_photo_space.py` | **Modify** | Astra | All changes in §3.2. This is the only space-material file changed in this batch. |
| `Tools/DownloadSpacePhotos.ps1` | **Modify (small)** | Astra | §3.4 only. URLs and target filenames unchanged. |
| `Tools/create_keel_deep_space.py` | **Do not modify** | — | DeepSpace is the A/B baseline and Fallback 1's base. Changing it in the same batch destroys the comparison. (Fallback 1, if triggered, is a *later* batch.) |
| `Source/Shieldbreak/**` (Keel window material assignment — **audit first, see §3.3**) | **Modify (minimal)** | Opus | Add flag-based material selection only. No layout, collision, or placement changes. |
| `Source/Shieldbreak/Test/**` (existing self-test file that covers Keel materials — audit first) | **Modify (one check)** | Opus | §3.3, check S1. Follow the existing test file's conventions; do not create a new test framework. |
| `docs/ASSET_CREDITS.md` | **Modify** | Astra | Add the three entries in §3.6 verbatim. |
| `docs/COORDINATION.md` | **Append only, at desktop-run time** | Desktop session | Coders do not write results they did not run. The PR description must contain the §3.5 run order so the desktop session can execute it without re-reading this plan. |
| `docs/playtests/2026-12-28_keel_space_windows/README.md` | **Create** | Astra | Shot-sheet template: the view list in §3.5, empty result cells, the D1/D2/D3 decision lines. Stills are added by the desktop run, never by coders. |
| `Art/blender/**` | **No changes in this batch** | — | Fallback 2 (shutters/slits) would live here, but it is a separate, Vincent-triggered batch. |
| `Config/DefaultEngine.ini` | **Do not touch** | — | See §2.3 (local desktop edit must be left alone; no config change is needed for this work). |

**Audit-first rule (§3.3):** the input files for this plan do not include the C++ that assigns the window
material to Keel's panels, and this plan will not invent a filename for it. Opus's first commit on the branch
is the audit result, recorded in the PR description: the file(s) and function(s) matching (in order)
`KeelPhotoSpace`, `KeelDeepSpace`, `KeelWindowGlass`, `M_SB_Keel` under `Source/Shieldbreak/`. The §3.3 spec
is written against *that* assignment point, whatever it is.

## 3.2 `M_SB_KeelPhotoSpace` v2 — exact material / shader specification

Base: the existing `create_keel_photo_space.py` `CODE` block and node graph. Changes are numbered; anything
not listed stays exactly as written.

**P1 — Sampling fix (mandatory, replaces all three `Texture2DSampleLevel(..., 0)` calls).**
Use derivative-aware sampling so the mip chain works. In the Custom node, compute UV gradients explicitly and
use `Texture2DSampleGrad` (HLSL `SampleGrad`) for Stars, Planet and Moon:

```hlsl
// example for the sky lookup; apply the same pattern to buv (planet) and muv (moon)
// suv computed as today, then:
float2 dSdx = ddx(suv), dSdy = ddy(suv);
float3 col = Texture2DSampleGrad(Stars, StarsSampler, suv, dSdx, dSdy).rgb * StarGain;
```

Handle the equirect wrap in the gradient: if `abs(dSdx.x) > 0.5`, set `dSdx.x = 0` (same for `dSdy.x`) before
sampling, so the seam does not select mip 0 for an entire column. Acceptance: no full-mip-0 sampling anywhere
in the node; stars must not shimmer when the camera sways in place (checked in §3.5, check V4).

**P2 — Scalar parameter set (final).** Replace the current scalar list with exactly:

| Parameter | Default | Range / clamp | Meaning |
|---|---|---|---|
| `Brightness` | 1.0 | hard clamp output `min(col, 4.0)` before return | Master output; the clamp is the Lumen-protection ceiling, not a look control. |
| `StarGain` | 1.0 | 0.0–2.0 | Photo star map gain. |
| `PlanetGain` | 1.0 | 0.0–2.0 | Jupiter-map sphere gain. |
| `MoonGain` | 0.9 | 0.0–2.0 | LRO moon gain (unchanged default). |
| `SkyTilt` | 0.9 | — | Unchanged. |
| `SkyYaw` | 0.12 | — | Unchanged. |
| `NebulaGain` | **0.0** | 0.0–0.35 (clamp in code) | NEW. DeepSpace nebula tint layer (P3). Default off = pure photo space. |
| `PlanetScale` | 1.0 | multiplies `Rp` | NEW. Composition dial for Decision D3: setting 0.73 ≈ `Rp 0.22 → 0.16`. Default keeps today's composition for the first shot sheet. |

No other parameters. Do not expose distances, light direction or terminator widths as parameters in this
batch — they stay as code constants, identical to DeepSpace's, so the two materials remain comparable.

**P3 — Optional nebula layer (behind `NebulaGain`, default off).**
Add a fourth texture input `Neb` bound to the **existing** `T_SB_KeelNebula` asset (created by
`create_keel_deep_space.py`; if the asset is missing on the desktop, log it and build with the layer compiled
to zero — do not fail the build, and do not import a new nebula texture). Sample it exactly as DeepSpace does
(3 km plane, `S.Plane`-equivalent math, same UV offsets `* 0.35 + float2(0.21, 0.63)`), and add it **before**
the planet/moon occlusion tests, scaled by `NebulaGain`:

```hlsl
col += NebulaCol * NebulaGain;   // NebulaCol computed with DeepSpace's contrast shaping, minus its warm-core tint
```

Omit DeepSpace's warm-core tint in this layer (it was tuned against a painted planet). If `NebulaGain = 0`,
the layer must cost one texture sample and nothing else — no branching divergence tricks.

**P4 — Geometry / lighting constants (unchanged for batch 1).**
`L = normalize(float3(-0.80, 0.45, 0.15))`; planet `Dp = 120000`, centre dir `(0.30, 0.22, 1.0)`,
`Rp = 0.22 * Dp * PlanetScale`; planet rotation `T * 0.00015`; planet terminator
`smoothstep(-0.04, 0.22, ndl)`, limb `pow(mu, 0.28)`; moon `Dm = 25000`, centre dir `(-0.62, 0.48, 1.0)`,
`Rm = 0.03 * Dm`, Lommel-Seeliger as written. **Do not retune any of these before the first shot sheet** —
composition feedback comes from Vincent via D3/`PlanetScale`, not from coder taste.

**P5 — Texture import settings (verify/extend `import_texture`).**

| Texture | Source file | Import max size | sRGB | Compression / format requirement | Address | Mips |
|---|---|---|---|---|---|---|
| `T_SB_SpaceStars` | `T_SB_SpaceStars.exr` (SVS 4851, 8K equirect) | 8192 | **Off** (HDR/linear) | Must land in an HDR format (BC6H or HDR uncompressed per UE 5.8 defaults for EXR). **Check the log line the script already prints** (`compression_settings`); if it reports a non-HDR format, stop and report — do not silently ship an LDR-clamped star map. | X = Wrap (set explicitly in code — new), Y = Clamp (existing) | From texture group (existing); **never** `TMGS_NO_MIPMAPS` — P1 depends on the mip chain existing. |
| `T_SB_SpacePlanet` | `T_SB_SpacePlanet.tif` (PIA07782) | **4096** (change from the current shared 8192 path: give `import_texture` a per-texture max-size argument) | On | Default (BC7-class) | X = Wrap, Y = Clamp | From texture group |
| `T_SB_SpaceMoon` | `T_SB_SpaceMoon.tif` (SVS 4720, 4K) | 4096 | On | Default (BC7-class) | X = Wrap, Y = Clamp | From texture group |

**Texture-memory budget (guardrail):** the three textures together must stay **≤ 80 MB** including mips
(≈ 43 MB for an 8192×4096 BC6H star map with mips + ≈ 11 MB each for the 4096×2048 BC7-class planet/moon).
If the star map lands uncompressed, it alone blows this budget — that is a stop-and-report condition, not a
"ship it and see" condition. Record the three imported sizes in the desktop run's COORDINATION.md entry.

**P6 — Glass (no change, one verification).** `MI_SB_KeelWindowGlass` stays as DeepSpace builds it
(FacingOpacity 0.02, EdgeOpacity 0.10, EdgeTintStrength 0.03, Roughness 0.10, Specular 0.02,
GlassColor (0.01, 0.02, 0.03)). Do not retune glass in this batch: the canopy speckle (views 13/18) is
Astra's separate in-flight task, and two glass changes in one batch cannot be attributed. The §3.5 sheet
includes the canopy views *with PhotoSpace behind the glass* so any interaction is at least photographed.

**P7 — Logging.** Keep the existing `Saved/Logs/KeelPhotoSpace.txt` behaviour and `RESULT OK / RESULT FAILED`
lines. Add one log line per texture: name, source filename, imported size, compression settings (the stars
line partially exists — extend it to all three). The desktop run's first diagnostic is this file.

## 3.3 C++ spec — CLI toggles and material selection (Opus)

**Step 0 — audit (first commit).** Locate and record in the PR description: every reference under
`Source/Shieldbreak/` to `KeelPhotoSpace`, `KeelDeepSpace`, `KeelWindowGlass`, and the code path that assigns
a material to Keel window/canopy panels at runtime. If **no** C++ assignment exists (material assigned only in
assets), say so explicitly — in that case the toggles below are implemented at the asset level instead
(material-instance swap documented in the playtests README) and **no C++ is written**. Do not invent an
assignment point to justify code.

**If a C++ assignment point exists**, implement selection there, following the project's existing flag style
(`-SBKeelOldLamps`, `-SBKeelWallGlyphs`, `-SBNoCreekbedOutpost`):

| Flag | Effect | Default |
|---|---|---|
| *(none)* | Shipping selection (today: DeepSpace; after Vincent's A5 decision: the approved material) | — |
| `-SBKeelPhotoSpace` | Force `M_SB_KeelPhotoSpace` on all Keel window panels | off |
| `-SBKeelPaintedSpace` | Force the painted space (existing flag named in HANDOFF.md — **reuse it if it exists; create it with exactly this name if it does not**) | off |
| `-SBKeelSpaceOff` | Force a plain dark material (near-black, non-emissive) on all Keel window panels — the diagnostic floor for FPS attribution | off |

Rules: flags are checked once at arena build; last-flag-wins is forbidden — if more than one is present,
PhotoSpace wins and a warning is logged (deterministic precedence: Photo > Painted > Off > default). No flag
changes any other system. No new cvars in this batch (the project uses both flags and `sb.*` cvars; flags are
specified here because the existing Keel visual toggles are flags — match the neighbours of the code you are
touching, and note the choice in the PR).

**Check S1 (self-test, one check, existing test file).** "Keel window material resolves": with no flags, the
material assigned to a Keel window panel is non-null and is one of the known space materials; with the test's
own forced selection it is the forced one. This check guards the swap mechanism only — it must not assert
anything about pixels, FPS or which material *should* ship.

## 3.4 `DownloadSpacePhotos.ps1` — hardening (Astra, small)

Keep the three URLs, target names (`T_SB_SpaceStars.exr`, `T_SB_SpacePlanet.tif`, `T_SB_SpaceMoon.tif`) and
the "have it, skip it" behaviour. Add, per file, after download: (1) fail loudly if the file is < 1 MB
(a moved URL returning an HTML error page is the known failure mode — the current script would happily save
it as `.exr`/`.tif`); (2) print final size (exists) **and** the first two bytes as hex, so a mis-saved HTML
page (`<!`) is obvious in the log the desktop session pastes back. No other changes; in particular do not add
new download sources in this batch.

## 3.5 Desktop verification — the single batch (run by the desktop session, not the coders)

Prerequisites: A1 (VS repaired), A2 (desktop claimed, checkout on `main`, branch merged or checked out),
COORDINATION.md claim pushed. Run in this order, once:

```bat
git lfs pull
powershell -ExecutionPolicy Bypass -File Tools\DownloadSpacePhotos.ps1
Tools\MakeKeelPhotoSpace.bat
type Saved\Logs\KeelPhotoSpace.txt
Tools\BuildEditor.bat
Tools\SelfTest.bat
```

Then the FPS protocol (fixed view, 1920×1080, same fixture/protocol as the Dec 23 beauty README; 3 runs each,
report the median and all three raw numbers — never a single run):

1. Default (shipping) build — establishes the A3 recovery number for Opus's batch.
2. `-SBKeelPhotoSpace` — Primary Path number.
3. `-SBKeelPaintedSpace` — DeepSpace comparison number.
4. `-SBKeelSpaceOff` — attribution floor. (If §3.3's audit found no C++ assignment point, steps 2–4 are done
   by swapping the panel material asset between runs instead, and the README says so.)
5. 4-bot Keel fixture @ 1280×720 with the shipping selection, for comparability with 124.0 / 127.6.
6. ProfileGPU capture on the fixed view for selections 1 and 2; file both under the playtests folder.

**Pass/fail for the space batch:** PhotoSpace selection median ≥ default-selection median − 1 FPS **and**
≥ the §2.4(1) floor once Opus's recovery is in; texture budget §3.2-P5 respected; `KeelPhotoSpace.txt` =
`RESULT OK`. Anything else is a Fallback trigger (§1.3), reported as such — not quietly retuned and re-run.

**Visual inspection checks (stills from the engine, matched cameras where a Dec 23 frame exists):**

- **V1 Hero view:** bridge window with planet + moon in frame — terminator softness, limb darkening, no
  painted rim, no visible texture pixelation at 1080p.
- **V2 Planet-free view:** a window with neither body in frame — the D1 view. Must read as intentional
  starfield, not as a broken/black panel. Photograph it at `NebulaGain` 0.0 **and** 0.20.
- **V3 Seam view:** camera aimed at the sky-yaw wrap (`SkyYaw 0.12` ⇒ seam opposite the Milky Way core
  direction) — no vertical seam line, no mip-0 column (P1 gradient fix).
- **V4 Motion/parallax walk:** walk the length of the bridge window at normal speed (capture video or a
  3-frame strip): moon must slide against planet against stars; stars must not shimmer/crawl (P1); planet
  must not visibly "swim".
- **V5 Canopy views 13 & 18** with PhotoSpace behind the existing glass — interaction check with Astra's
  speckle fix; any new speckle is reported against the space batch, not the glass.
- **V6 View 23 & view 7** re-shot in the same session (Astra's A4 verification rides this batch — one desktop
  session, all stills).
- **V7 Exposure check:** windows must sit correctly in the locked exposure (−4.1) scene — no blown white
  planet disc, no grey-washed starfield. If the planet blows out, the fix is `PlanetGain`, in 0.1 steps,
  recorded in COORDINATION.md — not an exposure change (exposure is locked by the beauty pass).

All stills + the numbers go into `docs/playtests/2026-12-28_keel_space_windows/` with the README from §3.1 filled
in, and the D1/D2/D3 lines left for Vincent. **The coders' job ends at pushing the batch; the desktop
session's job ends at publishing the sheet; the decision is Vincent's.**

## 3.6 Credits — add to `docs/ASSET_CREDITS.md` verbatim

```markdown
- NASA Scientific Visualization Studio, SVS 4851 "Deep Star Maps 2020" — all-sky star map
  (T_SB_SpaceStars). Public domain (NASA). https://svs.gsfc.nasa.gov/4851
- NASA/JPL/SSI, PIA07782 — Cassini cylindrical map of Jupiter (T_SB_SpacePlanet).
  Public domain (NASA/JPL). https://photojournal.jpl.nasa.gov/catalog/PIA07782
- NASA Scientific Visualization Studio, SVS 4720 "CGI Moon Kit" (LRO) — Moon colour map
  (T_SB_SpaceMoon). Public domain (NASA). https://svs.gsfc.nasa.gov/4720
```

Public domain does not waive the project's credit rule — the entries ship with the code, in this batch, not
after the desktop run.

## 3.7 Performance guardrails — summary (binding on this batch)

- Zero FPS regression is measured against **78.1 @ 1080p fixed view** (pre-beauty), not against the regressed
  69.5–74.1. A space material that "only costs 2 FPS vs. DeepSpace" still fails if the total is under 78.1.
- Space-material texture budget ≤ 80 MB total (§3.2-P5). Emissive output clamped at 4.0 (§3.2-P2).
- No new geometry, no new lights, no new post-process, no Lumen setting changes in this batch. If Lumen
  reflection cost is the regression, the levers, in order, are: `Brightness` clamp → `StarGain` →
  `NebulaGain` (if on) → Fallback 1. **Do not** touch global Lumen/reflection quality settings for a
  window-material problem.
- Every number reported is a 3-run median with raw runs shown, on a stated fixture and resolution, in
  COORDINATION.md. Single-run and cross-resolution comparisons are the error that made earlier FPS claims
  in these files incomparable — do not repeat it.

---

*End of plan. Handoff note: `HANDOFF_NOTE.md` in the same `out/` folder.*
