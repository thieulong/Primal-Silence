# Milestone 15.1 Checkpoint Report — Clean Sci-Fi Facility, True Ceiling-Only Lighting & Instant-Chase Indoraptor AI

**Date:** 2026-12-27  
**Branch:** `main`  
**Map:** `/Game/Maps/L_SciFiFacility_Playable`  
**Engine:** Unreal Engine 5.9 (`PrimalSilenceEditor Mac Development`)

---

## 1. Summary of Changes

### Track A — Clean Sci-Fi Map & Strict Ceiling-Fixture-Only Lighting (`Scripts/build_scifi_combined_map.py`, `Content/Maps/L_SciFiFacility_Playable.umap`)
- **Zero Mission Props:** Stripped all floating/placed `APSBreakerTerminal` (`0`), `APSExtractionBulkhead` (`0`), `APSFlareBox` (`0`), and `APSHidingSpot` (`0`) actors from `L_SciFiFacility_Playable.umap`. Retained only Season 1 + Season 2 architecture, Connecting Bridge, 14 visible reinforced glass seals (+6 bridge structural collars and `Z=-350` safety catch floor), 10 flush NavMesh floor bridges, `PS_PlayerStart_S1South` `(2390, -10400, 102)`, `PS_Indoraptor_S2EngBay` `(3914, 4250, 85)`, 18 `PS_WP_*` patrol waypoints, and `PS_AudioDirector_Combined`.
- **True Fixture-Only Ceiling Lighting:** Removed hardcoded light coordinates and `SM_CeilingSign` light mounts. Scanned `227` physical light fixtures, skipped `22` without an overhead ceiling/fixture within `60 cm`, and spawned `99` audited positional lights (`88` overhead SpotLights + `4` `Bridge_Ceiling`-traced SpotLights + `5` `FlickeringCeiling` dynamic lights converted from scanned corridor fixtures + `2` `RotatingBeacon` dynamic lights at `S2_AlarmLight2` and `Bridge_Ceiling_2`). All lights/fixtures are `NoCollision` + `NoNav`; horror readability preserved (`AutoExposureBias=3.1`, `FogDensity=0.004`, `SkyLight=0.45`).

### Track B — Instant-Chase & 65 m Long-Range Indoraptor AI (`Source/PrimalSilence/AI/PSRaptorAIController.h/.cpp`)
- **Long-Range Vision (`65 m`):** Raised `SightConfig->SightRadius` & `SightMaxRange` to `6500.f` (`LoseSightRadius = 7200.f`), removed `0.55`/`0.78` dim-corridor penalties in `EvaluateSightDetection()` (full `6500.f` in normal/dim lighting; `0.85f` = `5525.f` only below `DeepShadowIlluminationThreshold`), and upgraded LOS to a 5-point multi-trace (eye-to-eye `115->65`, eye-to-chest `115->35`, torso-to-chest `55->35`, plus `±28 cm` lateral offsets).
- **Instant Chase on Sight:** Simplified `OnPlayerSpotted()` to transition immediately into `EPSRaptorState::Chase` with `bSkipNextChaseTelegraph = true` and `bPendingBentDownCamp = false` at any distance `<= 6500.f` (guarding Ghost Mode & hidden unseen states, and preserving `BeginGlassBarrierTest` when `BlockingGlassActor != nullptr`).
- **Relentless Pursuit & NavMesh Projection:** Added `ChaseUnreachableTimeout = 18.0f` and updated `TickChase()` out-of-LOS branches to sprint to `LastKnownPlayerLocation` until `DistToLastKnown < 160.f` (or `18.0s` unreachable timeout) before transitioning to `Search`. Updated `MoveToLocationSafe()` to project targets via `UNavigationSystemV1::ProjectPointToNavigation(..., FVector(300.f, 300.f, 250.f))` and `MoveToActorSafe()` to fall back to `MoveToLocationSafe()` on `Failed`.

---

## 2. Verification & Audit Matrix

| Verification Gate | Result | Details |
| :--- | :---: | :--- |
| **C++ Build (`PrimalSilenceEditor Mac Development`)** | **PASS** | `0` errors, `0` project warnings (`14.92 s`, Apple Clang 21.1.6) |
| **Zero Mission Props Audit** | **PASS** | `PSBreakerTerminal=0`, `PSExtractionBulkhead=0`, `PSFlareBox=0`, `PSHidingSpot=0` |
| **Strict 60 cm Overhead Light Audit** | **PASS** | `99` positional lights audited (`92` SpotLights + `7` `PSDynamicLightActor`), `0` blocking fixtures, `0` orphan lights without overhead ceiling/fixture within `60 cm` |
| **RecastNavMesh (`62 / 300`, slope `46°`)** | **PASS** | `38 / 38` (`100.0%` VALID, non-partial) across all `18` `PS_WP_*` waypoints from both `PlayerStart` & `PS_Indoraptor`, plus `PlayerStart <-> PS_Indoraptor` (`16,373.9 cm`) |
| **MapCheck & Lighting Pre-Exposure** | **PASS** | `0` MapCheck errors (`26` upstream third-party ModSci collision warnings only), `0` `CachedLightingPreExposure` warnings |
| **Source Maps Untouched** | **PASS** | `L_DinoGym_Showcase.umap`, `L_SectorB_Greybox.umap`, and Season 1/2 source maps untouched by Milestone 15.1 |
| **Disk Usage (`/Volumes/SSD-250GB`)** | **PASS** | `148 GiB` used / `85 GiB` available (`64%` capacity) |

---

## 3. Visual QA Screenshots (Read-Only Capture, `1600×900` 24-bit RGB)

Captured via `Scripts/capture_m15_1_views.py` without saving any `.umap` file:

1. **`docs/screenshots/31_SciFiMap_CleanNoProps.png`** — Season 2 Engineering Approach & Bay (`loc=(3970, 2850, 185)`, `rot=(0, -5, 90)`) confirming clean Sci-Fi architecture, zero floating breaker/flare/bulkhead/hiding props, and clear long-range sightline down to `PS_Indoraptor_S2EngBay`.
2. **`docs/screenshots/32_SciFiMap_TrueCeilingLights.png`** — Connecting Bridge & Season 2 Glass Corridor (`loc=(2390, -2850, 180)`, `rot=(0, 8, 90)`) confirming ceiling-only fixture-anchored lighting and the overhead `Bridge_Ceiling_2` `RotatingBeacon` with zero floating or out-of-nowhere lights.
