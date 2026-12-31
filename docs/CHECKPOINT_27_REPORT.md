# Checkpoint 27 Report — Level 1 GitHub Lock + Ember 2025 T-Rex Upgrade & Scary RedwoodForest

**Milestone:** 27 (Level 1 GitHub Lock + Map 2 Foundations)  
**Engine:** Unreal Engine 5.9 (macOS Apple Silicon, `PrimalSilenceEditor Mac Development`)  
**Build Status:** `Result: Succeeded` — **0 errors** (4.25s incremental UBA compile after UE 5.9 `UPoseableMeshComponent` API alignment)  
**Level 1 (`/Game/Maps/ResearchFacility`) Final Lock:** **`48/48 VALID (100.0%)`** NavMesh (`RuntimeGeneration=Static`), `0` interior tree/rock violations, `0` Texture Streaming / VSM / Lumen warnings, ultra-subtle `1.90` Indoraptor eyes, unused Indoraptor folders cleanly moved to `~/.Trash`.  
**Map 2 (`/Game/Maps/RedwoodForest`) Foundation:** Duplicated cleanly from `/Game/Redwood/Maps/Demo_Map` (original untouched), scary stormy-sunset dusk lighting, `28` giant canopy redwoods + `30` moss boulders + `10` fallen logs all `Landscape`-traced (`spawned_z_range = [-35.0 .. 157.3] cm`), `trex_count = 0`, `shader_issues = 0`.  
**GitHub Sync:** Committed on `main` and pushed to **`origin/main`**. `Content/KiteDemo/` and `Content/Redwood/` (`2.1 GB`) remain excluded in `.gitignore`.

---

## 1. Lane 1 — Ultra-Subtle Indoraptor Eyes (`1.90`) & Unused Indoraptor Cleanup

- **55–60% Dimmer Indoraptor Eyes (`PSRaptorCharacter.cpp`, `Scripts/build_jwe2_eye_emissive.py`, `M_Indoraptor_JWE2_PBR_V2`):**
  - Audited `M_Indoraptor_JWE2_PBR_V2`: confirmed zero hidden internal multipliers (`MP_EMISSIVE_COLOR = T_Indoraptor_JWE2_EyeEmissive.R * EyeGlowColor(1.0, 0.78, 0.04) * EyeEmissiveStrength`).
  - Reduced `EyeEmissiveStrength`: Idle/Patrol/Search/Investigate/Suspicious/Bent-Down `4.75f -> 1.90f`, Chase/Showcase `5.45f -> 2.35f`; re-baked `M_Indoraptor_JWE2_PBR_V2` with `1.90` default and zero headlight bloom halo.
- **Moved 5 Unused Indoraptor Folders to `~/.Trash` (Verified 0 Active References):**
  - `Models/indoraptor`, `Models/indoraptor-jurassic-world-fallen-kingdom`, `Models/indoraptor-jwe`, `Models/indoraptor-model`, and unreferenced legacy `Content/Characters/Indoraptor/`.
  - Kept `Models/jwe2-indoraptor` and `Content/Characters/Raptor/JWE2/` 100% intact.

---

## 2. Lane 2 — Official Map 2: Scary Stormy-Sunset `/Game/Maps/RedwoodForest.umap`

- **Idempotent Map 2 Builder (`Scripts/build_redwood_forest_map.py`, `Content/Maps/RedwoodForest.umap`):**
  - Duplicated `/Game/Redwood/Maps/Demo_Map` -> `/Game/Maps/RedwoodForest`, verified `PlayerStart` on main trail `(5394.1, -289.9, 181.9)`, set `WorldSettings.default_game_mode = /Script/PrimalSilence.PSGameMode`, confirmed `trex_count = 0` and `shader_issues = 0`.
  - **Scary Stormy Sunset / Dusk Lighting:** Low sun (`pitch = -8.0°, yaw = 155°`, amber-crimson `RGB(255,132,82)`, `2.6 lux`), cooled slate-blue `SkyLight` (`0.30`), moody `ExponentialHeightFog` (`FogDensity = 0.0024`, `FogMaxOpacity = 0.55`, `StartDistance = 900 cm`, `VolumetricFog = True`), and unbound `PS_Redwood_DuskPostProcess` (`AutoExposureBias = -1.55`, `Vignette = 0.45`, `Bloom = 0.18`).
  - **Giant Canopy Trees & Ground-Traced Stealth Cover:** `Landscape`-only multi-trace placed `28` towering Redwoods (`1.30x–1.58x`), `30` large moss boulders (`3.6x–6.4x`), and `10` fallen-log hiding alcoves (`1.25x–1.45x`) dead-flush on terrain (`spawned_z_range = [-35.0 .. 157.3] cm`).

---

## 3. Lane 3 — Ember 2025 T-Rex Upgrade, IK Retargeting, Zero Foot-Skating, Grounded Curled Sleep & 4 New Behaviors

- **Ember 2025 Import & Realistic Non-Plastic Skin + Photoreal Amber Eyes (`Scripts/import_trex_ember.py`, `/Game/Characters/TRexEmber/`):**
  - Imported `Ember_2025.fbx` -> `/Game/Characters/TRexEmber/SK_TRex_Ember` (`161` bones, `5.20 m` apex height at `1.0484x` scale).
  - Built `M_TRex_Ember_Skin` (real 2K roughness remapped to matte/leathery `0.42–0.78`, `Specular=0.35`, 2K `RG` normal boosted `1.25x`, zero plastic gloss) and `M_TRex_Ember_Eye` (1K photoreal amber iris, cornea roughness `0.08`, subtle tapetum glow `1.0`).
- **UE 5.9 IK Rig & Batch Animation Retargeting (`IKR_TRex_Turok`, `IKR_TRex_Ember`, `RTG_TRex_TurokToEmber`):**
  - Batch-retargeted **25 showcase animations** into `/Game/Characters/TRexEmber/Animations/Anim_TRexEmber_*` and swapped `APSTRexCharacter` to `SK_TRex_Ember`.
- **Zero Foot-Skating Stride Sync (`PSTRexCharacter.h/.cpp`):**
  - Added `CalibrateStrideSpeeds()` sampling `def_foot_joint_L` across walk/stalk/sprint clips and live `UpdateStridePlayRateSync()` (`PlayRate = Clamp(CurrentSpeed2D / ClipRefSpeed, 0.35, 1.85)`).
- **Grounded Curled-Up Flat Sleeping (`[=]`) + 4 New Behaviors (`[U]`, `[I]`, `[O]`, `[P]`):**
  - Added `UPoseableMeshComponent* PoseMesh` driving `SK_TRex_Ember`:
    - `[=]` (11) Sleeping: drops `def_c_hips_joint` `-255 cm` flat to ground, rolls onto flank/belly (`62° ± 10°` slow belly-shift), tucks hind legs underneath, curls neck/head flat and wraps tail, with rhythmic `def_c_chestBreath_joint` breathing.
    - `[U]` (12) Ground & Air Sniffing (`Sniff Trail`), `[I]` (13) Curious Cover/Car Peek (`±36°` skull tilt), `[O]` (14) Territorial Foot-Stomp & Warning Growl (`1.35f` camera shake), `[P]` (15) Sleep -> Wake-Up Stand & Apex Roar.
  - Updated `PSDinoGymPlayerController` & `PSDinoGymHUD` for all **16** `T-REX (EMBER 2025)` keys (`[G]` Ghost Mode, `[T]` Switch Dino, `[M]` Roam/Treadmill).

---

## 4. Phase 4 Visual QA Screenshots (`Saved/Screenshots/Milestone27/`)

All 4 `1600×900` 24-bit opaque PNGs captured read-only (`Scripts/capture_m27_views.py`, zero `.umap` saved) and visually verified at high resolution:
1. `103_M27_Indoraptor_UltraSubtleEyes.png` — Pitch-dark close-up confirming `1.90` ultra-subtle sinister amber-yellow eye with razor-sharp black vertical slit pupil and zero bloom halo.
2. `104_M27_TRex_Ember_Standing_SkinAndEyes.png` — `Ember_2025` standing in DinoGym proving realistic non-plastic leathery scales AND vivid photoreal amber eye.
3. `105_M27_TRex_Ember_SleepingFlatCurled.png` — `Ember_2025` with `[=]` Sleeping triggered lying **completely flat & curled on the ground** with folded legs, curled tail, and head resting on the floor.
4. `106_M27_RedwoodForest_ScarySunset_BouldersAndTrees.png` — `/Game/Maps/RedwoodForest` stormy-sunset dusk twilight atmosphere (`spawned_z_range = [-35.0 .. 157.3] cm`, `0` shader issues, `0` T-Rex).
