# Copyright (c) 2026 Grimsfrost. All rights reserved. No copying, editing or additions, by people or AI tools, without the author's written consent. See AI-POLICY.md.
# oot-z: bakes Zwei's pistol (the author's GLB, ~385k triangles) down to an N64-sized mesh: ZweiGunData.inc.
#
# Seen from the side, a pistol is its outline, thick: so the model is cut into its parts by colour (the silver steel,
# the black grip), each part's side outline found and simplified, and pushed out to the part's own thickness (from
# the model, seen from above). Each part one colour (the model's texture, averaged over it).
#
# python3 tools/zwei/bake_zwei_gun.py <gun.glb> soh/soh/Enhancements/ExtraModes/ZweiGunData.inc
import io, json, struct, sys
import cv2
import numpy as np
from PIL import Image
from scipy.spatial import Delaunay

RES = 220          # outline grid, cells along the gun
SIMPLIFY = 0.02   # outline simplification (a fraction of the gun's length)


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
    mat = j["materials"][0]["pbrMetallicRoughness"]["baseColorTexture"]["index"]
    iv = j["bufferViews"][j["images"][j["textures"][mat]["source"]]["bufferView"]]
    o = iv.get("byteOffset", 0)
    img = Image.open(io.BytesIO(B[o:o + iv["byteLength"]])).convert("RGB")
    return (acc(p["attributes"]["POSITION"]).astype(np.float64), acc(p["attributes"]["TEXCOORD_0"]).astype(np.float64),
            acc(p["indices"]).reshape(-1, 3), np.asarray(img).astype(np.float64) / 255.0)


def triangulate(poly):
    """A simple polygon's triangles, by clipping ears"""
    pts = [tuple(p) for p in poly]
    idx = list(range(len(pts)))
    area = sum(pts[i][0] * pts[(i + 1) % len(pts)][1] - pts[(i + 1) % len(pts)][0] * pts[i][1] for i in range(len(pts)))
    sign = 1.0 if area > 0 else -1.0

    def cross(o, a, b):
        return (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0])

    def inside(p, a, b, c):
        return cross(a, b, p) * sign >= 0 and cross(b, c, p) * sign >= 0 and cross(c, a, p) * sign >= 0

    out = []
    guard = 0
    while len(idx) > 3 and guard < 10000:
        guard += 1
        for k in range(len(idx)):
            i0, i1, i2 = idx[k - 1], idx[k], idx[(k + 1) % len(idx)]
            a, b, c = pts[i0], pts[i1], pts[i2]
            if cross(a, b, c) * sign <= 0:
                continue
            if any(inside(pts[j], a, b, c) for j in idx if j not in (i0, i1, i2)):
                continue
            out.append((i0, i1, i2))
            idx.pop(k)
            break
        else:
            break
    if len(idx) == 3:
        out.append(tuple(idx))
    return out


def main(src, dst):
    P, UV, I, tex = load(src)
    H, W, _ = tex.shape
    cen = P[I].mean(1)
    uv = UV[I].mean(1)
    col = tex[(np.clip(uv[:, 1], 0, 1) * (H - 1)).astype(int), (np.clip(uv[:, 0], 0, 1) * (W - 1)).astype(int)]
    lum = col.mean(1)
    dark = (lum < 0.25) & (cen[:, 1] < 0.12) & (cen[:, 0] > 0.2)  # (the grip: dark, in the handle)

    lo, hi = P.min(0), P.max(0)
    length = hi[0] - lo[0]
    cell = length / RES
    gw = int(np.ceil((hi[0] - lo[0]) / cell)) + 3
    gh = int(np.ceil((hi[1] - lo[1]) / cell)) + 3

    def cells(mask):
        img = np.zeros((gh, gw), np.uint8)
        xs = ((cen[mask, 0] - lo[0]) / cell).astype(int) + 1
        ys = ((cen[mask, 1] - lo[1]) / cell).astype(int) + 1
        img[ys, xs] = 255
        img = cv2.morphologyEx(img, cv2.MORPH_CLOSE, np.ones((5, 5), np.uint8))
        return img

    parts = []
    for name, mask in (("steel", ~dark), ("grip", dark)):
        img = cells(mask)
        cnts, _ = cv2.findContours(img, cv2.RETR_EXTERNAL, cv2.CHAIN_APPROX_NONE)
        rgb = np.clip(col[mask].mean(0) * 255.0, 0, 255)
        zs = cen[mask, 2]
        half = max(np.percentile(np.abs(zs), 95), 0.02)
        for c in cnts:
            if cv2.contourArea(c) < 40:
                continue
            ap = cv2.approxPolyDP(c, SIMPLIFY * RES, True).reshape(-1, 2).astype(np.float64)
            if len(ap) < 3:
                continue
            pts = np.stack([(ap[:, 0] - 1) * cell + lo[0], (ap[:, 1] - 1) * cell + lo[1]], 1)
            parts.append((name, rgb, half, pts))

    # (the gun's own axes: forward is along the barrel, the muzzle at the far -x end; up is +y)
    tris = []
    for name, rgb, half, pts in parts:
        ci = 0 if name == "steel" else 1
        for t in triangulate(pts):
            a, b, c = pts[list(t)]
            for z, n in ((half, (0, 0, 1)), (-half, (0, 0, -1))):
                tris.append((ci, [(a[0], a[1], z), (b[0], b[1], z), (c[0], c[1], z)], n))
        for i in range(len(pts)):
            a, b = pts[i], pts[(i + 1) % len(pts)]
            e = b - a
            n = np.array([e[1], -e[0], 0.0])
            n /= np.linalg.norm(n) + 1e-12
            q = [(a[0], a[1], half), (b[0], b[1], half), (b[0], b[1], -half), (a[0], a[1], -half)]
            tris.append((ci, [q[0], q[1], q[2]], tuple(n)))
            tris.append((ci, [q[0], q[2], q[3]], tuple(n)))

    steel = [p for p in parts if p[0] == "steel"]
    grip = [p for p in parts if p[0] == "grip"]
    gripC = np.vstack([p[3] for p in grip]).mean(0) if grip else np.array([0.55, -0.15])
    muzzle = (lo[0], hi[1] - 0.16 * (hi[1] - lo[1]))
    # out to the game's axes: x forward (along the barrel), y up, z side; the length 1
    def g(v):
        return ((-(v[0] - gripC[0])) / length, (v[1] - gripC[1]) / length, v[2] / length)

    colors = [steel[0][1] if steel else (150, 150, 150), grip[0][1] if grip else (30, 30, 30)]
    with open(dst, "w") as o:
        o.write("// Copyright (c) 2026 Grimsfrost. All rights reserved. No copying, editing or additions, by people or AI "
                "tools, without the author's written consent. See AI-POLICY.md.\n")
        o.write("// oot-z: Zwei's pistol, baked by tools/zwei/bake_zwei_gun.py from the author's GLB. Do not edit by hand.\n")
        o.write("// %d faces. Gun units: the grip's middle at 0, x along the barrel (forward), y up, z side; 1 = its length.\n\n"
                % len(tris))
        o.write("static const u8 kZweiGunColors[2][3] = {{%d, %d, %d}, {%d, %d, %d}};\n" % tuple(int(x) for x in list(colors[0]) + list(colors[1])))
        m = g((muzzle[0], muzzle[1], 0.0))
        o.write("static const f32 kZweiGunMuzzle[3] = {%.5ff, %.5ff, %.5ff};\n" % m)
        o.write("static const ZweiGunTri kZweiGunTris[] = {\n")
        for ci, vs, n in tris:
            gv = [g(v) for v in vs]
            gn = (-n[0], n[1], n[2])
            o.write("    {%d, {{%.5ff, %.5ff, %.5ff}, {%.5ff, %.5ff, %.5ff}, {%.5ff, %.5ff, %.5ff}}, {%.3ff, %.3ff, %.3ff}},\n"
                    % (ci, *gv[0], *gv[1], *gv[2], *gn))
        o.write("};\n")
    print(len(tris), "faces;", len(parts), "parts; muzzle", m)


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])
