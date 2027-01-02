# Keel Layout Notes (Player-Facing Reference)

Plain-language reference of Keel's current blockout geometry (`mm/keel-loop/base` at `02382331`) to use when judging the door, ramp/stair, and flow fixes.

- **Overall size:** 104 × 72 m enclosed interior (`-5200..5200` cm in X, `-3600..3600` cm in Y, ceiling at `1500` cm / 15 m). Source: `Design/maps/shieldbreak_maps.py:250`, `Design/maps/shieldbreak_maps.py:259`.
- **Symmetry:** Mirror-symmetric across `x = 0` (`reflect = True`). The `-X` half and `+X` half are identical; north (`+Y`) and south (`-Y`) are shared lanes that differ from each other. Source: `Design/maps/shieldbreak_maps.py:241`, `Design/maps/shieldbreak_maps.py:256`.
- **Team naming note:** The map script and `docs/MAPS.md` still use legacy labels `red` (`-X` side) and `blue` (`+X` side) for geometry/symmetry. In game, teams wear **white vs black armour with amber visor/trim** (no red or blue on teams or HUD).
- **Units & heights:** Coordinates below are in Unreal cm (100 cm = 1 m). Four main elevations (`Design/maps/shieldbreak_maps.py:260`):
  - **0 cm (0 m):** Drydock trench, Breach floor, Galleries floor
  - **350 cm (3.5 m):** Command Bridges, approach decks, corner docks, Galleries upper walkways
  - **650 cm (6.5 m):** Cargo pod (Cradle centrepiece) and Breach catwalk
  - **700 cm (7.0 m):** Bridge overwatch (behind each flag)

All doorway, ramp, lift, spawn, and objective coordinates below are defined in `Design/maps/shieldbreak_maps.py:263-336` and mirrored into `Source/Shieldbreak/Game/ShieldbreakMapsData.cpp:10-175`. All slopes are computed directly from those start/end points.

---

## 1. Doorways & Portals

All Keel walls with openings are **60 cm thick** (`Design/maps/shieldbreak_maps.py:92`, `:97`). Because `m.reflect = True`, every `-X` opening has an identical mirror at `+X`.

| Zone / Wall | Opening | Wall axis & position | Span (cm) | Width | Floor → Lintel (cm) | Clear height | Connects | Source |
|---|---|---|---|---|---|---|---|---|
| **Bridge window wall** (`x = ±3900`) | **Centre window** | `x = ±3900` (faces `±3870..±3930`) | `y = -900..900` | 18.0 m | `460 → 820` (1.1 m sill above deck `350`) | 3.6 m | Bridge deck ↔ Approach deck (jump-through) | `shieldbreak_maps.py:272` |
| **Bridge window wall** (`x = ±3900`) | **North side door** | `x = ±3900` | `y = 1400..1900` | 5.0 m | `350 → 700` | 3.5 m | Bridge deck ↔ Approach deck (north) | `shieldbreak_maps.py:272` |
| **Bridge window wall** (`x = ±3900`) | **South side door** | `x = ±3900` | `y = -1900..-1400` | 5.0 m | `350 → 700` | 3.5 m | Bridge deck ↔ Approach deck (south) | `shieldbreak_maps.py:272` |
| **North band wall** (`y = +2000`) | **Bridge–Dock door** | `y = +2000` (faces `1970..2030`) | `x = ±4700..±4200` | 5.0 m | `350 → 700` | 3.5 m | Bridge deck ↔ North corner dock (Breach side) | `shieldbreak_maps.py:287-288` |
| **North band wall** (`y = +2000`) | **Deck–Breach ramp door** | `y = +2000` | `x = ±2800..±2300` | 5.0 m | `350 → 700` | 3.5 m | Approach deck ↔ Breach lane ramp | `shieldbreak_maps.py:287-288` |
| **North band wall** (`y = +2000`) | **Breach trench mouth** | `y = +2000` | `x = -1000..1000` (two mirrored halves meeting at `x = 0`) | 20.0 m | `0 → 450` | 4.5 m | Cradle trench ↔ Breach floor | `shieldbreak_maps.py:287-288` |
| **South band wall** (`y = -2000`) | **Bridge–Dock door** | `y = -2000` (faces `-2030..-1970`) | `x = ±4700..±4200` | 5.0 m | `350 → 700` | 3.5 m | Bridge deck ↔ South corner dock (Galleries side) | `shieldbreak_maps.py:287-288` |
| **South band wall** (`y = -2000`) | **Deck–Galleries ramp door** | `y = -2000` | `x = ±2800..±2300` | 5.0 m | `350 → 700` | 3.5 m | Approach deck ↔ Galleries lane ramp | `shieldbreak_maps.py:287-288` |
| **South band wall** (`y = -2000`) | **Galleries trench mouth** | `y = -2000` | `x = -1000..1000` (two mirrored halves meeting at `x = 0`) | 20.0 m | `0 → 450` | 4.5 m | Cradle trench ↔ Galleries floor | `shieldbreak_maps.py:287-288` |

> **Since these notes (2027-01-01, built and tested on the desktop in `5a2840c0`):** each `x = ±2550, y = ±2000` flank door now has a flat landing 270 cm deep
> (`y = ±2030..±2300`, as wide as the door) and its stairs run `(±2550, ±2300, 350)` → `(±2550, ±3000, 0)`, 26.6°. The overwatch
> stairs' foot is at `x = ±4170` (240 cm from the window wall). Both are applied when the map is built, so the map script and the
> tables here still show the old numbers. `-SBNoKeelDoorLandings` removes the landings, `-SBNoKeelTraversalFix` removes both.

### Doorway geometry notes for review
- **Bridge side doors vs. overwatch ramps:** On each Bridge, the overwatch ramps sit at `y = ±1250` with width `300 cm` (covering `y = ±1100..±1400`), ending right against the inboard edge of the Bridge side doors (`y = ±1400..±1900`). In X, the ramp bottom starts at `x = ±4100`, only `170 cm` past the inner face of the window wall (`x = ±3930`). Earlier (2026-12-07), these ramps overlapped the doorways and were moved inboard (`shieldbreak_maps.py:266-270`).
- **Band-wall ramp doors:** The `x = ±2800..±2300` doors open **immediately** onto descending ramps at `y = ±2030` (the outer face of the band wall). There is no flat landing between the door frame and the start of the slope. Because the ramp matches the door's `500 cm` width and runs straight out along the door normal, it passes `door_clearance()` (`shieldbreak_maps.py:880-935`).

---

## 2. Ramps, Stairs & Gravity Lifts

### Ramps & stairs (all mirrored at `±X`)

| Area | Name / Route | Start → End (cm, `-X` side) | Width | Horizontal run | Elevation change | Slope | Source |
|---|---|---|---|---|---|---|---|
| **Bridge** | Overwatch stairs (N) | `(-4100, 1250, 350)` → `(-4800, 1250, 700)` | 3.0 m | 7.0 m | +3.5 m | 26.6° | `shieldbreak_maps.py:268` |
| **Bridge** | Overwatch stairs (S) | `(-4100, -1250, 350)` → `(-4800, -1250, 700)` | 3.0 m | 7.0 m | +3.5 m | 26.6° | `shieldbreak_maps.py:269` |
| **Cradle** | Approach deck → Trench (N) | `(-1300, 1250, 350)` → `(-500, 1250, 0)` | 4.0 m | 8.0 m | −3.5 m | 23.6° | `shieldbreak_maps.py:277` |
| **Cradle** | Approach deck → Trench (S) | `(-1300, -1250, 350)` → `(-500, -1250, 0)` | 4.0 m | 8.0 m | −3.5 m | 23.6° | `shieldbreak_maps.py:278` |
| **Cradle** | Crane arm (Approach deck → Pod) | `(-1300, 0, 350)` → `(-700, 0, 650)` | 2.5 m | 6.0 m | +3.0 m | 26.6° | `shieldbreak_maps.py:282` |
| **Breach (N)** | North corner dock → Breach floor | `(-3900, 2500, 350)` → `(-3200, 2500, 0)` | 5.0 m | 7.0 m | −3.5 m | 26.6° | `shieldbreak_maps.py:293` |
| **Breach (N)** | Approach deck → Breach floor | `(-2550, 2030, 350)` → `(-2550, 2830, 0)` | 5.0 m | 8.0 m | −3.5 m | 23.6° | `shieldbreak_maps.py:294` |
| **Breach (N)** | North corner dock → Breach catwalk | `(-3900, 3350, 350)` → `(-3200, 3350, 650)` | 5.0 m | 7.0 m | +3.0 m | 23.2° | `shieldbreak_maps.py:297` |
| **Galleries (S)** | South corner dock → Galleries floor | `(-3900, -2500, 350)` → `(-3200, -2500, 0)` | 5.0 m | 7.0 m | −3.5 m | 26.6° | `shieldbreak_maps.py:293` |
| **Galleries (S)** | Approach deck → Galleries floor | `(-2550, -2030, 350)` → `(-2550, -2830, 0)` | 5.0 m | 8.0 m | −3.5 m | 23.6° | `shieldbreak_maps.py:294` |
| **Galleries (S)** | Upper walkway → Galleries floor | `(-1800, -3350, 350)` → `(-1100, -3350, 0)` | 5.0 m | 7.0 m | −3.5 m | 26.6° | `shieldbreak_maps.py:302` |

### Gravity lifts (neutral, on the centre line)

| Lift | Base (cm) | Target (cm) | Route | Source |
|---|---|---|---|---|
| **North Trench lift** | `(0, 1700, 0)` | `(0, 250, 650)` | Trench floor (near Breach mouth) → Pod top (Rockets) | `shieldbreak_maps.py:283` |
| **South Trench lift** | `(0, -1700, 0)` | `(0, -250, 650)` | Trench floor (near Galleries mouth) → Pod top (Rockets) | `shieldbreak_maps.py:284` |

---

## 3. How the Routes Connect the Two Sides

Keel is one compact loop built around the **Cradle** centre band (`y = -2000..2000`), flanked by two distinct outer lanes:

1. **Middle lane — Bridge → Approach Deck → Cradle (high or low):**
   - From either Bridge (`x = ±5200..±3900`, `z = 350`), exit through the **Centre window** (`y = -900..900`, jump over the 1.1 m sill) or either **side door** (`y = ±1400..±1900`) onto the **Approach deck** (`x = ±3900..±1300`, `z = 350`).
   - From the Approach deck, go **up the Crane arm** (`y = 0`, 2.5 m wide) onto the hung **cargo pod** (`x = -700..700, y = -400..400, z = 650`, Rockets) and down the enemy Crane arm to the far deck.
   - Or go **down either Trench ramp** (`y = ±1250`, 4.0 m wide) into the **Cradle trench** (`z = 0`, Overshield directly under the pod, 4.0 m ceiling clearance), then back up the enemy Trench ramp — or ride either **gravity lift** (`y = ±1700`) up to the pod.
   - From the Bridge, the **Overwatch** (`x = ±5200..±4800, z = 700`) sits behind the flag and looks across the deck and window; reached via the two inboard ramps (`y = ±1250`).

2. **North lane — the Breach (long-range / catwalk):**
   - Reachable from the Bridge via the **north Bridge–Dock door** (`x = ±4700..±4200, y = +2000`) onto the **north corner dock** (`z = 350`).
   - From the dock, take the **high ramp** (`y = 3350`, up to `z = 650`) onto the **Breach catwalk** (`x = -3200..3200, y = 3100..3600`, Rail Lance at centre), or the **low ramp** (`y = 2500`, down to `z = 0`) onto the open Breach floor.
   - Also reachable mid-map from the **Approach deck** via the **north band-wall ramp door** (`x = ±2800..±2300, y = +2000`) straight down onto the Breach floor, or from the **Cradle trench** through the 20 m **north trench mouth** (`x = -1000..1000, y = +2000`).

3. **South lane — the Galleries (close-range / pylon ring):**
   - Reachable from the Bridge via the **south Bridge–Dock door** (`x = ±4700..±4200, y = -2000`) onto the **south corner dock** (`z = 350`).
   - Walk along the **Galleries upper walkway** (`x = ±3900..±1800, y = -3600..-3100, z = 350`) and take its ramp down (`y = -3350`) to the Galleries floor, or go straight down from the dock (`y = -2500`) to the floor.
   - Also reachable mid-map from the **Approach deck** via the **south band-wall ramp door** (`x = ±2800..±2300, y = -2000`), or from the **Cradle trench** through the 20 m **south trench mouth** (`x = -1000..1000, y = -2000`).
   - Both sides converge on the 6-pylon reactor ring around Camo at `(0, -2800)`.

**Estimated sprint times (flag-to-flag, from `docs/MAPS.md:38`):** 12.1 s / 12.2 s / 14.4 s across the three main routes (geometry estimates, not playtest results).

---

## 4. Spawns, Power Items & Objectives

### Spawns (10 total: 5 per side, mirrored across `x = 0`)

Defined in `Design/maps/shieldbreak_maps.py:332-333` (and `Source/Shieldbreak/Game/ShieldbreakMapsData.cpp:150-159`):

| Side | Position (cm) | Location |
|---|---|---|
| `-X` / `+X` | `(±4650, 1750, 350)` | Bridge deck, north corner (between north window-wall door and north dock door) |
| `-X` / `+X` | `(±4650, -1750, 350)` | Bridge deck, south corner (between south window-wall door and south dock door) |
| `-X` / `+X` | `(±5000, 0, 700)` | Bridge overwatch, centre behind the flag |
| `-X` / `+X` | `(±5000, 2400, 350)` | North corner dock (Breach side) |
| `-X` / `+X` | `(±5000, -2400, 350)` | South corner dock (Galleries side) |

### Power weapons & powerups (`shieldbreak_maps.py:327-331`)

- **Rockets:** `(0, 0, 720)` — on top of the Cradle cargo pod (`z = 650`).
- **Overshield:** `(0, 0, 70)` — underneath the Cradle cargo pod in the trench (`z = 0`).
- **Rail Lance:** `(0, 3350, 720)` — centre of the Breach catwalk (`z = 650`).
- **Active Camo:** `(0, -2800, 70)` — centre of the Galleries reactor pylon ring (`z = 0`).
- **Aegis (1 per side):** `(±3300, 0, 420)` — on each Approach deck (`z = 350`).

### Objectives (`shieldbreak_maps.py:334-336`, `ShieldbreakMapsData.cpp:166-174`)

- **CTF Flags:** `(±4400, 0, 440)` — centre of each Bridge deck (`z = 350`), directly in front of the overwatch.
- **KOTH Hills (5):** `(0, 0, 870)` (Pod top), `(0, 2600, 220)` (Breach floor), `(0, -2300, 220)` (Galleries floor), `(±2600, 0, 570)` (each Approach deck).
- **Oddball:** `(0, 1000, 90)` — north side of the Cradle trench floor (`z = 0`).
