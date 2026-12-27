# Milestone 16.2 Checkpoint Report — Primal Silence

**Date:** 2026-12-27  
**Branch:** `main` (local commit only — **NO remote push**)  
**Target Build:** `PrimalSilenceEditor Mac Development` (Unreal Engine 5.9, Apple M3 Pro, Metal SM6)  
**Compile Result:** **SUCCEEDED — 0 errors, 0 project warnings** (`14.66 s` UBA compile / `21 s` total, Apple Clang 21.1.6)  
**Disk Health (`/Volumes/SSD-250GB`):** `149 GiB / 233 GiB` used (`84 GiB` available, `64%` capacity)  
**Untouched Maps Integrity:** `L_SectorB_Greybox.umap`, `L_DinoGym_Showcase.umap`, and Modular SciFi Season 1/2 source maps **100% untouched** by Milestone 16.2.

---

## 1. Executive Summary — All 8 Milestone 16.2 Deliverables

### Track A — Indoraptor `+20%` Scale, `-20%` Footstep Shake, Face-to-Face Jumpscare, Wall-Clip Pullback & Far Spawn (`@raptor-scale-jumpscare`)
1. **`+20%` Indoraptor Scale (`PSRaptorCharacter.h/.cpp`):**
   - Scaled `IndoraptorMeshScale` from `2.83f` to **`3.40f`** (`IndoraptorMeshScale3D = (3.43, 3.86, 3.40)`), proportionally scaling quadruped crouch drop and leg/arm floor-seating IK clamps so feet and forelimb palms remain flush on `GroundZ`.
2. **`-20%` Running Ground Shake (`PSRaptorCharacter.cpp`):**
   - Multiplied footstep `ShakeIntensity` by **`0.80f`** in `OnFootPlant()` to reduce running camera thump while keeping heavy predatory presence.
3. **Face-to-Face Jumpscare Capture (`PSRaptorCharacter.h/.cpp`):**
   - Expanded `CaptureRadius` to **`300.f`**; `CheckCaptureOverlap()` calls `StopMovement()`, zeroes velocity, enforces `255–265 cm` stand-off and snaps yaw directly toward the player, plays loud spatial + 2D `SFX_Raptor_CaptureJumpScare`, and drives a `0.00–0.45 s` wide jaw/skull-lift lunge (`54°` jaw) followed by a `0.45–0.65 s` snap-bite.
   - Exposed `GetHeadAudioLocation()` as `public` returning live `head-jaw_016` world position for exact player camera jaw-tracking.
4. **Zero Wall-Poking Prevention (`PSRaptorCharacter.h/.cpp`):**
   - Upgraded `ComputeForwardWallPullback()` to a 14-ray multi-height (`Z+180`, `Z+95`), multi-angle (`0°, ±18°, ±36°, ±55°`, `310 cm`, `ECC_WorldStatic` + `ECC_Visibility`) sweep pulling the mesh back up to **`-190 cm`** (`28.f` approach / `8.f` recovery), plus `±90°` (`160 cm`) lateral wall checks clamping `PatrolLookTargetYaw` / `DesiredNeckYaw`.
5. **Far Safe Spawn (`PSRaptorAIController.h/.cpp`):**
   - Raised `SafeSpawnMinDistFromPlayer` to **`7000.f`** (`70 m`); `RelocateToRandomSafeSpawn()` sorts valid candidates descending by distance from the player and randomly selects from the furthest 50%.

### Track B — Ghost Mode `[X]` Remap & Player Jumpscare Camera Lock-On (`@player-ghost-jumpscare`)
6. **Ghost Mode Remapped to `[X]` (`PSPlayerController.cpp`, `PSDebugHUD.cpp`):**
   - Remapped `ToggleGhostModeAction` from `EKeys::F9` to **`EKeys::X`** (zero key conflicts), updated debug HUD banner to `[X] GHOST MODE: INVISIBLE TO DINOSAUR` and legend to `[X] Ghost Mode`, and immediately disengages `StalkAmbush`, `SneakAttack`, `Chase`, and `SuspiciousLockOn` back to `Patrol` when toggled on.
7. **Player Jumpscare Camera Lock-On (`PSPlayerCharacter.h/.cpp`):**
   - Replaced `bCaptureJumpScareActive` with `bIsCapturedJumpScare`; `TriggerCaptureJumpScare()` immediately locks all movement/look/action inputs, stops sprint/peek/drag, calls `StopMovementImmediately()` + `DisableMovement()`, whips toward `Raptor->GetHeadAudioLocation()` (fallback `+165 cm Z`), and triggers high-frequency camera shake (`3.2f`, `0.85 s`, `78.f` freq mult).
   - `UpdateCameraFeedback()` continuously tracks the jaws (`RInterpTo` `24.f`) and zooms `FirstPersonCamera` FOV from **`90°` -> `68°`** (`14.f` interp).

### Track C — Removal of All Virtual Hull/Occlusion Walls (`@remove-virtual-walls`)
8. **Clean Geometry Restoration (`Scripts/build_scifi_combined_map.py`, `Content/Maps/L_SciFiFacility_Playable.umap`):**
   - Removed `spawn_opaque_hull_slab()`, `M_PS_OpaqueHullDark` wall-backing slabs, and under-floor/skirt slabs; added stale `PS_Hull*` / `PS_Skirt*` purge and audit.
   - Rebuilt `L_SciFiFacility_Playable.umap` against the newly compiled Milestone 16.2 C++ binary: verified **`PS_Hull_* = 0`**, **`PS_Skirt_* = 0`**, while preserving all `14` flush exterior window glass seals (`PS_GlassSeal_*`), `40` horror decals, `99` ceiling-tucked lights (`0` floating, `0` blocking), and `100%` valid `62/300` NavMesh.

---

## 2. Verification & NavMesh Audit Matrix (`L_SciFiFacility_Playable`)

| Verification Gate | Result | Details |
| :--- | :---: | :--- |
| **C++ Build (`PrimalSilenceEditor Mac Development`)** | **PASS** | `0` errors, `0` project warnings (`14.66 s` UBA, Apple Clang 21.1.6) |
| **Virtual Hull & Skirt Wall Audit** | **PASS** | **`PS_Hull_* = 0`**, **`PS_Skirt_* = 0`** (`14` flush `PS_GlassSeal_*` window seals preserved) |
| **Zero Old Props & Mission Actors** | **PASS** | `PSBreakerTerminal = 0`, `PSExtractionBulkhead = 0`, `PSFlareBox = 0`, `PSHidingSpot = 0`, `PSAccessCardPickup = 0` (pre-spawned), **`PSEscapeDoor = 1`** at `(3970.0, 6050.0, 10.2)` |
| **Horror Decals & Waypoints** | **PASS** | **`40`** `PS_Decal_*` horror decals (`NoCollision + NoNav`), **`18`** `PSPatrolWaypoint` nodes, `1` `PlayerStart`, `1` `PSRaptorCharacter` |
| **60 cm Overhead Light & Flicker Audit** | **PASS** | `99` positional lights audited (`90` `SpotLight` + `9` `PSDynamicLightActor`: **`7` `FlickeringCeiling`** + `2` `RotatingBeacon`), **`0`** floating lights (`60 cm` overhead trace), **`0`** blocking light fixtures |
| **RecastNavMesh (`62 / 300`, slope `46°`)** | **PASS** | **`40 / 40` (`100.0%` VALID, zero partial paths)** across all `18` `PS_WP_*` waypoints + `APSEscapeDoor` from both `PlayerStart` & `PS_Indoraptor`, plus `PlayerStart <-> PS_Indoraptor` |
| **C++ M16.2 Runtime Properties** | **PASS** | `IndoraptorMeshScale = 3.40f`, `CaptureRadius = 300.0f`, `SafeSpawnMinDistFromPlayer = 7000.0f` (`70 m`) |
| **MapCheck** | **PASS** | **`0`** MapCheck errors (`26` upstream third-party ModSci static-mesh collision warnings only) |
| **Source & Gym Maps Integrity** | **PASS** | `L_SectorB_Greybox.umap`, `L_DinoGym_Showcase.umap`, and Season 1/2 source maps untouched by Milestone 16.2 |
| **Disk Usage (`/Volumes/SSD-250GB`)** | **PASS** | `149 GiB` used / `84 GiB` available (`64%` capacity) |

---

## 3. High-Resolution Architectural Maps & Visual QA (`Scripts/capture_detailed_topdown_m16_2.py`, read-only — zero map saves)

1. **`docs/screenshots/41_SciFiMap_Detailed_TopDown_Full.png`** (`2400×1800`) — **PASS:** Crisp, brightly lit orthographic top-down architectural overview of the entire combined Season 1 + Connecting Bridge + Season 2 facility with roofs/ceilings hidden so every corridor, room, doorway, glass window, and junction is clearly visible, annotated with all 18 room/zone patrol waypoints (`00–17`), `PlayerStart`, `Escape Door`, `Indoraptor Spawn (148 m)`, dashed `70 m` Safe Spawn Zone arc, compass, legend, and exact `0–50 m` orthographic scale bar.
2. **`docs/screenshots/42_SciFiMap_MultiLevel_Decks.png`** (`2400×1800`) — **PASS:** 2×2 vertical architectural deck sheet showing all 4 facility decks cleanly: **Deck 0** (Lower Recessed Engineering Bay, `Z = -65 cm`, showing the Indoraptor inside the pit), **Deck 1** (Main Ground Floor & Connecting Bridge, `Z = +10 cm`), **Deck 2** (Mid Mezzanine & Stairwell Level, `Z = +450 cm`), and **Deck 3** (Upper Observatory & Catwalks, `Z = +1050 cm`).
3. **`docs/screenshots/43_Raptor_20PctLarger_NoWallPoke_Jumpscare.png`** (`2400×900`) — **PASS:** 3-panel Indoraptor QA proof confirming (1) `+20%` scale (`3.40f`) towering corridor footprint with grounded floor-seated IK, (2) zero snout/jaw wall-poking near an angled Sci-Fi corridor wall via 14-ray forward pullback (`-190 cm` max), and (3) face-to-face jumpscare jaw framing (`255 cm` stand-off, `68°` zoomed FOV).
