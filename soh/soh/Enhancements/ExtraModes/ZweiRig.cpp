// Copyright (c) 2026 Grimsfrost. All rights reserved. No copying, editing or additions, by people or AI tools, without the author's written consent. See AI-POLICY.md.
// oot-z, Zwei on Ganondorf's skeleton. Ganondorf's mode runs underneath (his puppet follows Link, his animations,
// walks and runs), but his own model and cape aren't drawn: Zwei's is, skinned to the same 25 limbs with his own bone
// lengths, his overcoat a cape on its own cloth (ZweiRigCore.cpp), set on the floor and shrunk to a Hylian soldier's
// height. Ganondorf's idle stretched his arms out like an alien's: on the ground Zwei stands in his own pose, and the
// walk and run clips sway him from it (z_boss_ganon.c, BossGanon_Player_ZweiWalk).
#include "ZweiRigCore.h"
#include "soh/cvar_prefixes.h"
#include <libultraship/bridge/consolevariablebridge.h>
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

struct ZweiGunTri {
    u8 group;    // (0 steel, 1 grip)
    f32 v[3][3]; // (gun units: the grip's middle at 0, x along the barrel, y up, z side; 1 = its length)
    f32 n[3];
};
#include "ZweiGunData.inc"

namespace {

const ZweiRig::Tables& T() {
    return ZweiRig::GetTables();
}

u32 sClothFrame = 0;
bool sClothOn = false;
Vec3f sLastRing = { 0, 0, 0 };
f32 sGround = 0.0f; // (how far he's lifted to stand on the floor: his legs aren't Ganondorf's length)
std::vector<float> sOut;
Vec3f sMuzzle[2];
bool sMuzzleValid = false;
Vec3f sCigTip;
bool sCigValid = false;

struct Prop {
    Vec3f p[3]; // (in the skeleton's space, before he's set on the floor and shrunk)
    u8 rgb[3];
};
std::vector<Prop> sProps;

Vec3f V3(const float* f) {
    return { f[0], f[1], f[2] };
}
Vec3f VSub(Vec3f a, Vec3f b) {
    return { a.x - b.x, a.y - b.y, a.z - b.z };
}
Vec3f VAdd(Vec3f a, Vec3f b) {
    return { a.x + b.x, a.y + b.y, a.z + b.z };
}
Vec3f VMul(Vec3f a, f32 k) {
    return { a.x * k, a.y * k, a.z * k };
}
Vec3f VNorm(Vec3f a, Vec3f fallback) {
    f32 l = sqrtf(SQ(a.x) + SQ(a.y) + SQ(a.z));
    return (l > 0.0001f) ? VMul(a, 1.0f / l) : fallback;
}
Vec3f VCross(Vec3f a, Vec3f b) {
    return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x };
}
Vec3f ProbeAt(const ZweiRig::Mat* M, int probe) {
    float f[3];
    ZweiRig::Probe(M, probe, f);
    return V3(f);
}

// A pistol: its grip at `at`, barrel along x, up y (the gun's own model, both hands alike)
void AddGun(Vec3f at, Vec3f x, Vec3f upHint, f32 size, Vec3f* muzzle) {
    Vec3f y = VNorm(VSub(upHint, VMul(x, x.x * upHint.x + x.y * upHint.y + x.z * upHint.z)), { 0, 1, 0 });
    Vec3f z = VCross(x, y);
    auto G = [&](const f32* g) {
        return VAdd(at, VAdd(VMul(x, g[0] * size), VAdd(VMul(y, g[1] * size), VMul(z, g[2] * size))));
    };
    for (const ZweiGunTri& t : kZweiGunTris) {
        Prop pr;
        for (int k = 0; k < 3; k++) {
            pr.p[k] = G(t.v[k]);
        }
        for (int c = 0; c < 3; c++) {
            u8 base = kZweiGunColors[t.group][c];
            pr.rgb[c] = (t.group == 0) ? (u8)MIN(base * 3 / 2, 255) : base;
        }
        sProps.push_back(pr);
    }
    *muzzle = G(kZweiGunMuzzle);
}

// A little box from a to b (the cigarette)
void AddBox(Vec3f a, Vec3f b, f32 w, const u8* rgb, const u8* tipRgb) {
    Vec3f d = VNorm(VSub(b, a), { 0, 0, 1 });
    Vec3f s1 = VNorm(VCross(d, { 0, 1, 0 }), { 1, 0, 0 });
    Vec3f s2 = VCross(d, s1);
    Vec3f c[2][4];
    for (int e = 0; e < 2; e++) {
        Vec3f o = e ? b : a;
        c[e][0] = VAdd(o, VAdd(VMul(s1, w), VMul(s2, w)));
        c[e][1] = VAdd(o, VAdd(VMul(s1, -w), VMul(s2, w)));
        c[e][2] = VAdd(o, VAdd(VMul(s1, -w), VMul(s2, -w)));
        c[e][3] = VAdd(o, VAdd(VMul(s1, w), VMul(s2, -w)));
    }
    for (int k = 0; k < 4; k++) {
        int n = (k + 1) & 3;
        Prop p1 = { { c[0][k], c[1][k], c[1][n] }, { rgb[0], rgb[1], rgb[2] } };
        Prop p2 = { { c[0][k], c[1][n], c[0][n] }, { rgb[0], rgb[1], rgb[2] } };
        sProps.push_back(p1);
        sProps.push_back(p2);
    }
    Prop e1 = { { c[1][0], c[1][1], c[1][2] }, { tipRgb[0], tipRgb[1], tipRgb[2] } };
    Prop e2 = { { c[1][0], c[1][2], c[1][3] }, { tipRgb[0], tipRgb[1], tipRgb[2] } };
    sProps.push_back(e1);
    sProps.push_back(e2);
}

ZweiRig::Mat ToMat(const MtxF& m) {
    ZweiRig::Mat o;
    for (int r = 0; r < 3; r++) {
        for (int c = 0; c < 4; c++) {
            o.m[r][c] = m.mf[c][r];
        }
    }
    return o;
}

} // namespace

extern "C" s32 ZweiRig_Active(void) {
    return Zwei_Active() && (CVarGetInteger(CVAR_ENHANCEMENT("Zwei.Rig"), 1) != 0) &&
           (CVarGetInteger(CVAR_ENHANCEMENT("PlayAsGanondorf.Enabled"), 1) != 0);
}

// His bone lengths: each limb set where his own sits on its parent (Ganondorf's are longer, and broader)
extern "C" void ZweiRig_LimbPos(s32 limbIndex, Vec3f* pos) {
    s32 i = limbIndex - 1;
    if ((i < 0) || (i >= 25) || !T().limbPosSet[i]) {
        return;
    }
    pos->x = T().limbPos[i * 3 + 0];
    pos->y = T().limbPos[i * 3 + 1];
    pos->z = T().limbPos[i * 3 + 2];
}

extern "C" const f32* ZweiRig_LimbPosTable(void) {
    return T().limbPos;
}

extern "C" const s16* ZweiRig_OwnJoints(void) {
    return T().ownJoints;
}
extern "C" const f32* ZweiRig_ClipMean(s32 sprint) {
    return sprint ? T().meanSprint : T().meanWalk;
}
extern "C" const f32* ZweiRig_ToeDir(s32 right) {
    return &T().toeDir[right ? 3 : 0];
}

extern "C" void ZweiRig_Draw(PlayState* play, Actor* actor, MtxF* limbWorld, f32 floorY, s32 grounded) {
    const ZweiRig::Tables& t = T();
    ZweiRig::Mat M[25];
    for (int l = 0; l < 25; l++) {
        M[l] = ToMat(limbWorld[l]);
    }
    f32 yaw = (f32)BINANG_TO_RAD(actor->shape.rot.y);
    Player* player = GET_PLAYER(play);
    f32 speed = fabsf(player->linearVelocity);

    // ---- The cloth, once a frame (from where it hangs on him after a gap, a warp or a new scene)
    Vec3f ring = { M[1].m[0][3], M[1].m[1][3], M[1].m[2][3] };
    if (play->gameplayFrames != sClothFrame) {
        bool jump = !sClothOn || (play->gameplayFrames - sClothFrame > 3) ||
                    (Math_Vec3f_DistXYZ(&ring, &sLastRing) > 120.0f);
        if (jump) {
            ZweiRig::ClothReset(M, yaw);
            for (int i = 0; i < 20; i++) {
                ZweiRig::ClothStep(M, yaw, 0.0f, 0.18f, floorY - sGround);
            }
            sClothOn = true;
        }
        f32 moving = (speed > 0.5f) ? 1.0f : 0.0f;
        f32 go = GdfTune("zwei.rig.run_billow", 1.4f) * CLAMP((speed - 3.5f) / 1.5f, 0.0f, 1.0f);
        ZweiRig::ClothStep(M, yaw, GdfTune("zwei.rig.billow", 1.2f) * moving + go, (go > 0.0f) ? 0.4f : 0.18f,
                           floorY - sGround);
        sClothFrame = play->gameplayFrames;
        sLastRing = ring;
    }

    // ---- Him, this frame
    ZweiRig::SetLegGirth(GdfTune("zwei.rig.leg_girth", 1.3f));
    sOut.resize((size_t)t.faces * 9);
    float(*p)[3] = (float(*)[3])sOut.data();
    ZweiRig::Deform(M, yaw, p);
    s32 n = t.faces * 3;
    f32 lowest = 1.0e9f;
    for (s32 i = 0; i < n; i++) {
        lowest = MIN(lowest, p[i][1]);
    }
    // (on the ground: his soles on the floor; in the air: carried up with the skeleton, lifted as he was when he left
    //  the ground. Ganondorf's puppet can count himself grounded while Link is up on Zwei's own jumps: Link's feet and
    //  Zwei's jump decide)
    f32 airVy;
    bool onGround = grounded && ((player->actor.bgCheckFlags & BGCHECKFLAG_GROUND) != 0) && !Zwei_RigAir(&airVy);
    if (onGround) {
        sGround = floorY - lowest;
    }
    // (his height at Ganondorf's scale was measured at 0.01: if the mode sizes Ganondorf, the same height still)
    // ---- His props: the pistols (in his hands while they're out, else at his hips) and the cigarette
    sProps.clear();
    // (the coat's yoke left on his body, a shade darker: with the coat flown off his back there was nothing there)
    {
        f32 dark = GdfTune("zwei.rig.yoke_dark", 0.8f);
        for (int i = 0; i < ZweiRig::ShellFaces(); i++) {
            float tri[3][3];
            Prop pr;
            ZweiRig::ShellTri(i, tri);
            for (int c = 0; c < 3; c++) {
                pr.p[c] = { tri[c][0], tri[c][1], tri[c][2] };
                pr.rgb[c] = (u8)CLAMP(t.faceRGB[ZweiRig::ShellFace(i) * 3 + c] * dark, 0.0f, 255.0f);
            }
            sProps.push_back(pr);
        }
    }
    {
        f32 size = GdfTune("zwei.model.gun_size", 0.13f) * t.zu;
        bool out = Zwei_GunsOut();
        for (int h = 0; h < 2; h++) {
            if (out) {
                Vec3f wr = ProbeAt(M, h ? t.rWr : t.lWr), tip = ProbeAt(M, h ? t.rTip : t.lTip);
                Vec3f x = VNorm(VSub(tip, wr), { 0, 0, 1 });
                AddGun(VAdd(wr, VMul(VSub(tip, wr), 0.45f)), x, { 0, 1, 0 }, size, &sMuzzle[h]);
            } else {
                Vec3f a = ProbeAt(M, h ? t.rHolA : t.lHolA), b = ProbeAt(M, h ? t.rHolB : t.lHolB);
                Vec3f f = ProbeAt(M, h ? t.rHolF : t.lHolF);
                AddGun(a, VNorm(VSub(b, a), { 0, -1, 0 }), VSub(f, a), size, &sMuzzle[h]);
            }
        }
        if (GdfTune("zwei.cigarette", 1.0f) != 0.0f) {
            static const u8 sPaper[3] = { 235, 232, 225 };
            static const u8 sEmber[3] = { 255, 110, 30 };
            // (in his head's own frame, in units of his model: where it sits in his mouth, where its tip is, how thick.
            //  The first was three times too thick and up at his nose, the user, 10 Dec)
            Vec3f o = ProbeAt(M, t.cigA);
            Vec3f ax = VMul(VSub(ProbeAt(M, t.cigX), o), 100.0f);
            Vec3f ay = VMul(VSub(ProbeAt(M, t.cigY), o), 100.0f);
            Vec3f az = VMul(VSub(ProbeAt(M, t.cigB), o), 100.0f);
            auto H = [&](f32 x, f32 y, f32 z) { return VAdd(o, VAdd(VMul(ax, x), VAdd(VMul(ay, y), VMul(az, z)))); };
            Vec3f a = H(GdfTuneAt("zwei.rig.cig_at", 0, -0.014f), GdfTuneAt("zwei.rig.cig_at", 1, 0.0f),
                        GdfTuneAt("zwei.rig.cig_at", 2, 0.0f));
            Vec3f b = VAdd(a, VSub(H(GdfTuneAt("zwei.rig.cig_dir", 0, -0.010f), GdfTuneAt("zwei.rig.cig_dir", 1, -0.008f),
                                     GdfTuneAt("zwei.rig.cig_dir", 2, 0.040f)),
                                   o));
            AddBox(a, b, GdfTune("zwei.rig.cig_width", 0.0028f) * t.zu, sPaper, sEmber);
            sCigTip = b;
        }
    }

    f32 k = GdfTune("zwei.rig.height", 67.0f) / (t.restHeight * MAX(actor->scale.y, 0.0001f) / 0.01f);
    Vec3f base = { actor->world.pos.x, lowest + sGround, actor->world.pos.z };

    auto Final = [&](Vec3f p) {
        return Vec3f{ base.x + (p.x - base.x) * k, base.y + (p.y + sGround - base.y) * k, base.z + (p.z - base.z) * k };
    };
    sMuzzle[0] = Final(sMuzzle[0]);
    sMuzzle[1] = Final(sMuzzle[1]);
    sMuzzleValid = Zwei_GunsOut();
    sCigTip = Final(sCigTip);
    sCigValid = GdfTune("zwei.cigarette", 1.0f) != 0.0f;

    // (lit as in the previews: a light over the camera's shoulder, both sides of a face alike)
    Vec3f f = { play->view.eye.x - play->view.lookAt.x, 0.0f, play->view.eye.z - play->view.lookAt.z };
    f32 fl = sqrtf(SQ(f.x) + SQ(f.z));
    if (fl < 0.001f) {
        f = { 0.0f, 0.0f, 1.0f };
    } else {
        f.x /= fl;
        f.z /= fl;
    }
    Vec3f right = { f.z, 0.0f, -f.x };
    Vec3f L = { f.x * 0.75f + right.x * 0.35f, 0.55f, f.z * 0.75f + right.z * 0.35f };
    f32 ll = sqrtf(SQ(L.x) + SQ(L.y) + SQ(L.z));
    L.x /= ll;
    L.y /= ll;
    L.z /= ll;
    f32 bright = GdfTune("zwei.rig.brightness", 1.0f);

    GraphicsContext* gfxCtx = play->state.gfxCtx;
    static std::vector<Vtx> sVtx;
    sVtx.resize(n);
    Vtx* vtx = sVtx.data();
    const f32 kRes = 10.0f; // (vertices in tenths of a unit about his feet)
    for (s32 fi = 0; fi < t.faces; fi++) {
        Vec3f q[3];
        for (s32 c = 0; c < 3; c++) {
            const float* s = p[fi * 3 + c];
            q[c] = { (s[0] - base.x) * k, (s[1] + sGround - base.y) * k, (s[2] - base.z) * k };
        }
        Vec3f e1 = { q[1].x - q[0].x, q[1].y - q[0].y, q[1].z - q[0].z };
        Vec3f e2 = { q[2].x - q[0].x, q[2].y - q[0].y, q[2].z - q[0].z };
        Vec3f nn = { e1.y * e2.z - e1.z * e2.y, e1.z * e2.x - e1.x * e2.z, e1.x * e2.y - e1.y * e2.x };
        f32 nl = sqrtf(SQ(nn.x) + SQ(nn.y) + SQ(nn.z)) + 1e-9f;
        f32 shade = (0.55f + 0.45f * fabsf((nn.x * L.x + nn.y * L.y + nn.z * L.z) / nl)) * bright;
        bool tex = t.faceTextured[fi] != 0;
        for (s32 c = 0; c < 3; c++) {
            Vtx* v = &vtx[fi * 3 + c];
            v->v.ob[0] = (s16)CLAMP(q[c].x * kRes, -32000.0f, 32000.0f);
            v->v.ob[1] = (s16)CLAMP(q[c].y * kRes, -32000.0f, 32000.0f);
            v->v.ob[2] = (s16)CLAMP(q[c].z * kRes, -32000.0f, 32000.0f);
            v->v.flag = 0;
            if (tex) {
                v->v.tc[0] = (s16)(t.cornerUV[(fi * 3 + c) * 2 + 0] * t.atlas * 32.0f);
                v->v.tc[1] = (s16)(t.cornerUV[(fi * 3 + c) * 2 + 1] * t.atlas * 32.0f);
                u8 g = (u8)CLAMP(shade * 255.0f, 0.0f, 255.0f);
                v->v.cn[0] = v->v.cn[1] = v->v.cn[2] = g;
            } else {
                v->v.tc[0] = v->v.tc[1] = 0;
                for (s32 ch = 0; ch < 3; ch++) {
                    v->v.cn[ch] = (u8)CLAMP(t.faceRGB[fi * 3 + ch] * shade, 0.0f, 255.0f);
                }
            }
            v->v.cn[3] = 255;
        }
    }

    OPEN_DISPS(gfxCtx);
    Matrix_Push();
    Matrix_Translate(base.x, base.y, base.z, MTXMODE_NEW);
    Matrix_Scale(1.0f / kRes, 1.0f / kRes, 1.0f / kRes, MTXMODE_APPLY);
    gSPMatrix(POLY_OPA_DISP++, MATRIX_NEWMTX(gfxCtx), G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
    Matrix_Pop();

    gDPPipeSync(POLY_OPA_DISP++);
    gDPSetCycleType(POLY_OPA_DISP++, G_CYC_1CYCLE);
    gDPSetRenderMode(POLY_OPA_DISP++, G_RM_AA_ZB_OPA_SURF, G_RM_AA_ZB_OPA_SURF2);
    gSPClearGeometryMode(POLY_OPA_DISP++,
                         G_TEXTURE_GEN | G_TEXTURE_GEN_LINEAR | G_CULL_BOTH | G_LIGHTING | G_FOG);
    gSPSetGeometryMode(POLY_OPA_DISP++, G_ZBUFFER | G_SHADE | G_SHADING_SMOOTH);

    for (s32 pass = 0; pass < 2; pass++) {
        gDPPipeSync(POLY_OPA_DISP++);
        if (pass == 0) {
            gDPSetCombineMode(POLY_OPA_DISP++, G_CC_SHADE, G_CC_SHADE);
            gSPTexture(POLY_OPA_DISP++, 0xFFFF, 0xFFFF, 0, G_TX_RENDERTILE, G_OFF);
        } else {
            // (his face: the atlas of his model's face, lit the same)
            gDPSetCombineLERP(POLY_OPA_DISP++, TEXEL0, 0, SHADE, 0, 0, 0, 0, 1, TEXEL0, 0, SHADE, 0, 0, 0, 0, 1);
            gSPTexture(POLY_OPA_DISP++, 0xFFFF, 0xFFFF, 0, G_TX_RENDERTILE, G_ON);
            gDPLoadTextureTile(POLY_OPA_DISP++, t.atlasRGBA32, G_IM_FMT_RGBA, G_IM_SIZ_32b, t.atlas, t.atlas, 0, 0,
                               t.atlas - 1, t.atlas - 1, 0, G_TX_CLAMP | G_TX_NOMIRROR, G_TX_CLAMP | G_TX_NOMIRROR,
                               7, 7, G_TX_NOLOD, G_TX_NOLOD);
        }
        // (ten faces a batch: their thirty corners loaded, then drawn)
        s32 batch[10];
        s32 nb = 0;
        auto Flush = [&]() {
            if (nb == 0) {
                return;
            }
            Vtx* bv = (Vtx*)Graph_Alloc(gfxCtx, sizeof(Vtx) * nb * 3);
            for (s32 i = 0; i < nb; i++) {
                for (s32 c = 0; c < 3; c++) {
                    bv[i * 3 + c] = vtx[batch[i] * 3 + c];
                }
            }
            gSPVertex(POLY_OPA_DISP++, (uintptr_t)bv, nb * 3, 0);
            s32 i = 0;
            for (; i + 1 < nb; i += 2) {
                gSP2Triangles(POLY_OPA_DISP++, i * 3, i * 3 + 1, i * 3 + 2, 0, i * 3 + 3, i * 3 + 4, i * 3 + 5, 0);
            }
            if (i < nb) {
                gSP1Triangle(POLY_OPA_DISP++, i * 3, i * 3 + 1, i * 3 + 2, 0);
            }
            nb = 0;
        };
        for (s32 fi = 0; fi < t.faces; fi++) {
            if ((t.faceTextured[fi] != 0) != (pass == 1)) {
                continue;
            }
            batch[nb++] = fi;
            if (nb == 10) {
                Flush();
            }
        }
        Flush();
    }
    // (his props, lit the same)
    if (!sProps.empty()) {
        s32 np = (s32)sProps.size();
        Vtx* pv = (Vtx*)Graph_Alloc(gfxCtx, sizeof(Vtx) * np * 3);
        for (s32 i = 0; i < np; i++) {
            const Prop& pr = sProps[i];
            Vec3f q[3];
            for (s32 c = 0; c < 3; c++) {
                q[c] = { (pr.p[c].x - base.x) * k, (pr.p[c].y + sGround - base.y) * k, (pr.p[c].z - base.z) * k };
            }
            Vec3f nn = VCross(VSub(q[1], q[0]), VSub(q[2], q[0]));
            f32 nl = sqrtf(SQ(nn.x) + SQ(nn.y) + SQ(nn.z)) + 1e-9f;
            f32 shade = (0.55f + 0.45f * fabsf((nn.x * L.x + nn.y * L.y + nn.z * L.z) / nl)) * bright;
            for (s32 c = 0; c < 3; c++) {
                Vtx* v = &pv[i * 3 + c];
                v->v.ob[0] = (s16)CLAMP(q[c].x * kRes, -32000.0f, 32000.0f);
                v->v.ob[1] = (s16)CLAMP(q[c].y * kRes, -32000.0f, 32000.0f);
                v->v.ob[2] = (s16)CLAMP(q[c].z * kRes, -32000.0f, 32000.0f);
                v->v.flag = 0;
                v->v.tc[0] = v->v.tc[1] = 0;
                for (s32 ch = 0; ch < 3; ch++) {
                    v->v.cn[ch] = (u8)CLAMP(pr.rgb[ch] * shade, 0.0f, 255.0f);
                }
                v->v.cn[3] = 255;
            }
        }
        gDPPipeSync(POLY_OPA_DISP++);
        gDPSetCombineMode(POLY_OPA_DISP++, G_CC_SHADE, G_CC_SHADE);
        gSPTexture(POLY_OPA_DISP++, 0xFFFF, 0xFFFF, 0, G_TX_RENDERTILE, G_OFF);
        for (s32 start = 0; start < np; start += 10) {
            s32 cnt = MIN(np - start, 10);
            gSPVertex(POLY_OPA_DISP++, (uintptr_t)&pv[start * 3], cnt * 3, 0);
            s32 i = 0;
            for (; i + 1 < cnt; i += 2) {
                gSP2Triangles(POLY_OPA_DISP++, i * 3, i * 3 + 1, i * 3 + 2, 0, i * 3 + 3, i * 3 + 4, i * 3 + 5, 0);
            }
            if (i < cnt) {
                gSP1Triangle(POLY_OPA_DISP++, i * 3, i * 3 + 1, i * 3 + 2, 0);
            }
        }
    }
    gDPPipeSync(POLY_OPA_DISP++);
    gSPTexture(POLY_OPA_DISP++, 0xFFFF, 0xFFFF, 0, G_TX_RENDERTILE, G_OFF);
    gSPSetGeometryMode(POLY_OPA_DISP++, G_LIGHTING | G_CULL_BACK);
    CLOSE_DISPS(gfxCtx);
}

extern "C" s32 ZweiRig_GetMuzzle(s32 hand, Vec3f* out) {
    if (!sMuzzleValid || (hand < 0) || (hand > 1)) {
        return false;
    }
    *out = sMuzzle[hand];
    return true;
}
extern "C" s32 ZweiRig_GetCigaretteTip(Vec3f* out) {
    if (!sCigValid) {
        return false;
    }
    *out = sCigTip;
    return true;
}

// A new scene: the cloth hangs afresh
extern "C" void ZweiRig_Reset(void) {
    sClothOn = false;
    sMuzzleValid = false;
    sCigValid = false;
    sGround = 0.0f;
}
