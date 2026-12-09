// Copyright (c) 2026 Grimsfrost. All rights reserved. No copying, editing or additions, by people or AI tools, without the author's written consent. See AI-POLICY.md.
// oot-z, Zwei's look: a low-poly, flat-shaded N64 body (after the author's N64 turnaround of him), built each frame
// on Link's own bones. Link's limbs are hidden; where each of his limbs is this frame (and how it's turned) places
// Zwei's parts, so every animation of Link's moves him without a rig of his own:
//   - the long coat, hanging from his shoulders, open at the front, a dark red lining; its hem trailing as he runs
//   - the draped shoulders of it, like a short cape over the coat
//   - a dark vest over a pale shirt, a dark tie, a belt and buckle; dark trousers, dark shoes
//   - dark sleeves rolled to the elbow (pale cuffs), bare forearms (a tattoo on the right), fingerless gloves
//   - messy black hair, a short beard, brows; the cigarette in his mouth (its tip is where the smoke comes from)
//   - his two pistols: in his hands while he's shooting, at his hips under the coat when not
// Sizes are fractions of Link's own (his shoulders, his trunk), so it fits any of Link's poses; the whole is scaled
// up about his feet (zwei.scale) to stand near Ganondorf's height. Colours and sizes are tunable (zwei.model.*).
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

// ---- The mesh, built up a frame at a time ----

enum Col : u8 {
    C_COAT,
    C_LINING,
    C_VEST,
    C_SHIRT,
    C_TIE,
    C_TROUSERS,
    C_SHOES,
    C_SKIN,
    C_TATTOO,
    C_GLOVE,
    C_HAIR,
    C_BEARD,
    C_CUFF,
    C_BELT,
    C_METAL,
    C_CIG,
    C_EMBER,
    C_GUN,
    C_COUNT
};

struct ColDef {
    const char* key;
    u8 rgb[3];
};
const ColDef sColDefs[C_COUNT] = {
    { "zwei.model.coat", { 58, 55, 62 } },    { "zwei.model.lining", { 92, 20, 26 } },
    { "zwei.model.vest", { 44, 43, 48 } },    { "zwei.model.shirt", { 196, 194, 200 } },
    { "zwei.model.tie", { 34, 33, 38 } },     { "zwei.model.trousers", { 42, 41, 46 } },
    { "zwei.model.shoes", { 32, 26, 23 } },   { "zwei.model.skin", { 206, 160, 124 } },
    { "zwei.model.tattoo", { 120, 92, 78 } }, { "zwei.model.gloves", { 30, 29, 31 } },
    { "zwei.model.hair", { 26, 23, 24 } },    { "zwei.model.beard", { 72, 56, 46 } },
    { "zwei.model.cuffs", { 188, 186, 192 } }, { "zwei.model.belt", { 30, 27, 25 } },
    { "zwei.model.buckle", { 175, 175, 182 } }, { "zwei.model.cigarette", { 235, 232, 225 } },
    { "zwei.model.ember", { 255, 110, 30 } }, { "zwei.model.guns", { 40, 40, 44 } },
};

struct ZTri {
    Vec3f p[3];
    Vec3f n;
};
std::vector<ZTri> sTris[C_COUNT];

// A face, its normal turned away from "inside" (the middle of the part it's on): every face is lit the right way
// whichever way round it was given
void Face(Col c, Vec3f a, Vec3f b, Vec3f d, Vec3f inside) {
    Vec3f n = Norm(Cross(Sub(b, a), Sub(d, a)), { 0.0f, 1.0f, 0.0f });
    Vec3f mid = Mul(Add(Add(a, b), d), 1.0f / 3.0f);
    if (Dot(n, Sub(mid, inside)) < 0.0f) {
        n = Mul(n, -1.0f);
    }
    sTris[c].push_back({ { a, b, d }, n });
}

void Quad(Col c, Vec3f a, Vec3f b, Vec3f d, Vec3f e, Vec3f inside) {
    Face(c, a, b, d, inside);
    Face(c, a, d, e, inside);
}

// A ring of a lathed part: where its middle is, how wide (across, side to side) and deep (front to back), and how
// far its middle sits forward
struct Ring {
    Vec3f at;
    f32 w;
    f32 d;
    f32 fwd = 0.0f;
    f32 gap = 0.0f; // (an opening at the front, this many degrees each side: the open coat)
};

// A lathed part: rings along it, each turned the same (front, right), joined round with n sides. Open at the front
// where the rings have a gap; capped at the ends if asked
void Lathe(Col c, const Ring* rings, s32 count, Vec3f front, Vec3f right, s32 n, bool capStart, bool capEnd) {
    std::vector<Vec3f> pts((size_t)count * (size_t)(n + 1));
    bool open = false;
    for (s32 r = 0; r < count; r++) {
        open = open || (rings[r].gap > 0.0f);
    }
    for (s32 r = 0; r < count; r++) {
        const Ring& g = rings[r];
        f32 gap = g.gap * (f32)M_PI / 180.0f;
        for (s32 i = 0; i <= n; i++) {
            // (round from the front; an open part runs from one side of the gap round the back to the other)
            f32 a = open ? (gap + (2.0f * (f32)M_PI - 2.0f * gap) * (f32)i / (f32)n) : (2.0f * (f32)M_PI * (f32)i / n);
            Vec3f p = Add(g.at, Add(Mul(front, cosf(a) * g.d * 0.5f + g.fwd), Mul(right, sinf(a) * g.w * 0.5f)));
            pts[(size_t)r * (n + 1) + i] = p;
        }
    }
    for (s32 r = 0; r + 1 < count; r++) {
        Vec3f inside = Mul(Add(rings[r].at, rings[r + 1].at), 0.5f);
        for (s32 i = 0; i < n; i++) {
            Vec3f a = pts[(size_t)r * (n + 1) + i], b = pts[(size_t)r * (n + 1) + i + 1];
            Vec3f d = pts[(size_t)(r + 1) * (n + 1) + i + 1], e = pts[(size_t)(r + 1) * (n + 1) + i];
            Quad(c, a, b, d, e, inside);
        }
    }
    for (s32 end = 0; end < 2; end++) {
        if (!(end == 0 ? capStart : capEnd) || open) {
            continue;
        }
        s32 r = (end == 0) ? 0 : count - 1;
        Vec3f mid = Add(rings[r].at, Mul(front, rings[r].fwd));
        Vec3f inside = (count > 1) ? rings[(end == 0) ? 1 : count - 2].at : Sub(mid, front);
        for (s32 i = 0; i < n; i++) {
            Face(c, mid, pts[(size_t)r * (n + 1) + i], pts[(size_t)r * (n + 1) + i + 1], inside);
        }
    }
}

// A limb: from a to b, as wide and deep at each end as given, its front turned toward "front"
void Tube(Col c, Vec3f a, Vec3f b, Vec3f frontHint, f32 wA, f32 dA, f32 wB, f32 dB, s32 n = 6, bool caps = true) {
    Vec3f up = Norm(Sub(b, a));
    Vec3f front = Ortho(frontHint, up, { 0.0f, 0.0f, 1.0f });
    Vec3f right = Cross(up, front);
    Ring rings[2] = { { a, wA, dA }, { b, wB, dB } };
    Lathe(c, rings, 2, front, right, n, caps, caps);
}

// ---- Zwei, put together ----

f32 MT(const char* key, f32 def) {
    return GdfTune(key, def);
}

Vec3f sCigTip = { 0.0f, 0.0f, 0.0f };
bool sCigTipValid = false;

void BuildZwei(PlayState* play, Player* p) {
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

    // his trunk: up it, its front, its size
    Vec3f tu = Norm(Sub(head, waist), worldUp);
    f32 T = MAX(Len(Sub(head, waist)), 1.0f);
    Vec3f tf = Ortho(AxisToward(L[PLAYER_LIMB_UPPER], F), tu, F);
    Vec3f tr = Cross(tu, tf);
    Vec3f shMid = Mul(Add(lSh, rSh), 0.5f);
    f32 S = MAX(Len(Sub(lSh, rSh)), T * 0.4f) * MT("zwei.model.shoulders", 1.0f);
    f32 legLen = Len(Sub(rHip, rKn)) + Len(Sub(rKn, rAn));
    const s32 N = 8;

    // trunk: the vest, the shirt showing at the neck, the tie, the belt
    {
        Ring rings[] = {
            { Add(waist, Mul(tu, -0.12f * T)), 0.78f * S, 0.48f * S },
            { Add(waist, Mul(tu, 0.35f * T)), 0.80f * S, 0.50f * S },
            { Add(shMid, Mul(tu, -0.18f * T)), 1.00f * S, 0.58f * S },
            { Add(shMid, Mul(tu, 0.02f * T)), 0.86f * S, 0.48f * S },
            { Add(shMid, Mul(tu, 0.10f * T)), 0.36f * S, 0.30f * S },
        };
        Lathe(C_VEST, rings, 5, tf, tr, N, true, true);
        // the shirt: a pale V from the collar down the chest
        Vec3f top = Add(shMid, Add(Mul(tu, 0.08f * T), Mul(tf, 0.27f * S)));
        Vec3f lTop = Add(top, Mul(tr, -0.17f * S)), rTop = Add(top, Mul(tr, 0.17f * S));
        Vec3f vTip = Add(Add(waist, Mul(tu, 0.62f * T)), Mul(tf, 0.30f * S));
        Vec3f inside = Add(shMid, Mul(tu, -0.3f * T));
        Face(C_SHIRT, lTop, rTop, vTip, inside);
        // (the collar's points)
        Face(C_SHIRT, lTop, Add(lTop, Add(Mul(tu, -0.10f * T), Mul(tr, -0.08f * S))), Add(top, Mul(tu, -0.06f * T)),
             inside);
        Face(C_SHIRT, rTop, Add(rTop, Add(Mul(tu, -0.10f * T), Mul(tr, 0.08f * S))), Add(top, Mul(tu, -0.06f * T)),
             inside);
        // the tie: a knot, then down the shirt
        Vec3f k0 = Add(top, Add(Mul(tu, -0.04f * T), Mul(tf, 0.012f * S)));
        Vec3f k1 = Add(Add(waist, Mul(tu, 0.55f * T)), Mul(tf, 0.32f * S));
        Quad(C_TIE, Add(k0, Mul(tr, -0.045f * S)), Add(k0, Mul(tr, 0.045f * S)), Add(k1, Mul(tr, 0.06f * S)),
             Add(k1, Mul(tr, -0.06f * S)), inside);
        Face(C_TIE, Add(k1, Mul(tr, -0.06f * S)), Add(k1, Mul(tr, 0.06f * S)),
             Add(k1, Add(Mul(tu, -0.07f * T), Mul(tf, 0.01f * S))), inside);
        // the belt, its buckle
        Ring belt[] = { { Add(waist, Mul(tu, 0.02f * T)), 0.82f * S, 0.52f * S },
                        { Add(waist, Mul(tu, 0.12f * T)), 0.83f * S, 0.53f * S } };
        Lathe(C_BELT, belt, 2, tf, tr, N, false, false);
        Vec3f bk = Add(Add(waist, Mul(tu, 0.07f * T)), Mul(tf, 0.27f * S));
        Quad(C_METAL, Add(bk, Add(Mul(tr, -0.06f * S), Mul(tu, -0.04f * T))),
             Add(bk, Add(Mul(tr, 0.06f * S), Mul(tu, -0.04f * T))), Add(bk, Add(Mul(tr, 0.06f * S), Mul(tu, 0.04f * T))),
             Add(bk, Add(Mul(tr, -0.06f * S), Mul(tu, 0.04f * T))), waist);
    }

    // legs: trousers, shoes
    {
        f32 thighW = MT("zwei.model.thigh", 0.30f) * S;
        Vec3f hips[2] = { lHip, rHip }, knees[2] = { lKn, rKn }, ankles[2] = { lAn, rAn };
        s32 feet[2] = { PLAYER_LIMB_L_FOOT, PLAYER_LIMB_R_FOOT };
        for (s32 s = 0; s < 2; s++) {
            Tube(C_TROUSERS, hips[s], knees[s], tf, thighW, thighW * 1.05f, thighW * 0.78f, thighW * 0.82f, 6);
            Tube(C_TROUSERS, knees[s], ankles[s], tf, thighW * 0.76f, thighW * 0.8f, thighW * 0.7f, thighW * 0.72f,
                 6);
            // the shoe: along the foot, flat to the ground
            Vec3f footUp = Norm(Sub(knees[s], ankles[s]), worldUp);
            Vec3f footFwd = Ortho(AxisToward(L[feet[s]], F), footUp, F);
            Vec3f heel = Add(ankles[s], Add(Mul(footUp, -0.08f * legLen), Mul(footFwd, -0.05f * legLen)));
            Vec3f toe = Add(heel, Mul(footFwd, MT("zwei.model.foot", 0.30f) * legLen));
            Tube(C_SHOES, heel, toe, footUp, thighW * 0.85f, thighW * 0.55f, thighW * 0.7f, thighW * 0.35f, 4);
        }
    }

    // arms: dark sleeves rolled to the elbow, pale cuffs, bare forearms (the right one tattooed), gloves
    {
        Vec3f sh[2] = { lSh, rSh }, el[2] = { lEl, rEl }, wr[2] = { lWr, rWr };
        f32 armW = MT("zwei.model.arm", 0.22f) * S;
        for (s32 s = 0; s < 2; s++) {
            Vec3f upper = Norm(Sub(el[s], sh[s]));
            Vec3f fore = Norm(Sub(wr[s], el[s]), upper);
            Tube(C_VEST, Sub(sh[s], Mul(upper, 0.05f * S)), el[s], tf, armW * 1.1f, armW * 1.1f, armW, armW, 6);
            Vec3f cuffEnd = Add(el[s], Mul(fore, 0.10f * S));
            Tube(C_CUFF, Sub(el[s], Mul(upper, 0.06f * S)), cuffEnd, tf, armW * 1.25f, armW * 1.25f, armW * 1.2f,
                 armW * 1.2f, 6, false);
            Tube((s == 1) ? C_TATTOO : C_SKIN, cuffEnd, wr[s], tf, armW * 0.9f, armW * 0.85f, armW * 0.7f,
                 armW * 0.65f, 6);
            // a fist, in the glove
            Vec3f knuckle = Add(wr[s], Mul(fore, MT("zwei.model.hand", 0.30f) * S));
            Tube(C_GLOVE, Sub(wr[s], Mul(fore, 0.04f * S)), knuckle, tf, armW * 0.95f, armW * 0.8f, armW * 0.95f,
                 armW * 0.75f, 5);
        }
    }

    // the coat: hanging from his shoulders, open at the front, the lining inside; its hem left behind as he moves
    {
        Vec3f down = { 0.0f, -1.0f, 0.0f };
        f32 len = MT("zwei.model.coat_length", 0.80f) * legLen;
        Vec3f trail = Mul(p->actor.velocity, -MT("zwei.model.coat_trail", 1.4f));
        trail.y = 0.0f;
        if (Len(trail) > 0.35f * legLen) {
            trail = Mul(Norm(trail), 0.35f * legLen);
        }
        Vec3f coatF = Ortho(tf, worldUp, F);
        Vec3f coatR = Cross(worldUp, coatF);
        f32 g = MT("zwei.model.coat_gap", 26.0f);
        Vec3f hipLevel = Add(waist, Mul(tu, 0.05f * T));
        Ring outer[] = {
            { Add(shMid, Mul(tu, 0.10f * T)), 0.70f * S, 0.52f * S, 0.0f, 50.0f },  // the collar, standing up
            { Add(shMid, Mul(tu, -0.02f * T)), 1.10f * S, 0.64f * S, 0.0f, 34.0f }, // the shoulders
            { Add(waist, Mul(tu, 0.45f * T)), 1.02f * S, 0.62f * S, 0.0f, g },
            { hipLevel, 1.00f * S, 0.62f * S, 0.0f, g },
            { Add(Add(hipLevel, Mul(down, len * 0.5f)), Mul(trail, 0.4f)), 1.18f * S, 0.78f * S, 0.0f, g + 2.0f },
            { Add(Add(hipLevel, Mul(down, len)), trail), 1.40f * S, 0.95f * S, 0.0f, g + 4.0f },
        };
        // (the top two follow his trunk; below the waist it hangs straight down)
        Lathe(C_COAT, outer, 2, tf, tr, 10, false, false);
        Ring upperBody[] = { outer[1], outer[2], outer[3] };
        Lathe(C_COAT, upperBody, 3, tf, tr, 10, false, false);
        Ring skirt[] = { outer[3], outer[4], outer[5] };
        Lathe(C_COAT, skirt, 3, coatF, coatR, 10, false, false);
        // the lining: a shade inside, seen through the opening and under the hem
        Ring lining[3] = { skirt[0], skirt[1], skirt[2] };
        for (Ring& r : lining) {
            r.w *= 0.96f;
            r.d *= 0.94f;
            r.gap -= 2.0f;
        }
        Lathe(C_LINING, lining, 3, coatF, coatR, 10, false, false);
        Ring liningTop[] = { upperBody[0], upperBody[1], upperBody[2] };
        for (Ring& r : liningTop) {
            r.w *= 0.96f;
            r.d *= 0.94f;
            r.gap -= 2.0f;
        }
        Lathe(C_LINING, liningTop, 3, tf, tr, 10, false, false);
        // the draped shoulders, like a short cape over the coat
        if (MT("zwei.model.mantle", 1.0f) != 0.0f) {
            Ring mantle[] = {
                { Add(shMid, Mul(tu, 0.06f * T)), 0.80f * S, 0.56f * S, 0.0f, 40.0f },
                { Add(shMid, Mul(tu, -0.04f * T)), 1.42f * S, 0.80f * S, 0.0f, 32.0f },
                { Add(Add(shMid, Mul(tu, -0.42f * T)), Mul(trail, 0.15f)), 1.55f * S, 0.92f * S, 0.0f, 30.0f },
            };
            Lathe(C_COAT, mantle, 3, tf, tr, 10, false, false);
        }
    }

    // the head: neck, face, hair, beard, brows, the cigarette
    {
        const Limb& hl = L[PLAYER_LIMB_HEAD];
        Vec3f hu = AxisToward(hl, tu);
        Vec3f hf = Ortho(AxisToward(hl, tf), hu, tf);
        Vec3f hr = Cross(hu, hf);
        f32 H = MT("zwei.model.head", 0.44f) * T;
        Vec3f base = Add(head, Mul(hu, MT("zwei.model.head_lift", 0.02f) * T));
        auto At = [&](f32 up, f32 fwd, f32 side) { return Add(base, Add(Mul(hu, up * H), Add(Mul(hf, fwd * H), Mul(hr, side * H)))); };

        Tube(C_SKIN, Add(shMid, Mul(tu, 0.02f * T)), At(0.15f, 0.0f, 0.0f), hf, 0.30f * H, 0.30f * H, 0.28f * H,
             0.28f * H, 5, false);
        Ring face[] = {
            { At(0.05f, 0.12f, 0.0f), 0.32f * H, 0.34f * H },  // chin
            { At(0.22f, 0.05f, 0.0f), 0.56f * H, 0.66f * H },  // jaw
            { At(0.52f, 0.0f, 0.0f), 0.64f * H, 0.78f * H },   // cheekbones
            { At(0.78f, 0.0f, 0.0f), 0.62f * H, 0.78f * H },   // brow
            { At(0.98f, -0.04f, 0.0f), 0.40f * H, 0.52f * H }, // crown
        };
        Lathe(C_SKIN, face, 5, hf, hr, 8, true, true);
        // the beard: round the chin and jaw, at the front
        Ring beard[] = {
            { At(0.03f, 0.14f, 0.0f), 0.36f * H, 0.40f * H, 0.0f, 0.0f },
            { At(0.24f, 0.07f, 0.0f), 0.60f * H, 0.70f * H, 0.0f, 0.0f },
        };
        {
            // (only its front half: a lathe round the face's front, from cheek to cheek)
            const s32 n = 6;
            {
                for (s32 i = 0; i < n; i++) {
                    f32 a0 = (-0.5f + (f32)i / n) * (f32)M_PI * 0.95f, a1 = (-0.5f + (f32)(i + 1) / n) * (f32)M_PI * 0.95f;
                    auto P = [&](const Ring& g, f32 a) {
                        return Add(g.at, Add(Mul(hf, cosf(a) * g.d * 0.5f), Mul(hr, sinf(a) * g.w * 0.5f)));
                    };
                    Quad(C_BEARD, P(beard[0], a0), P(beard[0], a1), P(beard[1], a1), P(beard[1], a0), base);
                }
            }
        }
        // brows: two dark dashes, a little frown
        for (s32 s = -1; s <= 1; s += 2) {
            Vec3f in = At(0.72f, 0.40f, 0.06f * s), out = At(0.75f, 0.36f, 0.24f * s);
            Vec3f inLow = At(0.68f, 0.40f, 0.06f * s), outLow = At(0.72f, 0.36f, 0.24f * s);
            Quad(C_HAIR, in, out, outLow, inLow, base);
        }
        // the hair: a messy cap over the top and back, longer at the back, spikes out of it
        Ring hair[] = {
            { At(0.45f, -0.08f, 0.0f), 0.70f * H, 0.82f * H, 0.0f, 70.0f },
            { At(0.80f, -0.02f, 0.0f), 0.72f * H, 0.86f * H, 0.0f, 55.0f },
            { At(1.06f, 0.0f, 0.0f), 0.52f * H, 0.66f * H, 0.0f, 20.0f },
        };
        Lathe(C_HAIR, hair, 3, hf, hr, 9, false, false);
        Vec3f crown = At(1.12f, 0.0f, 0.0f);
        Face(C_HAIR, hair[2].at, crown, At(1.0f, 0.34f, 0.0f), base);
        const f32 kSpikes[][4] = {
            // up, forward, side, then how far it sticks out (a fraction of the head)
            { 0.95f, 0.30f, -0.20f, 0.28f }, { 0.98f, 0.30f, 0.18f, 0.26f }, { 1.05f, 0.10f, -0.30f, 0.26f },
            { 1.05f, 0.10f, 0.30f, 0.26f },  { 1.08f, -0.15f, 0.0f, 0.30f }, { 0.85f, -0.38f, -0.25f, 0.28f },
            { 0.85f, -0.38f, 0.25f, 0.28f }, { 0.60f, -0.42f, 0.0f, 0.30f }, { 0.70f, -0.20f, -0.40f, 0.22f },
            { 0.70f, -0.20f, 0.40f, 0.22f },
        };
        for (const auto& k : kSpikes) {
            Vec3f root = At(k[0], k[1], k[2]);
            Vec3f outDir = Norm(Sub(root, At(0.55f, 0.0f, 0.0f)));
            Vec3f tip = Add(root, Add(Mul(outDir, k[3] * H), Mul(hu, -0.06f * H)));
            Vec3f side = Norm(Cross(outDir, hu), hr);
            Face(C_HAIR, Add(root, Mul(side, 0.12f * H)), Sub(root, Mul(side, 0.12f * H)), tip, base);
            Face(C_HAIR, Add(root, Mul(hu, 0.10f * H)), Sub(root, Mul(hu, 0.06f * H)), tip, base);
        }
        // the cigarette: at the corner of his mouth, tipped down a little
        if (MT("zwei.cigarette", 1.0f) != 0.0f) {
            Vec3f m = At(0.27f, 0.34f, MT("zwei.model.cig_side", 0.10f));
            Vec3f dir = Norm(Add(Mul(hf, 0.95f), Mul(hu, -0.30f)));
            Vec3f end = Add(m, Mul(dir, MT("zwei.model.cig_length", 0.26f) * H));
            f32 cw = 0.05f * H;
            Tube(C_CIG, m, end, hu, cw, cw, cw, cw, 4);
            Vec3f tip = Add(end, Mul(dir, 0.035f * H));
            Tube(C_EMBER, end, tip, hu, cw * 1.05f, cw * 1.05f, cw * 0.9f, cw * 0.9f, 4);
            sCigTip = tip;
            sCigTipValid = true;
        }
    }

    // the pistols: in his hands while he shoots, at his hips under the coat when not
    {
        f32 gl = MT("zwei.model.gun_length", 0.42f) * S;
        f32 gw = 0.07f * S, gh = 0.13f * S;
        Vec3f wr[2] = { lWr, rWr }, el[2] = { lEl, rEl }, hips[2] = { lHip, rHip };
        for (s32 s = 0; s < 2; s++) {
            Vec3f grip, barrelDir, up;
            if (Zwei_GunsOut()) {
                Vec3f fore = Norm(Sub(wr[s], el[s]), F);
                grip = Add(wr[s], Mul(fore, 0.16f * S));
                barrelDir = F;
                up = Ortho(worldUp, barrelDir, worldUp);
            } else {
                Vec3f side = Norm(Sub(hips[s], waist), tr);
                grip = Add(Add(hips[s], Mul(side, 0.25f * S)), Mul(tu, -0.05f * T));
                barrelDir = Mul(worldUp, -1.0f);
                up = Ortho(F, barrelDir, F);
            }
            // the slide and barrel, ahead of the grip; the grip down into the fist
            Vec3f back = Add(grip, Add(Mul(barrelDir, -0.08f * S), Mul(up, 0.06f * S)));
            Vec3f muzzle = Add(back, Mul(barrelDir, gl));
            Tube(C_GUN, back, muzzle, up, gw, gh, gw, gh * 0.85f, 4);
            Tube(C_GUN, Add(grip, Mul(up, 0.04f * S)), Add(Add(grip, Mul(up, -0.20f * S)), Mul(barrelDir, -0.06f * S)),
                 barrelDir, gw, gh * 0.9f, gw, gh * 0.9f, 4);
        }
    }
}

} // namespace

// ---- Drawing it ----
// (outside the unnamed namespace: the draw macros declare the frame interpolation's helpers where they're used)

static void DrawZwei(PlayState* play, Player* p) {
    GraphicsContext* gfxCtx = play->state.gfxCtx;
    Vec3f o = p->actor.world.pos;
    f32 scale = MT("zwei.scale", 1.15f);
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

    for (s32 c = 0; c < C_COUNT; c++) {
        auto& tris = sTris[c];
        if (tris.empty()) {
            continue;
        }
        u8 rgb[3];
        for (s32 k = 0; k < 3; k++) {
            rgb[k] = (u8)CLAMP((s32)GdfTuneAt(sColDefs[c].key, k, (f32)sColDefs[c].rgb[k]), 0, 255);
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
    return Zwei_Active() && (gPlayState != nullptr) && (p == GET_PLAYER(gPlayState)) &&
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
    BuildZwei(play, player);
    DrawZwei(play, player);
}

// The cigarette's tip, as drawn this frame (scaled as he is): where the smoke curls from
extern "C" s32 Zwei_GetCigaretteTip(Vec3f* out) {
    if (!sCigTipValid || (gPlayState == nullptr)) {
        return false;
    }
    Player* p = GET_PLAYER(gPlayState);
    f32 scale = GdfTune("zwei.scale", 1.15f);
    Vec3f o = p->actor.world.pos;
    *out = Add(o, Mul(Sub(sCigTip, o), scale));
    return true;
}
