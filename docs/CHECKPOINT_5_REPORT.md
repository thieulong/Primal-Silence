# Milestone 5 Checkpoint Report — Indoraptor, AI/Door Fixes, PBR Horror Materials & 95m × 75m Wrecked Lab

**Project:** *Primal Silence* (Unreal Engine 5.9, macOS arm64 / Metal RHI)  
**Branch:** `main`  
**Build Status:** `PrimalSilenceEditor` Mac Development — **Succeeded (0 errors, 0 warnings, 17.0s)**  
**Map Load Verification:** `Content/Maps/L_SectorB_Greybox.umap` — **0 missing asset warnings, 0 MapCheck warnings** (`PostProcessVolume=1`, `PSAudioDirector=1`, `PSRaptorCharacter=1`, `CeilingMeshVisible=1`)

---

## 1. Indoraptor Import, Rig & Animation Status

- **Source Asset:** `Models/indoraptor-jwe/source/indoraptor_jwe.glb` (excluded from Git via `.gitignore` `Models/`; imported UE `.uasset`s tracked via Git LFS under `Content/Characters/Indoraptor/`).
- **Import Script:** `Scripts/import_indoraptor.py` (UE 5.9 Interchange / `AssetImportTask`).
- **Imported Assets:**
  - Body SkeletalMesh: `/Game/Characters/Indoraptor/indoraptor_jwe/SkeletalMeshes/Object_178.Object_178` (172-bone `_rootJoint_Skeleton`)
  - Eyes SkeletalMesh: `/Game/Characters/Indoraptor/indoraptor_jwe/SkeletalMeshes/Object_180.Object_180` (`SetLeaderPoseComponent(GetMesh())`)
  - Scale/Eye Texture: `/Game/Characters/Indoraptor/indoraptor_jwe/Textures/indoraptor_jwe_texture_0` (`1024×1024` dark obsidian-black & gold-striped scales + amber slit eye)
  - Native UE Materials (`used_with_skeletal_mesh = True`):
    - `/Game/Characters/Indoraptor/M_Indoraptor_Body.M_Indoraptor_Body` (`two_sided = True`, `Roughness = 0.38`, `Specular = 0.65`, `Metallic = 0.06`)
    - `/Game/Characters/Indoraptor/M_Indoraptor_Eyes.M_Indoraptor_Eyes` (`EmissiveColor = TextureSample * 2.4`, `Roughness = 0.14`, `Specular = 0.85`)
- **Scale & Grounding:** Mounted under `IndoraptorPivot` grounded at `-CapsuleHalfHeight` (`-82 cm`), oriented `+X` forward / `+Z` up (`FRotator(0, -90, 90)`), scaled `1.60×`. Verified world-space bounds in `L_SectorB_Greybox.umap`: `MinZ = 12.8`, `MaxZ = 216.9`, **`TotalHeight = 204.1 cm (2.04 m)`** — clears `240 cm` doorways by `36 cm`. All legacy white cube/sphere/cylinder proxy meshes are hidden and disabled when the Indoraptor mesh is loaded.
- **Animation Status:** The source GLB contains **0 embedded animation clips**. `APSRaptorCharacter` drives smooth state-based **procedural animation** in C++: idle breathing, velocity-scaled gait stride bob/sway/roll/yaw, forward sprint pitch lean in `Chase`, coiled crouch-windup during `SetChaseTelegraphing(true)`, curiosity head-tilt in `SuspiciousLockOn`, scan yaw in `Investigate`/`Search`, flare flinch recoil, door-ram kick, and capture bite lunge.

---

## 2. Critical Bug Fixes (Wall-Bite & Nearby Door Hearing)

### Wall-Bite Fix (`Source/PrimalSilence/AI/PSRaptorCharacter.h/.cpp`)
- `APSRaptorCharacter::CheckCaptureOverlap` now requires a verified unobstructed `ECC_Visibility` line-of-sight trace via `UPSEQSHelper::HasLineOfSight` from the Indoraptor's head (`GetActorLocation() + (0, 0, 120)`) to the player's chest (`Player->GetActorLocation() + (0, 0, 35)`), ignoring only the raptor and player pawn.
- `HasLineOfSightToActor` also originates safely inside the capsule (`+120 cm Z`) so the snout cannot see or bite through closed shutters, slam doors, or solid walls.

### Reliable Nearby Door Hearing Fix (`PSMouseDragDoor.h/.cpp`, `PSRaptorAIController.h/.cpp`)
- **`PSMouseDragDoor`:**
  - Reduced `NoiseEmitCooldown` to `0.25 s`.
  - Raised slow/quiet drag hearing range from `300 cm` to **`850 cm`** (`Loudness = 0.35`), scaling up to **`3000 cm`** (`Loudness = 1.0`) for fast drags.
  - Emits a subtle metallic latch click (`PSNoiseTags::DoorDrag`, `Loudness = 0.35`, `MaxRange = 700 cm` + `RecordNoiseDebugPing` + `SFX_Shutter_CreakSlow` at `0.35` volume) on grab (`OnInteract`) and release (`OnInteractRelease`) of non-jammed shutters.
- **`PSRaptorAIController::HandleHearingStimulus`:**
  - Any `PSNoiseTags::DoorDrag` within **`1200 cm`** breaks the Zone 1 15s patrol grace period and immediately interrupts `Patrol`, `Search`, or `StalkAmbush` -> `Investigate` at the door location.
  - Any `PSNoiseTags::DoorDrag` within **`900 cm`** while in `SuspiciousLockOn` immediately escalates to `Chase`.

---

## 3. Real PBR Horror Materials & Locked Pitch-Dark Exposure

- **`Core/PSMaterialHelper.h/.cpp` & `Scripts/create_pbr_materials.py`:**
  - Created, Metal-compiled, and saved 6 procedural PBR `.uasset` materials in `Content/Materials/` (all exposing `BaseTint` and `EmissiveStrength`, with `used_with_instanced_static_meshes = True` for 0 MapCheck warnings and packaged-build compatibility):
    1. `M_PS_WetConcrete` — dark slate-concrete (`0.04–0.07` albedo) with procedural WorldPosition wet reflective puddles (`0.12` wet vs `0.85` dry roughness).
    2. `M_PS_DarkLabWall` — stained industrial concrete wall panels with vertical grime streaks.
    3. `M_PS_RustedMetal` — oxidized dark steel/rust (`Metallic = 0.72`, varied rust roughness).
    4. `M_PS_ContainmentGlass` — translucent (`BLEND_Translucent`, `TLM_Surface`, two-sided) cyan-green glass with Fresnel rim.
    5. `M_PS_HazardStripe` — procedural diagonal weathered warning stripes.
    6. `M_PS_EmissiveBeacon` — dark base with `BaseTint * EmissiveStrength` for beacons, breaker LEDs, and monitors.
  - Replaced all legacy `BasicShapeMaterial` / `WorldGridMaterial` fallbacks across all 15 visible structural ISMs in `APSSectorBWorldBuilder` and all 6 interactables (`PSMouseDragDoor`, `PSSlamDoor`, `PSFlareBox`, `PSBreakerTerminal`, `PSExtractionBulkhead`, `PSHidingSpot`).
- **Locked Pitch-Dark Horror Exposure (`APSSectorBWorldBuilder`):**
  - Unbound `APostProcessVolume` (`AEM_Histogram`, `MinBrightness = 0.25`, `MaxBrightness = 0.65`, `AutoExposureBias = -0.8`, `VignetteIntensity = 0.45`, cool-desaturated `ColorSaturation = (0.82, 0.85, 0.90, 1.0)`).
  - Darker `AExponentialHeightFog` (`FogDensity = 0.045`, deep slate-blue inscattering `(0.008, 0.012, 0.018)`).
  - Stripped bright white corridor fill lights down to `16` sparse flickering red emergency beacons, faint monitor glow, and dim cyan/amber specimen lights so corridors stay genuinely dark and players rely on flares.

---

## 4. Expanded 95m × 75m Wrecked Lab Metrics (`L_SectorB_Greybox.umap`)

| Metric | Value |
|---|---|
| Footprint & Ceiling | `9500 × 7500 cm` (`95m × 75m`), `420 cm` ceiling (`CeilingMesh` visible) |
| Structural & Wreckage ISMs | `93` walls, `113` trim/props, `33` rubble chunks (non-colliding), `29` pipes/cables, `10` glass shards |
| Spawned Gameplay Actors | `63` total (`1` `PlayerStart`, `5` `PSMouseDragDoor`, `2` `PSSlamDoor`, `2` `PSFlareBox`, `9` `APSHidingSpot` [6 under-desk + 3 crawlspace], `2` `APSCrawlspaceNavBlocker`, `3` `APSBreakerTerminal`, `1` `APSExtractionBulkhead`, `18` `APSPatrolWaypoint`, `1` `APSRaptorCharacter`, `1` `APSAudioDirector`) |
| Lighting & Post-Process | `1` unbound `APostProcessVolume`, `1` `AExponentialHeightFog`, `16` sparse `APointLight`s |
| Dynamic NavMesh | `ANavMeshBoundsVolume` covering full map (`Origin (4750, 3750, 220)`, `Extent (4950, 3950, 420)`); main corridors/doorways ≥ `260 cm` clear |

---

## 5. Visual Inspection Verification (6 × `1600×900` RGB PNGs)

Captured via headless `UnrealEditor-Cmd` (`Scripts/capture_inspection_views.py`, map NEVER saved) and visually inspected:
- Real **Indoraptor** skeletal mesh with dark obsidian/gold scales and glowing amber eyes (no white proxy).
- **Zero** `WorldGridMaterial` checkerboard anywhere.
- Genuinely dark, moody horror lighting with wet concrete reflections and readable wrecked lab props.

| View | Screenshot | Verified Elements |
|---|---|---|
| 1. Top-Down 95m × 75m Overview | ![Map Top-Down](screenshots/01_Map_TopDown.png) | Full 4-zone layout with North/South side labs, wet concrete, overhead pipes, 4 specimen vats, tilted server racks, dual crawlspaces |
| 2. Zone 1 Intake Airlock | ![Zone 1 Airlock](screenshots/02_Zone1_Airlock.png) | Dark horror exposure, rusty shutter with hazard header, red emergency beacon, translucent cyan viewports into Zone 2 |
| 3. Zone 2 Specimen Hub | ![Zone 2 Specimen Hub](screenshots/03_Zone2_SpecimenHub.png) | Reflective wet concrete puddles, Flare Box #1 on central rusted pillar, intact + breached/tilted cyan specimen tubes & glass shards |
| 4. Zone 3 Wrecked Server Wing | ![Zone 3 Genetics & Breakers](screenshots/04_Zone3_Genetics_Breakers.png) | Collapsed/tilted server racks with cyan/amber LEDs, overturned desk glow, distant red Breaker Terminal #2 |
| 5. Zone 4 Extraction Bay | ![Zone 4 Extraction](screenshots/05_Zone4_Extraction.png) | Reinforced bulkhead ribs, hazard bulkhead door, cover crates, pulsing red extraction beacons |
| 6. Indoraptor Close-Up | ![Indoraptor Close-Up](screenshots/06_Raptor_Closeup.png) | Full-body `2.04 m` Indoraptor with dark obsidian/gold scales, glowing amber eyes, razor claws, dorsal quills, grounded on wet concrete |

---

## 6. Storage & Git Hygiene

- **SSD Free Space (`/Volumes/SSD-250GB`):** `94 GiB` available (`139 GiB` / `233 GiB` used, `60%` capacity).
- **`Content/` Disk Footprint:** `7.6 MB` total (`3.2 MB` Audio, `4.0 MB` Characters/Indoraptor, `260 KB` Maps, `124 KB` Materials).
- **Git & LFS:** `Models/` ignored via `.gitignore`; zero `Intermediate/`, `Saved/`, or `Binaries/` tracked; `.uasset`, `.umap`, and `.png` assets tracked via Git LFS.

---

## 7. Playtest #4 Notes (Manual PIE Verification Checklist)

1. **Indoraptor Visuals & Doorway Clearance:** Confirm the `2.04 m` dark-scaled Indoraptor stalks cleanly through `240 cm` doorways and exhibits procedural stride/sprint lean/telegraph crouch/head-tilt without clipping walls.
2. **Wall-Bite Fix:** Close a shutter or slam door right in front of the chasing Indoraptor and stand directly against the other side — verify capture never triggers through the closed door/wall.
3. **Nearby Door Hearing:** Slowly drag or latch-click a shutter within `7–12 m` of the patrolling Indoraptor — verify it immediately transitions to `Investigate` (and escalates to `Chase` if within `9 m` during `SuspiciousLockOn`).
4. **Pitch-Dark Horror Exposure & Flares:** Confirm unlit corridors stay genuinely dark (forcing tactical flare strikes/throws) and that wet concrete puddles + emergency beacons read clearly without washing out to beige.
5. **95m × 75m Loop & Crawlspaces:** Test both crouch crawlspaces (`125 cm` soffits) and under-desk hiding spots to verify the Indoraptor cannot path into `UNavArea_Null` vents and flanking loops have zero dead ends.
