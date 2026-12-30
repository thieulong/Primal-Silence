# Checkpoint 20 Report — Clean Interior Purge, Dark Red Tunnel 14–16 & Exit Floor Fix, Wide-Region Flickers, Pure Long Blood Trails, 60% Corner Camping + 3–5s Stare-Down, [H] Dino Status HUD, New Call/Screech Audio, Grounded Quadruped Hands, Radar Tablet Upgrade & OMNY Card Reader

**Milestone:** 20  
**Engine:** Unreal Engine 5.9 (macOS Apple Silicon, `PrimalSilenceEditor Mac Development`)  
**Build Status:** `Result: Succeeded` — **0 errors** (17.47s UBA compile)  
**NavMesh Verification:** **`40/40 VALID (100.0%)`** (`AgentRadius=62`, `AgentHeight=300`, `AgentMaxSlope=46`)  
**Git Policy:** Local `git commit` ONLY (**no `git push`**). `Content/KiteDemo/` remains excluded in `.gitignore`. Original Season 1 (`Map1.umap`) and Season 2 (`ModSci_Engineer/Maps/*`) source maps untouched.

---

## 1. Lane 1 — C++ AI Camping/Stare-Down, `[H]` Dino HUD, Audio Routing, Grounded Quadruped Hands, Radar Tablet & Card Reader

- **60% Patrol Corner/Entrance Bent-Down Camping (10s) + 3–5s Stare-Down (`PSRaptorAIController.h/.cpp`):**
  - Added `StartPatrolCornerCamp()` (`PatrolCornerCampChance = 0.60f`, `PatrolCornerCampDuration = 10.0f`, cooldown `18.0f–25.0f`s), facing down the corridor/doorway in bent-down posture (`SetBentDownCamp(true, LookTarget, true)`).
  - Added `TickStareDown()` and bent-down LOS interception in `OnPlayerSpotted()`: when `bIsBentDownCamping` is active and non-Ghost player LOS is acquired outside point-blank (`280 cm`), holds bent-down glare (`bIsStaringDownPlayer = true`, `StareDownTimer = FRandRange(3.0f, 5.0f)`) with low growl before erupting with `Raptor_Screech` into full `Chase`.
  - Exposed HUD getters: `GetDinoStatusSubState()`, `IsBentDownCamping()`, `IsStaringDownPlayer()`, `GetCampOrStareRemainingTime()`, `HeardPlayerRecently(FString&, float&)`, `IsChasingPlayer()`, `GetCurrentTargetOrLastKnownLocation()`.
- **Top-Left Dinosaur Status HUD toggled with `[H]` (`PSPlayerController.h/.cpp`, `PSDebugHUD.h/.cpp`):**
  - Bound `EKeys::H` to `APSDebugHUD::ToggleDinoStatusHUD()` (independent of `[Tab]`, defaults OFF).
  - Renders a dark translucent tactical panel in the top-left (offset cleanly below `[X] GHOST MODE` when active) showing `DINO STATUS [H]`, Mode/State + live countdown, Posture, Sees Me, Hears Me (tag + age), Chasing Me, Distance, Speed, and Flinching/Ghost Mode.
- **Audio Routing (`PSAudioHelper.h/.cpp`, `PSRaptorCharacter.h/.cpp`, `PSRaptorAIController.cpp`):**
  - Registered `PSAudioPaths::Raptor_Call` (`/Game/Audio/Raptor/Raptor_Call.Raptor_Call`).
  - Spot & Chase-Start plays **ONLY** `Raptor_Screech` (`PlayRaptorScreech()` / `PlayChaseStartScreech()`).
  - Roars pick **50/50 randomly** between `Raptor_Scream` and `Raptor_Call` (`PlayRaptorRoarRandom()`).
- **Grounded 4-Legged Indoraptor Hands (`PSRaptorCharacter.cpp`):**
  - Tuned quadruped torso drop (`QuadDropCm = 42.f * (IndoraptorMeshScale / 2.83f)`, `DesiredPitch = -16.f`, `DesiredSpinePitch = -19.f`) and `SolveQuadrupedalArmIK()` (`WristHeightAboveFloor = 0.65f * Scale`, `70°` wrist dorsiflexion, palm floor-seat to `GroundZ + 0.3f`) consistently across live quadruped prowl/stalk and `ApplyPreviewQuadrupedPose()` (1:1 DinoGym parity).
- **Upgraded First-Person Radar Tablet (`PSSignalTrackerComponent.h/.cpp`):**
  - Dark weathered gunmetal/anodized titanium housing (`Metallic=0.72, Roughness=0.38`), procedural side grip rails, 4 corner bolts, pulsing red/amber power LED, and dark CRT phosphor-green-cyan screen with scanlines, concentric rings, 10-line sweep trail, and unobstructed top-right header.
- **OMNY Card Reader & LED Logic (`PSEscapeDoor.h/.cpp`):**
  - Loads `/Game/Props/CardReader/SM_OMNYCardReader` via `ResolveCardReaderMeshes()`, auto-scaled to ~38 cm wall-mounted height.
  - Status LED stays **solid RED** (`AttenuationRadius = 160 cm`) while locked/idle and turns **glowing GREEN ONLY** when `UnlockAndOpen()` / `UnlockDoor()` is triggered by swiping the Access Card.

---

## 2. Lane 2 — Silence-Trimmed `call.mp3`, Handprint-Free Pure Blood Trails & Card Reader GLB Import

- **Raptor Vocal Audio (`Scripts/import_m18a_audio.py`, 18/18 imported, 0 failed):**
  - `Raptor_Call` (`call.mp3`): trimmed `5.02s` of leading silence (`raw_onset=5053.5ms` -> **`trimmed_onset=30.0ms`** `< 50ms`), `dur=6.870s`, `RMS=-14.17 dBFS`, `Peak=-0.50 dBFS`.
  - `Raptor_Scream`: `trimmed_onset=30.0ms`, `dur=2.051s`, `RMS=-16.57 dBFS`, `Peak=-0.50 dBFS`.
  - `Raptor_Screech`: `trimmed_onset=30.0ms`, `dur=2.215s`, `RMS=-16.56 dBFS`, `Peak=-0.50 dBFS`.
  - Preserved M19 boosted `Raptor_Footstep_01..03` and `Player_Footstep_Concrete`.
- **Pure Handprint-Free 2K Blood Trails (`Scripts/build_blood_trails_m17.py`):**
  - Removed all palm & finger handprints from `paint_blood_trail`; replaced `M_PS_BloodTrail` with thick, heavy dark dried-crimson continuous smeared blood drag streaks (`alpha=0.90–0.98`, `G > B`, zero handprints, zero splatter dots).
  - `2K_TEXTURE_AUDIT`: `16` textures, `all_2048=true`, `all_never_stream=true`, all 5 decal materials compiled & warmed.
- **OMNY Card Reader GLB Import (`Scripts/import_card_reader_m20.py`):**
  - Imported `Models/lab-assets/card-reader/OMNYcard reader.glb` into `/Game/Props/CardReader/SM_OMNYCardReader` (32 sub-meshes combined, 350 triangles, 7 material slots, local bounds `124.00 × 113.73 × 223.00 cm`).

---

## 3. Lane 3 — Interior Rock Purge, Dark Red Tunnel 14–16, Exit Floor Fix, 6 Wide Flickers & 10–18 m Pure Blood Trails

- **Full World-AABB Interior Rejection (`Scripts/build_scifi_combined_map.py`):**
  - Enforced `get_actor_bounds(False)` overlap rejection against all 10 facility interior AABBs (`40` exterior overlaps rejected at spawn): **`interior_bbox_violations = 0`** across `168` `PS_Forest_*` actors (`93` trees, `16` rocks/cliffs, `59` foliage; `interior_tree_violations = 0`).
  - Removed oversized `SM_Boulder05a` mounds from Tunnel 14–16; replaced with `82` low-profile edge props (`max top Z <= floor_z + 14 cm`).
- **Tunnel 14–16 Dark Ground + Red/Spinning Lights + Exit Door Dark Floor:**
  - Created & saved `/Game/Materials/M_PS_DarkSoilFloor` (`(0.055, 0.048, 0.040)`, roughness `0.88`) and `/Game/Materials/M_PS_DarkForestGrass` (`(0.035, 0.075, 0.032)`, roughness `0.85`, two-sided) for the 40 tiled floor squares and low edge tufts.
  - Dimmed `38` Tunnel 14–16 native white lights by 90% + red tint; added `6` deep red ceiling SpotLights and `3` spinning red `RotatingBeacon` actors (`Y = 650, 1750, 2850`).
  - Stripped remaining snow/ice/white grid actors and overrode `32` Exit Door / Engineering Bay bright floor meshes with `/Game/Materials/M_PS_DarkLabWall`.
- **6 Wide-Region Flickers & Darker Overall Facility:**
  - Reduced `FlickeringCeiling` from `15` to **`6`** (`base_intensity=22.0 cd`, `attenuation_radius=2100.0 cm`), dimmed steady ceiling SpotLights by 45%, lowered `PS_Ambient_SkyLight` to `0.18` and `AutoExposureBias` to `2.4`.
- **Ultra-Long Pure Blood Trails:**
  - Scattered `229` decals (`183` blood including `116` chained `10.2–18.0 m` pure drag trail segments + rich origin/mid/terminus blood pools, `46` dark claw marks).

---

## 4. Phase 4 Audits & Visual Verification Screenshots (`docs/screenshots/`)

- **NavMesh Matrix:** **`40/40 VALID (100.0%)`**
- **Interior Intrusion Audits:** **`interior_tree_violations = 0`**, **`interior_bbox_violations = 0`**
- **Map Build Engine Log Audit:** `TEXTURE STREAMING POOL OVER = 0`, `VSM Marking Job Queue overflow = 0`, `Lumen surface cache atlas oversubscribed = 0`.
- **Captured Verification Screenshots (`1600×900`):**
  1. `docs/screenshots/68_M20_Tunnel14_16_ClearDarkRedSpinningLights.png` — Zero blocking rocks, clear sightline, dark earthy ground, deep red lighting & spinning red beacons.
  2. `docs/screenshots/69_M20_ExitDoor_NoSnow_OMNYCardReaderRedLED.png` — Zero snow floor around Exit Door, imported `SM_OMNYCardReader` mounted with small solid RED idle LED.
  3. `docs/screenshots/70_M20_UltraLongPureBloodTrail_And_Pools.png` — Long pure dark dried-crimson blood trail and pools with zero handprints.
  4. `docs/screenshots/71_M20_DarkFacility_LargeRegionFlicker.png` — Darker facility corridor lit by wide-radius (`2100 cm`) flickering light.
  5. `docs/screenshots/72_M20_Indoraptor_Quadruped_GroundedHands.png` — DinoGym side profile confirming front hands/palms sit flush on the exact same ground level as hind feet.
