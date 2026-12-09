# Copyright (c) 2026 Grimsfrost. All rights reserved. No copying, editing or additions, by people or AI tools, without the author's written consent. See AI-POLICY.md.
# oot-z: bakes Zwei's model (the author's GLB) into ZweiMeshData.inc for ZweiModel.cpp.
#
# The model is unrigged; here each vertex is tied to one bone of a simple skeleton laid over it (blended with the
# next bone near a joint), as where it sits along that bone and how far out from it, front and side. In game the
# same bones are Link's, this frame: so the mesh follows every animation of his. Below the waist, what isn't leg is
# the coat, and hangs from his hips. Each face gets its texture's colour (a small palette, flat shaded, N64 style).
#
# python3 tools/zwei/bake_zwei_mesh.py <model.glb> soh/soh/Enhancements/ExtraModes/ZweiMeshData.inc
import io, json, struct, sys
import numpy as np
from PIL import Image

PALETTE = 40

# ---- The model's skeleton (model units; y up, he faces +z, his left is +x) ----
J = {
    "waist": (0.0, 0.05, 0.02), "midT": (0.0, 0.17, 0.02), "shMid": (0.0, 0.29, 0.01), "neck": (0.0, 0.345, 0.02),
    "headTop": (0.0, 0.476, 0.0),
    "lSh": (0.11, 0.29, 0.0), "lEl": (0.15, 0.13, 0.01), "lWr": (0.15, 0.0, 0.03), "lTip": (0.15, -0.06, 0.04),
    "rSh": (-0.11, 0.29, 0.0), "rEl": (-0.15, 0.13, 0.01), "rWr": (-0.145, 0.0, 0.03), "rTip": (-0.145, -0.06, 0.04),
    "lHip": (0.055, 0.05, 0.02), "lKn": (0.075, -0.19, 0.03), "lAn": (0.11, -0.42, 0.01), "lToe": (0.12, -0.46, 0.17),
    "rHip": (-0.055, 0.05, 0.02), "rKn": (-0.075, -0.19, 0.03), "rAn": (-0.11, -0.42, 0.01), "rToe": (-0.12, -0.46, 0.17),
    "hangEnd": (0.0, -0.30, 0.02),
}
J = {k: np.array(v) for k, v in J.items()}
UP = np.array([0.0, 1.0, 0.0])
FRONT = np.array([0.0, 0.0, 1.0])

# Bones, in the order ZweiModel.cpp builds them: name, start, end, parent, front hint ("front" or "up")
BONES = [
    ("ZB_TRUNK_LO", "waist", "midT", None, "front"),
    ("ZB_TRUNK_HI", "midT", "shMid", 0, "front"),
    ("ZB_NECK", "shMid", "neck", 1, "front"),
    ("ZB_HEAD", "neck", "headTop", 2, "front"),
    ("ZB_L_UPPERARM", "lSh", "lEl", 1, "front"),
    ("ZB_L_FOREARM", "lEl", "lWr", 4, "front"),
    ("ZB_L_HAND", "lWr", "lTip", 5, "front"),
    ("ZB_R_UPPERARM", "rSh", "rEl", 1, "front"),
    ("ZB_R_FOREARM", "rEl", "rWr", 7, "front"),
    ("ZB_R_HAND", "rWr", "rTip", 8, "front"),
    ("ZB_L_THIGH", "lHip", "lKn", 0, "front"),
    ("ZB_L_SHIN", "lKn", "lAn", 10, "front"),
    ("ZB_L_FOOT", "lAn", "lToe", 11, "up"),
    ("ZB_R_THIGH", "rHip", "rKn", 0, "front"),
    ("ZB_R_SHIN", "rKn", "rAn", 13, "front"),
    ("ZB_R_FOOT", "rAn", "rToe", 14, "up"),
    ("ZB_HANG", "waist", "hangEnd", 0, "front"),
]
ARMS = {4, 5, 6, 7, 8, 9}
LEGS = {10, 11, 12, 13, 14, 15}


def ortho(b, a):
    o = b - a * np.dot(a, b)
    return o / np.linalg.norm(o)


def frame(i):
    _, s, e, _, hint = BONES[i]
    A, B = J[s], J[e]
    L = np.linalg.norm(B - A)
    u = (B - A) / L
    f = ortho(UP if hint == "up" else FRONT, u)
    r = np.cross(u, f)
    return A, u, f, r, L


FR = [frame(i) for i in range(len(BONES))]


def seg_dist(v, i):
    A, u, f, r, L = FR[i]
    t = np.clip(np.dot(v - A, u) / L, 0.0, 1.0)
    return np.linalg.norm(v - (A + u * t * L)), np.dot(v - A, u) / L


def assign(v):
    """The bone a vertex belongs to"""
    d = {i: seg_dist(v, i)[0] for i in range(len(BONES))}
    below = v[1] < J["waist"][1]
    if below:
        legs = min(LEGS, key=lambda i: d[i])
        # (the trousers and shoes; anything further out from the leg is the coat)
        if d[legs] < (0.06 if v[1] > -0.30 else 0.09):
            return legs
        return 16
    arms = min(ARMS, key=lambda i: d[i])
    if d[arms] < 0.032 and abs(v[0]) > 0.095:
        return arms
    return min((0, 1, 2, 3), key=lambda i: d[i] if i != 3 else (d[i] if v[1] > 0.33 else 9.0))


def children(i):
    return [k for k, b in enumerate(BONES) if b[3] == i]


def weights(v, b):
    """One bone, or two blended near a joint: [(bone, weight)]"""
    _, t = seg_dist(v, b)
    if b == 16:
        # the coat: with his trunk at the waist, hanging free lower down
        k = float(np.clip((v[1] - (J["waist"][1] - 0.10)) / 0.10, 0.0, 1.0)) * 0.6
        return [(16, 1.0 - k), (0, k)] if k > 0.0 else [(16, 1.0)]
    parent = BONES[b][3]
    if t < 0.2 and parent is not None and not (b in LEGS and parent == 0 and v[1] < J["waist"][1] - 0.02):
        w = 0.5 * (1.0 - max(t, 0.0) / 0.2)
        return [(b, 1.0 - w), (parent, w)]
    kids = [k for k in children(b) if (k in ARMS) == (b in ARMS) and (k in LEGS) == (b in LEGS) and k != 16]
    if t > 0.8 and len(kids) == 1:
        w = 0.5 * (min(t, 1.0) - 0.8) / 0.2
        return [(b, 1.0 - w), (kids[0], w)]
    return [(b, 1.0)]


def local(v, i):
    A, u, f, r, L = FR[i]
    q = v - A
    return np.dot(q, u) / L, np.dot(q, f), np.dot(q, r)


def load(path):
    data = open(path, "rb").read()
    jl = struct.unpack("<I", data[12:16])[0]
    j = json.loads(data[20:20 + jl])
    b0 = 20 + jl
    bl = struct.unpack("<I", data[b0:b0 + 4])[0]
    B = data[b0 + 8:b0 + 8 + bl]

    def acc(i):
        a = j["accessors"][i]
        v = j["bufferViews"][a["bufferView"]]
        n = {"SCALAR": 1, "VEC2": 2, "VEC3": 3}[a["type"]]
        dt = {5126: np.float32, 5125: np.uint32, 5123: np.uint16}[a["componentType"]]
        arr = np.frombuffer(B, dt, a["count"] * n, v.get("byteOffset", 0) + a.get("byteOffset", 0))
        return arr.reshape(-1, n) if n > 1 else arr

    p = j["meshes"][0]["primitives"][0]
    iv = j["bufferViews"][j["images"][0]["bufferView"]]
    o = iv.get("byteOffset", 0)
    img = Image.open(io.BytesIO(B[o:o + iv["byteLength"]])).convert("RGB")
    return (acc(p["attributes"]["POSITION"]).astype(np.float64), acc(p["attributes"]["TEXCOORD_0"]).astype(np.float64),
            acc(p["indices"]).reshape(-1, 3), np.asarray(img).astype(np.float64) / 255.0)


def face_colors(P, UV, I, tex):
    H, W, _ = tex.shape
    out = []
    for t in I:
        s = []
        for w in [(1 / 3, 1 / 3, 1 / 3), (0.6, 0.2, 0.2), (0.2, 0.6, 0.2), (0.2, 0.2, 0.6)]:
            u, v = np.dot(w, UV[t])
            s.append(tex[int(np.clip(v, 0, 1) * (H - 1)), int(np.clip(u, 0, 1) * (W - 1))])
        out.append(np.mean(s, 0))
    return np.array(out)


def kmeans(X, k, iters=30):
    rng = np.random.default_rng(1)
    C = X[rng.choice(len(X), k, replace=False)]
    for _ in range(iters):
        lab = np.argmin(((X[:, None] - C[None]) ** 2).sum(-1), 1)
        for c in range(k):
            if np.any(lab == c):
                C[c] = X[lab == c].mean(0)
    return C, lab


def main(src, dst):
    P, UV, I, tex = load(src)
    cols = face_colors(P, UV, I, tex)
    pal, lab = kmeans(cols, PALETTE)
    used = sorted(set(lab.tolist()))

    # each face's own vertices (flat shaded: its own normal), colour by colour
    verts, groups = [], {c: [] for c in used}
    order = sorted(range(len(I)), key=lambda fi: lab[fi])
    for fi in order:
        t = I[fi]
        a, b, c = P[t[0]], P[t[1]], P[t[2]]
        n = np.cross(b - a, c - a)
        n = n / (np.linalg.norm(n) + 1e-12)
        bone = assign((a + b + c) / 3.0)  # (the whole face on one bone's side: no face torn across a seam)
        idx = []
        for v in (a, b, c):
            ws = weights(v, bone)
            entry = []
            for (bi, w) in ws:
                t_, f_, r_ = local(v, bi)
                entry.append((bi, w, t_, f_, r_))
            A, u, f, r, L = FR[bone]
            nl = (np.dot(n, u), np.dot(n, f), np.dot(n, r))
            idx.append(len(verts))
            verts.append((entry, bone, nl))
        groups[lab[fi]].append(idx)

    trunk = np.linalg.norm(J["shMid"] - J["waist"])
    with open(dst, "w") as o:
        o.write("// Copyright (c) 2026 Grimsfrost. All rights reserved. No copying, editing or additions, by people or AI "
                "tools, without the author's written consent. See AI-POLICY.md.\n")
        o.write("// oot-z: Zwei's model, baked by tools/zwei/bake_zwei_mesh.py from the author's GLB. Do not edit by hand.\n")
        o.write("// %d faces, %d palette colours\n\n" % (len(I), len(used)))
        o.write("static const f32 kZweiModelTrunk = %.6ff; // (waist to shoulders, model units)\n" % trunk)
        o.write("static const f32 kZweiBoneLen[ZB_COUNT] = {%s};\n" % ", ".join("%.6ff" % FR[i][4] for i in range(len(BONES))))
        # each bone's start in its parent's frame (along as a fraction of the parent, front, side): Zwei's own
        # proportions, posed by Link's turns
        o.write("static const s8 kZweiBoneParent[ZB_COUNT] = {%s};\n" % ", ".join(str(-1 if b[3] is None else b[3]) for b in BONES))
        starts = []
        for i, b in enumerate(BONES):
            if b[3] is None:
                starts.append((0.0, 0.0, 0.0))
            else:
                starts.append(local(J[b[1]], b[3]))
        o.write("static const f32 kZweiBoneStart[ZB_COUNT][3] = {%s};\n" % ", ".join("{%.5ff, %.5ff, %.5ff}" % st for st in starts))
        o.write("static const f32 kZweiModelHeight = %.6ff; // (soles to crown)\n" % (J["headTop"][1] - min(P[:, 1])))
        o.write("static const f32 kZweiMouth[3] = {%.6ff, %.6ff, %.6ff}; // (on the head bone: along, front, side)\n"
                % local(np.array([0.012, 0.372, 0.075]), 3))
        o.write("\n// a vertex: up to two bones, each (bone, weight, along (a fraction of it), front, side); the face's bone"
                " and its normal there (along, front, side)\n")
        o.write("static const ZweiVert kZweiVerts[] = {\n")
        for entry, bone, nl in verts:
            e = list(entry) + [(entry[0][0], 0.0, 0.0, 0.0, 0.0)] * (2 - len(entry))
            o.write("    {{{%d, %.4ff, %.5ff, %.5ff, %.5ff}, {%d, %.4ff, %.5ff, %.5ff, %.5ff}}, %d, {%.3ff, %.3ff, %.3ff}},\n"
                    % (e[0][0], e[0][1], e[0][2], e[0][3], e[0][4], e[1][0], e[1][1], e[1][2], e[1][3], e[1][4], bone,
                       nl[0], nl[1], nl[2]))
        o.write("};\n\n")
        o.write("// the palette, and each colour's faces (three vertices each, in order)\n")
        o.write("static const ZweiGroup kZweiGroups[] = {\n")
        for c in used:
            rgb = np.clip(pal[c] * 255.0, 0, 255).astype(int)
            first = groups[c][0][0]
            o.write("    {{%d, %d, %d}, %d, %d},\n" % (rgb[0], rgb[1], rgb[2], first, len(groups[c])))
        o.write("};\n")
    return verts, groups, used


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])
