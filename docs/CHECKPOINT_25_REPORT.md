# Checkpoint 25 Report — Level 1 Final Fix (Closed Bind-Pose Jaw, Dimmer Eyes, Apple Silicon Perf & Crisp Claw Rollback)

**Milestone:** 25 (Level 1 Final Fix)  
**Engine:** Unreal Engine 5.9 (macOS Apple Silicon, `PrimalSilenceEditor Mac Development`)  
**Build Status:** `Result: Succeeded` — **0 errors** (17.03s UBA compile)  
**NavMesh Verification (`/Game/Maps/ResearchFacility`):** **`48/48 VALID (100.0%)`** (including all 4 Upper Observatory waypoints, now `RuntimeGeneration=Static` for zero CPU tile-rebuild hitches)  
**Interior Intrusion Audits:** **`interior_tree_violations = 0`**, **`interior_bbox_violations = 0`** (`canopy_clearance_cm = 920.0`, `79` exterior overlaps rejected at spawn)  
**Map Build Engine Warnings:** `TEXTURE STREAMING POOL OVER = 0`, `[VSM] Non-Nanite Marking Job Queue overflow = 0`, `Lumen surface cache atlas oversubscribed = 0`  
**Git Policy:** Local `git commit` ONLY (**no `git push`**). `Content/KiteDemo/` remains excluded in `.gitignore`. Original Season 1 (`Map1.umap`) and Season 2 (`ModSci_Engineer/Maps/*`) source maps untouched.

---

## 1. Lane 1 — REAL Closed-Mouth Fix (Bind-Pose Compensation) & 50% Dimmer Predator Eyes

- **Closed Bind-Pose Jaw Compensation (`PSRaptorCharacter.h/.cpp`):**
  - Added calibrated `JWE2JawClosedOffsetDeg = 32.0f` compensating for the JWE2 mesh's sculpted open bind pose (`lipUpr4 +21.4°` vs. `lipLwr4 -22.2°`).
  - Removed the `ClampedJawOpenDeg > 0.01f` early-out guard in Step 5b of `ApplySkeletalBonePose()` so `def_c_jaw_joint_072` ALWAYS applies `NetJawDeltaDeg = JWE2JawClosedOffsetDeg - ClampedJawOpenDeg`:
    - At `JawOpenDeg = 0°` (Patrol, Search, Investigate, Suspicious, silent Chase, previews): lower jaw pitches UP `+32°` so upper and lower teeth are **genuinely shut / interlocked** with zero gap and zero clipping.
    - During loud vocals (`Raptor_Call`, `Raptor_Hiss`, `Raptor_Scream`, `Raptor_Screech`) and Capture bites: opens from the closed baseline using the balanced `45%` upper skull lift / `55%` lower jaw drop (`48°` total gape) for the exact `USoundBase::GetDuration()` of the clip, then shuts cleanly again.
- **50% Less Bright Predator Eyes (`PSRaptorCharacter.h/.cpp`, `Scripts/build_jwe2_eye_emissive.py`, `M_Indoraptor_JWE2_PBR_V2`):**
  - Halved `EyeEmissiveStrength` from M24: Idle/Patrol/Search/Investigate/Suspicious/Quadruped/Camp `14.0f -> 6.8f`, Chase/Showcase `15.0f–16.0f -> 7.8f`.
  - Re-baked `/Game/Characters/Raptor/JWE2/M_Indoraptor_JWE2_PBR_V2` with `6.8` default, preserving the razor-sharp dark vertical slit pupil with zero white-out bloom.

---

## 2. Lane 2 — Apple Silicon Mac Performance & 60 FPS Smoothness

- **`Config/DefaultEngine.ini`:**
  - `[/Script/NavigationSystem.RecastNavMesh]`: `RuntimeGeneration=Dynamic -> Static` (eliminates runtime NavMesh tile rebuild CPU hitches).
  - `[/Script/Engine.RendererSettings]`: `r.ScreenPercentage=80` (~36% lower pixel shading cost on Retina with TSR `r.AntiAliasingMethod=4`), `r.Shadow.Virtual.MaxPhysicalPages=2048`, `r.LumenScene.SurfaceCache.AtlasSize=4096`, `r.Lumen.Reflections.DownsampleFactor=2`, `r.Lumen.ScreenProbeGather.DownsampleFactor=32`, `r.PSOPrecaching=1`.
  - `[SystemSettings]`: `r.VSync=1`, `t.MaxFPS=60`, `r.ScreenPercentage=80`, `r.PSOPrecaching=1`.
- **`Config/DefaultScalability.ini` (new):**
  - Reinforced Apple Silicon Lumen/Reflection/VSM caps across High (`@2`) and Epic (`@3`) scalability tiers so Editor/PIE presets don't override them upward.
- **`Source/PrimalSilence/Player/PSPlayerController.cpp`:**
  - Applied `r.VSync 1` and `t.MaxFPS 60` in `BeginPlay()` for rock-steady frame pacing.

---

## 3. Lane 3 — Clean Pre-M24 Claw/Blood Rollback & Map GPU Smoothness

- **Clean Pre-M24 (`43ee164`) Claw & Blood Rollback (`Scripts/build_blood_trails_m17.py`, `Scripts/build_scifi_combined_map.py`):**
  - Restored `build_blood_trails_m17.py` and `scatter_blood_and_claw_decals()` to exact `43ee164` (`total_decals = 168`: `124` blood decals, `44` crisp unstretched claw marks; `138` floor, `30` wall) and removed orphaned `M_PS_ClawMarks_Curved` / `T_PS_ClawMarks_Curved*` assets.
  - Preserved all M24 structural wins: restored `S1_NorthHall (08)` West window wall + flush flat hidden collision bridge, all 4 Upper Observatory patrol waypoints (`48/48 VALID`), and darker grey red-lit `M_PS_SteamPuff`.
- **Map GPU Smoothness (`Scripts/build_scifi_combined_map.py`):**
  - Switched `M_PS_SteamPuff` translucent lighting mode to `TLM_VOLUMETRIC_PERVERTEX_NONDIRECTIONAL`.
  - Disabled `cast_shadows` on secondary/ambient fill lights (keeping shadows only on primary hero red-tunnel SpotLights, emergency red lights, `RotatingBeacon`s, and `FlickeringCeiling` lights) and set `max_draw_distance = 5000.0` / `max_distance_fade_range = 1000.0` across corridor/room PointLights and SpotLights.

---

## 4. Phase 4 Visual QA Screenshots (`Saved/Screenshots/Milestone25/`)

All 3 `1600×900` 24-bit opaque PNGs captured read-only (`Scripts/capture_m25_views.py`, zero `.umap` saved) and visually verified at high resolution:
1. `96_M25_JWE2_ClosedMouth_DimmerEyes.png` — Bright side profile + darkened 3/4 close-up confirming upper & lower teeth are **genuinely shut and interlocked** at `JawOpenDeg = 0°` (`JWE2JawClosedOffsetDeg = +32°`) AND eyes are **50% dimmer (`6.8`)** with a razor-sharp black vertical slit pupil.
2. `97_M25_JWE2_VocalWideOpen_45_55.png` — DinoGym `ApplyPreviewVocalOpenPose(48.0)` confirming wide balanced `45%` upper / `55%` lower jaw opening from the closed baseline with crisp slit-pupil glowing eye.
3. `98_M25_CrispRollbackClaws_And_IntactS1Window.png` — Side-by-side confirming rolled-back smaller crisp pre-M24 claw marks & rich blood pools (`44` claws, zero stretched/pixelated decals) alongside the intact `S1_NorthHall (08)` West window wall and flat floor.
