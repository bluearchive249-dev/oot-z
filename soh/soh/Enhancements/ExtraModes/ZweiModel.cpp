// Copyright (c) 2026 Grimsfrost. All rights reserved. No copying, editing or additions, by people or AI tools, without the author's written consent. See AI-POLICY.md.
// oot-z, Zwei's look: the author's own N64 model of him (ZweiMeshData.inc, baked from the GLB by
// tools/zwei/bake_zwei_mesh.py), ridden on Link's bones. Link's limbs are hidden; each of Zwei's vertices is tied to a
// bone (blended with the next near a joint): where it sits along it and how far out, front and side. Each frame those
// bones are Link's own (where his limbs are this frame, and how they're turned), so every animation of Link's moves
// him. Below the waist the coat hangs from his hips (swinging back as he runs), not from his legs.
// Flat shaded, a colour a face (the model's texture, as a small palette). His cigarette and his two pistols are added
// here: the pistols in his hands while he shoots, at his hips when not. His own proportions (Link gives the turns, not
// the lengths: a child Link no different), zwei.height tall, his soles on the floor.
#include "soh/Enhancements/game-interactor/GameInteractor.h"
#include "soh/ShipInit.hpp"
#include "soh/frame_interpolation.h"
#include <cmath>
#include <vector>

extern "C" {
#include "z64.h"
#include "macros.h"
#include "functions.h"
#include "variables.h"
#include "GanondorfTuning.h"
#include "ZweiMode.h"
extern PlayState* gPlayState;
}

namespace {

// ---- Little vector things ----

Vec3f Add(Vec3f a, Vec3f b) {
    return { a.x + b.x, a.y + b.y, a.z + b.z };
}
Vec3f Sub(Vec3f a, Vec3f b) {
    return { a.x - b.x, a.y - b.y, a.z - b.z };
}
Vec3f Mul(Vec3f a, f32 k) {
    return { a.x * k, a.y * k, a.z * k };
}
f32 Dot(Vec3f a, Vec3f b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
Vec3f Cross(Vec3f a, Vec3f b) {
    return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x };
}
f32 Len(Vec3f a) {
    return sqrtf(Dot(a, a));
}
Vec3f Norm(Vec3f a, Vec3f fallback = { 0.0f, 1.0f, 0.0f }) {
    f32 l = Len(a);
    return (l > 0.0001f) ? Mul(a, 1.0f / l) : fallback;
}
// (b, with its part along a taken out)
Vec3f Ortho(Vec3f b, Vec3f a, Vec3f fallback) {
    Vec3f o = Sub(b, Mul(a, Dot(a, b)));
    if (Len(o) < 0.05f) {
        o = Sub(fallback, Mul(a, Dot(a, fallback)));
    }
    return Norm(o, { 1.0f, 0.0f, 0.0f });
}

// ---- Link's limbs, this frame ----

struct Limb {
    Vec3f pos;
    Vec3f ax[3]; // (his limb's own x, y and z, in the world)
    u32 frame = 0;
};
Limb sLimbs[PLAYER_LIMB_MAX];

// Of a limb's own axes, the one (either way) nearest a direction: how that limb is turned, in the way we need it
Vec3f AxisToward(const Limb& l, Vec3f dir) {
    Vec3f best = dir;
    f32 bestDot = 0.0f;
    for (s32 i = 0; i < 3; i++) {
        f32 d = Dot(l.ax[i], dir);
        if (fabsf(d) > fabsf(bestDot)) {
            bestDot = d;
            best = (d < 0.0f) ? Mul(l.ax[i], -1.0f) : l.ax[i];
        }
    }
    return best;
}

// ---- Zwei's model ----

enum ZweiBone : u8 {
    ZB_TRUNK_LO,
    ZB_TRUNK_HI,
    ZB_NECK,
    ZB_HEAD,
    ZB_L_UPPERARM,
    ZB_L_FOREARM,
    ZB_L_HAND,
    ZB_R_UPPERARM,
    ZB_R_FOREARM,
    ZB_R_HAND,
    ZB_L_THIGH,
    ZB_L_SHIN,
    ZB_L_FOOT,
    ZB_R_THIGH,
    ZB_R_SHIN,
    ZB_R_FOOT,
    ZB_HANG,
    ZB_COUNT
};

struct ZweiBind {
    u8 bone;
    f32 w;
    f32 t; // (along the bone: a fraction of it)
    f32 f; // (out from it: to the front, to the side; model units)
    f32 r;
};
struct ZweiVert {
    ZweiBind b[2];
    u8 bone;  // (the face's bone: its normal turns with it)
    f32 n[3]; // (its normal there: along, front, side)
};
struct ZweiGroup {
    u8 rgb[3];
    u16 first; // (its first vertex: its faces' vertices run on from there, three a face)
    u16 count;
};

#include "ZweiMeshData.inc"

struct ZweiGunTri {
    u8 col;      // (0 the steel, 1 the grip)
    f32 v[3][3]; // (gun units: the grip's middle at 0, x along the barrel, y up, z side; 1 = its length)
    f32 n[3];
};
#include "ZweiGunData.inc"

constexpr s32 kGroupCount = (s32)(sizeof(kZweiGroups) / sizeof(kZweiGroups[0]));
// (the extras, after the model's palette)
constexpr s32 G_CIG = kGroupCount, G_EMBER = kGroupCount + 1, G_GUN = kGroupCount + 2, G_GRIP = kGroupCount + 3,
              G_TOTAL = kGroupCount + 4;

struct ExtraDef {
    const char* key;
    u8 rgb[3];
};
const ExtraDef sExtras[4] = {
    { "zwei.model.cigarette", { 235, 232, 225 } },
    { "zwei.model.ember", { 255, 110, 30 } },
    // (the pistol's own colours, a shade brighter: its texture's average is darker than the steel looks)
    { "zwei.model.gun_steel", { (u8)MIN(kZweiGunColors[0][0] * 3 / 2, 255), (u8)MIN(kZweiGunColors[0][1] * 3 / 2, 255),
                                (u8)MIN(kZweiGunColors[0][2] * 3 / 2, 255) } },
    { "zwei.model.gun_grip", { kZweiGunColors[1][0], kZweiGunColors[1][1], kZweiGunColors[1][2] } },
};

struct ZTri {
    Vec3f p[3];
    Vec3f n;
};
std::vector<ZTri> sTris[G_TOTAL];

// A face of the extras, its normal turned away from "inside"
void Face(s32 g, Vec3f a, Vec3f b, Vec3f d, Vec3f inside) {
    Vec3f n = Norm(Cross(Sub(b, a), Sub(d, a)), { 0.0f, 1.0f, 0.0f });
    Vec3f mid = Mul(Add(Add(a, b), d), 1.0f / 3.0f);
    if (Dot(n, Sub(mid, inside)) < 0.0f) {
        n = Mul(n, -1.0f);
    }
    sTris[g].push_back({ { a, b, d }, n });
}

// A little box from a to b (the cigarette, the pistols)
void Box(s32 g, Vec3f a, Vec3f b, Vec3f upHint, f32 w, f32 h) {
    Vec3f along = Norm(Sub(b, a));
    Vec3f up = Ortho(upHint, along, { 0.0f, 1.0f, 0.0f });
    Vec3f side = Cross(along, up);
    Vec3f c[8];
    for (s32 i = 0; i < 8; i++) {
        Vec3f base = (i & 4) ? b : a;
        c[i] = Add(base, Add(Mul(side, ((i & 1) ? 0.5f : -0.5f) * w), Mul(up, ((i & 2) ? 0.5f : -0.5f) * h)));
    }
    Vec3f mid = Mul(Add(a, b), 0.5f);
    static const u8 kQuads[6][4] = { { 0, 1, 3, 2 }, { 4, 5, 7, 6 }, { 0, 1, 5, 4 },
                                     { 2, 3, 7, 6 }, { 0, 2, 6, 4 }, { 1, 3, 7, 5 } };
    for (const auto& q : kQuads) {
        Face(g, c[q[0]], c[q[1]], c[q[2]], mid);
        Face(g, c[q[0]], c[q[2]], c[q[3]], mid);
    }
}

// A bone of Link's, this frame: where it starts, its way (along, front, side) and length
struct Frame {
    Vec3f a;
    Vec3f u;
    Vec3f f;
    Vec3f r;
    f32 len;
};

Frame MakeFrame(Vec3f a, Vec3f b, Vec3f frontHint) {
    Frame fr;
    fr.a = a;
    fr.len = MAX(Len(Sub(b, a)), 0.01f);
    fr.u = Norm(Sub(b, a));
    fr.f = Ortho(frontHint, fr.u, { 0.0f, 0.0f, 1.0f });
    fr.r = Cross(fr.u, fr.f);
    return fr;
}

Frame MakeFrameDir(Vec3f a, Vec3f dir, f32 len, Vec3f frontHint) {
    return MakeFrame(a, Add(a, Mul(Norm(dir), len)), frontHint);
}

f32 MT(const char* key, f32 def) {
    return GdfTune(key, def);
}

Vec3f sCigTip = { 0.0f, 0.0f, 0.0f };
bool sCigTipValid = false;
Vec3f sMuzzle[2] = {};
bool sMuzzleValid = false;

void BuildZwei(PlayState* play, Player* p) {
    (void)play;
    for (auto& t : sTris) {
        t.clear();
    }
    const Limb* L = sLimbs;
    Vec3f worldUp = { 0.0f, 1.0f, 0.0f };
    s16 yaw = p->actor.shape.rot.y;
    Vec3f F = { Math_SinS(yaw), 0.0f, Math_CosS(yaw) };

    Vec3f waist = L[PLAYER_LIMB_WAIST].pos;
    Vec3f head = L[PLAYER_LIMB_HEAD].pos;
    Vec3f lSh = L[PLAYER_LIMB_L_SHOULDER].pos, rSh = L[PLAYER_LIMB_R_SHOULDER].pos;
    Vec3f lEl = L[PLAYER_LIMB_L_FOREARM].pos, rEl = L[PLAYER_LIMB_R_FOREARM].pos;
    Vec3f lWr = L[PLAYER_LIMB_L_HAND].pos, rWr = L[PLAYER_LIMB_R_HAND].pos;
    Vec3f lHip = L[PLAYER_LIMB_L_THIGH].pos, rHip = L[PLAYER_LIMB_R_THIGH].pos;
    Vec3f lKn = L[PLAYER_LIMB_L_SHIN].pos, rKn = L[PLAYER_LIMB_R_SHIN].pos;
    Vec3f lAn = L[PLAYER_LIMB_L_FOOT].pos, rAn = L[PLAYER_LIMB_R_FOOT].pos;
    Vec3f shMid = Mul(Add(lSh, rSh), 0.5f);

    // his trunk: up it, its front; how big Link is against the model (the model's sizes out from a bone, his)
    Vec3f tu = Norm(Sub(shMid, waist), worldUp);
    Vec3f tf = Ortho(AxisToward(L[PLAYER_LIMB_UPPER], F), tu, F);
    f32 s = MAX(Len(Sub(shMid, waist)), 1.0f) / kZweiModelTrunk * MT("zwei.model.girth", 1.0f);

    Frame fr[ZB_COUNT];
    Vec3f midT = Mul(Add(waist, shMid), 0.5f);
    fr[ZB_TRUNK_LO] = MakeFrame(waist, midT, tf);
    fr[ZB_TRUNK_HI] = MakeFrame(midT, shMid, tf);
    fr[ZB_NECK] = MakeFrame(shMid, head, tf);
    {
        const Limb& hl = L[PLAYER_LIMB_HEAD];
        Vec3f hu = AxisToward(hl, tu);
        Vec3f hf = Ortho(AxisToward(hl, tf), hu, tf);
        fr[ZB_HEAD] = MakeFrameDir(head, hu, kZweiBoneLen[ZB_HEAD] * s, hf);
    }
    Vec3f sh[2] = { lSh, rSh }, el[2] = { lEl, rEl }, wr[2] = { lWr, rWr };
    Vec3f hips[2] = { lHip, rHip }, knees[2] = { lKn, rKn }, ankles[2] = { lAn, rAn };
    s32 feet[2] = { PLAYER_LIMB_L_FOOT, PLAYER_LIMB_R_FOOT };
    for (s32 i = 0; i < 2; i++) {
        s32 o = i * 3;
        fr[ZB_L_UPPERARM + o] = MakeFrame(sh[i], el[i], tf);
        fr[ZB_L_FOREARM + o] = MakeFrame(el[i], wr[i], tf);
        fr[ZB_L_HAND + o] = MakeFrameDir(wr[i], Sub(wr[i], el[i]), kZweiBoneLen[ZB_L_HAND + o] * s, tf);
        fr[ZB_L_THIGH + o] = MakeFrame(hips[i], knees[i], tf);
        fr[ZB_L_SHIN + o] = MakeFrame(knees[i], ankles[i], tf);
        Vec3f footUp = Norm(Sub(knees[i], ankles[i]), worldUp);
        Vec3f footFwd = Ortho(AxisToward(L[feet[i]], F), footUp, F);
        // (the model's foot runs down a little to the toe: so does his)
        Vec3f footDir = Add(footFwd, Mul(footUp, -0.25f));
        fr[ZB_L_FOOT + o] = MakeFrameDir(ankles[i], footDir, kZweiBoneLen[ZB_L_FOOT + o] * s, footUp);
    }
    // the coat: straight down from his hips, swung back as he moves
    {
        Vec3f trail = Mul(p->actor.velocity, -MT("zwei.model.coat_trail", 0.06f));
        trail.y = 0.0f;
        if (Len(trail) > 0.6f) {
            trail = Mul(Norm(trail), 0.6f);
        }
        Vec3f down = Add(Vec3f{ 0.0f, -1.0f, 0.0f }, trail);
        fr[ZB_HANG] = MakeFrameDir(waist, down, kZweiBoneLen[ZB_HANG] * s, Ortho(tf, worldUp, F));
    }

    // Zwei's own skeleton: each bone turned as Link's is this frame, but as long as the model's, and where the model
    // has it on its parent (so a child Link's short limbs don't squash him). His height: zwei.height
    s = MT("zwei.height", 74.0f) / kZweiModelHeight;
    for (s32 b = 0; b < ZB_COUNT; b++) {
        fr[b].len = kZweiBoneLen[b] * s;
        s32 parent = kZweiBoneParent[b];
        if (parent >= 0) {
            const Frame& pf = fr[parent];
            const f32* st = kZweiBoneStart[b];
            fr[b].a = Add(pf.a, Add(Mul(pf.u, st[0] * pf.len), Add(Mul(pf.f, st[1] * s), Mul(pf.r, st[2] * s))));
        }
    }

    // every vertex, on its bones
    f32 lowest = 1e9f;
    for (s32 g = 0; g < kGroupCount; g++) {
        const ZweiGroup& grp = kZweiGroups[g];
        auto& out = sTris[g];
        for (u16 t = 0; t < grp.count; t++) {
            ZTri tri;
            for (s32 k = 0; k < 3; k++) {
                const ZweiVert& v = kZweiVerts[grp.first + t * 3 + k];
                Vec3f pos = { 0.0f, 0.0f, 0.0f };
                for (s32 j = 0; j < 2; j++) {
                    const ZweiBind& b = v.b[j];
                    if (b.w <= 0.0f) {
                        continue;
                    }
                    const Frame& f = fr[b.bone];
                    Vec3f q = Add(f.a, Add(Mul(f.u, b.t * f.len), Add(Mul(f.f, b.f * s), Mul(f.r, b.r * s))));
                    pos = Add(pos, Mul(q, b.w));
                }
                tri.p[k] = pos;
                lowest = MIN(lowest, pos.y);
                if (k == 0) {
                    const Frame& f = fr[v.bone];
                    tri.n = Norm(Add(Mul(f.u, v.n[0]), Add(Mul(f.f, v.n[1]), Mul(f.r, v.n[2]))));
                }
            }
            out.push_back(tri);
        }
    }

    // the cigarette: at the corner of his mouth, tipped down a little
    if (MT("zwei.cigarette", 1.0f) != 0.0f) {
        const Frame& h = fr[ZB_HEAD];
        Vec3f m = Add(h.a, Add(Mul(h.u, kZweiMouth[0] * h.len), Add(Mul(h.f, kZweiMouth[1] * s), Mul(h.r, kZweiMouth[2] * s))));
        m = Add(m, Mul(h.r, MT("zwei.model.cig_side", 0.012f) * s));
        Vec3f dir = Norm(Add(Mul(h.f, 0.95f), Mul(h.u, -0.30f)));
        f32 len = MT("zwei.model.cig_length", 0.035f) * s, w = 0.007f * s;
        Vec3f end = Add(m, Mul(dir, len));
        Box(G_CIG, m, end, h.u, w, w);
        Vec3f tip = Add(end, Mul(dir, w * 0.8f));
        Box(G_EMBER, end, tip, h.u, w * 1.1f, w * 1.1f);
        sCigTip = tip;
        sCigTipValid = true;
    }

    // the pistols (the author's model, both): in his hands while he shoots, at his hips under the coat when not
    {
        f32 size = MT("zwei.model.gun_size", 0.13f) * s;
        Vec3f tr = Cross(tu, tf);
        for (s32 i = 0; i < 2; i++) {
            Vec3f grip, fwd, up;
            const Frame& hand = fr[ZB_L_HAND + i * 3];
            const Frame& thigh = fr[ZB_L_THIGH + i * 3];
            if (Zwei_GunsOut()) {
                grip = Add(hand.a, Mul(hand.u, MT("zwei.model.gun_in_hand", 0.03f) * s));
                fwd = F;
                up = Ortho(worldUp, fwd, worldUp);
            } else {
                Vec3f side = Norm(Sub(thigh.a, fr[ZB_TRUNK_LO].a), tr);
                grip = Add(Add(thigh.a, Mul(side, 0.035f * s)), Mul(tu, 0.01f * s));
                fwd = Vec3f{ 0.0f, -1.0f, 0.0f };
                up = Ortho(Mul(F, -1.0f), fwd, F);
            }
            Vec3f side = Cross(fwd, up);
            auto G = [&](const f32* v) {
                return Add(grip, Add(Mul(fwd, v[0] * size), Add(Mul(up, v[1] * size), Mul(side, v[2] * size))));
            };
            for (const ZweiGunTri& t : kZweiGunTris) {
                ZTri tri;
                for (s32 k = 0; k < 3; k++) {
                    tri.p[k] = G(t.v[k]);
                }
                tri.n = Norm(Add(Mul(fwd, t.n[0]), Add(Mul(up, t.n[1]), Mul(side, t.n[2]))));
                sTris[(t.col == 0) ? G_GUN : G_GRIP].push_back(tri);
            }
            sMuzzle[i] = G(kZweiGunMuzzle);
        }
        sMuzzleValid = Zwei_GunsOut();
    }

    // stood on the floor: his soles where Link's feet are (in the air, as high over his waist as when he last stood)
    static f32 sDrop = 0.0f;
    bool grounded = (p->actor.bgCheckFlags & BGCHECKFLAG_GROUND) && (lowest < 1e8f);
    if (grounded) {
        sDrop = p->actor.world.pos.y - lowest;
    }
    Vec3f d = { 0.0f, sDrop, 0.0f };
    for (auto& g : sTris) {
        for (ZTri& t : g) {
            for (Vec3f& q : t.p) {
                q = Add(q, d);
            }
        }
    }
    sCigTip = Add(sCigTip, d);
    sMuzzle[0] = Add(sMuzzle[0], d);
    sMuzzle[1] = Add(sMuzzle[1], d);
}

} // namespace

// ---- Drawing it ----
// (outside the unnamed namespace: the draw macros declare the frame interpolation's helpers where they're used)

static void DrawZwei(PlayState* play, Player* p) {
    GraphicsContext* gfxCtx = play->state.gfxCtx;
    Vec3f o = p->actor.world.pos;
    f32 scale = MT("zwei.scale", 1.0f);
    // (vertices are tenths of a unit, about his feet: fine enough, and well inside the vertex range)
    const f32 kRes = 10.0f;

    size_t total = 0;
    for (auto& t : sTris) {
        total += t.size();
    }
    if (total == 0) {
        return;
    }

    OPEN_DISPS(gfxCtx);
    Matrix_Push();
    Matrix_Translate(o.x, o.y, o.z, MTXMODE_NEW);
    Matrix_Scale(scale / kRes, scale / kRes, scale / kRes, MTXMODE_APPLY);
    gSPMatrix(POLY_OPA_DISP++, MATRIX_NEWMTX(gfxCtx), G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
    Matrix_Pop();

    gDPPipeSync(POLY_OPA_DISP++);
    gDPSetCombineLERP(POLY_OPA_DISP++, PRIMITIVE, 0, SHADE, 0, 0, 0, 0, PRIMITIVE, PRIMITIVE, 0, SHADE, 0, 0, 0, 0,
                      PRIMITIVE);
    gDPSetCycleType(POLY_OPA_DISP++, G_CYC_2CYCLE);
    gDPSetRenderMode(POLY_OPA_DISP++, G_RM_FOG_SHADE_A, G_RM_AA_ZB_OPA_SURF2);
    gSPTexture(POLY_OPA_DISP++, 0xFFFF, 0xFFFF, 0, G_TX_RENDERTILE, G_OFF);
    gSPClearGeometryMode(POLY_OPA_DISP++, G_TEXTURE_GEN | G_TEXTURE_GEN_LINEAR | G_CULL_BOTH | G_SHADING_SMOOTH);
    gSPSetGeometryMode(POLY_OPA_DISP++, G_ZBUFFER | G_SHADE | G_LIGHTING | G_FOG);

    Vtx* vtx = (Vtx*)Graph_Alloc(gfxCtx, sizeof(Vtx) * total * 3);
    size_t v = 0;
    auto Coord = [&](f32 x) { return (s16)CLAMP(x * kRes, -32000.0f, 32000.0f); };

    f32 bright = MT("zwei.model.brightness", 1.0f);
    for (s32 c = 0; c < G_TOTAL; c++) {
        auto& tris = sTris[c];
        if (tris.empty()) {
            continue;
        }
        u8 rgb[3];
        for (s32 k = 0; k < 3; k++) {
            rgb[k] = (c < kGroupCount)
                         ? (u8)CLAMP((s32)((f32)kZweiGroups[c].rgb[k] * bright), 0, 255)
                         : (u8)CLAMP((s32)GdfTuneAt(sExtras[c - kGroupCount].key, k, (f32)sExtras[c - kGroupCount].rgb[k]), 0, 255);
        }
        gDPPipeSync(POLY_OPA_DISP++);
        gDPSetPrimColor(POLY_OPA_DISP++, 0, 0, rgb[0], rgb[1], rgb[2], 255);

        for (size_t start = 0; start < tris.size(); start += 10) {
            size_t count = MIN(tris.size() - start, (size_t)10);
            Vtx* batch = &vtx[v];
            for (size_t i = 0; i < count; i++) {
                const ZTri& t = tris[start + i];
                for (s32 k = 0; k < 3; k++) {
                    Vtx* out = &vtx[v++];
                    Vec3f q = Sub(t.p[k], o);
                    out->n.ob[0] = Coord(q.x);
                    out->n.ob[1] = Coord(q.y);
                    out->n.ob[2] = Coord(q.z);
                    out->n.flag = 0;
                    out->n.tc[0] = out->n.tc[1] = 0;
                    out->n.n[0] = (s8)(t.n.x * 120.0f);
                    out->n.n[1] = (s8)(t.n.y * 120.0f);
                    out->n.n[2] = (s8)(t.n.z * 120.0f);
                    out->n.a = 255;
                }
            }
            gSPVertex(POLY_OPA_DISP++, (uintptr_t)batch, (s32)(count * 3), 0);
            size_t i = 0;
            for (; i + 1 < count; i += 2) {
                u8 a = (u8)(i * 3);
                gSP2Triangles(POLY_OPA_DISP++, a, a + 1, a + 2, 0, a + 3, a + 4, a + 5, 0);
            }
            if (i < count) {
                u8 a = (u8)(i * 3);
                gSP1Triangle(POLY_OPA_DISP++, a, a + 1, a + 2, 0);
            }
        }
    }
    gDPPipeSync(POLY_OPA_DISP++);
    CLOSE_DISPS(gfxCtx);
}

namespace {

bool ModelOn(Player* p) {
    return Zwei_Active() && !ZweiRig_Active() && (gPlayState != nullptr) && (p == GET_PLAYER(gPlayState)) &&
           (GdfTune("zwei.model", 1.0f) != 0.0f);
}

void RegisterZweiModel() {
    // Link's own limbs hidden (his hands kept while they hold one of his items: a bottle, the ocarina, the bow)
    REGISTER_VB_SHOULD(VB_PLAYER_OVERRIDE_LIMB_DRAW, {
        s32 limbIndex = va_arg(args, s32);
        Gfx** dList = va_arg(args, Gfx**);
        Player* player = (Player*)va_arg(args, void*);
        (void)va_arg(args, PlayState*);

        bool holding = (player->heldItemAction != PLAYER_IA_NONE) && (Player_GetMeleeWeaponHeld(player) == 0);
        bool keepHand = holding && ((limbIndex == PLAYER_LIMB_L_HAND) || (limbIndex == PLAYER_LIMB_R_HAND));
        if (ModelOn(player) && !keepHand) {
            *dList = nullptr;
        }
    });
}

RegisterShipInitFunc initFunc(RegisterZweiModel, {});

} // namespace

// Where each of Link's limbs is this frame; with the last of them, Zwei is built and drawn
extern "C" void Zwei_PostLimbDraw(PlayState* play, Player* player, s32 limbIndex) {
    if ((limbIndex <= 0) || (limbIndex >= PLAYER_LIMB_MAX) || !ModelOn(player)) {
        return;
    }
    static Vec3f sZero = { 0.0f, 0.0f, 0.0f };
    Limb& l = sLimbs[limbIndex];
    Matrix_MultVec3f(&sZero, &l.pos);
    for (s32 i = 0; i < 3; i++) {
        Vec3f unit = { (i == 0) ? 100.0f : 0.0f, (i == 1) ? 100.0f : 0.0f, (i == 2) ? 100.0f : 0.0f };
        Vec3f end;
        Matrix_MultVec3f(&unit, &end);
        l.ax[i] = Norm(Sub(end, l.pos), { 0.0f, 1.0f, 0.0f });
    }
    l.frame = play->gameplayFrames;

    if (limbIndex != PLAYER_LIMB_TORSO) {
        return;
    }
    // (every limb seen this frame: the skeleton's last is the torso)
    for (s32 i = PLAYER_LIMB_WAIST; i < PLAYER_LIMB_MAX; i++) {
        if (sLimbs[i].frame != play->gameplayFrames) {
            return;
        }
    }
    sCigTipValid = false;
    sMuzzleValid = false;
    BuildZwei(play, player);
    DrawZwei(play, player);
}

// The cigarette's tip, as drawn this frame (scaled as he is): where the smoke curls from
extern "C" s32 Zwei_GetCigaretteTip(Vec3f* out) {
    if (ZweiRig_Active()) {
        return ZweiRig_GetCigaretteTip(out); // (on Ganondorf's skeleton: drawn by ZweiRig.cpp)
    }
    if (!sCigTipValid || (gPlayState == nullptr)) {
        return false;
    }
    Player* p = GET_PLAYER(gPlayState);
    f32 scale = GdfTune("zwei.scale", 1.0f);
    Vec3f o = p->actor.world.pos;
    *out = Add(o, Mul(Sub(sCigTip, o), scale));
    return true;
}

// A pistol's muzzle as drawn this frame (0 left, 1 right; scaled as he is). False: not in his hands, or not drawn
extern "C" s32 Zwei_GetMuzzle(s32 hand, Vec3f* out) {
    if (ZweiRig_Active()) {
        return ZweiRig_GetMuzzle(hand, out);
    }
    if (!sMuzzleValid || (gPlayState == nullptr) || (hand < 0) || (hand > 1)) {
        return false;
    }
    Player* p = GET_PLAYER(gPlayState);
    f32 scale = GdfTune("zwei.scale", 1.0f);
    Vec3f o = p->actor.world.pos;
    *out = Add(o, Mul(Sub(sMuzzle[hand], o), scale));
    return true;
}
