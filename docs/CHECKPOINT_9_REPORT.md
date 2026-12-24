# Milestone 9 Checkpoint Report — Real MP3 Audio Suite, Organic 1K Deferred Decals, Tab/I/B Hotkeys, Relentless 7.5s Chase AI & Natural Sprint/Hand Dynamics

**Project:** *Primal Silence* (Unreal Engine 5.9, macOS arm64 / Metal RHI)  
**Branch:** `main`  
**Build Status:** `PrimalSilenceEditor` Mac Development — **Succeeded (0 errors, 0 project warnings)**  
**Map Re-Bake & Load Verification:** `Content/Maps/L_SectorB_Greybox.umap` — **0 MapCheck errors, 0 MapCheck warnings on load, 0 `CachedLightingPreExposure` warnings** (`TotalActors=106`, `DecalActor=19`, `PostProcessVolume=1`, `PSAudioDirector=1`, `PSRaptorCharacter=1`, `PSSlidingGlassDoor=4`, `PSLabDoor=2`, `PSMouseDragDoor=5`, `PSSlamDoor=2`, `PSBrokenGlassTrap=4`, `RecastNavMesh=1` with `AgentRadius=48.0, AgentHeight=240.0`)  
**Storage Budget:** `Content/` = **32 MB** (`Content/Audio/` = 7.0 MB, `Content/Characters/` = 20 MB, `Content/Maps/` = 428 KB, `Content/Materials/` = 4.0 MB) | `/Volumes/SSD-250GB` = **94 GiB available (60% used)**

---

## 1. Real MP3 Audio Preprocessing, UE5 Import & Surface-Aware Wiring (`Scripts/process_user_audio.py`, `PSAudioHelper.h/.cpp`, `PSPlayerCharacter.h/.cpp`, `PSRaptorCharacter.h/.cpp`)

- **Local Raw Source Exclusion:** Added `Sounds/` to `.gitignore` so raw source MP3s stay local while the processed UE5 `.uasset` SoundWaves are tracked via Git LFS.
- **Automated Audio Pipeline (`Scripts/process_user_audio.py`):**
  - Decodes all 21 user-supplied MP3 files via macOS `afconvert` to 44.1 kHz 16-bit mono WAV.
  - Applies RMS loudness normalization (`-14 dBFS` RMS with `-1.5 dBFS` peak ceiling), silence trimming, and 10 ms raised-cosine edge fades.
  - Performs smart transient-based slicing on multi-step recordings, builds a seamless equal-power crossfaded `Raptor_Rumble_Loop` (`4.06s`, `bLooping=True`), assigns `SA_PS_Spatial3D` spatial attenuation, and cleans up `/tmp/ps_user_audio_staging/`.
  - Imported **66 SoundWave `.uasset`s** cleanly: **50** in `Content/Audio/Player/` and **16** in `Content/Audio/Raptor/`.
- **Non-Repeating Randomized Audio Helpers (`PSAudioHelper.h/.cpp`):**
  - Added path tables and non-repeating randomized playback helpers: `GetRaptorRumbleLoopPath`, `PlayRandomRaptorFootstep`, `PlayRandomRaptorAmbientVocal`, `PlayRandomRaptorChaseVocal`, `PlayRandomPlayerWalk`, `PlayRandomPlayerRun`, `PlayRandomPlayerWaterStep`, and `PlayRandomPlayerMetalCrawl`.
- **Player Surface-Aware Footsteps (`PSPlayerCharacter.h/.cpp`):**
  - Wired zone-aware footstep & landing selection: `IsInMetalCrawlspaceZone()` -> metal crawl slices; `IsInWetFloorZone()` near Zone 2 breached cryo-vats `(3900, 2950)` / `(2900, 4450)` or `APSBrokenGlassTrap` -> water walk/run slices; standard concrete lab corridors -> randomized concrete/asphalt/hall walk & run slices.
- **Raptor Real Audio (`PSRaptorCharacter.h/.cpp`):**
  - Wired `PlayRandomRaptorFootstep` (walk vs. run slices), `PlayRandomRaptorAmbientVocal` (`5–11s` patrol/idle interval), `GetRaptorRumbleLoopPath()` proximity rumble loop (`< 1000 cm`), and `PlayRandomRaptorChaseVocal` (on Chase entry + `4.5–7.5s` chase bursts synced with jaw-roar animation).

### Sliced WAV Count & Duration Summary (21 MP3s -> 66 UE5 SoundWaves)

| Category | Source MP3 | Raw (s) | Mode | Slices | Output Durations |
|---|---|---:|---|---:|---|
| Player | `footstep-asphalt.mp3` | 0.42 | single | 1 | `0.23s` |
| Player | `footstep-concrete.mp3` | 0.48 | single | 1 | `0.26s` |
| Player | `footstep-generic.mp3` | 0.42 | single | 1 | `0.23s` |
| Player | `footstep-hall.mp3` | 10.87 | slice | 5 | `0.47s, 0.47s, 0.47s, 0.47s, 0.44s` |
| Player | `footstep-water.mp3` | 14.34 | slice | 5 | `0.48s` × 5 |
| Player | `footstep-grass.mp3` | 11.26 | slice | 4 | `0.45s` × 4 |
| Player | `running-3.mp3` | 3.08 | slice | 5 | `0.41s` × 5 |
| Player | `running-asphalt.mp3` | 8.10 | slice | 5 | `0.41s` × 5 |
| Player | `running-gravel.mp3` | 5.17 | slice | 5 | `0.41s` × 5 |
| Player | `running-water.mp3` | 137.76 | slice | 5 | `0.44s` × 5 |
| Player | `running_crawling-metal.mp3` | 21.79 | slice | 5 | `0.46s` × 5 |
| Player | `running-dirt.mp3` | 14.58 | slice | 4 | `0.41s` × 4 |
| Player | `running-grass.mp3` | 1.99 | slice | 4 | `0.41s, 0.41s, 0.41s, 0.36s` |
| Raptor | `footstep.mp3` | 5.11 | slice | 5 | `0.48s` × 5 |
| Raptor | `running.mp3` | 5.17 | slice | 5 | `0.42s` × 5 |
| Raptor | `roar.mp3` | 4.20 | vocal | 1 | `3.54s` |
| Raptor | `growl.mp3` | 2.18 | vocal | 1 | `2.17s` |
| Raptor | `growl-random.mp3` | 2.18 | vocal | 1 | `2.17s` |
| Raptor | `groan.mp3` | 2.62 | vocal | 1 | `2.02s` |
| Raptor | `squeal.mp3` | 2.26 | vocal | 1 | `1.33s` |
| Raptor | `rumble.mp3` | 2.23 | loop | 1 | `4.06s` (`bLooping=True`) |
| **Total** | **21 MP3s** | — | — | **66** | **50 Player + 16 Raptor `.uasset`s** |

---

## 2. Organic 1024×1024 Deferred Decals (`Scripts/create_horror_decals.py`, `Content/Materials/Decals/`, `PSSectorBLayoutActor.h/.cpp`)

- **Blocky Geometry Removed:** Deleted legacy `BloodDecalInstances`, `ClawSlashInstances`, `AddBloodSmearCluster`, `AddWallBloodStreak`, and `AddClawSlashMark` static-mesh primitives completely.
- **1K Procedural RGBA + Tangent-Space Normal Maps (17 `.uasset`s in `Content/Materials/Decals/`):**
  - 5 RGBA textures (`T_Decal_BloodSplatter_A`, `T_Decal_BloodSplatter_B`, `T_Decal_BloodDrag`, `T_Decal_ClawGouge_A`, `T_Decal_ClawGouge_B`) with verified `A=0` borders and `TA_CLAMP`.
  - 5 matching Scharr tangent-space normal maps (`*_N`, `TC_Normalmap`, `sRGB=False`, `TA_CLAMP`).
  - 2 compiled Deferred Decal master materials (`M_Decal_Blood` roughness `0.15`, `M_Decal_ClawGouge` roughness `0.78`, `MD_DEFERRED_DECAL` + `BLEND_TRANSLUCENT`, `DBM_DBUFFER_COLOR_NORMAL_ROUGHNESS` with synchronous shader compilation verification).
  - 5 Material Instance Constants (`M_Decal_BloodSplatter_A`, `M_Decal_BloodSplatter_B`, `M_Decal_BloodDrag`, `M_Decal_ClawGouge_A`, `M_Decal_ClawGouge_B`) for clean level serialization.
- **19 Real `ADecalActor`s Placed in `L_SectorB_Greybox.umap`:**
  - `SpawnFloorDecal` & `SpawnWallDecal` spawn `ADecalActor` with explicit world rotation override (`DecalComp->SetWorldRotation`, fixing UE5's `ADecalActor` CDO `-90°` component double-rotation) and editor `EnsureIsComplete()` shader warmup.
  - Placed across both breached cryo-vats (NE & SW splatters, drag trails, wall drips, claw gouges), Zone 2→3 transition archway, Intake Shutter East face, North & South Slam Doorframes, and Zone 2 North Side Lab Sliding Glass Door #1.

---

## 3. Remapped Hotkeys (`Tab`/`I`/`B`), Relentless `7.5s` Chase & `+95 cm` Vision LOS Fix (`PSPlayerController.cpp`, `PSDebugHUD.cpp`, `PSRaptorAIController.h/.cpp`, `PSRaptorCharacter.cpp`)

- **macOS-Friendly Debug Hotkeys:** Unbound `F3`/`F4`/`F5` in `PSPlayerController.cpp` and remapped:
  - **`Tab`** -> Toggle Debug HUD (`PSDebugHUD`)
  - **`I`** -> Toggle Ghost Mode (Invulnerable / Invisible to Raptor)
  - **`B`** -> Cycle Brightness Calibration (`Normal` -> `Bright` -> `Inspection`)
  - Updated all on-screen HUD legends and toast notifications in `PSPlayerController.cpp` & `PSDebugHUD.cpp`.
- **Relentless `7.5s` Chase Persistence (`PSRaptorAIController.h/.cpp`):**
  - Added `LostSightDuration = 7.5f` so the Indoraptor keeps relentlessly pursuing through corners and brief occlusions before dropping to `Investigate`.
  - Tightened `SuspiciousLockOn` to `LockOnMinDistance = 650.f` and `StillnessMaxMoveSpeed = 25.f` (only when standing/crouching still in deep shadow `IlluminationScore < 0.25f`; otherwise immediate `Chase`).
- **Low-Height & Doorway Vision LOS Fix (`PSRaptorCharacter.cpp`):**
  - Lowered primary `HasLineOfSightToActor` eye trace origin to **`+95 cm`** (down from `+155 cm`) and added a **`+45 cm -> +35 cm`** mid-torso fallback trace so crouching/low obstacles never break LOS unfairly; synced `CheckCaptureOverlap` wall-bite origin to `+95 cm`.

---

## 4. Natural Predatory Sprint Posture & Hand Dynamics (`PSRaptorCharacter.h/.cpp`)

- **Predatory Sprint Silhouette (`ApplySkeletalBonePose`, `UpdateProceduralAnimation`, `ApplyPreviewStridePose`):**
  - Lowered forward-pitched sprint spine/neck (`-22° / -16°`) with `+16°` head-level eye lock aimed directly at the prey.
  - Slightly upward counterbalance tail (`TailPitchBiasDeg = -11°`).
  - Downward-only footstep impact compression, lateral step lean, tightened `MaxFootReach2D = 96 cm`, and planted-foot floor seating guaranteeing **zero floating and zero toe clipping**.
  - Intermittent jaw-roar burst envelope synchronized with chase vocals.
- **Organic Arms & Tilted Grab Hands:**
  - Replaced stiff straight-forward arms with organic bent-elbow Patrol drift and tucked/pumping Chase arms featuring randomized `0.8–1.5s` inward-tilted grab bursts every `2–4s`.

---

## 5. Visual Verification (`docs/screenshots/*.png`, 9 × 1600×900 RGB PNGs)

All 9 inspection views were freshly captured via `Scripts/capture_inspection_views.py` (without saving the map) and visually verified:
- **`08_Indoraptor_MidStride.png` (PASS):** Confirmed lowered horizontal sprint spine/neck with level forward-locked head, upward counterbalance tail, grounded planted right foot resting flush on the wet concrete with zero floating/clipping, lifted 2-bone IK swinging left leg, and natural asymmetric arms (inward-tilted reaching grab hand + tucked opposite arm).
- **`09_Lab_Doors_Glass_Decals.png` (PASS — fixed & re-verified):** Initial capture caught a 90° double-rotation + cold-load shader fallback bug rendering solid dark-grey strips; after fixing `ADecalActor` component world rotation and DBuffer shader pre-compilation, re-capture confirmed crisp, vivid, alpha-masked crimson blood splatter with gravity drips on the left wall, 3 parallel tapered diagonal claw gouges with normal-mapped depth on the right wall, and organic floor blood splatter + drag trail beneath the translucent broken glass trap shards — **zero blocky rectangles or brown sticks**.
- **`01_Map_TopDown.png` – `07_Fixture_Glass_Detail.png`:** All verified clean with zero lighting (`+2.6 EV` preserved) or geometry regressions.
