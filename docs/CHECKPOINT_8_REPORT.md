# Milestone 8 Checkpoint Report — Indoraptor 2-Bone Foot-Locking IK, Vivid Skin, Aggressive AI, 3 Lab Door Types & Glass Traps

**Project:** *Primal Silence* (Unreal Engine 5.9, macOS arm64 / Metal RHI)  
**Branch:** `main`  
**Build Status:** `PrimalSilenceEditor` Mac Development — **Succeeded (0 errors, 0 project warnings, 13.62s)**  
**Map Re-Bake & Load Verification:** `Content/Maps/L_SectorB_Greybox.umap` — **0 MapCheck errors, 0 MapCheck warnings on load, 0 `CachedLightingPreExposure` warnings** (`PostProcessVolume=1`, `PSAudioDirector=1`, `PSRaptorCharacter=1`, `CeilingMeshVisible=1`, `SlidingGlassDoor=4`, `LabDoor=2`, `MouseDragDoor=5`, `SlamDoor=2`, `BrokenGlassTrap=4`)  
**Indoraptor Measured World Height:** **`278.0 cm` (`2.78 m`)** (`minZ=-0.1`, `maxZ=278.0`, `IndoraptorMeshScale=2.18f`, capsule `Radius=48, HalfHeight=118` -> `236 cm` matching `RecastNavMesh` `AgentRadius=48.0, AgentHeight=240.0`)  
**Storage Budget:** `Content/` = **25 MB** (`Content/Audio/` = 4.2 MB, `Content/Characters/` = 20 MB, `Content/Maps/` = 404 KB, `Content/Materials/` = 116 KB) | `/Volumes/SSD-250GB` = **94 GiB available (60% used)**

---

## 1. Vivid Restored Indoraptor PBR Skin & NavMesh Agent Config (`Scripts/import_indoraptor.py`, `Config/DefaultEngine.ini`)

- **Vivid Original Color Restoration (`M_Indoraptor_Body_Vivid.uasset`):**
  - Removed the `Power(1.15)` crush that washed out the Indoraptor's hide into flat grey.
  - Added `MaterialExpressionDesaturation` (`fraction=-0.35`, `1.35×` chroma boost) on `indoraptor_jwe_texture_0`, `1.15×` brightness lift, gentler micro-AO (`0.80–1.00` in `T_Indoraptor_Roughness.G`), `Specular=0.28`, and `Metallic=0.02`, while preserving the `1.9×` 2K Voronoi `T_Indoraptor_Normal` and `T_Indoraptor_Roughness.R` (`0.42–0.84`).
  - Compiled cleanly (0 Metal shader errors) and assigned to `/Game/Characters/Indoraptor/indoraptor_jwe/SkeletalMeshes/Object_178` (`M_Indoraptor_Eyes` preserved on `Object_180`).
- **NavMesh Agent Sizing (`Config/DefaultEngine.ini` + `RecastNavMesh-Default`):**
  - Configured `AgentRadius=48.0`, `AgentHeight=240.0`, `AgentMaxStepHeight=35.0`, `AgentMaxSlope=44.0` under `[/Script/NavigationSystem.RecastNavMesh]` with `RuntimeGeneration=Dynamic`, and synced `RecastNavMesh-Default` in `L_SectorB_Greybox.umap` to `AgentRadius=48.0, AgentHeight=240.0`.

---

## 2. Indoraptor 2.78 m Scale, 2-Bone Foot-Locking Leg IK, Zero Toe Clipping & Expressive Hands (`PSRaptorCharacter.h/.cpp`)

- **Scale Up (+11% -> 2.78 m):** Raised `IndoraptorMeshScale` from `1.96f` to **`2.18f`** (measured **`278.0 cm` / `2.78 m`** in-world — clears all `318–320 cm` Sector B doorways with `40 cm` headroom), capsule sized to `InitCapsuleSize(48.f, 118.f)`, and `EyePos` / `CaptureTraceStart` Z offset raised to `+155.f`.
- **Dinosaur Jumping Removed Completely:** Removed `TriggerPounceLunge`, `IsPouncing`, `PounceCooldown`, `bIsPouncing`, `LastPounceTime`, `Landed`, and all airborne `LaunchCharacter` logic from `PSRaptorCharacter` (Player `SpaceBar` jump in `PSPlayerCharacter` untouched).
- **World-Space Foot-Locking & 2-Bone Analytic Leg IK:**
  - Distance-driven stride phase (`DeltaDist / 210.f * 2*PI`) eliminates foot skating completely.
  - **Stance Phase:** Pins exact world-space foot contact (`PinnedRightFootWorld` / `PinnedLeftFootWorld`, strictly clamped `>= GroundZ`) and solves Law-of-Cosines 2-bone analytic leg IK (`thigh -> knee -> ankle` using cached `RefPose` bone lengths `L1`, `L2`) + flat-foot ankle leveling + hard post-IK toe-tip floor clamp (`toe-a/b/c_end >= GroundZ + 4.0f`) guaranteeing **zero toe clipping beneath the floor**.
  - **Swing Phase:** Smooth sinusoidal arc (`Z = GroundZ + LiftHeight * sin(PI * SwingAlpha)`) firing synchronized 3D `SFX_Raptor_ClawStep_Walk` / `SFX_Raptor_ClawStep_Run` on exact plant transitions.
- **Expressive Hands, Splayed Claws & Quadrupedal Crouch-Stalking:**
  - Removed all random forearm fidget/flailing.
  - **Chase / Attack:** Forearms reach actively forward toward the target with all 4 finger/claw chains (`palm-1..4`, `finger-a/b/c/d-1..3`) splayed wide open.
  - **Crouch-Stalking (`SetCrouchStalking(bool)`):** Smoothly lowers the torso and engages diagonal stride-synced 2-bone quadrupedal forearm floor-planting IK (`Z >= GroundZ + 3.0f`).
  - **Patrol / Idle:** Natural tucked predatory forearm posture with inquisitive head scans/tilts.

---

## 3. Stall-After-Roar Fix, Active Curious Patrol & Sharper Sight Sensitivity (`PSRaptorAIController.h/.cpp`)

- **Zero Stall-After-Roar Guarantee:**
  - Removed all `TriggerPounceLunge` calls.
  - Routed all movement through `FAIMoveRequest` (`SetAllowPartialPath(true)`, `SetUsePathfinding(true)`, `SetAcceptanceRadius(65.f)`).
  - Shortened `ChaseTelegraphDuration` to **`0.45f`** with immediate `SetChaseTelegraphing(false)`, `ChaseSpeed` restore, and immediate `MoveToActorSafe` dispatch.
  - Added **direct-steering fallback** (`AddMovementInput(Dir2D, 1.0f)` + `0.4s` repathing) whenever pathfinding fails or reports `Idle` during active `Chase` (when not blocked by a slam door).
- **Active Curious Random Patrol:** Frame-1 immediate roaming with `0.25s` NavMesh-ready retry, `1.5s` (`< 15 cm/s`) patrol stuck watchdog, `1.5–3.5s` stop-and-sniff pauses, varied patrol speeds (`260–410 cm/s`), and `SetCrouchStalking(true)` on ~25% of patrol legs and `Investigate` approaches (`false` on `Chase`).
- **Sharper Sight & Decisive Engagement:** Raised `SightMaxRange` / `SightRadius` to **`3000 cm`** (`LoseSightRadius = 3400 cm`), widened FOV to **`130°`** (`65°` half-angle), softened dim (`0.78×`) and deep-shadow (`0.55×`) detection multipliers, and restricted `SuspiciousLockOn` strictly to crouched, still players in deep shadow (`IlluminationScore < 0.25f`) beyond `800 cm`.

---

## 4. 318 cm Clearances, Connecting Tunnels, 3 Lab Door Types, Broken Glass Traps & Blood/Claw Decals

- **318–320 cm Clearances & Indoraptor Spawn Z:** Raised `APSMouseDragDoor`, `APSSlamDoor`, and all Sector B doorways to `318 cm` (doored) / `320 cm` (archways), updated `PS_Indoraptor_Zone3` spawn Z to `125.0f`, and preserved `+2.6 EV` exposure & lighting.
- **Logical Connecting Maintenance Tunnels:** Upgraded Crawlspace #1 (South Maintenance Duct) and Crawlspace #2 (East Cooling Vent Bypass) with framed metallic vent grilles, overhead HVAC louvers, propped-open exterior hatches clear of crawl lanes, interior conduit pipes/ribs, emissive amber strips, and `380 cd` warm amber conduit lights.
- **3 Distinct Interactive Lab Door Types:**
  1. `APSMouseDragDoor` (5 placed) — loud rusty industrial drag shutters (`318 cm`).
  2. `APSSlidingGlassDoor` (4 placed, NEW) — bi-parting smoked `ContainmentGlass` (ignoring `ECC_Visibility` so AI & player see through) in brushed `318 cm` aluminum frames with glowing cyan touchpads, smooth `[E]` toggle, quiet `0.25f` pneumatic slide, and **zero AI noise**.
  3. `APSLabDoor` (2 placed, NEW) — `318 cm` hinged industrial steel leaf with eye-level smoked glass vision slit, `92°` swing, `[E]` toggle, localized creak (`0.55` vol) + `DoorDrag` (`0.35` loudness / `750 cm` range).
- **Crunchy Broken Glass Traps (`APSBrokenGlassTrap`, 4 placed, NEW):** Scattered translucent shards around both breached specimen vats, Zone 3 Genetics spill, and Zone 2 North Lab spill; walking fast (`> 95 cm/s`) triggers `SFX_Glass_Shatter` (`0.45` vol, `1.50–1.75` pitch, `0.65s` cooldown) and `FlareBoxBreak` AI noise (`0.65` loudness / `1800 cm` range).
- **Dark Oxidized Blood & 3-Claw Gouge Storytelling Decals:** Added `NoCollision` `BloodDecalInstances` and `ClawSlashInstances` around breached specimen vats, Zone 2→3 archway, Intake Shutter, Slam Doorframes, and North Lab Sliding Glass Door #1.

---

## 5. Visual Inspection Verification (`docs/screenshots/*.png`, 9 × 1600×900 RGB PNGs)

All 9 views were captured cleanly via `Scripts/capture_inspection_views.py` (map NOT saved during capture) and visually inspected:
- **`06_Raptor_Closeup.png`**: Confirmed vivid restored original Indoraptor colors — dark charcoal-brown hide, vivid golden-yellow flank stripes, dorsal spine quills, glowing amber slit eyes, clean teeth, and zero grey washout.
- **`08_Indoraptor_MidStride.png`**: Confirmed grounded planted right foot resting strictly flush on the wet concrete with **zero toe clipping**, lifted 2-bone IK swinging left leg, forward-reaching forearms with wide-splayed claws, extended counterbalance tail, open roaring jaw with pale inner mouth, and `318 cm` doorway clearance behind the `2.78 m` predator.
- **`09_Lab_Doors_Glass_Decals.png`** *(NEW)*: Confirmed bi-parting smoked glass sliding lab door (`PS_SlidingGlassDoor_1_NorthLabW`) with brushed metal `318 cm` frame, hazard header, and glowing cyan touchpad; scattered broken glass trap shards (`PS_BrokenGlassTrap_4_NorthLabGlassSpill`) on the floor; oxidized crimson blood smear & wall drip streak; and 3-claw parallel diagonal gouges flanking the doorframe.
- **`01_Map_TopDown.png`, `02_Zone1_Airlock.png`, `03_Zone2_SpecimenHub.png`, `04_Zone3_Genetics_Breakers.png`, `05_Zone4_Extraction.png`, `07_Fixture_Glass_Detail.png`**: All verified clean with 0 lighting or geometry regressions.
