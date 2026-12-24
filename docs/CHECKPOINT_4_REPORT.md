# Primal Silence — Checkpoint 4 Report (Milestone 4: Expanded Sector B Lab, Raptor Tuning & Visual Inspection)

**Date:** 2026-12-24  
**Engine:** Unreal Engine 5.9 (`PrimalSilenceEditor`, macOS arm64 Development)  
**Map Verified:** `/Game/Maps/L_SectorB_Greybox` (`Content/Maps/L_SectorB_Greybox.umap`, `220,790` bytes)

---

## 1. Build & Map Verification Status

- **Headless Development Editor Build:** **PASSED (0 errors, 0 warnings)**
  - Command: `Build.sh PrimalSilenceEditor Mac Development -Project="/Volumes/SSD-250GB/Primal-Silence/PrimalSilence.uproject" -WaitMutex -NoHotReloadFromIDE`
  - Output binary: `/Volumes/SSD-250GB/UnrealEngine/UE_5.9/Engine/Binaries/Mac/UnrealEditor` (`libUnrealEditor-PrimalSilence.dylib`)
  - Compiled all 11 UBA actions (`PSPlayerCharacter.cpp`, `PSRaptorCharacter.cpp`, `PSRaptorAIController.cpp`, `PSFlareBox.cpp`, `PSBreakerTerminal.cpp`, `PSSlamDoor.cpp`, `PSExtractionBulkhead.cpp`, `PSHidingSpot.cpp`, `PSSectorBLayoutActor.cpp`, `Module.PrimalSilence.cpp`, and link) cleanly in **20.44s**.
- **Headless Map Verification (`UnrealEditor-Cmd`):** **PASSED (0 missing asset warnings)**
  - Loaded `/Game/Maps/L_SectorB_Greybox` cleanly (`MAP_LOADED: True`).
  - Verified **`64` total level actors** and **`340` ISM prop/architecture instances** on `APSSectorBWorldBuilder`.
  - Confirmed `CeilingMesh` is **NOT hidden** in the saved map (`visible=True`, `hidden_in_game=False`, `tags=['CeilingMesh']`, `instances=1`).
  - Confirmed dynamic `ANavMeshBoundsVolume` (`Origin=(4000, 3250, 220)`, `Extent=(4200, 3450, 420)`) and `RecastNavMesh` are present and rebuilt.

---

## 2. Gameplay Tuning & Diegetic Visual Readability

### Track 1 — Player Sensitivity & Velociraptor Tuning (`Player/`, `AI/`)
- **Player Look Sensitivity (`PSPlayerCharacter.h`):** Lowered `MouseLookSensitivity` default from `0.6f` to `0.45f`.
- **110° Total Raptor Sight Cone (`PSRaptorCharacter.cpp`, `PSRaptorAIController.h/.cpp`):** Widened both LOS half-angle check and AI Perception `SightConfig->PeripheralVisionAngleDegrees` / `SightHalfAngleDeg` to `55.f` degrees (`110°` total FOV).
- **0.75-Second Chase Telegraph Wind-Up (`PSRaptorCharacter.h/.cpp`, `PSRaptorAIController.h/.cpp`):** Entering `EPSRaptorState::Chase` from any non-Chase state starts a `0.75s` `ChaseTelegraphTimer`. During wind-up, the raptor halts movement (`SetMaxWalkSpeed(0.f)`), faces the player, enters a crouched head-low wind-up pose (`SetChaseTelegraphing(true)`), plays `SFX_Raptor_ChaseShriek`, and suppresses contact capture before bursting into full sprint.
- **Chase Speed Tuning (`PSRaptorCharacter.h/.cpp`):** Adjusted `ChaseSpeed` from `720.f` to `675.f` cm/s (faster than Player Sprint `600.f` cm/s while giving 4–6 seconds of tense chase to reach an escape valve).
- **Raptor Breathing Audibility (`PSRaptorCharacter.cpp`):** `BreathAudioComp` (`SFX_Raptor_BreathSniff`) remains active during `Patrol` (`0.45f` volume) and at `1.0f` during `Investigate`, `Search`, `StalkAmbush`, and `SuspiciousLockOn` (muted in `Chase`/`Flinch`), with spatialized/occluded attenuation override (`450.f` cm inner radius, `2600.f` cm falloff).
- **15-Second Zone 1 Anti-Spawn-Camp Rule (`PSRaptorAIController.h/.cpp`):** Tracks `RunElapsedTime`; during the first `15.0s`, `PickNextPatrolWaypoint()` skips any waypoint in `Zone1` / `Airlock` or `X < 1800.f` unless overridden by wing-wide loud noise (`FlareBoxBreak`, `DoorSlam`, `ExtractionGrind`, `BreakerReset`, or `Strength >= 0.85f`).

### Track 2A — Diegetic Visual Readability Upgrades (`Interactables/`)
- **`PSFlareBox`:** Upgraded crimson beacon `AccentLight` (`3500` cd, `550` cm radius, `FLinearColor(1.0f, 0.08f, 0.05f)`) + 4 emissive red frame trim strips around the glass box (dimmed when broken/empty).
- **`PSBreakerTerminal`:** Added `BeaconHousingMesh`, `StatusLightBarMesh`, and cylindrical `BeaconCapMesh`; `IndicatorLight` (`600` cm radius) pulses amber-red (`~4000` cd) when Active & Unpowered, glows steady emerald-green (`3500` cd) when Powered, and stays dark-grey (`0` cd) when Inactive.
- **`PSSlamDoor`:** Added steel jamb post, dual-sided glowing override control panels + dual-sided `UPointLightComponent`s (green = ready to slam, red = slammed/blocking), and a 5-stripe yellow/black hazard header bar above the doorway.
- **`PSExtractionBulkhead`:** Added 4 reinforced vertical bulkhead buttress ribs, illuminated status console (red locked -> amber/green unlocked -> flashing bright red during 15s grind -> steady green open), and overhead pulsing red extraction beacon (`~6000` cd, `900` cm radius).
- **`PSHidingSpot`:** Added grounded `FloorClearanceStripMesh` and low-intensity `DiegeticCueLight` (`600` cd clamped `<= 800`, `220` cm radius clamped `<= 250`, dimming further when concealed so shadow stealth / `PSVisibilityComponent` remains unaffected).

---

## 3. Expanded Sector B Lab Layout (`80m x 65m`)

Upgraded `APSSectorBWorldBuilder` (`Source/PrimalSilence/Core/PSSectorBLayoutActor.h/.cpp`) from `60m x 50m` to an enclosed **`80m x 65m`** (`8000 x 6500 x 420 cm`, `X: 0..8000`, `Y: 0..6500`) multi-loop research wing with zero long dead ends:

| Zone | Coordinates (`cm`) | Key Features & Sightlines |
| :--- | :--- | :--- |
| **Zone 1: Intake Airlock & Security Vestibule** | `X: 0..1500`, `Y: 1800..4400` | `APlayerStart` `(420, 3100, 100)` facing East toward the rusty intake shutter `(1500, 3100)`, security desk + monitor bank, and flanking clear glass viewports peeking into Zone 2. |
| **Zone 2: Cryo-Specimen Observation Hub** | `X: 1500..4600`, `Y: 400..6100` | Figure-8 loop around a glass-walled observation room with 4 illuminated Cryo-Specimen Cylinders (SW cylinder cracked/breached), central Flare Box #1, 2 Heavy Slam Doors, 4 under-desk hiding spots, and 2 secondary drag doors. |
| **Zone 3: Genetics, Server Wing & Maintenance Loop** | `X: 4600..7800`, `Y: 400..4400` | Parallel server rack aisles, 3 candidate `APSBreakerTerminal`s, low-ceiling (`125 cm` soffit) Maintenance Crawlspace with `APSCrawlspaceNavBlocker` + 2 hiding spots, Flare Box #2, 2 secondary drag doors, and Velociraptor spawn `(6200, 1800, 100)`. |
| **Zone 4: Extraction Bulkhead Bay** | `X: 5200..7800`, `Y: 4400..6100` | Reinforced bulkhead ribs, industrial cargo crate cover, red extraction beacons, and `APSExtractionBulkhead` at `(7760, 5250, 0)`. |

### Verified Actor & ISM Prop Counts (`L_SectorB_Greybox.umap`)
- **Total Level Actors:** **`64`**
  - `1` `PSSectorBWorldBuilder`, `1` `NavMeshBoundsVolume`, `1` `RecastNavMesh`, `1` `PlayerStart`
  - `5` `PSMouseDragDoor` (1 intake + 4 secondary), `2` `PSSlamDoor`, `2` `PSFlareBox`, `6` `PSHidingSpot` (4 under-desk + 2 crawlspace), `1` `PSCrawlspaceNavBlocker`
  - `3` `PSBreakerTerminal`, `1` `PSExtractionBulkhead`, `14` `PSPatrolWaypoint` (`Zone2`/`Zone3`/`Zone4`), `1` `PSRaptorCharacter`
  - `1` `PSAudioDirector` (10 spatialized drip emitters), `1` `ExponentialHeightFog`, `23` `PointLight`s
- **Total ISM Instances (`APSSectorBWorldBuilder`):** **`340`**
  - `71` walls, `1` floor, `1` ceiling (`CeilingMesh`), `88` trim/desks/racks/crates/ribs, `63` glass mullions, `8` LOS-transparent glass panes, `20` yellow hazard accents, `17` red hazard accents, `20` pipes/cylinder caps, `7` specimen glass/shards, `31` cyan screens/LEDs, `13` amber screens/LEDs.

---

## 4. Automated Visual Inspection Screenshots

All **6** inspection screenshots were captured via `Scripts/capture_inspection_views.py` (`1600x900`, 24-bit RGB PNG, `CeilingMesh` hidden in-memory only for `01_Map_TopDown.png`, map never resaved) and visually verified:

| File | Resolution | Size | Verified Content |
| :--- | :---: | ---: | :--- |
| `docs/screenshots/01_Map_TopDown.png` | `1600x900` | 1.1 MB | Full `80m x 65m` Sector B top-down overview showing all 4 zones, loops, specimen hub, server wing, crawlspace, and extraction bay. |
| `docs/screenshots/02_Zone1_Airlock.png` | `1600x900` | 1.0 MB | First-person `PlayerStart` eye-height view of the red-lit intake shutter and flanking glass viewports into Zone 2. |
| `docs/screenshots/03_Zone2_SpecimenHub.png` | `1600x900` | 1.4 MB | Cryo-Specimen Observation Hub interior with glowing crimson Flare Box #1, illuminated cyan containment cylinders, and under-desk hiding cue. |
| `docs/screenshots/04_Zone3_Genetics_Breakers.png` | `1600x900` | 1.3 MB | Zone 3 view framing the low-ceiling Maintenance Crawlspace entrance, amber-lit Genetics Core Breaker archway, and Server Wing corridor. |
| `docs/screenshots/05_Zone4_Extraction.png` | `1600x900` | 1.0 MB | Extraction Bulkhead bay showing reinforced ribs, cargo cover crates, illuminated status console, and red extraction beacons. |
| `docs/screenshots/06_Raptor_Closeup.png` | `1600x900` | 1.4 MB | Well-lit three-quarter close-up of the Velociraptor proxy in the Zone 3 Server Wing corridor. |

---

## 5. Storage & Git LFS Status

- **External SSD (`/Volumes/SSD-250GB`):** **94 GiB free** (`139 GiB` used / `233 GiB` total, 60% capacity)
- **Repository Workspace Size:** `1.2 GB` total (`Content/`: `3.5 MB`, `docs/screenshots/`: `7.3 MB`)
- **Git LFS Tracking:** Verified `Content/Maps/L_SectorB_Greybox.umap` and `docs/screenshots/*.png` are tracked via `filter=lfs` (`.gitattributes`).
