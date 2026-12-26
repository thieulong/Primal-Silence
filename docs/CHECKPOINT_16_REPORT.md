# Milestone 16 Checkpoint Report — Primal Silence

**Date:** 2026-12-27  
**Branch:** `main`  
**Target Build:** `PrimalSilenceEditor Mac Development` (Unreal Engine 5.9, Apple M3 Pro, Metal SM6)  
**Compile Result:** **SUCCEEDED — 0 errors, 0 project warnings** (`6.02 s`, Apple Clang 21.1.6)  
**Disk Health (`/Volumes/SSD-250GB`):** `149 GiB / 233 GiB` used (`84 GiB` available, `64%` capacity)  
**Untouched Maps Integrity:** `L_SectorB_Greybox.umap`, `L_DinoGym_Showcase.umap`, and Modular SciFi Season 1/2 source maps **100% untouched** by Milestone 16.

---

## 1. Executive Summary — All 13 Fixes & 4 New Features

### Track A — Player Freelook, Peeking, 3-Slot Controls, Flare SFX & Smoke, 3-Stage Tablet
1. **Body-Anchored Movement + `±80°` Freelook (`PSPlayerCharacter`):** Disabled `bUseControllerRotationYaw` and `bUsePawnControlRotation`; `HandleMove()` moves strictly along `BodyYaw`. `HandleLook()` clamps `HeadYawOffset` to `[-80°, +80°]` (overflow smoothly rotates `BodyYaw`) and `HeadPitch` to `[-75°, +75°]`, applying `(HeadPitch, HeadYawOffset, CurrentPeekRoll + CurrentShakeRoll)` directly to `FirstPersonCamera`.
2. **Corner Peeking (`Q`/`E`) + Anti-Clip + Stealth Integration (`PSPlayerCharacter`, `PSVisibilityComponent`, `PSTypes.h`):** Hold `Q` (`-1`) or `E` (`+1`) smoothly interpolates `CurrentPeekAlpha` (`InterpSpeed = 10.0`), shifting the camera `±42 cm` along body right with an `18 cm` sphere-sweep anti-clip check and `±12°` roll tilt. Populates `FPSPlayerStealthSnapshot::bIsPeeking`, capping Indoraptor sight detection to `<= 1000 cm` (`10 m`) while peeking.
3. **Updated 3-Slot Loadout, Controls & Always-Visible Flare HUD (`PSPlayerCharacter`, `PSPlayerController`, `PSDebugHUD`):**
   - Slots `[1]` Road Flare (always-visible `FLARES: X / 3` HUD counter when equipped), `[2]` Sci-Fi Tablet, `[3]` Security Access Card (`SM_PS_AccessCard` viewmodel on right hand once collected).
   - Remapped `[F]` Ignite (`60 s`), `[T]` Throw, `[I]` Interact, `[G]` Pick Up nearby dropped Flare or `APSAccessCardPickup` (`220 cm`), `[LMB]` Shutter Drag / Surface Tap (`180 cm`), `[F9]` Ghost Mode. Added `ShowHudNotice()` transient status banner.
4. **4 Flare SFX Imported & Wired (`Scripts/import_flare_sfx.py`, `PSAudioHelper`, `PSFlareActor`, `PSPlayerCharacter`):**
   - Processed via `ffmpeg` and imported into `/Game/Audio/Player/`: `Player_Flare_Drop`, `Player_Flare_Tap_Metal`, `Player_Flare_Tap_Ground`, `Player_Flare_Tap_Object` (all `SA_PS_Spatial3D`).
   - `APSFlareActor::OnFlareHit` (`0.35 s` cooldown) triggers `PlayFlareDropSound` + `PSNoiseTags::FlareDrop` (`1800 cm`) for both lit and unlit thrown flares.
   - `LMB` surface tap classifies hit surface (`0 = Metal`, `1 = Ground`, `2 = Object`) and escalates a `4.5 s` tap chain (`0.75..1.35` volume, `10 m..26 m` `PSNoiseTags::SurfaceTap` radius, `TAP xN - Xm` HUD cue).
5. **Dynamic Expanding Flare Smoke (`APSFlareActor`):** `60 s` burn with a 14-puff atmospheric smoke zone expanding smoothly from `200 cm` to `700 cm` (`+100 cm / 10 s`) while thinning opacity `0.42 -> 0.10` and preserving full crimson flare illumination.
6. **3-Stage Live Sci-Fi Tablet (`PSSignalTrackerComponent`):** Queries `APSGameMode::GetMissionStage()` and `GetActiveMissionTargetActor()` to render the `512×512` `UCanvasRenderTarget2D` radar display across all 3 stages:
   - Stage 1 (`ReachEscapeDoor`): **Cyan** — `SIGNAL: EXIT`
   - Stage 2 (`FindAccessCard`): **Amber** — `SIGNAL: ACCESS CARD`
   - Stage 3 (`ReturnWithAccessCard`): **Emerald Green** — `EXIT - ACCESS GRANTED`
   - Includes rotating sweep wedge, directional bearing arrow, 5-bar signal strength meter (`0–100%`), range readout (`XX.Xm`), and raptor proximity interference (`< 1400 cm`).

### Track B — Indoraptor Spatial Audio, Dynamic Patrol, Wide Running Jaw & Darkness AI
7. **3D Spatial Raptor Audio (`PSAudioHelper`, `PSRaptorCharacter`, `PSRaptorAIController`):**
   - `GetRaptorSpatialAttenuation()`: `bAttenuate = true`, `bSpatialize = true`, `Sphere(InnerRadius = 350 cm)`, `FalloffDistance = 4200 cm`, `EAttenuationDistanceModel::Logarithmic`, `dBAttenuationAtMax = -42.0 dB`.
   - Balanced multipliers: Walk footsteps `1.65f`, Run footsteps `2.15f`, Patrol/Search vocals `1.55f`, Spot/Roar/Chase/Hiss `1.85f` (also applied to breath loop & custom SoundBase calls).
8. **Corner Peeking Stealth Cap (`PSRaptorAIController`):** `EvaluateSightDetection()` caps `EffectiveRange` to `1000.f` (`10 m`) whenever `Snapshot.bIsPeeking == true`.
9. **Dynamic Patrol Pacing & Tall Bipedal Stand-Up Scan (`PSRaptorAIController`, `PSRaptorCharacter`):**
   - `70%` slow prowl (`165 cm/s`) / `30%` fast patrol burst (`390–460 cm/s` for `2.5–4.5 s`, with `45%` chance of sudden corridor/waypoint pivot).
   - Ambient patrol roars every `35–55 s`.
   - Periodic tall bipedal stand-up scan (`14–24 s` timer or `35%` at waypoint stops): pauses for `2.5–3.5 s`, rises onto 2 legs via `SetQuadrupedStance(false)`, scans the room, then drops back to 4-legged prowl.
10. **Wider Running Jaw (`PSRaptorCharacter`):** `UpdateProceduralAnimation()` opens the jaw `34°–42°` with stride-synced breathing bounce during high-speed `Chase` (and `ApplyPreviewStridePose` at `38°`).
11. **Surface-Tap Sprint & Lit/Unlit Flare Distraction (`PSRaptorAIController`):**
    - `PSNoiseTags::SurfaceTap` breaks `Patrol`/`Search`/`Investigate` and sprints at `460 cm/s` directly to the tapped surface.
    - **Lit Flare (`<= 900 cm`, non-Chase):** Investigates for `10.0 s` (`< 300 cm` player alert -> Chase; added to `IgnoredFlares` upon completion).
    - **Unlit `FlareDrop` (`<= 1800 cm` noise):** Investigates for `5.0 s` (`< 500 cm` player alert -> Chase).
    - **Mid-Chase Lit Flare (`<= 600 cm`):** Rolls `50/50` — distracts for `10.0 s` vs immediately adds flare to `IgnoredFlares` and keeps chasing.
12. **Fair Chase Escape -> Local Patrol -> Camp/Leave (`PSRaptorAIController`):** Tracks `ChaseLostSightCount` (after `>= 0.4 s` sight); `> 2` LOS breaks or reaching `LastKnownPlayerLocation` enters `Search` slow local patrol (`180 cm/s`, `20–40 s`) -> Disappointed Head Shake -> `40%` Bend-Down Camp at `600–1200 cm` vantage for `20–40 s` then leave to distant zone (`Dist2D >= 2500 cm`) vs `60%` leave zone immediately (`Dist2D >= 2500 cm`).
13. **Darkness Curious `10 s` Stillness Test (`PSRaptorAIController`):** Sight at `Dist > 500 cm` in dark (`IlluminationScore < 0.25`) enters `10.0 s` `SuspiciousLockOn`. Any player movement (`>= 25 cm/s`, `> 20 cm` shift, mouse delta `> 1.5`) or leaving darkness triggers instant Chase. Surviving `10.0 s` rolls `50/50`: Disappointed Head Shake + `8 s` dismiss cooldown + fast (`460 cm/s`) run away in opposite direction vs slow 4-legged (`165 cm/s`) direct approach -> instant Chase at `<= 500 cm`. Normal lighting or `<= 500 cm` retains instant zero-freeze Chase.

### Track C — Access Card Asset, 1024×1024 Horror Decals, Escape Door Mission & Map Polish
14. **Access Card Asset (`/Game/Assets/Tools/AccessCard/`):** Imported `SM_PS_AccessCard` (`13.49 × 30.47 × 2.20 cm`, flat on XY) + `M_PS_AccessCard` (`ps_inst = 222`, `ps_tex = 4`: BaseColor, inverted `1 - Gloss -> Roughness`, Metallic, Normal; zero `WorldGridMaterial`).
15. **High-Detail `1024×1024` Blood & Claw Deferred Decals (`/Game/Materials/Decals/`):** Generated `M_PS_BloodSplatter` / `M_PS_BloodSplatter_B` (wet roughness `0.14`, arterial crimson + dried dark-brown rim) and `M_PS_ClawMarks` / `M_PS_ClawMarks_B` (3-claw & 4-claw normal-mapped metallic gouges + steel edges + blood trace) with strictly `A = 0` border margins (`MD_DeferredDecal`, `DBM_TRANSLUCENT`). Scattered **40 `ADecalActor`s** (`22` blood + `18` claw; `30` floor + `10` wall; `NoCollision + NoNav`) across S1, Bridge, S2, and flanking `APSEscapeDoor`.
16. **Escape Door -> Delayed Distant Access Card Mission (`PSEscapeDoor`, `PSAccessCardPickup`, `PSGameMode`):**
    - Match starts with **`0`** pre-spawned `APSAccessCardPickup`s and **`1`** `APSEscapeDoor` (`PS_EscapeDoor_NorthEndcap`) flush at `S2_NorthExtractionLanding` `(3970.0, 6050.0, 10.2)`, `Yaw = -90°`, `CanEverAffectNavigation = false`.
    - First locked interaction (`[I]`) shows `"LOCKED — SECURITY ACCESS CARD REQUIRED"`, transitions to `EPSMissionStage::FindAccessCard`, and spawns `1` `APSAccessCardPickup` (flat on floor with pulsing cyan glint light) at a random NavMesh-verified `APSPatrolWaypoint` with `Dist2D >= 3500 cm` from `APSEscapeDoor`.
    - Picking up the card (`[G]`) unlocks Slot `[3]` and shifts the Tablet to Stage 3 (`ReturnWithAccessCard`); interacting with `APSEscapeDoor` slides open both doors (emerald status light strip) and triggers `TriggerExtracted()`.
17. **Final Glass & Source-Only Lighting Audit (`Scripts/build_scifi_combined_map.py`):**
    - Verified all `14` Season 1 exterior glass seals (`M_PS_ContainmentGlass + BlockAll`), `6` bridge structural collars, `Z = -350` safety catch floor, and `0` open exterior windows in Season 2.
    - Audited `99` positional ceiling lights (`91` tucked `SpotLight`s including softened `86°` bridge cones & red emergency light + `6` `FlickeringCeiling` + `2` `RotatingBeacon` `APSDynamicLightActor`s), `0` floating lights (`60 cm` overhead trace), `0` blocking light fixtures.

---

## 2. Exact Milestone 16 Controls Table

| Input | Action | Details |
| :--- | :--- | :--- |
| `W / A / S / D` | Move | Strictly body-anchored along `BodyYaw` |
| `Mouse` | Freelook | Clamped `±80°` yaw (`HeadYawOffset`, overflow turns body) & `±75°` pitch |
| `Hold Q / E` | Corner Peek Left / Right | `±42 cm` lateral offset, `18 cm` sphere-sweep anti-clip, `±12°` roll, caps Raptor sight to `<= 10 m` |
| `Shift` / `Ctrl` | Sprint / Crouch | Standard stealth movement speeds |
| `[1]` | Equip / Holster Road Flare | Always displays `FLARES: X / 3` HUD counter while equipped |
| `[2]` | Equip / Holster Sci-Fi Tablet | Live 3-stage directional radar (`EXIT` -> `ACCESS CARD` -> `EXIT GRANTED`) |
| `[3]` | Equip / Holster Access Card | Holds `SM_PS_AccessCard` viewmodel in right hand once collected |
| `[F]` | Ignite Held Flare | Starts `60 s` burn + expanding `200 -> 700 cm` 14-puff red smoke zone |
| `[T]` | Throw Held Flare | Launches lit or unlit `APSFlareActor` (`Player_Flare_Drop` + `18 m` `FlareDrop` noise) |
| `[I]` | Interact | Opens/unlocks `APSEscapeDoor` (`IPSInteractableInterface`) |
| `[G]` | Pick Up | Picks up nearby dropped `APSFlareActor` or `APSAccessCardPickup` (`220 cm`) |
| `[LMB]` | Shutter Drag / Surface Tap | Drags metal shutter, or taps wall/floor/object (`180 cm`, surface-matched SFX, `10 m..26 m` `SurfaceTap` chain) |
| `[F9]` | Toggle Ghost Mode | Debug invisibility to Indoraptor with HUD banner |

---

## 3. Verification & NavMesh Audit Matrix

| Verification Gate | Result | Details |
| :--- | :---: | :--- |
| **C++ Build (`PrimalSilenceEditor Mac Development`)** | **PASS** | `0` errors, `0` project warnings (`6.02 s`, Apple Clang 21.1.6) |
| **Zero Old Props & Mission Actors** | **PASS** | `PSBreakerTerminal=0`, `PSExtractionBulkhead=0`, `PSFlareBox=0`, `PSHidingSpot=0`, `PSAccessCardPickup=0` (pre-spawned), **`PSEscapeDoor=1`** at `(3970.0, 6050.0, 10.2)` |
| **Horror Decals Audit** | **PASS** | **`40`** `PS_*` blood & claw decals (`22` blood + `18` claw; `30` floor + `10` wall; `NoCollision + NoNav`) |
| **60 cm Overhead Light & Collision Audit** | **PASS** | `99` positional lights audited (`91` `SpotLight` + `8` `PSDynamicLightActor`: `6` flicker, `2` beacon), **`0`** floating/orphan lights, **`0`** blocking light fixtures |
| **RecastNavMesh (`62 / 300`, slope `46°`)** | **PASS** | **`40 / 40` (`100.0%` VALID, zero partial paths)** across all `18` `PS_WP_*` waypoints + `APSEscapeDoor` from both `PlayerStart` & `PS_Indoraptor`, plus `PlayerStart <-> PS_Indoraptor` (`16,373.9 cm`), `PlayerStart -> EscapeDoor` (`18,047.0 cm`), `Indoraptor -> EscapeDoor` (`1,673.1 cm`) |
| **MapCheck & Lighting Pre-Exposure** | **PASS** | **`0`** MapCheck errors (`26` upstream third-party ModSci collision warnings only), **`0`** `CachedLightingPreExposure` warnings |
| **Source & Gym Maps Integrity** | **PASS** | `L_SectorB_Greybox.umap`, `L_DinoGym_Showcase.umap`, and Season 1/2 source maps untouched by Milestone 16 |
| **Disk Usage (`/Volumes/SSD-250GB`)** | **PASS** | `149 GiB` used / `84 GiB` available (`64%` capacity) |

---

## 4. Visual QA Screenshot Audit (`Scripts/capture_m16_views.py`, read-only — zero map saves)

1. **`docs/screenshots/33_Flare_ExpandingSmoke_HUD.png`** — **PASS:** Real PBR `SM_PS_Flare` lit in first-person right hand with always-visible `FLARES: 2 / 3` HUD counter, 3-slot loadout bar, and thrown lit flare on the corridor floor surrounded by the balanced translucent 14-puff expanding red smoke zone (`200 -> 700 cm`).
2. **`docs/screenshots/34_Tablet_And_AccessCard_Slot3.png`** — **PASS:** Side-by-side loadout verification showing `SM_PS_SciFiTablet` with live upright Stage 2 Amber radar (`SIGNAL: ACCESS CARD`, bearing arrow, range `42.5m`, signal strength meter) on the left and imported full-PBR `SM_PS_AccessCard` held in Slot `3` on the right (zero `WorldGridMaterial` fallback).
3. **`docs/screenshots/35_Raptor_WideJaw_And_StandUp.png`** — **PASS:** Side-by-side Indoraptor animation check in `L_DinoGym_Showcase` confirming high-speed chase sprint with wide-open `38°` jaw (`34–42°` range) on the left and full tall bipedal stand-up scan posture on the right.
4. **`docs/screenshots/36_SciFiMap_BloodClaws_Lights_Glass.png`** — **PASS:** Side-by-side `L_SciFiFacility_Playable` audit confirming `APSEscapeDoor` at `S2_NorthExtractionLanding` with twin sliding panels, glowing status light strip, keycard reader, flanking decals, and red emergency lighting (left) alongside S1 North Hall's reinforced exterior glass seals (`M_PS_ContainmentGlass`), ceiling-only lighting, softened `86°` bridge cones, and overhead red `RotatingBeacon` (right).
