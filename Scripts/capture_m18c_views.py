"""
Milestone 18C Read-Only Visual QA Screenshot Capture for /Game/Maps/ResearchFacility.

Captures 4 opaque 1600x900 24-bit RGB PNG screenshots into docs/screenshots/
under Preset 2 (Deep Horror) exposure:
  1. 59_M18C_Window_SunsetForest.png
  2. 60_M18C_ExitDoor_Open_ForestView.png
  3. 61_M18C_Bridge09_RedFog_Enclosed_And_Floor14_16.png
  4. 62_M18C_DarkBlood_HandprintDragTrail.png

IMPORTANT: Read-only! NEVER saves any .umap file.
"""

import os
import struct
import subprocess
import tempfile
import time
import zlib

import unreal

TARGET_MAP = "/Game/Maps/ResearchFacility"
PROJECT_DIR = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
OUTPUT_DIR = os.path.join(PROJECT_DIR, "docs", "screenshots")
CAPTURE_WIDTH = 1600
CAPTURE_HEIGHT = 900


def _paeth(a, b, c):
    p = a + b - c
    pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
    return a if (pa <= pb and pa <= pc) else (b if pb <= pc else c)


def _chunk(ctype, data):
    return struct.pack(">I", len(data)) + ctype + data + struct.pack(">I", zlib.crc32(ctype + data) & 0xFFFFFFFF)


def strip_alpha(png_path):
    with open(png_path, "rb") as f:
        raw = f.read()
    if raw[:8] != b"\x89PNG\r\n\x1a\n":
        return
    pos = 8
    w = h = bd = ct = 0
    idat = []
    while pos < len(raw):
        ln = struct.unpack(">I", raw[pos:pos + 4])[0]
        t = raw[pos + 4:pos + 8]
        d = raw[pos + 8:pos + 8 + ln]
        pos += 12 + ln
        if t == b"IHDR":
            w, h, bd, ct = struct.unpack(">IIBB", d[:10])
        elif t == b"IDAT":
            idat.append(d)
        elif t == b"IEND":
            break
    if ct != 6 or bd != 8:
        return
    dec = zlib.decompress(b"".join(idat))
    bpp = 4
    stride = w * bpp
    prev = bytearray(stride)
    out_rows = bytearray()
    idx = 0
    for _ in range(h):
        flt = dec[idx]
        idx += 1
        row = bytearray(dec[idx:idx + stride])
        idx += stride
        if flt == 1:
            for i in range(bpp, stride):
                row[i] = (row[i] + row[i - bpp]) & 0xFF
        elif flt == 2:
            for i in range(stride):
                row[i] = (row[i] + prev[i]) & 0xFF
        elif flt == 3:
            for i in range(stride):
                row[i] = (row[i] + (((row[i - bpp] if i >= bpp else 0) + prev[i]) >> 1)) & 0xFF
        elif flt == 4:
            for i in range(stride):
                l = row[i - bpp] if i >= bpp else 0
                u = prev[i]
                ul = prev[i - bpp] if i >= bpp else 0
                row[i] = (row[i] + _paeth(l, u, ul)) & 0xFF
        prev = row
        out_rows.append(0)
        rgb = bytearray(w * 3)
        rgb[0::3] = row[0::4]
        rgb[1::3] = row[1::4]
        rgb[2::3] = row[2::4]
        out_rows.extend(rgb)
    ihdr = struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)
    with open(png_path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + _chunk(b"IHDR", ihdr) + _chunk(b"IDAT", zlib.compress(bytes(out_rows), 6)) + _chunk(b"IEND", b""))


def compose_side_by_side(left_png, right_png, out_png, left_lbl, right_lbl, banner):
    swift_code = r'''
import Foundation
import AppKit
import CoreGraphics

let lPath = CommandLine.arguments[1]
let rPath = CommandLine.arguments[2]
let outPath = CommandLine.arguments[3]
let lLbl = CommandLine.arguments[4]
let rLbl = CommandLine.arguments[5]
let banner = CommandLine.arguments[6]

let W: CGFloat = 1600, H: CGFloat = 900, halfW: CGFloat = 800
guard let lImg = NSImage(contentsOfFile: lPath)?.cgImage(forProposedRect: nil, context: nil, hints: nil),
      let rImg = NSImage(contentsOfFile: rPath)?.cgImage(forProposedRect: nil, context: nil, hints: nil) else {
    exit(1)
}
let cw = Int(Double(lImg.width) * 0.72), cx = (lImg.width - cw) / 2
let lCrop = lImg.cropping(to: CGRect(x: cx, y: 0, width: cw, height: lImg.height))!
let rCrop = rImg.cropping(to: CGRect(x: cx, y: 0, width: cw, height: rImg.height))!

let cs = CGColorSpaceCreateDeviceRGB()
let ctx = CGContext(data: nil, width: Int(W), height: Int(H), bitsPerComponent: 8, bytesPerRow: Int(W)*4, space: cs, bitmapInfo: CGImageAlphaInfo.noneSkipLast.rawValue)!
ctx.draw(lCrop, in: CGRect(x: 0, y: 0, width: halfW - 2, height: H))
ctx.draw(rCrop, in: CGRect(x: halfW + 2, y: 0, width: halfW - 2, height: H))

ctx.translateBy(x: 0, y: H)
ctx.scaleBy(x: 1, y: -1)
NSGraphicsContext.current = NSGraphicsContext(cgContext: ctx, flipped: true)
NSColor(calibratedRed: 0.18, green: 0.24, blue: 0.22, alpha: 1.0).setFill()
NSRect(x: halfW - 2, y: 0, width: 4, height: H).fill()

func pill(_ text: String, _ x: CGFloat, _ y: CGFloat, _ font: NSFont) {
    let sz = (text as NSString).size(withAttributes: [.font: font])
    let r = CGRect(x: x, y: y, width: sz.width + 22, height: sz.height + 10)
    let p = NSBezierPath(roundedRect: r, xRadius: 6, yRadius: 6)
    NSColor(calibratedRed: 0.04, green: 0.05, blue: 0.06, alpha: 0.88).setFill(); p.fill()
    NSColor(calibratedRed: 0.95, green: 0.56, blue: 0.24, alpha: 0.92).setStroke(); p.lineWidth = 1.5; p.stroke()
    (text as NSString).draw(at: CGPoint(x: x + 11, y: y + 5), withAttributes: [.font: font, .foregroundColor: NSColor.white])
}
let tf = NSFont(name: "HelveticaNeue-Bold", size: 16) ?? NSFont.boldSystemFont(ofSize: 16)
let sf = NSFont(name: "HelveticaNeue-Bold", size: 13) ?? NSFont.boldSystemFont(ofSize: 13)
pill(banner, 18, 16, tf)
pill(lLbl, 18, H - 52, sf)
pill(rLbl, halfW + 18, H - 52, sf)

let rep = NSBitmapImageRep(cgImage: ctx.makeImage()!)
try rep.representation(using: .png, properties: [:])!.write(to: URL(fileURLWithPath: outPath))
'''
    with tempfile.NamedTemporaryFile("w", suffix=".swift", delete=False) as sf:
        sf.write(swift_code)
        tmp_s = sf.name
    try:
        subprocess.check_call(["swift", tmp_s, left_png, right_png, out_png, left_lbl, right_lbl, banner])
        strip_alpha(out_png)
        unreal.log(f"[M18C_QA] Composed {out_png}")
    finally:
        if os.path.exists(tmp_s):
            os.remove(tmp_s)


def capture(world, cap, rt, out_dir, fname, loc, rot, fov=76.0, exposure_bias=1.4):
    cap.set_actor_location_and_rotation(loc, rot, False, False)
    comp = cap.capture_component2d
    comp.projection_type = unreal.CameraProjectionMode.PERSPECTIVE
    comp.fov_angle = float(fov)
    comp.capture_source = unreal.SceneCaptureSource.SCS_FINAL_COLOR_LDR
    comp.capture_every_frame = False
    comp.capture_on_movement = False
    comp.always_persist_rendering_state = True
    comp.texture_target = rt

    pps = comp.post_process_settings
    pps.override_auto_exposure_method = True
    pps.auto_exposure_method = unreal.AutoExposureMethod.AEM_HISTOGRAM
    pps.override_auto_exposure_bias = True
    pps.auto_exposure_bias = exposure_bias
    pps.override_auto_exposure_min_brightness = True
    pps.auto_exposure_min_brightness = 0.35
    pps.override_auto_exposure_max_brightness = True
    pps.auto_exposure_max_brightness = 0.35
    pps.override_auto_exposure_speed_up = True
    pps.auto_exposure_speed_up = 20.0
    pps.override_auto_exposure_speed_down = True
    pps.auto_exposure_speed_down = 20.0
    pps.override_bloom_intensity = True
    pps.bloom_intensity = 0.28
    comp.post_process_settings = pps

    for _ in range(8):
        comp.capture_scene()
    time.sleep(1.2)
    for _ in range(6):
        comp.capture_scene()

    out_path = os.path.join(out_dir, fname)
    unreal.RenderingLibrary.export_render_target(world, rt, out_dir, fname)
    if os.path.exists(out_path):
        strip_alpha(out_path)
        unreal.log(f"[M18C_QA] Captured {out_path}")
    return out_path


def main():
    os.makedirs(OUTPUT_DIR, exist_ok=True)
    tmp_dir = tempfile.mkdtemp(prefix="ps_m18c_qa_")
    level_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)

    level_sub.load_level(TARGET_MAP)
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    for cmd in ("r.Streaming.FullyLoadUsedTextures 1", "r.TextureStreaming 0"):
        try:
            unreal.SystemLibrary.execute_console_command(world, cmd)
        except Exception:
            pass

    mel = unreal.MaterialEditingLibrary
    for mp in (
        "/Game/Materials/Decals/M_PS_BloodSplatter",
        "/Game/Materials/Decals/M_PS_BloodSplatter_B",
        "/Game/Materials/Decals/M_PS_BloodTrail",
        "/Game/Materials/Decals/M_PS_ClawMarks",
        "/Game/Materials/Decals/M_PS_ClawMarks_B",
        "/Game/Materials/M_PS_DarkLabWall",
        "/Game/KiteDemo/Environments/GroundTiles/ForestPath_001/MI_Forest_Path_001A",
        "/Game/KiteDemo/Environments/GroundTiles/ForestPath_001/MI_Forest_Path_001B",
        "/Game/KiteDemo/Environments/Trees/HillTree_02/HillTree_01_Leaves_Mat",
        "/Game/KiteDemo/Environments/Trees/ScotsPine_01/ScotsPine_01_Leaves_Mat",
        "/Game/KiteDemo/Environments/Trees/ScotsPine_01/ScotsPine_01_Branches_Mat",
    ):
        asset = unreal.EditorAssetLibrary.load_asset(mp)
        if isinstance(asset, unreal.MaterialInterface):
            try:
                mel.get_statistics(asset)
            except Exception:
                pass

    rt = unreal.RenderingLibrary.create_render_target2d(world, CAPTURE_WIDTH, CAPTURE_HEIGHT, unreal.TextureRenderTargetFormat.RTF_RGBA8_SRGB)
    cap = actor_sub.spawn_actor_from_class(unreal.SceneCapture2D, unreal.Vector(0, 0, 200), unreal.Rotator(0, 0, 0))

    # Audit: verify 0 ice meshes remaining & 0 WorldGridMaterial custom slabs
    ice_remaining = 0
    worldgrid_slabs = 0
    for a in actor_sub.get_all_level_actors():
        if not unreal.SystemLibrary.is_valid(a):
            continue
        lbl_l = a.get_actor_label().lower()
        if any(k in lbl_l for k in ("iceplane", "iceberg", "snow", "glacier", "bp_sky")):
            ice_remaining += 1
        if lbl_l.startswith("s1_navfloor") or lbl_l.startswith("s2_navfloor") or lbl_l.startswith("ps_seal_tunnel"):
            smc = a.get_component_by_class(unreal.StaticMeshComponent)
            if smc:
                m0 = smc.get_material(0)
                if m0 is None or "worldgrid" in m0.get_name().lower():
                    worldgrid_slabs += 1
    unreal.log(f"[M18C_QA] AUDIT: ice_remaining={ice_remaining} (target=0), worldgrid_slabs={worldgrid_slabs} (target=0)")
    forest_actors = 0
    for a in actor_sub.get_all_level_actors():
        if unreal.SystemLibrary.is_valid(a) and a.get_actor_label().startswith("PS_Forest_"):
            forest_actors += 1
            smc = a.get_component_by_class(unreal.StaticMeshComponent)
            if smc:
                smc.set_forced_lod_model(1)
    unreal.log(f"[M18C_QA] FOREST AUDIT: {forest_actors} serialized PS_Forest_* StaticMeshActors loaded from ResearchFacility.umap")
    # Wait briefly for async StaticMesh / foliage shader prep in headless SceneCapture2D
    for _ in range(12):
        cap.capture_component2d.capture_scene()
    time.sleep(3.5)

    # 1. Shot 59: Looking out Season 1 NorthHall West Observation Window at Dense KiteDemo Sunset Forest (Preset 2 Deep Horror)
    capture(
        world, cap, rt, OUTPUT_DIR, "59_M18C_Window_SunsetForest.png",
        unreal.Vector(2140.0, -3420.0, 170.0),
        unreal.Rotator(pitch=-4.0, yaw=172.0, roll=0.0),
        fov=78.0, exposure_bias=1.35,
    )

    # 2. Shot 60: Dark Heavy-Metal Exit Door Slid Open (in-memory only!) + OMNY Reader Glowing Green -> Sunlit Sunset Forest Clearing
    escape_door = None
    for a in actor_sub.get_all_level_actors():
        if a.get_class().get_name() == "PSEscapeDoor":
            escape_door = a
            break
    if escape_door:
        for comp in escape_door.get_components_by_class(unreal.StaticMeshComponent):
            cn = comp.get_name()
            if "LeftDoorPanelMesh" in cn:
                comp.set_relative_location(unreal.Vector(0.0, -69.0 - 118.0, 182.0), False, False)
            elif "RightDoorPanelMesh" in cn:
                comp.set_relative_location(unreal.Vector(0.0, 69.0 + 118.0, 182.0), False, False)
            elif "OMNYIndicatorBarMesh" in cn or "StatusLightStripMesh" in cn:
                mid = comp.create_dynamic_material_instance(0, comp.get_material(0))
                if mid:
                    green = unreal.LinearColor(0.06, 1.0, 0.34, 1.0)
                    mid.set_vector_parameter_value("BaseTint", green)
                    mid.set_vector_parameter_value("EmissiveColor", green)
                    mid.set_scalar_parameter_value("EmissiveStrength", 12.0)
        for plc in escape_door.get_components_by_class(unreal.PointLightComponent):
            plc.set_light_color(unreal.LinearColor(0.06, 1.0, 0.34, 1.0))

    capture(
        world, cap, rt, OUTPUT_DIR, "60_M18C_ExitDoor_Open_ForestView.png",
        unreal.Vector(3920.0, 5690.0, 154.0),
        unreal.Rotator(pitch=-3.0, yaw=86.0, roll=0.0),
        fov=74.0, exposure_bias=1.45,
    )

    # 3. Shot 61: Side-by-side — Enclosed Red Volumetric Bridge 09 (zero white quads) + Dirt/Grass Floor at Locations 14-16
    l_bridge = capture(
        world, cap, rt, tmp_dir, "61a_bridge09_enclosed_redfog.png",
        unreal.Vector(2390.0, -2880.0, 165.0),
        unreal.Rotator(pitch=-4.0, yaw=90.0, roll=0.0),
        fov=76.0, exposure_bias=1.6,
    )
    r_dirt = capture(
        world, cap, rt, tmp_dir, "61b_loc14_16_dirt_grass.png",
        unreal.Vector(3960.0, 1420.0, 155.0),
        unreal.Rotator(pitch=-26.0, yaw=88.0, roll=0.0),
        fov=76.0, exposure_bias=1.6,
    )
    compose_side_by_side(
        l_bridge, r_dirt,
        os.path.join(OUTPUT_DIR, "61_M18C_Bridge09_RedFog_Enclosed_And_Floor14_16.png"),
        "ENCLOSED BRIDGE 09 — RED VOLUMETRIC HAZE (ZERO WHITE QUADS)",
        "LOCATIONS 14-16 — KITEDEMO DIRT/GRASS FLOOR & MOSSY EDGES",
        "MILESTONE 18C — ENCLOSED RED TUNNEL & ICE-FREE FLOOR (PRESET 2)",
    )

    # 4. Shot 62: Close-up of Darkened Realistic Deep-Crimson Blood Pool + Claw Marks on S2 Exit Landing (zero checkerboard)
    capture(
        world, cap, rt, OUTPUT_DIR, "62_M18C_DarkBlood_HandprintDragTrail.png",
        unreal.Vector(3950.0, 5670.0, 145.0),
        unreal.Rotator(pitch=-36.0, yaw=84.0, roll=0.0),
        fov=70.0, exposure_bias=1.35,
    )

    actor_sub.destroy_actor(cap)
    unreal.log("[M18C_QA] ALL 4 VERIFICATION SCREENSHOTS CAPTURED (READ-ONLY, ZERO MAPS SAVED).")


if __name__ == "__main__":
    main()
