# Checkpoint 19 Report — Performance & Rendering Fix, Clean Sunset Forest, Tiled 3D Dirt/Grass Tunnel 14–16, Sealed Tunnel Collars, Audible Audio Overhaul, Charged Flare Throw & Dense Blood Trails

**Milestone:** 19  
**Engine:** Unreal Engine 5.9 (macOS Apple Silicon, `PrimalSilenceEditor Mac Development`)  
**Build Status:** `Result: Succeeded` — **0 errors** (13.41s UBA compile)  
**NavMesh Verification:** **`40/40 VALID (100.0%)`** (`AgentRadius=62`, `AgentHeight=300`, `AgentMaxSlope=46`)  
**Git Policy:** Local `git commit` ONLY (**no `git push`**). `Content/KiteDemo/` remains excluded in `.gitignore`. Original Season 1 (`Map1.umap`) and Season 2 (`ModSci_Engineer/Maps/*`) source maps untouched.

---

## 1. Lane 1 — Engine Performance, Controls, Audio Routing & Charged Flare Physics

- **Renderer Budgets (`Config/DefaultEngine.ini` under `[/Script/Engine.RendererSettings]`):**
  - `r.Shadow.Virtual.Enable=1` (retained)
  - `r.Shadow.Virtual.MaxPhysicalPages=4096`
  - `r.Shadow.Virtual.Clipmap.LastLevel=18`
  - `r.Shadow.Virtual.NonNanite.IncludeInCoarsePages=0`
  - `r.Streaming.PoolSize=2048`
  - `r.LumenScene.SurfaceCache.AtlasSize=8192`
- **Mouse Look Sensitivity (-25%):** `APSPlayerCharacter::MouseLookSensitivity` reduced from `0.45f` to **`0.3375f`**.
- **Player Footsteps Default to Concrete (`PSPlayerCharacter.cpp`):** Removed `bIsSciFiFacilityMap` and `IsInWideHallZone()` from the metal-vent branch in `PlaySurfaceAwareFootstep()`. Standard walk, crouch, sprint, and jump-landing footsteps in `ResearchFacility` now play `UPSAudioHelper::PlayRandomPlayerWalkConcrete` (`/Game/Audio/Player/Player_Footstep_Concrete`), with stride cadence, volume, and slight pitch variation (`1.05x` sprint, `0.96x` crouch). Metal vent footsteps trigger only inside actual metal crawlspaces.
- **Louder, Wider Indoraptor Footsteps (`PSAudioHelper.cpp`, `PSRaptorCharacter.cpp`):**
  - `GetRaptorSpatialAttenuation()`: `DistanceAlgorithm = NaturalSound`, `InnerRadius = 700.0f` (up from `350.0f`), `FalloffDistance = 4800.0f`, `dBAttenuationAtMax = -24.0f` (up from `-42.0f`).
  - `APSRaptorCharacter::OnFootPlant()`: `StepVolume` raised to **`2.8f`** (walking/stalking) and **`4.0f`** (running/charging).
- **Charged `T` Flare Throw & 3D Tumble/Bounce Physics (`PSPlayerCharacter.h/.cpp`, `PSFlareActor.h/.cpp`):**
  - Bound `ThrowFlareAction` (`T`) to `Started`, `Completed`, and `Canceled`.
  - Holding `T` enters a visible first-person wind-up pose with escalating hand tremor (`FlareThrowHoldTime` clamped `0.0f..1.1f`); releasing triggers a crisp forward throw-swing (`0.22s`).
  - Quick tap (`< 0.18s`) tosses at **`625 cm/s`**; charged hold (`0.18s..1.1s`) smoothly interpolates launch speed from **`650 cm/s` to `1450 cm/s`**.
  - `APSFlareActor::LaunchFlare()` launches with a tilted release angle and full 3D angular tumble (`360–540 deg/s` end-over-end pitch + yaw/roll tumble), preserves 1–2 physical floor bounces with `±10°–22°` randomized lateral/yaw deflection, and smoothly settles flat (`Pitch -> 0, Roll -> 0`) once bounce energy drops.

---

## 2. Lane 2 — Audio DSP Loudness Boost & Dense 2K Dark Blood / Claw Decals

- **Raptor Footsteps DSP (`Scripts/import_m18a_audio.py`):**
  - Re-processed `Sounds/Raptor/footstep.mp3` into `/Game/Audio/Raptor/Raptor_Footstep_01..03` with low-end thump emphasis (`110 Hz, Q=0.85, +6.5 dB` covering 60–180 Hz), soft-knee compression (`+6.73` to `+7.60 dB` RMS boost), and `-0.20 dBFS` peak normalization:
    - `Raptor_Footstep_01`: RMS `-12.60 -> -5.00 dBFS` (`+7.60 dB`), Peak `-0.20 dBFS`
    - `Raptor_Footstep_02`: RMS `-11.80 -> -5.07 dBFS` (`+6.73 dB`), Peak `-0.20 dBFS`
    - `Raptor_Footstep_03`: RMS `-11.43 -> -4.49 dBFS` (`+6.94 dB`), Peak `-0.20 dBFS`
  - Verified `/Game/Audio/Player/Player_Footstep_Concrete` (`0.38s`, Peak `-1.50 dBFS`) imported cleanly.
- **Dense 2K Handprint Drag Trails & Darkened Claw Marks (`Scripts/build_blood_trails_m17.py`):**
  - Preserved strict dark dried-crimson palette (`G > B`, zero magenta/pink, zero splatter dots).
  - Widened all 12 finger/palm drag lanes with continuous palm/body smear coverage (`alpha = 0.86–0.98`) so handprint drag trails read unmistakably in dark corridors.
  - Replaced bright white claw borders with dark gouged steel (`0.020–0.052` linear) + dark crimson blood edges and darkened claw material (`roughness=0.52, metallic=0.32, specular=0.22`).
  - `2K_TEXTURE_AUDIT`: `16` textures, `all_2048=true`, `all_never_stream=true`, all 5 decal materials compiled & warmed.

---

## 3. Lane 3 — Clean Sunset Forest, Tiled 3D Dirt/Grass Tunnel 14–16, Sealed Collars & Longer Trails

- **Non-Clipping, GPU-Optimized Sunset Forest (`Scripts/build_scifi_combined_map.py`):**
  - Deleted the broken `s1_forest_zones` interior box `(950..3350, -3900..-2650, Z=480)` that previously spawned 20 trees inside S1 NorthHall/Bridge.
  - Enforced 10 Facility Interior Exclusion AABBs + **`750 cm` (7.5 m)** canopy clearance buffer: **`interior_tree_violations = 0`** across all **97** `PS_Forest_*` trees (`267` total forest actors: `97` trees, `56` rocks/cliffs, `114` foliage).
  - **VSM / Lumen / Streaming Optimization:** `hero_shadow_trees = 7` (closest Exit Door framing trees only), `shadow_disabled = 313`, `dfl_disabled = 320`, `lumen_disabled = 320`, all `CanEverAffectNavigation = False`.
- **Tunnel 14–16 Tiled 3D Dirt/Grass Floor:**
  - Replaced stretched cubes with **40 uniform 1:1 UV square dirt/soil tiles** (`360 × 360 cm`, `MI_Forest_Path_001B`) plus 3D low-profile earth mounds, `SM_FieldGrass_01` tufts (with `mat_dark_soil` indoor override to prevent SSS blowout), `SM_DeadLeaves`, and mossy `SM_River_Rock_01` clusters (`NoCollision + NoNav`).
- **Sealed Tunnel Bulkhead Collars (`09`, `12`, `14`, `15`):**
  - Spawned **71** visible dark metallic bulkhead collar frames (`M_PS_DarkLabWall`, `BlockAll`) and continuous full-height perimeter backing slabs along Locations `09 -> 12 -> 14 -> 15` with `>= 348 cm` clear width and `>= 418 cm` clear height for the Indoraptor.
- **Longer Blood Drag Trails:**
  - Scattered **145** horror decals (`100` blood including `59` chained `5.4–8.4 m` handprint drag trail segments, `45` claw marks including `24` wall claws).

---

## 4. Phase 4 Audits & Visual Verification Screenshots (`docs/screenshots/`)

- **NavMesh Matrix:** **`40/40 VALID (100.0%)`**
- **Facility Interior Tree Violations:** **`0`** (97 trees audited against 10 interior AABBs + 750 cm buffer)
- **Engine Log Audit:**
  - `TEXTURE STREAMING POOL OVER`: **`0`**
  - `Lumen surface cache atlas oversubscribed`: **`0`**
  - `[VSM] Non-Nanite Marking Job Queue overflow`: **`0`** during map build/save (`1` single-frame spike only during headless `capture_m19_views.py`'s 12-back-to-back synchronous `SceneCapture2D` warmup loop in one tick; eliminated for normal 1-view/frame PIE by `MaxPhysicalPages=4096`, `Clipmap.LastLevel=18`, `IncludeInCoarsePages=0`, and `313` shadow-disabled exterior meshes).
- **Captured Verification Screenshots (`1600×900`, Preset 2 Deep Horror):**
  1. `docs/screenshots/63_M19_Window_CleanSunsetForest.png` — Golden sunset light streaming through spaced trees outside S1 NorthHall window with zero interior clipping.
  2. `docs/screenshots/64_M19_ExitDoor_Open_ForestView.png` — Dark heavy-steel Exit Door open with green OMNY reader looking straight into sunlit sunset forest grove.
  3. `docs/screenshots/65_M19_Tunnel14_16_3DDirtGrassFloor.png` — Uniform 1:1 tiled earthy dirt floor + 3D mounds, dark tufts, dead leaves, and handprint drag trail (zero stretched yellow wood, zero glowing white grass).
  4. `docs/screenshots/66_M19_Tunnel09_12_14_15_SealedJoints.png` — Visible dark metallic bulkhead collars sealing Bridge 09 and Tunnel 12–15 turn joints with zero gaps.
  5. `docs/screenshots/67_M19_DenseBloodHandprintTrail_And_DarkClaws.png` — Dense dark dried-crimson handprint drag trail paired with dark gouged steel/crimson claw marks (zero white borders).
