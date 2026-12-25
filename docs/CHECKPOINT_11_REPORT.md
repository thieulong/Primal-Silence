# Primal Silence — Milestone 11 Checkpoint Report

**Date:** 2026-12-25  
**Engine:** Unreal Engine 5.9 (macOS arm64, Apple Clang 21.1.6 / Metal SM6)  
**Target Build:** `PrimalSilenceEditor Mac Development` — **0 errors, 0 project warnings**

---

## 1. Milestone 11 Summary

Milestone 11 completes the inspected import, texture optimization, logical facility placement, hardware mounting, map re-bake, and visual QA of the 12 lab asset packs in `Models/lab-assets/`:

1. **Track 1 — Unpack, 8K→2K Texture Optimization, Inspection & Import (`Scripts/import_lab_assets.py`, `Content/Environment/LabAssets/*`):**
   - Audited all 12 asset packs in `Models/lab-assets/`, extracted the 4 `.zip` archives into `/tmp/ps_lab_assets_staging/`, downscaled all textures `> 2048px` (including the 272 MB 8K `ft-93-military-field-terminal` PNGs) to `2048×2048` max via macOS `sips` before UE5 import, and cleaned up all staging temp files.
   - Imported **9 valid asset packs** (`10` usable StaticMeshes across `DNALabMachine`, `FT93Terminal`, `Generator`, `LabApparatus` [`Beaker`/`Flasj`/`Grad`], `LabShelf`, `UtilityCart`, `LabTube`, `PlantStereo`, `PortableGenerator`, `IndustrialSwitch`), wiring real PBR materials (Albedo with subtle `~0.78–0.82` dark abandoned-lab calibration for `+2.6 EV`, Normal `TC_Normalmap`, ORM/Roughness/Metallic/AO, Emissive where present — **zero `WorldGridMaterial` checkerboard slots**).
   - Measured and logged exact `LocalBounds`, `Size (X, Y, Z)` cm, and `MinZ` pivot offsets for every imported `UStaticMesh`, cleanly documenting the 3 unsupported-format skips (`.blend` and `.dae` with no local `blender`/`assimp` CLI) and the 1 style-mismatch skip (`plant-powered-stereo-prop-model`).

2. **Track 2 + Track 3 — Logical Room-by-Room Sector B Dressing & Grounded Cables (`Source/PrimalSilence/Core/PSSectorBLayoutActor.h/.cpp`):**
   - Preserved 100% of Sector B's `95m × 75m` architecture, `480 cm` ceiling, `385 cm` doorways, `+2.6 EV` locked exposure, all door types, all 9+ hiding spots, all 3 crawlspace vents (including elevated `Z = 155 cm` Crawlspace #3 with climbable crates), and all 23 fixture-anchored lights.
   - Added null-safe `SpawnLabPropMesh(...)` using 8-corner rotated/scaled bounding-box grounding (`Z = SurfaceZ - TransformedMinZ`) so all **55 spawned `LabAssets` actors** (upright and tipped) sit 100% flush with zero floating and zero clipping.
   - Wired grounded floor power cables connecting `SM_PortableGenerator` → Intake Shutter (Zone 1), `SM_Generator` ×2 → Breaker #1 & Breaker #2 (Zone 3), `SM_DNALabMachine` → Genetics Core console (Zone 3), and `SM_Generator` → Extraction Bulkhead console (Zone 4).
   - Marked all small tabletop/glassware props `NoCollision` + `CanEverAffectNavigation(false)`, preserving `>= 260 cm` clear corridors (`>= 340 cm` in Zone 4) for the `3.61 m` Indoraptor (`AgentRadius = 62`) and 100% crouch-accessible under-desk hiding spots.

3. **Track 3B — Hardware Props Mounted on Interactables (`PSBreakerTerminal.h/.cpp`, `PSExtractionBulkhead.h/.cpp`):**
   - Mounted `SM_IndustrialSwitch` (`NoCollision`, `CanEverAffectNavigation = false`) visibly onto the front housing of `APSBreakerTerminal` beside `LeverMesh` and onto the `-X` `OverrideConsoleMesh` face of `APSExtractionBulkhead` below `ConsoleScreenMesh`, keeping all beacons, audio, noise events, and `[E]` interactions 100% intact.
   - Left `APSLabDoor` untouched with its existing PBR `RustedMetal` + smoked glass vision slit leaf since `laboratory-door` (`.dae`) was skipped in Track 1.

---

## 2. Complete 12-Pack Lab Asset Audit Table

| # | Pack Name | Status (Imported / Skipped + Reason) | UE StaticMesh Asset Path | Measured Size (X, Y, Z) cm & MinZ | Assigned Zone / Room |
|---|---|---|---|---|---|
| 1 | `black-honey-robotic-arm` | **SKIPPED** — `.blend` source; `blender` CLI not installed | — | — | None (skipped) |
| 2 | `cwm` | **SKIPPED** — `.dae` source; UE 5.9 Interchange rejected (0 meshes); no `blender`/`assimp` CLI | — | — | None (skipped) |
| 3 | `dna-lab-machine` | **IMPORTED** | `/Game/Environment/LabAssets/DNALabMachine/SM_DNALabMachine` | `(152.30, 107.38, 102.19)` cm; `MinZ = 0.26` (`Scale = 1.0`) | Zone 3 — Genetics Lab Core (hero analyzer wired to central console) |
| 4 | `ft-93-military-field-terminal` | **IMPORTED** (8K 272 MB PNGs downscaled to `2048px` max; 5 PBR slots + emissive screen) | `/Game/Environment/LabAssets/FT93Terminal/SM_FT93Terminal` | `(21.51, 27.50, 17.20)` cm; `MinZ = 3.57` (`Scale = 1.6–2.0`) | Zone 1 Security Desk, Zone 2 Observation Hub Desk, Zone 3 Server Wing Desk |
| 5 | `generator` | **IMPORTED** (OBJ authored in meters → `Scale = 100–140`) | `/Game/Environment/LabAssets/Generator/SM_Generator` | `(0.60, 0.51, 0.72)` raw (`~84 × 71 × 101` cm at `140x`); `MinZ = -0.36` | Zone 3 Breaker #1 & #2 power alcoves, Zone 4 Extraction Bulkhead bay (with grounded floor cables) |
| 6 | `lab-apparatus` | **IMPORTED** (authored ~10× scale → `Scale = 0.08–0.12`, `NoCollision`) | `/Game/Environment/LabAssets/LabApparatus/Untitled/StaticMeshes/{Beaker,Flasj,Grad}` | Beaker `(224.8, 224.8, 243.0)` `MinZ=1.77`; Flasj `(199.3, 199.3, 275.7)` `MinZ=0.93`; Grad `(75.3, 75.3, 377.4)` `MinZ=5.07` | Zone 1 Security Desk, Zone 2 Observation Hub & North/South Side Lab desks/carts, Zone 3 Genetics Core shelves/carts |
| 7 | `lab-shelf-utility-cart-virus-laboratory` | **IMPORTED** (split clean FBX: Shelf + Cart) | `/Game/Environment/LabAssets/LabShelf/SM_LabShelf`<br>`/Game/Environment/LabAssets/UtilityCart/SM_UtilityCart` | Shelf `(55.16, 120.29, 250.00)` cm `MinZ = 0.00`; Cart `(54.91, 95.06, 99.15)` cm `MinZ = -0.01` (`Scale = 1.0`) | Shelves: Zone 1 South wall, Zone 2 North/South Side Labs, Zone 3 Genetics Core; Carts (upright & tipped): Zones 1–4 |
| 8 | `lab-tube-for-pal` | **IMPORTED** (small units → `Scale = 46.0` for full cryo pod) | `/Game/Environment/LabAssets/LabTube/SM_LabTube` | `(3.80, 3.80, 6.58)` raw (`~175 × 175 × 303` cm at `46x`); `MinZ = 0.00` | Zone 2 Cryo-Specimen Observation Hub (replaces intact NW & SE vats; NE/SW breached vats preserved) |
| 9 | `laboratory-door` | **SKIPPED** — `.dae` source; UE 5.9 Interchange rejected (0 meshes); no `blender`/`assimp` CLI | — | — | None (`APSLabDoor` keeps existing PBR `RustedMetal` + smoked glass leaf) |
| 10 | `plant-powered-stereo-prop-model` | **IMPORTED (SKIPPED PLACING)** — bright white/neon-green stylized solarpunk stereo clashes with gritty dark Jurassic horror aesthetic | `/Game/Environment/LabAssets/PlantStereo/SM_PlantStereo` | `(5.02, 4.84, 6.97)` cm; `MinZ = -0.10` | Not placed in Sector B (deliberate art-direction skip) |
| 11 | `portable-generator` | **IMPORTED** (1:1 scale, ORM PBR wired) | `/Game/Environment/LabAssets/PortableGenerator/SM_PortableGenerator` | `(81.83, 56.40, 57.69)` cm; `MinZ = 0.01` (`Scale = 1.05`) | Zone 1 Intake Airlock emergency power corner `(320, 2450, 0)` wired to intake shutter |
| 12 | `simple-industrial-onoff-switch` | **IMPORTED** (wall switch, `Scale = 0.48–0.50`, `NoCollision`) | `/Game/Environment/LabAssets/IndustrialSwitch/SM_IndustrialSwitch` | `(44.83, 32.71, 66.07)` cm; `MinZ = 59.52` | Mounted on `APSBreakerTerminal` (×3) and `APSExtractionBulkhead` override console (×1) |

---

## 3. Build, Re-Bake, NavMesh & Compatibility Audit

| Check | Result |
|---|---|
| **C++ Build (`PrimalSilenceEditor Mac Development`)** | **PASS** — 0 errors, 0 project warnings (14.10s UBA build) |
| **`Content/Maps/L_SectorB_Greybox.umap`** | **PASS** — Re-baked cleanly (`BuildSectorBLayout` + `RebuildNavigation` + `save_current_level`), **0 MapCheck errors/warnings on load**, **0 `CachedLightingPreExposure` warnings**, **55 `LabAssets` StaticMeshActors** spawned |
| **NavMesh (`RecastNavMesh-Default`)** | **PASS** — Synced & rebuilt with **`AgentRadius = 62.0`**, **`AgentHeight = 300.0`**, **`AgentMaxStepHeight = 38.0`**, **`AgentMaxSlope = 44.0`** |
| **`Content/Maps/L_DinoGym_Showcase.umap`** | **PASS** — **100% untouched** (`git diff Content/Maps/L_DinoGym_Showcase.umap` empty), loaded cleanly with 26 actors, **0 MapCheck errors/warnings on load**, **0 `CachedLightingPreExposure` warnings** |
| **Interactables & Core Actors Audit** | **PASS** — All present & unobstructed: `PSMouseDragDoor` (5), `PSSlidingGlassDoor` (4), `PSLabDoor` (2), `PSSlamDoor` (2), `PSBreakerTerminal` (3), `PSFlareBox` (2), `PSHidingSpot` (10), `PSBrokenGlassTrap` (4), `PSExtractionBulkhead` (1), `PSRaptorCharacter` (1), `PSAudioDirector` (1), `PSSectorBWorldBuilder` (1) |

---

## 4. Visual QA Findings (`1600×900` RGB PNGs)

All 13 inspection screenshots were captured headlessly via `Scripts/capture_inspection_views.py` (never saving either `.umap` during capture), and the 5 key Milestone 11 views were visually inspected at full resolution:

- **`docs/screenshots/02_Zone1_Airlock.png` — PASS:** First-person intake airlock view shows the grounded floor power cable running toward the intake shutter, crisp wet concrete reflections, and illuminated Zone 2 cryo pods visible through the neutral observation glass. Zero floating or clipping.
- **`docs/screenshots/03_Zone2_SpecimenHub.png` — PASS:** Intact `SM_LabTube` SE cryo containment pod sits 100% flush on wet concrete beneath its cyan cap ring; `SM_UtilityCart` + `Beaker`/`Flasj` glassware sit grounded against the right glass wall; breached vat + broken glass trap + blood decal on the left remain dramatic and unobstructed; Flare Box #1 glows cleanly.
- **`docs/screenshots/04_Zone3_Genetics_Breakers.png` — PASS:** Heavy stationary `SM_Generator` sits flush beside Breaker #2 in the rear power alcove; server wing desk with `SM_FT93Terminal` is visible behind the left rack; `+30%` Indoraptor looms over the right server rack with clear navigable aisles.
- **`docs/screenshots/05_Zone4_Extraction.png` — PASS:** Extraction bay backup `SM_Generator` sits flush left of the Extraction Bulkhead with its grounded floor cable running straight to the override console; upright and realistically tipped `SM_UtilityCart` props frame the perimeter while leaving wide `>= 340 cm` kiting lanes completely clear.
- **`docs/screenshots/13_LabAssets_Showcase.png` *(NEW)* — PASS:** Close-up hero verification in Zone 2 Observation Hub confirms `SM_LabTube` NW pod grounded flush on wet concrete with crisp metallic collar/handle PBR detail, `SM_FT93Terminal` resting flush on the Observation Desk with a sharp glowing green tactical screen (confirming clean 8K→2K texture downscale), `Beaker` + `Grad` glassware flush on the tabletop, under-desk hiding spot fully crouch-clear, and zero floating, wrong scale, upside-down orientation, checkerboard textures, or wall clipping.

---

## 5. SSD Storage & Asset Size Verification

| Metric | Value |
|---|---|
| **`Content/Environment/LabAssets/` Total Size** | **84 MB** (`FT93Terminal` 47 MB — down from 272 MB raw 8K PNGs; `IndustrialSwitch` 8.0 MB; `PlantStereo` 6.4 MB; `Generator` 6.3 MB; `UtilityCart` 4.3 MB; `LabShelf` 3.8 MB; `PortableGenerator` 2.9 MB; `LabApparatus` 2.0 MB; `LabTube` 1.7 MB; `DNALabMachine` 1.2 MB) |
| **`/Volumes/SSD-250GB` Free Space (`df -h`)** | **93 GiB available** (`140 GiB` used / `233 GiB` total, `61%` capacity) |
| **Git Hygiene** | `Models/` ignored in `.gitignore`; `/tmp/ps_lab_assets_staging/` removed; zero `Intermediate/`, `Saved/`, `Binaries/`, or temp files tracked; all `.uasset`/`.umap`/`.png` tracked via Git LFS |
