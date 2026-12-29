"""Dumps what the grip poser (Art/blender/pose_grips.py) needs, in Unreal space (cm): hand and arm meshes with weights,
the mannequin's bones, the idle poses and the guns with their sockets. Output folder: env SB_GRIP_DATA (local only: it
holds Epic mannequin geometry, so never commit it). Run through Tools/DumpGripData.bat."""
import json
import os
import traceback

import unreal

OUT = os.environ["SB_GRIP_DATA"]
ART = "/Game/Shieldbreak/Art/"
MESHES = {"manny": "/Game/Characters/Heroes/Mannequin/Meshes/SKM_Manny", "fparms": ART + "Armor/SK_SB_Soldier2_FPArms",
          "soldier2": ART + "Armor/SK_SB_Soldier2"}
GUNS = ["BattleRifle", "Sniper", "Sidearm", "RailLance", "RocketLauncher", "BattleRifle_NoMag", "Sniper_NoMag", "Sidearm_NoMag",
        "BattleRifle_Mag", "Sniper_Mag", "Sidearm_Mag"]
LOCO = "/Game/Characters/Heroes/Mannequin/Animations/Locomotion/"
POSES = {"rifle": LOCO + "Rifle/MM_Rifle_Idle_Hipfire", "pistol": LOCO + "Pistol/MM_Pistol_Idle_Hipfire"}
log = []


def pick(result, cls):
    for x in result if isinstance(result, tuple) else (result,):
        if isinstance(x, cls):
            return x
    return None


def xf(t):
    q, p, s = t.rotation, t.translation, t.scale3d
    return [p.x, p.y, p.z, q.x, q.y, q.z, q.w, s.x, s.y, s.z]


def geometry(mesh):
    L = getattr(unreal, "GeometryScript_List", None) or unreal.GeometryScript_ListUtils
    Q = unreal.GeometryScript_MeshQueries
    vl = pick(Q.get_all_vertex_positions(mesh, False), unreal.GeometryScriptVectorList)
    va = L.convert_vector_list_to_array(vl)
    va = pick(va, unreal.Array) or va
    tl = pick(Q.get_all_triangle_indices(mesh, False), unreal.GeometryScriptTriangleList)
    ta = L.convert_triangle_list_to_array(tl)
    ta = pick(ta, unreal.Array) or ta
    return [[round(v.x, 4), round(v.y, 4), round(v.z, 4)] for v in va], [[t.x, t.y, t.z] for t in ta]


def write(name, data):
    with open(os.path.join(OUT, name + ".json"), "w") as f:
        json.dump(data, f)
    log.append("wrote " + name)


def main():
    A = unreal.GeometryScript_AssetUtils
    B = getattr(unreal, "GeometryScript_BoneWeights", None) or unreal.GeometryScript_Bones
    lod = unreal.GeometryScriptMeshReadLOD()
    lod.lod_type = unreal.GeometryScriptLODType.SOURCE_MODEL
    opts = unreal.GeometryScriptCopyMeshFromAssetOptions()
    for name, path in MESHES.items():
        mesh = pick(A.copy_mesh_from_skeletal_mesh(unreal.load_asset(path), unreal.DynamicMesh(), opts, lod), unreal.DynamicMesh)
        v, t = geometry(mesh)
        infos = pick(B.get_all_bones_info(mesh), unreal.Array)
        bones = [{"name": str(b.get_editor_property("name")), "index": b.get_editor_property("index"),
                  "parent": b.get_editor_property("parent_index"), "local": xf(b.get_editor_property("local_transform"))} for b in infos]
        w = []
        if name != "soldier2":
            for i in range(len(v)):
                arr = pick(B.get_vertex_bone_weights(mesh, i), unreal.Array) or []
                w.append([[x.get_editor_property("bone_index"), round(x.get_editor_property("weight"), 4)] for x in arr])
        else:
            for i in range(len(v)):
                x = pick(B.get_largest_vertex_bone_weight(mesh, i), unreal.GeometryScriptBoneWeight)
                w.append([[x.get_editor_property("bone_index"), 1.0]] if x else [])
        write(name, {"v": v, "t": t, "bones": bones, "w": w})
    for gun in GUNS:
        asset = unreal.load_asset(ART + "Weapons/SM_SB_" + gun)
        if not asset:
            log.append("no " + gun)
            continue
        slod = unreal.GeometryScriptMeshReadLOD()
        mesh = pick(A.copy_mesh_from_static_mesh(asset, unreal.DynamicMesh(), opts, slod), unreal.DynamicMesh)
        v, t = geometry(mesh)
        socks = {}
        for s in ("Muzzle", "Trigger", "SupportHand", "Magazine"):
            f = asset.find_socket(s)
            if f:
                p = f.get_editor_property("relative_location")
                socks[s] = [p.x, p.y, p.z]
        write("gun_" + gun, {"v": v, "t": t, "sockets": socks})
    X = unreal.AnimPoseExtensions
    for name, path in POSES.items():
        anim = unreal.load_asset(path)
        if not anim:
            log.append("no pose " + path)
            continue
        pose = X.get_anim_pose_at_time(anim, 0.0, unreal.AnimPoseEvaluationOptions())
        write("pose_" + name, {str(b): xf(X.get_bone_pose(pose, b, unreal.AnimPoseSpaces.LOCAL)) for b in X.get_bone_names(pose)})
    log.append("RESULT OK")


try:
    main()
except Exception:  # noqa: BLE001
    log.append("RESULT FAILED\n" + traceback.format_exc())
with open(os.path.join(OUT, "log.txt"), "w") as f:
    f.write("\n".join(log))
