# Checkpoint 17 Report — Milestone 17: Player Tools/Flare VFX, Indoraptor Scale/Grounding/AI Overhaul & Sci-Fi Facility Horror Polish

**Date:** 2026-12-27  
**Engine / Target:** Unreal Engine 5.9 (`PrimalSilenceEditor Mac Development`)  
**Workspace:** `/Volumes/SSD-250GB/Primal-Silence`  
**SSD Free Space (`/Volumes/SSD-250GB`):** `84 GiB` available (`64%` used of `233 GiB`)

---

## 1. Build Verification

Compiled `PrimalSilenceEditor Mac Development` cleanly via UnrealBuildTool:
- **Result:** `Succeeded` (`15.68s`, 11 actions, Apple Clang 21.1.6 arm64)
- **Errors:** `0`
- **Project Warnings:** `0`

---

## 2. Implemented Milestone 17 Systems

### Track A — Player Tools, Stamina/Peek, Tablet/Card & Flare VFX
- **Stamina, Peek & Jumpscare FOV (`PSPlayerCharacter.h/.cpp`):**
  - Upgraded stamina (`MaxStamina = 150.f`, `CurrentStamina = 150.f`, `StaminaDrainRate = 16.f`, `StaminaRegenRate = 20.f`).
  - Enhanced `Q`/`E` leaning (`42 -> 58 cm` lateral offset with `18 cm` anti-clip sphere sweep; `12 -> 15 deg` roll).
  - Locked `JumpScareCameraFOV = 62.f` directly onto `Raptor->GetHeadAudioLocation()`.
- **Sci-Fi Tablet Orientation, Zero Glare & Unified 0.22s Tool Animations (`PSSignalTrackerComponent.h/.cpp`, `PSPlayerCharacter.cpp`, `M_PS_TabletScreen.uasset`):**
  - Rotated `BodyMesh` to `FRotator(0, 90, 162)` so hardware bezel labels (`DATA TRANSFER`, `CONFIRM`, `CANCEL`) sit upright and un-mirrored.
  - Rebuilt `M_PS_TabletScreen` as strictly `MSM_Unlit` (`ps_inst = 103`, zero specular reflection glare) with `1 - U` UV flip so live radar text renders 100% upright and un-mirrored.
  - Reduced `ScreenGlowLight` intensity by 70% (`6.6f`, pulse `4.8f + 3.6f`).
  - Unified `0.22s` `-28 cm` raise/lower equip/put-away animations (Lower-A-then-Raise-B, zero opacity fade) across Flare `[1]`, Tablet `[2]`, and Access Card `[3]`.
- **Upright Portrait Access Card (`PSPlayerCharacter.cpp`):**
  - Rotated `HeldAccessCardMesh` to `FRotator(0, 108, 76)` so the metal badge clip sits at the top and the card reads upright portrait (`UMBRELLA CORPORATION / RESEARCH`).
- **Real Sparking Fire Plume, Expanding Dense Smoke & Permanent Spent Flares (`PSFlareActor.h/.cpp`, `PSPlayerCharacter.cpp`, `Scripts/build_flare_fire_smoke_m17.py`):**
  - Generated `T_PS_FlareFire_Plume` (`512x512`) and `T_PS_FlareSpark_Alpha` (`256x256`); compiled & DDC-warmed `M_PS_FlareFlame` (`ps_inst = 187`) and `M_PS_FlareSpark` (`ps_inst = 150`).
  - Replaced radial flame balls on held and thrown flares with dual upright jagged flickering fire plumes + 14 arcing gravity-driven red/orange sparks.
  - Upgraded smoke to a `500 cm` dense cloud (`0–10s`, `opacity ~0.52`, 26 puffs thrown / 12 held) expanding `+100 cm/s` (`10–60s`) while thinning toward `0.04`.
  - Removed `SetLifeSpan(5.0f)` so spent flares remain permanently on the floor.
- **Louder Surface Tap Audio & Escalating AI Hearing (`PSPlayerCharacter.cpp`):**
  - Boosted tap volume (`1.05f -> 1.65f`, `+0.12f`/tap) and escalated `SurfaceTap` AI hearing radius (`1000 -> 3500 cm`, `+500 cm`/tap).

### Track B — Indoraptor Scale, Grounding, Footstep Audio, Jumpscare & AI Overhaul
- **30% Size Reduction & Grounding Fix (`PSRaptorCharacter.h/.cpp`):**
  - Scaled `IndoraptorMeshScale` `3.40f -> 2.38f` and `IndoraptorMeshScale3D` `(3.43, 3.86, 3.40) -> (2.40, 2.70, 2.38)`, capsule `Radius = 52.f`, `HalfHeight = 122.f`.
  - Enforced `MOVE_Walking` + BeginPlay floor-snap, hardened `ComputeGroundZ()` to walkable `ECC_WorldStatic` multi-trace (ignoring pawns/non-walkable hits), added `GroundDeltaZ` compensation on `IndoraptorPivot` + `1.0 cm` toe/palm floor planting, and re-tuned `ComputeForwardWallPullback()` for `2.38f` (`230 cm` sweep, `-135 cm` max pullback).
- **Louder Running Footsteps & 1:1 Gait Sync (`PSAudioHelper.cpp`, `PSRaptorCharacter.cpp`):**
  - Boosted running footstep volume to `2.85–3.10f` and walking to `1.85f` (3D `Sphere 350 cm`, `Falloff 4200 cm`, `Logarithmic`), strictly synchronized to `OnFootPlant()` half-cycle `GaitCycleTime` stance transitions.
- **Bulletproof Face-to-Face Jumpscare Capture (`PSRaptorCharacter.cpp`):**
  - `CaptureRadius = 235.f`; disables capsule collision between Raptor & Player, zeroes velocity/acceleration on both, snaps Raptor `180 cm` horizontally in front of Player along a wall-checked floor-traced vector (`GroundZ + CapsuleHalfHeight`), locks yaw 100% toward Player with `CurrentWallPullbackX = 0.f`, and drives wide `52°` jaw + upward skull lift lunge (`0–0.45s`) into snap-bite (`0.45–0.65s`).
- **Overhauled AI & 70% Flare Distraction (`PSRaptorAIController.h/.cpp`):**
  - Fair chase escape -> `20–30s` Search -> `50%` distant leave (`>= 2500 cm`) / `50%` bend-down camp (`550–1100 cm`, `20–30s`, Disappointed Head Shake then leave).
  - Unseen Patrol Spot (`!IsPlayerLookingAtRaptor(65°)`) silent bend-down ambush (`450–900 cm`) and Nearby Hiding Ambush (`<= 500 cm`, `20%` instant attack on sound else `20–30s` silent camp).
  - Thrown flare distraction (`1400 cm` radius or `FlareDrop`/`FlareActive` noise) rolls `70%` Curious `SuspiciousLockOn` inspection (`5–10s`, ignoring player; `30%` fail adds to `IgnoredFlares`). Raised `HearingMaxRange` & `SurfaceTapHearingRange` to `4000.f`.

### Track C — Horror Decals, Distant Access Card Spawn, Flickering Lights & Dino Gym Rear Wall
- **Dino Gym Rear Wall Clearance (`Scripts/fix_gym_rear_wall.py`, `L_DinoGym_Showcase.umap`):**
  - Shifted `PS_DinoGym_Builder` Scale Reference Wall ISM assembly `+450 cm` in `+X` (`X = 305 -> 755 cm`), giving `153.0 cm` tail clearance (`0` clipping instances) and rebuilt NavMesh.
- **Distant-Only Access Card Spawn (`PSGameMode.h/.cpp`):**
  - Enforced `MinAccessCardDistanceFromDoor = 5500.0f` strictly selecting Season 1 waypoints (`S1_*` / `Y < -2000`, never `S2_*`) with NavMesh projection + post-projection `>= 5500 cm` check.
- **Darker Blood, New `M_PS_BloodTrail` & Abundant Wall Claws (`Scripts/build_blood_trails_m17.py`, `Scripts/build_scifi_combined_map.py`, `Content/Materials/Decals/*`):**
  - Darkened `M_PS_BloodSplatter`/`_B` (`(0.025, 0.001, 0.002)` core, `(0.075, 0.003, 0.003)` rim, wet `Roughness = 0.08`) and created `1024x1024` `M_PS_BloodTrail` (`MD_DeferredDecal`, `DBM_TRANSLUCENT`, `ps_inst = 378`).
  - Scattered **90** horror decals (`50` blood incl. `19` `M_PS_BloodTrail` drag smears + `40` claw marks, `30` wall decals total; all `NoCollision` + `NoNav`).

---

## 3. Read-Only Map & NavMesh Audit (`Scripts/capture_m17_views.py`, ZERO map saves)

| Audit Check | Target | Measured Result | Status |
|---|---|---|---|
| `GameMode` | `PSGameMode` | `PSGameMode` | PASS |
| `RecastNavMesh` Profile | `62 / 300 / 46°` | `62.0 / 300.0 / 46.0°` | PASS |
| NavMesh Path Matrix | `100% VALID` | **`40 / 40 VALID` (`0` failed/partial)** | PASS |
| Old Legacy Props (`Breaker`/`Bulkhead`/`FlareBox`/`HidingSpot`/`PreSpawnedCard`) | `0` | `0` | PASS |
| Virtual Hull Walls (`PS_Hull_*` / `PS_Skirt_*`) | `0` | `0` | PASS |
| Positional Lights Audited (`60 cm` overhead trace) | `0` floating | `99` audited, **`0` floating** | PASS |
| Blocking Light Fixtures | `0` | **`0`** | PASS |
| `FlickeringCeiling` Dynamic Lights | `8–10` | **`9`** (`+2 RotatingBeacon`) | PASS |
| Horror Decals (`45–55` blood + `35–45` claws) | `80+` | **`90`** (`50` blood [`19` trails] + `40` claws, `30` wall) | PASS |
| `PostProcessVolume` `AutoExposureBias` | `+3.1 EV` | **`+3.1 EV`** | PASS |
| `L_DinoGym_Showcase.umap` Rear Wall | Cleared | Shifted `+450 cm` (`153 cm` tail clearance) | PASS |
| `L_SectorB_Greybox.umap` & Source Maps | Untouched | Untouched (excluded from commit) | PASS |

---

## 4. Visual QA Screenshot Verification (`1600×900` 24-bit RGB PNG)

1. **`docs/screenshots/44_Tablet_Upright_NoGlare_And_PortraitCard.png`** — Verified Tablet bezel (`DATA TRANSFER`) and live green radar text (`DIST: 64.2m`, `SIGNAL 75%`, `STG 1/2`) are 100% upright & un-mirrored with zero reflection glare (`MSM_Unlit`), alongside the upright portrait Access Card (`UMBRELLA CORPORATION / RESEARCH`) with metal clip at the top.
2. **`docs/screenshots/45_Flare_RealSparkingFire_And_DenseSmoke.png`** — Verified dual upright jagged flickering fire plumes + 14 arcing red/orange sparks (zero bright red sphere) and dense 500 cm 26-puff wispy smoke cloud.
3. **`docs/screenshots/46_Raptor_30PctSmaller_Grounded_Jumpscare.png`** — Verified `2.38f` (-30%) Indoraptor firmly planted on the gym floor grid with rear wall clearance, paired with face-to-face wide-jaw jumpscare framing (`FOV 62`, zero belly/tail clipping).
4. **`docs/screenshots/47_SciFiMap_WallClaws_BloodTrails_Flicker.png`** — Verified darker oxidized blood pools, long `M_PS_BloodTrail` drag smears, abundant claw marks, and bright `+3.1 EV` sci-fi hallways with 9 flickering ceiling lights.
