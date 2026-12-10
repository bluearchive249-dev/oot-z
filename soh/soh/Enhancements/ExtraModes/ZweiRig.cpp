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

namespace {

const ZweiRig::Tables& T() {
    return ZweiRig::GetTables();
}

u32 sClothFrame = 0;
bool sClothOn = false;
Vec3f sLastRing = { 0, 0, 0 };
f32 sGround = 0.0f; // (how far he's lifted to stand on the floor: his legs aren't Ganondorf's length)
std::vector<float> sOut;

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
    sOut.resize((size_t)t.faces * 9);
    float(*p)[3] = (float(*)[3])sOut.data();
    ZweiRig::Deform(M, yaw, p);
    s32 n = t.faces * 3;
    f32 lowest = 1.0e9f;
    for (s32 i = 0; i < n; i++) {
        lowest = MIN(lowest, p[i][1]);
    }
    // (on the ground: his soles on the floor; in the air: lifted as he was when he left it)
    if (grounded) {
        sGround = floorY - lowest;
    }
    // (his height at Ganondorf's scale was measured at 0.01: if the mode sizes Ganondorf, the same height still)
    f32 k = GdfTune("zwei.rig.height", 67.0f) / (t.restHeight * MAX(actor->scale.y, 0.0001f) / 0.01f);
    Vec3f base = { actor->world.pos.x, lowest + sGround, actor->world.pos.z };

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
    gDPPipeSync(POLY_OPA_DISP++);
    gSPTexture(POLY_OPA_DISP++, 0xFFFF, 0xFFFF, 0, G_TX_RENDERTILE, G_OFF);
    gSPSetGeometryMode(POLY_OPA_DISP++, G_LIGHTING | G_CULL_BACK);
    CLOSE_DISPS(gfxCtx);
}

// A new scene: the cloth hangs afresh
extern "C" void ZweiRig_Reset(void) {
    sClothOn = false;
    sGround = 0.0f;
}
