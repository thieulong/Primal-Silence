# Primal Silence — Checkpoint 14 Report (Milestone 14)

**Date:** December 26, 2026  
**Engine:** Unreal Engine 5.9 (`PrimalSilenceEditor Mac Development`, Apple Silicon arm64)  
**Build Status:** `0 errors, 0 project warnings` (14.03 s via UBA local executor)  
**Disk Space (`/Volumes/SSD-250GB`):** `147 GiB used / 85 GiB available (64% capacity)`

---

## 1. Executive Summary

Milestone 14 completes the **Indoraptor Gameplay & Polish Overhaul**, **3-Item Player Loadout + Crowbar Tap-Chain Tool + Sci-Fi Hallway Audio**, and **Combined Season 1 + Season 2 Sci-Fi Facility Overhaul** (`L_SciFiFacility_Playable.umap`) with **100% (39/39) VALID non-partial NavMesh pathfinding** across every patrol waypoint, wing, and extraction bulkhead.

---

## 2. Implemented Changes

### Track 1 — Indoraptor Polish & AI Fixes (`PSRaptorCharacter.h/.cpp`, `PSRaptorAIController.h/.cpp`)
- **Silent Chase (Footsteps Only):** Suppressed `PlaySpotVocal`, chase entry shrieks/screech/jaw-roar, `ChaseVocalTimer`, and `BreathAudioComp` rumble loop while entering or in `EPSRaptorState::Chase` (heavy running footsteps + close-range footstep shake only). Preserved Patrol ambient roars, Flare distraction roars, SneakAttack ambush hiss, and lethal Capture scream.
- **Broader Muscular Build:** Added `IndoraptorMeshScale3D = (2.86, 3.22, 2.83)` mapped into `IndoraptorPoseableMesh` local axes (+14% lateral bulk, exact ~3.61 m height; `IndoraptorEyesMesh` inherits via attachment/LeaderPose), preserving vertical/ground IK math (`IndoraptorMeshScale = 2.83f`) and aligning `FootLateralOffset` to `11.2f * IndoraptorMeshScale3D.Y`.
- **3-Phase Charge-Slam:** Replaced in-place hammer slam with a 1.80 s sequence (`0.00–0.45 s` wind-up step-back ~175 cm while coiling low → `0.45–0.85 s` forward charge stopping ≥ 185 cm outside `GlassImpactPoint` with `TriggerGlassSlamImpact()` + distance-scaled camera shake within `1400 cm` → `0.85–1.80 s` ~90 cm recoil + `TriggerDisappointedHeadShake()` → NavMesh `ReroutingAround`).
- **Zero Wall/Glass Clipping:** Upgraded `ComputeForwardWallPullback()` to a 6-trace fan (`0, ±35 cm` shoulder offsets at `Z+110` eye and `Z+65` chest heights, `WorldStatic|WorldDynamic` ignoring pawns/floors) clamped up to `-115 cm`, and raised `GlassApproachPoint` stand-off to `185 cm`.
- **Sci-Fi Map AI Fixes:** Scoped the Sector B `X < Zone1MaxX` ban in `IsWaypointInZone1OrAirlock()` strictly to maps containing `"SectorB"`; updated `IsGlassBarrierHit()` to ignore floors (`ImpactNormal.Z > 0.65f` or `"Floor"` / `"SM_GlassFloor"` names).
- **`PSNoiseTags::SurfaceTap` Handling:** Raised `HearingMaxRange` / `SurfaceTapHearingRange` to `2600 cm` (keeping non-`SurfaceTap` loud noises capped at `2000 cm`), recognized `PSNoiseTags::SurfaceTap` in `HandleHearingStimulus()`, and immediately lure `Patrol`/`Search`/`Investigate` (never interrupting active LOS `Chase`) to `Investigate` the tapped surface (`MaxWalkSpeed = 340` when `Strength >= 0.75f`, else `260`).

### Track 2 — 3-Item Player Loadout, Crowbar Tap Tool & Sci-Fi Hallway Audio (`PSTypes.h`, `PSAudioHelper.h/.cpp`, `PSPlayerCharacter.h/.cpp`, `PSPlayerController.h/.cpp`, `PSDebugHUD.h/.cpp`)
- **3-Item Loadout:** Default starting `FlareCount = 3` (matching `MaxFlares = 3`), Signal Compass, and first-person Crowbar tap tool.
- **Crowbar Surface Tap (`T`):** Added `PSNoiseTags::SurfaceTap`, Enhanced Input `IA_PSTapSurface` bound to `T` → `APSPlayerCharacter::HandleTapSurface()`, and procedural metallic Crowbar (`CrowbarPivot` + shaft/hook/claw using `M_PS_RustedMetal`, hidden idle, ~0.32 s strike swing + micro camera bump).
- **Escalating Tap-Chain:** `180 cm` `ECC_Visibility` trace plays `UPSAudioHelper::PlaySurfaceTapClang()` (`Lab_Shutter_LatchStart` → `Lab_Metal_Door` fallback, `1.22–1.34x` pitch, `0.65–1.0` volume), increments `TapChainCount` (4.5 s reset), emits `UAISense_Hearing::ReportNoiseEvent` + `RecordNoiseDebugPing` with dynamic radius `min(2600, 1000 + (N-1)*200)` cm and loudness `clamp(0.45 + (N-1)*0.15, 0.45, 1.0)`, and displays `TAP x<N> - <Meters>m` (2.0 s) via `APSDebugHUD::DrawCrosshairAndPrompt()` even with `[Tab]` debug overlay off.
- **Hallway Footsteps on Sci-Fi Map:** Verified `Content/Audio/Player/Player_Footstep_Hall_01..03.uasset` and updated `IsInWideHallZone()` + `PlaySurfaceAwareFootstep()` to use hallway footsteps for walk & sprint on `SciFiFacility` maps while keeping Sector B audio untouched.

### Track 3 — Sci-Fi Facility Overhaul (`Scripts/build_scifi_combined_map.py`, `Content/Maps/L_SciFiFacility_Playable.umap`)
- **Fixture-Anchored Lighting (+2.4 EV Testing Exposure):** Stripped all 147 unanchored source lights/atmosphere actors, scanned 272 physical light fixtures, and placed **123 fixture-anchored lights** (`106` overhead, `4` dressed bridge fixtures, `13` accents, **0 floating lights**, max offset `12.0 cm`). Configured `PS_Horror_PostProcessVolume` (`AEM_Histogram`, `MinBrightness = MaxBrightness = 0.35`, `AutoExposureBias = 2.4`) and `PS_Horror_HeightFog` (`FogDensity = 0.008`).
- **Wall/Window & Under-Map Seals:** Sealed **12** exterior window bays and bridge transition seams with `BlockAll` invisible blocking slabs flush to frames, plus a broad under-map safety catch floor (`top Z = -350 cm`).
- **NavMesh Synchronous Build & Corridor Unpinching:** Disabled UE5's editor `AsyncLoadLock` (`wait_for_async_loading_before_building_navigation_automatically = False`) during headless generation, performed clean save/reload registration of `RecastNavMesh-Default` (`AgentRadius=62.0, AgentHeight=300.0, AgentMaxStepHeight=45.0, AgentMaxSlope=46.0, RuntimeGeneration=Dynamic`), cleared nav-blocking on corridor pinch props in `S2_EngApproach` and `SM_IcePlane`, and placed `WP_17_S2_EngBayEast` & `PS_Breaker_03_S2EngBay` cleanly inside the open Engineering Bay (`X=4500`, clear of the `X=4738` wall).

---

## 3. 100% NavMesh Verification Matrix (`L_SciFiFacility_Playable.umap`)

- **MapCheck:** `0 Error(s)` (26 pre-existing third-party source pack collision-info warnings on decorative glass/landscape meshes)
- **`CachedLightingPreExposure` Warnings:** `0` (`r.EyeAdaptation.CachedLightingPreExposure:1`)
- **RecastNavMesh Config:** `AgentRadius = 62.0`, `AgentHeight = 300.0`, `AgentMaxSlope = 46.0`, `RuntimeGeneration = Dynamic`
- **Matrix Result:** **39 / 39 VALID (100.0%, zero partial paths)**

| Target / Waypoint | From `PlayerStart` (`2390, -10400, 102`) | From `PS_Indoraptor` (`3914, 4250, 85`) |
| :--- | :--- | :--- |
| `WP_00_S1_SouthEntry` | VALID (`178.0 cm`) | VALID (`16248.0 cm`) |
| `WP_01_S1_SouthHall` | VALID (`1838.5 cm`) | VALID (`14552.4 cm`) |
| `WP_02_S1_LowerJunction` | VALID (`3626.6 cm`) | VALID (`12928.1 cm`) |
| `WP_03_S1_WestCorridor` | VALID (`4885.1 cm`) | VALID (`12181.1 cm`) |
| `WP_04_S1_WestLab` | VALID (`6231.0 cm`) | VALID (`13519.5 cm`) |
| `WP_05_S1_EastCorridor` | VALID (`6787.4 cm`) | VALID (`12048.8 cm`) |
| `WP_06_S1_EastLab` | VALID (`8117.8 cm`) | VALID (`13379.2 cm`) |
| `WP_07_S1_CentralHub` | VALID (`5730.7 cm`) | VALID (`10780.2 cm`) |
| `WP_08_S1_NorthHall` | VALID (`7186.4 cm`) | VALID (`9195.8 cm`) |
| `WP_09_Bridge_Transit` | VALID (`8536.9 cm`) | VALID (`7838.5 cm`) |
| `WP_10_S2_SouthEntry` | VALID (`9356.2 cm`) | VALID (`7018.6 cm`) |
| `WP_11_S2_GlassCorridor` | VALID (`10215.9 cm`) | VALID (`6158.8 cm`) |
| `WP_12_S2_CornerJunction` | VALID (`10934.0 cm`) | VALID (`5568.8 cm`) |
| `WP_13_S2_CrossHall` | VALID (`11622.1 cm`) | VALID (`4751.9 cm`) |
| `WP_14_S2_EngJunction` | VALID (`12381.8 cm`) | VALID (`4113.7 cm`) |
| `WP_15_S2_EngApproach` | VALID (`13740.4 cm`) | VALID (`2633.7 cm`) |
| `WP_16_S2_EngBayCore` | VALID (`16907.0 cm`) | VALID (`210.7 cm`) |
| `WP_17_S2_EngBayEast` | VALID (`16627.1 cm`) | VALID (`764.6 cm`) |
| `ExtractionBulkhead (S2NorthExit)` | VALID (`18146.8 cm`) | VALID (`1772.9 cm`) |
| `Indoraptor (Full Cross-Wing)` | VALID (`16373.9 cm`) | — |

---

## 4. Visual QA & Screenshots (`1600×900` Opaque RGB PNGs)

All 4 screenshots were captured via `Scripts/capture_m14_views.py` without saving any `.umap` file and visually inspected:

1. **`docs/screenshots/22_SciFiMap_TopDown_Blueprint.png`** — Orthographic top-down architectural blueprint of `L_SciFiFacility_Playable` (ceilings hidden in memory only) annotated with Season 1 / Bridge / Season 2 wing brackets, `PlayerStart` (green), `Indoraptor Spawn` (red), 8 candidate ID Card spawn rooms (`S1_WestLab`, `S1_WestCorridor`, `S1_EastLab`, `S1_CentralHub`, `S1_NorthHall`, `S2_GlassCorridor`, `S2_EngJunction`, `S2_EngBayEast`), furthest-point `Extraction Door` (cyan), and all 18 verified patrol waypoints. Zero label overlap.
2. **`docs/screenshots/23_SciFiMap_FixtureLighting_S1.png`** — Season 1 Central Hub / North Hall at locked `+2.4 EV` (`Min/MaxBrightness = 0.35`), confirming real fixture-anchored lighting, clean sightlines down to the bridge, zero floating lights, and zero blown-out white clipping.
3. **`docs/screenshots/24_SciFiMap_FixtureLighting_S2.png`** — Side-by-side view of the dressed Connecting Bridge (sealed walls, modular floor panels, overhead fixture lighting) and Season 2 Engineering Bay (clean `+2.4 EV` fixture lighting with the Indoraptor in the bay).
4. **`docs/screenshots/25_Raptor_Muscular_And_NoClip.png`** — Side-by-side `L_DinoGym_Showcase` capture verifying the Indoraptor's broader muscular build (`X=2.86, Y=3.22, Z=2.83`), flush quadruped palm-to-floor grounding, and biped wall-clearance stand-off with zero snout/shoulder clipping.

---

## 5. Preservation & Caveats

- **Untouched Maps:** `L_SectorB_Greybox.umap`, `L_DinoGym_Showcase.umap`, and third-party Season 1/2 source maps (`Map1.umap`, `Example_Dynamic.umap`) were never modified or saved by Milestone 14 scripts and are excluded from the Milestone 14 commit.
- **Annotation Renderer:** Because Pillow (`PIL`) is not installed in UE 5.9's bundled Python 3.13 or system Python, `Scripts/capture_m14_views.py` uses macOS native CoreGraphics/AppKit via `swift` to render anti-aliased Helvetica Neue blueprint labels and side-by-side composites cleanly into opaque 24-bit RGB PNGs.
