# Milestone 7 Checkpoint Report — Real Indoraptor PBR Skin, Lifelike 34-Bone Motion, Active Random Patrol, Layered Predator Audio & Player Jump

**Project:** *Primal Silence* (Unreal Engine 5.9, macOS arm64 / Metal RHI)  
**Branch:** `main`  
**Build Status:** `PrimalSilenceEditor` Mac Development — **Succeeded (0 errors, 0 project warnings, 11.70s)**  
**Map Load Verification:** `Content/Maps/L_SectorB_Greybox.umap` — **0 MapCheck errors, 0 MapCheck warnings, 0 `CachedLightingPreExposure` warnings** (`PostProcessVolume=1`, `PSAudioDirector=1`, `PSRaptorCharacter=1`, `CeilingMeshVisible=1`)  
**Storage Budget:** `Content/` = **25 MB** (`Content/Audio/` = 4.2 MB, `Content/Characters/Indoraptor/` = 21 MB, `Content/Maps/` = 292 KB) | `/Volumes/SSD-250GB` = **94 GiB available (60% used)**

---

## 1. Real Indoraptor PBR Skin & 2K Voronoi Reptilian Scale Baker (`Scripts/import_indoraptor.py`)

- **Root Cause Fixed:** Removed the `0.22` dark color crush and fake procedural Simplex bump from the previous material, preserving the true `indoraptor_jwe_texture_0` diffuse (dark reptilian hide, armored dorsal spine plates, dorsal quills, and golden-yellow flank stripes).
- **Self-Contained 2K PBR Map Baker (`clang -O3` + pure-Python PNG codec):**
  - `Content/Characters/Indoraptor/T_Indoraptor_Normal.uasset` (12 MB, 2048×2048, `TC_NORMALMAP`, `sRGB=False`): 2-layer domain-warped Voronoi cellular reptilian scales (`150×180` primary domed scales + `340×360` pebbly micro-scales + subtle leathery skin-fold wrinkles, anti-aliased `sigma=0.65px`) blended with multi-scale Scharr macro gradients (dorsal spine plates, osteoderms, muscle creases).
  - `Content/Characters/Indoraptor/T_Indoraptor_Roughness.uasset` (5.0 MB, 2048×2048, `TC_DEFAULT`, `sRGB=False`):
    - `R`: Scale-crown vs crevice roughness (`0.420` crowns → `0.840` matte crevices, mean `0.555`).
    - `G`: Scale-crevice micro-AO (`0.68` grooves → `1.00` crowns, mean `0.897`).
- **New Skeletal PBR Material (`M_Indoraptor_Body_PBR.uasset`):**
  - `used_with_skeletal_mesh = True`, `two_sided = True`, 0 Metal shader errors.
  - `BaseColor = Power(indoraptor_jwe_texture_0, 1.15) * 0.98 * T_Indoraptor_Roughness.G`.
  - `Normal = Normalize(T_Indoraptor_Normal.RGB * (1.9, 1.9, 1.0))`.
  - `Roughness = T_Indoraptor_Roughness.R`, `Specular = 0.38`, `Metallic = 0.02`.
  - Assigned to `/Game/Characters/Indoraptor/indoraptor_jwe/SkeletalMeshes/Object_178` (`M_Indoraptor_Eyes` preserved on `Object_180`).

---

## 2. Lifelike 34-Bone Whole-Body Indoraptor Animation, Pounce Lunge & Player Jump (`PSRaptorCharacter`, `PSPlayerCharacter`)

### Grounded Weight & 34-Bone Kinematics (`PSRaptorCharacter.h/.cpp`)
- **Vertical Pelvis Bounce & Hip Shift:** Phase-locked vertical pelvis bounce (`-sin(2 * GaitCycle + 0.5)`) dipping on foot plant and rising on push-off, paired with lateral hip shift and `pelvis_01` roll over the planted stance leg.
- **Articulated Leg Lift & Grounded Stance:** Full `thigh` / `knee` / `horselink` / `ankle` kinematics keep planted feet grounded on concrete while lifting the swinging leg and sickle claw cleanly through the stride arc.
- **State-Driven Body Language:**
  - `Patrol`: Organic smooth wandering head/neck scan, elevated fluid 9-bone counterbalance tail, occasional low stalking crouch and upright bipedal scan/sniff postures, subtle restless forearm motion.
  - `Investigate` / `SuspiciousLockOn`: Distinct `22–30°` curious head tilt, forward neck crane, and slightly parted jaw.
  - `Chase`: Dynamic body banking into turns computed from smoothed Actor yaw angular velocity, extended counterbalance tail, aggressive stride, and active reaching/swiping/clawing forearms (`shoulder-2`, `elbow`, `wrist`).
- **Predatory Pounce Lunge:** Exposed `TriggerPounceLunge(const FVector& TargetLocation)` (`5.0s` cooldown, `!IsFalling()`, `LaunchCharacter(Dir * 680 + Up * 340, true, true)`) with airborne limb-extension/reaching-claws pose and `Landed()` heavy claw landing thud.
- **Foot-Plant Event Hook & Predator Audio Wiring:** Exact `GaitCycleTime` `0.0`/`PI` phase crossings fire 3D `SFX_Raptor_ClawStep_Walk` / `SFX_Raptor_ClawStep_Run`; `SFX_Raptor_Breath_Close` loops within `1000 cm` (hysteresis fade-out past `1200 cm`); random `5–11s` `SFX_Raptor_AmbientHiss` / `SFX_Raptor_SearchSnarl` during Patrol/Investigate/Search; `SFX_Raptor_CuriousClick` on `SuspiciousLockOn`; randomized `SFX_Raptor_ChaseRoar_A`/`B` on `Chase` entry.

### Player Jump (`PSPlayerCharacter.h/.cpp`)
- Bound `EKeys::SpaceBar` (`JumpAction`) in `PlayerMappingContext` & `SetupPlayerInputComponent`.
- `HandleJumpStart()` blocks jump while crouched or when an upward `+185 cm` line trace detects a low crawlspace ceiling; `HandleJumpStop()` calls `StopJumping()`.
- Tuned `JumpZVelocity = 420.0f` (`AirControl = 0.25f`).
- Overrode `Landed()` to report a medium-radius noise event (`ReportNoiseEvent(PSNoiseTags::Footstep, 0.72f, 1800.0f)`) and play `SFX_Footstep_Sprint` at `0.85f` volume so reckless jumping draws predator attention.

---

## 3. Immediate Active Random Patrol, Safe Random Spawn & `+2.6 EV` Brightness Lift (`PSRaptorAIController`, `PSSectorBLayoutActor`, `PSPlayerController`)

- **Random Safe Spawn (`RelocateToRandomSafeSpawn`):** On `OnPossess` (with delayed fallback if waypoints spawn after possess), selects a random waypoint in Zones 2–4 (never Zone 1/Airlock, `>= 2500 cm` from `APlayerStart`), resolves exact floor Z via downward line trace + `CapsuleHalfHeight + 2 cm`, and relocates the Indoraptor cleanly.
- **Immediate Active Patrol (`TickPatrol`):** Added `0.25s` NavMesh-ready retry check whenever `GetMoveStatus() == EPathFollowingStatus::Idle` (and not intentionally pausing) so frame-0 NavMesh build delays never stall patrol.
- **Organic Non-Repeating Patrol & Chase Pounce:** Weighted-random waypoint selection across Zones 2–4 (`RecentWaypointIndices` avoids last 3 visited, favors `~2200 cm` cross-zone transitions), `1.5–4.0s` pause-and-look-around stops on ~40% of waypoints (`SetTargetHeadScanYaw` / `SetTargetHeadTilt`), varied patrol speeds (`260–410 cm/s`) with occasional inquisitive trot bursts, and opportunistic `TriggerPounceLunge` during `Chase` at `350–650 cm` with clear LOS and no blocking slam door.
- **Brightness Lift (`+2.6 EV` Default):**
  - `PSSectorBLayoutActor.cpp`: Bumped `PostProcessVolume` `AutoExposureBias` from `2.2f` to **`2.6f`**.
  - `PSPlayerController.cpp`: Updated `F5` brightness presets to **`+2.6 EV` (Default — Readable Horror)**, **`+3.6 EV` (Bright Inspection)**, and **`+1.5 EV` (Deep Horror)**.

---

## 4. Layered Organic Dinosaur Audio Suite (`Core/PSAudioHelper.h`, `Scripts/generate_horror_audio.py`, `Content/Audio/`)

Synthesized 8 new 44.1 kHz mono organic predator SoundWaves + refreshed `SFX_Raptor_FlinchRecoil` and `SFX_Raptor_CaptureJumpScare` using layered glottal pulse-train (`55–130 Hz`), multi-formant (`240/620/1450 Hz`), `20–32 Hz` glottal rattle, and concrete keratin claw impulse/scrape DSP (zero pure sine/FM sirens). Total `Content/Audio/` footprint: **4.2 MB** (31 SoundWaves + `SA_PS_Spatial3D`).

| Asset | Duration | Size | Looping | Role |
|---|---:|---:|:---:|---|
| `SFX_Raptor_ClawStep_Walk.uasset` | 0.22s | 18 KB | No | Crisp keratin claw-click + damp pad thud on patrol/search |
| `SFX_Raptor_ClawStep_Run.uasset` | 0.28s | 31 KB | No | Heavy concrete foot-thud + gritty claw scrape on chase |
| `SFX_Raptor_Breath_Close.uasset` | 3.20s | 214 KB | **Yes** | Wet raspy rhythmic close-range stalking breath (`< 10m`) |
| `SFX_Raptor_AmbientHiss.uasset` | 1.30s | 112 KB | No | Breathy searching hiss + predatory throat clicks |
| `SFX_Raptor_SearchSnarl.uasset` | 1.50s | 120 KB | No | Low guttural searching huff-snarl (`80–260 Hz`) |
| `SFX_Raptor_CuriousClick.uasset` | 0.90s | 55 KB | No | Reptilian throat clicks & inquisitive chuff (`SuspiciousLockOn`) |
| `SFX_Raptor_ChaseRoar_A.uasset` | 1.60s | 142 KB | No | Deep sub-bass + multi-formant glottal-rattle chase roar A |
| `SFX_Raptor_ChaseRoar_B.uasset` | 1.50s | 134 KB | No | Distinct chase roar variant B with ragged exhale tail |
| `SFX_Raptor_FlinchRecoil.uasset` | 1.10s | 94 KB | No | Refreshed flare-recoil organic screech/snarl |
| `SFX_Raptor_CaptureJumpScare.uasset` | 1.60s | 146 KB | No | Refreshed multi-formant capture kill-roar |

---

## 5. Visual Inspection Verification (`docs/screenshots/*.png`, 1600×900 RGB PNGs)

All 8 views were re-captured cleanly via `Scripts/capture_inspection_views.py` at `+2.6 EV` for zone views (map NOT saved during capture):
- **`06_Raptor_Closeup.png`**: Confirmed true Indoraptor coloration — armored dorsal spine plates, dorsal quills, golden-yellow flank stripes, dark organic mouth with zero mouth light, and glowing amber slit eyes. After initial inspection caught smooth specular highlights on the shoulder/arms, `@indoraptor-real-skin` upgraded the 2K baker to dual-layer domain-warped Voronoi scales + crevice micro-AO (`Specular=0.38`, `Roughness 0.42–0.84`).
- **`08_Indoraptor_MidStride.png`**: Confirmed grounded planted right foot with sickle claw resting flush on the wet concrete, high lifted swinging left knee/claws, active reaching/swiping forearms & claws, extended counterbalance tail, and open roaring jaw.
- **`02_Zone1_Airlock.png` & `03_Zone2_SpecimenHub.png`**: Confirmed crisp `+2.6 EV` readability across airlock shutter, floor hazard stripes, neutral smoked observation glass, wet concrete reflections, and cryo-specimen tubes.
- **`01_Map_TopDown.png`, `04_Zone3_Genetics_Breakers.png`, `05_Zone4_Extraction.png`, `07_Fixture_Glass_Detail.png`**: All verified clean with 0 lighting or geometry regressions.
