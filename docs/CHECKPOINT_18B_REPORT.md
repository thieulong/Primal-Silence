# Checkpoint 18B Report — Primal Silence

**Milestone:** 18B (Map Renaming, Tunnel Gap Sealing 09–15 & S1 NorthHall 08 Floor Flattening, S1 Light-Blue + Brighter Flickers, Red Foggy Tunnels, S2 Native Dark Lighting, OMNY Card Reader + Animated Exit Door, Upper Observatory Access Card Spawns, and Reworked 2K Decals)  
**Engine:** Unreal Engine 5.9 (macOS Apple Silicon, `PrimalSilenceEditor Mac Development`)  
**Build Status:** `Result: Succeeded` — **0 errors, 0 project warnings**  
**NavMesh Verification:** **`40/40 VALID (100.0%)`** across all 18 patrol waypoints, PlayerStart, Indoraptor, and Exit Door (`AgentRadius=62`, `AgentHeight=300`, `AgentMaxSlope=46`).  
**Git Policy:** Local `git commit` ONLY (no `git push`). Original Season 1 (`Content/StarterBundle/CollectionMaps/Map1.umap`) and Season 2 (`Content/ModSci_Engineer/Maps/*`) source maps left 100% untouched; `Content/KiteDemo/` remains ignored for Milestone 18C.

---

## 1. Map Renaming (Dropped `L_` Prefix)

- `Content/Maps/L_SciFiFacility_Playable.umap` -> **`Content/Maps/ResearchFacility.umap`**
- `Content/Maps/L_DinoGym_Showcase.umap` -> **`Content/Maps/DinoGym.umap`**
- `Content/Maps/L_SectorB_Greybox.umap` -> **`Content/Maps/TestBed.umap`**
- Updated `Config/DefaultEngine.ini`: `GameDefaultMap` and `EditorStartupMap` now point to `/Game/Maps/ResearchFacility.ResearchFacility`.
- Updated C++ map-name checks in `PSPlayerCharacter.cpp` (`ResearchFacility`), `PSRaptorAIController.cpp` (`TestBed` / `SectorB`), `PSGameMode.cpp` (`ResearchFacility`), `PSDinoGymHUD.cpp` (`DinoGym`), and `Scripts/build_scifi_combined_map.py` (`TARGET_MAP = "/Game/Maps/ResearchFacility"`).

---

## 2. Faithful S1/S2 Architecture, Tunnel Gap Seals (09–15) & S1 NorthHall (08) Floor Fix

- **S1 & S2 Layouts Preserved:** Original Season 1 (`Map1.umap`) and Season 2 (`Example_Dynamic_Blue.umap`) room layouts, floor directional arrows, and natural dead-ends remain intact.
- **S1 NorthHall (08) Floor Flattened:** Removed the two raised cross-corridor floor buffer lips (`Win_FloorBuffer_A` at `(2390, -3470)` and `Win_FloorBuffer_A2` at `(2390, -3890)`, `SM_Win_FloorBuffer_A`) and added flush walkable slab `S1_NavFloor_NorthHall` (`Z=5.0`, top `Z=10.0`) so players sprint cleanly straight through S1 NorthHall without snagging.
- **Tunnel/Bridge Gaps Sealed (Locations 09, 12, 14, 15):** Added 12 tight `BlockAll` structural seam collars (`PS_Seal_Tunnel09_*`, `PS_Seal_Tunnel12_*`, `PS_Seal_Tunnel14_*`, `PS_Seal_Tunnel15_*`) sealing every connector joint and exterior turn seam along 09–15 so the player can never slide through gaps or fall out of the map.

---

## 3. Lighting Overhaul

- **Season 1 Interior (`Y < -2860`):**
  - Shifted 40 scanned ceiling fixture `SpotLight`s to cool **light blue** (`RGB(142, 202, 255)`).
  - Converted **15** scanned Season 1 corridor & room fixtures into noticeably **brighter** patterned flickering ceiling lights (`base_intensity = 14.5–16.5 cd`, `attenuation_radius = 1180–1320 cm`, light-blue tint) so under **Preset 2 (Deep Horror)** each broken-light flicker dramatically illuminates its surrounding corridor/room.
- **Tunnels (09–15):**
  - Switched Connecting Bridge (09) ceiling-tucked lights to rich **red lighting** (`RGB(255, 34, 24)`, `7.8 cd`, volumetric scattering `3.5`) paired with 11 localized translucent red mist volumes (`PS_TunnelRedFog_00..10`) spanning tunnel sections 09–15.
- **Season 2 (Exit Wing) — Native Dark Lighting Preserved:**
  - Audited `Example_Dynamic_Blue.umap` (`165` native lights: **78 blue lights + 47 red accent lights**, lower total intensity than `Example_Dynamic`) vs. `Example_Dynamic.umap` (`177` lights) and `Example_Dynamic_2.umap` (`67` lights, 0 red).
  - Switched `SEASON2_MAP = "/Game/ModSci_Engineer/Maps/Example_Dynamic_Blue"` and preserved **all 165 native dark lights** (`S2_NativeLight_*`) untouched while spawning **0** custom fixture lights inside Season 2.
- **Lighting Audit:** `0` blocking light fixtures, `0` floating custom lights (`0` missing overhead ceiling within `60 cm`).

---

## 4. OMNY Card Reader & Animated Opening Exit Door (`APSEscapeDoor`)

- **OMNY Card Reader Imported:** Imported `Models/lab-assets/card-reader/OMNYcard reader.glb` into `/Game/Assets/Lab/CardReader/OMNYcard_reader/` (`39` assets: `OMNY_Main_Body`, `Upper_Metal_Housing`, `Front_Bezel`, `Recessed_Screen`, and materials).
- **Dynamic Red / Green Top Indicator:** Mounted the OMNY Card Reader assembly on `APSEscapeDoor`'s right jamb (`Scale = 0.14`) with a live dynamic emissive top indicator bar (`OMNYIndicatorBarMesh`) + `ReaderIndicatorLight`:
  - **Glowing Red** when the player does not hold the Access Card (`"Access Required"`).
  - **Glowing Green** automatically once the player holds the Access Card (`"Access Granted"`).
- **Animated Opening Exit Door:** Scanning with the Access Card plays `Lab_Access_Granted` + trimmed `Lab_Heavy_Metal_Door`, smoothly slides both reinforced door panels wide open (`SlideOpenDistance = 132 cm`), and delays victory notification by `2.1 s` so the exterior doorway view opens cleanly (ready for Milestone 18C's KiteDemo forest).

---

## 5. Upper Observatory Access Card Spawns (`PSGameMode.cpp`)

Updated `APSGameMode::SpawnDistantAccessCard()` on `ResearchFacility` to randomize across **8 verified floor coordinates inside the Season 1 Upper Observatory** (`Z ≈ 1065 cm`, floor line-trace verified):
- `(2145, -4980, 1068)` — Central Observatory Ring Center
- `(2145, -5475, 1064)` — Observatory South Deck
- `(2983, -4633, 1068)` / `(1307, -4633, 1068)` — East & West Window Overlooks
- `(2783, -4616, 1068)` / `(1507, -4616, 1068)` — North-East & North-West Console Decks
- `(2647, -5434, 1068)` / `(1643, -5434, 1068)` — South-East & South-West Platforms

---

## 6. Decals Overhaul (`Scripts/build_blood_trails_m17.py`, `Scripts/build_scifi_combined_map.py`)

Re-baked all 2K (`2048×2048`, `NeverStream=True`) blood & trail textures and scattered **122 horror decals** (`82` blood including `51` trail decals, `40` claw marks, all `NoCollision + NoNav`):
- **Organic Dark Blood Pools (`M_PS_BloodSplatter` / `_B`):** Removed all paint-like splash droplets & circular shapes; multi-lobe domain-warped organic pools in uniformly darker deep dried crimson (`+24%` larger floor scale).
- **3–7 m Bloody Handprint Drag Trails (`M_PS_BloodTrail`):** Re-baked trail origin with a distinct **bloody handprint** (palm + 5 splayed anatomical fingers) pulling into a streaked drag smear; placed **10 chained 3.9–6.4 m straight and curved drag trails** near doorways and room/corridor entrances.
- **Claw Mark Size Variety:** Kept large variants (`68–86 cm`) and mixed **10–40% smaller** variants (`42–64 cm`) across corridors, corners, and doorways.

---

## 7. Visual Verification Screenshots (`docs/screenshots/`)

1. `docs/screenshots/55_M18B_S1_LightBlue_BrightFlicker.png` — Season 1 corridor perspective looking toward the red-lit connecting bridge & Season 2.
2. `docs/screenshots/56_M18B_Tunnel_RedFog_SealedJoints.png` — Red-lit foggy connecting tunnel 09–15 with overhead red beacon, floor claw marks, and sealed joints leading into Season 2.
3. `docs/screenshots/57_M18B_S2_NativeDark_CardReader_Door.png` — Season 2 Exit Door with the mounted **OMNY Card Reader** glowing red on the jamb, dark organic blood pool, and crisp claw marks.
4. `docs/screenshots/58_M18B_BloodPools_HandprintTrails_ClawVariety.png` — Close-up of reworked dark organic blood pool and claw mark variety on the Season 2 corridor approach.
