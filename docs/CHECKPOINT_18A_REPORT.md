# Checkpoint 18A Report — Primal Silence

**Milestone:** 18A (Indoraptor Rig/AI Polish, Player Feel & Death/Win UI, Flare Physics/Smoke/Flame & Tablet Top-Right Layout, Full Audio Suite)  
**Engine:** Unreal Engine 5.9 (macOS Apple Silicon, `PrimalSilenceEditor Mac Development`)  
**Build Status:** `Result: Succeeded` — **0 errors, 0 project warnings**  
**Map Policy:** `L_SectorB_Greybox.umap`, `L_SciFiFacility_Playable.umap`, and all Season 1 / Season 2 source maps left **100% untouched** (map geometry/lighting/forest deferred to 18B/18C).  
**Git Policy:** Local `git commit` ONLY (no `git push`). Added `Content/KiteDemo/` to `.gitignore`.

---

## 1. Indoraptor Model Compatibility Check, Animation & AI

### 1.1 `Models/indoraptor-model/source/Indoraptor.fbx` Compatibility Audit
- **Verdict:** **INCOMPATIBLE** with `APSRaptorCharacter`'s 34-bone `Object_178` procedural animation & 2-bone IK rig — **kept existing `Object_178` body mesh + `Object_180` emissive eye mesh**.
- **Exact Technical Reasons:**
  1. **122-Bone Source-Engine Skeleton (`indoraptor.qc_skeleton`):** Uses Source-engine naming (`def_c_*_joint`, `def_armUpr_joint.L/R`, etc.) with driven twist and jiggle helper bones (`def_armUprAllTwist_joint`, `def_armLwrHalfTwist_joint`, `def_legUprAllTwist_joint`, `def_legLwrHalfTwist_joint`, `def_legUprJiggle*Driven_joint`) that carry live mesh skinning weights. Driving the limb joints directly with 2-bone analytic IK without Source twist drivers causes severe candy-wrapper forearm/shin collapse.
  2. **Incompatible Bind-Pose Axes & Missing Separate Eye Mesh:** Bind-pose local axes diverge from `Object_178`'s component-space bone basis, and eyes are merged into a single body mesh rather than a separate emissive eye mesh (`Object_180`).

### 1.2 Scale, Speed & Rig Polish (`PSRaptorCharacter.h/.cpp`, `PSRaptorAIController.h/.cpp`)
- **+10% Scale & Speed:**
  - `IndoraptorMeshScale`: `2.38f` -> **`2.62f`**, `IndoraptorMeshScale3D`: `(2.40, 2.70, 2.38)` -> **`(2.64, 2.97, 2.62)`**, capsule scaled to **`(56.0 cm radius, 134.0 cm half-height)`**, `CaptureRadius`: `235.f` -> **`258.f`**.
  - `ChaseSpeed`: `435.f` -> **`480.f`**, with all non-chase speeds scaled proportionally +10% (`PatrolSpeed = 182.f`, `InvestigateSpeed = 462.f`, `SuspiciousStepSpeed = 176.f`, `StalkAmbushSpeed = 418.f`, `SneakAttackSpeed = 286.f`, `SearchSpeed = 264.f`, `PatrolMinSpeed = 165.f`, `PatrolMaxSpeed = 506.f`).
- **Straighter 4-Legged Stance (All 4-Legged Modes + Gym Previews):**
  - Reduced downward torso/spine pitch (`DesiredPitch = -12.f`, `DesiredSpinePitch = -15.f`, `QuadDropCm = 32.f * scaleRatio`, `QuadNeckPitch = 20.f`, `QuadHeadComp = 16.f`) and relaxed front elbow curl (`ElbowPoleCS` Y `-0.36f`, `HandFwdOffset = (3.8f + HandCos * 5.6f) * scale`) so the back stays straighter and forelimbs extend naturally while remaining flush on `GroundZ`.
- **Smooth Bi-Directional Curious Head Tilt:**
  - Removed the per-tick sine overwrite in `APSRaptorAIController::TickSuspiciousLockOn()` and `TickFlareDistraction()` that previously clamped/cut off the left-only tilt.
  - `APSRaptorCharacter` now smoothly interpolates (`FMath::FInterpTo`, speed `3.5f`) to **both** left and right (`±28–32°`), holds each tilt for `2.5–3.5 s`, and smoothly passes through `0°` neutral (`0.65–0.95 s`) before tilting the opposite way.
- **Tail Wiggle & Bend-Down Rate:**
  - Increased subtle expressive tail wiggle during **Bend-Down Camp** (`TailAmpDeg = 7.5f`, `TailTipWiggleWeight = 0.85f`) and **Search** (`TailAmpDeg = 6.8f`, `TailTipWiggleWeight = 0.70f`).
  - Increased Bend-Down Camp frequency: post-Search roll **`50% -> 70%`**, `NearbyHidingAmbushRange = 750.f`, cooldown **`35 s -> 18 s`**.
- **Lit-Only Flare Investigation:**
  - Strictly gated `CheckNearbyFlares()`, `HandleHearingStimulus()`, `TryDistractByFlare()`, `TickFlareDistraction()`, and `APSFlareActor::OnFlareHit()` so the Indoraptor **ONLY** investigates actively **lit** flares (`Flare && Flare->IsLit()`), completely ignoring unlit and burned-out flares.

---

## 2. Player Controls, Lighting Preset, Death & Win Screen

- **Crouch-Jump (`PSPlayerCharacter.cpp`):** `HandleJumpStart()` now allows jumping directly from crouch (auto-calls `UnCrouch()` before `Jump()` while retaining the `+185 cm` crawlspace ceiling clearance check).
- **+20% Stamina (`PSPlayerCharacter.h`):** `MaxStamina` increased from `150.0f` to **`180.0f`**.
- **Default Lighting Preset 2 (`PSPlayerController.h/.cpp`):** `BrightnessPresetIndex` defaults to **`2` (Deep Horror)** and applies automatically on `BeginPlay()`.
- **Instant Solid Opaque Black Death Screen (`PSDebugHUD.cpp`):** Transitions immediately to solid opaque black (`RGBA(0,0,0,1)`) at `t >= 0.55 s` right after the face-to-face jumpscare bite lands (with a brief red impact flash `0.42–0.55 s`), guaranteeing the camera never clips into or sees inside the Indoraptor mesh.
- **Updated Win Screen (`PSDebugHUD.cpp`):** Extraction victory banner updated to **`"Research Facility Escaped"`**.

---

## 3. Equipment — Flare Physics, Smoke, Flame & Sci-Fi Tablet

- **Flat Grounding & Smooth Rolling (`PSFlareActor.h/.cpp`):**
  - Shrunk `CollisionSphere` radius from `9.0 cm` to **`2.0 cm`** with **CCD enabled** (`LinearDamping = 0.45f`, `AngularDamping = 2.8f`).
  - Smoothly self-rights pitch & roll toward `0°` on landing and locks completely flat (`FRotator(0, Yaw, 0)`) at rest for **both lit and unlit** flares (zero 45° propping, zero erratic bouncing).
- **Smoke Lifecycle (`PSFlareActor.cpp`):**
  - **Zero airborne/rolling smoke:** Smoke puffs stay hidden until `bHasSettled == true`.
  - **Tall-to-Short Plume:** Starts at **`300 cm` (`3.0 m`)** height and lowers by `40 cm` every `10 s` (`300 -> 260 -> 220 -> 180 -> 140 -> 100 cm`).
  - **Expanding Radius:** Starts at **`200 cm` (`2.0 m`)** and expands **`+50 cm` (`+0.5 m`) every `10 s`** (`2.0 m -> 4.5 m`).
  - **Continuous Non-Repeating Flow:** Slightly thicker billowing fog (`BaseOpacity 0.58 -> 0.14`) driven by staggered prime-ratio per-puff phase rates (`SmokePuffPhaseRates`, `0.73–1.29x`) and randomized initial phases.
- **Chemical Road-Flare Flame (`PSFlareActor.cpp` & `PSPlayerCharacter.cpp`):**
  - Shorter, thicker, low nozzle flame (`WScale 0.068–0.088`, `HScale 0.044–0.060`, `-28 * HScale` tight nozzle offset), **8 crisp sparks**, `BaseLightIntensity = 3800.f`. Held lit flare in hand matches the same compact chemical nozzle proportions while retaining in-hand smoke.
- **Sci-Fi Tablet Top-Right Header (`PSSignalTrackerComponent.cpp`):**
  - Moved the mission header (`"Navigate to Exit Gate"` / `"Locate Access Card"` / `"Return to Exit Gate"`) cleanly into the **top-right open screen zone next to the top-left metal bezel overhang** (`X = 50%..97%, Y = 3%..14.5%`), expanding and centering the green compass dial (`Center = (50%, 48.5%), MaxRadius = 28.5%`, pulsing blip, zero arrow).

---

## 4. Full Audio Suite (`Scripts/import_m18a_audio.py`, `PSAudioHelper`, `PSPlayerCharacter`, `PSFlareActor`, `PSEscapeDoor`)

All **15** `USoundWave` assets processed to clean `44.1 kHz 16-bit mono WAV` (onset-cropped, loudness-normalized, click-free fades) and imported with **0 failures**:

| Asset Path | Source | Notes |
|---|---|---|
| `/Game/Audio/Player/Player_Flare_Drop` | `Sounds/Player/flare-drop.mp3` | `0.87s`, onset-cropped, plays on floor/wall impact |
| `/Game/Audio/Player/Player_Flare_Roll` | `Sounds/Player/flare-roll.mp3` | `6.27s`, seamless crossfaded loop (`bLooping=True`), velocity-modulated while rolling, stops immediately at rest |
| `/Game/Audio/Player/Player_Flare_Tap_Metal` | `Sounds/Player/flare-metal.mp3` | Wired to **Floor** flare tap |
| `/Game/Audio/Player/Player_Flare_Tap_Ground` | `Sounds/Player/flare-ground.mp3` | Wired to **Object / Prop** flare tap |
| `/Game/Audio/Player/Player_Flare_Tap_Object` | `Sounds/Player/flare-object.mp3` | Wired to **Wall** flare tap |
| `/Game/Audio/Player/Player_Footstep_Concrete` | `Sounds/Player/footstep-concrete.mp3` | Standard surface footsteps |
| `/Game/Audio/Player/Player_Running_Crawling_Metal_01..03` | `Sounds/Player/running_crawling-metal.mp3` | Hallways, tunnels & stairs (walk & run, paced by stride speed) |
| `/Game/Audio/Raptor/Raptor_Footstep_01..03` | `Sounds/Raptor/footstep.mp3` | Zero-delay onset-cropped slices; used for **both** walking (`2.75x`) & running (`3.40–3.65x`, **+50% louder**), strictly 3D-spatialized |
| `/Game/Audio/SFX/Lab/Lab_Access_Granted` | `Sounds/Lab/access-granted.mp3` | `1.75s`, plays on valid Access Card swipe at `APSEscapeDoor` |
| `/Game/Audio/SFX/Lab/Lab_Error` | `Sounds/Lab/error.mp3` | `1.22s`, plays when attempting to unlock `APSEscapeDoor` without Access Card |
| `/Game/Audio/SFX/Lab/Lab_Heavy_Metal_Door` | `Sounds/Lab/heavy-metal-door.mp3` | **Exact trim window: `1.05s` to `3.85s` (`2.80s` duration)**, `15 ms` fade-in, `180 ms` fade-out; plays immediately when `APSEscapeDoor` slides open |

Additional wired audio tuning:
- **Flare 5-Level Multi-Tap Escalation:** Boosted base volume (`1.20`) escalating across 5 distinct levels (`1.20 -> 1.38 -> 1.56 -> 1.74 -> 1.92`; hearing radius `10m -> 15m -> 20m -> 25m -> 30m`), holding at Level 5 while tapping continues and resetting after `4.5 s` pause.
- **Heartbeat (+40%):** Boosted both raptor-proximity and sprint-exhaustion heartbeat multipliers by `1.40x` (`0.07 -> 1.19`).
- **Jump Landing (`1.5x`):** `APSPlayerCharacter::Landed()` plays the active surface footstep at `1.5x` louder volume (`1.275`).

---

## 5. Visual Verification Screenshots (`docs/screenshots/`)

1. `docs/screenshots/51_M18A_Raptor_Straight4Leg_Curious.png` — Indoraptor at +10% scale (`2.62f`) with obsidian/amber skin detail and clean studio lighting.
2. `docs/screenshots/52_M18A_Flare_Flat_TallSmoke_ShortFlame.png` — Road flare resting 100% flat on the floor (`Pitch=0, Roll=0`) with red-orange illumination.
3. `docs/screenshots/53_M18A_Tablet_TopRightHeader.png` — Sci-Fi Tablet with `"Navigate to Exit Gate"` cleanly positioned in the top-right notch next to the top-left metal bezel plate and expanded centered green compass dial.
4. `docs/screenshots/54_M18A_DeathBlack_And_WinUI.png` — Verification of the solid opaque black death screen (`CAPTURED`) and updated `"Research Facility Escaped"` victory banner.
