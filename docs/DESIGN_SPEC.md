# Primal Silence — Vertical Slice Design Specification

## 1. Project Identity
- **Title:** Primal Silence
- **C++ Module:** `PrimalSilence`
- **Engine:** Unreal Engine 5.9 (C++ Blank Template, No Starter Content)
- **Target Platform:** macOS (Apple Silicon) — Desktop / Maximum Quality, Software Lumen
- **Storage Budget:** ~50 GB on external SSD (`/Volumes/SSD-250GB`)

---

## 2. Core Experience & Level Architecture
- **Perspective:** First-Person survival horror
- **Setting:** Abandoned Jurassic World–inspired research lab wing
- **Layout:** Compact, dense, multi-loop architectural layout (interconnected corridors, lab bays, observation rooms, and service crawlspaces) designed to eliminate linear dead-ends and reward spatial awareness
- **Target Run Time:** 10–15 minutes per vertical slice run

---

## 3. Player Tools & Diegetic UI
- **Road Flares (3-Flare Cap):**
  - 1.5-second loud strike ignition (auditory risk)
  - Throwable dual-purpose tool: temporary light source and acoustic/visual distraction
- **Handheld Directional Objective Tracker:**
  - Diegetic in-world handheld device guiding the player toward active objectives
  - Zero raw HUD clutter (no minimap, floating quest markers, or health bars)
- **Emergency Flare Boxes (2 Wall-Mounted):**
  - Breakable glass enclosures placed at strategic risk points in the wing
  - Breaking the glass generates a loud noise stimulus that alerts the Velociraptor

---

## 4. World Interactions
- **Single Interact:** Standard context interaction for pickups, switches, and tracker/door triggers
- **Mouse-Drag Tension Obstacles:** Physical, continuous mouse-drag manipulation for high-tension interactions where speed trades off against noise:
  - Rusty sliding/hinged doors
  - Fragile access panels
  - Noisy electrical breakers

---

## 5. Stealth & Escape Loop
- **Shadow Stillness Freeze:**
  - Effective **only** when the player is in darkness/cover at `> 5m` distance from the raptor, with a small mouse-look deadzone
  - Triggers the Velociraptor's `SuspiciousLockOn` state before it loses certainty and moves on
  - **Fails** in bright light or within close proximity (`<= 5m`)
- **Three Escape Valves:**
  1. **Heavy Slam Doors:** Break pursuit by slamming reinforced doors behind the player (noisy, temporary barrier)
  2. **Under-Desk / Crawlspace Hides:** Break line of sight (LOS) first, then slip into tight under-desk or service crawlspace concealment
  3. **Close-Range Flare Flinch:** Igniting/throwing a flare at close range forces a brief sensory flinch/recoil window to escape

---

## 6. Velociraptor AI Architecture
- **Single Apex Stalker:** One persistent, intelligent Velociraptor patrolling and hunting throughout the lab wing
- **Perception (UE AI Perception):**
  - **Sight:** Cone-based vision modulated by player lighting level and cover
  - **Hearing:** Reacts to footsteps, flare strikes, broken emergency glass, slammed doors, and noisy breakers
  - **Light / Flare Stimulus:** Detects ignited/thrown flares as high-priority visual/investigation attractors or close-range flinch triggers
- **Spatial Reasoning:** Environment Query System (EQS) for ambush flanking, search-point scoring, and line-of-sight checks
- **State Machine:**
  1. `Patrol` — Methodical loop traversal across wing corridors
  2. `Investigate` — Moves to inspect noise or light disturbances
  3. `SuspiciousLockOn` — Holds gaze on uncertain darkened silhouettes (tests player stillness freeze)
  4. `StalkAmbush` — Uses EQS to flank ahead of player routes and wait out of sight
  5. `Chase` — Full-speed pursuit upon confirmed detection
  6. `Search` — Active sweep of last known position and nearby hiding spots after losing LOS
