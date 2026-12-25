# Checkpoint 12 Report — Indoraptor Rig/AI Overhaul, 3D Doors & Walkable Stairs, Realistic Decals, and Lab Audio

**Milestone:** 12  
**Date:** 2026-12-25  
**Target:** `PrimalSilenceEditor Mac Development` (UE 5.9, macOS arm64)

---

## 1. Build Verification

- **Command:** `Build.sh PrimalSilenceEditor Mac Development -Project="/Volumes/SSD-250GB/Primal-Silence/PrimalSilence.uproject" -WaitMutex -NoHotReloadFromIDE`
- **Result:** **Succeeded** — **0 errors, 0 project warnings** (12 actions compiled & linked in **14.15s** via UBA).

---

## 2. Dual-Map Verification & Sector B Re-Bake

### `Content/Maps/L_SectorB_Greybox.umap` (Re-Baked & Saved)
- Executed `PSSectorBWorldBuilder_0->BuildSectorBLayout()` after 0-error C++ build.
- Synced `RecastNavMesh-Default` (`AgentRadius = 62.0`, `AgentHeight = 300.0`) and executed `RebuildNavigation`.
- **MapCheck on load:** **0 Error(s), 0 Warning(s)**; **0 `CachedLightingPreExposure` warnings**.
- **Miniature `SM_LabTube` Audit:** **0 miniature tabletop tubes (`Scale < 10`)** — both legacy tabletop tubes removed; **2 full-size floor cryo hatching pods (`Scale = 46.0`)** verified grounded in Zone 2 Specimen Observation Hub (`PS_LabProp_CryoTube_NW`, `PS_LabProp_CryoTube_SE`).
- **Relocated Crawlspace #3 + Walkable Industrial Steel Stairs:** Moved to `X=[5020..5380], Y=[4280..4520], Z=[155..285]` with 7-step steel stairs (`22.14 cm` risers `<= 28 cm`, `35 cm` treads, stringers & handrails) on both West (`X=[4840..5020], Y=[4280..4765]`) and East (`X=[5380..5560], Y=[4280..4765]`) sides.
  - **Door Clearance Audit:** Minimum clearance from stairs to ANY door is **735 cm** (`PS_SecondaryDoor_2_Z2Z3_South`); `PS_SlidingGlassDoor_2_NorthLabE` has **2994 cm** clearance — **ZERO doors obstructed**.
- **Interactables & Dressing Audit:**
  - `PSMouseDragDoor`: 5 | `PSSlidingGlassDoor`: 4 | `PSLabDoor`: 2 | `PSSlamDoor`: 2
  - `PSBreakerTerminal`: 3 | `PSFlareBox`: 2 | `PSHidingSpot`: 10 | `PSBrokenGlassTrap`: 4
  - `PSExtractionBulkhead`: 1 | `PSRaptorCharacter`: 1 | `SM_LabStool`: 8

### `Content/Maps/L_DinoGym_Showcase.umap` (Read-Only Verification)
- **Untouched** (`git diff` empty — never saved during verification or screenshot capture).
- Loaded cleanly with **26 actors**, **0 MapCheck errors/warnings on load**, **0 `CachedLightingPreExposure` warnings**.
- Verified all 4 Indoraptor preview methods execute cleanly (`ApplyPreviewCuriousPose`, `ApplyPreviewRoarRecoveryPose`, `ApplyPreviewQuadrupedPose`, `ApplyPreviewStridePose`).

---

## 3. Feature Summary Across Tracks 1–3

### Track 1 — Indoraptor Skeleton, Rig & Animation Overhaul (`PSRaptorCharacter`, `PSDinoGymPlayerController`)
- **Jaw Alignment Root Fix:** `head-jaw_016` now rotates around `head-neck-upper_015`'s post-rotation local pitch axis (`HeadDeltaQuat.RotateVector(AxisPitch)`), keeping upper and lower jaws 100% aligned at every head roll/yaw/pitch angle, plus subtle organic mouth breathing/clicking in Patrol & Search.
- **4-Legged Patrol Arms, Flat Palms & Slower Speed:** Narrowed `HandLatOut`, inverted `ElbowPoleCS` X (`±0.28`) to tuck elbows cleanly under the ribcage (zero frog splay), increased wrist dorsiflexion (`PlantedWristRotCS = 70°`) with palm+fingertip floor clamp (`Z >= GroundZ + 3.5 cm`). Slowed default `PatrolSpeed` to `165 cm/s` and restricted brief 2-legged patrol transitions to stationary scanning (`HorizontalSpeed < 30 cm/s`).
- **Bipedal Sprint Stability & Inward Arms:** Reduced lateral sway/lean ~40%; flipped `ShYaw`, `ShRoll`, `WrRoll` so running arms tuck inward toward the chest with palms/claws facing inward.
- **State-Specific Fixes:** `1.85s` Roar envelope (`0–0.25s` rise, `0.25–1.25s` hold, `1.25–1.85s` smooth return); Search `240 cm/s` with multi-axis scanning; Curious `28–34°` alternating head tilt + alert upward-pointed tail; Bent-Down Camp with strictly closed mouth & locked gaze; crisp 2-shake Disappointed Head Shake (`0.8s`); top-down Attack Bite & level-head SneakAttack; decisive `0.55s` Glass-Door Slam followed by 2-shake Disappointed Head Shake.

### Track 2 — Smart Predator AI, Door Traversal, Dynamic Vision & Hearing (`PSRaptorAIController`)
- **Active Roaming + Door Traversal:** Slow tense prowling (`~165 cm/s`) with random trot bursts (`~310 cm/s`), rare Patrol ambient roars (`35–55s`), and distant glass-break audio (`25–45s`). Checks doors within `240 cm` every `0.2s`: pushes through closed `APSLabDoor` and unbarricaded `APSSlamDoor` (`!IsBlockingRaptor()`), pushes blocking `APSSlidingGlassDoor` in Patrol, treats `APSMouseDragDoor` as a hard barrier, and performs Glass-Door Slam + 2-shake Disappointed Head Shake + flank during Chase.
- **Dynamic 220° Vision & 3-Tier Hearing:** 220° FOV coupled to `GetAnimatedHeadForwardVector()`. Hearing tiers: `20 m` (`2000 cm`) loud events, `10 m` (`1000 cm`) standing footsteps (including from behind), `0 m` silent crouched movement.
- **Predator Decision Flow:** Mutual sight or `< 700 cm` → immediate 2-legged `Chase`; unseen `700–2400 cm` walking toward/across → Bent-Down Silent Camp (`StalkAmbush`) with instant zero-telegraph `Chase` when player looks (`Dot > cos(42°)`); walking away → silent 4-legged `SneakAttack`; LOS break (`7.5s`) → rush `LastKnownPlayerLocation` → intensive `Search` → `TriggerDisappointedHeadShake()` → `Patrol`.

### Track 3 — 3D Doors/Stools, Walkable Stairs, Photorealistic Decals & Lab Audio
- **New 3D Models (`Scripts/import_lab_assets.py`):** Imported `SM_DoubleDoorsRusted` (downscaled to 2048px), `SM_LabStool` (`Old_*` worn PBR), and `SM_LabDoor` (pure-Python XML DAE→OBJ converter + `lambert1_*` PBR), all verified zero `WorldGridMaterial`.
- **Upgraded Doors:** `APSLabDoor` → `SM_LabDoor` + `Lab_Plastic_Wood_Door` audio; `APSSlamDoor` → `SM_DoubleDoorsRusted` + `Lab_Metal_Door` audio; `APSMouseDragDoor` → `Lab_Metal_Door` audio; `APSSlidingGlassDoor` → `Lab_Glass_Door` audio; `PushOpenByRaptor(AActor*)` exposed on all 3 pushable door classes.
- **Photorealistic 1024×1024 Decals (`Scripts/create_horror_decals.py`):** Rebuilt all 10 textures, `M_Decal_Blood` (`Roughness=0.12`, crisp meniscus edges, dried outer halo, 160+ arterial droplets, drag smears), `M_Decal_ClawGouge` (tapered V-profile 3/4-claw gouges, chipped concrete edges, `26.0` normal strength), and 5 MICs.
- **Lab Audio & Player Stealth/Vent Audio:** Imported all 5 `Sounds/Lab/*.mp3` → `/Game/Audio/SFX/Lab/` with `SA_PS_Spatial3D`; crouched footsteps emit `0 m` AI noise; moving inside Crawlspace #1/#2/#3 (including elevated `Z >= 140 cm`) plays `PlayRandomPlayerMetalVent`.

---

## 4. Visual QA Summary (1600×900 RGB PNGs Inspected via `read_file`)

All 16 inspection screenshots captured without saving either map; all 7 key Milestone 12 views inspected at high resolution:

| Screenshot | Map | Verification Result |
| :--- | :--- | :--- |
| `11_DinoGym_Quadruped_Stalk.png` | `L_DinoGym_Showcase` | **PASS** — Elbows tucked cleanly under ribcage (zero frog splay), flat palms & claws planted on floor (zero clipping). |
| `08_Indoraptor_MidStride.png` | `L_DinoGym_Showcase` | **PASS** — Bipedal sprint with arms tucked inward toward chest, palms/claws facing inward, stable reduced torso lean. |
| `14_DinoGym_Curious_JawAlign.png` | `L_DinoGym_Showcase` | **PASS** — Curious head tilt with 100% aligned upper/lower jaw (zero sideways twist) and upright alert tail. |
| `09_Lab_Doors_Glass_Decals.png` | `L_SectorB_Greybox` | **PASS** — Crisp arterial blood splatters/drips/drag smears, deep tapered 3-claw gouges with chipped edges, unobstructed sliding glass door. |
| `12_SectorB_ElevatedVent.png` | `L_SectorB_Greybox` | **PASS** — Relocated elevated vent with 7-step industrial steel stairs, stringers & handrails; adjacent doorway 100% clear. |
| `15_SectorB_3DDoors_Pods.png` | `L_SectorB_Greybox` | **PASS** — Full-size floor `SM_LabTube` pod (`Scale=46`), grounded `SM_LabStool`s, clean Observation Desk with zero miniature tabletop tubes. |
| `16_SectorB_3DLabDoor.png` | `L_SectorB_Greybox` | **PASS** — Upgraded 3D `SM_LabDoor` with portholes, latch & hinges fitted cleanly inside 385 cm doorway (zero Z-fighting/clipping). |

---

## 5. Storage & Repository Hygiene

- **SSD Free Space (`/Volumes/SSD-250GB`):** **93 GiB free** (`140 GiB / 233 GiB`, 61% used).
- **`Content/` Size:** **142 MB** total (`Content/Environment/LabAssets/`: 108 MB, `Content/Materials/Decals/`: 4.9 MB, `Content/Audio/SFX/Lab/`: 800 KB).
- **Git / LFS:** Zero `Intermediate/`, `Saved/`, `Binaries/`, `Models/`, `Sounds/`, or temp files staged; all `.uasset`/`.umap`/`.png` tracked via Git LFS.
