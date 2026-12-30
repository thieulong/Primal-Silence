# Checkpoint 23 Report — Level 1 Final Lock & Map 2 Prep

**Milestone:** 23 (Level 1 Final Lock & Map 2 Prep)  
**Engine:** Unreal Engine 5.9 (macOS Apple Silicon, `PrimalSilenceEditor Mac Development`)  
**Build Status:** `Result: Succeeded` — **0 errors** (20.48s UBA compile)  
**NavMesh Verification (`/Game/Maps/ResearchFacility`):** **`40/40 VALID (100.0%)`** (`AgentRadius=62`, `AgentHeight=300`, `AgentMaxSlope=46`)  
**Interior Intrusion Audits:** **`interior_tree_violations = 0`**, **`interior_bbox_violations = 0`** (`canopy_clearance_cm = 920.0`, `79` exterior overlaps rejected at spawn)  
**Map Build Engine Warnings:** `TEXTURE STREAMING POOL OVER = 0`, `[VSM] Non-Nanite Marking Job Queue overflow = 0`, `Lumen surface cache atlas oversubscribed = 0`  
**Maps Active:** `/Game/Maps/ResearchFacility` (Level 1 locked) & `/Game/Maps/DinoGym` (expanded `50m × 50m × 16m` for Map 2); `TestBed.umap` and `L_SectorB_Greybox.umap` permanently removed.  
**Git Policy:** Local `git commit` ONLY (**no `git push`**). `Content/KiteDemo/` remains excluded in `.gitignore`. Original Season 1 (`Map1.umap`) and Season 2 (`ModSci_Engineer/Maps/*`) source maps untouched.

---

## 1. Lane 1 — Natural Slit-Pupil Glowing Yellow Eyes, Natural Sound-Synced Mouth, Stable Running Animation, Wall-Clip Prevention, Exact Footstep Sync & Reduced Rumble

- **Natural Glowing Yellow Predator Eyes (`Scripts/build_jwe2_eye_emissive.py`, `/Game/Characters/Raptor/JWE2/M_Indoraptor_JWE2_PBR_V2`, `T_Indoraptor_JWE2_EyeEmissive`):**
  - Extracted the exact 242 JWE2 eye vertices (`412` tris weighted to `def_eye_joint.L_079`/`R_086`) and baked `/Game/Characters/Raptor/JWE2/T_Indoraptor_JWE2_EyeEmissive` (`6865` glowing iris px vs. `6906` dark vertical slit pupil/rim px; body strictly `0.0`).
  - Wired `MP_EMISSIVE_COLOR = T_Indoraptor_JWE2_EyeEmissive.R * EyeGlowColor(1.0, 0.78, 0.04) * EyeEmissiveStrength(26.0 / 30.0 in Chase)` directly into `M_Indoraptor_JWE2_PBR_V2` on the sculpted JWE2 eyeballs so the eyes pierce dark corridors naturally with a jet-black vertical slit pupil.
- **Natural Mouth Behavior (`PSRaptorCharacter.h/.cpp`):**
  - Kept resting and silent Chase-run mouth mostly closed / slightly parted (`1.5°–4.5°`) with an organic brief `2.0–3.0s` snarl (`18°–26°`) every `9.0–16.0s`.
  - Added `UFUNCTION(BlueprintCallable) void TriggerVocalMouthOpen(float TargetDeg, float DurationSec)` synced to every vocal trigger (`Raptor_Screech` `44°/1.35s`, `Raptor_Hiss` `48°/1.45s`, `Raptor_Scream` `50°/1.85s`, `Raptor_Call` `42°/1.35s`) using the balanced 45% upper / 55% lower jaw split.
  - Updated `ApplyPreviewChaseRunPose()` (`~3°` closed mouth) and exposed `ApplyPreviewVocalOpenPose(float JawDeg = 48.0f)`.
- **Physics-Grounded Stable Running Animation (`PSRaptorCharacter.cpp`):**
  - Reduced sprint lean to very subtle (`StrideRollAmp = 1.4°`, `MaxBankDeg = 2.5°`, `BankScale = 0.014`, roll clamp `±2.8°`), damped `PelvisRoll`/`SpineStepRoll` by `75%` (`RunRollDamp = 0.25`), smoothed `PelvisBounceZ` (`-6.5 cm` max sinusoidal compression), and 100% counter-stabilized head roll during Chase.
- **Zero Head-Through-Wall Clipping, Exact Footstep Sync & Reduced Rumble (`PSRaptorCharacter.cpp`):**
  - Strengthened `ComputeForwardWallPullback()` (`SweepDistance = 260`, `MaxPullbackCm = 175`) + added live `95 cm` forward sphere sweep from `def_c_head_joint_071`.
  - Triggered `OnFootPlant()` directly on the exact 2-bone Foot IK `bPlanted && !bPrevPlanted` transition (`MinAllowedToeZ = GroundZ + 0.5 cm`).
  - Lengthened `AmbientVocalTimer` to `11.0–18.0s`, lowered `Raptor_Rumble` patrol weight to `15%`, and tightened proximity rumble loop (`650 cm`, volume `0.22–0.50`).

---

## 2. Lane 2 — Anti-Through-Wall Rush Fix, Slower Moodier Flickering Lights & Reduced `Raptor_Rumble` Frequency

- **Fixed `< 10m` Unseen/Unheard Through-Wall Rush Bug (`PSRaptorAIController.cpp`):**
  - Added `HasUnobstructedOrShortNavPath()` (unobstructed `ECC_Visibility` eye-to-eye LOS OR walkable `UNavigationSystemV1::GetPathLength <= 1100 cm`) to both `BehindMovementCheckTimer` and `NearbyHidingAmbush` (`Tick` & `HandleHearingStimulus`).
  - Blocked any direct `Chase` transition without live `bCurrentlySeesPlayer` LOS, preventing magical through-wall detection or rushes.
- **Slower, Moodier Flickering Lights (`PSDynamicLightActor.cpp`):**
  - Re-tuned all 3 flicker patterns (`FailingBallastStutter`, `BrownoutSputter`, `DyingTubeStruggle`) to hold steady ON for **`4.5–9.0s`** and dark OFF blackouts for **`2.5–6.0s`**, with slow electrical sputter transitions (`0.18–0.42s`).
- **Reduced `Raptor_Rumble` Frequency (`PSAudioHelper.cpp`):**
  - Weighted `PlayRandomRaptorPatrolVocal()` ~80% `Raptor_Soft_Growl` / ~20% `Raptor_Rumble` (never consecutive) and distant `PlayRaptorSpotVocal()` 75% `Raptor_Soft_Growl` / 25% `Raptor_Rumble`, while preserving strict 2-legged `Raptor_Call` gating.

---

## 3. Lane 3 — Thicker White-Grey Steam Spikes, Flat `S1_NorthHall (08)` Floor, Clean Window Exterior, Test-Bed Removal & Expanded `50m × 50m × 16m` DinoGym

- **Thicker Industrial White-Grey Steam Spikes (`PSSteamVent.cpp`, `M_PS_SteamPuff`):**
  - Shifted steam tint to realistic industrial white-grey `(0.66, 0.70, 0.74)` and raised density `+50%` (`22` puffs with `6` dense obscuring core puffs, `PeakOpacity = 0.94`, `JetLengthCm = 340`, `JetSpreadCm = 185`, scale `1.25 -> 4.35`) keeping the exact `8–18s` burst cadence across all 8 tunnel vents.
- **Fixed Floor Bump in `S1_NorthHall (08)` (`Scripts/build_scifi_combined_map.py`):**
  - Forced `NoCollision + NoNav` on decorative floor strips/sills/cables/lips in `X=[2050..2750], Y=[-4000..-2650]` and on `PS_Bulkhead_*_Sill` trims; extended flush walkable collision bridge `S1_NavFloor_NorthHall` across `Y=[-4460..-2500]` (`top Z=10.15 cm`, hidden in game).
- **Window Exterior Cleanup (`Scripts/build_scifi_combined_map.py`):**
  - Expanded S1 NorthHall West exterior cleanup and added 8 tall 360°-closed `SM_MountainRock_Closed` & `SM_LargePlainsBoulder002` formations across the far-left horizon (`total_forest_actors = 422`: `273` trees, `59` rocks/boulders, `90` foliage; `0` interior/wall-clipping violations).
- **Removed Test-Bed Mode & Expanded DinoGym for Map 2 (`PSDinoGymBuilder.h/.cpp`, `Scripts/build_dinogym_map.py`, `Content/Maps/DinoGym.umap`):**
  - Deleted `Content/Maps/TestBed.umap` and `Content/Maps/L_SectorB_Greybox.umap` (only `ResearchFacility` and `DinoGym` remain).
  - Rebuilt `Content/Maps/DinoGym.umap` at **`50m × 50m × 16m`** (`5000×5000×1600 cm`) with a `10m` tall scale reference wall, `8m×8m` showcase pad, and 360° bright studio lighting (`AutoExposureBias = +3.6 EV`) ready for Map 2's larger dinosaur.

---

## 4. Phase 4 Visual QA Screenshots (`Saved/Screenshots/Milestone23/`)

All 6 `1600×900` 24-bit opaque PNGs captured read-only (`Scripts/capture_m23_views.py`, zero `.umap` saved) and visually verified:
1. `85_M23_JWE2_GlowingYellowEyes_DarkCorridor.png` — Dark-environment close-up proving the JWE2 Indoraptor's sculpted eyes shine piercingly golden-yellow with a razor-sharp black vertical slit pupil in the dark.
2. `86_M23_MouthClosedRun_And_VocalOpen.png` — Side-by-side DinoGym split: stable closed-mouth Chase run (`~3°`, subtle `1.4°` lean) vs. fierce sound-synced `48°` balanced wide-open vocal mouth (`Hiss`/`Scream`), both with glowing yellow slit-pupil eyes.
3. `87_M23_Tunnel_ThickWhiteGreySteamSpike.png` — Tunnel 09–12 with 8 `APSSteamVent` nozzles (`22` dense white-grey puffs initialized) and rich organic blood piles/pools.
4. `88_M23_S1_NorthHall08_FlatFloor_NoBump.png` — `S1_NorthHall (08)` tunnel exit transition spanned by continuous flush collision bridge `S1_NavFloor_NorthHall` (`Y=[-4460..-2500]`).
5. `89_M23_WindowExterior_NoBlackSlab_SealedHorizon.png` — Observation window exterior with dense sunset forest, 360°-closed boulders, and zero wall-clipping trees (`interior_bbox_violations = 0`).
6. `90_M23_Expanded_DinoGym_Arena.png` — Expanded `50m × 50m × 16m` DinoGym arena with `10m` scale wall, `8m×8m` showcase pad, and glowing-eyed JWE2 Indoraptor ready for Map 2.
