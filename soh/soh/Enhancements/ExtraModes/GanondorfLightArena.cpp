// Copyright (c) 2026 Grimsfrost. All rights reserved. No copying, editing or additions, by people or AI tools, without the author's written consent. See AI-POLICY.md.
// SoH: "Play as Ganondorf", the Light arena (the Hero's second phase). In the blank area the Map Editor's custom areas
// use (SCENE_SASATEST), built from the game's own pieces:
//  - the ground: the Chamber of Sages' own collision (its middle, where Link stands), spread five times as wide (x and
//    z; heights as they are), its walls given their new facing;
//  - the Sages' floating daises: left out by default (only the middle, its giant Triforce, and the pillars), or with
//    "arena.daises" 1, drawn and solid (ground made from each disc's top in the platform's own model);
//  - the pillars: each one solid, round its foot;
//  - drawn: the Chamber's platform (its room's model) spread the same way, the Chamber's sky round it all, and the
//    Temple of Time's pillars (from its entrance hall) at the corners of the middle's rim.
// Every size and place is a "arena.*" tuning key.
#include "soh/ActorDB.h"
#include "soh/Enhancements/game-interactor/GameInteractor.h"
#include "soh/ResourceManagerHelpers.h"
#include "soh/ShipInit.hpp"
#include "soh/frame_interpolation.h"
#include <vector>
#include <algorithm>
#include <map>
#include <memory>
#include <cmath>
#include <ship/Context.h>
#include <ship/resource/ResourceManager.h>
#include <fast/resource/type/Vertex.h>
#include <fast/lus_gbi.h>
#include <fast/resource/type/DisplayList.h>
#include <functional>
#include <set>
#include <spdlog/spdlog.h>
#include "soh/resource/type/Array.h"

extern "C" {
#include "z64.h"
#include "macros.h"
#include "functions.h"
#include "variables.h"
#include "GanondorfTuning.h"
#include "GanondorfLightArena.h"
extern PlayState* gPlayState;
}

// The game's own pieces (resource names)
#define ARENA_COL "__OTR__scenes/shared/kenjyanoma_scene/kenjyanoma_sceneCollisionHeader_00359C"
#define ARENA_PLATFORM_DL "__OTR__scenes/shared/kenjyanoma_scene/kenjyanoma_room_0DL_001608"
#define ARENA_PLATFORM_VTX "scenes/shared/kenjyanoma_scene/kenjyanoma_room_0Vtx_000310"
#define ARENA_SKY_VTX "scenes/shared/kenjyanoma_scene/kenjyanoma_room_0Vtx_00DE20"
#define ARENA_SKY_DL "__OTR__scenes/shared/kenjyanoma_scene/kenjyanoma_room_0DL_010CD8"
#define ARENA_PILLAR_DL "__OTR__scenes/shared/tokinoma_scene/tokinoma_room_1DL_0010E0"
// (that pillar stands in the Temple's entrance hall, its foot at x -400, y -40, z 1761)
#define PILLAR_X -400.0f
#define PILLAR_Y -40.0f
#define PILLAR_Z 1761.5f

namespace {
bool sActive = false;
bool sWithHero = false;
s16 sActorId = -1;
bool sSpawned = false;

std::vector<Vec3s> sVtx;
std::vector<CollisionPoly> sPolys;

f32 Spread() {
    return GdfTune("arena.spread", 5.0f);
}

// The pillars: how many, how far out, how big, and the first one's angle (degrees; 30: at the middle's corners)
s32 PillarCount() {
    return CLAMP((s32)GdfTune("arena.pillars", 6.0f), 0, 64);
}
f32 PillarAngle(s32 i) {
    return (f32)((2.0 * M_PI * i) / MAX(PillarCount(), 1) + GdfTune("arena.pillar_angle", 30.0f) * (M_PI / 180.0));
}

s16 AddVtx(f32 x, f32 y, f32 z) {
    sVtx.push_back({ (s16)CLAMP(x, -32000.0f, 32000.0f), (s16)CLAMP(y, -32000.0f, 32000.0f),
                     (s16)CLAMP(z, -32000.0f, 32000.0f) });
    return (s16)(sVtx.size() - 1);
}

// A triangle of our own: its facing worked out from its points (counter-clockwise seen from the side it faces)
void AddPoly(s16 ia, s16 ib, s16 ic, u16 type) {
    size_t a = (size_t)ia, b = (size_t)ib, c = (size_t)ic;

    Vec3f pa = { (f32)sVtx[a].x, (f32)sVtx[a].y, (f32)sVtx[a].z };
    Vec3f pb = { (f32)sVtx[b].x, (f32)sVtx[b].y, (f32)sVtx[b].z };
    Vec3f pc = { (f32)sVtx[c].x, (f32)sVtx[c].y, (f32)sVtx[c].z };
    f32 ux = pb.x - pa.x, uy = pb.y - pa.y, uz = pb.z - pa.z;
    f32 vx = pc.x - pa.x, vy = pc.y - pa.y, vz = pc.z - pa.z;
    f32 nx = uy * vz - uz * vy, ny = uz * vx - ux * vz, nz = ux * vy - uy * vx;
    f32 l = sqrtf(SQ(nx) + SQ(ny) + SQ(nz));
    CollisionPoly p = {};

    if (l < 0.0001f) {
        return;
    }
    nx /= l;
    ny /= l;
    nz /= l;
    p.type = type;
    p.flags_vIA = (u16)ia;
    p.flags_vIB = (u16)ib;
    p.vIC = (u16)ic;
    p.normal.x = (s16)(nx * 32767.0f);
    p.normal.y = (s16)(ny * 32767.0f);
    p.normal.z = (s16)(nz * 32767.0f);
    p.dist = (s16)CLAMP(-(nx * pa.x + ny * pa.y + nz * pa.z), -32768.0f, 32767.0f);
    sPolys.push_back(p);
}

// The platform model's points (the game's own, loaded once)
Vtx* LoadVtx(const char* path, std::shared_ptr<Ship::IResource>& res, size_t* count) {
    if (res == nullptr) {
        res = Ship::Context::GetRawInstance()->GetResourceManager()->LoadResource(path);
    }
    *count = 0;
    if (auto v = std::dynamic_pointer_cast<Fast::Vertex>(res)) {
        *count = v->VertexList.size();
        return (Vtx*)v->VertexList.data();
    }
    if (auto arr = std::dynamic_pointer_cast<SOH::Array>(res)) {
        *count = arr->Vertices.size();
        return (Vtx*)arr->Vertices.data();
    }
    return nullptr;
}

Vtx* PlatformVtx(size_t* count) {
    static std::shared_ptr<Ship::IResource> sRes;
    return LoadVtx(ARENA_PLATFORM_VTX, sRes, count);
}

// The sky's model: it also holds the daises' sides (each a six-sided block down into the water) and the column of
// light over each, all of them between 600 and 1400 from the room's middle (and nothing else there)
Vtx* SkyVtx(size_t* count) {
    static std::shared_ptr<Ship::IResource> sRes;
    return LoadVtx(ARENA_SKY_VTX, sRes, count);
}

// Whether the Sages' daises are there (arena.daises: 0, the default, leaves only the middle and its Triforce)
bool DaisesShown() {
    return GdfTune("arena.daises", 0.0f) != 0.0f;
}

// In the platform's model, everything but the middle (within 280 of the room's middle) is the daises: flat discs,
// each its own triangles. Hidden by folding each disc's points onto one spot (nothing to draw), only while in the
// arena: put back as they were on leaving, so the real Chamber of Sages has them.
struct Folded {
    Vtx* at;
    s16 ob[3];
};
std::vector<Folded> sFolded;

// The points as the game's renderer reaches them: walking the model's own display list, each vertex load's points
// (by the same pointer the renderer uses, a cached one once it has drawn it), so what's folded is what's drawn
#define ARENA_PLATFORM_DL_BODY "scenes/shared/kenjyanoma_scene/kenjyanoma_room_0DL_001020"
#define ARENA_SKY_DL_BODY "scenes/shared/kenjyanoma_scene/kenjyanoma_room_0DL_0103E0"
std::vector<std::shared_ptr<Ship::IResource>> sFoldKeep; // (kept loaded while folded, so the points stay put)

void ForEachDrawnVtx(const char* dlPath, const std::function<void(Vtx*)>& each) {
    auto mgr = Ship::Context::GetRawInstance()->GetResourceManager();
    auto res = std::dynamic_pointer_cast<Fast::DisplayList>(mgr->LoadResource(dlPath));
    std::set<Vtx*> seen;

    if (res == nullptr) {
        SPDLOG_INFO("[GdfArena] no display list {}", dlPath);
        return;
    }
    sFoldKeep.push_back(res);
    std::vector<Gfx>& cmds = res->Instructions;
    for (size_t i = 0; i + 1 < cmds.size(); i++) {
        u32 op = (u32)(cmds[i].words.w0 >> 24) & 0xFF;

        if (op != 0x32) { // (G_VTX_OTR_HASH: this command, then the points' hash)
            continue;
        }
        uintptr_t offset = cmds[i].words.w1;
        u64 hash = ((u64)(u32)cmds[i + 1].words.w0 << 32) + (u32)cmds[i + 1].words.w1;
        u32 n = (u32)(cmds[i].words.w0 >> 12) & 0xFF;
        Vtx* v;

        if (offset > 0xFFFFF) {
            v = (Vtx*)offset;
        } else {
            char* base = (char*)mgr->GetResourceRawPointer(hash);
            if (base == nullptr) {
                continue;
            }
            v = (Vtx*)(base + offset);
        }
        for (u32 k = 0; k < n; k++) {
            if (seen.insert(&v[k]).second) {
                each(&v[k]);
            }
        }
        i++;
    }
}

// The Sages' six medallions round the middle (inlaid in its raised ring, each in two tiles of its own texture: spread
// five times as wide they're the coloured slabs left round the Triforce): given the middle's own stone instead. Each
// medallion tile's texture set-up in the platform's display list (its image, then its load and tile commands) is
// overwritten with the floor's own, kept to be put back on leaving
struct Patched {
    Gfx* at;
    Gfx was;
};
std::vector<Patched> sPatched;

u32 GfxOp(const Gfx& g) {
    return (u32)(g.words.w0 >> 24) & 0xFF;
}

void HideMedallions(bool hide) {
    if (!hide) {
        for (Patched& p : sPatched) {
            *p.at = p.was;
        }
        sPatched.clear();
        return;
    }
    if (!sPatched.empty()) {
        return;
    }
    auto res = std::dynamic_pointer_cast<Fast::DisplayList>(
        Ship::Context::GetRawInstance()->GetResourceManager()->LoadResource(ARENA_PLATFORM_DL_BODY));
    if (res == nullptr) {
        return;
    }
    sFoldKeep.push_back(res);
    std::vector<Gfx>& c = res->Instructions;
    // (a texture's set-up: its image (two entries: the command and its hash), then load, sync, load block, sync, tile,
    // tile size)
    static const u32 kSetup[6] = { 0xF5, 0xE6, 0xF3, 0xE7, 0xF5, 0xF2 };
    auto isSetup = [&](size_t i) {
        if ((i + 8 > c.size()) || (GfxOp(c[i]) != 0x20)) {
            return false;
        }
        for (s32 k = 0; k < 6; k++) {
            if (GfxOp(c[i + 2 + k]) != kSetup[k]) {
                return false;
            }
        }
        return true;
    };
    size_t floor = c.size();
    for (size_t i = 0; i < c.size(); i++) {
        if (isSetup(i)) {
            floor = i; // (the first: the stone floor's)
            break;
        }
    }
    if (floor == c.size()) {
        SPDLOG_INFO("[GdfArena] medallions: no floor texture found");
        return;
    }
    s32 tiles = 0;
    for (size_t i = floor + 8; i < c.size(); i++) {
        if (!isSetup(i) || ((c[i + 1].words.w0 == c[floor + 1].words.w0) && (c[i + 1].words.w1 == c[floor + 1].words.w1))) {
            continue;
        }
        for (size_t k = 0; k < 8; k++) {
            sPatched.push_back({ &c[i + k], c[i + k] });
            c[i + k] = c[floor + k];
        }
        tiles++;
        i += 7;
    }
    SPDLOG_INFO("[GdfArena] medallions hidden: {} tiles given the floor's stone", tiles);
}

// The middle of the Chamber's sky model: the Triforce, the frames round the six medallions and the middle's rim, made
// to sit on the platform (in the Chamber both are one size). The sky is drawn larger than the platform is spread, so
// drawn with it they sat out of place (the frames well inside the medallions, too low). A copy of the sky's display
// list draws its own copy of the points, everything but the middle folded away, with the platform's own spread; the
// game's sky has its middle folded instead.
std::vector<Gfx> sCenterDL;
std::vector<Vtx> sCenterVtx;

f32 SkyCenterRadius() {
    return GdfTune("arena.sky_center", 600.0f);
}

void BuildSkyCenter() {
    auto mgr = Ship::Context::GetRawInstance()->GetResourceManager();
    auto dl = std::dynamic_pointer_cast<Fast::DisplayList>(mgr->LoadResource(ARENA_SKY_DL_BODY));
    size_t count = 0;
    Vtx* vtx = SkyVtx(&count);
    f32 rad = SkyCenterRadius();

    sCenterDL.clear();
    sCenterVtx.clear();
    if ((dl == nullptr) || (vtx == nullptr) || (count == 0)) {
        SPDLOG_INFO("[GdfArena] sky middle: no model");
        return;
    }
    sFoldKeep.push_back(dl);
    sCenterVtx.assign(vtx, vtx + count);
    for (Vtx& v : sCenterVtx) {
        if (SQ((f32)v.v.ob[0]) + SQ((f32)v.v.ob[2]) >= SQ(rad)) {
            v.v.ob[0] = 0;
            v.v.ob[1] = -2000;
            v.v.ob[2] = 0;
        }
    }
    sCenterDL = dl->Instructions;
    s32 loads = 0;
    for (size_t i = 0; i + 1 < sCenterDL.size(); i++) {
        if (GfxOp(sCenterDL[i]) != 0x32) {
            continue;
        }
        uintptr_t offset = sCenterDL[i].words.w1;
        if (offset > 0xFFFFF) {
            // (already a pointer into the game's own points: the same place in the copy)
            offset = (uintptr_t)((char*)offset - (char*)vtx);
        }
        // (a pointer, which the renderer takes as is)
        sCenterDL[i].words.w1 = (uintptr_t)((char*)sCenterVtx.data() + offset);
        loads++;
        i++;
    }
    SPDLOG_INFO("[GdfArena] sky middle: {} points, {} loads, drawn with the platform", sCenterVtx.size(), loads);
}

void FoldDaises(bool fold) {
    if (!fold) {
        HideMedallions(false);
        sCenterDL.clear();
        sCenterVtx.clear();
        for (Folded& f : sFolded) {
            f.at->v.ob[0] = f.ob[0];
            f.at->v.ob[1] = f.ob[1];
            f.at->v.ob[2] = f.ob[2];
        }
        sFolded.clear();
        sFoldKeep.clear();
        return;
    }
    if (!sFolded.empty()) {
        return;
    }
    if (GdfTune("arena.medallions", 1.0f) == 0.0f) {
        HideMedallions(true);
    }
    BuildSkyCenter(); // (from the points as they are, before any are folded)
    f32 center = sCenterDL.empty() ? 0.0f : SkyCenterRadius();
    // (the platform's: all but the middle, which reaches 280 from the room's middle; the sky's: its band of daises)
    f32 keep = GdfTune("arena.middle_radius", 400.0f);
    f32 band0 = GdfTuneAt("arena.dais_band", 0, 600.0f);
    f32 band1 = GdfTuneAt("arena.dais_band", 1, 1400.0f);
    for (s32 which = 0; which < 2; which++) {
        ForEachDrawnVtx((which == 0) ? ARENA_PLATFORM_DL_BODY : ARENA_SKY_DL_BODY, [&](Vtx* v) {
            f32 r2 = SQ((f32)v->v.ob[0]) + SQ((f32)v->v.ob[2]);
            bool dais = (which == 0) ? (r2 > SQ(keep))
                                     : (((r2 > SQ(band0)) && (r2 < SQ(band1))) || (r2 < SQ(center)));

            if (!dais) {
                return;
            }
            sFolded.push_back({ v, { v->v.ob[0], v->v.ob[1], v->v.ob[2] } });
            v->v.ob[0] = 0;
            v->v.ob[1] = -2000;
            v->v.ob[2] = 0;
        });
    }
    {
        size_t count;
        Vtx* own = PlatformVtx(&count);
        void* drawn = Ship::Context::GetRawInstance()->GetResourceManager()->GetResourceRawPointer(ARENA_PLATFORM_VTX);
        SPDLOG_INFO("[GdfArena] daises hidden: {} points folded (platform points: loaded {} drawn {} first {})",
                    sFolded.size(), (void*)own, drawn, sFolded.empty() ? (void*)nullptr : (void*)sFolded[0].at);
    }
}

// The Sages' daises: in the platform's model each is a flat disc of points round a middle one, all at one height,
// away from the middle of the room. Each becomes a fan of floor, spread as the model is.
void AddDaises(f32 k, u16 type) {
    size_t count = 0;
    Vtx* vtx;

    FoldDaises(false); // (their own places)
    vtx = PlatformVtx(&count);
    if (vtx == nullptr) {
        return;
    }
    std::map<s16, std::vector<Vec3f>> byHeight;
    for (size_t i = 0; i < count; i++) {
        byHeight[vtx[i].v.ob[1]].push_back({ (f32)vtx[i].v.ob[0], (f32)vtx[i].v.ob[1], (f32)vtx[i].v.ob[2] });
    }
    for (auto& [y, pts] : byHeight) {
        if ((pts.size() < 8) || (pts.size() > 32)) {
            continue;
        }
        Vec3f c = { 0.0f, (f32)y, 0.0f };
        f32 rad = 0.0f;
        for (Vec3f& p : pts) {
            c.x += p.x / (f32)pts.size();
            c.z += p.z / (f32)pts.size();
        }
        for (Vec3f& p : pts) {
            rad = MAX(rad, sqrtf(SQ(p.x - c.x) + SQ(p.z - c.z)));
        }
        if ((rad > 400.0f) || (sqrtf(SQ(c.x) + SQ(c.z)) < 400.0f)) {
            continue; // the middle's own rings, or the wide see-through walls round it all
        }
        // (the rim's points in order round it, a fan from the middle)
        std::vector<std::pair<f32, Vec3f>> rim;
        for (Vec3f& p : pts) {
            if (sqrtf(SQ(p.x - c.x) + SQ(p.z - c.z)) > rad * 0.5f) {
                rim.push_back({ atan2f(p.x - c.x, p.z - c.z), p });
            }
        }
        std::sort(rim.begin(), rim.end(), [](auto& a, auto& b) { return a.first < b.first; });
        if (rim.size() < 3) {
            continue;
        }
        s16 mid = AddVtx(c.x * k, c.y, c.z * k);
        s16 first = AddVtx(rim[0].second.x * k, c.y, rim[0].second.z * k);
        s16 prev = first;
        for (size_t i = 1; i <= rim.size(); i++) {
            s16 cur = (i < rim.size()) ? AddVtx(rim[i].second.x * k, c.y, rim[i].second.z * k) : first;
            // (counter-clockwise from above: facing up)
            AddPoly(mid, prev, cur, type);
            prev = cur;
        }
    }
}

// A pillar: eight walls round its foot, facing out, its full height
void AddPillar(f32 x, f32 z, f32 y0, f32 y1, f32 rad, u16 type) {
    s16 lo[8], hi[8];

    for (s32 i = 0; i < 8; i++) {
        f32 a = (f32)(i * M_PI / 4.0);
        lo[i] = AddVtx(x + sinf(a) * rad, y0, z + cosf(a) * rad);
        hi[i] = AddVtx(x + sinf(a) * rad, y1, z + cosf(a) * rad);
    }
    for (s32 i = 0; i < 8; i++) {
        s32 j = (i + 1) % 8;
        AddPoly(lo[i], lo[j], hi[j], type);
        AddPoly(lo[i], hi[j], hi[i], type);
    }
}
} // namespace

extern "C" s32 GdfArena_Active(void) {
    return sActive;
}

// The Chamber's collision, spread out: its points moved, each poly's facing and distance worked out again
extern "C" void GdfArena_MakeCollision(CollisionHeader* header) {
    CollisionHeader* src = ResourceMgr_LoadColByName(ARENA_COL);
    f32 k = Spread();

    if ((header == nullptr) || (src == nullptr)) {
        return;
    }
    sVtx.assign(src->vtxList, src->vtxList + src->numVertices);
    for (Vec3s& v : sVtx) {
        // (the Chamber's invisible wall round the rim, cut down: it keeps him from walking off, but he can levitate
        // over it, out over the water)
        if ((v.y > 100) && (SQ((f32)v.x) + SQ((f32)v.z) > SQ(260.0f))) {
            v.y = (s16)GdfTune("arena.rim_height", 30.0f);
        }
        v.x = (s16)CLAMP(v.x * k, -32000.0f, 32000.0f);
        v.z = (s16)CLAMP(v.z * k, -32000.0f, 32000.0f);
    }
    sPolys.assign(src->polyList, src->polyList + src->numPolygons);
    for (CollisionPoly& p : sPolys) {
        const Vec3s& a = sVtx[p.flags_vIA & 0x1FFF];
        // (its facing, spread with it: the original's, its x and z divided by the spread, so floors stay floors
        // facing up and walls keep facing out)
        f32 nx = (f32)p.normal.x / k, ny = (f32)p.normal.y, nz = (f32)p.normal.z / k;
        f32 l = sqrtf(SQ(nx) + SQ(ny) + SQ(nz));

        if (l < 0.0001f) {
            continue;
        }
        nx /= l;
        ny /= l;
        nz /= l;
        p.normal.x = (s16)(nx * 32767.0f);
        p.normal.y = (s16)(ny * 32767.0f);
        p.normal.z = (s16)(nz * 32767.0f);
        p.dist = (s16)CLAMP(-(nx * a.x + ny * a.y + nz * a.z), -32768.0f, 32767.0f);
    }
    u16 type = (sPolys.size() > 0) ? (u16)(sPolys[0].type) : 0;
    for (const CollisionPoly& p : sPolys) {
        if (p.normal.y > 30000) {
            type = p.type; // (a floor's surface: the daises and pillars are the same stone)
            break;
        }
    }
    if (DaisesShown()) {
        AddDaises(k, type);
    }
    {
        f32 r = GdfTune("arena.pillar_radius", 1250.0f);
        f32 ps = GdfTune("arena.pillar_scale", 2.5f);
        f32 py = GdfTune("arena.pillar_y", 0.0f);
        for (s32 i = 0; i < PillarCount(); i++) {
            f32 a = PillarAngle(i);
            AddPillar(sinf(a) * r, cosf(a) * r, py - 100.0f, py + 680.0f * ps, GdfTune("arena.pillar_solid", 70.0f) * ps,
                      type);
        }
    }
    header->vtxList = sVtx.data();
    header->numVertices = (u16)sVtx.size();
    header->polyList = sPolys.data();
    header->numPolygons = (u16)sPolys.size();
    // Its surfaces, as plain ground: the Chamber's own point at its exits and its camera settings, which mean nothing
    // here (the area outside its Triforce marked so, the only place levitating went wrong), and flag bits it has
    // there that its middle doesn't
    {
        static std::vector<SurfaceType> sTypes;
        u16 n = 0;
        for (const CollisionPoly& p : sPolys) {
            n = MAX(n, (u16)(p.type + 1));
        }
        sTypes.assign(src->surfaceTypeList, src->surfaceTypeList + n);
        for (SurfaceType& t : sTypes) {
            // (data[0] is the game's second word: its exit and camera setting, and the outer floor's "floor
            // property" 7, which makes Link, in the air over it, snap back to where he was each frame: the
            // levitating that wouldn't move, and the water he couldn't fly out over)
            t.data[0] &= ~((u32)0x1FFF | ((u32)0xF << 26));
        }
        header->surfaceTypeList = sTypes.data();
    }
    header->numWaterBoxes = 0;
    header->minBounds = { (s16)CLAMP(src->minBounds.x * k - 200.0f, -32000.0f, 0.0f), (s16)(src->minBounds.y - 2000),
                          (s16)CLAMP(src->minBounds.z * k - 200.0f, -32000.0f, 0.0f) };
    header->maxBounds = { (s16)CLAMP(src->maxBounds.x * k + 200.0f, 0.0f, 32000.0f), (s16)(src->maxBounds.y + 4000),
                          (s16)CLAMP(src->maxBounds.z * k + 200.0f, 0.0f, 32000.0f) };
}

// (outside the namespace: the draw macros)
static void Arena_Draw(Actor* thisx, PlayState* play) {
    f32 k = Spread();
    f32 sky = GdfTune("arena.sky_scale", 4.0f);
    s32 n = PillarCount();
    f32 r = GdfTune("arena.pillar_radius", 1250.0f);
    f32 ps = GdfTune("arena.pillar_scale", 2.5f);

    u32 frames = play->gameplayFrames;

    OPEN_DISPS(play->state.gfxCtx);
    // The Chamber of Sages' own animation and colours (its scene sets them, z_scene_table.c func_8009A798): its glowing
    // water rolling, its sky drifting
    gSPSegment(POLY_XLU_DISP++, 0x08, (uintptr_t)Gfx_TexScrollEx(play->state.gfxCtx, 0, (frames * 2) % 256, 64, 64, 0, 2));
    gSPSegment(POLY_OPA_DISP++, 0x08, (uintptr_t)Gfx_TexScrollEx(play->state.gfxCtx, 0, (frames * 2) % 256, 64, 64, 0, 2));
    gSPSegment(POLY_OPA_DISP++, 0x0A,
               (uintptr_t)Gfx_TwoTexScrollEx(play->state.gfxCtx, 0, 127 - frames % 128, frames % 128, 32, 32, 1,
                                             frames % 128, frames % 128, 32, 32, -1, 1, 1, 1));
    gSPSegment(POLY_XLU_DISP++, 0x0A,
               (uintptr_t)Gfx_TwoTexScrollEx(play->state.gfxCtx, 0, 127 - frames % 128, frames % 128, 32, 32, 1,
                                             frames % 128, frames % 128, 32, 32, -1, 1, 1, 1));
    gSPSegment(POLY_XLU_DISP++, 0x09,
               (uintptr_t)Gfx_TwoTexScrollEx(play->state.gfxCtx, 0, 127 - frames % 128, frames % 256, 32, 64, 1, 0, 0,
                                             32, 128, -1, 1, 0, 0));
    gSPSegment(POLY_OPA_DISP++, 0x09,
               (uintptr_t)Gfx_TwoTexScrollEx(play->state.gfxCtx, 0, 127 - frames % 128, frames % 256, 32, 64, 1, 0, 0,
                                             32, 128, -1, 1, 0, 0));
    gDPPipeSync(POLY_OPA_DISP++);
    gDPSetEnvColor(POLY_OPA_DISP++, 128, 128, 128, 128);
    gDPPipeSync(POLY_XLU_DISP++);
    gDPSetEnvColor(POLY_XLU_DISP++, 128, 128, 128, 128);
    // The Chamber's sky, round it all (drawn see-through, as the Chamber draws it)
    Gfx_SetupDL_25Xlu(play->state.gfxCtx);
    gDPSetEnvColor(POLY_XLU_DISP++, 128, 128, 128, 128);
    Matrix_Translate(0.0f, GdfTune("arena.sky_y", 0.0f), 0.0f, MTXMODE_NEW);
    Matrix_Scale(sky, sky, sky, MTXMODE_APPLY);
    gSPMatrix(POLY_XLU_DISP++, MATRIX_NEWMTX(play->state.gfxCtx), G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
    gSPDisplayList(POLY_XLU_DISP++, (Gfx*)ARENA_SKY_DL);
    FoldDaises(!DaisesShown());
    // The sky's middle (the Triforce, the medallions' frames, the rim), on the platform, spread as it is
    if (!sCenterDL.empty()) {
        Matrix_Translate(0.0f, 0.0f, 0.0f, MTXMODE_NEW);
        Matrix_Scale(k, 1.0f, k, MTXMODE_APPLY);
        gSPMatrix(POLY_XLU_DISP++, MATRIX_NEWMTX(play->state.gfxCtx), G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
        gSPDisplayList(POLY_XLU_DISP++, sCenterDL.data());
    }
    // The platform, spread out (not taller)
    Gfx_SetupDL_25Opa(play->state.gfxCtx);
    gDPSetEnvColor(POLY_OPA_DISP++, 128, 128, 128, 128);
    Matrix_Translate(0.0f, 0.0f, 0.0f, MTXMODE_NEW);
    Matrix_Scale(k, 1.0f, k, MTXMODE_APPLY);
    gSPMatrix(POLY_OPA_DISP++, MATRIX_NEWMTX(play->state.gfxCtx), G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
    gSPDisplayList(POLY_OPA_DISP++, (Gfx*)ARENA_PLATFORM_DL);
    // The Temple of Time's pillars, at the corners of the middle's rim, in the Temple's own light (its scene's colours,
    // func_80099BD8, by day)
    {
        Gfx* d = (Gfx*)Graph_Alloc(play->state.gfxCtx, 18 * sizeof(Gfx));

        gSPSegment(POLY_OPA_DISP++, 0x08, (uintptr_t)d);
        gSPSegment(POLY_XLU_DISP++, 0x08, (uintptr_t)d);
        gDPSetPrimColor(d++, 0, 0, 255, 255, 255, 255);
        gSPEndDisplayList(d++);
        gSPSegment(POLY_OPA_DISP++, 0x09, (uintptr_t)d);
        gSPSegment(POLY_XLU_DISP++, 0x09, (uintptr_t)d);
        gDPSetPrimColor(d++, 0, 0, 76, 76, 76, 255);
        gSPEndDisplayList(d++);
        gSPSegment(POLY_OPA_DISP++, 0x0A, (uintptr_t)d);
        gSPSegment(POLY_XLU_DISP++, 0x0A, (uintptr_t)d);
        gDPPipeSync(d++);
        gDPSetEnvColor(d++, 0, 0, 0, 0);
        gSPEndDisplayList(d++);
        gSPSegment(POLY_OPA_DISP++, 0x0B, (uintptr_t)d);
        gSPSegment(POLY_XLU_DISP++, 0x0B, (uintptr_t)d);
        gDPSetPrimColor(d++, 0, 0, 89, 89, 89, 255);
        gDPPipeSync(d++);
        gDPSetEnvColor(d++, 0, 0, 0, 0);
        gSPEndDisplayList(d++);
        gSPSegment(POLY_OPA_DISP++, 0x0C, (uintptr_t)d);
        gSPSegment(POLY_XLU_DISP++, 0x0C, (uintptr_t)d);
        gDPSetPrimColor(d++, 0, 0, 255, 255, 255, 255);
        gDPPipeSync(d++);
        gDPSetEnvColor(d++, 0, 0, 0, 0);
        gSPEndDisplayList(d++);
        gSPSegment(POLY_OPA_DISP++, 0x0D, (uintptr_t)d);
        gSPSegment(POLY_XLU_DISP++, 0x0D, (uintptr_t)d);
        gDPPipeSync(d++);
        gDPSetEnvColor(d++, 0, 0, 0, 0);
        gSPEndDisplayList(d++);
    }
    for (s32 i = 0; i < n; i++) {
        f32 a = PillarAngle(i);

        Gfx_SetupDL_25Opa(play->state.gfxCtx);
        Matrix_Translate(sinf(a) * r, GdfTune("arena.pillar_y", 0.0f), cosf(a) * r, MTXMODE_NEW);
        Matrix_RotateY(a, MTXMODE_APPLY);
        Matrix_Scale(ps, ps, ps, MTXMODE_APPLY);
        Matrix_Translate(-PILLAR_X, -PILLAR_Y, -PILLAR_Z, MTXMODE_APPLY);
        gSPMatrix(POLY_OPA_DISP++, MATRIX_NEWMTX(play->state.gfxCtx), G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
        gSPDisplayList(POLY_OPA_DISP++, (Gfx*)ARENA_PILLAR_DL);
    }
    CLOSE_DISPS(play->state.gfxCtx);
}

namespace {

void Arena_Init(Actor* thisx, PlayState* play) {
    thisx->room = -1;
}

void Arena_Update(Actor* thisx, PlayState* play) {
}

void SpawnArena() {
    PlayState* play = gPlayState;

    if (!sActive || sSpawned || (play == nullptr) || (play->sceneNum != SCENE_SASATEST)) {
        return;
    }
    if (sActorId < 0) {
        ActorDBInit init;
        init.name = "Gdf_LightArena";
        init.desc = "Play as Ganondorf: the Light arena's models";
        init.category = ACTORCAT_BG;
        init.flags = ACTOR_FLAG_UPDATE_CULLING_DISABLED | ACTOR_FLAG_DRAW_CULLING_DISABLED;
        init.objectId = OBJECT_GAMEPLAY_KEEP;
        init.instanceSize = sizeof(Actor);
        init.init = Arena_Init;
        init.update = Arena_Update;
        init.draw = Arena_Draw;
        sActorId = (s16)ActorDB::Instance->AddEntry(init).entry.id;
    }
    Actor_Spawn(&play->actorCtx, play, sActorId, 0.0f, 0.0f, 0.0f, 0, 0, 0, 0);
    sSpawned = true;
}

void RegisterLightArena() {
    GameInteractor::Instance->RegisterGameHook<GameInteractor::OnSceneInit>([](int16_t scene) {
        sSpawned = false;
        if (scene != SCENE_SASATEST) {
            sActive = false; // (left it)
        }
        FoldDaises(false); // (the real Chamber of Sages keeps its daises)
    });
    GameInteractor::Instance->RegisterGameHook<GameInteractor::OnPlayerUpdate>([]() { SpawnArena(); });
}

RegisterShipInitFunc initFunc(RegisterLightArena, {});

} // namespace

void GdfHero_ArenaArrival(s32 withHero); // (GanondorfHeroLink.cpp: the Hero waits there)

extern "C" void GdfArena_Enter(PlayState* play, s32 hero) {
    sActive = true;
    sWithHero = hero != 0;
    GdfHero_ArenaArrival(hero);
    play->nextEntranceIndex = ENTR_SASATEST_0;
    gSaveContext.nextCutsceneIndex = 0;
    play->transitionTrigger = TRANS_TRIGGER_START;
    play->transitionType = TRANS_TYPE_FADE_WHITE;
}
