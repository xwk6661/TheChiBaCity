# -*- coding: utf-8 -*-
# ============================================================================
# TheChiBaCity - 预处理 Mixamo GLB，修复 UE Interchange 导入退化问题。
#
# 问题：DevAsset 里的 Mixamo GLB 根节点 Armature 带 scale=0.01（cm->m），
#       UE 的 Interchange glTF 导入器会把这个缩放叠加到每根骨骼的 RelativeTransform
#       上（逐级连乘 -> 骨骼缩放趋近 0），网格被压成几毫米，物理报
#       "Scale3D is (nearly) zero"。
#
# 处理：
#   1. 把 Armature 的旋转/缩放烘焙进骨骼树（所有骨骼局部缩放保持 1）
#   2. 重算 inverseBindMatrices，保持绑定姿势与蒙皮结果不变
#   3. 把蒙皮网格节点从 Armature 下提到场景根（消除 "not root" 警告）
#   4. 按目标身高整体缩放（修正 Medea 源文件 x10 单位错误）
#
# 用法（纯 Python，不需要 UE）：
#   python Scripts/Assets/prepare_mixamo_glb.py
# 输出：Saved/MixamoFixed/*.glb（随后由 import_characters.py 导入）
# ============================================================================
import json
import os
import struct
import sys

PROJECT_ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SRC_ROOT = r"E:\llmUsage\DevAsset\Mixamo\data\characters"
OUT_ROOT = os.path.join(PROJECT_ROOT, "Saved", "MixamoFixed")

# (输出名, 源文件, 目标身高 m)
CHARS = [
    ("Vanguard_By_T._Choonyung.glb", "Vanguard_By_T._Choonyung.glb", 1.82),
    ("Akai_E_Espiritu.glb",          "Akai_E_Espiritu.glb",          1.80),
    ("Medea_By_M._Arrebola.glb",     "Medea_By_M._Arrebola.glb",     1.70),
    ("Big_Vegas.glb",                "Big_Vegas.glb",                1.95),
    ("Ty.glb",                       "Ty.glb",                       1.90),
]

JSON_CHUNK = 0x4E4F534A
BIN_CHUNK = 0x004E4942


# ---------------------------------------------------------------- GLB 读写
def load_glb(path):
    with open(path, "rb") as f:
        data = f.read()
    magic, ver, length = struct.unpack_from("<III", data, 0)
    if magic != 0x46546C67:
        raise ValueError("not a GLB: %s" % path)
    off = 12
    js, bins = None, None
    while off < len(data):
        clen, ctype = struct.unpack_from("<II", data, off)
        chunk = data[off + 8: off + 8 + clen]
        if ctype == JSON_CHUNK:
            js = json.loads(chunk.decode("utf-8"))
        elif ctype == BIN_CHUNK:
            bins = bytearray(chunk)
        off += 8 + clen
    return js, bins


def save_glb(path, js, bins):
    raw = json.dumps(js, ensure_ascii=False, separators=(",", ":")).encode("utf-8")
    raw += b" " * ((4 - len(raw) % 4) % 4)
    bin_data = bytes(bins)
    bin_data += b"\x00" * ((4 - len(bin_data) % 4) % 4)
    total = 12 + 8 + len(raw) + 8 + len(bin_data)
    out = bytearray()
    out += struct.pack("<III", 0x46546C67, 2, total)
    out += struct.pack("<II", len(raw), JSON_CHUNK)
    out += raw
    out += struct.pack("<II", len(bin_data), BIN_CHUNK)
    out += bin_data
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(out)


# ---------------------------------------------------------------- 数学工具（列主序 4x4）
def mat_identity():
    return [1.0, 0, 0, 0, 0, 1.0, 0, 0, 0, 0, 1.0, 0, 0, 0, 0, 1.0]


def mat_mul(a, b):
    r = [0.0] * 16
    for c in range(4):
        for row in range(4):
            s = 0.0
            for k in range(4):
                s += a[k * 4 + row] * b[c * 4 + k]
            r[c * 4 + row] = s
    return r


def quat_to_mat(q):
    x, y, z, w = q
    xx, yy, zz = x * x, y * y, z * z
    xy, xz, yz = x * y, x * z, y * z
    wx, wy, wz = w * x, w * y, w * z
    return [1 - 2 * (yy + zz), 2 * (xy + wz), 2 * (xz - wy), 0,
            2 * (xy - wz), 1 - 2 * (xx + zz), 2 * (yz + wx), 0,
            2 * (xz + wy), 2 * (yz - wx), 1 - 2 * (xx + yy), 0,
            0, 0, 0, 1]


def quat_mul(a, b):
    ax, ay, az, aw = a
    bx, by, bz, bw = b
    return [aw * bx + ax * bw + ay * bz - az * by,
            aw * by - ax * bz + ay * bw + az * bx,
            aw * bz + ax * by - ay * bx + az * bw,
            aw * bw - ax * bx - ay * by - az * bz]


def quat_normalize(q):
    n = (q[0] ** 2 + q[1] ** 2 + q[2] ** 2 + q[3] ** 2) ** 0.5
    if n < 1e-12:
        return [0.0, 0.0, 0.0, 1.0]
    return [v / n for v in q]


def trs_to_mat(t, r, s):
    m = quat_to_mat(r if r else [0, 0, 0, 1])
    sc = s if s else [1, 1, 1]
    for c in range(3):
        for row in range(3):
            m[c * 4 + row] *= sc[c]
    if t:
        m[12], m[13], m[14] = t[0], t[1], t[2]
    return m


def mat_inv(m):
    a = [[m[c * 4 + r] for c in range(4)] for r in range(4)]
    n = 4
    aug = [a[i][:] + [1.0 if i == j else 0.0 for j in range(n)] for i in range(n)]
    for col in range(n):
        piv = max(range(col, n), key=lambda r: abs(aug[r][col]))
        if abs(aug[piv][col]) < 1e-20:
            return mat_identity()
        aug[col], aug[piv] = aug[piv], aug[col]
        pv = aug[col][col]
        aug[col] = [v / pv for v in aug[col]]
        for r in range(n):
            if r != col and abs(aug[r][col]) > 1e-20:
                f = aug[r][col]
                aug[r] = [aug[r][k] - f * aug[col][k] for k in range(2 * n)]
    inv = [0.0] * 16
    for i in range(n):
        for j in range(n):
            inv[j * 4 + i] = aug[i][n + j]
    return inv


def xform(m, p):
    x, y, z = p
    return (m[0] * x + m[4] * y + m[8] * z + m[12],
            m[1] * x + m[5] * y + m[9] * z + m[13],
            m[2] * x + m[6] * y + m[10] * z + m[14])


# ---------------------------------------------------------------- accessor 读写
COMP_FMT = {5126: "f", 5125: "I", 5123: "H", 5121: "B", 5122: "h", 5120: "b"}
TYPE_N = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}


def accessor_layout(js, idx):
    a = js["accessors"][idx]
    bv = js["bufferViews"][a["bufferView"]]
    fmt = COMP_FMT[a["componentType"]]
    n = TYPE_N[a["type"]]
    sz = struct.calcsize(fmt)
    stride = bv.get("byteStride", n * sz)
    base = bv.get("byteOffset", 0) + a.get("byteOffset", 0)
    return a, bv, fmt, n, sz, stride, base


def read_accessor(js, bins, idx):
    a, bv, fmt, n, sz, stride, base = accessor_layout(js, idx)
    out = []
    for i in range(a["count"]):
        out.append(list(struct.unpack_from("<" + fmt * n, bins, base + i * stride)))
    return out


def write_accessor(js, bins, idx, values):
    a, bv, fmt, n, sz, stride, base = accessor_layout(js, idx)
    for i, vals in enumerate(values):
        struct.pack_into("<" + fmt * n, bins, base + i * stride, *vals)
    # 更新 bounds（只有 POSITION/VEC3 需要，MAT4 的 min/max 不合法）
    if a["type"] == "VEC3":
        mins = [min(v[d] for v in values) for d in range(3)]
        maxs = [max(v[d] for v in values) for d in range(3)]
        a["min"] = mins
        a["max"] = maxs


# ---------------------------------------------------------------- 修复逻辑
def node_world_map(nodes):
    parent = {}
    for i, n in enumerate(nodes):
        for c in n.get("children", []):
            parent[c] = i

    world = {}

    def get(i):
        if i in world:
            return world[i]
        n = nodes[i]
        local = trs_to_mat(n.get("translation"), n.get("rotation"), n.get("scale"))
        if i in parent:
            local = mat_mul(get(parent[i]), local)
        world[i] = local
        return local

    for i in range(len(nodes)):
        get(i)
    return parent, world


def bind_pose_height(js, bins, nodes, world):
    """返回绑定姿势下所有蒙皮网格的骨骼空间 AABB 尺寸（glTF 单位）。"""
    top = -1e9
    bottom = 1e9
    for n in nodes:
        if "mesh" not in n or "skin" not in n:
            continue
        skin = js["skins"][n["skin"]]
        ibms = read_accessor(js, bins, skin["inverseBindMatrices"])
        joints = skin["joints"]
        skm = [mat_mul(world[joints[k]], list(ibms[k])) for k in range(len(joints))]
        for prim in js["meshes"][n["mesh"]]["primitives"]:
            attrs = prim["attributes"]
            if "POSITION" not in attrs or "JOINTS_0" not in attrs:
                continue
            pos = read_accessor(js, bins, attrs["POSITION"])
            jt = read_accessor(js, bins, attrs["JOINTS_0"])
            wt = read_accessor(js, bins, attrs["WEIGHTS_0"])
            for vi, p in enumerate(pos):
                y = 0.0
                for k in range(4):
                    w = wt[vi][k]
                    if w:
                        y += w * xform(skm[jt[vi][k]], p)[1]
                top = max(top, y)
                bottom = min(bottom, y)
    return top - bottom, top, bottom


def find_armature(js, nodes, world, skin_joint_set):
    """找到包含骨骼、且带非单位缩放的场景根节点。"""
    for sc in js.get("scenes", []):
        for root in sc.get("nodes", []):
            n = nodes[root]
            s = n.get("scale", [1, 1, 1])
            if any(abs(v - 1.0) > 1e-6 for v in s):
                # 子树里必须包含骨骼
                stack = list(n.get("children", []))
                while stack:
                    k = stack.pop()
                    if k in skin_joint_set:
                        return root
                    stack.extend(nodes[k].get("children", []))
    return None


def prepare(src, dst, target_height):
    js, bins = load_glb(src)
    nodes = js["nodes"]
    parent, world = node_world_map(nodes)
    skin_joint_set = set()
    for sk in js.get("skins", []):
        skin_joint_set.update(sk["joints"])

    arm_idx = find_armature(js, nodes, world, skin_joint_set)
    report = {"armature": nodes[arm_idx].get("name") if arm_idx is not None else None}

    # 修复前的真实绑定姿势高度（原始世界矩阵 + 原始 IBM，可信）
    raw_height, _, _ = bind_pose_height(js, bins, nodes, world)
    report["raw_height"] = raw_height

    if arm_idx is not None:
        arm = nodes[arm_idx]
        arm_t = arm.get("translation", [0, 0, 0])
        arm_r = quat_normalize(arm.get("rotation", [0, 0, 0, 1]))
        arm_s = arm.get("scale", [1, 1, 1])
        arm_rot_mat = quat_to_mat(arm_r)

        # --- 1) 把 Armature 的旋转/缩放烘焙进骨骼树：所有骨骼局部缩放 = 1 ---
        mesh_children = []
        subtree = []
        stack = list(arm.get("children", []))
        while stack:
            i = stack.pop()
            subtree.append(i)
            stack.extend(nodes[i].get("children", []))

        for i in subtree:
            n = nodes[i]
            if "mesh" in n:
                mesh_children.append(i)
                continue
            t = n.get("translation", [0, 0, 0])
            # 缩放按分量乘到局部位移上（Armature 缩放为均匀缩放）
            t = [t[0] * arm_s[0], t[1] * arm_s[1], t[2] * arm_s[2]]
            n["translation"] = t
            # 只有直接子节点需要额外叠加 Armature 的旋转/位移
            if parent.get(i) == arm_idx:
                n["translation"] = [a + b for a, b in zip(xform(arm_rot_mat, t), arm_t)]
                r = n.get("rotation", [0, 0, 0, 1])
                n["rotation"] = quat_normalize(quat_mul(arm_r, r))
            # 骨骼缩放全部归 1
            n.pop("scale", None)

        # Armature 自身恢复单位变换
        arm.pop("rotation", None)
        arm.pop("scale", None)
        arm.pop("translation", None)
        report["baked_children"] = len([i for i in subtree if nodes[i].get("name")])

        # --- 3) 蒙皮网格提到场景根（消除 "skinned mesh is not root"） ---
        for i in mesh_children:
            for p in nodes:
                if i in p.get("children", []):
                    p["children"].remove(i)
            for sc in js.get("scenes", []):
                if i not in sc.setdefault("nodes", []):
                    sc["nodes"].append(i)
            report["meshes_moved"] = report.get("meshes_moved", 0) + 1

    # --- 4) 目标身高归一化 ---
    k = 1.0
    if target_height and raw_height > 1e-6:
        k = target_height / raw_height
        # 整体缩放：节点位移 xk，顶点 xk；IBM 在下一步按最终世界矩阵重算
        for n in nodes:
            if "translation" in n:
                n["translation"] = [v * k for v in n["translation"]]
        done = set()
        for n in nodes:
            if "mesh" not in n:
                continue
            for prim in js["meshes"][n["mesh"]]["primitives"]:
                ai = prim["attributes"].get("POSITION")
                if ai is None or ai in done:
                    continue
                done.add(ai)
                pos = read_accessor(js, bins, ai)
                write_accessor(js, bins, ai, [[v * k for v in p] for p in pos])
    report["scale_k"] = k

    # --- 5) 按最终骨骼世界矩阵重算 inverseBindMatrices ---
    _, world_final = node_world_map(nodes)
    for sk in js.get("skins", []):
        ai = sk.get("inverseBindMatrices")
        if ai is None:
            continue
        mats = [mat_inv(world_final[j]) for j in sk["joints"]]
        write_accessor(js, bins, ai, mats)

    # --- 6) 自检：修复后绑定姿势高度 ---
    _, world4 = node_world_map(nodes)
    height2, _, _ = bind_pose_height(js, bins, nodes, world4)
    report["final_height"] = height2

    save_glb(dst, js, bins)
    return report


def main():
    if not os.path.isdir(OUT_ROOT):
        os.makedirs(OUT_ROOT)
    ok = True
    for out_name, src_name, target_h in CHARS:
        src = os.path.join(SRC_ROOT, src_name)
        dst = os.path.join(OUT_ROOT, out_name)
        if not os.path.isfile(src):
            print("[MISS] %s" % src)
            ok = False
            continue
        rep = prepare(src, dst, target_h)
        print("[OK] %-30s armature=%s raw=%.3fm -> final=%.3fm k=%.3f meshes_moved=%s -> %s" % (
            out_name, rep.get("armature"), rep.get("raw_height", -1),
            rep.get("final_height", -1), rep.get("scale_k", 1.0),
            rep.get("meshes_moved", 0), dst))
        if abs(rep.get("final_height", 0) - target_h) > 0.02:
            print("  [WARN] final height not equal to target %.2f" % target_h)
            ok = False
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
