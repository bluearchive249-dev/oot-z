// Copyright (c) 2026 Grimsfrost. All rights reserved. No copying, editing or additions, by people or AI tools, without the author's written consent. See AI-POLICY.md.
// oot-z: Zwei's rig (see ZweiRigCore.h). A line-for-line port of the offline version the renders were checked with
// (gdfview: mantle.py, walkmantle.py, armhit.py, cloth.py), in doubles as it was.
#include "ZweiRigCore.h"
#include "ZweiRigData.inc"

#include <algorithm>
#include <math.h>
#include <string.h>
#include <unordered_map>
#include <vector>

namespace ZweiRig {
namespace {

using namespace ZweiRigData;
constexpr double kPi = 3.14159265358979323846;

struct V {
    double x, y, z;
};
inline V operator+(V a, V b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
inline V operator-(V a, V b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
inline V operator*(V a, double s) { return { a.x * s, a.y * s, a.z * s }; }
inline double Dot(V a, V b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V Cross(V a, V b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
inline double Len(V a) { return sqrt(Dot(a, a)); }
inline double Clamp(double v, double lo, double hi) { return v < lo ? lo : (v > hi ? hi : v); }

inline V Xf(const Mat& m, const float* p) {
    return { m.m[0][0] * p[0] + m.m[0][1] * p[1] + m.m[0][2] * p[2] + m.m[0][3],
             m.m[1][0] * p[0] + m.m[1][1] * p[1] + m.m[1][2] * p[2] + m.m[1][3],
             m.m[2][0] * p[0] + m.m[2][1] * p[1] + m.m[2][2] * p[2] + m.m[2][3] };
}
inline V ProbeV(const Mat* limb, int i) {
    return Xf(limb[kProbeLimb[i]], &kProbeLoc[i * 3]);
}
// roty(a) @ v (the offline renders' turn about the vertical: +z towards +x)
inline V RotY(double a, V v) {
    double c = cos(a), s = sin(a);
    return { c * v.x + s * v.z, v.y, -s * v.x + c * v.z };
}

std::vector<V>& SkinNow() {
    static std::vector<V> sk(kCorners);
    return sk;
}

// ---- His legs' girth: thighs and shins scaled out from each bone's own middle (across it, not along it)
double sGirth = 1.0;
bool IsLegLimb(int l) {
    return (l == 19) || (l == 20) || (l == 22) || (l == 23);
}
// (only his body: the coat's own corners stay where the coat is, or they'd tear off his thighs)
bool IsCoatCorner(int c) {
    static std::vector<uint8_t> coat;
    if (coat.empty()) {
        coat.assign(kCorners, 0);
        for (int f = 0; f < kCoatFaces; f++) {
            for (int k = 0; k < 3; k++) {
                coat[kCoatFace[f] * 3 + k] = 1;
            }
        }
    }
    return coat[c] != 0;
}
double LegLen(int l) {
    return kLimbPos[(l + 1) * 3];
}
double Smooth(double e0, double e1, double x) {
    double t = std::min(1.0, std::max(0.0, (x - e0) / (e1 - e0)));
    return t * t * (3 - 2 * t);
}
// (thighs eased in below the hip, so his seat and waist stay put; shins eased out above the shoe)
double GirthAt(int l, double x) {
    double t = x / LegLen(l);
    double f = ((l == 19) || (l == 22)) ? Smooth(0.15, 0.35, t) : 1 - Smooth(0.85, 1.0, t);
    return 1 + (sGirth - 1) * f;
}
// (each bone's middle, across it: his body's corners on the middle half of the bone, averaged)
const float* LegCenter(int l) {
    static float c[25][2];
    static bool ready = false;
    if (!ready) {
        double s[25][3] = {};
        for (int i = 0; i < kCorners * 4; i++) {
            int lb = kInflLimb[i];
            if (!IsLegLimb(lb) || (kInflW[i] <= 0.5f) || IsCoatCorner(i / 4)) {
                continue;
            }
            double x = kInflLoc[i * 3] / LegLen(lb);
            if ((x > 0.3) && (x < 0.8)) {
                s[lb][0] += kInflLoc[i * 3 + 1];
                s[lb][1] += kInflLoc[i * 3 + 2];
                s[lb][2] += 1;
            }
        }
        for (int lb = 0; lb < 25; lb++) {
            c[lb][0] = (float)(s[lb][2] > 0 ? s[lb][0] / s[lb][2] : 0);
            c[lb][1] = (float)(s[lb][2] > 0 ? s[lb][1] / s[lb][2] : 0);
        }
        ready = true;
    }
    return c[l];
}

// ---- The cloth (EnGanonMant_UpdateStrand as ported for the offline tests: cloth.py)
V sPos[kStrands][kJoints];
V sVel[kStrands][kJoints];
double sPhase = 0.0;

struct Cap {
    V a, b;
    double r;
};

void ClothCaps(const Mat* limb, Cap* out) {
    for (int c = 0; c < kClothCaps; c++) {
        V a = ProbeV(limb, kClothCapProbe[c * 2]);
        V b = kClothCapPoint[c] ? a + V{ 0.001, 0.001, 0.001 } : ProbeV(limb, kClothCapProbe[c * 2 + 1]);
        out[c] = { a, b, kClothCapR[c] };
        // (his thighs and shins, as thick as they're drawn: capsules 8 to 11)
        if ((c >= 8) && (c <= 11)) {
            out[c].r = (kClothCapR[c] - kGap) * sGirth + kGap;
        }
    }
}

void Roots(const Mat* limb, double yaw, V* roots) {
    V c = ProbeV(limb, kProbe_ring);
    V fwd = RotY(yaw, { 0, 0, 1 });
    V right = RotY(yaw, { 1, 0, 0 });
    for (int s = 0; s < kStrands; s++) {
        roots[s] = c + fwd * (cos(kAng[s]) * kRingFwd) + right * (sin(kAng[s]) * kRingSide);
    }
}

// ---- Where on the cloth a coat corner hangs (u across the strands, j down them; past the last joint it carries
//      on along the last joint)
V GridPoint(const V (*G)[kJoints], double u, double j) {
    double last = kJoints - 1.0;
    if (j > last) {
        V e = GridPoint(G, u, last);
        V e1 = GridPoint(G, u, last - 1.0);
        return e + (e - e1) * (j - last);
    }
    u = Clamp(u, 0, kStrands - 1.0001);
    j = Clamp(j, 0, kJoints - 1.0001);
    int a = (int)u, b = (int)j;
    double fu = u - a, fj = j - b;
    return G[a][b] * ((1 - fu) * (1 - fj)) + G[a + 1][b] * (fu * (1 - fj)) + G[a][b + 1] * ((1 - fu) * fj) +
           G[a + 1][b + 1] * (fu * fj);
}

// ---- His arms' hitboxes
struct ArmCap {
    V a, b;
    double r;
};
void ArmCaps(const Mat* limb, bool gap, ArmCap* out) {
    for (int c = 0; c < kArmCaps; c++) {
        V a = ProbeV(limb, kArmCapProbe[c * 2]);
        V b = kArmCapPoint[c] ? a + V{ 0.001, 0.001, 0.001 } : ProbeV(limb, kArmCapProbe[c * 2 + 1]);
        out[c] = { a, b, kArmCapR[c] + (gap ? kGap : 0.0) };
    }
}
inline double SegDist(V p, V a, V b, V* dv) {
    V ab = b - a;
    double t = Clamp(Dot(p - a, ab) / (Dot(ab, ab) + 1e-9), 0, 1);
    *dv = p - (a + ab * t);
    return Len(*dv);
}
void ArmSurface(const ArmCap* caps, std::vector<V>& pts) {
    pts.clear();
    for (int c = 0; c < kArmCaps; c++) {
        V a = caps[c].a, b = caps[c].b;
        double r = caps[c].r;
        V ax = b - a;
        double L = Len(ax);
        if (L < 0.01) {
            const V e[3] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } };
            for (int k = 0; k < 3; k++) {
                pts.push_back(a + e[k] * r);
                pts.push_back(a - e[k] * r);
            }
            continue;
        }
        ax = ax * (1.0 / L);
        V o1 = Cross(ax, { 0, 1, 0 });
        o1 = o1 * (1.0 / (Len(o1) + 1e-9));
        V o2 = Cross(ax, o1);
        for (int i = 0; i < 5; i++) {
            double t = i / 4.0;
            for (int k = 0; k < 8; k++) {
                double ang = 2 * kPi * k / 8.0;
                pts.push_back(a + ax * (L * t) + (o1 * cos(ang) + o2 * sin(ang)) * r);
            }
        }
    }
}

struct Body {
    V a0, up, fwd;
};
Body Torso(const Mat* limb) {
    Body t;
    V a = ProbeV(limb, kProbe_axisA), b = ProbeV(limb, kProbe_axisB);
    t.a0 = a;
    t.up = (b - a) * (1.0 / Len(b - a));
    V f = ProbeV(limb, kProbe_fwdA) - ProbeV(limb, kProbe_fwdB);
    t.fwd = f * (1.0 / Len(f));
    return t;
}

constexpr double kTentWide = 0.06;
constexpr double kHangLo = 0.0; // (upper arm straight out: none)
constexpr double kHangHi = 0.35;
constexpr int kTentRounds = 6;
constexpr double kTentKeep = 0.7;
constexpr double kMaxLift = 0.04;
constexpr int kUncover = 3;

// Dilation over the coat's neighbouring spots (a spot keeps the most of itself or of its neighbours' mean x keep)
void Dilate(std::vector<double>& v, int rounds, double keep) {
    std::vector<double> n(v.size());
    for (int r = 0; r < rounds; r++) {
        for (int g = 0; g < kGroups; g++) {
            int a = kGroupNbOff[g], b = kGroupNbOff[g + 1];
            if (a == b) {
                n[g] = v[g];
                continue;
            }
            double s = 0;
            for (int k = a; k < b; k++) {
                s += v[kGroupNb[k]];
            }
            double m = keep * s / (b - a);
            n[g] = v[g] > m ? v[g] : m;
        }
        v = n;
    }
}

} // namespace

void ClothReset(const Mat* limb, float yaw) {
    (void)yaw;
    for (int s = 0; s < kStrands; s++) {
        for (int j = 0; j < kJoints; j++) {
            sPos[s][j] = Xf(limb[1], &kClothRestTorso[(s * kJoints + j) * 3]);
            sVel[s][j] = { 0, 0, 0 };
        }
    }
}

void ClothStep(const Mat* limb, float yawF, float billow, float phaseStep, float minY) {
    double yaw = yawF;
    V roots[kStrands];
    Cap caps[kClothCaps];
    Roots(limb, yaw, roots);
    ClothCaps(limb, caps);
    sPhase += phaseStep;
    const double backSway = 0.125, sideSway = -0.5, hemFlare = 0.0, backPush = 0.0;
    for (int s = 0; s < kStrands; s++) {
        double base = yaw + kAng[(s / 12) * 12 + 6];
        int sn = s % 12;
        V* pos = sPos[s];
        V* vel = sVel[s];
        pos[0] = roots[s];
        for (int i = 1; i < kJoints; i++) {
            double* vv[3] = { &vel[i].x, &vel[i].y, &vel[i].z };
            for (int k = 0; k < 3; k++) {
                double a = fabs(*vv[k]) - 0.1;
                *vv[k] = (*vv[k] > 0 ? 1 : (*vv[k] < 0 ? -1 : 0)) * (a > 0 ? a : 0);
            }
            V back = RotY(base, { 0, 0, (backPush + sin(sn * 2 * kPi / 2.1) * backSway) * kBack[i] });
            V side = RotY(base, { cos(sn * kPi / 11.0) * sideSway * kSide[i], 0, 0 });
            double down = i / 11.0;
            double across = cos(sn * kPi / 11.0);
            double wave = sin(sPhase - i * 0.55 + sn * 0.35);
            side = side + RotY(base, { -across * (hemFlare * down * down +
                                                  billow * 0.6 * sin(sPhase * 1.3 - i * 0.45) * down),
                                       0, -billow * (0.55 + 0.45 * wave) * down });
            V d = pos[i] + vel[i] - pos[i - 1] + back + side;
            d.y += kGravity;
            double dl = Len(d);
            V v = d * (kJointLen / (dl > 1e-6 ? dl : 1e-6));
            V old = pos[i];
            pos[i] = pos[i - 1] + v;
            for (int c = 0; c < kClothCaps; c++) {
                V ab = caps[c].b - caps[c].a;
                double l2 = Dot(ab, ab);
                double t = (l2 > 1e-4) ? Clamp(Dot(pos[i] - caps[c].a, ab) / l2, 0, 1) : 0.0;
                V dd = pos[i] - (caps[c].a + ab * t);
                double dist = Len(dd);
                if (dist < caps[c].r) {
                    if (dist < 1e-3) {
                        continue;
                    }
                    pos[i] = caps[c].a + ab * t + dd * (caps[c].r / dist);
                }
            }
            if (pos[i].y < minY) {
                pos[i].y = minY;
            }
            V nv = (pos[i] - old) * 0.8;
            vel[i] = { Clamp(nv.x, -5, 5), Clamp(nv.y, -5, 5), Clamp(nv.z, -5, 5) };
        }
    }
}

int ShellFaces() {
    return kShellFaces;
}
int ShellFace(int i) {
    return kShellFace[i];
}
void ShellTri(int i, float out[3][3]) {
    const std::vector<V>& sk = SkinNow();
    for (int k = 0; k < 3; k++) {
        const V& p = sk[kShellFace[i] * 3 + k];
        out[k][0] = (float)p.x, out[k][1] = (float)p.y, out[k][2] = (float)p.z;
    }
}

void SetLegGirth(float g) {
    sGirth = g;
}

const Tables& GetTables() {
    static const Tables t = { kFaces,        kFaceRGB,     kFaceTextured,     kCornerUV,  kAtlas,
                              kAtlasRGBA32,  kLimbPos,     kLimbPosSet,       kOwnJoints, kMean_Walk,
                              kMean_Sprint, kToeDir,   kRestHeight,
                              kZU,           kProbe_cigA,  kProbe_cigB,       kProbe_cigX, kProbe_cigY, kProbe_lWr, kProbe_lTip,
                              kProbe_rWr,    kProbe_rTip,  kProbe_lHolA,      kProbe_lHolB, kProbe_lHolF,
                              kProbe_rHolA,  kProbe_rHolB, kProbe_rHolF };
    return t;
}

void Probe(const Mat* limb, int probe, float out[3]) {
    V p = Xf(limb[kProbeLimb[probe]], &kProbeLoc[probe * 3]);
    out[0] = (float)p.x;
    out[1] = (float)p.y;
    out[2] = (float)p.z;
}

const float* ClothJoints() {
    static float out[kStrands * kJoints * 3];
    for (int s = 0; s < kStrands; s++) {
        for (int j = 0; j < kJoints; j++) {
            float* o = &out[(s * kJoints + j) * 3];
            o[0] = (float)sPos[s][j].x;
            o[1] = (float)sPos[s][j].y;
            o[2] = (float)sPos[s][j].z;
        }
    }
    return out;
}
void SetClothJoints(const float* p) {
    for (int s = 0; s < kStrands; s++) {
        for (int j = 0; j < kJoints; j++) {
            const float* q = &p[(s * kJoints + j) * 3];
            sPos[s][j] = { q[0], q[1], q[2] };
            sVel[s][j] = { 0, 0, 0 };
        }
    }
}

void Deform(const Mat* limb, float yawF, float (*out)[3]) {
    std::vector<V>& sk = SkinNow();
    // ---- His skin: each corner carried by up to four limbs
    for (int c = 0; c < kCorners; c++) {
        V p = { 0, 0, 0 };
        for (int k = 0; k < 4; k++) {
            double w = kInflW[c * 4 + k];
            if (w <= 0) {
                continue;
            }
            int lb = kInflLimb[c * 4 + k];
            const float* loc = &kInflLoc[(c * 4 + k) * 3];
            if (IsLegLimb(lb) && (sGirth != 1.0) && !IsCoatCorner(c)) {
                const float* ctr = LegCenter(lb);
                double gg = GirthAt(lb, loc[0]);
                float g[3] = { loc[0], (float)(ctr[0] + (loc[1] - ctr[0]) * gg),
                               (float)(ctr[1] + (loc[2] - ctr[1]) * gg) };
                p = p + Xf(limb[lb], g) * w;
            } else {
                p = p + Xf(limb[lb], loc) * w;
            }
        }
        sk[c] = p;
    }
    std::vector<V> res(sk);

    // ---- The coat a gap off his body: along its surface's normal there (the faces meeting at a spot, averaged), or
    //      straight out from his middle where the coat's inside and outside meet and their normals cancel
    static std::vector<int> corner(kCoatCorners);
    for (int n = 0; n < kCoatCorners; n++) {
        corner[n] = kCoatFace[n / 3] * 3 + (n % 3);
    }
    {
        struct Acc {
            V s;
            int n;
        };
        std::unordered_map<long long, Acc> acc;
        acc.reserve(1024);
        auto Key = [](V p) {
            long long x = llround(p.x * 10), y = llround(p.y * 10), z = llround(p.z * 10);
            return (x * 73856093LL) ^ (y * 19349663LL) ^ (z * 83492791LL);
        };
        for (int f = 0; f < kCoatFaces; f++) {
            int c0 = kCoatFace[f] * 3;
            V a = sk[c0], b = sk[c0 + 1], c = sk[c0 + 2];
            V nn = Cross(b - a, c - a);
            nn = nn * (1.0 / (Len(nn) + 1e-9));
            for (int k = 0; k < 3; k++) {
                Acc& e = acc[Key(sk[c0 + k])];
                e.s = e.s + nn;
                e.n++;
            }
        }
        V axis = ProbeV(limb, kProbe_gapAxis);
        for (int n = 0; n < kCoatCorners; n++) {
            V p = sk[corner[n]];
            const Acc& e = acc[Key(p)];
            V rad = p - axis;
            rad.y = 0;
            rad = rad * (1.0 / (Len(rad) + 1e-9));
            V nn;
            if (Len(e.s) < 0.5 * e.n) {
                nn = rad;
            } else {
                nn = e.s * (1.0 / Len(e.s));
                if (Dot(nn, rad) < 0) {
                    nn = nn * -1.0;
                }
            }
            res[corner[n]] = p + nn * kGap;
        }
    }

    // ---- The cloth's sway: averaged over neighbouring strands (his coat's panels are wide), then for each corner the
    //      cloth carries, where his chest carries it as it hangs at rest plus how far the cloth there has swung
    static V Gs[kStrands][kJoints];
    {
        V fixRot[kStrands][kJoints];
        for (int s = 0; s < kStrands; s++) {
            for (int j = 0; j < kJoints; j++) {
                const float* f = &kClothSmoothFix[(s * kJoints + j) * 3];
#ifdef ZWEI_RIG_OFFLINE_FIX
                fixRot[s][j] = { f[0], f[1], f[2] }; // (as the offline renders had it: unturned)
#else
                fixRot[s][j] = RotY(yawF, { f[0], f[1], f[2] });
#endif
            }
        }
        for (int s = 0; s < kStrands; s++) {
            int lo = s - 4 < 0 ? 0 : s - 4, hi = s + 4 > kStrands - 1 ? kStrands - 1 : s + 4;
            for (int j = 0; j < kJoints; j++) {
                V m = { 0, 0, 0 };
                for (int k = lo; k <= hi; k++) {
                    m = m + sPos[k][j];
                }
                Gs[s][j] = m * (1.0 / (hi - lo + 1)) + fixRot[s][j];
            }
        }
    }
    for (int n = 0; n < kCoatCorners; n++) {
        double w = kCoatW[n];
        if (w <= 0) {
            continue;
        }
        V carried = Xf(limb[1], &kCoatCarry[n * 3]);
        V disp = GridPoint(Gs, kCoatU[n], kCoatJ[n]) - Xf(limb[1], &kCoatLoc[n * 3]);
        res[corner[n]] = res[corner[n]] * (1 - w) + (carried + disp) * w;
    }

    // ---- His arms and the coat
    static std::vector<V> pts(kCoatCorners);
    for (int n = 0; n < kCoatCorners; n++) {
        pts[n] = res[corner[n]];
    }
    // (the coat's arms carried by his arms)
    for (int side = 0; side < 2; side++) {
        int lb = side ? 7 : 3;
        for (int n = 0; n < kCoatCorners; n++) {
            double w = kSleeve[n * 2 + side];
            if (w <= 0) {
                continue;
            }
            V carried = Xf(limb[lb], &kSleeveLoc[(n * 2 + side) * 3]);
            pts[n] = pts[n] * (1 - w) + carried * w;
        }
    }
    Body body = Torso(limb);
    ArmCap armNoGap[kArmCaps], armGap[kArmCaps];
    ArmCaps(limb, false, armNoGap);
    ArmCaps(limb, true, armGap);
    std::vector<V> G_(kGroups);
    auto Reps = [&]() {
        for (int g = 0; g < kGroups; g++) {
            G_[g] = pts[kGroupRep[g]];
        }
    };
    auto SetGroups = [&](const std::vector<V>& to) {
        for (int n = 0; n < kCoatCorners; n++) {
            pts[n] = to[kCornerGroup[n]];
        }
    };
    // (outside his arms as seen from his middle, where they've gone back under the coat: a tent over each)
    {
        Reps();
        std::vector<double> need(kGroups, 0.0);
        std::vector<V> rdir(kGroups);
        // (only an arm hanging down goes under the coat: one raised to punch or aim takes its sleeve with it and the
        //  coat's body stays down; pushed out over a raised arm, his coat's side went up like a wing and seemed to
        //  throw the hook itself)
        double hangW[2];
        for (int side = 0; side < 2; side++) {
            V ua = armNoGap[side * 4].a, ub = armNoGap[side * 4].b;
            double hang = -Dot(ub - ua, body.up) / (Len(ub - ua) + 1e-9);
            double x = Clamp((hang - kHangLo) / (kHangHi - kHangLo), 0, 1);
            hangW[side] = x * x * (3 - 2 * x);
        }
        for (int g = 0; g < kGroups; g++) {
            V rel = G_[g] - body.a0;
            double h = Dot(rel, body.up);
            V radv = rel - body.up * h;
            double rho = Len(radv) + 1e-9;
            rdir[g] = radv * (1.0 / rho);
            for (int ci = 0; ci < kArmCaps; ci++) {
                if ((ci % 4 == 0) || (hangW[ci / 4] <= 0)) {
                    continue; // (his upper arms carry the coat's arms themselves)
                }
                double r = armNoGap[ci].r + kGap;
                double wide = r + kTentWide * kZU;
                for (int k = 0; k < 9; k++) {
                    V S = armNoGap[ci].a + (armNoGap[ci].b - armNoGap[ci].a) * (k / 8.0);
                    double sh = Dot(S - body.a0, body.up);
                    V q = body.a0 + body.up * sh;
                    double along = Dot(S - q, rdir[g]);
                    double lat = Len((S - q) - rdir[g] * along);
                    double dh = fabs(h - sh);
                    double off = sqrt(lat * lat + dh * dh);
                    bool behind = Dot(S - body.a0, body.fwd) < 0.04 * kZU;
                    if (!((off < wide) && (along > 0) && behind)) {
                        continue;
                    }
                    double fall = Clamp((wide - off) / (wide - r), 0, 1);
                    double reach = along + r * fall;
                    double sf = (reach - rho) * (fall * 1.5 < 1 ? fall * 1.5 : 1.0) * hangW[ci / 4] - kAllowOut[g];
                    if (sf > need[g]) {
                        need[g] = sf;
                    }
                }
            }
        }
        // (outside and lining together: each spot as much as the most in its layer, out along their mean)
        std::vector<double> sm(kGroups);
        std::vector<V> dir(kGroups);
        for (int g = 0; g < kGroups; g++) {
            double mx = 0;
            V md = { 0, 0, 0 };
            int a = kGroupLayerOff[g], b = kGroupLayerOff[g + 1];
            for (int k = a; k < b; k++) {
                int o = kGroupLayer[k];
                mx = need[o] > mx ? need[o] : mx;
                md = md + rdir[o];
            }
            md = md * (1.0 / (b - a));
            dir[g] = md * (1.0 / (Len(md) + 1e-9));
            sm[g] = mx;
        }
        Dilate(sm, kTentRounds, kTentKeep);
        for (int g = 0; g < kGroups; g++) {
            G_[g] = G_[g] + dir[g] * sm[g];
        }
        SetGroups(G_);
    }
    // (no closer to his arms than when he stands, smoothed, then the rest of the way; the biggest push in a layer)
    {
        Reps();
        std::vector<V> before(G_);
        std::vector<V> need(kGroups, { 0, 0, 0 });
        for (int ci = 0; ci < kArmCaps; ci++) {
            for (int g = 0; g < kGroups; g++) {
                V dv;
                double d = SegDist(before[g] + need[g], armGap[ci].a, armGap[ci].b, &dv);
                double allow = kAllowCap[g * kArmCaps + ci];
                if (d < allow) {
                    need[g] = need[g] + dv * ((allow - d) / (d + 1e-9));
                }
            }
        }
        std::vector<V> sm(need), nsm(kGroups);
        for (int r = 0; r < 3; r++) {
            for (int g = 0; g < kGroups; g++) {
                int a = kGroupNbOff[g], b = kGroupNbOff[g + 1];
                if (a == b) {
                    nsm[g] = sm[g];
                    continue;
                }
                V m = { 0, 0, 0 };
                for (int k = a; k < b; k++) {
                    m = m + sm[kGroupNb[k]];
                }
                nsm[g] = sm[g] * 0.5 + m * (0.5 / (b - a));
            }
            sm = nsm;
        }
        std::vector<V> Q(kGroups);
        for (int g = 0; g < kGroups; g++) {
            Q[g] = before[g] + sm[g];
        }
        for (int ci = 0; ci < kArmCaps; ci++) {
            for (int g = 0; g < kGroups; g++) {
                V dv;
                double d = SegDist(Q[g], armGap[ci].a, armGap[ci].b, &dv);
                double allow = kAllowCap[g * kArmCaps + ci];
                if (d < allow) {
                    Q[g] = Q[g] + dv * ((allow - d) / (d + 1e-9));
                }
            }
        }
        std::vector<V> out(kGroups);
        for (int g = 0; g < kGroups; g++) {
            int a = kGroupLayerOff[g], b = kGroupLayerOff[g + 1];
            int best = kGroupLayer[a];
            double bl = -1;
            for (int k = a; k < b; k++) {
                int o = kGroupLayer[k];
                double l = Len(Q[o] - before[o]);
                if (l > bl) {
                    bl = l;
                    best = o;
                }
            }
            out[g] = before[g] + (Q[best] - before[best]);
        }
        SetGroups(out);
    }
    // (whatever of his arms still shows round his sides and back: the coat over it lifted out past it, a bit at a time)
    {
        static std::vector<V> arm;
        ArmSurface(armNoGap, arm);
        for (int it = 0; it < kUncover; it++) {
            std::vector<double> need(kCoatCorners, 0.0);
            for (size_t pi = 0; pi < arm.size(); pi++) {
                V p = arm[pi];
                if (Dot(p - body.a0, body.fwd) > 0.04 * kZU) {
                    continue;
                }
                V rel = p - body.a0;
                double h = Dot(rel, body.up);
                V o = body.a0 + body.up * h;
                V d = p - o;
                double rho = Len(d);
                if (rho < 1e-6) {
                    continue;
                }
                d = d * (1.0 / rho);
                double tmax = -1;
                int kbest = -1;
                double ub = 0, vb = 0;
                for (int f = 0; f < kCoatFaces; f++) {
                    V A = pts[f * 3], B = pts[f * 3 + 1], Cc = pts[f * 3 + 2];
                    V e1 = B - A, e2 = Cc - A;
                    V hh = Cross(d, e2);
                    double det = Dot(e1, hh);
                    if (fabs(det) <= 1e-9) {
                        continue;
                    }
                    double fi = 1.0 / det;
                    V s = o - A;
                    double u = fi * Dot(s, hh);
                    V q = Cross(s, e1);
                    double v = fi * Dot(d, q);
                    double t = fi * Dot(e2, q);
                    if ((u >= -0.02) && (v >= -0.02) && (u + v <= 1.04) && (t > 0) && (t > tmax)) {
                        tmax = t;
                        kbest = f;
                        ub = u;
                        vb = v;
                    }
                }
                if (kbest < 0) {
                    continue;
                }
                double restShow = kRestShow[pi] > 0 ? kRestShow[pi] + kGap : 0.0;
                if (tmax >= rho - (0.3 + restShow)) {
                    continue;
                }
                double lift = rho + kGap - tmax - restShow;
                if (lift > kMaxLift * kZU) {
                    lift = kMaxLift * kZU;
                }
                double bary[3] = { Clamp(1 - ub - vb, 0, 1), Clamp(ub, 0, 1), Clamp(vb, 0, 1) };
                double bm = bary[0] > bary[1] ? bary[0] : bary[1];
                bm = bm > bary[2] ? bm : bary[2];
                for (int c = 0; c < 3; c++) {
                    double l = lift * bary[c] / bm;
                    if (l > need[kbest * 3 + c]) {
                        need[kbest * 3 + c] = l;
                    }
                }
            }
            std::vector<double> gn(kGroups, 0.0);
            for (int n = 0; n < kCoatCorners; n++) {
                int g = kCornerGroup[n];
                gn[g] = need[n] > gn[g] ? need[n] : gn[g];
            }
            std::vector<double> gl(kGroups);
            double mx = 0;
            for (int g = 0; g < kGroups; g++) {
                double m = 0;
                for (int k = kGroupLayerOff[g]; k < kGroupLayerOff[g + 1]; k++) {
                    m = gn[kGroupLayer[k]] > m ? gn[kGroupLayer[k]] : m;
                }
                gl[g] = m;
                mx = m > mx ? m : mx;
            }
            if (mx < 0.05) {
                break;
            }
            Dilate(gl, 4, 0.6);
            for (int g = 0; g < kGroups; g++) {
                if (gl[g] <= 0) {
                    continue;
                }
                V rel = pts[kGroupRep[g]] - body.a0;
                V rad = rel - body.up * Dot(rel, body.up);
                rad = rad * (1.0 / (Len(rad) + 1e-9));
                G_[g] = rad * gl[g];
            }
            for (int n = 0; n < kCoatCorners; n++) {
                int g = kCornerGroup[n];
                if (gl[g] > 0) {
                    pts[n] = pts[n] + G_[g];
                }
            }
        }
    }
    for (int n = 0; n < kCoatCorners; n++) {
        res[corner[n]] = pts[n];
    }
    for (int c = 0; c < kCorners; c++) {
        out[c][0] = (float)res[c].x;
        out[c][1] = (float)res[c].y;
        out[c][2] = (float)res[c].z;
    }
}

} // namespace ZweiRig
