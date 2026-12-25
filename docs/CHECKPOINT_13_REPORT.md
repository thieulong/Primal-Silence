# Milestone 13 Checkpoint Report — Gym-Mapped Indoraptor AI & Combined Sci-Fi Facility Map

## 1. Build & Verification Status
- **C++ Build (`PrimalSilenceEditor Mac Development`):** **PASS** — 0 errors, 0 project warnings (`19.97s`).
- **Untouched Maps Verified:** `Content/Maps/L_SectorB_Greybox.umap` and `Content/Maps/L_DinoGym_Showcase.umap` are **100% untouched**.
- **SSD Free Space:** **86 GiB free** (`147 GiB / 233 GiB`, 64% used on `/Volumes/SSD-250GB`).

## 2. Track 1 — Exact 1:1 Dino Gym-Mapped Indoraptor AI
- **Door NavMesh Pass-Through (`PSLabDoor.cpp`, `PSSlamDoor.cpp`):** Set `SetCanEverAffectNavigation(false)` on `APSLabDoor` leaves and unbarricaded `APSSlamDoor` panels (preserving barricaded slam blocking and hard-barrier `APSMouseDragDoor` shutters) so NavMesh connects seamlessly across rooms.
- **Full-Map Patrol (`PSRaptorAIController.cpp`):** `PatrolPauseChance = 0.25f`, `PatrolPauseDuration = 1.5–2.5s`, distant cross-wing roaming, alternating `165 cm/s` 4-legged prowl and `300 cm/s` trot bursts, stationary-only 2-legged scan (`RealSpeed2D < 30 cm/s`), and rare ambient roars.
- **Detection & Chase Flow (`PSRaptorAIController.h/.cpp`, `PSRaptorCharacter.h/.cpp`):**
  - `ChaseSpeed = 620 cm/s`, `SneakAttackSpeed = 260 cm/s`.
  - Back turned (`!IsPlayerLookingAtRaptor(..., 62°)` & `Dot < -0.25`) → silent 4-legged `SneakAttack`.
  - Face-to-face / player turns around (`> 450 cm`) → `2.0s` Bend-Down Ambush Lock-On (closed mouth, eyes locked on player) → instant full-speed 2-legged `Chase`; `<= 450 cm` → immediate `Chase`.
  - Dark (`IlluminationScore < 0.25`) → `4.5s` Curious (`SuspiciousLockOn`) creeping closer; escalates immediately on movement/cursor/light, or after `4.5s` still: **80%** Disappointed Head Shake + `Patrol` / **20%** instant `Chase`.
  - `Chase` forces `DesiredHeadRoll = 0.f` + `-CurrentBodyRoll` counter-leveling; Attack Bite triggers strictly on lethal capture (`bCaptureTriggered`); unseen hide / lost sight rushes `LastKnownPlayerLocation` → `Search` → Disappointed Head Shake → `Patrol`.
- **Flare Distraction Overhaul:** Deleted legacy `22 rad/s` `IsFlinching()` sky-headshake; added `IgnoredFlares` set on `APSRaptorAIController`. New lit flares within `600 cm` are permanently added to `IgnoredFlares`, trigger stop + face flare + `1.85s` Roar + `0.8s` Disappointed Head Shake (`~3.25s`), then transition to `1000 cm` `Search`.

## 3. Track 2 — Combined Playable Sci-Fi Facility (`L_SciFiFacility_Playable.umap`)
- **Level Assembly (`Scripts/build_scifi_combined_map.py`):** Combined Modular SciFi Season 1 (`Map1.umap`) and Season 2 (`Example_Dynamic.umap`) side-by-side on the same floor Z, connected via a raised-headroom modular sci-fi corridor bridge (`+60 cm` ceiling/truss clearance for the `3.61 m` Indoraptor).
- **Dark Survival-Horror Atmosphere:** Dimmed harsh overheads, preserved/enhanced crimson emergency lighting, locked `PS_Horror_PostProcessVolume` exposure (zero `-13.5 EV` white-outs), and subtle exponential height fog.
- **Navigation & Gameplay Wiring:** Configured `SupportedAgents` (`AgentRadius = 62.0`, `AgentHeight = 300.0`) in `Config/DefaultEngine.ini`, rebuilt `RecastNavMesh` across the combined facility, set GameMode Override to `APSGameMode`, and placed `APlayerStart`, `APSRaptorCharacter` (`>= 25 m` away), 14 `APSPatrolWaypoint`s across both wings, 3 `APSBreakerTerminal`s, 1 `APSExtractionBulkhead`, 2 `APSFlareBox`es, 5 `APSHidingSpot`s, and `APSAudioDirector`.

## 4. Visual QA (`docs/screenshots/`)
- `docs/screenshots/19_SciFiMap_Overview.png` — **PASS**: Season 1 + crimson bridge + Season 2 aligned cleanly.
- `docs/screenshots/20_SciFiMap_Season2Bay.png` — **PASS**: Dark moody crimson survival-horror lighting with zero white-out clipping and Indoraptor clearly framed in the Engineering Bay.
- `docs/screenshots/21_SciFiMap_RaptorInHall.png` — **PASS**: Red-lit connecting bridge corridor with clean overhead clearance for the `3.61 m` Indoraptor.
