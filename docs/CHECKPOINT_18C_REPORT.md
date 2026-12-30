# Checkpoint 18C Report — Level 1 ("Research Facility") Final Wrap-Up

**Milestone:** 18C — Level 1 Final Wrap-Up (Ice/Snow Removal, Locations 14–16 Dirt/Grass Floor, KiteDemo Late-Afternoon Sunset Forest HISM Exterior, Enclosed Volumetric Red Bridge 09, Dark Heavy-Metal Exit Door Opening to Sunset Forest, Darkened 2K Blood/Handprint Decals, Zero WorldGridMaterial Slabs)  
**Engine:** Unreal Engine 5.9 (macOS Apple Silicon, `PrimalSilenceEditor Mac Development`)  
**Build Status:** `Result: Succeeded` — **0 errors, 0 project warnings**  
**NavMesh Verification:** **`40/40 VALID (100.0%)`** (`AgentRadius=62`, `AgentHeight=300`, `AgentMaxSlope=46`)  
**Map & Git Policy:** Local `git commit` ONLY (no `git push`). `Content/KiteDemo/` remains excluded in `.gitignore`. Original Season 1 (`Map1.umap`) and Season 2 (`ModSci_Engineer/Maps/*`) source maps left 100% untouched.

---

## 1. Ice/Snow Stripping & Locations 14–16 Dirt/Grass Floor Swap

- **78 Ice / Snow / Legacy Sky Actors Stripped:** `cleanup_blockers_lights_and_nav_obstacles()` and `extract_season2_descriptors()` stripped every exterior ice plane (`SM_IcePlane`), `NatureMaterials_Ice` mesh, snow/glacier/iceberg prop, and `BP_SkySphere_Original`.
- **Audit Verified:** `ice_remaining = 0 (target = 0)`.
- **Locations 14–16 Exposed Floor Swapped to KiteDemo Dirt/Grass:** Replaced the exposed frozen floor beneath `S2_EngJunction` -> `S2_EngApproach` -> `S2_EngBayCore` (`14–16`) with flush walkable KiteDemo dirt/grass slabs (`PS_DirtFloor_Loc14_15` using `MI_Forest_Path_001A`, `PS_DirtFloor_Loc16_Pit` using `MI_Forest_Path_001B`) bordered by non-walkable mossy `SM_River_Rock_01` boulders and `SM_Fern_01..03` fronds (`NoCollision + NoNav`, keeping NavMesh 100% VALID).

---

## 2. Dense Late-Afternoon Sunset Forest Exterior (`APSSunsetForestActor` HISM)

- Added lightweight native C++ container `APSSunsetForestActor` (`Source/PrimalSilence/World/PSSunsetForestActor.h/.cpp`) with `UPROPERTY()` serialized `ForestComponents` (`UHierarchicalInstancedStaticMeshComponent`) for smooth Apple Silicon FPS and guaranteed `.umap` persistence.
- **Verified Reload Audit:** `PS_KiteDemo_SunsetForest_HISM` loaded back from `ResearchFacility.umap` with **14 HISM components** and **1,081 serialized instances** (`HillTree_02`, `ScotsPineTall_01`, `ScotsPine_01`, `Tree_Stump_01`, `SM_Cliff01`, `SM_MountainRock_Closed`, `SM_LargePlainsBoulder002`, `SM_Boulder05a`, `SM_River_Rock_01`, `SM_Fern_01..03`, `SM_FieldGrass_01`, `SM_DeadLeaves`).
- **Perimeter & Exit Clearing Coverage:** Packed around all Season 1 observation windows, West/East Labs, Far South windows, Upper Observatory overlook, Season 2 perimeter cliffs, and a dedicated **sunlit forest clearing + dirt path (`PS_ForestGround_ExitClearing` / `PS_ForestPath_ExitTrail`) directly outside the animated Exit Door**.
- **Late-Afternoon Sunset Atmosphere:** Added `PS_Sunset_SkyAtmosphere` + low-angle golden-amber `PS_Sunset_DirectionalLight` (`Pitch=-14°`, `Yaw=-35°`, `RGB(255, 168, 92)`, `3.4 lux`, `VolumetricScatteringIntensity=1.8`) + warm sunset-tinted volumetric `ExponentialHeightFog`, preserving dark moody interiors under **Preset 2 (Deep Horror)** without washing out Season 1's light-blue flickers or Season 2's native `Example_Dynamic_Blue` dark lighting.

---

## 3. All 4 Visual Issues from 18B Audit Resolved

1. **Removed Giant White Fog Quads & Enclosed Connecting Bridge (`09`):**
   - Deleted all flat `PS_TunnelRedFog_*` quads; enabled real **Volumetric Fog** (`enable_volumetric_fog=True`, `volumetric_fog_extinction_scale=2.1`) with high `volumetric_scattering_intensity=6.5` on the red bridge/tunnel lights (`09–15`).
   - Enclosed both West and East sides of Bridge `09` (`Bridge_EnclosedWall_West`, `Bridge_EnclosedWall_East`) with dark sci-fi metallic walls (`M_PS_DarkLabWall`) so players never see floating Season 2 rooms or sky from the bridge.
2. **Dark Heavy-Metal Exit Door Opening Straight to Forest (`APSEscapeDoor`):**
   - Replaced the mottled beige placeholder on the Exit Door sliding panels with dark weathered heavy steel (`DarkLabWall` dynamic material, `BaseTint=(0.038, 0.044, 0.054)`, `Metallic=0.78`, `Roughness=0.42`).
   - Cleared the blocking Season 2 far-north endcap panel (`S2_GlassFloor_Side_A175`, `S2_NitrogenTank29/30`, `S2_Intersection_PipeValve7`) directly behind `APSEscapeDoor` so sliding the door open reveals the sunlit sunset forest trail outside.
3. **Darkened Realistic 2K Blood & Handprint Drag Trails (`Scripts/build_blood_trails_m17.py`):**
   - Darkened `eval_dark_blood_pbr()` into deep oxidized dried-blood crimson (`linear R = 0.0085–0.021`, `G/B = 0.0004–0.0010`, wet specular `Roughness = 0.18–0.28`) and re-baked all 2K blood & handprint drag trail textures.
4. **Zero `WorldGridMaterial` Checkerboard Slabs:**
   - Assigned `/Game/Materials/M_PS_DarkLabWall` to all custom nav floor slabs and tunnel seam collars (`S1_NavFloor_*`, `S2_NavFloor_*`, `PS_Seal_Tunnel*`).
   - **Audit Verified:** `worldgrid_slabs = 0 (target = 0)`.

---

## 4. Final Level 1 Audits & Visual Verification Screenshots (`docs/screenshots/`)

- **NavMesh Matrix:** `40/40 VALID (100.0%)`
- **Light Audit:** `0` blocking light fixtures, `0` floating custom lights (`60` audited positional lights + `165` preserved native Season 2 `Example_Dynamic_Blue` dark lights).
- **Screenshots (Preset 2 Deep Horror):**
  1. `docs/screenshots/59_M18C_Window_SunsetForest.png` — Warm golden-amber late-afternoon sunset sky and low sun disc outside Season 1 observation window (zero ice/snow).
  2. `docs/screenshots/60_M18C_ExitDoor_Open_ForestView.png` — Dark heavy-steel Exit Door slid open with OMNY Card Reader glowing green, revealing the sunset forest dirt trail directly outside.
  3. `docs/screenshots/61_M18C_Bridge09_RedFog_Enclosed_And_Floor14_16.png` — Enclosed red volumetric foggy Bridge 09 (zero white quads, zero floating S2 rooms) paired with the ice-free Locations 14–16 corridor.
  4. `docs/screenshots/62_M18C_DarkBlood_HandprintDragTrail.png` — Darkened deep dried-crimson blood pool and razor-sharp claw marks on the Season 2 exit landing with zero checkerboard slabs.

---

## 5. Milestone 18C.1 Visual Fix Pass (Verified)

1. **KiteDemo Sunset Forest Rendering & Static-Mesh Ground (`59`, `60`):**
   - Replaced dynamic Python-spawned `APSSunsetForestActor` HISM instances (which lacked a serialized `ClusterTree` on reload) with **455 serialized `PS_Forest_*` `StaticMeshActor`s** (`Mobility=Static`, `NoCollision`, `CanEverAffectNavigation=False`) concentrated outside the open Exit Door (`Y >= 6460` for ferns so zero foliage pokes indoors) and all Season 1 observation windows (`4–25 m` from glass).
   - Replaced Landscape-only `M_Ground_Grass2` on all exterior `PS_ForestGround_*` tiles with tiled static-mesh `MI_Forest_Path_001B` / `MI_Forest_Path_001A` (extended `PS_ForestGround_S1NW` to `X=-1200` for a seamless horizon) — **zero brown checkerboard**.
2. **Dark Dried-Blood Crimson Decals (`62`):**
   - Fixed `eval_dark_blood_pbr()` in `Scripts/build_blood_trails_m17.py` to strict dark dried-crimson/brown (`G > B`, linear `R=0.0075–0.016, G=0.0007–0.0018, B=0.0003–0.0007`), flood-filled `alpha < 0.05` pixels with solid dark crimson, sharpened pool alpha edges, capped decal `Specular` to `0.08`, raised dried-edge/drag-smear roughness to `0.58–0.74`, and reduced drag-trail normal strength to `5.5` — eliminating the magenta/pink wash and bright white glossy halo under Season 2's overhead lights.
3. **Final 18C.1 Audit:**
   - **NavMesh Matrix:** `40/40 VALID (100.0%)`
   - **Integrity:** `ice_remaining=0`, `worldgrid_slabs=0`, `455` serialized `PS_Forest_*` `StaticMeshActor`s.
