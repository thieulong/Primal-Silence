# Primal Silence — Checkpoint 3 Report (Milestone 3: Controls Polish, Spatialized Horror Audio & "Uneasy Silence")

**Date:** 2026-12-24  
**Engine:** Unreal Engine 5.9 (`PrimalSilenceEditor`, macOS arm64 Development)  
**Map Verified:** `/Game/Maps/L_SectorB_Greybox` (`Content/Maps/L_SectorB_Greybox.umap`)

---

## 1. Build & Integration Status

- **Headless Development Editor Build:** **PASSED (0 errors)**
  - Command: `Build.sh PrimalSilenceEditor Mac Development -Project="/Volumes/SSD-250GB/Primal-Silence/PrimalSilence.uproject" -WaitMutex -NoHotReloadFromIDE`
  - Output binary: `/Volumes/SSD-250GB/UnrealEngine/UE_5.9/Engine/Binaries/Mac/UnrealEditor` (`libUnrealEditor-PrimalSilence.dylib`)
  - Initial build caught two `-Werror,-Wunreachable-code-loop-increment` compiler warnings in `PSGameMode.cpp` and `PSPlayerCharacter.cpp`; both were resolved cleanly and the final rebuild succeeded in **5.18s** with zero errors.
- **Headless Map & Asset Verification (`UnrealEditor-Cmd`):** **PASSED (0 errors, 0 missing asset warnings)**
  - Loaded `/Game/Maps/L_SectorB_Greybox` (`51` actors).
  - Placed and labeled `APSAudioDirector` (`PS_AudioDirector`) at `(0, 0, 200)` in the level (in addition to `APSGameMode::BeginPlay` fallback auto-spawn).
  - Saved `L_SectorB_Greybox.umap` and reloaded cleanly (`52` actors, `1` `APSAudioDirector`, zero missing references or failed load warnings).

---

## 2. Imported Audio Assets & Disk Usage

All **24 `.uasset` files** (23 procedural `USoundWave`s synthesized via `Scripts/generate_horror_audio.py` + 1 shared `USoundAttenuation`) were verified via `UnrealEditor-Cmd`:

| Asset (`Content/Audio/`) | Type | Duration | Looping | Usage |
| :--- | :--- | ---: | :---: | :--- |
| `SFX_Footstep_Walk` | `USoundWave` | 0.28s | No | Player walk footsteps |
| `SFX_Footstep_Sprint` | `USoundWave` | 0.25s | No | Player sprint footsteps |
| `SFX_Footstep_Crouch` | `USoundWave` | 0.22s | No | Player crouch footsteps |
| `SFX_Flare_Strike` | `USoundWave` | 0.85s | No | Flare ignition strike |
| `SFX_Flare_BurnLoop` | `USoundWave` | 4.00s | **Yes** | Held & thrown flare burning hiss |
| `SFX_Tracker_Beep` | `USoundWave` | 0.22s | No | Signal Tracker raise & proximity pulse |
| `SFX_Heartbeat_Loop` | `USoundWave` | 1.15s | **Yes** | Dynamic player heartbeat (Chase / stamina < 30%) |
| `SFX_Shutter_CreakSlow` | `USoundWave` | 1.80s | No | Slow rusty shutter drag |
| `SFX_Shutter_ScreechLoud` | `USoundWave` | 1.40s | No | Fast rusty shutter metallic screech |
| `SFX_SlamDoor_Bang` | `USoundWave` | 1.30s | No | Heavy bulkhead slam / raptor breach |
| `SFX_Glass_Shatter` | `USoundWave` | 1.20s | No | Emergency Flare Box glass break |
| `SFX_Breaker_ClunkHum` | `USoundWave` | 2.40s | No | Breaker terminal power restoration |
| `SFX_Extraction_Grind15s` | `USoundWave` | 15.00s | No | Extraction Bulkhead 15s hydraulic grind |
| `SFX_Extraction_Open` | `USoundWave` | 2.20s | No | Extraction Bulkhead cycle open |
| `SFX_Raptor_Step` | `USoundWave` | 0.30s | No | Velociraptor claw-click footsteps (0.92–1.08 pitch jitter) |
| `SFX_Raptor_BreathSniff` | `USoundWave` | 3.20s | **Yes** | Velociraptor breathing/sniffing (`Investigate`/`Search`/`StalkAmbush`) |
| `SFX_Raptor_LockOnHiss` | `USoundWave` | 1.60s | No | Velociraptor `SuspiciousLockOn` hiss |
| `SFX_Raptor_ChaseShriek` | `USoundWave` | 1.50s | No | Velociraptor `Chase` shriek (4s cooldown) |
| `SFX_Raptor_FlinchRecoil` | `USoundWave` | 1.20s | No | Velociraptor close-range flare flinch |
| `SFX_Raptor_DoorRam` | `USoundWave` | 1.10s | No | Velociraptor ramming closed slam door |
| `SFX_Raptor_CaptureJumpScare` | `USoundWave` | 1.80s | No | Velociraptor capture lunge roar |
| `AMB_Lab_HumDrone` | `USoundWave` | 8.00s | **Yes** | 2D Sector B facility ambient hum bed |
| `AMB_Distant_Drip` | `USoundWave` | 0.90s | No | Spatialized Sector B pipe drip emitters (8 locations) |
| `SA_PS_Spatial3D` | `USoundAttenuation` | — | — | Shared 3D spatialization (300–3500 cm falloff, 1800 Hz LPF occlusion) |

### Storage Footprint
- **`Content/Audio/` total size:** **3.2 MB** (budget: `< 30 MB`)
- **External SSD (`/Volumes/SSD-250GB`):** **94 GiB free** (`139 GiB` used / `233 GiB` total, 60% capacity)
- **Staging cleanup:** `/tmp/ps_audio_staging/` removed; no raw WAVs in repository.
- **Git LFS:** All `.uasset` and `.umap` files tracked via `.gitattributes`.

---

## 3. Controls, Gameplay & Audio Verification Summary

### Track 1 — Player Controls, Flare Carryover & Camera Feedback (`Source/PrimalSilence/Player/`)
- **Mouse Sensitivity:** Added `MouseLookSensitivity = 0.6f` (40% reduction) applied to yaw/pitch look input.
- **Streamlined Keybindings:** Removed `G` (Throw Flare = `LMB` only) and `Tab` (Signal Tracker = `Q` only). `F` strikes flare; `E` triggers non-drag (`!SupportsMouseDrag()`) interactables only.
- **LMB Hold + Drag Priority:** Pressing `LMB` while focused on a `SupportsMouseDrag()` shutter captures drag input (`OnMouseDragDelta` / `OnInteractRelease`) and prevents accidental flare throws.
- **Flare Burn Carryover:** `HeldFlareRemainingTime` ticks down from `45.0f` while held and passes directly into `APSFlareActor::LaunchFlare(Impulse, InInstigator, RemainingTime)`.
- **Global `F3` Noise Pings & Camera Feedback:** Added `RecordNoiseDebugPing`, walk/sprint head-bob, `TriggerCameraShake(Intensity, Duration)`, `TriggerCaptureJumpScare(CaptorActor)`, and `APSDebugHUD::TriggerCaptureFlash()` crimson/blackout capture flash.

### Track 2 — Spatialized Audio Core & "Uneasy Silence" (`Source/PrimalSilence/Core/`)
- `UPSAudioHelper` & `PSAudioPaths`: Null-safe loading and 2D/3D/attached-loop playback for all 23 SoundWaves + `SA_PS_Spatial3D`.
- `APSAudioDirector`: Drives `AMB_Lab_HumDrone` (2D) and 8 spatialized `AMB_Distant_Drip` emitters; smoothly ducks the facility hum from `0.55` to `0.05` over `1.5s` when the Velociraptor is in `StalkAmbush`, `SuspiciousLockOn`, or within `1200 cm` out of player LOS, restoring over `4.0s`.

### Track 3 — Interactables & Velociraptor Audio (`Source/PrimalSilence/Interactables/`, `Source/PrimalSilence/AI/`)
- **Interactables:** Updated `APSMouseDragDoor` prompt to `[Hold LMB + Drag] Open/Close Rusty Shutter`; wired all interactable SFX, `RecordNoiseDebugPing` (`DoorDrag`, `DoorSlam`, `FlareBoxBreak`, `BreakerReset`, `ExtractionGrind`), and proximity camera shakes (`APSSlamDoor` within 800 cm, `APSFlareBox` on shatter).
- **Velociraptor:** Wired stride-paced `SFX_Raptor_Step` with pitch jitter (`0.92..1.08`), attached `SFX_Raptor_BreathSniff` loop in `Investigate`/`Search`/`StalkAmbush`, `SFX_Raptor_LockOnHiss`, `SFX_Raptor_ChaseShriek`, `SFX_Raptor_FlinchRecoil`, `SFX_Raptor_DoorRam` + proximity camera shake (`<= 1200 cm`), and `SFX_Raptor_CaptureJumpScare` + `TriggerCaptureJumpScare(this)` on capture.

---

## 4. Manual Pre-Playtest Steps (Headphones Recommended)

1. **Launch UE 5.9 Editor** and open `/Volumes/SSD-250GB/Primal-Silence/PrimalSilence.uproject`.
2. **Open `/Game/Maps/L_SectorB_Greybox`** and confirm `PS_AudioDirector` appears in the World Outliner.
3. **Put on stereo headphones** (essential for judging 3D claw-click directionality, wall occlusion, and "Uneasy Silence" hum ducking).
4. **Press Play (PIE)** and verify:
   - `LMB Hold + Drag` smoothly opens the Intake Airlock rusty shutter (slow = creak, fast = screech) without throwing a held flare.
   - `F` strikes a flare (audible hiss + burn loop), holding it depletes burn time (visible in `F3`), and `LMB` throws it with remaining burn time intact.
   - `Q` toggles the Signal Tracker with audible beep + proximity pulses.
   - `E` slams bulkhead doors, shatters flare boxes, resets active breakers, and pulls the 15s extraction override.
   - When the Velociraptor stalks nearby out of sight, the lab hum ducks to near-silence so its breathing and claw clicks stand out in 3D space.
