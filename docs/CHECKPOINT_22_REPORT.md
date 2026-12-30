# Checkpoint 22 Report — Level 1 Final Polish & Sign-Off

**Milestone:** 22 (Level 1 Final Polish & Sign-Off)  
**Engine:** Unreal Engine 5.9 (macOS Apple Silicon, `PrimalSilenceEditor Mac Development`)  
**Build Status:** `Result: Succeeded` — **0 errors** (17.84s full M22 UBA compile including `PSSteamVent.h/.cpp`; 3.46s final incremental compile)  
**NavMesh Verification:** **`40/40 VALID (100.0%)`** (`AgentRadius=62`, `AgentHeight=300`, `AgentMaxSlope=46`)  
**Interior Intrusion Audits:** **`interior_tree_violations = 0`**, **`interior_bbox_violations = 0`** (`canopy_clearance_cm = 920.0`, `76` exterior overlaps rejected at spawn)  
**Map Build Engine Warnings:** `TEXTURE STREAMING POOL OVER = 0`, `[VSM] Non-Nanite Marking Job Queue overflow = 0`, `Lumen surface cache atlas oversubscribed = 0`  
**Git Policy:** Local `git commit` ONLY (**no `git push`**). `Content/KiteDemo/` remains excluded in `.gitignore`. Original Season 1 (`Map1.umap`) and Season 2 (`ModSci_Engineer/Maps/*`) source maps untouched.

---

## 1. Lane 1 — +10% Bulkier JWE2 Indoraptor, Shining Yellow Predator Eyes, 50% Less Running Lean + Head-Up Chase, Balanced Upper/Lower Jaw & 2-Legged Call Gate

- **+10% Bulkier JWE2 Indoraptor (`PSRaptorCharacter.h/.cpp`):**
  - Scaled `IndoraptorMeshScale`: `0.95f -> 1.045f` (`+10%`, ~`3.44 m` standing height) and `IndoraptorMeshScale3D`: `(0.95, 0.98, 0.95) -> (1.045, 1.10, 1.045)` for muscular lateral bulk while scaling all stride/IK ratios (`ScaleRatio`, `FootLateralOffset`, `NeutralForward`, `QuadDropCm`, `CampDropCm`) proportionally so hind feet and 4-legged front palms stay dead-flush on `GroundZ`.
- **Iconic Shining Yellow Predator Eyes (`PSRaptorCharacter.cpp`):**
  - Scaled `LeftPredatorEyeLens` & `RightPredatorEyeLens` on `def_eye_joint_L_079` / `def_eye_joint_R_086` (`0.034f -> 0.044f`) slightly proud of the cornea.
  - Added `EnsurePredatorEyeLensMaterial(float EmissiveStrength)` driving bright predator gold-yellow `FLinearColor(1.0f, 0.80f, 0.06f, 1.f)` at `EmissiveStrength = 28.0f` default / `32.0f` in Chase across `BeginPlay`, `OnAIStateChanged`, and all `ApplyPreview*Pose()` methods.
- **50% Less Running Lean + Head Up, Eyes Locked & Wide-Open Mouth (`PSRaptorCharacter.h/.cpp`):**
  - Halved running/chasing left-right body lean: `StrideRollAmp: 8.5 -> 4.2`, `BankScale: 0.065 -> 0.0325`, `MaxBankDeg: 10.5 -> 5.2`, roll clamp `±12.5 -> ±6.2`, `RunRollDamp: 0.72 -> 0.50`, `PelvisRoll: 5.2 -> 2.8`, `LateralShiftY: 2.6 -> 1.4`.
  - Lifted Chase neck/head up (`BodyPitch = -11°`, `SpinePitch = -22°`, `NeckPitch = +14°`, `HeadLevelComp = +24°`), added live player eye/gaze lock-on (`±38°` yaw, `-8°..+22°` pitch), and held mouth wide open (`44–50°`).
  - Exposed `UFUNCTION(BlueprintCallable) void ApplyPreviewChaseRunPose(float GaitPhase = 0.25f)` for DinoGym QA verification.
- **Balanced Upper + Lower Jaw Opening (~45% / ~55%) (`PSRaptorCharacter.cpp`):**
  - Universal balanced split in `ApplySkeletalBonePose`: pitches upper skull (`def_c_head_joint_071`) UP by `+45%` and hinges lower jaw (`def_c_jaw_joint_072`) DOWN by `-100%` relative to the lifted skull (`+45%` upper / `-55%` net lower gape) across all roars, screeches, chases, jumpscare, and showcase poses.
- **Patrol `Raptor_Call` Strictly 2-Legged Only (`PSRaptorCharacter.cpp`):**
  - Gated `Raptor_Call` in `UpdateAmbientVocalizations` and `TriggerAmbientRoar` strictly on `!IsQuadrupedStance()`.

---

## 2. Lane 2 — Anti-Wall-Camp Loop Fix, 2-Legged Call Gate, +10% Mouse Sensitivity, -10 cm Player Height (Same Eye/FOV), [R]/[G]/[F] Remap & Instant Flare Smoke

- **Fixed `< 10m` Unseen/Unheard Bent-Down Camp Infinite Loop (`PSRaptorAIController.cpp`):**
  - `NearbyHidingAmbush` now requires actual Line-of-Sight (`bCurrentlySeesPlayer`) OR recently heard noise (`<= 5.0s` ago) — never camps blindly through solid tunnel walls.
  - Enforced `>= 60–80s` cooldowns (`NearbyHidingAmbushCooldown = 65–80s`, `PatrolCornerCampCooldown = 60–75s`) and forced `LeaveToDistantZonePatrol(..., 2000.f / 2500.f)` after camping so the raptor never loop-camps the same area.
- **Patrol `Raptor_Call` 2-Legged Gate (`PSAudioHelper.h`, `PSRaptorAIController.cpp`):**
  - Removed `Raptor_Call` from generic 4-legged `Raptor_PatrolVocals[]`; triggers selectively during 2-legged `StartPatrolLookAroundPause()` bipedal stand-up scans / bipedal roars.
- **Mouse Sensitivity `+10%` (`PSPlayerCharacter.h`):**
  - Updated `MouseLookSensitivity` from `0.3375f` to **`0.37125f`**.
- **Player Physical Height `-10 cm` with Identical Eye Height & FOV (`PSPlayerCharacter.h/.cpp`):**
  - Reduced standing `CapsuleHalfHeight` from `88.0f` to **`83.0f`** (`176 cm -> 166 cm`) for clean tunnel clearance; offset `StandingCameraHeight`, `CurrentCameraEyeZ`, and `BaseEyeHeight` upward by `+5.0f` (`64.0f -> 69.0f`) preserving exact `152 cm` world eye height and `90°` FOV.
- **Remapped Controls (`R` = Interact, `G` = Unified Pick Up & Throw, `F` = Light Flare) (`PSPlayerCharacter.cpp`, `PSPlayerController.cpp`, `PSDebugHUD.cpp`, `Interactables/*.cpp`):**
  - Mapped `InteractAction` to `EKeys::R` (with `RestartRun` on `EKeys::R` gated strictly to `MatchState != Playing`, `bConsumeInput = false`).
  - Removed `EKeys::T`; unified `EKeys::G` (`PickupFlareAction`) to pick up focused items or hold/release to throw a held flare; `EKeys::F` exclusively lights flares.
  - Updated `PSDebugHUD.cpp` and all 7 interactable prompt files (`PSEscapeDoor`, `PSBreakerTerminal`, `PSExtractionBulkhead`, `PSFlareBox`, `PSLabDoor`, `PSSlamDoor`, `PSSlidingGlassDoor`) to `[R]` / `[G]` / `[F]`.
- **Instant Flare Smoke on First Ground Contact (`PSFlareActor.cpp`):**
  - Switched smoke visibility & emission gating from `bHasSettled` to `bHasLanded`, activating `SmokePuffMeshes` immediately inside `OnFlareHit()` upon first ground contact.

---

## 3. Lane 3 — Tunnel Steam-Pipe Fog Spikes (`APSSteamVent`), Seamless Blood Trails + Thick Piles, Clean Window Exterior & Clean Steel Exit Hall

- **Tunnel Steam-Pipe Fog Spikes (`Source/PrimalSilence/Environment/PSSteamVent.h/.cpp`, `Scripts/build_scifi_combined_map.py`):**
  - Created lightweight `APSSteamVent` actor firing staggered pressurized cool white-grey `(0.78, 0.85, 0.90)` hot-steam bursts (`MinInterval=8–18s`, `BurstDuration=2.5–4.0s`) via 14 movable translucent `/Game/Materials/M_PS_SteamPuff` puff cards + spatialized steam hiss SFX, with `UFUNCTION(BlueprintCallable) void ForceSteamBurstPreview()`.
  - Spawned **`8` `APSSteamVent` actors** (`NoCollision + NoNav`) mounted flush on ceiling/wall pipes inside Tunnels `09–12` (4) and `14–16` (4).
- **Connected Organic Blood Trails + Thick Crimson Blood Piles (`Scripts/build_blood_trails_m17.py`, `Scripts/build_scifi_combined_map.py`):**
  - Rebuilt `paint_blood_trail()` with multi-scale noise-warped 4-side organic edge feathering (zero rectangular-stamp edges).
  - Scattered `168` decals (`124` rich dark crimson blood piles & deeply overlapping seamless trails, `44` claw marks; `138` floor, `30` wall).
- **Zero Wall-Clipping Trees & Clean Window Exterior (`Scripts/build_scifi_combined_map.py`):**
  - Raised `CANOPY_CLEARANCE_CM` `750 -> 920 cm` and interior AABB branch margin `20 -> 140 cm` (`interior_tree_violations = 0`, `interior_bbox_violations = 0`, `76` exterior overlaps rejected).
  - Replaced one-sided cliffs with 360° closed solid `SM_MountainRock_Closed` and `SM_LargePlainsBoulder002` formations (`total_forest_actors = 417`: `273` trees, `54` rocks/boulders, `90` foliage).
- **Fixed Exit Hall Striped Wall/Floor Artifact (`Scripts/build_scifi_combined_map.py`):**
  - Disabled louver-stripe shadow casting on Exit Hall / EngBay North lights and built uniform dark brushed steel `/Game/Materials/M_PS_ExitHallSteel` for `PS_ExitHall_DarkMetalFloor`.

---

## 4. Phase 4 Visual QA Screenshots (`Saved/Screenshots/Milestone22/`)

All 6 `1600×900` 24-bit opaque PNGs captured read-only (`Scripts/capture_m22_views.py`, zero `.umap` saved) and visually verified:
1. `79_M22_JWE2_Bulk10_YellowGlowingEyes_BalancedJaw.png` — +10% bulkier JWE2 Indoraptor, bright shining yellow predator eyes, and balanced upper+lower wide-open jaw.
2. `80_M22_RunningHeadUp_50PctLean.png` — DinoGym `ApplyPreviewChaseRunPose(0.25)`: head pitched up, eyes locked forward, wide-open balanced jaw, 50% reduced running lean.
3. `81_M22_ExitHall_CleanSteel_NoStripes.png` — Exit Hall walls & floor in clean dark brushed steel with zero radial stripe artifacts, cyan-blue/red lighting, and front-facing OMNY card reader with solid RED idle LED.
4. `82_M22_Tunnel_SteamFogSpike_And_BloodPiles.png` — Tunnel 09–12 with `APSSteamVent` nozzles mounted, rich organic dark crimson blood piles & seamless pools (zero rectangular stamps), and deep red/cyan atmosphere.
5. `83_M22_WindowExterior_NoBlackSlab_NoTreeClips.png` — Clean observation window exterior view with dense sunset forest, `920 cm` canopy clearance, and zero wall-clipping trees.
6. `84_M22_Controls_R_G_F_And_InstantFlareSmoke.png` — Updated `[R]`/`[G]`/`[F]` control legend & prompts over lit flare on first corridor ground contact + visceral blood pools.
