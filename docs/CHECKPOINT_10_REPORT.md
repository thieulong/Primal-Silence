# Primal Silence — Milestone 10 Checkpoint Report

**Date:** 2026-12-25  
**Engine:** Unreal Engine 5.9 (macOS arm64, Apple Clang 21.1.6 / Metal SM6)  
**Target Build:** `PrimalSilenceEditor Mac Development` — **0 errors, 0 project warnings**

---

## 1. Milestone 10 Summary

Milestone 10 delivers five coordinated upgrades across character scale/IK, predator AI, precision audio, interactive showcase tooling, and Sector B verticality:

1. **+30% Indoraptor Scale, Wall-Clip/Wall-Bite Fix, 4-Legged Patrol & 2-Legged Chase (`Source/PrimalSilence/AI/PSRaptorCharacter.h/.cpp`):**
   - Scaled `IndoraptorMeshScale` up by ~30% (`2.18f` → **`2.83f`**) with proportional capsule (`InitCapsuleSize(62.f, 148.f)`, `Height = 296 cm`), achieving a measured standing height of **`360.9 cm` (`3.61 m`)** (`minZ = -5.2 cm`, `maxZ = 355.8 cm`).
   - Added subtle close-range footstep camera shake (`<= 1200 cm`, scaled by distance and walk vs. chase, muted in `SneakAttack`).
   - Permanent wall-clipping & wall-bite fix: forward `ECC_WorldStatic` sphere sweep (`Radius = 40 cm`, `Distance = 160 cm`) clamping `IndoraptorPivot` X pullback up to `-85 cm`, plus dual-trace `ECC_Visibility` LOS in `CheckCaptureOverlap` from both capsule center (`+20 cm Z`) and head (`+120 cm Z`) to player chest (`+35 cm Z`).
   - Removed all exaggerated claw-splaying and forced straight-forward arm-pointing. Default patrol/search/investigate/sneak (~75–80%) uses grounded **4-legged quadrupedal IK** (`SolveQuadrupedalArmIK`) with low bent-down body, upward-angled menacing head, and floor-planted hands/feet (`Z >= GroundZ`), transitioning smoothly to **2-legged bipedal sprint** in `Chase` with natural pumping arms.
   - Calm heavy tail during normal movement, predatory tail-tip wiggle in `SuspiciousLockOn`/Curious mode, expanded patrol head scanning, and `TriggerDisappointedHeadShake()` (~1.4s horizontal shake on search end).
   - Exposed Showcase Gym hooks: `SetShowcaseMode(bool, bool)`, `TriggerShowcaseAction(int32)` (`0..11`), `ApplyPreviewQuadrupedPose(float)`, `ApplyPreviewStridePose(float, bool)`, and `SetQuadrupedStance(bool)`.

2. **220° Vision, 1-Layer Glass Sight, Glass Barrier Reroute, Sensitive Hearing & Silent SneakAttack (`Source/PrimalSilence/Core/PSTypes.h`, `Source/PrimalSilence/AI/PSRaptorAIController.h/.cpp`):**
   - Added `EPSRaptorState::SneakAttack` to `Core/PSTypes.h`.
   - Upgraded sight to **`220°` FOV** (`SightHalfAngleDeg = 110°`, `3800 cm` sight radius, `4200 cm` lose-sight radius) with `HasSightThroughMaxOneGlassLayer` (sees through 1 layer of observation glass / closed `APSSlidingGlassDoor`, blocked by 2+ glass layers or solid walls).
   - Sensitive directional hearing: immediate alert to movement/footsteps even from behind within **`1000 cm` (10 m)**, broken glass up to **`1500 cm` (15 m)**, plus wing-wide door slams / extraction grind.
   - Decisive 2-legged `Chase` (`ChaseTelegraphDuration = 0.35s`, `PlaySpotVocal`, `SetQuadrupedStance(false)`).
   - Glass-door barrier test (`1.5–2.0s` strike with `PlayDoorRamFeedback`) followed by flanking reroute to `RememberedFlankLocation`.
   - Silent `SneakAttack` (`600–1800 cm` when outside player's `±40°` view cone, 4-legged `290 cm/s`, muted footsteps/vocals) culminating in a `TriggerSneakAmbushHiss()` jumpscare + `0.0s` telegraph Chase snap at `<= 280 cm` or if the player turns within `550 cm`.

3. **Precision Equal-Loudness Audio Normalization & Exact Surface Mapping (`Scripts/process_user_audio.py`, `Content/Audio/*`, `PSAudioHelper`, `PSPlayerCharacter`):**
   - Processed all **23 user MP3s** into **50 clean 44.1 kHz 16-bit mono UE5 SoundWaves** (`35` Player + `15` Raptor) with `5 ms` spectral-flux zero-delay onset cropping (`3 ms` pre-onset lead-in), iterative active-RMS equal-loudness normalization (`-16.0 dBFS` footsteps/running, `-12.0 dBFS` raptor vocals), and `SA_PS_Spatial3D` attenuation.
   - Exact player surface priority mapping (`IsInMetalCrawlspaceZone` → metal vent, `IsInBrokenGlassZone` → glass, `IsInWetFloorZone` → water, `IsInWideHallZone` → hall walk / asphalt run, default → concrete) at `0.80x` (`-20%`) overall player movement volume.
   - Raptor footsteps `+50%` louder (`1.5f` patrol / `1.65f` chase, `1.18–1.28x` running pitch), muted during `SneakAttack`.

4. **Interactive Dinosaur Showcase Gym (`L_DinoGym_Showcase`) & Sector B Fit / Elevated Jump-and-Crawl Vent (`Source/PrimalSilence/Gym/*`, `PSSectorBLayoutActor`, `PS*Door`, `Config/DefaultEngine.ini`):**
   - Created `APSDinoGymBuilder`, `APSDinoGymGameMode`, `APSDinoGymPlayerController`, and `APSDinoGymHUD` powering the new bright `40m × 40m` showcase map **`Content/Maps/L_DinoGym_Showcase.umap`** with 1m metric floor grid, `1m/2m/3m/4m` Scale Reference Wall, Glass-Door Barrier Test Corner, locked neutral studio exposure (`AutoExposureBias = 1.6f`, `Min == Max == 0.35f`), and Ghost Mode inspection.
   - Raised Sector B `CeilingZ` to **`480 cm`**, all doorways/archways and door classes (`PSMouseDragDoor`, `PSSlamDoor`, `PSSlidingGlassDoor`, `PSLabDoor`) to **`385 cm`** clearance, Indoraptor spawn Z to **`152 cm`**, and `RecastNavMesh` config to **`AgentRadius=62.0, AgentHeight=300.0, AgentMaxStepHeight=38.0`**.
   - Audited Crawlspaces #1 & #2 and added **Crawlspace #3 — Elevated Maintenance Jump-and-Crawl Vent** (`Z = 155 cm` interior floor, `130 cm` clear height) connecting Zone 2 North Side Lab ↔ Zone 3 Server Wing with climbable stepped crates (`76 cm` + `148 cm`) on both sides, hazard framing, warm amber conduit lighting, and `APSCrawlspaceNavBlocker`.

---

## 2. How to Open & Use `L_DinoGym_Showcase` in Unreal Engine 5.9

1. Open `PrimalSilence.uproject` in **Unreal Engine 5.9**.
2. In the **Content Browser**, open **`Content/Maps/L_DinoGym_Showcase.umap`** (`File → Open Level → /Game/Maps/L_DinoGym_Showcase`).
3. Press **Play (PIE)** (`Alt+P` / Play button).
   - `APSDinoGymGameMode` automatically enables **Ghost / Invisible Mode** on the player so you can walk around and inspect the Indoraptor safely from any angle, and switches the Indoraptor into **Showcase Mode**.
   - The translucent left-side HUD (`APSDinoGymHUD`) displays all live keybindings, active action, movement mode, and last triggered audio cue.

### Dinosaur Showcase Gym Controls

| Key | Action / Behavior |
|---|---|
| **`1`** | Patrol (4-Legged Quadruped) |
| **`2`** | Patrol (2-Legged Brief Upright) |
| **`3`** | Run / Chase (2-Legged Heavy Sprint) |
| **`4`** | Attack (Hiss Lunge) |
| **`5`** | Search (Scan & Growl) |
| **`6`** | Sneak Attack (Silent 4-Legged Stalk + Hiss Jumpscare) |
| **`7`** | Roar (`scream` / `screech`) |
| **`8`** | Curious (Head Tilt + Predatory Tail Wiggle) |
| **`9`** | Bend Down (Low Quadruped Look-Up) |
| **`0`** | Stand Up (Tall Bipedal Scan) |
| **`-`** | Disappointed Head Shake (~1.4s horizontal shake) |
| **`=`** | Glass-Door Barrier Test & Flanking Reroute (`Y = +700 cm` test corner) |
| **`M`** | Toggle **Roaming** vs. **Walk-in-Place** |
| **`N`** | Cycle & play all **10 Raptor Audio Cues** (`UPSAudioHelper::PlayRaptorAudioCueByIndex`) |
| **`I`** | Toggle Ghost / Invisible Mode |

---

## 3. Normalized Audio Summary Table (23 MP3s → 50 UE5 SoundWaves)

All clips were processed via `Scripts/process_user_audio.py` to `44.1 kHz 16-bit mono WAV` (`5 ms` spectral-flux onset detection, `3 ms` zero-delay pre-onset crop, `2 ms` anti-click fade-in, `15 ms` tail fade-out) and imported with `SA_PS_Spatial3D` attenuation (`bLooping=True` on `Raptor_Rumble_Loop`).

| Category | Source MP3 | Raw (s) | Slices | Output Assets | Durations (s) | Active RMS (dBFS) | Peak (dBFS) |
|---|---|---:|---:|---|---|---|---:|
| Player | `footstep-asphalt.mp3` | 0.42 | 1 | `Player_Footstep_Asphalt` | 0.28s | -16.0 | -1.5 |
| Player | `footstep-concrete.mp3` | 0.48 | 1 | `Player_Footstep_Concrete` | 0.28s | -16.1 | -1.9 |
| Player | `footstep-glass.mp3` | 11.76 | 3 | `Player_Footstep_Glass_01..03` | 0.38s, 0.38s, 0.38s | -16.0, -16.0, -16.0 | -1.6, -1.9, -1.6 |
| Player | `footstep-grass.mp3` | 11.26 | 3 | `Player_Footstep_Grass_01..03` | 0.38s, 0.38s, 0.38s | -16.0, -16.0, -16.1 | -1.6, -1.6, -1.8 |
| Player | `footstep-hall.mp3` | 10.87 | 3 | `Player_Footstep_Hall_01..03` | 0.38s, 0.38s, 0.38s | -16.0, -16.0, -16.0 | -2.9, -3.9, -3.2 |
| Player | `footstep-water.mp3` | 14.34 | 3 | `Player_Footstep_Water_01..03` | 0.38s, 0.38s, 0.38s | -16.0, -16.0, -16.1 | -1.7, -1.6, -2.0 |
| Player | `running-asphalt.mp3` | 8.10 | 3 | `Player_Running_Asphalt_01..03` | 0.38s, 0.38s, 0.38s | -16.0, -16.1, -16.0 | -1.7, -1.8, -1.6 |
| Player | `running-concrete.mp3` | 3.08 | 3 | `Player_Running_Concrete_01..03` | 0.38s, 0.38s, 0.33s | -16.1, -16.1, -16.0 | -1.7, -1.8, -1.5 |
| Player | `running-dirt.mp3` | 14.58 | 3 | `Player_Running_Dirt_01..03` | 0.38s, 0.38s, 0.38s | -16.1, -16.0, -16.1 | -1.8, -1.9, -1.9 |
| Player | `running-grass.mp3` | 1.99 | 3 | `Player_Running_Grass_01..03` | 0.36s, 0.36s, 0.32s | -16.0, -16.0, -16.1 | -1.6, -1.5, -1.5 |
| Player | `running-gravel.mp3` | 5.17 | 3 | `Player_Running_Gravel_01..03` | 0.38s, 0.38s, 0.38s | -16.0, -16.0, -16.0 | -1.6, -1.6, -1.6 |
| Player | `running-water.mp3` | 137.76 | 3 | `Player_Running_Water_01..03` | 0.38s, 0.38s, 0.38s | -16.0, -16.0, -16.0 | -1.6, -1.7, -1.7 |
| Player | `running_crawling-metal.mp3` | 21.79 | 3 | `Player_Running_Crawling_Metal_01..03` | 0.38s, 0.38s, 0.38s | -16.0, -16.0, -16.0 | -2.8, -1.9, -3.7 |
| Raptor | `footstep.mp3` | 5.11 | 3 | `Raptor_Footstep_01..03` | 0.38s, 0.38s, 0.38s | -16.0, -16.0, -16.0 | -5.7, -5.9, -8.1 |
| Raptor | `running.mp3` | 3.38 | 3 | `Raptor_Running_01..03` | 0.38s, 0.38s, 0.38s | -16.0, -16.0, -16.0 | -4.8, -5.3, -4.8 |
| Raptor | `groan.mp3` | 2.62 | 1 | `Raptor_Groan` | 1.99s | -12.0 | -1.2 |
| Raptor | `growl.mp3` | 3.72 | 1 | `Raptor_Growl` | 2.83s | -12.0 | -3.5 |
| Raptor | `hiss.mp3` | 8.93 | 1 | `Raptor_Hiss` | 1.50s | -12.1 | -1.0 |
| Raptor | `rumble.mp3` | 2.23 | 2 | `Raptor_Rumble`, `Raptor_Rumble_Loop` | 1.61s, 4.05s | -12.0, -12.1 | -1.1, -1.4 |
| Raptor | `scream.mp3` | 2.18 | 1 | `Raptor_Scream` | 2.15s | -12.0 | -1.4 |
| Raptor | `screech.mp3` | 3.70 | 1 | `Raptor_Screech` | 2.55s | -12.0 | -1.4 |
| Raptor | `soft-growl.mp3` | 3.55 | 1 | `Raptor_Soft_Growl` | 3.37s | -12.1 | -1.3 |
| Raptor | `squeal.mp3` | 2.26 | 1 | `Raptor_Squeal` | 1.31s | -12.0 | -1.0 |

---

## 4. Build, Dual-Map Bake, NavMesh & Scale Verification

| Check | Result |
|---|---|
| **C++ Build (`PrimalSilenceEditor Mac Development`)** | **PASS** — 0 errors, 0 project warnings |
| **`Content/Maps/L_SectorB_Greybox.umap`** | **PASS** — Re-baked cleanly (`BuildSectorBLayout` + `RebuildNavigation`), **0 MapCheck errors/warnings on load**, **0 `CachedLightingPreExposure` warnings**, 480 cm ceiling / 385 cm doorways, Crawlspace #3 elevated vent at `Z = 155 cm` |
| **`Content/Maps/L_DinoGym_Showcase.umap`** | **PASS** — Created & baked cleanly (`DefaultGameMode = APSDinoGymGameMode`, `BuildDinoGym` + `ANavMeshBoundsVolume` + `RebuildNavigation`), **0 MapCheck errors/warnings on load**, **0 `CachedLightingPreExposure` warnings** |
| **NavMesh Config (`Config/DefaultEngine.ini`)** | `AgentRadius=62.0`, `AgentHeight=300.0`, `AgentMaxStepHeight=38.0`, `RuntimeGeneration=Dynamic` |
| **Measured `+30%` Indoraptor Height** | **`360.9 cm` (`3.61 m`)** (`minZ = -5.2 cm`, `maxZ = 355.8 cm`, `loc Z = 152.0 cm`) — verified on both maps and against the `1m/2m/3m/4m` Scale Reference Wall |

---

## 5. Visual Verification (`1600×900` RGB PNGs)

All screenshots were captured headlessly via `Scripts/capture_inspection_views.py` (never saving either `.umap` during capture) and visually inspected:

- **`docs/screenshots/08_Indoraptor_MidStride.png` — PASS:** Heavy `+30%` 2-legged bipedal sprint with natural arm posture (zero claw-splaying), grounded planted foot, open jaw, and zero wall clipping against the raised 385 cm doorway & 480 cm corridor.
- **`docs/screenshots/10_DinoGym_Overview.png` — PASS:** Bright studio `L_DinoGym_Showcase` arena showing the `+30%` Indoraptor (`3.61 m`) directly beside the `1m/2m/3m/4m` Scale Reference Wall (crown positioned clearly between the 3m and 4m bars), 1m metric floor grid, overhead softboxes, and Glass-Door Barrier Test Corner.
- **`docs/screenshots/11_DinoGym_Quadruped_Stalk.png` — PASS:** Authentic 4-legged bent-down stalking pose (`ApplyPreviewQuadrupedPose(0.25)`) after two iterative visual-QA fixes with `@dino-rig-wallfix` — both front hands and hind feet cleanly planted on the floor (zero clipping/floating), horizontal tail, and head angled upward looking menacingly ahead.
- **`docs/screenshots/12_SectorB_ElevatedVent.png` — PASS:** Sector B Crawlspace #3 elevated maintenance vent (`Z = 155 cm`) clearly reachable via sturdy hazard-trimmed stepped crates (`76 cm` + `148 cm`) with warm amber interior conduit lighting.

---

## 6. Storage & Repository Hygiene

- **SSD Free Space (`/Volumes/SSD-250GB`):** **93 GiB available** (`140 GiB` used / `233 GiB` total, **60% capacity**)
- **`Content/` Disk Usage:** **32 MB total**
  - `Content/Characters`: `20M`
  - `Content/Audio`: `6.6M`
  - `Content/Materials`: `4.0M`
  - `Content/Maps`: `556K` (`L_SectorB_Greybox.umap` + `L_DinoGym_Showcase.umap`)
- **Git LFS & Hygiene:** Zero `Intermediate/`, `Saved/`, `Binaries/`, `Models/`, `Sounds/`, or temporary files staged; all `.uasset`, `.umap`, and `.png` binaries tracked cleanly via Git LFS.
