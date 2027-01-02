# Keel Architectural & Visual Style Guide

**Status:** Active Loop 5 reference standard (2027-01-02)  
**Scope:** Keel vertical slice (`AShieldbreakArena`, `Art/blender/`, `Tools/create_keel_surfaces.py`, and all Loop 5+ visual passes)  
**Benchmark:** AAA competitive arena clarity (Halo Infinite-level material & silhouette polish) with **100% original Shieldbreak designs** — never Halo copies, never red/blue team paint, and **zero collision or gameplay changes**.

---

## 0. Core Diagnosis (From Vincent's Jan 2 Reference Review)

Vincent's reference screenshot (`vincent_reference.png`) identifies three systemic issues that this guide resolves:

1. **Plain greybox silhouettes** on key foreground and mid-ground structures:
   - **(1) Lower-left ramp:** Flat rectangular slab with thin edge tape; lacks stringers, kick plates, and landing collars.
   - **(2) Raised platform edge:** Sheer tiled box face abruptly meeting the ramp; lacks coping caps, knee braces, and recessed framing.
   - **(3) Center-foreground cover block:** Plain crate silhouette with blown-out white horizontal light bars; reads as placeholder cover.
   - **(4) Lower-right low wall / cover slab:** Repeating flat square tiles on a sharp-edged slab.
   - **(5) Back-right tall stacked-block wall:** Monolithic rectangle with flat seam lines and dashed white squares; lacks structural taper, ribs, and load-bearing hierarchy.
2. **Flat, repetitive wall textures:** Single-scale triplanar grey tiling on large faces without macro breakup, edge wear, or specular/roughness contrast.
3. **Overhead ceiling clutter:** Disconnected dangling fixtures, loose cable loops, and overlapping trusses/light bars competing with the room's focal landmarks instead of following a calm, organized architectural rhythm.

---

## 1. Structural Kit Silhouette & Detail Language

Every visible structure in Keel represents **heavy orbital-naval bulkhead engineering** — cast/machined alloy armor seated over a dark recessed structural frame. Nothing should read as a raw 90° box or stacked cubes.

### 1.1 Scale & Proportion Constants (Unreal cm)

All dressing aligns to Keel's **400 cm structural bay module** and **184 cm soldier height** (standing eye height ~156 cm).

| Feature | Standard Dimension | Purpose / Read Distance |
| --- | --- | --- |
| **Primary structural chamfer** | **8–14 cm** (45° or 2-segment bevel) | Breaks box silhouettes on cover blocks, column corners, platform caps, and ramp stringers (reads at 15–40 m). |
| **Secondary armor bevel** | **2–4 cm** (1-segment chamfer) | Catches specular rim highlights on plate edges, bulkhead frames, and plinth lips (reads at 3–15 m). |
| **Micro detail bevel** | **0.5–1.0 cm** (or shader relief) | Seam lips, recessed trim housings, fastener collars (reads up close, < 5 m). |
| **Panel seam width (macro)** | **2.5–4.0 cm** wide, **3–6 cm** deep | Separates major hull armor plates; reveals dark `MI_SB_KeelFrame` substructure behind plates. |
| **Panel seam width (secondary)** | **1.0–1.5 cm** wide, **1.5–2.5 cm** deep | Breaks up large wall faces (> 200 cm span) into asymmetric naval plates (avoid uniform square grids). |
| **Inset panel depth** | **6–12 cm** (recessed bays), **18–30 cm** (deep service alcoves) | Creates real shadow pockets and multi-layered depth on tall walls and platform faces. |
| **Kick plates & base curbs** | **18–28 cm** tall, **4–8 cm** proud/angled | Anchors every wall, cover block, platform face, and ramp edge to the deck. |
| **Structural rib width / depth** | **24–40 cm** wide, **16–32 cm** proud | Vertical pilasters and angled knee braces that visually carry loads from deck to ceiling. |

### 1.2 Treatment of the Five Circled Structure Types

All visual meshes wrap or seat cleanly against existing collision faces (`NoCollision`). **Never alter gameplay cover height, ramp slope, or walkable width.**

1. **Ramps (Circled #1):**
   - Add **angled side stringers** (14–20 cm tall, 8 cm chamfered top rail) with a **kick curb** along both sides so the ramp reads as an engineered gangway, not a floating plank.
   - Seat **top and bottom transition threshold plates** (beveled steel collar plates) where the ramp meets the deck and upper platform.
   - Keep walking treads clean (`MI_SB_KeelDeck` + Loop 4 cleats); confine luminous edge guides to thin, recessed 2–3 cm amber/platinum channels rather than thick surface tape.
2. **Raised Platform Edges (Circled #2):**
   - Cap every drop edge with a **heavy chamfered coping fascia** (20–30 cm tall) and a dark recessed shadow groove underneath.
   - Break long platform flanks with **angled structural gussets / knee ribs** spaced on 200 cm or 400 cm intervals, plus recessed dark service bays between ribs.
   - Add a dedicated **structural collar** wherever a ramp joins a platform edge so the junction looks bolted and load-bearing.
3. **Foreground Cover Blocks (Circled #3):**
   - Replace sharp 90° corners with **chamfered vertical end-caps** (10–14 cm bevel) and a **stepped top armor cap** sitting over a recessed dark neck groove.
   - Seat the block on a **sloped dark kick plinth** (20 cm tall) so it looks bolted to the deck.
   - **Tone down light bars:** Replace thick blown-out white horizontal bands with narrow **recessed status slits** (2–4 cm tall, hooded under a 4 cm lip) tinted to team language (satin white/platinum on White half, obsidian + amber slit on Black half).
4. **Low Walls & Cover Slabs (Circled #4):**
   - Use **asymmetric 2- or 3-tier armor plating** (heavy dark base skirt, main chamfered mid-plate, thinner top coping rail) instead of uniform square wall tiles.
   - Add end-post stanchions or clamped seam brackets at slab terminations so edges finish deliberately.
5. **Tall Stacked-Block Walls & Monoliths (Circled #5):**
   - Break vertical monoliths into **three distinct architectural zones**:
     - **Base (0–80 cm):** Heavy dark kick plinth + vertical bumper ribs.
     - **Mid-body (80–360 cm):** Recessed dark frame flanked by vertical load-bearing pilasters (30 cm wide) and broad, calm armor plates (asymmetric wide panels, not tiny bricks).
     - **Crown (360 cm+):** Cantilevered header beam / capital collar tying cleanly into the ceiling bay grid.
   - Replace repeating rows of dashed white light squares with a single restrained horizontal datum line or recessed amber/platinum louver strip.

### 1.3 Purposeful Greebles vs. Random Box-Stacking

- **Allowed (Purposeful):** Load-bearing gussets, bolted flange collars, recessed maintenance hatches with recessed handles, armored conduit channels tucked tight into structural corners, ventilation louvers with dark backing.
- **Forbidden (Clutter):** Floating cubes glued to flat walls, random asymmetrical box clusters with no load path, decorative pipes crossing open walkable/sightline space, or repeating micro-noise that competes with player silhouettes.
- **Rule of 3 Reads:** Every structural piece must read cleanly at three distances — **Macro silhouette** (40 m), **Layered armor + frame break** (15 m), and **Bevel/fastener/surface finish** (3 m).

---

## 2. Material & Surface Hierarchy

Keel's materials share the **`M_SB_KeelHull`** world-projected master (`Tools/create_keel_surfaces.py`, triplanar packed masks `T_SB_Keel<Surface>Masks`: R = albedo detail, G = roughness, B = height-gradient normal). This keeps shader cost minimal across the entire ship while allowing rich surface contrast through layered parameters.

### 2.1 `M_SB_KeelHull` Material Family & PBR Targets

> **Critical Performance Rule (Lumen Reflection Cutoff):** Keel sets `LumenMaxRoughnessToTraceReflections = 0.38` (`docs/KEEL_FPS_RECOVERY.md`). Broad wall/deck/frame surfaces **must keep their roughness floor ≥ 0.38** so Lumen does not waste reflection rays on matte hull walls. Reserve roughness `< 0.38` strictly for small specular accents (obsidian Black-team trims, glass, wet/polished focal hardware).

| Material Instance | Role | Linear BaseColor Target | Metallic | Roughness Range | Tile Size (cm) | Visual Character |
| --- | --- | --- | --- | --- | --- | --- |
| **`MI_SB_KeelPlate`** | Primary wall & cover armor | `(0.11, 0.115, 0.128)` (mid-cool alloy) | `0.55` | `0.40 – 0.78` | `300` | Satin machined hull plate; calm enough for player silhouettes to pop. |
| **`MI_SB_KeelDeck`** | Walkable floors & ramps | `(0.072, 0.075, 0.082)` (darker deck) | `0.50` | `0.46 – 0.85` | `160` | Matte scuffed tread plate; darker value grounds the arena and improves player-foot readability. |
| **`MI_SB_KeelFrame`** | Ribs, kick plates, recessed substructure | `(0.045, 0.048, 0.056)` (gunmetal) | `0.65` | `0.38 – 0.72` | `140` | Darker, slightly tighter specular gunmetal that creates crisp depth behind armor plates. |
| **`MI_SB_KeelMauveDark`** | Deep hull recesses, ceiling planes, shadow pockets | `(0.020, 0.021, 0.028)` (near-black cool slate) | `0.58` | `0.42 – 0.70` | `420` | Calm dark negative space; recedes visually so focal architecture and players stand out. |
| **`MI_SB_KeelMauve`** | Secondary cast-graphite shell cladding | `(0.082, 0.085, 0.099)` | `0.68` | `0.38 – 0.58` | `650` | Smooth cast graphite hull; stays at/above `0.38` floor to protect FPS. |
| **White-Side Trim** (`Plate` tint) | White half (`-X`) team armor accents | `(0.48, 0.49, 0.50)` (satin alabaster/platinum) | `0.25` | `0.40 – 0.62` | `300` | Clean ceramic-alloy white; never blown-out `1.0` pure white (avoids bloom clipping). |
| **Black-Side Trim** (Obsidian) | Black half (`+X`) team armor accents | `(0.015, 0.016, 0.020)` (obsidian) | `0.80` | `0.26 – 0.44` | `300` | High-contrast dark specular edge catch; paired with amber slits for instant read. |

### 2.2 Eliminating Plain / Tiled Wall Appearance

To fix the "plain and ugly" flat wall look without adding extra texture samplers or breaking the single-master shader budget:

1. **Macro World-Space Variation:** Add a low-frequency world-position modulation layer (period **900–1600 cm**, cheap procedural 3D sine/noise or second-scale UV lookup from the existing masks texture) that shifts:
   - BaseColor value by **±10–14%** (subtle hull-plate batch variation and large-scale grime/patina), and
   - Roughness by **±0.08–0.12** (broad sheen breakup so flat walls catch grazing light unevenly like real naval plating).
2. **Roughness Contrast Hierarchy:** Never let adjacent materials share the same roughness. Pair **matte recessed frames (`0.55–0.72`)** directly against **satin beveled armor plates (`0.40–0.52`)** and **dark brushed trim** so light naturally separates every layer.
3. **Edge Wear & Seam Darkening:**
   - Bake subtle **crevice AO darkening** into vertex colors (or recessed dark `MI_SB_KeelFrame` backing strips) along all 3–6 cm panel seams and base kick-plate joints.
   - Apply subtle **metallic edge brightening** (higher metallic / slightly lower roughness on chamfered bevel faces via vertex color or trim material slot) so cover blocks and structural ribs catch crisp rim light at EV100 `-3`.
4. **Height-Gradient Normal Restraint:** Keep `ReliefDepth` crisp (`0.0012–0.0022`) so rivets/seams read cleanly without noisy high-frequency sparkle under TSR.

### 2.3 Color & Team Readability Rules

- **Team Identity:** **WHITE (`-X` half)** vs **BLACK (`+X` half)** with **AMBER** (`linear RGB ~(0.48, 0.21, 0.04)` emissive / `(0.24, 0.09, 0.022)` painted trim) as the unifying accent.
- **No Red or Blue — Ever:** Zero red or blue team paint, lights, trim strips, decals, or HUD elements.
- **Sparing Purple Accent:** Existing deep purple/violet hull accents (e.g., upper louver bays, subtle recessed hull veins) may remain **only** as low-saturation architectural heritage (< 8% of visible frame area). Never flood a room or cover piece with purple, and never let purple compete with White/Black/Amber callouts.
- **Emissive Discipline:** Keep non-landmark architectural light strips narrow (2–4 cm), hooded/recessed, and low-intensity (below bloom threshold). Bright emissives belong only on **navigation cues** (door arches, lift emitters) and **hero landmarks**.
- **60 / 30 / 10 Value Split:**
  - **60%** Calm mid-dark structural hull (`MI_SB_KeelPlate`, `MI_SB_KeelDeck`, `MI_SB_KeelMauveDark`).
  - **30%** Structural contrast (`MI_SB_KeelFrame` dark ribs/plinths + White/Black team armor zones).
  - **10%** High-contrast accents (Amber trim, hooded light slits, sparse purple recessed louvers).

---

## 3. Ceiling Architectural Rhythm & Declutter Standard

Vincent's directive: *"be careful with things hanging from the ceilings. its starting to become cluttered... we need it to be neat, organized and not just placed to be placed but placed for an aesthetic purpose."*

### 3.1 Structural Grid & Bay Alignment

- **400 cm Bay Discipline:** Every overhead rib, transverse beam, light trough, and truss must snap to Keel's **400 cm bay grid** or the map's longitudinal centerline (`X = 0` or `Y = 0`).
- **Load-Path Rule (No Floating Objects):** Every ceiling-mounted element must visually terminate into a **structural rib, bulkhead wall, or longitudinal spine**. No thin standalone poles dropping out of blank ceiling slabs, and no cables sagging across open sightlines without an armored tray.
- **Single Dominant Ceiling Axis:** Align primary ceiling beams and linear light troughs along the room's main travel axis so players' eyes naturally read forward flow rather than crossing chaotic diagonals.

### 3.2 Focal Hierarchy & Negative Space

| Tier | Allocation | What Belongs Here | Design Rule |
| --- | --- | --- | --- |
| **1. Hero Centerpiece** | **1 per major zone** (15–20% of ceiling area) | `Keelstone` (Mid), `Astrolabe` (Bridges), `Tourniquet` (North Breach), `Choir` (South Galleries) | Unmistakable landmark silhouette with clear dark negative space framed around it. |
| **2. Structural Rhythm** | **30–35% of ceiling area** | Shell kit ribs (`Rib`), primary light coves, aligned bulkhead trusses | Clean, repeating, symmetrical bay rhythm that frames the room without grabbing focus. |
| **3. Calm Negative Space** | **45–50% of ceiling area** | Quiet `MI_SB_KeelMauveDark` hull ceiling plane | Deliberately unobstructed dark plane so hero silhouettes and overhead callouts stay legible. |

### 3.3 Strict Anti-Clutter Rules (Loop 5 Declutter Criteria)

When auditing or placing overhead props in Keel:

1. **Ban Space-Filler Hanging Clutter:** Remove or consolidate small, low-read dangling pieces that hang below the rib line without serving as a zone landmark — specifically:
   - Unanchored rows of small hanging pendants/weights that crowd mid-room sightlines (e.g., dense hanging drops competing with the Keelstone).
   - Redundant sagging cable loops draped outside recessed wall/ceiling trays.
   - Overlapping diagonal light bars or secondary catwalk grates that visually collide with primary ribs.
2. **Minimum Overhead Clearance:** All ceiling dressing must maintain **≥ 30 cm headroom** above peak lift-rider height (`Z = 1224`) and stay clear of Power Jump arcs (`387 cm` jump + `184 cm` soldier) in active combat lanes.
3. **One Question Test:** Before keeping or adding any ceiling mesh, answer: *"Does this name a callout zone or carry a visible structural load?"* If the answer is no, cut it.

---

## 4. Performance & Toggle Standards

Performance on Keel is hyper-important (Loop 4 desktop baseline: **109.9 FPS** 1080p fixed-view median, **156.2 FPS** full self-test). Visual upgrades must keep FPS cost near zero.

### 4.1 Mesh, Instancing & Primitive Flags

- **Nanite + Heavy Instancing:** Author structural kit pieces as clean low-to-mid poly Nanite-ready static meshes (`1k–6k` tris per modular cover/rib/stringer piece) and place all repeated instances via **`UInstancedStaticMeshComponent`** (one ISM per mesh/material variant).
- **Shared Materials Only:** Reuse `M_SB_KeelHull` instances (`MI_SB_KeelPlate/Deck/Frame/MauveDark`, team tints, and `MI_SB_HullAmber`). Avoid unique per-prop master materials or new 4K textures.
- **Mandatory Visual-Dressing Component Flags:** Every non-gameplay Loop 5 structural/dressing ISM component must set:
  - `SetCollisionEnabled(ECollisionEnabled::NoCollision)`
  - `SetGenerateOverlapEvents(false)`
  - `SetCanEverAffectNavigation(false)`
  - `SetCastShadow(false)`
  - `bAffectDistanceFieldLighting = false`
  - `bVisibleInRayTracing = false`
  - `bReceivesDecals = false` (prevents bridge-number/impact decal bleed onto trim)
  - `PrimaryComponentTick.bCanEverTick = false`
  - **Skip completely on dedicated servers** (`IsRunningDedicatedServer()` / `NM_DedicatedServer`).
- **Zero Extra Dynamic Lights:** Do not add point, spot, or rect lights. Achieve readability through chamfered specular catches, value separation, and disciplined emissive accents.
- **Zero Collision / Gameplay Drift:** Never modify `ShieldbreakKeelLayout.h` replicated layout bits, gameplay block bounds, ramp collision slopes, or spawn/objective transforms for a visual pass.

### 4.2 Default-ON Toggle Flags (Loop 5 Standard)

Every Loop 5 visual subsystem must be **default ON** with its own independent local disable flag (visual-only, non-replicated, clean A/B comparison on the same binary):

| Command-Line Flag | Effect When Set |
| --- | --- |
| **`-SBNoKeelLoop5StructKit`** | Disables Loop 5 modular structural kit dressing (ramp stringers, platform coping/gussets, cover armor shells, tall-wall pilasters). |
| **`-SBNoKeelLoop5Materials`** | Reverts Loop 5 `M_SB_KeelHull` material enhancements (macro world-space variation, edge/roughness tuning) to Loop 4 defaults. |
| **`-SBNoKeelLoop5Declutter`** | Disables Loop 5 ceiling declutter / reorganization pass (restores Loop 4 overhead placements for A/B review). |

All Loop 5 passes must also respect upstream disable flags (`-SBNoMapArt`, `-SBNoKeelShell`, `-SBNoKeelAlienSlice`) and log a single clear startup summary line (enabled counts or disabling flag).

### 4.3 Desktop Verification & FPS Budget

- **Fixed-view 1080p budget:** Total Loop 5 regression **≤ 0.5 FPS** (≤ 0.3 FPS per subsystem) against the Loop 4 median (**109.9 FPS**), measured via 3 alternating A/B pairs on the same binary after shader warmup (`docs/KEEL_MEASURING.md`).
- **Combat & traversal checks:** Full `-SBSelfTest` (all green), `-SBTestFilter=traversal` (24/24), and 4-bot match sanity FPS check.

---

## 5. Tripo / Meshy Hero Asset Candidates (Not Used — Requires Vincent's Approval)

> **Important:** No Tripo or Meshy generation has been run and **zero credits have been spent**. Per standing project rules, Vincent approves and runs any Tripo/Meshy generation himself.

Modular structural geometry (ramps, coping, ribs, flat wall panels, trim channels) is best authored procedurally in Blender so dimensions snap cleanly to Keel's exact centimeter collision bounds. However, **3 high-visibility hero assets** on Keel would meaningfully elevate perceived AAA quality if generated via Tripo or Meshy AI (then decimated/retopo'd to Nanite-ready static meshes and mapped to Keel's shared `M_SB_KeelHull` / White-Black-Amber materials):

| # | Candidate Hero Asset | Target Location & Reuse | Why Tripo / Meshy Helps Here | Target Budget & Placement | Est. Credits (Rough) |
| --- | --- | --- | --- | --- | --- |
| **1** | **Armored Naval Cover Monolith (Hero Cover Shell)** | Center-foreground cover blocks & key mid/approach cover slabs (Circled #3 & #4; **8–12 instances** via White/Black material swap) | Sculpted compound bevels, recessed armor latches, angled blast deflectors, and molded cable channels look dramatically more AAA than extruded primitives — and because players take cover behind these constantly, high-craft silhouettes pay off in every fight. | 15k–30k tris (Nanite), `NoCollision` wrap over existing cover box bounds | **~20–50 credits** (1–2 drafts + refine) |
| **2** | **Bulkhead Hydraulic Pilaster & Clamp Housing** | Tall monolith walls & raised platform flanks (Circled #2 & #5; **12–16 instances** on 400 cm bays) | Complex mechanical cast-alloy housings (piston collars, ribbed thermal fins, bolted deck anchors) break up large vertical walls with authentic naval engineering that is slow to hand-model in procedural Python/Blender. | 15k–25k tris (Nanite), instanced flush against existing tall wall faces | **~20–50 credits** (1–2 drafts + refine) |
| **3** | **Bridge Tactical Console / Holotable Pedestal** | Command Bridge overlook / spawn-to-flag sightline (**2–4 instances**, mirrored White/Black halves) | Close-up hero set piece seen every spawn and flag pull; sculpted multi-layered armored console cowl with recessed instrument bays and angled base plinth anchors the bridge's AAA fidelity. | 20k–35k tris (Nanite), `NoCollision` over existing console footprint | **~20–50 credits** (1–2 drafts + refine) |

**Total estimated spend if all 3 are approved:** ~60–150 credits across Tripo3D or Meshy (depending on draft iterations and texture/retopo options). All prompts must enforce **original Shieldbreak orbital-naval silhouette**, **White/Black/Amber palette**, and **zero Halo/Covenant motifs**.
