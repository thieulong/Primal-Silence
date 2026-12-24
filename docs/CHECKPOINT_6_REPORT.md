# Milestone 6 Checkpoint Report — Locked Exposure, Neutral Reflective Glass, Physical Light Fixtures, Per-Bone Indoraptor Animation & Organic Audio

**Project:** *Primal Silence* (Unreal Engine 5.9, macOS arm64 / Metal RHI)  
**Branch:** `main`  
**Build Status:** `PrimalSilenceEditor` Mac Development — **Succeeded (0 errors, 0 warnings, 12.43s)**  
**Map Load Verification:** `Content/Maps/L_SectorB_Greybox.umap` — **0 missing asset warnings, 0 MapCheck warnings, 0 `CachedLightingPreExposure` warnings** (`PostProcessVolume=1`, `PSAudioDirector=1`, `PSRaptorCharacter=1`, `PointLights=23`, `NavBounds=1`, `RecastNav=1`)

---

## 1. Permanent Exposure Lock & Neutral Reflective Horror Glass

### Engine Pre-Exposure Guard (`Config/DefaultEngine.ini`)
Added permanent auto-exposure and pre-exposure guards under `[/Script/Engine.RendererSettings]` (keeping all Software Lumen and Map/GameMode settings intact) so Lumen never drifts to `-13.5 EV` or clips to a white screen:
- `r.DefaultFeature.AutoExposure=False`
- `r.DefaultFeature.AutoExposure.Method=2` (Manual)
- `r.DefaultFeature.AutoExposure.ExtendDefaultLuminanceRange=True`
- `r.EyeAdaptation.CachedLightingPreExposure=1`
- `r.EyeAdaptation.PreExposureOverride=1.0`

### Level Post-Process Volume Lock (`PSSectorBLayoutActor.cpp`)
Locked the unbound `APostProcessVolume` (`PS_SectorB_HorrorPostProcess`) mathematically so EV100 cannot drift even in pitch-dark corners:
- `AutoExposureMethod = EAutoExposureMethod::AEM_Histogram`
- `AutoExposureMinBrightness = 0.35f` and `AutoExposureMaxBrightness = 0.35f` (`Min == Max == 0.35f`)
- `AutoExposureBias = 0.0f`, `AutoExposureSpeedUp = 20.0f`, `AutoExposureSpeedDown = 20.0f`
- `VignetteIntensity = 0.35f`

### Neutral Reflective Horror Glass (`M_PS_ContainmentGlass` & `PSSectorBLayoutActor.cpp`)
- Rebuilt `Content/Materials/M_PS_ContainmentGlass.uasset` via `Scripts/create_pbr_materials.py` (`build_containment_glass`, 0 shader errors):
  - Removed the heavy green/cyan tint -> neutral smoked architectural glass `BaseTint = (0.08, 0.09, 0.10, 1.0)`, `EmissiveStrength = 0.0`.
  - Fresnel-driven `Opacity = 0.22 -> 0.42` at grazing angles, `Roughness = 0.05`, `Specular = 0.95`.
  - `BLEND_Translucent`, `TLM_SURFACE_PER_PIXEL_LIGHTING`, `screen_space_reflections = True`, `two_sided = True`, `used_with_instanced_static_meshes = True`.
- Updated `ObservationGlassInstances`, `SpecimenGlassInstances`, and `GlassShardInstances` in `PSSectorBLayoutActor.cpp` to neutral smoked tint `(0.08, 0.09, 0.10, 1.0)` with `EmissiveStrength = 0.0f`.

---

## 2. Architectural Snap-Grid Cleanup & Physical Light Fixtures

### Architectural Snap-Grid Audit (`PSSectorBLayoutActor.h/.cpp`)
- Eliminated corner z-fighting across Zones 1–4 (added 4 Observation Room corner posts, trimmed T-junctions and crawlspace ceilings, flushed `30 cm` glass partitions with evenly spaced mullions).
- Removed the Zone 4 North structural rib column that previously impinged on the `X=7600` doorway.
- Verified all doorway clearances remain `292–295 cm` (giving the `2.50 m` Indoraptor smooth navigation everywhere) and all desks, lab benches, server racks, and crates sit flush at `Z = 0.0f` without blocking main NavMesh lanes.

### Zero Floating Lights — Physical Fixtures on All 23 `APointLight`s
Upgraded `SpawnLabLight(...)` with explicit fixture archetypes so **100% of the 23 `APointLight`s** are anchored to physical geometry:
- **`CeilingFluorescent`:** Twin vertical steel suspension rods anchored to `CeilingZ`, metallic housing shroud, and emissive `FluorescentTubeInstances` tube directly above the light.
- **`EmergencyStrobe`:** Ceiling conduit mounting bracket, dark steel protective cage, and glowing red `RedBeaconInstances` lens directly above the light.
- **`SpecimenCap`:** Positioned inside the metallic specimen containment cylinder top cap (intact tubes) or breached pedestal (wrecked tubes).
- **`WallMonitorSconce`:** Flush wall-mounted sconce/monitor-bar housing on the Zone 1 North wall directly above the light.

### Re-Baked `L_SectorB_Greybox.umap` Metrics
- `PSSectorBWorldBuilder`: `93` walls, `183` trim/props, `33` rubble chunks, `58` pipes, `10` glass shards, `70` spawned actors (`73` total level actors).
- `PointLights = 23` (0 floating), `PostProcessVolume = 1`, `PSRaptorCharacter = 1`, `NavMeshBoundsVolume = 1`, `RecastNavMesh = 1` (dynamic NavMesh rebuilt).

---

## 3. Indoraptor Mouth-Light Removal, Reptilian Scale Shader & Per-Bone Skeletal Animation

### Mouth-Light Bug Removed (`PSRaptorCharacter.h/.cpp`)
- Permanently disabled `EyeGlowLight` (`Intensity = 0.f`, `SetVisibility(false)`, `SetHiddenInGame(true)`, `SetActive(false)`) across constructor, `SetupIndoraptorMesh`, and `BeginPlay`, and removed all `EyeGlowLight` state updates in `OnAIStateChanged`.
- Mouth interior is now completely dark and organic; only the emissive amber slit eyes on `Object_180` (`M_Indoraptor_Eyes`) glow.

### Anti-Aliased Reptilian Scale Shader (`Scripts/import_indoraptor.py` -> `M_Indoraptor_Body_Scales.uasset`)
- Created and Metal-compiled `Content/Characters/Indoraptor/M_Indoraptor_Body_Scales.uasset` (`used_with_skeletal_mesh = True`, `two_sided = True`, 0 shader errors) and assigned to `Object_178` (`IndoraptorMeshScale = 1.96f`, `2.50 m` height, `48/105` capsule, wall-bite LOS check intact).
- **BaseColor:** `indoraptor_jwe_texture_0 * (0.22, 0.22, 0.25)` modulated by subtle `0.86–1.0` scale crevice AO for a sleek obsidian-black hide with subtle gold lateral stripe.
- **Anti-Aliased Scale Normal:** Smooth UV-space finite-difference normal perturbation (`NOISEFUNCTION_SIMPLEX_TEX`, `uv_scale = 22.0`, `scale = 1.5`, `levels = 2`, `eps = 0.05`, strength `0.55`) — caught and resolved an initial `DDX/DDY * 3.2` specular firefly/static artifact during visual inspection!
- **Roughness / Specular / Rim:** Wet-organic Roughness `0.36–0.52` (`NOISEFUNCTION_VORONOI_ALU`, `scale = 1.35`, `levels = 1`), `Specular = 0.45`, `Metallic = 0.02`, subtle dark Fresnel rim (`Exp = 4.5`, `(0.015, 0.018, 0.022)`).

### Real Per-Bone Skeletal Animation (`UPoseableMeshComponent` in `PSRaptorCharacter.h/.cpp`)
- Added `UPoseableMeshComponent* IndoraptorPoseableMesh` driving `Object_178` (`GetMesh()` hidden to prevent double-render; `IndoraptorEyesMesh` synced via `SetLeaderPoseComponent(IndoraptorPoseableMesh)`).
- Single-pass `O(N)` forward kinematics over `RefSkeleton` applying component-space delta rotations every tick in `UpdateProceduralAnimation(float DeltaTime)` + exposed `UFUNCTION(BlueprintCallable) void ApplyPreviewStridePose(float GaitPhase = 0.35f, bool bOpenJaw = true)`.
- **Exact Animated Bone Names (Verified on 172-Bone `Object_178`):**
  - **Pelvis & Alternating Bipedal Legs (9 bones):** `pelvis_01`, `leg-right-thigh_090`, `leg-right-knee_091`, `leg-right-horselink_092`, `leg-right-ankle_093`, `leg-left-thigh_0107`, `leg-left-knee_0108`, `leg-left-horselink_0109`, `leg-left-ankle_0110`
  - **Dynamic Tail Counterbalance Chain (9 bones):** `tail-1_081`, `tail-2_082`, `tail-3_083`, `tail-4_084`, `tail-5_085`, `tail-6_086`, `tail-7_087`, `tail-8_088`, `tail-9_089`
  - **Spine, Neck, Head & Jaw (10 bones):** `spine-lower_04`, `spine-middle-1_05`, `spine-middle-2_06`, `spine-upper_07`, `head-neck-lower_011`, `head-neck-middle-1_012`, `head-neck-middle-2_013`, `head-neck-middle-3_014`, `head-neck-upper_015`, `head-jaw_016`
  - **Forearms & Claws (6 bones):** `arm-right-shoulder-2_039`, `arm-right-elbow_040`, `arm-right-wrist_041`, `arm-left-shoulder-2_061`, `arm-left-elbow_062`, `arm-left-wrist_063`

---

## 4. Deeper Organic Dinosaur Vocalizations (`Scripts/generate_horror_audio.py`)

Replaced pure sine/FM siren synthesis on all 4 predator vocalizations with biquad/SVF trachea & chest formant filter banks (`140 / 380 / 820 / 2100 Hz` + downward sweeps), pitch-jittered Rosenberg glottal pulse trains (`55–135 Hz`), `18–35 Hz` guttural rattle modulation, and high-passed breath turbulence. Re-imported cleanly into `Content/Audio/` (`bLooping = False` verified; `/tmp/ps_audio_staging/` cleaned):

| Asset | Duration | Size | Vocal Character |
|---|---|---|---|
| `Content/Audio/SFX_Raptor_LockOnHiss.uasset` | `1.80 s` | `153 KB` | Low guttural chest rumble (`70–110 Hz`) + raspy breathy hiss & throat clicks |
| `Content/Audio/SFX_Raptor_ChaseShriek.uasset` | `1.40 s` | `128 KB` | Explosive deep sub-bass chest punch (`65–140 Hz`) + raspy downward formant snarl |
| `Content/Audio/SFX_Raptor_FlinchRecoil.uasset` | `1.10 s` | `93 KB` | Sharp startled guttural snort/hiss-grunt recoiling downward with heavy breath |
| `Content/Audio/SFX_Raptor_CaptureJumpScare.uasset` | `1.60 s` | `147 KB` | Visceral close-range lunge-roar (`55–120 Hz`) + wet jaw-snap transient |

Total `Content/Audio/` footprint: **`3.3 MB`** (well under the `30 MB` budget).

---

## 5. Visual Inspection Verification (8 × `1600×900` 24-bit RGB PNGs)

Captured via headless `UnrealEditor-Cmd` (`Scripts/capture_inspection_views.py`, locked `0.35` EV exposure, map NEVER saved) and visually inspected:
- **Zero white-out / locked exposure** across all 8 views.
- **Neutral reflective glass** with eerie reflections and zero heavy green/blue tint (`02`, `03`, `07`).
- **Physical light fixtures** clearly anchored to ceilings/walls (`02`, `03`, `04`, `05`, `06`, `07`, `08`) with clean snapped seams.
- **Indoraptor** shows **zero mouth light**, sleek obsidian-black hide with subtle wet-organic sheen (after catching & fixing the initial `DDX/DDY` normal sparkle), glowing amber slit eyes, and real per-bone leg lift, knee bend, tail wave, and wide-open roaring jaw in `08_Indoraptor_MidStride.png`.

| View | Screenshot | Verified Elements |
|---|---|---|
| 1. Top-Down 95m × 75m Overview | ![Map Top-Down](screenshots/01_Map_TopDown.png) | Clean snapped 4-zone grid, zero corner z-fighting, clear doorway lanes |
| 2. Zone 1 Intake Airlock | ![Zone 1 Airlock](screenshots/02_Zone1_Airlock.png) | Locked `0.35` EV, physical ceiling red `EmergencyStrobe` cage, neutral reflective glass viewports |
| 3. Zone 2 Specimen Hub | ![Zone 2 Specimen Hub](screenshots/03_Zone2_SpecimenHub.png) | Locked `0.35` EV, `SpecimenCap` lighting, wet concrete reflections, Flare Box #1 |
| 4. Zone 3 Genetics & Breakers | ![Zone 3 Genetics](screenshots/04_Zone3_Genetics_Breakers.png) | Wrecked server aisles, suspended ceiling fluorescent fixture, glowing Breaker #2 |
| 5. Zone 4 Extraction Bay | ![Zone 4 Extraction](screenshots/05_Zone4_Extraction.png) | Unobstructed doorway clearance, suspended fixtures, cover crates, red beacons |
| 6. Indoraptor Close-Up | ![Indoraptor Close-Up](screenshots/06_Raptor_Closeup.png) | Sleek obsidian-black hide, zero mouth light, glowing amber eyes, grounded on wet floor |
| 7. Fixture & Glass Detail | ![Fixture & Glass Detail](screenshots/07_Fixture_Glass_Detail.png) | Twin-rod suspended `CeilingFluorescent` fixture (`PS_Light_Z2_WestPromenadeFill`) + neutral reflective observation glass |
| 8. Indoraptor Mid-Stride | ![Indoraptor Mid-Stride](screenshots/08_Indoraptor_MidStride.png) | In-memory `ApplyPreviewStridePose(0.35, True)`: lifted leg, bent knee, swinging tail, wide-open roaring jaw, zero mouth light |

---

## 6. Storage & Repository Hygiene

- **SSD Free Space (`/Volumes/SSD-250GB`):** **`93 GiB` free** (`139 GiB` used / `233 GiB` total, `60%` capacity).
- **`Content/` Size:** **`7.8 MB`** total (`Content/Audio/` = `3.3 MB`).
- **Git & LFS Hygiene:** Zero `Intermediate/`, `Saved/`, `Binaries/`, `Models/`, or `__pycache__/` files tracked; all `.uasset`, `.umap`, and `.png` binaries tracked via Git LFS.
