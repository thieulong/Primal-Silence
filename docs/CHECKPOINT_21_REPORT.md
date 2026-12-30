# Checkpoint 21 Report — JWE2 Indoraptor PBR Upgrade & Rig Fix, Reverted Hunched Posture / Running Lean / Deep Camp, +10% Raptor Speed / -20% Stamina, Reliable [H] Dino HUD, Front-Facing OMNY Reader, Redesigned Tablet UI, S2 Blue+Red Horror Lighting, Tunnel Fog & 2 Spinning Beacons, Dense Horizon & Pure Blood Trails

**Milestone:** 21  
**Engine:** Unreal Engine 5.9 (macOS Apple Silicon, `PrimalSilenceEditor Mac Development`)  
**Build Status:** `Result: Succeeded` — **0 errors** (10.21s incremental UBA compile after JWE2 rig fix; 15.70s full M21 compile)  
**NavMesh Verification:** **`40/40 VALID (100.0%)`** (`AgentRadius=62`, `AgentHeight=300`, `AgentMaxSlope=46`)  
**Interior Intrusion Audits:** **`interior_tree_violations = 0`**, **`interior_bbox_violations = 0`** (`83` exterior overlaps rejected at spawn)  
**Map Build Engine Warnings:** `TEXTURE STREAMING POOL OVER = 0`, `[VSM] Non-Nanite Marking Job Queue overflow = 0`, `Lumen surface cache atlas oversubscribed = 0`  
**Git Policy:** Local `git commit` ONLY (**no `git push`**). `Content/KiteDemo/` remains excluded in `.gitignore`. Original Season 1 (`Map1.umap`) and Season 2 (`ModSci_Engineer/Maps/*`) source maps untouched.

---

## 1. Lane 1 — JWE2 Indoraptor PBR Import, Full Bone Remap, HalfTwist Joint-Pivot IK Fix, Hunched Posture, Running Lean, Deep Camp & +10% Speed

- **JWE2 Indoraptor SkeletalMesh & Obsidian PBR Material (`Scripts/import_jwe2_indoraptor.py`, `/Game/Characters/Raptor/JWE2/`):**
  - Imported `Models/indoraptor-jurassic-world-fallen-kingdom/source/jwe2__indoraptor (1).glb` into `/Game/Characters/Raptor/JWE2/jwe2__indoraptor__1_/SkeletalMeshes/jwe2__indoraptor__1_.jwe2__indoraptor__1_` (`143` bones; scaled `IndoraptorMeshScale = 0.95f` / `(0.95, 0.98, 0.95)` -> `313.2 cm` standing height matching capsule `HalfHeight=134`).
  - Built & assigned `/Game/Characters/Raptor/JWE2/M_Indoraptor_JWE2_PBR` wiring all 3 embedded 1024×1024 maps (`texture_0` sRGB Albedo, `texture_1` `TC_MASKS` ORM [R=AO, G=Roughness, B=Metallic], `texture_2` `TC_NORMALMAP` Normal boosted 1.35×, Specular `0.58`, two-sided, skeletal mesh enabled) + `/Game/Characters/Raptor/JWE2/M_Indoraptor_JWE2_EyeGlow`.
- **Full 1-to-1 Procedural Bone Remap & HalfTwist Pivot IK Fix (`PSRaptorCharacter.h/.cpp`):**
  - Remapped all spine, neck, head, jaw, 9-segment tail, 2-leg + toes, 2-arm + 4-digit hands, and eye sockets (`def_eye_joint_L_079` / `def_eye_joint_R_086`).
  - Fixed UE 5.9 Interchange unweighted limb-parent scale/origin issue caught during Phase 4 Visual QA by pivoting bipedal FK and 2-bone leg/arm IK around the true anatomical `*HalfTwist` joints (`ApplyCSRotationDeltaAroundPivot`) and tuning wrist dorsiflexion to `52°` so both front palms/claws and hind feet sit dead-flush on `GroundZ` with zero floor clipping.
  - Exposed `ApplyPreviewBentDownCampPose()` (`UFUNCTION(BlueprintCallable)`) for 1:1 DinoGym QA verification.
- **Reverted Hunched Predator Posture, Running Lean & Deep Bent-Down Camp (`PSRaptorCharacter.h/.cpp`):**
  - Standard 4-legged hunched stance: `QuadDropCm = 48.f`, `BodyPitch = -21°`, `SpinePitch = -26°`, `NeckPitch = 26°`, `HeadLevelComp = 24°`.
  - Running/Chasing left/right lean: `StrideRollAmp = ±8.5°` + turn banking up to `±10.5°` (clamped `±12.5°`), counter-stabilized head roll (`-0.55×`).
  - Deep bent-down camping (`bIsBentDownCamping` & Showcase Action 9): `CampDropCm = 66.f`, `BodyPitch = -27°`, `SpinePitch = -34°`, continuous cat-like tail sway (`TailFreq = 3.6`, `TailAmpDeg = 10.5°`, `TailTipWiggleWeight = 1.15`), and fast head/eye lock onto target.
- **+10% Raptor Speed (`PSRaptorCharacter.h/.cpp`):**
  - `ChaseSpeed` `480 -> 528`, `PatrolSpeed` `182 -> 200`, `InvestigateSpeed` `462 -> 508`, `SuspiciousStepSpeed` `176 -> 194`, `StalkAmbushSpeed` `418 -> 460`, `SneakAttackSpeed` `286 -> 315`, `SearchSpeed` `264 -> 290`, `MaxAcceleration` `1800 -> 1980`.

---

## 2. Lane 2 — Patrol Vocals, Bulletproof [H] Dino Status HUD, -20% Stamina / +10% AI Speeds, Front-Facing OMNY Reader, Dimmed Card & Redesigned Tablet UI

- **Raptor Patrol Vocals & Ambient Roar (`PSAudioHelper.h`, `PSRaptorAIController.h/.cpp`):**
  - Added `PSAudioPaths::Raptor_Call` to `PSAudioPaths::Raptor_PatrolVocals`; shortened `PatrolAmbientRoarTimer` from `35–55s` to `20–35s` (default `28.f`).
- **Bulletproof `[H]` Dino Status HUD (`PSPlayerController.cpp`, `PSDebugHUD.cpp`):**
  - Bound `EKeys::H` directly via `InputComponent->BindKey(EKeys::H, IE_Pressed, ...)` (`bConsumeInput = false`, `bExecuteWhenPaused = true`), removed duplicate IMC mapping, added idempotent IMC registration in `SetupInputComponent()` + `BeginPlay()`, added `ClientSetHUD(APSDebugHUD::StaticClass())` fallback, and enforced `bShowHUD = true` in `APSDebugHUD`.
- **Player Stamina `-20%` & AI Speeds `+10%` (`PSPlayerCharacter.h`, `PSRaptorAIController.h/.cpp`):**
  - Reduced `MaxStamina` & `CurrentStamina` to `144.0f` (`-20%`).
  - Scaled all Raptor AI movement speeds by `+10%` across patrol, search, ambush, sneak, surface-tap sprint, flare approach, and glass barrier charge.
- **Front-Facing OMNY Card Reader & Strict Red-Until-Swiped LED (`PSEscapeDoor.cpp`):**
  - Flipped `CardReaderRoot` yaw from `+90°` to **`-90°`** so the front screen/bezel/contactless icon (`+Y` local) faces outward toward the player while the grey rear mount (`-Y` local) sits flush against the right jamb (`Y=155, Z=112`), with `OMNYIndicatorBarMesh` pushed to `FrontY = Origin.Y + BoxExtent.Y * 0.98f`.
  - Verified LED stays solid RED until `UnlockDoor`/`UnlockAndOpen` is triggered by swiping the Access Card.
- **Floor ID Card Brightness `-50%` (`PSAccessCardPickup.cpp`):**
  - Halved `GlintLight` intensity (`1.2 -> 0.60`, pulse `0.225–0.925`, radius `140`) and halved card emissive scalar parameters.
- **Signal Tracker Tablet UI Redesign (`PSSignalTrackerComponent.cpp`):**
  - Removed box/border around top-right stage header; rendered larger drop-shadowed text safely inside `[44%..W-26px]` with zero bezel/edge clipping.
  - Centered bottom telemetry divider at exact `X = 50%` (`W * 0.50f`) aligned straight down with the radar vertical crosshair; `DIST` on left (`X < 50%`), `SIGNAL` + `%` + 5 tactical bars cleanly shifted right (`X > 50%`).

---

## 3. Lane 3 — Zero Snow Exit Hall, S2 Blue+Red Horror Lighting, Layered Tunnel Fog, Dense Horizon & Pure Blood Trails (Zero White Glitch)

- **Zero Snow Around & Beyond Exit Door (`Scripts/build_scifi_combined_map.py`):**
  - Overrode Exit Hall (`Y=[4400..6120]`) bright/white/snow slots -> `M_PS_DarkLabWall` + flush `PS_ExitHall_DarkMetalFloor` (`receives_decals=True`); overrode exterior Exit ground (`Y=[6060..7400]`) -> `M_PS_DarkSoilFloor`.
- **S2 Blue + Red Horror Lighting & Spinning Beacons (`Scripts/build_scifi_combined_map.py`):**
  - `scanned_ceiling_fixtures = 125`, `selected_ceiling_fixtures = 35`, `tucked_ceiling_lights = 28`, `overhead_lights = 22`, `exit_cyan_accents = 2`, `red_emergency_lights = 3`, `dynamic_flickering_lights = 6`, `dynamic_rotating_beacons = 4` (`tunnel_09_12_beacons = 2`, `tunnel_14_16_beacons = 2`), `floating_lights = 0`, `lights_without_overhead_60cm = 0`.
  - Cool deep cyan-blue `#1CA8D8` + crimson-red horror palette; rebuilt `M_PS_DarkSoilFloor` & `M_PS_DarkForestGrass` with KiteDemo gravel/moss diffuse + normal maps.
- **Layered Atmospheric Fog:**
  - Lab `ExponentialHeightFog` (`FogDensity = 0.0028`, `skylight_intensity = 0.14`, `auto_exposure_bias = 2.3`) + **`4`** localized `LocalFogVolume` actors in Tunnels `09–12` & `14–16`.
- **Dense Window Exterior & Horizon-Blocking Rocks:**
  - `total_forest_actors = 405` (`280` trees, `41` rocks/cliffs, `84` foliage; `7` hero shadow trees, `680` shadow-disabled meshes for 0 VSM/Lumen warnings), `interior_tree_violations = 0`, `interior_bbox_violations = 0`.
- **Pure Long Blood Drag Trails & Zero White Square Glitch (`Scripts/build_blood_trails_m17.py`, `Scripts/build_scifi_combined_map.py`):**
  - `2K_TEXTURE_AUDIT`: `16` textures, `all_2048 = true`, `all_never_stream = true`, `M_PS_BloodTrail` compiled & saved (`ps_inst=378, ps_tex=4`).
  - `total_decals = 229` (`183` blood including `116` lengthwise-aligned `blood_trail` drag segments, `46` claw marks; `199` floor, `30` wall); excluded S2 source `DecalActor`s and glitched flat planes; enabled `receives_decals=True` across all corridor floors.

---

## 4. Phase 4 Visual QA Screenshots (`Saved/Screenshots/Milestone21/`)

All 6 `1600×900` 24-bit opaque PNGs captured read-only (`Scripts/capture_m21_views.py`, zero `.umap` saved) and visually verified:
1. `73_M21_JWE2_Indoraptor_Posture_And_Camp.png` — DinoGym side-by-side: JWE2 obsidian-gold PBR skin, hunched 4-legged posture (`QuadDrop=48cm, Pitch=-21°`) + deep bent-down camp (`CampDrop=66cm, Pitch=-27°`), elbows naturally bent and all 4 limbs dead-flush on `GroundZ`.
2. `74_M21_ExitHall_BlueRed_NoSnow_OMNYReader.png` — Exit Hall cyan-blue/red horror lighting, zero snow on dark metal floor, front-facing OMNY card reader displaying contactless icon + solid RED idle LED.
3. `75_M21_Tunnel09_12_DenseFog_2SpinningRedLights.png` — Dimmer foggy Tunnel 09–12 with 2 bright spinning red beacons, dark floor, wall claw marks, and lengthwise blood drag trail.
4. `76_M21_WindowExterior_DenseTrees_And_Rocks.png` — Observation window exterior filled with dense sunset-lit trees and textured forest ground, zero empty void.
5. `77_M21_TabletUI_CenteredDivider_NoClip.png` — Redesigned 3D Sci-Fi Tablet UI: unboxed larger `"Navigate to Exit Gate"` with zero clipping, exact `X=50%` vertical divider aligned with radar center crosshair, `DIST` left, `SIGNAL 74%` + 5 bars right.
6. `78_M21_Corridor_PureBloodTrails_NoWhiteGlitch.png` — Corridor glistening long pure crimson blood drag trails, zero white square glitch, subtle 5–10% cool blue lab fog, and `[H] DINO STATUS` HUD active top-left.
