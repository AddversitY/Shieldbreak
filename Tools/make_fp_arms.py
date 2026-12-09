"""Builds SK_SB_Soldier2_FPArms: the first-person arms of the full-body soldier, headless (Tools/MakeFPArms.bat).

Worn whole in first person (sb.Soldier2FirstPerson), SK_SB_Soldier2's scanned gloves closed into a lump on the rifle's
fore-grip and the whole 120k-triangle body was skinned for two arms (desktop 2026-12-08). This mesh keeps only the
soldier's upper arms and forearms (triangles whose vertices all follow arm bones) and puts the mannequin's own hands,
whose fingers are modeled to wrap a grip, at the wrists. The parts are joined, weighted from SKM_Manny by closest point
and saved as a skeletal mesh on the mannequin skeleton with two slots: M_Team_Soldier2 (MI_SB_Soldier2, team tinted)
and M_Hands (the mannequin's material; the game gives it the first-person arms' material).
Report: Saved/Logs/MakeFPArms.txt.

SB_ARMS_MODE=body (Tools/MakeSoldier2Body.bat) builds SK_SB_Soldier2_Body the same way for third person: the whole
soldier except its hands, with the mannequin's hands, plus LODs. The scanned gloves did not curl with the finger bones
(their fingers are fused, so closest-point weights put them on the palm) and stuck straight out through the guns
(Vincent, 2026-12-08: "Fingers of the character model protrude through the guns").
Report: Saved/Logs/MakeSoldier2Body.txt.
"""
import os

import unreal

MANNY = "/Game/Characters/Heroes/Mannequin/Meshes/SKM_Manny.SKM_Manny"
SOLDIER = "/Game/Shieldbreak/Art/Armor/SK_SB_Soldier2.SK_SB_Soldier2"
BODY = os.environ.get("SB_ARMS_MODE", "").strip().lower() == "body"
TARGET = "/Game/Shieldbreak/Art/Armor/" + ("SK_SB_Soldier2_Body" if BODY else "SK_SB_Soldier2_FPArms")
MATERIAL = "/Game/Shieldbreak/Art/Materials/MI_SB_Soldier2.MI_SB_Soldier2"
SUIT_SLOT = "M_Team_Soldier2"
HAND_SLOT = "M_Hands"
OUT = os.path.join(unreal.Paths.project_saved_dir(), "Logs", "MakeSoldier2Body.txt" if BODY else "MakeFPArms.txt")
lines = []

FINGERS = ("thumb", "index", "middle", "ring", "pinky")


def is_hand(name):
    n = name.lower()
    return n.startswith("hand_") or any(n.startswith(f) for f in FINGERS)


def is_arm(name):
    n = name.lower()
    return n.startswith("upperarm") or n.startswith("lowerarm")


def report(text):
    unreal.log("MakeFPArms: " + text)
    lines.append(str(text))
    with open(OUT, "w") as f:
        f.write("\n".join(lines) + "\n")


def first(obj, *names):
    for n in names:
        fn = getattr(obj, n, None)
        if fn is not None:
            return fn
    raise RuntimeError("none of %s on %s" % (names, obj))


def find_lib(*names):
    for n in names:
        lib = getattr(unreal, n, None)
        if lib is not None:
            return lib
    raise RuntimeError("no library among %s" % (names,))


def mesh_out(result, fallback):
    for x in result if isinstance(result, tuple) else (result,):
        if isinstance(x, unreal.DynamicMesh):
            return x
    return fallback


def pick(result, cls):
    for x in result if isinstance(result, tuple) else (result,):
        if isinstance(x, cls):
            return x
    return None


def bone_names(bones, mesh):
    res = first(bones, "get_all_bones_info")(mesh)
    infos = None
    for x in res if isinstance(res, tuple) else (res,):
        if isinstance(x, (list, unreal.Array)):
            infos = list(x)
    if infos is None:
        raise RuntimeError("no bone infos: %s" % (res,))
    out = {}
    for i, info in enumerate(infos):
        idx = info.get_editor_property("index") if hasattr(info, "get_editor_property") else i
        out[int(idx)] = str(info.get_editor_property("name"))
    return out


def dominant_bones(bones, mesh):
    """Vertex id -> bone index with the largest weight (-1 when the vertex has none)."""
    get = first(bones, "get_largest_vertex_bone_weight")
    queries = unreal.GeometryScript_MeshQueries
    count = queries.get_vertex_count(mesh)
    out = {}
    # Vertex ids can be sparse; the copies from assets are compact, so 0..count-1 (checked by the triangle pass).
    for vid in range(count):
        r = get(mesh, vid)
        w = pick(r, unreal.GeometryScriptBoneWeight)
        valid = next((x for x in (r if isinstance(r, tuple) else (r,)) if isinstance(x, bool)), True)
        out[vid] = int(w.get_editor_property("bone_index")) if (w is not None and valid) else -1
    return out


def triangles(mesh):
    queries = unreal.GeometryScript_MeshQueries
    res = queries.get_all_triangle_indices(mesh, False)
    tri_list = None
    for x in res if isinstance(res, tuple) else (res,):
        if type(x).__name__ == "GeometryScriptTriangleList":
            tri_list = x
    lists = getattr(unreal, "GeometryScript_List", None) or unreal.GeometryScript_ListUtils
    arr = lists.convert_triangle_list_to_array(tri_list)
    tris = None
    for x in arr if isinstance(arr, tuple) else (arr,):
        if isinstance(x, (list, unreal.Array)):
            tris = list(x)
    return tris


def keep_only(mesh, bones, keep):
    """Deletes every triangle that has a vertex whose dominant bone fails keep(name). Returns triangles kept."""
    names = bone_names(bones, mesh)
    dom = dominant_bones(bones, mesh)
    tris = triangles(mesh)
    doomed = []
    for tid, t in enumerate(tris):
        ok = True
        for v in (t.x, t.y, t.z):
            b = dom.get(v, -1)
            if b < 0 or not keep(names.get(b, "")):
                ok = False
                break
        if not ok:
            doomed.append(tid)
    lists = getattr(unreal, "GeometryScript_List", None) or unreal.GeometryScript_ListUtils
    idx = lists.convert_array_to_index_list(doomed, unreal.GeometryScriptIndexType.TRIANGLE)
    idx = pick(idx, unreal.GeometryScriptIndexList) or idx
    unreal.GeometryScript_MeshEdits.delete_triangles_from_mesh(mesh, idx)
    unreal.GeometryScript_MeshRepair.compact_mesh(mesh)
    return len(tris) - len(doomed)


def main():
    asset_utils = unreal.GeometryScript_AssetUtils
    lod = unreal.GeometryScriptMeshReadLOD()
    lod.lod_type = unreal.GeometryScriptLODType.SOURCE_MODEL
    lod.lod_index = 0
    copy_opts = unreal.GeometryScriptCopyMeshFromAssetOptions()
    manny = unreal.load_asset(MANNY)
    soldier = unreal.load_asset(SOLDIER)
    material = unreal.load_asset(MATERIAL)
    if not manny or not soldier:
        raise RuntimeError("missing input asset (manny %s, soldier %s)" % (manny, soldier))
    bones = find_lib("GeometryScript_BoneWeights", "GeometryScriptLibrary_MeshBoneWeightFunctions")

    arms = mesh_out(asset_utils.copy_mesh_from_skeletal_mesh(soldier, unreal.DynamicMesh(), copy_opts, lod), None)
    report("soldier tris %d" % arms.get_triangle_count())
    kept = keep_only(arms, bones, (lambda name: not is_hand(name)) if BODY else is_arm)
    report("soldier arm tris kept %d" % kept)

    hands = mesh_out(asset_utils.copy_mesh_from_skeletal_mesh(manny, unreal.DynamicMesh(), copy_opts, lod), None)
    report("manny tris %d" % hands.get_triangle_count())
    kept = keep_only(hands, bones, is_hand)
    report("manny hand tris kept %d" % kept)

    mats = unreal.GeometryScript_Materials
    report("material lib: %s" % [n for n in dir(mats) if not n.startswith("_")])
    # Soldier triangles: material 0. Mannequin hand triangles: material 1 (whatever slot they came from).
    ids = first(mats, "get_all_triangle_material_i_ds", "get_all_triangle_material_ids")
    hand_ids = set()
    res = ids(hands)
    for x in res if isinstance(res, tuple) else (res,):
        if type(x).__name__ == "GeometryScriptIndexList":
            lists = getattr(unreal, "GeometryScript_List", None) or unreal.GeometryScript_ListUtils
            arr = pick(lists.convert_index_list_to_array(x), unreal.Array) or lists.convert_index_list_to_array(x)
            hand_ids = set(int(i) for i in (arr if not isinstance(arr, tuple) else next(a for a in arr if isinstance(a, (list, unreal.Array)))))
    report("manny hand material ids %s" % sorted(hand_ids))
    remap = first(mats, "remap_material_i_ds", "remap_material_ids")
    for mid in sorted(hand_ids):
        if mid != 1:
            remap(hands, mid, 1)
    res = ids(arms)
    report("soldier material ids %s" % (res,))

    edits = unreal.GeometryScript_MeshEdits
    arm_tris = arms.get_triangle_count()
    first(edits, "append_mesh")(arms, hands, unreal.Transform())
    # append_mesh does not carry material ids over: the soldier's triangles come first (compacted), the hands after.
    mats.enable_material_i_ds(arms)
    total = arms.get_triangle_count()
    lists = getattr(unreal, "GeometryScript_List", None) or unreal.GeometryScript_ListUtils
    per_tri = lists.convert_array_to_index_list([0] * arm_tris + [1] * (total - arm_tris), unreal.GeometryScriptIndexType.MATERIAL_ID)
    per_tri = pick(per_tri, unreal.GeometryScriptIndexList) or per_tri
    mats.set_all_triangle_material_i_ds(arms, per_tri)
    report("max material id %s" % (mats.get_max_material_id(arms),))
    report("combined tris %d" % arms.get_triangle_count())

    # Weights from the mannequin for both parts (the soldier's own came from it the same way).
    manny_mesh = mesh_out(asset_utils.copy_mesh_from_skeletal_mesh(manny, unreal.DynamicMesh(), copy_opts, lod), None)
    first(bones, "copy_bones_from_mesh")(manny_mesh, arms)
    topts = unreal.GeometryScriptTransferBoneWeightsOptions()
    method = getattr(getattr(unreal, "TransferBoneWeightsMethod", None), "CLOSEST_POINT_ON_SURFACE", None)
    if method is not None:
        topts.set_editor_property("transfer_method", method)
    report("transfer -> %s" % (first(bones, "transfer_bone_weights_from_mesh")(manny_mesh, arms, topts),))

    create = find_lib("GeometryScript_NewAssetUtils", "GeometryScript_CreateNewAssetUtils")
    make = first(create, "create_new_skeletal_mesh_asset_from_mesh")
    skeleton = manny.get_editor_property("skeleton")
    sopts = unreal.GeometryScriptCreateNewSkeletalMeshAssetOptions()
    for prop, value in (("enable_recompute_normals", False), ("enable_recompute_tangents", True), ("use_mesh_bone_proportions", False)):
        try:
            sopts.set_editor_property(prop, value)
        except Exception as e:  # noqa: BLE001
            report("option %s: %s" % (prop, e))
    manny_mats = manny.get_editor_property("materials")
    hand_material = manny_mats[min(hand_ids)].material_interface if hand_ids and manny_mats else None
    report("manny slots %s; hand material %s" % ([str(m.material_slot_name) for m in manny_mats], hand_material))
    # One slot per material id, in order (an empty map gives a single slot).
    sopts.set_editor_property("materials", {unreal.Name(SUIT_SLOT): material, unreal.Name(HAND_SLOT): hand_material})
    if unreal.EditorAssetLibrary.does_asset_exist(TARGET):
        unreal.EditorAssetLibrary.delete_asset(TARGET)
    res = make(arms, skeleton, TARGET, sopts)
    sk = pick(res, unreal.SkeletalMesh) or unreal.load_asset(TARGET + "." + TARGET.rsplit("/", 1)[1])
    if not sk:
        raise RuntimeError("no skeletal mesh created: %s" % (res,))
    slots = sk.get_editor_property("materials")
    report("slots before: %s" % [str(m.material_slot_name) for m in slots])
    fixed = []
    for i, m in enumerate(slots):
        m.set_editor_property("material_interface", material if i == 0 else hand_material)
        m.set_editor_property("material_slot_name", unreal.Name(SUIT_SLOT if i == 0 else HAND_SLOT))
        fixed.append(m)
    sk.set_editor_property("materials", fixed)
    if BODY:
        # Third person is seen at a distance: Unreal's skeletal reduction at 50% and 25%, as SK_SB_Soldier2 has.
        try:
            sub = unreal.get_editor_subsystem(unreal.SkeletalMeshEditorSubsystem)
            report("regenerate_lod: %s" % (sub.regenerate_lod(sk, 3, True, True),))
        except Exception as e:  # noqa: BLE001
            report("LODs skipped: %s" % e)
    unreal.EditorAssetLibrary.save_asset(TARGET)
    report("slots: %s" % [(str(m.material_slot_name), m.material_interface.get_name() if m.material_interface else None) for m in sk.get_editor_property("materials")])
    report("hand slot index in SKM_Manny: %s" % (min(hand_ids) if hand_ids else None))
    report("RESULT OK %s" % TARGET)


try:
    open(OUT, "w").close()
    main()
except Exception as e:  # noqa: BLE001
    import traceback
    report("RESULT FAILED %s\n%s" % (e, traceback.format_exc()))
