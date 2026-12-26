# Milestone 15 Checkpoint Report — Primal Silence

**Date:** 2026-12-26  
**Target Build:** `PrimalSilenceEditor Mac Development` (Unreal Engine 5.9, Apple M3 Pro, Metal SM6)  
**Compile Result:** **SUCCEEDED — 0 errors, 0 project warnings**  
**Disk Health (`/Volumes/SSD-250GB`):** `148 GiB / 233 GiB` used (`85 GiB` available, `64%` capacity)  
**Source & Gym Maps Integrity:** `L_SectorB_Greybox.umap`, `L_DinoGym_Showcase.umap`, and Modular SciFi Season 1/2 source maps **100% untouched**.

---

## 1. Real 3D Flare & Sci-Fi Tablet Loadout Overhaul (Crowbar Removed)

### Imported 3D Tool Assets (`Scripts/import_tool_models.py`)
- **Road Flare (`/Game/Assets/Tools/Flare/SM_PS_Flare`):**
  - Extracted from `Flare.blend` via pure-Python SDNA-to-OBJ parser; scaled `1.26x` (`~22.1 cm` length, `2.47 cm` diameter).
  - Materials: `M_PS_Flare` (`T_PS_FlareBody_D`), `M_PS_FlareTip` (`T_PS_FlareTip_D` + dynamic `TipGlowIntensity`), `M_PS_FlareFlame` (Unlit Translucent Fresnel flame core/cone/halo), `M_PS_FlareSmoke` (Unlit Translucent Fresnel rising smoke puffs).
  - Burn duration upgraded to **60.0 s** on both held and thrown flares (`APSFlareActor` & `APSPlayerCharacter`); unlit thrown flares stay dark/silent with no burn countdown until picked up (`[Q]`) and ignited (`[I]`).
- **Sci-Fi Signal Tablet (`/Game/Assets/Tools/SciFiTablet/SM_PS_SciFiTablet`):**
  - Full 8-slot PBR hardware casing (`M_PS_Tablet_top/top2/top3/bottom/screws/bigbutton/smallbuttons`, textures downscaled `<= 2048 px`) + dedicated emissive `M_PS_TabletScreen` (`ScreenTexture` TextureParameter2D, planar normalized screen UVs).
  - Live `512x512` `UCanvasRenderTarget2D` radar display (`UPSSignalTrackerComponent`) showing tactical grid, 3 concentric range rings, rotating sweep wedge, directional objective blip, `XX.Xm` range readout, cyan/teal (`BREAKER`) -> emerald (`EXTRACT`) color shift, and red static glitch interference when the Indoraptor is within `1400 cm` (`14 m`).

### Verified Enhanced Input Control Bindings (`PSPlayerController`, `PSPlayerCharacter`, `PSDebugHUD`)
| Key | Action | Behavior |
|---|---|---|
| `[1]` | Equip / Holster Flare | Mutually exclusive with Tablet; `FlareCount = 3`, starts unlit until ignited |
| `[2]` | Equip / Toggle Sci-Fi Tablet | Mutually exclusive with Flare; raises/lowers live radar tablet |
| `[I]` | Ignite Held Flare | Ignites held unlit Flare (starts 60s crimson flame, rising smoke, & light) |
| `[G]` | Toggle Ghost Mode | Remapped from `I`; HUD banner: `[G] GHOST MODE: INVISIBLE TO DINOSAUR` |
| `[LMB]` | Shutter Drag / Flare Wall-Tap | Metal Shutter drag priority; otherwise taps wall with held Flare (`180 cm`, lit or unlit, escalating `10m..26m` `PSNoiseTags::SurfaceTap` + `TAP xN - Xm` HUD cue) |
| `[T]` | Throw Held Flare | Launches `APSFlareActor` preserving exact `bIsLit` & `RemainingBurnTime` (Crowbar removed) |
| `[Q]` | Pick Up Dropped Flare | Within `220 cm` & loose view cone (lit or unlit), restores exact burn state; `[Q] Pick Up Flare` HUD prompt |
| `[E]` / `[Tab]` / `[B]` / `[R]` | Interact / Objectives / Restart / Respawn | Preserved unchanged |

---

## 2. Indoraptor Audio Attenuation, Ambient Glass Fix & Heavy Running Ground Shake

- **Removed Random Ambient Glass Break (`PSRaptorAIController`):** Deleted `AmbientGlassBreakTimer` and its Patrol/Search trigger in `UpdateAmbientHorrorCues()`; preserved `UPSAudioHelper::PlayRandomGlassBreakSound()` for real physical events.
- **Raptor Spatial Attenuation (`PSAudioHelper`):** Added `GetRaptorSpatialAttenuation()` and `PlayRaptorSpatialSound()` (`InnerRadius = 520 cm`, `FalloffDistance = 4200 cm`, `Logarithmic`, `dBAttenuationAtMax = -38.0 f`, `bEnableOcclusion = false`).
- **Volume Tuning (`PSRaptorCharacter` & `PSRaptorAIController`):**
  - Footsteps (`OnFootPlant`): Walk `2.1f`, Run (`bChasing || RealSpeed2D > 380.f`) `2.8f`.
  - Vocals & Impacts: Patrol `1.85f`, Investigate/Search `1.95f`, Spot/Lock-On `2.20f` (`2.25f` once on Chase entry guarded by `ChaseShriekCooldown`; mid-Chase continuous vocals suppressed), Ambient/Flare Roar `2.30f`, Ambush/Capture Hiss `2.35f`, Charge-Slam `2.10f`, Door-Ram `2.0f`.
- **Heavy Running Ground Shake (`OnFootPlant`):** When running (`bChasing || RealSpeed2D > 380.f`) within `FootstepShakeRadius = 1600 cm`, triggers `PlayerChar->TriggerCameraShake(FMath::Lerp(0.42f, 0.08f, Dist / 1600.f), 0.16f)` synced to foot-plant cadence.

---

## 3. Sci-Fi Facility Ceiling-Only Lighting, Dynamic Beacons & Visible Glass Exterior Seals

- **New C++ Actor `APSDynamicLightActor` (`Source/PrimalSilence/World/PSDynamicLightActor.h/.cpp`):**
  - Enforces `CollisionProfileName = "NoCollision"` and `CanEverAffectNavigation = false` on all components.
  - Supports `EPSDynamicLightMode::FlickeringCeiling` (5 placed) and `EPSDynamicLightMode::RotatingBeacon` (4 placed: ceiling housing + pulsing `M_PS_EmissiveBeacon` dome + `140 deg/s` rotating red/amber `USpotLightComponent`).
- **Ceiling-Only Lighting & Zero Blocking Fixtures (`Scripts/build_scifi_combined_map.py`):**
  - Removed all floating `Bridge_Fixture_Light_*` blocks, floor `SM_PortableLight` tripods, and floating `PS_FlareBox_*` boxes (wall-mounted flush at chest height `Z = 125 cm`).
  - **Light Audit:** `blocking_light_fixtures_remaining = 0` (`NoCollision` + `CanEverAffectNavigation = False` across all 283 light fixtures & 866 overhead props).
  - **Lighting Calibration:** `119` ceiling-tucked `SpotLight`s (`115` S1/S2 overhead + `4` bridge, `0` floating, max offset `6.0 cm`), `PostProcessVolume` (`AEM_Histogram`, `Min = Max = 0.35`, `AutoExposureBias = +3.1 EV`, `Vignette = 0.22`), `ExponentialHeightFog` (`FogDensity = 0.004`), `SkyLight` (`Intensity = 0.45`), plus `5` `FlickeringCeiling` and `4` `RotatingBeacon` `APSDynamicLightActor`s.
- **Visible Reinforced Glass Exterior Seals:**
  - Spawned **14 visible reinforced glass panels** (`M_PS_ContainmentGlass` + `BlockAll`) sealing all S1 North/South Hall windows, S1 SE 3-tier river/cliff atrium, Far South windows, West Lab perimeter, East Lab low-railing walkways, Upper East Mezzanine, and Upper Observatory overlook, plus `6` bridge structural collars and an under-map safety catch floor (`Z = -350 cm`).
- **MapCheck & Pre-Exposure Audit:** **0** MapCheck errors, **0** `CachedLightingPreExposure` warnings.

---

## 4. NavMesh Verification Matrix (`RecastNavMesh-Default`: `62 / 300`, `MaxSlope = 46°`)

- **Overall Result:** **39 / 39 VALID (100.0%, zero partial paths)** across all 18 patrol waypoints, 8 candidate ID card spawn rooms, Extraction Bulkhead, and PlayerStart <-> Indoraptor.
- **Key Distances:** PlayerStart `(2390, -10400, 102)` -> Indoraptor `(3914, 4250, 85)` = `16,373.9 cm` (`163.7 m`, VALID); PlayerStart -> ExtractionBulkhead `(3970, 6020, 10.2)` = `18,146.8 cm` (`181.5 m`, VALID).

---

## 5. Visual QA Screenshot Audit (`Scripts/capture_m15_views.py`, read-only — zero map saves)

1. **`docs/screenshots/26_SciFiMap_MultiLevel_Overview.png`** — **PASS:** Crisp 4-deck orthographic architectural blueprint sheet (Deck 1 Main Ground & Bridge `Z=+10`, Deck 3 Upper Observatory `Z=+1050`, Deck 2 Mid Stairwell & Mezzanine `Z=+450`, Deck 0 Lower Recessed Eng Bay `Z=-65`) with overhead roofs/floors hidden per Z-slice, unobstructed room labels, Z-elevation tags, markers, and calibrated scale bars.
2. **`docs/screenshots/27_Flare_Held_And_Thrown_Smoke.png`** — **PASS:** Real `SM_PS_Flare` lit in first-person right hand and second lit `SM_PS_Flare` thrown on the corridor floor, both rendering glowing tips, layered crimson flame cones/halos, rising translucent smoke plumes, and warm crimson corridor illumination.
3. **`docs/screenshots/28_SciFiTablet_LiveRadar.png`** — **PASS:** Real `SM_PS_SciFiTablet` held in first-person with full PBR teal/gunmetal weathered casing, LED buttons, and razor-sharp live tactical radar display (`SIGNAL BREAKER`, `RANGE 24.6m`, `LOCK: ACTIVE`, 3 concentric rings, rotating sweep wedge, pulsing amber objective blip, zero `WorldGridMaterial` fallback).
4. **`docs/screenshots/29_SciFiMap_CeilingLighting_Beacons.png`** — **PASS:** Brighter `+3.1 EV` ceiling-anchored lighting across S1 Central Hub and S2 Engineering Bay, zero floating/floor light blocks, Indoraptor cleanly grounded, and overhead rotating emergency beacons casting vivid red emergency glow.
5. **`docs/screenshots/30_SciFiMap_GlassExteriorSeals.png`** — **PASS:** Visible reinforced translucent glass panels (`M_PS_ContainmentGlass`) sealing S1 North Hall exterior windows and the S1 SE 3-tier atrium river/cliff drop-off with realistic glass specular sheen.
