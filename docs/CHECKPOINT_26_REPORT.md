# Checkpoint 26 Report — Level 1 Final Polish + Map 2 Kickoff (T-Rex in DinoGym & Redwood Inspection)

**Milestone:** 26 (Level 1 Final Polish + Map 2 Kickoff)  
**Engine:** Unreal Engine 5.9 (macOS Apple Silicon, `PrimalSilenceEditor Mac Development`)  
**Build Status:** `Result: Succeeded` — **0 errors** (14.98s UBA compile including new `PSTRexCharacter.h/.cpp` and updated `PSDinoGym*`)  
**NavMesh Verification (`/Game/Maps/ResearchFacility`):** **`48/48 VALID (100.0%)`** (`RuntimeGeneration=Static`, all 4 Upper Observatory waypoints + all ground waypoints 100% valid)  
**Interior Intrusion Audits:** **`interior_tree_violations = 0`**, **`interior_bbox_violations = 0`** (`canopy_clearance_cm = 920.0`, `79` exterior overlaps rejected at spawn)  
**Map Build Engine Warnings:** `TEXTURE STREAMING POOL OVER = 0`, `[VSM] Non-Nanite Marking Job Queue overflow = 0`, `Lumen surface cache atlas oversubscribed = 0`  
**Git Policy:** Local `git commit` ONLY (**no `git push`**). Added `Content/Redwood/` (`2.1 GB` Fab pack) to `.gitignore` alongside `Content/KiteDemo/`. Original Season 1 (`Map1.umap`) and Season 2 (`ModSci_Engineer/Maps/*`) source maps untouched.

---

## 1. Lane 1 — Level 1 Final Polish (Patrol Snarl, 30% Dimmer Eyes, More Frequent Steam, +30% Louder Flare Taps & Bigger HUD)

- **Slightly Open Mouth in Patrol & Bent-Down (`PSRaptorCharacter.cpp`):**
  - Replaced `0°` shut mouth in Patrol (4-legged & 2-legged) and Bent-Down Camping with a menacing slightly-parted snarl **`7.5° ± 0.8°`** from the `+32°` shut baseline (`ApplyPreviewQuadrupedPose`, `ApplyPreviewCuriousPose`, `ApplyPreviewBentDownCampPose` synced to `7.5°`).
  - Loud vocals (`Raptor_Call`, `Raptor_Hiss`, `Raptor_Scream`, `Raptor_Screech`) and Capture bites still open wide (`46°–52°`, 45% upper / 55% lower) for exact `USoundBase::GetDuration()` before smoothly returning to `~7.5°`.
- **30% Less Bright Predator Eyes (`PSRaptorCharacter.h/.cpp`, `Scripts/build_jwe2_eye_emissive.py`, `M_Indoraptor_JWE2_PBR_V2`):**
  - Reduced `EyeEmissiveStrength` by 30%: Idle/Patrol/Search/Investigate/Suspicious/Bent-Down `6.8f -> 4.75f`, Chase/Showcase `7.8f -> 5.45f`; re-baked `M_Indoraptor_JWE2_PBR_V2` with `4.75` default and razor-sharp vertical slit pupil.
- **More Frequent Tunnel Steam (`PSSteamVent.h`):**
  - Shortened `MinInterval` `8.0f -> 4.5f`, `MaxInterval` `18.0f -> 10.0f`, initial `CooldownTimer` `5.0f -> 2.5f`.
- **+30% Louder Flare Surface Tapping (`PSPlayerCharacter.cpp`, `PSAudioHelper.cpp`):**
  - Boosted `HandleTapSurface()` `LevelVolumes` by +30%: `{ 1.56f, 1.79f, 2.03f, 2.26f, 2.50f }` + crisp 2D confirmation blend (`VolumeMultiplier * 0.55f`) in `PlayFlareTapSurfaceSound()`.
- **Bigger HUD Text (`PSDebugHUD.cpp`):**
  - Scaled all HUD fonts ~35–40% larger with expanded backdrops & spacing: Interact/Pickup/Swipe `2.00f`, Ignite `1.95f`, Tap Cue `2.02f` (`TextH + 26.f` vertical gap), Top Notice Banner `2.20f`, Bottom-Right Flare Counter `1.98f`, Top-Left Ghost Mode `1.95f`, `[H]` Dino Status HUD header `1.85f` / rows `1.75f` (`PanelW = 640`, `LineH = 36`, value X `225`, `PanelY = 92`), Win/Death Title `3.60f` / Subtext `2.30f`, `[Tab]` Debug Overlay `1.55f` (`LineHeight = 28`, `PanelW = 900`).

---

## 2. Lane 2 — Start-Area Blood Cleanup, 2 Invisible Start Window Shields & Redwood Forest `Demo_Map` Inspection

- **Cleaned Up Start-Area Blood (`Scripts/build_scifi_combined_map.py`):**
  - Removed cluttered floor/seam blood decals inside `S1_SouthEntry` (`Y < -9200`), shifted first `long_drag_trails` entry north to `Y=-9150`, and placed 1 clean mid-wall blood decal (`Y=-9680, Z=150 cm`) clear of the floor-wall seam alongside 2 crisp mid-wall claw marks (`total_decals = 166`: `122` blood, `44` claws).
- **2 Invisible Start-Area Window Shields (`Scripts/build_scifi_combined_map.py`):**
  - Added truly hidden (`set_actor_hidden_in_game(True)` + `set_visibility(False, True)`, `BlockAll`, `CanEverAffectNavigation=False`) collision shields flush across both `PlayerStart` side window bays:
    - `PS_StartWinShield_West`: `(1955.0, -10200.0, 235.0)`, `scale=(0.20, 18.4, 5.0)`
    - `PS_StartWinShield_East`: `(2825.0, -10200.0, 235.0)`, `scale=(0.20, 18.4, 5.0)`
- **Redwood Forest `/Game/Redwood/Maps/Demo_Map` Inspection (`Scripts/inspect_redwood_map.py`):**
  - **Dimensions:** **`504.0m × 504.0m` (`0.50 km × 0.50 km`)**, `Z_Span = 25.3m` (`1` Landscape, `1` FoliageActor, `34` actors, **`trex_count = 0`**).
  - **Shader Audit:** `168` Redwood assets (`6` materials, `17` material instances, `19` level-used materials), **`shader_issues = 0`** in UE 5.9.
  - **Walk-Around Prep:** Verified `PlayerStart` at `(5394.1, -289.9, 181.9)` and set `WorldSettings.default_game_mode = /Script/PrimalSilence.PSGameMode` (zero T-Rex added, foliage/layout untouched).

---

## 3. Lane 3 — Map 2 Kickoff: T-Rex Import, Wet-Skin PBR, `APSTRexCharacter` & 12-Key `DinoGym` Showcase

- **T-Rex GLB Import & Wet-Skin PBR (`Scripts/import_trex_turok.py`, `/Game/Characters/TRex/`):**
  - Imported `Models/t-rex-turok/source/t-rex 2.glb` -> `/Game/Characters/TRex/SK_TRex_Turok` (`63` bones; native bounds `379.91 × 1577.01 × 514.78 cm`), all **`70`** embedded `UAnimSequence` clips, and wet rain-ready PBR material `/Game/Characters/TRex/M_TRex_Turok_Wet` (`1024×1024` Albedo + Normal boosted `1.35x`, albedo-modulated wet roughness `0.24..0.36`, `Specular=0.68`).
- **Reusable `APSTRexCharacter` & 12-Key `DinoGym` Showcase (`PSTRexCharacter.h/.cpp`, `PSDinoGymBuilder.cpp`, `PSDinoGymPlayerController.h/.cpp`, `PSDinoGymHUD.cpp`):**
  - Scaled `1.01f` (**`5.20 m`** apex height), grounded flush (`Radius=115, HalfHeight=220`), loads 25 key `UAnimSequence` clips, drives roaming orbit + proximity footstep camera shakes, and implements all **12 interactive keys**: `1` Patrol Walk, `2` Slow Stalk Low, `3` Sprint/Chase, `4` Search/Investigate, `5` Scan L/R/Fwd, `6` Apex Roar, `7` Bite/Lunge, `8` Kill/Thrash, `9` Smash/Headbutt, `0` Stunned/Flinch, `-` Camping/Ambush Wait, `=` Sleeping/Resting (grounded final frame of `long_death` + rhythmic breathing).
  - Rebuilt `/Game/Maps/DinoGym` spawning BOTH `APSTRexCharacter` (center showcase pad, default active) and `APSRaptorCharacter` (offset cleanly to side pad), with `[T]` toggling active dinosaur and `[M]` toggling Roam/Treadmill.

---

## 4. Phase 4 Visual QA Screenshots (`Saved/Screenshots/Milestone26/`)

All 4 `1600×900` 24-bit opaque PNGs captured read-only (`Scripts/capture_m26_views.py`, zero `.umap` saved) and visually verified:
1. `99_M26_Indoraptor_SlightlyOpenMouth_30PctDimmerEyes.png` — Bright side profile + darkened 3/4 close-up confirming Patrol slightly-parted `~7.5°` menacing snarl AND 30% dimmer (`4.75`) golden slit-pupil eyes with the massive T-Rex towering behind it in DinoGym.
2. `100_M26_StartArea_CleanedBlood_And_EnlargedHUD.png` — `PlayerStart` opening room confirming cleaned start-area blood (zero floor-seam clutter) + enlarged M26 HUD (`[H]` Dino Status `PanelW=640`, `2.0x` prompts, `1.98x` flare counter, zero overlaps).
3. `101_M26_TRex_DinoGym_Showcase.png` — `SK_TRex_Turok` rendered at `5.20 m` apex scale on the 8m×8m DinoGym showcase pad with glossy wet-skin PBR sheen + enlarged 12-key T-Rex showcase legend.
4. `102_M26_Redwood_DemoMap_Overview.png` — `/Game/Redwood/Maps/Demo_Map` loaded cleanly in UE 5.9 (`shader_issues=0`, `trex_count=0`, `504m × 504m`, ready for live Editor walk-around inspection).
