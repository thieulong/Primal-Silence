# Checkpoint 24 Report — Level 1 Final Lock (`ResearchFacility`)

**Milestone:** 24 (Level 1 Final Lock — `ResearchFacility`)  
**Engine:** Unreal Engine 5.9 (macOS Apple Silicon, `PrimalSilenceEditor Mac Development`)  
**Build Status:** `Result: Succeeded` — **0 errors** (12.62s UBA compile after fixing `IsPlayerLookingDirectlyAtRaptor` parameter type)  
**NavMesh Verification (`/Game/Maps/ResearchFacility`):** **`48/48 VALID (100.0%)`** — ALL 22 waypoints including all **4 new Season 1 Upper Observatory waypoints** (`S1_Observatory_MidLanding`, `S1_Observatory_Center`, `S1_Observatory_EastDeck`, `S1_Observatory_WestDeck`) are 100% bidirectionally navigable from both `PlayerStart` and `Indoraptor`!  
**Interior Intrusion Audits:** **`interior_tree_violations = 0`**, **`interior_bbox_violations = 0`** (`canopy_clearance_cm = 920.0`, `79` exterior overlaps rejected at spawn)  
**Map Build Engine Warnings:** `TEXTURE STREAMING POOL OVER = 0`, `[VSM] Non-Nanite Marking Job Queue overflow = 0`, `Lumen surface cache atlas oversubscribed = 0`  
**Git Policy:** Local `git commit` ONLY (**no `git push`**). `Content/KiteDemo/` remains excluded in `.gitignore`. Original Season 1 (`Map1.umap`) and Season 2 (`ModSci_Engineer/Maps/*`) source maps untouched.

---

## 1. Lane 1 — Gaze-Triggered Chase Speed (+50%), 50% Less Eye Glow & Strict Exact-Duration Sound-Synced Mouth

- **Gaze-Triggered Chase Speed (`+50%`) (`PSRaptorCharacter.h/.cpp`, `PSRaptorAIController.h/.cpp`):**
  - Added `APSRaptorAIController::IsPlayerLookingDirectlyAtRaptor(const APSRaptorCharacter*, const AActor*)` verifying player camera view cone (`Dot(CamFwd, DirToRaptor) >= 0.64f`, ~50° half-angle) AND unobstructed `ECC_Visibility` line-of-sight from camera to raptor chest/head (`+80 cm Z`).
  - During active post-telegraph `Chase`, boosts `MaxWalkSpeed` by **+50%** (`528.f -> 792.f cm/s`) whenever the player looks directly at the charging raptor and reverts immediately to `528.f cm/s` when gaze or LOS breaks.
  - Scaled stride weight (`1.22 -> 1.38`) & step lead (`1.15x`) alongside speed-driven `GaitCycleTime` for grounded sprinting with zero foot-sliding.
  - Exposed `bIsGazeBoostedChase` / `IsGazeBoostedChase()` and updated `GetDinoStatusSubState()` to report **`CHASE (GAZE SURGE!)`** on the `[H]` Dino Status HUD.
- **50% Less Raptor Eye Glow (`PSRaptorCharacter.cpp`, `Scripts/build_jwe2_eye_emissive.py`, `M_Indoraptor_JWE2_PBR_V2`):**
  - Halved `EyeEmissiveStrength` in `EnsurePredatorEyeLensMaterial`: Patrol/Search/Investigate/Suspicious/Quadruped/Camp `26–28 -> 14.0f`, Chase/Showcase `30–32 -> 15.0f–16.0f`.
  - Re-baked `/Game/Characters/Raptor/JWE2/M_Indoraptor_JWE2_PBR_V2` with default `14.0f` while preserving the razor-sharp dark vertical slit pupil.
- **Strict Sound-Synced Mouth (Exact Clip Duration) (`PSRaptorCharacter.h/.cpp`, `PSRaptorAIController.cpp`):**
  - Clamped ALL non-vocal movement & preview states to closed/barely parted (`0°–3.0°`); disabled `OrganicJawClickTimer` random openings, disabled `ChaseSnapBite` periodic snaps, and removed mouth triggers from quiet/ambient vocals.
  - Added `GetSoundClipDuration()` reading `USoundBase::GetDuration()` so the wide balanced 45%/55% jaw opening (`46°–50°`) fires **ONLY** on **`Raptor_Call`**, **`Raptor_Hiss`**, **`Raptor_Scream`**, **`Raptor_Screech`** (plus Capture jumpscare bites) for the exact clip duration.

---

## 2. Lane 2 — +80% Louder "Access Granted" Audio & Enlarged In-Game HUD Text

- **+80% Louder "Access Granted" Card-Swipe Audio (`PSEscapeDoor.cpp`, `PSAudioHelper.h/.cpp`):**
  - Boosted `UnlockDoor()` `PlayAccessGrantedAudio` volume `1.10f -> 1.98f` (+80%) and added a crisp dual-layer spatial + 2D confirmation blend (`PlaySound2D` at `~1.78f`) so `"Access Granted"` is unmistakably loud and clear on card swipe.
- **Scaled Up All In-Game Text & Font Sizes (`PSDebugHUD.cpp`, `PSDinoGymHUD.cpp`):**
  - Interact / Pickup / Flare / Tap prompts: `1.0–1.05x -> 1.48–1.52x`, wider padding (`32–36px` horiz, `16px` vert), vertical stack spacing `TextH + 22.0f`.
  - Top-Center HUD Notice Banner: `1.18x -> 1.65x` (`PadX=26, PadY=13`).
  - Bottom-Right Flare Counter & Top-Left Ghost Mode Banner: `1.15x -> 1.50x` and `1.05x -> 1.48x`; shifted `[H]` Dino Status `PanelY = 74.0f` when Ghost Mode is active (`PanelX = 772.0f` when `[Tab]` overlay is open) for zero overlap.
  - `[H]` Dino Status HUD: header `0.96x -> 1.38x`, rows switched to sharper `MediumFont` at `1.32x`, `PanelW: 340 -> 480`, `LineH: 19 -> 28`, value column X-offset `114 -> 172`.
  - Win / Death End-Screen: Title `2.0x -> 3.0x`, Subtext `1.2x -> 1.85x`.
  - `[Tab]` Debug Overlay & `PSDinoGymHUD`: `1.0x -> 1.28x` (`LineHeight: 16 -> 22`, `PanelW: 540 -> 740`; Gym `1.50x` prompts).

---

## 3. Lane 3 — Restored `S1_NorthHall (08)` West Window Wall & Flat Floor, Red-Lit Dark Grey Steam, More/Longer/Curved Claw Marks & Upper Observatory Patrol

- **Restored `S1_NorthHall (08)` West Window Wall & Flat Floor (`Scripts/build_scifi_combined_map.py`):**
  - Reverted M22/M23 West-window & `Win_Post_A` deletion blocks so the Season 1 West window bay/frames/mullions are 100% intact.
  - Disabled collision strictly on protruding floor-level sills/ramps/trim in `X=[1950..2950], Y=[-4500..-2650]` and aligned `S1_NavFloor_NorthHall` flat at exact corridor floor `top Z = 10.0 cm` (`set_actor_hidden_in_game(True)` + `set_visibility(False, True)`).
- **Darker Grey Steam Lit by Red Tunnel Lights (`Scripts/build_scifi_combined_map.py`, `Source/PrimalSilence/Environment/PSSteamVent.cpp`):**
  - Rebuilt `/Game/Materials/M_PS_SteamPuff` as `MSM_DEFAULT_LIT` + `TLM_VOLUMETRIC_DIRECTIONAL` with dark smoky grey `SmokeColor = (0.24, 0.26, 0.28)` -> `MP_BASE_COLOR` and subtle `SmokeColor * 0.04` -> `MP_EMISSIVE_COLOR` so steam naturally absorbs deep red tunnel lighting and never glows white.
- **More, Longer & Curved Claw Marks (`Scripts/build_blood_trails_m17.py`, `Scripts/build_scifi_combined_map.py`):**
  - Kept ALL blood decals (`124` blood decals) untouched; lengthened `T_PS_ClawMarks` / `T_PS_ClawMarks_B` and added 2048×2048 `NeverStream=True` curved-arc variant `T_PS_ClawMarks_Curved` / `T_PS_ClawMarks_Curved_N` -> `M_PS_ClawMarks_Curved`.
  - Expanded claw placements across S1, Tunnels, S2, and Upper Observatory to **`64`** total (`1.75x–2.35x` longitudinal stretch) mixing straight + curved slashes (`total_decals = 188`).
- **Raptor Patrols Upper Observatory (`Scripts/build_scifi_combined_map.py`):**
  - Raised `PS_Combined_NavMeshBoundsVolume` to `Z=[-950..+2250]`, cleared East Stairwell trim nav blockers, and added 4 Upper Observatory waypoints (`S1_Observatory_MidLanding`, `S1_Observatory_Center`, `S1_Observatory_EastDeck`, `S1_Observatory_WestDeck`) — all verified **`48/48 VALID (100.0%)`**.

---

## 4. Phase 4 Visual QA Screenshots (`Saved/Screenshots/Milestone24/`)

All 5 `1600×900` 24-bit opaque PNGs captured read-only (`Scripts/capture_m24_views.py`, zero `.umap` saved) and visually verified:
1. `91_M24_S1_NorthHall08_RestoredWestWindow_FlatFloor.png` — `S1_NorthHall (08)` confirming the fully restored West window wall/mullions and flat floor junction.
2. `92_M24_Tunnel14_16_RedLitDarkGreySteam.png` — Tunnel 14–16 red-lit atmosphere showing long curved-arc floor claw marks and `APSSteamVent` corridor.
3. `93_M24_LongAndCurvedClawMarks.png` — Close-up in Tunnel 14–15 confirming the new lit `M_PS_SteamPuff` mist rendering and surrounding corridor details.
4. `94_M24_JWE2_Subtle50PctYellowEyes_ClosedMouth.png` — Dark close-up confirming 50% subtler golden-yellow eye glow (`14.0`) with crisp dark vertical slit pupil and neutral closed/barely-parted mouth.
5. `95_M24_EnlargedHUD_DinoStatus_Prompts.png` — Enlarged Milestone 24 HUD (`[H]` Dino Status showing `CHASE (GAZE SURGE!)` & `792 cm/s`, `[X]` Ghost Mode, top-center notice banner, stacked `[R]`/`[G]`/`[F]` prompts, flare counter, zero overlaps) over Exit Hall curved claw marks.
