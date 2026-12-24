# Primal Silence — Vertical Slice Design Specification

## 1. Project Identity
- **Title:** Primal Silence
- **C++ Module:** `PrimalSilence`
- **Engine:** Unreal Engine 5.9 (C++ Blank Template, No Starter Content)
- **Target Platform:** macOS (Apple Silicon) — Desktop / Maximum Quality, Software Lumen
- **Storage Budget:** ~50 GB on external SSD (`/Volumes/SSD-250GB`)

---

## 2. Core Experience & Level Architecture — Sector B: Specimen & Genetics Wing
- **Perspective:** First-Person survival horror
- **Setting:** Abandoned Jurassic World–inspired research lab wing (**Sector B: Specimen & Genetics Wing**)
- **Footprint:** Compact **~60m × 50m** multi-loop layout divided into **4 interconnected zones**, engineered with **zero long dead ends** so every encounter rewards spatial knowledge and escape routing
- **Target Run Time:** 10–15 minutes per vertical slice run

### 2.1 Zone Breakdown
1. **Zone 1 — Intake Airlock**
   - Safe starting chamber where the player spawns with **2 starting Road Flares** (cap: 3).
   - Sealed off from the main wing by a **rusty manual shutter (`APSMouseDragDoor`)** that introduces the mouse-drag tension mechanic (slow drag stays quiet; fast drag screeches loudly).
2. **Zone 2 — Specimen Observation Hub**
   - Central **figure-8 corridor loop** providing constant flanking and evasion routes.
   - Features a **glass-walled observation room** (high sightline exposure), **lab desks** configured for under-desk hiding (`APSHidingSpot`), **slam-able bulkhead doors (`APSSlamDoor`)** for breaking pursuit, and **Emergency Flare Box #1 (`APSFlareBox`)** mounted on an exposed central pillar.
3. **Zone 3 — Genetics & Maintenance Loop**
   - Houses **3 candidate breaker terminal sockets (`APSBreakerTerminal`)**, of which **2 are randomly activated per run**.
   - Includes a **tight maintenance crawlspace (`APSHidingSpot`)** serving as a crouch-only escape valve, and **Emergency Flare Box #2 (`APSFlareBox`)** mounted along a glass catwalk overlooking the lower loop.
4. **Zone 4 — Extraction Bulkhead**
   - Heavy reinforced **Extraction Bulkhead (`APSExtractionBulkhead`)**, locked until both active Zone 3 breakers are restored.
   - Pulling the manual override triggers a **15-second loud hydraulic grind** (`PSNoiseTags::ExtractionGrind` emitted periodically) that draws the Velociraptor while the bulkhead cycles open, culminating in an extraction trigger volume once cleared.

### 2.2 Run-to-Run Replayability Layer
On `BeginPlay`, the GameMode randomizes Sector B's topology and objectives:
- **Secondary Connecting Doors:** Randomly jams/blocks **2 of 4** secondary `APSMouseDragDoor` connectors (`bIsSecondaryDoor = true` → `SetJammed(true)`), altering loop shortcuts each run while preserving full multi-loop navigability.
- **Active Breakers:** Randomly selects and activates **2 of 3** candidate `APSBreakerTerminal` sockets (`SetActiveThisRun(true)`); the Handheld Signal Tracker dynamically points to the nearest active unpowered breaker, then switches to the Extraction Bulkhead once both are powered.

---

## 3. Player Tools & Diegetic UI
- **Road Flares (3-Flare Cap, Start with 2):**
  - 1.5-second loud strike ignition (`PSNoiseTags::FlareStrike`, auditory risk)
  - Throwable dual-purpose tool: temporary light source and acoustic/visual distraction (`PSNoiseTags::FlareActive`), plus close-range Velociraptor flinch trigger
- **Handheld Directional Objective Tracker:**
  - Diegetic in-world handheld device guiding the player toward active unpowered breakers, and then the Extraction Bulkhead
  - Zero raw HUD clutter (no minimap, floating quest markers, or health bars; optional `F3` playtest debug overlay off by default)
- **Emergency Flare Boxes (2 Wall-Mounted):**
  - Breakable glass enclosures placed at high-risk sightlines (Zone 2 central pillar, Zone 3 glass catwalk)
  - Shattering the glass refills flares up to the 3-flare cap while emitting a wing-wide loud noise stimulus (`PSNoiseTags::FlareBoxBreak`, range ~45m)

---

## 4. Controls & World Interactions
### 4.1 Finalized Control Scheme (Milestone 3)
- **Movement:** `W / A / S / D` (move), `Left Shift` (sprint), `C` / `Left Ctrl` (crouch)
- **Mouse Look:** Scaled by `MouseLookSensitivity = 0.6` (40% reduction from raw default for measured, deliberate horror aiming)
- **Binary Tap Interact (`E`):** Triggers non-drag world interactables (`!SupportsMouseDrag()`) — heavy slam doors (`APSSlamDoor`), emergency flare boxes (`APSFlareBox`), electrical breaker resets (`APSBreakerTerminal`), and the extraction bulkhead override (`APSExtractionBulkhead`)
- **Mouse-Drag Tension Obstacles (`LMB Hold + Mouse Drag`):** Physical, continuous mouse-drag manipulation for `SupportsMouseDrag()` obstacles (`APSMouseDragDoor` rusty shutters) where drag speed trades off directly against acoustic risk (`PSNoiseTags::DoorDrag`). **Flare Priority Rule:** Holding `LMB` while focused on a drag interactable within reach captures mouse drag and explicitly suppresses throwing a held flare; releasing `LMB` calls `OnInteractRelease`.
- **Strike Road Flare (`F`):** 1.5-second loud ignition (`PSNoiseTags::FlareStrike`). Held flares count down their remaining burn time (`45.0s` initial) in hand and carry that exact remaining duration over when thrown (`APSFlareActor::LaunchFlare`).
- **Throw Lit Flare (`LMB`):** Single-button flare throw when not focused on a `SupportsMouseDrag()` interactable (`G` binding removed).
- **Handheld Signal Tracker (`Q`):** Dedicated toggle to raise/lower the diegetic directional tracker (`Tab` binding removed).
- **Playtest Debug Overlay (`F3`):** Optional developer overlay (off by default) showing AI state, illumination, held flare remaining time, and 3D global noise pings across all `PSNoiseTags`.

---

## 5. Stealth & Escape Loop
- **Shadow Stillness Freeze:**
  - Effective **only** when the player is in darkness/cover (`IlluminationScore < 0.45`) at `> 5m` distance from the raptor, with a small mouse-look deadzone
  - Triggers the Velociraptor's `SuspiciousLockOn` state before it loses certainty and moves on
  - **Fails** in bright light (`>= 0.45`) or within close proximity (`<= 5m`)
- **Three Escape Valves:**
  1. **Heavy Slam Doors (`APSSlamDoor`):** Break pursuit by slamming reinforced doors behind the player (emits loud `PSNoiseTags::DoorSlam`, blocks the Velociraptor for ~4.5s before it rams through or re-routes)
  2. **Under-Desk / Crawlspace Hides (`APSHidingSpot`):** Break line of sight (LOS) first, then crouch into tight under-desk or maintenance crawlspace concealment (`bEnteredUnseen` tracked on entry)
  3. **Close-Range Flare Flinch:** Igniting/throwing a flare within ~3m forces a brief sensory flinch/recoil window to escape

---

## 6. Velociraptor AI Architecture
- **Single Apex Stalker:** One persistent, intelligent Velociraptor patrolling and hunting throughout Sector B
- **Perception (UE AI Perception):**
  - **Sight:** Cone-based vision modulated by player illumination level and hiding cover
  - **Hearing:** Reacts to `Footstep`, `FlareStrike`, `FlareActive`, `FlareBoxBreak`, `DoorDrag`, `DoorSlam`, `BreakerReset`, and `ExtractionGrind`
  - **Light / Flare Stimulus:** Detects ignited/thrown flares as high-priority visual/investigation attractors or close-range flinch triggers
- **Spatial Reasoning:** Environment Query System (EQS) & NavMesh scoring for ambush flanking, search-point sweeps, and line-of-sight checks
- **State Machine (`EPSRaptorState`):**
  1. `Patrol` — Methodical loop traversal across Sector B waypoints
  2. `Investigate` — Moves to inspect noise or light disturbances
  3. `SuspiciousLockOn` — Holds gaze on uncertain darkened silhouettes (tests player stillness freeze)
  4. `StalkAmbush` — Picks an out-of-sight corner ahead of player routes and camps briefly before sweeping
  5. `Chase` — Full-speed pursuit upon confirmed detection
  6. `Search` — Active sweep of last known position and nearby `APSHidingSpot`s after losing LOS

---

## 7. Spatialized Horror Audio & "Uneasy Silence" Architecture
- **Shared Attenuation (`Content/Audio/SA_PS_Spatial3D.uasset`):** 3D spatialization with natural distance falloff (`300..3500 cm`) and `1800 Hz` low-pass occlusion so doors, walls, and corridors realistically muffle distant threats.
- **Centralized Audio Helper (`UPSAudioHelper` / `PSAudioPaths`):** Null-safe C++ static loader and playback facade (`PlaySpatialSound`, `PlaySound2D`, `SpawnAttachedLoop`) mapping all 23 `USoundWave` assets in `Content/Audio/`.
- **"Uneasy Silence" Director (`APSAudioDirector`):**
  - Placed in `L_SectorB_Greybox.umap` (with fallback auto-spawn in `APSGameMode::BeginPlay`).
  - Drives the 2D facility power hum bed (`AMB_Lab_HumDrone`) and occasional spatialized pipe drips (`AMB_Distant_Drip`) across 8 Sector B emitter positions.
  - **Dynamic Threat Ducking:** Smoothly ducks the facility hum from `0.55` down to `0.05` over `1.5s` whenever the Velociraptor enters `StalkAmbush`, `SuspiciousLockOn`, or moves within `1200 cm` out of player camera line-of-sight — exposing quiet spatial cues like `SFX_Raptor_BreathSniff` and claw clicks (`SFX_Raptor_Step`). Restores slowly over `4.0s` once the threat clears.
- **Tactile & Camera Feedback Layer:**
  - **Player:** Stance-based footsteps (`Walk`/`Sprint`/`Crouch`), flare strike & attached burn loop, dynamic `SFX_Heartbeat_Loop` (ramps on Raptor `Chase` or stamina `< 30%`), subtle walk/sprint head-bob, and Signal Tracker raise/proximity beeps.
  - **Interactables:** Slow creak vs. loud screech shutter audio, slam-door bang + proximity camera shake (`<= 800 cm`), flare box glass shatter + shake, breaker clunk/hum, and 15-second extraction hydraulic grind + open.
  - **Velociraptor:** Stride-paced claw-click footsteps (`0.92..1.08` pitch jitter), attached breathing/sniffing loop during `Investigate`/`Search`/`StalkAmbush`, lock-on hiss, chase shriek (4s cooldown), flare flinch recoil, door-ram impact + proximity camera shake (`<= 1200 cm`), and capture jump-scare roar + camera snap + crimson/blackout HUD flash (`APSDebugHUD::TriggerCaptureFlash`).
