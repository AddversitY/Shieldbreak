"""Headless verification and CPU render script for the reopened Creekbed sandstone reference board .blend.

Usage (from WSL via Windows Blender 5.3.0):
  blender.exe --background --factory-startup <path/to/creekbed_sandstone_reference_board.blend> \
      --python <path/to/verify_creekbed_sandstone_board.py> -- \
      [--render-out <path/to/creekbed_sandstone_dry_vs_damp.png>] \
      [--samples 96]
"""

import argparse
import os
import sys

import bpy


def parse_args():
    argv = sys.argv
    if "--" in argv:
        argv = argv[argv.index("--") + 1:]
    else:
        argv = []
    parser = argparse.ArgumentParser(description="Verify reopened Creekbed sandstone .blend and optionally render.")
    parser.add_argument("--render-out", default=None, help="Optional PNG render output path.")
    parser.add_argument("--samples", type=int, default=None, help="Override Cycles CPU sample count.")
    return parser.parse_args(argv)


def main():
    args = parse_args()
    scene = bpy.context.scene

    dry = bpy.data.objects.get("Coupon_DryUpperBank")
    damp = bpy.data.objects.get("Coupon_DampCreekEdge")
    assert dry is not None and damp is not None, "Missing coupon objects in reopened .blend"
    assert dry.data is damp.data, f"Coupons do not share mesh data-block: {dry.data} vs {damp.data}"
    assert tuple(round(v, 5) for v in dry.scale) == (1.0, 1.0, 1.0), f"Unexpected dry scale: {dry.scale}"
    assert tuple(round(v, 5) for v in damp.scale) == (1.0, 1.0, 1.0), f"Unexpected damp scale: {damp.scale}"
    assert (round(dry.dimensions.x, 4), round(dry.dimensions.z, 4)) == (1.0, 1.0), (
        f"Unexpected coupon X/Z dimensions: {dry.dimensions}"
    )

    mat_dry = dry.material_slots[0].material
    mat_damp = damp.material_slots[0].material
    assert mat_dry is not None and mat_damp is not None, "Missing material assignments"
    assert mat_dry.name == "M_Creekbed_Sandstone_DryUpperBank", f"Unexpected dry material: {mat_dry.name}"
    assert mat_damp.name == "M_Creekbed_Sandstone_DampCreekEdge", f"Unexpected damp material: {mat_damp.name}"
    assert len(bpy.data.images) == 0, f"External/packed images found (must be 100% procedural): {list(bpy.data.images)}"

    sun = bpy.data.objects.get("Light_NeutralRakingSun")
    assert sun is not None and sun.data.type == "SUN", "Missing neutral raking SUN light"
    assert tuple(round(c, 4) for c in sun.data.color) == (1.0, 1.0, 1.0), f"Non-neutral sun color: {sun.data.color}"
    assert scene.camera is not None and scene.camera.data.type == "ORTHO", "Missing orthographic reference camera"
    assert scene.render.engine == "CYCLES" and scene.cycles.device == "CPU", (
        f"Expected Cycles CPU, got {scene.render.engine}/{scene.cycles.device}"
    )

    mesh = dry.data
    print("VERIFY_OK: true")
    print(f"BLENDER_VERSION: {bpy.app.version_string} ({bpy.app.build_hash.decode() if isinstance(bpy.app.build_hash, bytes) else bpy.app.build_hash})")
    print(f"BLEND_PATH: {bpy.data.filepath}")
    print(f"SHARED_MESH: {mesh.name} (verts={len(mesh.vertices)}, polys={len(mesh.polygons)}, users={mesh.users})")
    print(f"COUPON_DRY: loc={tuple(round(v, 4) for v in dry.location)}, scale={tuple(round(v, 4) for v in dry.scale)}, dims={tuple(round(v, 4) for v in dry.dimensions)}, mat={mat_dry.name}")
    print(f"COUPON_DAMP: loc={tuple(round(v, 4) for v in damp.location)}, scale={tuple(round(v, 4) for v in damp.scale)}, dims={tuple(round(v, 4) for v in damp.dimensions)}, mat={mat_damp.name}")
    print(f"EXTERNAL_IMAGES: {len(bpy.data.images)}")
    print(f"LIGHTING: sun={sun.name} color={tuple(round(c, 3) for c in sun.data.color)} energy={sun.data.energy} world={scene.world.name}")
    print(f"CAMERA: {scene.camera.name} type={scene.camera.data.type} ortho_scale={scene.camera.data.ortho_scale}")
    print(f"RENDER_CONFIG: engine={scene.render.engine} device={scene.cycles.device} res={scene.render.resolution_x}x{scene.render.resolution_y} samples={scene.cycles.samples} view={scene.view_settings.view_transform}/{scene.view_settings.look}")

    if args.samples is not None:
        scene.cycles.samples = args.samples
    if args.render_out:
        out_abs = os.path.abspath(args.render_out)
        os.makedirs(os.path.dirname(out_abs), exist_ok=True)
        scene.render.filepath = out_abs
        bpy.ops.render.render(write_still=True)
        print(f"REOPEN_RENDERED_PNG: {out_abs}")


if __name__ == "__main__":
    main()
