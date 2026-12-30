"""
Milestone 18B Pre-Build Audit + OMNY Card Reader Import.
1. Imports Models/lab-assets/card-reader/OMNYcard reader.glb -> /Game/Assets/Lab/CardReader/
   and prints exact mesh bounds, material slots, and indicator slot name.
2. Inspects Example_Dynamic_Blue.umap vs Example_Dynamic.umap vs Example_Dynamic_2.umap
   (read-only) to identify Season 2's native darker lighting mode & Exit Door meshes.
3. Inspects Map1.umap (read-only) for:
   - Raised floor obstruction in S1 NorthHall (08) (X=[1950..2850], Y=[-4400..-2850], Z=[-10..120])
   - Upper Observatory walkable floor locations & stairs.
4. Renames Content/Maps/L_DinoGym_Showcase -> DinoGym and L_SectorB_Greybox -> TestBed
   cleanly via UE AssetTools so internal package paths stay 100% valid.
"""

import os
import unreal

REPO_ROOT = "/Volumes/SSD-250GB/Primal-Silence"
EAL = unreal.EditorAssetLibrary
LES = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
EAS = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def import_omny_card_reader():
    src_glb = os.path.join(REPO_ROOT, "Models/lab-assets/card-reader/OMNYcard reader.glb")
    dest_path = "/Game/Assets/Lab/CardReader"
    if not EAL.does_directory_exist(dest_path):
        EAL.make_directory(dest_path)

    task = unreal.AssetImportTask()
    task.filename = src_glb
    task.destination_path = dest_path
    task.destination_name = "SM_PS_OMNYCardReader"
    task.replace_existing = True
    task.automated = True
    task.save = True
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])

    assets = EAL.list_assets(dest_path, recursive=True)
    unreal.log(f"[M18B_Audit] OMNY CardReader imported assets ({len(assets)}): {assets}")
    for ap in assets:
        obj = EAL.load_asset(ap.split(".")[0])
        if isinstance(obj, unreal.StaticMesh):
            bb = obj.get_bounding_box()
            sz = bb.max - bb.min
            mats = [m.material_slot_name for m in obj.get_editor_property("static_materials")]
            unreal.log(
                f"[M18B_Audit] OMNY StaticMesh: {ap} | Min=({bb.min.x:.2f},{bb.min.y:.2f},{bb.min.z:.2f}) "
                f"Max=({bb.max.x:.2f},{bb.max.y:.2f},{bb.max.z:.2f}) Size=({sz.x:.2f},{sz.y:.2f},{sz.z:.2f}) "
                f"Slots={mats}"
            )
            EAL.save_loaded_asset(obj, only_if_is_dirty=False)


def inspect_s2_maps():
    for map_path in (
        "/Game/ModSci_Engineer/Maps/Example_Dynamic_Blue",
        "/Game/ModSci_Engineer/Maps/Example_Dynamic",
        "/Game/ModSci_Engineer/Maps/Example_Dynamic_2",
    ):
        if not LES.load_level(map_path):
            unreal.log_warning(f"[M18B_Audit] Could not load {map_path}")
            continue
        actors = list(EAS.get_all_level_actors())
        lights = []
        red_lights = 0
        blue_lights = 0
        total_intensity = 0.0
        pp_bias = None
        north_end_actors = []
        for a in actors:
            if not unreal.SystemLibrary.is_valid(a):
                continue
            cn = a.get_class().get_name()
            lbl = a.get_actor_label()
            loc = a.get_actor_location()
            if cn in ("PointLight", "SpotLight", "RectLight", "DirectionalLight", "SkyLight"):
                lc = a.get_component_by_class(unreal.LightComponent)
                inten = float(lc.get_editor_property("intensity")) if lc else 0.0
                col = lc.get_editor_property("light_color") if lc else unreal.Color(255, 255, 255, 255)
                lights.append((cn, lbl, inten, (col.r, col.g, col.b)))
                total_intensity += inten
                if col.r > 180 and col.g < 100 and col.b < 100:
                    red_lights += 1
                elif col.b > 170 and col.b > col.r + 30:
                    blue_lights += 1
            elif cn == "PostProcessVolume":
                try:
                    pp_bias = float(a.settings.auto_exposure_bias)
                except Exception:
                    pass
            # In S2 local coords, far north extraction landing (world X=3970, Y=6050) maps to:
            # world_x = y + 2410 -> y = 1560; world_y = -x - 1180 -> x = -7230
            if loc.x < -6800.0 and 1200.0 <= loc.y <= 2000.0:
                sm_name = ""
                smc = a.get_component_by_class(unreal.StaticMeshComponent)
                if smc and smc.get_editor_property("static_mesh"):
                    sm_name = smc.get_editor_property("static_mesh").get_name()
                north_end_actors.append((cn, lbl, sm_name, round(loc.x, 1), round(loc.y, 1), round(loc.z, 1)))

        unreal.log(
            f"[M18B_Audit] S2 MAP {map_path}: total_actors={len(actors)}, lights={len(lights)}, "
            f"blue_lights={blue_lights}, red_lights={red_lights}, sum_intensity={total_intensity:.1f}, pp_bias={pp_bias}"
        )
        for sample in lights[:8]:
            unreal.log(f"    light: {sample}")
        if map_path.endswith("Example_Dynamic_Blue"):
            unreal.log(f"[M18B_Audit] S2 North Endcap actors ({len(north_end_actors)}):")
            for na in north_end_actors[:20]:
                unreal.log(f"    north: {na}")


def inspect_s1_northhall_and_observatory():
    if not LES.load_level("/Game/StarterBundle/CollectionMaps/Map1"):
        unreal.log_warning("[M18B_Audit] Could not load Map1")
        return
    actors = list(EAS.get_all_level_actors())
    nh_floor_objs = []
    obs_floors = []
    for a in actors:
        if not unreal.SystemLibrary.is_valid(a):
            continue
        smc = a.get_component_by_class(unreal.StaticMeshComponent)
        if not smc:
            continue
        sm = smc.get_editor_property("static_mesh")
        sn = sm.get_name() if sm else ""
        orig, ext = a.get_actor_bounds(False)
        # S1 NorthHall (08): X in [2050..2750], Y in [-4400..-2900], top Z between 12 and 130 (raised obstruction!)
        top_z = orig.z + ext.z
        if 2050.0 <= orig.x <= 2750.0 and -4400.0 <= orig.y <= -2900.0 and 12.0 <= top_z <= 130.0 and (orig.z - ext.z) < 80.0:
            nh_floor_objs.append((a.get_actor_label(), sn, round(orig.x, 1), round(orig.y, 1), round(orig.z, 1), round(top_z, 1), round(ext.x, 1), round(ext.y, 1)))
        # Upper Observatory floors (Z > 800, Y in [-6200..-3700], X in [900..3500])
        if 800.0 <= orig.z <= 1400.0 and 900.0 <= orig.x <= 3600.0 and -6200.0 <= orig.y <= -3700.0:
            if any(k in sn.lower() for k in ("floor", "platform", "walk", "deck", "stair")):
                obs_floors.append((a.get_actor_label(), sn, round(orig.x, 1), round(orig.y, 1), round(top_z, 1)))

    unreal.log(f"[M18B_Audit] S1 NorthHall (08) raised floor objects ({len(nh_floor_objs)}):")
    for o in sorted(nh_floor_objs, key=lambda r: r[3]):
        unreal.log(f"    nh_floor: {o}")
    unreal.log(f"[M18B_Audit] S1 Upper Observatory floor meshes ({len(obs_floors)}):")
    for o in obs_floors[:25]:
        unreal.log(f"    obs_floor: {o}")


def rename_static_maps():
    renames = [
        ("/Game/Maps/L_DinoGym_Showcase", "/Game/Maps/DinoGym"),
        ("/Game/Maps/L_SectorB_Greybox", "/Game/Maps/TestBed"),
    ]
    for src, dst in renames:
        if EAL.does_asset_exist(src) and not EAL.does_asset_exist(dst):
            ok = EAL.rename_asset(src, dst)
            unreal.log(f"[M18B_Audit] Rename {src} -> {dst}: {ok}")
        else:
            unreal.log(f"[M18B_Audit] Skip rename {src} -> {dst} (src={EAL.does_asset_exist(src)}, dst={EAL.does_asset_exist(dst)})")


def main():
    import_omny_card_reader()
    inspect_s2_maps()
    inspect_s1_northhall_and_observatory()
    rename_static_maps()
    unreal.log("[M18B_Audit] COMPLETE.")


if __name__ == "__main__":
    main()
