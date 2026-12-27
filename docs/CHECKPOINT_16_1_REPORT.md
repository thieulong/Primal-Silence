# Milestone 16.1 Checkpoint Report — Primal Silence

**Date:** 2026-12-27  
**Branch:** `main` (local commit only — no remote push)  
**Target Build:** `PrimalSilenceEditor Mac Development` (Unreal Engine 5.9, Apple M3 Pro, Metal SM6)  
**Compile Result:** **SUCCEEDED — 0 errors, 0 project warnings** (`19.94 s` UBA compile / `38 s` total, Apple Clang 21.1.6)  
**Disk Health (`/Volumes/SSD-250GB`):** `149 GiB / 233 GiB` used (`84 GiB` available, `64%` capacity)  
**Untouched Maps Integrity:** `L_SectorB_Greybox.umap`, `L_DinoGym_Showcase.umap`, and Modular SciFi Season 1/2 source maps **100% untouched** by Milestone 16.1.

---

## 1. Executive Summary — All 7 Milestone 16.1 Polish & Bug-Fix Deliverables

### Track A — Classic FPS Controls, Wispy Billboard Flare Smoke & Tactical Green/Red Tablet (`@fps-smoke-tablet`)
1. **Classic FPS Controls Restored (`PSPlayerCharacter.h/.cpp`):**
   - Restored `bUseControllerRotationYaw = true`, `FirstPersonCamera->bUsePawnControlRotation = true`, controller-yaw `HandleMove()`, and direct `AddControllerYawInput` / `AddControllerPitchInput` in `HandleLook()` (removed decoupled `BodyYaw`/`HeadYawOffset` freelook while retaining `GetHeadYawOffset()` stub for `PSDebugHUD`).
   - Preserved all M16 bindings & mechanics: `Q`/`E` corner peeking (`±42 cm` lateral offset with `18 cm` sphere-sweep anti-clip + `±12°` controller roll + `<= 10 m` Indoraptor sight cap), `1/2/3` loadout, `[F]` ignite, `[T]` throw, `[I]` interact, `[G]` pickup, `[LMB]` shutter drag / surface tap, `[F9]` ghost mode.
2. **Soft Wispy Billboard Flare Smoke & Flame (`Scripts/build_flare_smoke_assets.py`, `Content/Assets/Tools/Flare/*`, `PSFlareActor.h/.cpp`, `PSPlayerCharacter.h/.cpp`):**
   - Generated `512×512` domain-warped multi-octave FBM `T_PS_SmokePuff_Alpha` and soft Gaussian radial `T_PS_FlareGlow_Alpha`.
   - Rebuilt `M_PS_FlareSmoke` (`Translucent`, `Unlit`, `TwoSided`, `DepthFade = 75`, `SmokeColor`, `SmokeOpacity`, `ps_inst = 185`) and `M_PS_FlareFlame` (`Additive`, `Unlit`, `TwoSided`, `DepthFade = 24`, `FlameColor`, `Intensity`, `ps_inst = 174`) with synchronous shader compilation and Zen DDC warmup.
   - Replaced all `BasicShapes/Sphere` and `BasicShapes/Cone` flame/smoke primitives with camera-facing `/Engine/BasicShapes/Plane` billboard quads (`18` thrown / `8` held smoke puffs + `2` flame quads) with randomized per-puff spin, buoyancy/curl drift, `200 cm -> 700 cm` expansion over `60 s`, and `0.38 -> 0.08` opacity thinning.
3. **Classic Tactical Green Tablet Radar + Escape Door Red Blink (`PSSignalTrackerComponent.h/.cpp`):**
   - Unified the `512×512` live radar canvas and screen glow to classic tactical phosphor green across all mission stages (`SIGNAL: EXIT`, `SIGNAL: ACCESS CARD`, `EXIT - ACCESS GRANTED`).
   - Added direct `APSEscapeDoor` proximity detection (`<= 1200 cm` / `12 m`) pulsing the radar outer border, `ESCAPE DOOR PROXIMITY` alert banner, target blip, and tablet glow in crisp alert red at `~2.5 Hz`.

### Track B — Indoraptor Wide Upper+Lower Chase Jaw, Snap-Bite & Anti-Waddle Sprint (`@raptor-bite-run`)
4. **Wide Chase Upper+Lower Jaw & Periodic Snap-Bite (`PSRaptorCharacter.h/.cpp`):**
   - Added `+13°..+17°` upper jaw/skull lift to `DesiredHeadLevelCompPitch` (`16°` base -> `29°..33°` total; dips to `+2°` on clench) paired with `JawOpenDeg = 41°..47°` (`head-jaw_016` strictly aligned on `head-neck-upper_015`'s post-rotation local pitch axis).
   - Added periodic snap-bite cycle every `1.1–1.55 s` within `1200 cm` / Showcase Action 3 (`1.45–1.8 s` beyond `1200 cm`): `0.00–0.14 s` snap (`44° -> 4°`), `0.14–0.20 s` clench (`4°`), `0.20–0.32 s` fling open (`4° -> 44°`) with vocal jaw pulses suppressed mid-snap.
5. **Anti-Waddle Running Lock (`PSRaptorCharacter.h/.cpp`):**
   - Reduced running lateral waddle by ~80%: `TurnBankDeg` (`BankScale 0.050 -> 0.011`, clamped `[-2.2°, +2.2°]`), `StrideRollAmp` (`3.0° -> 0.60°`), `LateralShiftY` (`4.5 -> 0.9 cm`), `PelvisRoll` & `SpineStepRoll` damped 80% (`RunStabilityAlpha`), `PelvisYaw`/`SpineCounterYaw` gait twist damped 70%, hard roll clamp `[-3.5°, +3.5°]` while preserving heavy vertical `PelvisBounceZ`.
   - Updated `ApplyPreviewStridePose()` to match (`HeadLevelCompPitchDeg = 31°`, `JawOpenDeg = 44°`, `TurnBankDeg = 0.5°`, `RunStabilityAlpha = 1.0`).

### Track C — Coagulated Blood Decals, Exterior/Under-Map Hull Occlusion & Flickering Lights (`@blood-hull-flicker`)
6. **Realistic Coagulated Blood Decals (`Scripts/build_blood_and_hull_assets.py`, `Content/Materials/Decals/*`):**
   - Generated & imported `1024×1024` procedural coagulated blood texture sets (`T_PS_Blood_BaseColor`, `T_PS_Blood_Alpha`, `T_PS_Blood_Roughness`, `T_PS_Blood_Normal` + `_B` variants): dark oxidized crimson pooled center (`~(0.04, 0.002, 0.003)`), thin directional streaks (`~(0.12, 0.008, 0.006)`), wet specular core (`roughness 0.08–0.12`) -> matte dried edges (`0.55–0.70`), Scharr meniscus `TC_Normalmap`, strict border `A = 0`.
   - Synchronously compiled `M_PS_BloodSplatter` (`ps_inst = 378`, `ps_tex = 4`) and `M_PS_BloodSplatter_B`.
7. **Opaque Exterior/Under-Map Hull Occlusion & Noticeable Flickering Lights (`M_PS_OpaqueHullDark`, `PSDynamicLightActor.h/.cpp`, `Scripts/build_scifi_combined_map.py`):**
   - Built `/Game/Materials/M_PS_OpaqueHullDark` (`Opaque`, `TwoSided = True`, `RGB = (0.015, 0.018, 0.022)`, `Roughness = 0.85`, `Metallic = 0.15`, `ps_inst = 197`) and placed **`65`** opaque hull occlusion panels (`37` exterior wall backing slabs offset `18–25 cm` outside S1/Bridge/S2 walls + `28` under-floor hull & window skirt panels + global sub-deck abyss deck at `Z = -345`, all `NoCollision + CanEverAffectNavigation = false`).
   - Tuned `FlickeringCeiling` in `APSDynamicLightActor` for sharp organic dips to `12%–25%` intensity with rapid double-stutters every `2.5–6.0 s`; placed **`7`** `FlickeringCeiling` lights across S1 & S2 corridors (`0` floating, `0` blocking).

---

## 2. Verification & NavMesh Audit Matrix (`L_SciFiFacility_Playable`)

| Verification Gate | Result | Details |
| :--- | :---: | :--- |
| **C++ Build (`PrimalSilenceEditor Mac Development`)** | **PASS** | `0` errors, `0` project warnings (`19.94 s` UBA, Apple Clang 21.1.6) |
| **Zero Old Props & Mission Actors** | **PASS** | `PSBreakerTerminal = 0`, `PSExtractionBulkhead = 0`, `PSFlareBox = 0`, `PSHidingSpot = 0`, `PSAccessCardPickup = 0` (pre-spawned), **`PSEscapeDoor = 1`** at `(3970.0, 6050.0, 10.2)` |
| **Horror Decals & Hull Occlusion** | **PASS** | **`40`** `PS_*` horror decals (`22` coagulated blood + `18` claw), **`65`** opaque `M_PS_OpaqueHullDark` hull occlusion panels (`NoCollision + NoNav`) |
| **60 cm Overhead Light & Flicker Audit** | **PASS** | `99` positional lights audited (`90` `SpotLight` + `9` `PSDynamicLightActor`: **`7` `FlickeringCeiling`** + `2` `RotatingBeacon`), **`0`** floating lights (`60 cm` overhead trace), **`0`** blocking light fixtures |
| **RecastNavMesh (`62 / 300`, slope `46°`)** | **PASS** | **`40 / 40` (`100.0%` VALID, zero partial paths)** across all `18` `PS_WP_*` waypoints + `APSEscapeDoor` from both `PlayerStart` & `PS_Indoraptor`, plus `PlayerStart <-> PS_Indoraptor` |
| **MapCheck & Lighting Pre-Exposure** | **PASS** | **`0`** MapCheck errors (`26` upstream third-party ModSci collision warnings only), **`0`** `CachedLightingPreExposure` warnings |
| **Source & Gym Maps Integrity** | **PASS** | `L_SectorB_Greybox.umap`, `L_DinoGym_Showcase.umap`, and Season 1/2 source maps untouched by Milestone 16.1 |
| **Disk Usage (`/Volumes/SSD-250GB`)** | **PASS** | `149 GiB` used / `84 GiB` available (`64%` capacity) |

---

## 3. Visual QA Screenshot Audit (`Scripts/capture_m16_1_views.py`, read-only — zero map saves)

1. **`docs/screenshots/37_Realistic_Blood_And_FlareSmoke.png`** — **PASS:** Side-by-side confirming (left) dark glossy coagulated oxidized-crimson blood decal (`M_PS_BloodSplatter`) with wet specular meniscus, directional cast-off whips, and micro-droplets on the S1 floor (zero bright red paint look, zero rectangular decal border), and (right) lit `SM_PS_Flare` emitting 18 soft wispy curling billboard `Plane` smoke quads (`M_PS_FlareSmoke`, zero sphere/cylinder/quad edges).
2. **`docs/screenshots/38_Tablet_GreenRadar_And_RedBlink.png`** — **PASS:** Side-by-side confirming (left) classic tactical phosphor-green radar (`SIGNAL: ACCESS CARD`, `DIST: 42.5m`, green CRT glow) and (right) `APSEscapeDoor` red-blink proximity alert (`ESCAPE DOOR PROXIMITY — 7.4m`, pulsing red border, red blip, red glow) with `APSEscapeDoor` visible ahead.
3. **`docs/screenshots/39_Raptor_WideUpperJaw_NoWaddle.png`** — **PASS:** Side-by-side in `L_DinoGym_Showcase` (`ApplyPreviewStridePose(0.35, true)`) confirming (left) close-up of the Indoraptor's wide upper skull lift (`+15°` -> `31°` total) + `44°` lower jaw predatory gape and (right) full front-3/4 anti-waddle straight predatory sprint posture (`±3.5°` roll clamp, zero chicken waddle).
4. **`docs/screenshots/40_SciFiMap_WindowOcclusion_NoXRay.png`** — **PASS:** View standing near S1 North Hall exterior windows proving opaque dark exterior/under-map hull occlusion (`M_PS_OpaqueHullDark`) with zero backface X-ray into other rooms or under-map void alongside the lit interior corridor.
