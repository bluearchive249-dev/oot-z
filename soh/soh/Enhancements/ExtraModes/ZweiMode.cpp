// Copyright (c) 2026 Grimsfrost. All rights reserved. No copying, editing or additions, by people or AI tools, without the author's written consent. See AI-POLICY.md.
// oot-z, "Zwei mode": this build plays as Zwei, a gunslinger and kickboxer (the author's own character).
//
// For now it's Link's body (Zwei's own low-poly model, his pistols and cigarette come later) with Ganondorf's
// systems off, and Zwei's moveset in place of the sword and shield (ZweiMode.h has the buttons). His blows are
// player strikes of Link's own kinds (a punch lands as a sword cut, a kick as a jump attack, a bullet as an arrow),
// so every enemy, switch and eye target reacts as the game has it. The kickboxing animations are Link's sword
// swings for now (empty-handed), until Zwei's own are retargeted. Every number is tunable (zwei.*).
#include "soh/Enhancements/game-interactor/GameInteractor.h"
#include "soh/ShipInit.hpp"
#include "soh/frame_interpolation.h"
#include <cstring>
#include "soh/cvar_prefixes.h"
#include <libultraship/bridge/consolevariablebridge.h>
#include <ship/Context.h>
#include <ship/window/Window.h>
#include <ship/window/gui/GuiWindow.h>
#include <cmath>

extern "C" {
#include "z64.h"
#include "macros.h"
#include "functions.h"
#include "variables.h"
#include "objects/gameplay_keep/gameplay_keep.h"
#include "GanondorfTuning.h"
#include "GanondorfLegendLink.h"
#include "GanondorfRagdoll.h"
#include "ZweiMode.h"
extern PlayState* gPlayState;
void Player_PlayVoiceSfx(Player* player, u16 sfxId);
void Zwei_DrawWords(PlayState* play, const char* rank, s32 step, s32 rankT, const char* quip);
}

#define CVAR_ZWEI(v) CVAR_ENHANCEMENT("Zwei." v)
#define CVAR_GDF_ENABLED CVAR_ENHANCEMENT("PlayAsGanondorf.Enabled")
#define ANIM(name) ((LinkAnimationHeader*)(void*)(name))

namespace {

s32 Tune(const char* key, f32 def, s32 lo, s32 hi) {
    return CLAMP((s32)GdfTune(key, def), lo, hi);
}

bool Enabled() {
    return CVarGetInteger(CVAR_ZWEI("Enabled"), 1) != 0;
}

// Ganondorf's mode under Zwei: on while he's on Ganondorf's skeleton (Zwei.Rig, the default: Ganondorf's walks,
// runs and moves, Zwei's model, coat and posture), off for the old way (Zwei on Link's body, his own moves)
bool RigWanted() {
    return CVarGetInteger(CVAR_ZWEI("Rig"), 1) != 0;
}
void SuspendGanondorf() {
    if (!Enabled()) {
        return;
    }
    s32 want = RigWanted() ? 1 : 0;
    if (CVarGetInteger(CVAR_GDF_ENABLED, 1) != want) {
        CVarSetInteger(CVAR_GDF_ENABLED, want);
        Ship::Context::GetRawInstance()->GetWindow()->GetGui()->SaveConsoleVariablesNextFrame();
    }
}

// ---- His state ----

enum Move : u8 {
    ZM_NONE,
    // the chain, B after B
    ZM_JAB,
    ZM_CROSS,
    ZM_HOOK,
    ZM_UPPERCUT,
    ZM_SPIN,
    ZM_WHIP,
    ZM_FLYKNEE,
    ZM_EXECUTE,
    // on their own
    ZM_BACKKICK,
    ZM_KNEE,
    ZM_SWEEP,
};

struct ZweiState {
    Player* player = nullptr;
    u8 move = ZM_NONE;
    s16 t = 0;
    bool struck = false;  // (this move's blow is out: it lands once)
    Actor* foe = nullptr;
    s16 startYaw = 0;
    f32 y = 0.0f;         // flying knee: his height and climb, his own (pinned after the game's physics)
    f32 vy = 0.0f;
    bool pin = false;
    bool soft = false;    // coming down after a move in the air: no fall damage
    bool queued = false;  // B pressed during a blow: the chain goes on
    s16 stop = 0;         // hit-stop frames left
    Actor* npcHit[8] = {}; // (the NPCs this blow has hit: once each)
    s32 npcHits = 0;
    s16 slowT = 0;        // the execution: the world slowed
    s16 redT = 0;         // ... and the screen red
    s16 puffT = 0;        // ... and a long drag on the cigarette after
    s16 moveCd = 0;
    // the pistols' magazines (both, together) and the reload
    s16 ammo = -1;        // (-1: full, not counted yet)
    s16 reloadT = 0;
    s16 casingT = 0;      // a casing hitting the ground a moment after the shot
    // his voice, the screen's words
    s16 lastHealth = -1;
    s16 rankT = 0;        // the chain's rank on screen ("BRUTAL!")
    u8 rankStep = 0;
    // the battles: a room's foes all down, a quip
    bool inBattle = false;
    s16 battleT = 0;      // (frames since he last fought)
    s16 clearT = 0;       // counting down to the quip
    s16 quipT = 0;        // the quip on screen
    s8 quip = -1;
    u16 quipsUsed = 0;
    s16 quipCd = 0;
    // moving: his own jumps, wall kicks, dashes
    bool air = false;
    f32 airVx = 0.0f;
    f32 airVz = 0.0f;
    bool jumpHeld = false;
    bool wallSlide = false;
    bool wallTouch = false;
    s16 wallYaw = 0;
    bool flip = false;
    bool dashJump = false;
    s16 airT = 0;
    s16 airJumps = 0;
    s16 landT = 1000;
    u8 jumpChain = 0;
    s16 dashT = 0;
    s16 dashYaw = 0;
    // pistols
    u8 hand = 0;          // 0 left, 1 right: the next to fire
    s16 fireCd = 0;
    s16 rHeld = 0;
    s16 gunsOutT = 0;     // his pistols in his hands a while after a shot
    s16 recoilT[2] = {};  // each pistol's kick (for his body on Ganondorf's skeleton: the arm thrown up, his chest jolted)
    s16 smokeT = 0;
};
ZweiState sZ;
u32 sFilteredFrame = 0;   // the last frame his input was read (none: a cutscene has him)

// ---- Little things ----

void Anim(PlayState* play, Player* p, const char* anim, f32 speed = 1.0f, f32 morph = -3.0f) {
    LinkAnimationHeader* a = ANIM(anim);
    LinkAnimation_Change(play, &p->skelAnime, a, speed, 0.0f, (f32)Animation_GetLastFrame(a), (u8)ANIMMODE_ONCE,
                         morph);
}

void Sound(Player* p, u16 sfx) {
    Audio_PlayActorSound2(&p->actor, sfx);
}

void SoundAt(PlayState* play, Vec3f* at, u16 sfx) {
    SoundSource_PlaySfxAtFixedWorldPos(play, at, 20, sfx);
}

// One of his own sounds (zwei_sounds/), or the game's own if there's no file for it
void Sfx(Player* p, const char* name, f32 vol, u16 fallback) {
    if (!ZweiAudio_Play(name, vol * GdfTune("zwei.sfx_volume", 1.0f)) && (fallback != 0)) {
        Audio_PlayActorSound2(&p->actor, fallback);
    }
}

// His voice: zwei_sounds/voice_<kind>_N.wav if there are any (a gravelly man's, the author's own recordings or
// generated); if not, Link's own voice, pitched down and rougher. Kinds: attack, heavy, jump, hurt, land, taunt
enum Say : u8 { SAY_ATTACK, SAY_HEAVY, SAY_JUMP, SAY_HURT, SAY_LAND, SAY_TAUNT };
void Voice(Player* p, u8 kind) {
    static const char* kNames[] = { "voice_attack", "voice_heavy", "voice_jump", "voice_hurt", "voice_land",
                                    "voice_taunt" };
    static const u16 kLink[] = { NA_SE_VO_LI_SWORD_N, NA_SE_VO_LI_SWORD_L, NA_SE_VO_LI_AUTO_JUMP,
                                 NA_SE_VO_LI_DAMAGE_S, NA_SE_VO_LI_LASH, NA_SE_VO_LI_SWORD_L };
    if (GdfTune("zwei.voice", 1.0f) == 0.0f) {
        return;
    }
    if (ZweiAudio_PlayEx(kNames[kind], GdfTune("zwei.voice_volume", 1.0f), 1.0f, 1)) {
        return;
    }
    // (Link's, as deep and rough as it'll go)
    static f32 sFreq = 0.8f;
    static f32 sVol = 1.0f;
    static s8 sReverb = 0;
    sFreq = GdfTune("zwei.voice_pitch", 0.80f);
    sReverb = (s8)Tune("zwei.voice_reverb", 20.0f, 0, 127);
    Audio_PlaySfxGeneral(kLink[kind], &p->actor.projectedPos, 4, &sFreq, &sVol, &sReverb);
}

Vec3f AheadOf(Player* p, f32 up, f32 ahead, s16 turn = 0) {
    s16 yaw = (s16)(p->actor.shape.rot.y + turn);
    return { p->actor.world.pos.x + Math_SinS(yaw) * ahead, p->actor.world.pos.y + up,
             p->actor.world.pos.z + Math_CosS(yaw) * ahead };
}

void Face(Player* p, s16 yaw) {
    p->actor.shape.rot.y = p->actor.world.rot.y = p->yaw = yaw;
}

bool Grounded(Player* p) {
    return (p->actor.bgCheckFlags & BGCHECKFLAG_GROUND) != 0;
}

f32 FloorUnder(PlayState* play, Vec3f at, f32 up = 60.0f) {
    CollisionPoly* poly;
    s32 bgId;

    at.y += up;
    return BgCheck_EntityRaycastFloor3(&play->colCtx, &poly, &bgId, &at);
}

// A step of his along the ground: not through a wall, not off a ledge
void StepForward(PlayState* play, Player* p, s16 yaw, f32 step) {
    if (step <= 0.0f) {
        return;
    }
    CollisionPoly* poly;
    s32 bgId;
    Vec3f hit;
    Vec3f a = p->actor.world.pos;
    Vec3f b = { a.x + Math_SinS(yaw) * (step + 20.0f), a.y, a.z + Math_CosS(yaw) * (step + 20.0f) };

    a.y += 30.0f;
    b.y += 30.0f;
    if (BgCheck_EntityLineTest1(&play->colCtx, &a, &b, &hit, &poly, true, false, false, true, &bgId)) {
        return;
    }
    Vec3f to = { p->actor.world.pos.x + Math_SinS(yaw) * step, p->actor.world.pos.y,
                 p->actor.world.pos.z + Math_CosS(yaw) * step };
    f32 floorY = FloorUnder(play, to, 50.0f);
    if (Grounded(p) && ((floorY <= (BGCHECK_Y_MIN + 1.0f)) || (floorY < p->actor.world.pos.y - 60.0f))) {
        return;
    }
    p->actor.world.pos.x = to.x;
    p->actor.world.pos.z = to.z;
}

// ---- His foes ----

bool Hostile(Actor* a) {
    return (a != nullptr) && (a->update != nullptr) &&
           ((a->category == ACTORCAT_ENEMY) || (a->category == ACTORCAT_BOSS));
}

bool StillThere(PlayState* play, Actor* a) {
    if (a == nullptr) {
        return false;
    }
    for (s32 cat : { ACTORCAT_ENEMY, ACTORCAT_BOSS }) {
        for (Actor* it = play->actorCtx.actorLists[cat].head; it != nullptr; it = it->next) {
            if (it == a) {
                return it->update != nullptr;
            }
        }
    }
    return false;
}

// The one he's locked on to (any actor: a switch, an eye, a foe)
Actor* Targeted(Player* p) {
    Actor* f = p->focusActor;
    return ((f != nullptr) && (f->update != nullptr)) ? f : nullptr;
}

// ---- His blows ----

struct Strike {
    ColliderCylinder col;
    bool made = false;
};
Strike sBlow;

ColliderCylinderInit sStrikeInit = {
    { COLTYPE_NONE, AT_ON | AT_TYPE_PLAYER, AC_NONE, OC1_NONE, OC2_NONE, COLSHAPE_CYLINDER },
    { ELEMTYPE_UNK2, { DMG_SLASH_KOKIRI, 0x00, 0x01 }, { 0x00000000, 0x00, 0x00 }, TOUCH_ON | TOUCH_SFX_NORMAL,
      BUMP_NONE, OCELEM_NONE },
    { 30, 40, 0, { 0, 0, 0 } },
};

void StrikeAt(PlayState* play, Player* p, Strike& s, Vec3f at, f32 radius, f32 below, f32 above, u32 dmg, u8 damage) {
    if (!s.made) {
        Collider_InitCylinder(play, &s.col);
        s.made = true;
    }
    Collider_SetCylinder(play, &s.col, &p->actor, &sStrikeInit);
    s.col.info.toucher.dmgFlags = dmg;
    s.col.info.toucher.damage = damage;
    s.col.dim.radius = (s16)radius;
    s.col.dim.height = (s16)(below + above);
    s.col.dim.yShift = 0;
    s.col.dim.pos.x = (s16)at.x;
    s.col.dim.pos.y = (s16)(at.y - below);
    s.col.dim.pos.z = (s16)at.z;
    CollisionCheck_SetAT(play, &play->colChkCtx, &s.col.base);
}

// ---- The pistols ----

struct Bullet {
    bool on = false;
    Vec3f pos = { 0.0f, 0.0f, 0.0f };
    Vec3f vel = { 0.0f, 0.0f, 0.0f };
    s16 life = 0;
    bool armed = false;   // (its collider out last frame: a hit to read)
    ColliderQuad col;
    bool made = false;
};
constexpr s32 kBullets = 24;
Bullet sBullets[kBullets];

ColliderQuadInit sBulletInit = {
    { COLTYPE_NONE, AT_ON | AT_TYPE_PLAYER, AC_NONE, OC1_NONE, OC2_NONE, COLSHAPE_QUAD },
    { ELEMTYPE_UNK2, { DMG_ARROW_NORMAL, 0x00, 0x02 }, { 0x00000000, 0x00, 0x00 }, TOUCH_ON | TOUCH_NEAREST,
      BUMP_NONE, OCELEM_NONE },
    { { { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f } } },
};

void Spark(PlayState* play, Vec3f* at, u8 r, u8 g, u8 b, s16 scale, s16 life, Vec3f vel = { 0.0f, 0.0f, 0.0f },
           Vec3f accel = { 0.0f, 0.0f, 0.0f }) {
    Color_RGBA8 prim = { 255, 255, 230, 255 };
    Color_RGBA8 env = { r, g, b, 0 };

    EffectSsKiraKira_SpawnDispersed(play, at, &vel, &accel, &prim, &env, scale, life);
}

// The muzzle: a little ahead of the hand that fires (where it was drawn last), at his chest's height if unknown
Vec3f Muzzle(Player* p, u8 hand) {
    Vec3f drawn;
    if (Zwei_GetMuzzle(hand, &drawn)) {
        return drawn; // (the pistol's own muzzle, as drawn)
    }
    Vec3f h = p->bodyPartsPos[hand == 0 ? PLAYER_BODYPART_L_HAND : PLAYER_BODYPART_R_HAND];
    Vec3f chest = AheadOf(p, GdfTune("zwei.gun_height", 45.0f), 0.0f, 0);
    if ((Math_Vec3f_DistXYZ(&h, &chest) > 120.0f) || (h.y == 0.0f)) {
        // (not drawn yet: beside him, each hand its side)
        h = AheadOf(p, GdfTune("zwei.gun_height", 45.0f), 15.0f, (s16)(hand == 0 ? 0x4000 : -0x4000));
        h = { (h.x + chest.x) * 0.5f, h.y, (h.z + chest.z) * 0.5f };
    }
    f32 ahead = GdfTune("zwei.muzzle_ahead", 14.0f);
    s16 yaw = p->actor.shape.rot.y;
    return { h.x + Math_SinS(yaw) * ahead, h.y, h.z + Math_CosS(yaw) * ahead };
}

void Fire(PlayState* play, Player* p) {
    sZ.gunsOutT = (s16)Tune("zwei.guns_out", 60.0f, 0, 6000);
    u8 hand = sZ.hand;
    sZ.hand ^= 1;
    sZ.recoilT[hand] = (s16)Tune("zwei.rig.recoil_frames", 7.0f, 1, 60);
    Vec3f from = Muzzle(p, hand);
    f32 speed = GdfTune("zwei.bullet_speed", 70.0f);
    Actor* aim = Targeted(p);
    Vec3f dir;

    if (aim != nullptr) {
        // aimed: at the target's middle (its focus), and he turns to it
        Vec3f to = aim->focus.pos;
        Face(p, Actor_WorldYawTowardActor(&p->actor, aim));
        f32 dx = to.x - from.x, dy = to.y - from.y, dz = to.z - from.z;
        f32 d = sqrtf(dx * dx + dy * dy + dz * dz);
        if (d < 1.0f) {
            d = 1.0f;
        }
        dir = { dx / d, dy / d, dz / d };
    } else {
        s16 yaw = p->actor.shape.rot.y;
        dir = { Math_SinS(yaw), 0.0f, Math_CosS(yaw) };
    }
    // (a little spread, more in a burst)
    f32 spread = GdfTune((sZ.rHeld > 0) ? "zwei.burst_spread" : "zwei.spread", (sZ.rHeld > 0) ? 0.04f : 0.01f);
    dir.x += Rand_CenteredFloat(spread);
    dir.y += Rand_CenteredFloat(spread);
    dir.z += Rand_CenteredFloat(spread);

    for (Bullet& b : sBullets) {
        if (b.on) {
            continue;
        }
        b.on = true;
        b.armed = false;
        b.pos = from;
        b.vel = { dir.x * speed, dir.y * speed, dir.z * speed };
        b.life = (s16)Tune("zwei.bullet_life", 18.0f, 1, 120);
        break;
    }

    // the flash at the muzzle, a casing flicked out to the side, the shot
    for (s32 i = 0; i < 3; i++) {
        Vec3f v = { dir.x * 2.0f + Rand_CenteredFloat(1.0f), Rand_ZeroFloat(1.0f), dir.z * 2.0f + Rand_CenteredFloat(1.0f) };
        Spark(play, &from, 255, 150, 30, (s16)Tune("zwei.flash_scale", 1400.0f, 0, 10000), 4, v);
    }
    if (Tune("zwei.casings", 1.0f, 0, 1)) {
        s16 side = (s16)(p->actor.shape.rot.y + (hand == 0 ? 0x4000 : -0x4000));
        Vec3f v = { Math_SinS(side) * 2.5f, 3.5f, Math_CosS(side) * 2.5f };
        Vec3f g = { 0.0f, -0.6f, 0.0f };
        Spark(play, &from, 200, 160, 40, 500, 14, v, g);
    }
    // the shot: his own (meaty), or the game's stand-ins if the file's missing
    if (!ZweiAudio_Play("gunshot", GdfTune("zwei.gun_volume", 1.0f) * GdfTune("zwei.sfx_volume", 1.0f))) {
        Sound(p, (u16)Tune("zwei.gun_sfx", (f32)NA_SE_IT_SLING_SHOT, 0, 0xFFFF));
        if (Tune("zwei.gun_sfx2", (f32)NA_SE_IT_SHIELD_REFLECT_SW, 0, 0xFFFF) != 0) {
            Sound(p, (u16)Tune("zwei.gun_sfx2", (f32)NA_SE_IT_SHIELD_REFLECT_SW, 0, 0xFFFF));
        }
    }
    sZ.casingT = (s16)Tune("zwei.casing_delay", 9.0f, 0, 120);
    // a kick back from it (a step, if he's standing: the chaos of it)
    if (Grounded(p) && (sZ.move == ZM_NONE)) {
        StepForward(play, p, (s16)(p->actor.shape.rot.y + 0x8000), GdfTune("zwei.recoil_step", 1.5f));
    }
    Actor_RequestQuakeAndRumble(&p->actor, play, (s16)Tune("zwei.gun_shake", 1.0f, 0, 20), 3);
    // the magazine: empty, a reload
    s16 mag = (s16)Tune("zwei.magazine", 16.0f, 1, 999);
    if (sZ.ammo < 0) {
        sZ.ammo = mag;
    }
    if (--sZ.ammo <= 0) {
        sZ.ammo = mag;
        sZ.reloadT = (s16)Tune("zwei.reload_frames", 26.0f, 0, 600);
        Sfx(p, "reload", 1.0f, NA_SE_IT_SHIELD_REFLECT_SW);
    }
}

Vec3f Norm3(Vec3f v) {
    f32 l = sqrtf(v.x * v.x + v.y * v.y + v.z * v.z);
    return (l > 0.001f) ? Vec3f{ v.x / l, v.y / l, v.z / l } : Vec3f{ 0.0f, 0.0f, 1.0f };
}

void Blood(PlayState* play, Vec3f at, Vec3f dir, s32 drops, f32 force);

void Impact(PlayState* play, Vec3f* at, bool wall) {
    EffectSsHitMark_SpawnFixedScale(play, wall ? 3 : 0, at); // (3 the metal spark, 0 the white flash)
    if (wall) {
        SoundAt(play, at, (u16)Tune("zwei.ricochet_sfx", (f32)NA_SE_IT_ARROW_STICK_OBJ, 0, 0xFFFF));
    }
}

void UpdateBullets(PlayState* play, Player* p) {
    for (Bullet& b : sBullets) {
        if (!b.on) {
            continue;
        }
        if (!b.made) {
            Collider_InitQuad(play, &b.col);
            b.made = true;
        }
        // it struck something last frame: gone
        if (b.armed && (b.col.base.atFlags & AT_HIT)) {
            sZ.battleT = 0;
            sZ.inBattle = true;
            if (b.col.base.at != nullptr) {
                Vec3f dir = Norm3(b.vel);
                Blood(play, b.pos, dir, (s32)GdfTune("zwei.bullet_blood", 10.0f), 5.0f);
            }
            Impact(play, &b.pos, false);
            b.on = false;
            continue;
        }
        Vec3f from = b.pos;
        Vec3f to = { from.x + b.vel.x, from.y + b.vel.y, from.z + b.vel.z };
        CollisionPoly* poly;
        s32 bgId;
        Vec3f hit;
        bool wall = BgCheck_EntityLineTest1(&play->colCtx, &from, &to, &hit, &poly, true, true, true, true, &bgId);
        if (wall) {
            to = hit;
        }
        // its collider: the stretch it covers this frame (thin, upright and flat across it)
        f32 w = GdfTune("zwei.bullet_width", 6.0f);
        Vec3f a = { from.x, from.y + w, from.z };
        Vec3f c = { from.x, from.y - w, from.z };
        Vec3f bb = { to.x, to.y + w, to.z };
        Vec3f d = { to.x, to.y - w, to.z };
        Collider_SetQuad(play, &b.col, &p->actor, &sBulletInit);
        b.col.info.toucher.damage = (u8)Tune("zwei.bullet_damage", 1.0f, 0, 255);
        b.col.info.toucher.dmgFlags = (u32)Tune("zwei.bullet_dmgflags", (f32)DMG_ARROW_NORMAL, 0, 0x7FFFFFFF);
        Collider_SetQuadVertices(&b.col, &a, &c, &bb, &d);
        Collider_ResetQuadAT(play, &b.col.base);
        CollisionCheck_SetAT(play, &play->colChkCtx, &b.col.base);
        b.armed = true;

        // its streak
        for (s32 i = 1; i <= 2; i++) {
            f32 u = (f32)i / 2.0f;
            Vec3f at = { from.x + (to.x - from.x) * u, from.y + (to.y - from.y) * u, from.z + (to.z - from.z) * u };
            Spark(play, &at, 255, 200, 80, (s16)Tune("zwei.tracer_scale", 450.0f, 0, 10000), 3);
        }
        b.pos = to;
        if (wall) {
            Impact(play, &hit, true);
            b.on = false;
            continue;
        }
        if (--b.life <= 0) {
            b.on = false;
        }
    }
}

// ---- The kickboxing: an eight-blow chain on B, as far as B is pressed ----
//
// Each press of B while a blow is under way queues the next; let it go and the chain ends where it is:
//   1 jab   2 cross   3 hook   4 uppercut (up off their feet)   5 spinning roundhouse (all round him)
//   6 pistol-whip, both barrels point blank   7 flying knee   8 the execution: up, and down on them heel first,
//   the ground bursting, the world slowed, the screen red
// Every blow lands on monsters (as the game's own blows do) and on NPCs, the green-target folk, alike (his own: blood,
// knocked back, launched; the execution throws them, ragdolled, and with zwei.kill_npcs on, they don't get up).
// Blood on every hit, hit-stop, the screen shaking harder down the chain.

struct MoveDef {
    const char* anim;
    const char* key;      // its tuning keys: zwei.<key>_damage, _hit (the frame it lands), _len, _reach, _step...
    f32 damage;
    s16 hit;
    s16 len;
    f32 reach;
    f32 height;           // where it lands: so high on them
    f32 step;             // how far he steps in, a frame, up to the blow
    u32 dmg;
    u16 voice;
    u16 swish;
    s16 blood;            // drops of blood a hit
    s16 stop;             // hit-stop frames
    s16 shake;            // the screen's shake
    f32 push;             // how hard an NPC is knocked back (up, for the uppercut)
    bool aoe;             // all round him, not just ahead
};

const MoveDef sMoves[] = {
    {},
    { gPlayerAnim_link_fighter_pierce_kiru, "jab", 1.0f, 3, 10, 45.0f, 45.0f, 5.0f, DMG_SLASH_KOKIRI, 0,
      NA_SE_IT_SWORD_SWING, 8, 2, 1, 4.0f, false },
    { gPlayerAnim_link_fighter_normal_kiru, "cross", 1.0f, 4, 11, 50.0f, 45.0f, 5.0f, DMG_SLASH_KOKIRI,
      NA_SE_VO_LI_SWORD_N, NA_SE_IT_SWORD_SWING, 10, 2, 1, 5.0f, false },
    { gPlayerAnim_link_fighter_Lside_kiru, "hook", 2.0f, 5, 13, 50.0f, 45.0f, 4.0f, DMG_SLASH_MASTER, 0,
      NA_SE_IT_SWORD_SWING_HARD, 16, 3, 2, 7.0f, false },
    { gPlayerAnim_link_fighter_Rside_kiru, "uppercut", 2.0f, 5, 15, 45.0f, 40.0f, 4.0f, DMG_JUMP_MASTER,
      NA_SE_VO_LI_SWORD_L, NA_SE_IT_SWORD_SWING_HARD, 22, 4, 3, 10.0f, false },
    { gPlayerAnim_link_fighter_turn_kiruR, "spin", 3.0f, 8, 18, 0.0f, 40.0f, 2.0f, DMG_JUMP_MASTER,
      NA_SE_VO_LI_SWORD_L, NA_SE_IT_HAMMER_SWING, 18, 4, 3, 9.0f, true },
    { gPlayerAnim_link_fighter_Lside_kiru, "whip", 2.0f, 4, 22, 45.0f, 45.0f, 4.0f, DMG_HAMMER_SWING, 0,
      NA_SE_IT_SWORD_SWING_HARD, 20, 3, 3, 8.0f, false },
    { gPlayerAnim_link_fighter_jump_kiru_finsh, "flyknee", 4.0f, 7, 22, 50.0f, 40.0f, 9.0f, DMG_JUMP_MASTER,
      NA_SE_VO_LI_SWORD_L, NA_SE_IT_SWORD_SWING_HARD, 28, 5, 4, 11.0f, false },
    { gPlayerAnim_link_fighter_Lpower_jump_kiru, "execute", 10.0f, 18, 42, 0.0f, 30.0f, 0.0f, DMG_HAMMER_JUMP,
      NA_SE_VO_LI_SWORD_L, NA_SE_IT_HAMMER_SWING, 60, 8, 8, 16.0f, true },
    // (outside the chain)
    { gPlayerAnim_link_fighter_turn_kiruR, "backkick", 4.0f, 10, 22, 60.0f, 40.0f, 2.0f, DMG_JUMP_MASTER,
      NA_SE_VO_LI_SWORD_L, NA_SE_IT_HAMMER_SWING, 20, 4, 3, 10.0f, false },
    { gPlayerAnim_link_fighter_jump_kiru_finsh, "knee", 4.0f, 6, 24, 50.0f, 35.0f, 9.0f, DMG_JUMP_MASTER,
      NA_SE_VO_LI_SWORD_L, NA_SE_IT_SWORD_SWING_HARD, 22, 4, 3, 9.0f, false },
    { gPlayerAnim_link_fighter_Rside_kiru, "sweep", 2.0f, 6, 18, 55.0f, 5.0f, 2.0f, DMG_HAMMER_SWING,
      NA_SE_VO_LI_SWORD_N, NA_SE_IT_HAMMER_SWING, 14, 3, 2, 6.0f, false },
};

f32 MoveTune(u8 move, const char* what, f32 def) {
    char key[64];
    snprintf(key, sizeof(key), "zwei.%s_%s", sMoves[move].key, what);
    return GdfTune(key, def);
}

bool Busy(PlayState* play, Player* p) {
    return (p->stateFlags1 &
            (PLAYER_STATE1_LOADING | PLAYER_STATE1_TALKING | PLAYER_STATE1_DEAD | PLAYER_STATE1_GETTING_ITEM |
             PLAYER_STATE1_CARRYING_ACTOR | PLAYER_STATE1_HANGING_OFF_LEDGE | PLAYER_STATE1_CLIMBING_LEDGE |
             PLAYER_STATE1_FIRST_PERSON | PLAYER_STATE1_CLIMBING_LADDER | PLAYER_STATE1_ON_HORSE |
             PLAYER_STATE1_DAMAGED | PLAYER_STATE1_IN_WATER | PLAYER_STATE1_IN_ITEM_CS | PLAYER_STATE1_IN_CUTSCENE |
             PLAYER_STATE1_HOOKSHOT_FALLING | PLAYER_STATE1_READY_TO_FIRE | PLAYER_STATE1_SWINGING_BOTTLE)) ||
           (p->stateFlags2 & (PLAYER_STATE2_GRABBED_BY_ENEMY | PLAYER_STATE2_FROZEN | PLAYER_STATE2_CRAWLING |
                              PLAYER_STATE2_UNDERWATER | PLAYER_STATE2_OCARINA_PLAYING)) ||
           (p->stateFlags3 & PLAYER_STATE3_FLYING_WITH_HOOKSHOT) || (p->heldActor != nullptr) ||
           (p->csAction != 0) || (gSaveContext.health <= 0) || Player_InCsMode(play) ||
           (play->transitionTrigger != TRANS_TRIGGER_OFF) || (play->msgCtx.msgMode != MSGMODE_NONE) ||
           (p->actor.parent != nullptr);
}

// Empty hands: no sword out for a punch (Zwei has none)
void HandsFree(Player* p) {
    if (p->heldItemAction != PLAYER_IA_NONE) {
        p->itemAction = p->heldItemAction = PLAYER_IA_NONE;
        Player_SetModelGroup(p, Player_ActionToModelGroup(p, PLAYER_IA_NONE));
    }
}

// ---- Blood ----

void Blood(PlayState* play, Vec3f at, Vec3f dir, s32 drops, f32 force) {
    static Color_RGBA8 prim = { 170, 0, 0, 255 };
    static Color_RGBA8 env = { 70, 0, 0, 255 };
    Vec3f accel = { 0.0f, -0.9f, 0.0f };
    drops = (s32)(drops * GdfTune("zwei.gore", 1.0f));
    for (s32 i = 0; i < drops; i++) {
        Vec3f vel = { dir.x * force * Rand_ZeroFloat(1.2f) + Rand_CenteredFloat(force * 0.9f),
                      Rand_ZeroFloat(force * 0.8f) + 1.5f,
                      dir.z * force * Rand_ZeroFloat(1.2f) + Rand_CenteredFloat(force * 0.9f) };
        EffectSsDtBubble_SpawnCustomColor(play, &at, &vel, &accel, &prim, &env, (s16)(Rand_ZeroFloat(40.0f) + 30.0f),
                                          (s16)(Rand_ZeroFloat(12.0f) + 16.0f), false);
    }
}

// A pool of it, where they are
void BloodPool(PlayState* play, Vec3f at, s32 drops, f32 spread) {
    static Color_RGBA8 prim = { 150, 0, 0, 255 };
    static Color_RGBA8 env = { 60, 0, 0, 255 };
    Vec3f zero = { 0.0f, 0.0f, 0.0f };
    drops = (s32)(drops * GdfTune("zwei.gore", 1.0f));
    for (s32 i = 0; i < drops; i++) {
        Vec3f pos = { at.x + Rand_CenteredFloat(spread), at.y + 1.0f, at.z + Rand_CenteredFloat(spread) };
        Vec3f slow = { Rand_CenteredFloat(1.5f), 0.0f, Rand_CenteredFloat(1.5f) };
        EffectSsDtBubble_SpawnCustomColor(play, &pos, &slow, &zero, &prim, &env, (s16)(Rand_ZeroFloat(60.0f) + 80.0f),
                                          60, false);
    }
}

// A big red burst (the execution, a kill)
void BloodBurst(PlayState* play, Vec3f at) {
    Vec3f zero = { 0.0f, 0.0f, 0.0f };
    EffectSsDeadDb_Spawn(play, &at, &zero, &zero, 160, 0, 170, 0, 0, 255, 90, 0, 0, 1, 9, false);
}

// ---- NPCs: his own blows on them (the game gives them none) ----

struct Launch {
    Actor* actor = nullptr;
    s16 scene = -1;
    s16 timer = 0;
    u8 state = 0;   // 1 flying, 2 down
    bool landed = false;
    bool dies = false;
};
constexpr s32 kLaunchSlots = 3; // (ragdoll slots 1-3: Ganondorf's fists' own, his systems are off here)
Launch sLaunch[kLaunchSlots];

struct Push {
    Actor* actor = nullptr;
    Vec3f vel = { 0.0f, 0.0f, 0.0f };
    s16 t = 0;
};
Push sPush[8];

bool NpcAlive(PlayState* play, Actor* a) {
    for (Actor* it = play->actorCtx.actorLists[ACTORCAT_NPC].head; it != nullptr; it = it->next) {
        if (it == a) {
            return it->update != nullptr;
        }
    }
    return false;
}

bool Launched(Actor* a) {
    for (const Launch& l : sLaunch) {
        if ((l.state != 0) && (l.actor == a)) {
            return true;
        }
    }
    return false;
}

void KnockNpc(Actor* a, Vec3f vel) {
    Push* slot = &sPush[0];
    for (Push& p : sPush) {
        if ((p.actor == a) || (p.t <= 0)) {
            slot = &p;
            break;
        }
    }
    slot->actor = a;
    slot->vel = vel;
    slot->t = 10;
}

void LaunchNpc(PlayState* play, Actor* a, Vec3f vel, bool dies) {
    if (Launched(a) || (GdfTune("zwei.ragdolls", 1.0f) == 0.0f)) {
        KnockNpc(a, vel);
        return;
    }
    for (s32 i = 0; i < kLaunchSlots; i++) {
        Launch& l = sLaunch[i];
        if (l.state != 0) {
            continue;
        }
        l = Launch();
        l.actor = a;
        l.scene = play->sceneNum;
        l.state = 1;
        l.dies = dies;
        GdfRagdoll_BeginSlot(i + 1, a, &vel);
        return;
    }
    KnockNpc(a, vel);
}

void KillNpc(PlayState* play, Actor* a) {
    Vec3f mid = { a->world.pos.x, (a->world.pos.y + MAX(a->focus.pos.y, a->world.pos.y + 30.0f)) * 0.5f,
                  a->world.pos.z };
    Vec3f up = { 0.0f, 0.0f, 0.0f };
    Blood(play, mid, up, 40, 8.0f);
    BloodBurst(play, mid);
    BloodPool(play, a->world.pos, 14, 40.0f);
    SoundSource_PlaySfxAtFixedWorldPos(play, &mid, 40, NA_SE_EN_EXTINCT);
    Actor_Kill(a);
}

void UpdateNpcs(PlayState* play) {
    for (Push& p : sPush) {
        if (p.t <= 0) {
            continue;
        }
        p.t--;
        if (!NpcAlive(play, p.actor) || Launched(p.actor)) {
            p.t = 0;
            continue;
        }
        p.actor->world.pos.x += p.vel.x;
        p.actor->world.pos.z += p.vel.z;
        p.vel.x *= 0.75f;
        p.vel.z *= 0.75f;
    }
    for (s32 i = 0; i < kLaunchSlots; i++) {
        Launch& l = sLaunch[i];
        Actor* a = l.actor;
        if (l.state == 0) {
            continue;
        }
        bool alive = (l.scene == play->sceneNum) && NpcAlive(play, a);
        if (!alive || (GdfRagdoll_StateSlot(i + 1, a) == 0)) {
            if (alive) {
                a->freezeTimer = 0;
            }
            GdfRagdoll_CancelSlot(i + 1);
            l = Launch();
            continue;
        }
        if (GdfRagdoll_StateSlot(i + 1, a) == 3) {
            continue; // (getting up)
        }
        a->freezeTimer = 2;
        l.timer++;
        if (GdfRagdoll_StateSlot(i + 1, a) == 1) {
            GdfRagdoll_StepSlot(play, i + 1);
            continue;
        }
        if (GdfRagdoll_StepSlot(play, i + 1)) {
            // (down hard: a splash of it)
            GdfRagdoll_AnchorSlot(play, i + 1, &a->world.pos);
            BloodPool(play, a->world.pos, 8, 30.0f);
            Actor_RequestQuakeAndRumble(a, play, 2, 4);
            l.landed = true;
        }
        GdfRagdoll_AnchorSlot(play, i + 1, &a->world.pos);
        a->shape.rot.x = a->world.rot.x = 0;
        a->shape.rot.z = a->world.rot.z = 0;
        a->velocity = { 0.0f, 0.0f, 0.0f };
        a->speedXZ = 0.0f;
        a->prevPos = a->world.pos;
        a->focus.pos = a->world.pos;
        if (l.state == 1) {
            if (((l.timer > 20) && (GdfRagdoll_MaxSpeedSlot(i + 1) < 0.8f)) || (l.timer > 90)) {
                if (l.dies && (GdfTune("zwei.kill_npcs", 1.0f) != 0.0f)) {
                    GdfRagdoll_CancelSlot(i + 1);
                    KillNpc(play, a);
                    l = Launch();
                    continue;
                }
                l.state = 2;
                l.timer = 0;
            }
        } else if (l.timer >= (s16)Tune("zwei.npc_down", 60.0f, 1, 6000)) {
            Actor_SpawnFloorDustRing(play, a, &a->world.pos, 20.0f, 6, 3.0f, 300, 15, false);
            a->freezeTimer = 0;
            GdfRagdoll_GetUpSlot(i + 1);
        }
    }
}

// The green-target folk in a blow's reach: NPCs, and whatever non-hostile he's locked on to
bool IsNpcTarget(Player* p, Actor* a) {
    if ((a == nullptr) || (a->update == nullptr) || (a == &p->actor)) {
        return false;
    }
    return (a->category == ACTORCAT_NPC);
}

// ---- The blows ----

void StartMove(PlayState* play, Player* p, u8 move) {
    const MoveDef& m = sMoves[move];

    sZ.move = move;
    sZ.t = 0;
    sZ.struck = false;
    sZ.pin = false;
    sZ.stop = 0;
    sZ.queued = false;
    sZ.npcHits = 0;
    sZ.foe = Targeted(p);
    if ((sZ.foe == nullptr) || !(Hostile(sZ.foe) || IsNpcTarget(p, sZ.foe))) {
        // (none locked on: the nearest in reach, in front first)
        sZ.foe = nullptr;
        f32 best = GdfTune("zwei.magnet_range", 160.0f);
        for (s32 cat : { ACTORCAT_ENEMY, ACTORCAT_BOSS, ACTORCAT_NPC }) {
            for (Actor* a = play->actorCtx.actorLists[cat].head; a != nullptr; a = a->next) {
                if ((a->update == nullptr) || ((cat != ACTORCAT_NPC) && !Hostile(a))) {
                    continue;
                }
                f32 d = Actor_WorldDistXZToActor(&p->actor, a);
                s16 off = (s16)(Actor_WorldYawTowardActor(&p->actor, a) - p->actor.shape.rot.y);
                d *= (ABS(off) < 0x3000) ? 1.0f : 1.8f;
                if (d < best) {
                    best = d;
                    sZ.foe = a;
                }
            }
        }
    }
    if (sZ.foe != nullptr) {
        Face(p, Actor_WorldYawTowardActor(&p->actor, sZ.foe));
    }
    sZ.startYaw = p->actor.shape.rot.y;
    p->linearVelocity = 0.0f;
    p->actor.speedXZ = 0.0f;
    p->meleeWeaponState = 0;
    p->stateFlags1 &= ~(PLAYER_STATE1_SHIELDING | PLAYER_STATE1_JUMPING | PLAYER_STATE1_FREEFALL);
    p->stateFlags2 &= ~(PLAYER_STATE2_HOPPING | PLAYER_STATE2_SPIN_ATTACKING | PLAYER_STATE2_SWORD_LUNGE);
    p->stateFlags3 |= PLAYER_STATE3_PAUSE_ACTION_FUNC;
    HandsFree(p);
    Anim(play, p, m.anim, MoveTune(move, "anim_speed", 1.0f));
    // his grunt: a light one on most blows, a heavy one on the big ones (not every blow: he's not a talker)
    if ((m.voice != 0) || (Rand_ZeroOne() < GdfTune("zwei.grunt_chance", 0.35f))) {
        Voice(p, (m.stop >= 4) ? SAY_HEAVY : SAY_ATTACK);
    }
    sZ.y = p->actor.world.pos.y;
    if ((move == ZM_KNEE) || (move == ZM_FLYKNEE)) {
        sZ.vy = MoveTune(move, "lift", 7.0f);
        sZ.pin = true;
    } else if (move == ZM_EXECUTE) {
        sZ.vy = MoveTune(move, "lift", 11.0f);
        sZ.pin = true;
    } else if (move == ZM_UPPERCUT) {
        sZ.vy = MoveTune(move, "lift", 4.0f);
        sZ.pin = true;
    } else if (move == ZM_WHIP) {
        sZ.gunsOutT = (s16)Tune("zwei.guns_out", 60.0f, 0, 6000);
    }
}

void EndMove(PlayState* play, Player* p) {
    sZ.move = ZM_NONE;
    sZ.pin = false;
    sZ.moveCd = (s16)Tune("zwei.move_wait", 1.0f, 0, 600);
    p->stateFlags3 &= ~PLAYER_STATE3_PAUSE_ACTION_FUNC;
    p->actor.velocity.y = 0.0f;
    p->fallStartHeight = (s16)p->actor.world.pos.y;
    p->fallDistance = 0;
    if (!Grounded(p)) {
        sZ.soft = true;
    }
    play->func_11D54(p, play); // (back to standing ready)
}

// A hit landed (on a monster or an NPC): blood, hit-stop, the shake; the NPCs knocked about
void Connect(PlayState* play, Player* p, Actor* a, const MoveDef& m) {
    Vec3f at = { a->world.pos.x, (a->world.pos.y + MAX(a->focus.pos.y, a->world.pos.y + 20.0f)) * 0.5f,
                 a->world.pos.z };
    s16 away = Actor_WorldYawTowardActor(&p->actor, a);
    Vec3f dir = { Math_SinS(away), 0.0f, Math_CosS(away) };

    Blood(play, at, dir, m.blood, 4.0f + m.push * 0.4f);
    if (m.blood >= 20) {
        BloodPool(play, a->world.pos, m.blood / 5, 25.0f);
    }
    EffectSsHitMark_SpawnFixedScale(play, 0, &at);
    if (m.stop >= 4) {
        Sfx(p, "heavy", 1.0f, NA_SE_IT_HAMMER_HIT);
    } else {
        Sfx(p, "punch", 1.0f, NA_SE_PL_BODY_HIT);
    }
    if (m.blood >= 16) {
        Sfx(p, "gore", 0.8f, 0);
    }
    // the chain's rank, on screen
    if ((sZ.move >= ZM_JAB) && (sZ.move <= ZM_EXECUTE)) {
        sZ.rankStep = sZ.move;
        sZ.rankT = (s16)Tune("zwei.rank_frames", 70.0f, 0, 600);
    }
    sZ.battleT = 0;
    sZ.inBattle = true;
    sZ.stop = MAX(sZ.stop, (s16)(m.stop * GdfTune("zwei.hitstop", 1.0f)));
    a->freezeTimer = MAX(a->freezeTimer, sZ.stop);
    Actor_RequestQuakeAndRumble(&p->actor, play, m.shake, 4 + m.shake);
    Rumble_Request(0.0f, (u8)MIN(80 + m.shake * 20, 255), (u8)(4 + m.shake), 40);
}

void HitNpcs(PlayState* play, Player* p, Vec3f at, f32 radius, const MoveDef& m) {
    for (Actor* a = play->actorCtx.actorLists[ACTORCAT_NPC].head; a != nullptr; a = a->next) {
        if (!IsNpcTarget(p, a) || (sZ.npcHits >= 8)) {
            continue;
        }
        bool already = false;
        for (s32 i = 0; i < sZ.npcHits; i++) {
            already = already || (sZ.npcHit[i] == a);
        }
        f32 dx = a->world.pos.x - at.x, dz = a->world.pos.z - at.z;
        if (already || (sqrtf(dx * dx + dz * dz) > radius + 20.0f) || (fabsf(a->world.pos.y - p->actor.world.pos.y) > 90.0f)) {
            continue;
        }
        sZ.npcHit[sZ.npcHits++] = a;
        Connect(play, p, a, m);
        s16 away = Actor_WorldYawTowardActor(&p->actor, a);
        f32 push = m.push * GdfTune("zwei.npc_push", 1.0f);
        Vec3f vel = { Math_SinS(away) * push, 0.0f, Math_CosS(away) * push };
        if (sZ.move == ZM_EXECUTE) {
            vel.y = push * 0.9f;
            LaunchNpc(play, a, vel, true);
        } else if ((sZ.move == ZM_UPPERCUT) || (sZ.move == ZM_FLYKNEE) || (sZ.move == ZM_SPIN)) {
            vel.y = (sZ.move == ZM_UPPERCUT) ? push * 1.1f : push * 0.5f;
            LaunchNpc(play, a, vel, false);
        } else {
            KnockNpc(a, vel);
        }
    }
}

void RunMove(PlayState* play, Player* p) {
    const MoveDef& m = sMoves[sZ.move];

    p->stateFlags3 |= PLAYER_STATE3_PAUSE_ACTION_FUNC;
    p->linearVelocity = 0.0f;
    p->actor.speedXZ = 0.0f;
    p->actor.velocity.y = 0.0f;

    // a blow of his landed on a monster last frame: the hit's weight
    if (sBlow.made && (sBlow.col.base.atFlags & AT_HIT) && (sBlow.col.base.at != nullptr)) {
        Actor* hit = sBlow.col.base.at;
        sBlow.col.base.atFlags &= ~AT_HIT;
        Connect(play, p, hit, m);
    }
    // hit-stop: everything holds a moment
    if (sZ.stop > 0) {
        sZ.stop--;
        return;
    }

    s16 t = sZ.t++;
    s16 hit = (s16)MoveTune(sZ.move, "hit", m.hit);
    s16 len = (s16)MoveTune(sZ.move, "len", m.len);
    LinkAnimation_Update(play, &p->skelAnime);

    // the turns: the spin a whole one, the back kick a whole one
    if ((sZ.move == ZM_BACKKICK) || (sZ.move == ZM_SPIN)) {
        f32 u = MIN((f32)t / MAX(hit, (s16)1), 1.0f);
        Face(p, (s16)(sZ.startYaw + (s16)(u * 65535.0f)));
    }
    // stepping in, up to the blow (to the foe, not through him)
    if (t < hit) {
        f32 step = MoveTune(sZ.move, "step", m.step);
        if ((sZ.foe != nullptr) && (sZ.foe->update != nullptr)) {
            f32 d = Actor_WorldDistXZToActor(&p->actor, sZ.foe);
            step = MIN(step, MAX(d - GdfTune("zwei.contact", 38.0f), 0.0f));
        }
        StepForward(play, p, p->actor.shape.rot.y, step);
    }
    // in the air: his own arc (the knees, the uppercut's hop, the execution's leap and fall)
    if (sZ.pin) {
        f32 g = (sZ.move == ZM_EXECUTE) ? ((t < hit - 6) ? 0.9f : 4.0f) : GdfTune("zwei.knee_gravity", 1.0f);
        if ((sZ.move == ZM_EXECUTE) && (t == hit - 6)) {
            sZ.vy = MIN(sZ.vy, -4.0f);
            Anim(play, p, gPlayerAnim_link_fighter_jump_kiru_finsh, 1.0f);
        }
        sZ.vy -= g;
        sZ.y += sZ.vy;
        f32 floorY = FloorUnder(play, p->actor.world.pos, 40.0f);
        if ((sZ.vy < 0.0f) && (floorY > (BGCHECK_Y_MIN + 1.0f)) && (sZ.y <= floorY)) {
            sZ.y = floorY;
            sZ.pin = false;
            if ((sZ.move == ZM_KNEE) || (sZ.move == ZM_FLYKNEE)) {
                p->actor.world.pos.y = floorY;
                if (t >= hit) {
                    EndMove(play, p);
                    return;
                }
            }
        }
        p->actor.world.pos.y = sZ.y;
    }
    if (t == hit - 1) {
        Sfx(p, "whoosh", 0.7f, m.swish);
    }

    // the blow: out for a couple of frames, where his fist (foot, knee, heel) lands; or all round him
    s16 active = (s16)Tune("zwei.active_frames", 2.0f, 1, 10);
    if ((t >= hit) && (t < hit + active)) {
        f32 reach = MoveTune(sZ.move, "reach", m.reach);
        Vec3f at = m.aoe ? p->actor.world.pos : AheadOf(p, 0.0f, reach);
        f32 radius = m.aoe ? MoveTune(sZ.move, "radius", (sZ.move == ZM_EXECUTE) ? 110.0f : 80.0f)
                           : GdfTune("zwei.blow_radius", 35.0f);
        f32 h = MoveTune(sZ.move, "height", m.height);
        StrikeAt(play, p, sBlow, at, radius, 30.0f - MIN(h, 30.0f), h + 50.0f, m.dmg,
                 (u8)CLAMP((s32)MoveTune(sZ.move, "damage", m.damage), 0, 255));
        HitNpcs(play, p, at, radius, m);

        if (t == hit) {
            if (sZ.move == ZM_SWEEP) {
                for (s32 i = 0; i < 6; i++) {
                    Color_RGBA8 prim = { 170, 150, 120, 255 };
                    Color_RGBA8 env = { 110, 95, 70, 255 };
                    Vec3f d = AheadOf(p, 2.0f, 30.0f + Rand_ZeroFloat(30.0f), (s16)Rand_CenteredFloat(0x4000));
                    Vec3f v = { Rand_CenteredFloat(1.5f), 0.6f, Rand_CenteredFloat(1.5f) };
                    Vec3f a = { 0.0f, 0.05f, 0.0f };
                    EffectSsDust_Spawn(play, 0, &d, &v, &a, &prim, &env, 40, 10, 14, 0);
                }
            }
            if (sZ.move == ZM_EXECUTE) {
                // down on them: the ground bursts, the world slows, the screen goes red
                Vec3f ground = p->actor.world.pos;
                Actor_SpawnFloorDustRing(play, &p->actor, &ground, 60.0f, 14, 6.0f, 400, 20, true);
                Color_RGBA8 prim = { 255, 255, 255, 255 };
                Color_RGBA8 env = { 200, 20, 20, 255 };
                Vec3f zero = { 0.0f, 0.0f, 0.0f };
                EffectSsBlast_Spawn(play, &ground, &zero, &zero, &prim, &env, 300, 300, 35, 10);
                Sfx(p, "slam", 1.0f, NA_SE_IT_BOMB_EXPLOSION);
                Actor_RequestQuakeAndRumble(&p->actor, play, 10, 16);
                sZ.slowT = (s16)Tune("zwei.execute_slow", 40.0f, 0, 600);
                sZ.redT = (s16)Tune("zwei.execute_red", 14.0f, 0, 600);
            }
        }
    }
    // the pistol-whip's follow-up: both barrels, point blank, one after the other
    if ((sZ.move == ZM_WHIP) && ((t == hit + 5) || (t == hit + 9))) {
        Fire(play, p);
        if (sZ.foe != nullptr) {
            Vec3f at = sZ.foe->focus.pos;
            Vec3f dir = { Math_SinS(p->actor.shape.rot.y), 0.0f, Math_CosS(p->actor.shape.rot.y) };
            Blood(play, at, dir, 14, 7.0f);
        }
    }
    // the next blow, if B was pressed for it
    if ((t >= MAX(hit + 1, (s16)(len - (s16)Tune("zwei.chain_early", 4.0f, 0, 60)))) && sZ.queued &&
        (sZ.move >= ZM_JAB) && (sZ.move < ZM_EXECUTE) && !sZ.pin) {
        u8 next = (u8)(sZ.move + 1);
        StartMove(play, p, next);
        return;
    }
    if (t >= len) {
        if (sZ.move == ZM_EXECUTE) {
            // the cool-down: a long drag on the cigarette
            sZ.puffT = 1;
        }
        EndMove(play, p);
    }
}

// ---- Reading his moves ----

// The stick, as a way in the world (the camera's), and how far it's pushed
s16 StickYaw(PlayState* play, Input* input, f32* mag) {
    f32 x = (f32)input->rel.stick_x, y = (f32)input->rel.stick_y;
    *mag = sqrtf(x * x + y * y);
    return (s16)(Camera_GetInputDirYaw(GET_ACTIVE_CAM(play)) + Math_Atan2S(y, -x));
}

void ReadMoves(PlayState* play, Player* p, Input* input) {
    bool bPress = CHECK_BTN_ALL(input->press.button, BTN_B);
    bool lHeld = CHECK_BTN_ALL(input->cur.button, BTN_L);
    bool rHeld = CHECK_BTN_ALL(input->cur.button, BTN_R);
    bool rPress = CHECK_BTN_ALL(input->press.button, BTN_R);
    bool free = !Busy(play, p);

    // (B, R and L are his: the sword, shield and the rest of Link's on them aren't)
    input->cur.button &= ~(BTN_B | BTN_R | BTN_L);
    input->press.button &= ~(BTN_B | BTN_R | BTN_L);
    input->rel.button &= ~(BTN_B | BTN_R | BTN_L);
    if (free && (Player_GetMeleeWeaponHeld(p) != 0) && Tune("zwei.no_sword", 1.0f, 0, 1)) {
        HandsFree(p);
    }

    // the pistols: R, left and right in turn; held, a burst
    for (s32 h = 0; h < 2; h++) {
        if (sZ.recoilT[h] > 0) {
            sZ.recoilT[h]--;
        }
    }
    if (sZ.fireCd > 0) {
        sZ.fireCd--;
    }
    if (sZ.reloadT > 0) {
        sZ.reloadT--;
    }
    if (rHeld && free && (sZ.reloadT == 0)) {
        bool burst = sZ.rHeld >= (s16)Tune("zwei.burst_hold", 10.0f, 1, 600);
        if ((rPress || (burst && (sZ.fireCd == 0))) && (sZ.fireCd == 0 || rPress)) {
            Fire(play, p);
            sZ.fireCd = (s16)Tune(burst ? "zwei.burst_every" : "zwei.fire_wait", burst ? 4.0f : 3.0f, 1, 600);
        }
        if (sZ.rHeld < 1000) {
            sZ.rHeld++;
        }
    } else {
        sZ.rHeld = 0;
    }

    // the kickboxing: B
    if (!bPress || !free || (sZ.moveCd > 0)) {
        return;
    }
    u8 move = ZM_NONE;
    f32 mag;
    s16 stickYaw = StickYaw(play, input, &mag);
    Actor* focus = Targeted(p);

    if (!Grounded(p) && !(p->stateFlags1 & PLAYER_STATE1_CLIMBING_LADDER) &&
        (p->actor.world.pos.y - p->actor.floorHeight > GdfTune("zwei.knee_min_air", 15.0f))) {
        move = ZM_KNEE;
    } else if (lHeld) {
        move = ZM_SWEEP;
    } else if ((focus != nullptr) && (mag > 40.0f) &&
               (ABS((s16)(stickYaw - Actor_WorldYawTowardActor(&p->actor, focus))) > 0x6000)) {
        move = ZM_BACKKICK;
    } else {
        move = ZM_JAB; // (the chain's first: each B pressed during a blow carries it on, to the execution)
    }
    if (move != ZM_NONE) {
        StartMove(play, p, move);
    }
}

// ---- Moving: Mario 64's flow, Mega Man X's dash and wall kicks, a gun's kick in the air ----
//
// A (where A would roll or attack: Link's roll is his dash now)  a jump; held, higher. Land and jump again at once:
//                                                                 a double jump, then a triple (higher, spinning)
// A in the air      a flip, a second jump (once a jump)
// in the air against a wall: he slides down it; A kicks off it, up and away (Mega Man X)
// L (tapped)        a dash along the ground; A in it, a dash jump that carries the speed (B in it: the sweep)
// R in the air      the shots hold his fall a moment (a gun's kick)
// His own physics while he's up (Link's action held): every number tunable (zwei.jump*, zwei.air*, zwei.dash*...)

// The stick: a way in the world, and how far (0..1)
bool StickWorld(PlayState* play, Input* input, s16* yaw, f32* amount) {
    f32 mag;
    *yaw = StickYaw(play, input, &mag);
    *amount = MIN(mag / 60.0f, 1.0f);
    return *amount > 0.15f;
}

// Along the ground or through the air: stopped by walls (a slide along them, not through)
bool MoveXZ(PlayState* play, Player* p, f32 vx, f32 vz, f32 atY) {
    CollisionPoly* poly;
    s32 bgId;
    Vec3f hit;
    Vec3f a = { p->actor.world.pos.x, atY + 25.0f, p->actor.world.pos.z };
    f32 len = sqrtf(vx * vx + vz * vz);
    if (len < 0.01f) {
        return true;
    }
    f32 reach = len + 18.0f;
    Vec3f b = { a.x + vx / len * reach, a.y, a.z + vz / len * reach };
    if (BgCheck_EntityLineTest1(&play->colCtx, &a, &b, &hit, &poly, true, false, false, true, &bgId)) {
        // (the wall's way: what of the move runs along it is kept)
        f32 nx = COLPOLY_GET_NORMAL(poly->normal.x), nz = COLPOLY_GET_NORMAL(poly->normal.z);
        f32 into = vx * nx + vz * nz;
        if (into < 0.0f) {
            vx -= nx * into;
            vz -= nz * into;
        }
        sZ.wallYaw = Math_Atan2S(nz, nx);
        sZ.wallTouch = true;
        b = { a.x + vx, a.y, a.z + vz };
        if (BgCheck_EntityLineTest1(&play->colCtx, &a, &b, &hit, &poly, true, false, false, true, &bgId)) {
            return false;
        }
    }
    p->actor.world.pos.x += vx;
    p->actor.world.pos.z += vz;
    return true;
}

void DustPuff(PlayState* play, Player* p, s32 n, f32 spread) {
    Actor_SpawnFloorDustRing(play, &p->actor, &p->actor.world.pos, spread, n, 4.0f, 250, 12, false);
}

void StartJump(PlayState* play, Player* p, f32 vy, f32 speed, s16 yaw, const char* anim, bool flip) {
    sZ.air = true;
    sZ.dashT = 0;
    sZ.y = p->actor.world.pos.y;
    sZ.vy = vy;
    sZ.airVx = Math_SinS(yaw) * speed;
    sZ.airVz = Math_CosS(yaw) * speed;
    sZ.jumpHeld = true;
    sZ.wallSlide = false;
    sZ.airT = 0;
    sZ.flip = flip;
    if (speed > 1.0f) {
        Face(p, yaw);
    }
    p->stateFlags3 |= PLAYER_STATE3_PAUSE_ACTION_FUNC;
    p->linearVelocity = 0.0f;
    p->actor.speedXZ = 0.0f;
    p->stateFlags1 &= ~(PLAYER_STATE1_SHIELDING);
    HandsFree(p);
    Anim(play, p, anim, GdfTune("zwei.jump_anim_speed", 1.2f), -2.0f);
    Voice(p, SAY_JUMP);
    Sfx(p, "whoosh", 0.5f, 0);
}

void Land(PlayState* play, Player* p, f32 floorY) {
    bool hard = sZ.vy < -GdfTune("zwei.hard_land", 16.0f);
    sZ.air = false;
    sZ.wallSlide = false;
    p->actor.world.pos.y = floorY;
    p->actor.velocity.y = 0.0f;
    p->fallStartHeight = (s16)floorY;
    p->fallDistance = 0;
    p->stateFlags3 &= ~PLAYER_STATE3_PAUSE_ACTION_FUNC;
    // (his speed carried into the run)
    p->linearVelocity = sqrtf(sZ.airVx * sZ.airVx + sZ.airVz * sZ.airVz);
    p->actor.speedXZ = p->linearVelocity;
    sZ.landT = 0;
    DustPuff(play, p, hard ? 12 : 6, hard ? 40.0f : 20.0f);
    Sfx(p, "run", hard ? 1.0f : 0.8f, NA_SE_PL_LAND);
    if (hard) {
        Actor_RequestQuakeAndRumble(&p->actor, play, 3, 5);
        Voice(p, SAY_LAND);
    }
    play->func_11D54(p, play);
}

// Up in the air, each frame (his input: the stick steers, A a second jump or a wall kick)
void AirUpdate(PlayState* play, Player* p, Input* input) {
    p->stateFlags3 |= PLAYER_STATE3_PAUSE_ACTION_FUNC;
    p->linearVelocity = 0.0f;
    p->actor.speedXZ = 0.0f;
    p->actor.velocity.y = 0.0f;
    LinkAnimation_Update(play, &p->skelAnime);
    sZ.airT++;

    bool aPress = CHECK_BTN_ALL(input->press.button, BTN_A);
    bool aHeld = CHECK_BTN_ALL(input->cur.button, BTN_A);
    s16 yaw;
    f32 amt;
    bool steer = StickWorld(play, input, &yaw, &amt);

    // the stick steers (Mario's air control); he turns to where he's going
    f32 top = GdfTune("zwei.air_speed", 10.0f) * (sZ.dashJump ? 1.5f : 1.0f);
    f32 accel = GdfTune("zwei.air_accel", 0.9f);
    f32 tx = steer ? Math_SinS(yaw) * top * amt : sZ.airVx;
    f32 tz = steer ? Math_CosS(yaw) * top * amt : sZ.airVz;
    Math_StepToF(&sZ.airVx, tx, accel);
    Math_StepToF(&sZ.airVz, tz, accel);
    if (!sZ.wallSlide && ((sZ.airVx * sZ.airVx + sZ.airVz * sZ.airVz) > 1.0f) && !sZ.flip) {
        Math_SmoothStepToS(&p->actor.shape.rot.y, Math_Atan2S(sZ.airVz, sZ.airVx), 3, 0x1800, 0x100);
        p->actor.world.rot.y = p->yaw = p->actor.shape.rot.y;
    }
    // the triple jump's spin
    if (sZ.flip && (sZ.vy > -4.0f)) {
        Face(p, (s16)(p->actor.shape.rot.y + (s16)GdfTune("zwei.flip_spin", 4000.0f)));
    }

    // gravity; let go of A on the way up, a shorter jump
    if (!aHeld && sZ.jumpHeld && (sZ.vy > 0.0f)) {
        sZ.vy *= GdfTune("zwei.jump_cut", 0.55f);
    }
    sZ.jumpHeld = sZ.jumpHeld && aHeld;
    sZ.vy -= GdfTune("zwei.gravity", 1.5f);
    sZ.vy = MAX(sZ.vy, -GdfTune("zwei.fall_max", 26.0f));

    // a wall: slide down it, kick off it
    sZ.wallTouch = false;
    MoveXZ(play, p, sZ.airVx, sZ.airVz, sZ.y);
    if (sZ.wallTouch && (sZ.vy < 0.0f) && Tune("zwei.wall_kick", 1.0f, 0, 1)) {
        if (!sZ.wallSlide) {
            sZ.wallSlide = true;
            Anim(play, p, gPlayerAnim_link_normal_fall_wait, 1.0f, -3.0f);
        }
        sZ.vy = MAX(sZ.vy, -GdfTune("zwei.wall_slide", 3.0f));
        Face(p, sZ.wallYaw); // (back to the wall)
        if ((sZ.airT % 4) == 0) {
            Vec3f at = AheadOf(p, 30.0f, -12.0f);
            Color_RGBA8 prim = { 170, 150, 120, 255 };
            Color_RGBA8 env = { 110, 95, 70, 255 };
            Vec3f v = { 0.0f, 0.6f, 0.0f };
            Vec3f a = { 0.0f, 0.02f, 0.0f };
            EffectSsDust_Spawn(play, 0, &at, &v, &a, &prim, &env, 30, 8, 12, 0);
        }
    } else {
        sZ.wallSlide = false;
    }
    if (aPress) {
        if (sZ.wallSlide) {
            f32 out = GdfTune("zwei.wall_kick_out", 9.0f);
            StartJump(play, p, GdfTune("zwei.wall_kick_up", 15.0f), out, sZ.wallYaw, gPlayerAnim_link_normal_jump, false);
            sZ.airJumps = 0;
            Sfx(p, "step", 1.0f, 0);
            return;
        }
        if (sZ.airJumps < (s16)Tune("zwei.air_jumps", 1.0f, 0, 10)) {
            sZ.airJumps++;
            f32 vx = sZ.airVx, vz = sZ.airVz;
            StartJump(play, p, GdfTune("zwei.double_jump", 14.0f), 0.0f, p->actor.shape.rot.y,
                      gPlayerAnim_link_fighter_backturn_jump, false);
            sZ.airVx = vx;
            sZ.airVz = vz;
            DustPuff(play, p, 6, 15.0f);
            return;
        }
    }

    // up against a ceiling: down again
    {
        CollisionPoly* poly;
        s32 bgId;
        Vec3f hit;
        Vec3f a = { p->actor.world.pos.x, sZ.y + 40.0f, p->actor.world.pos.z };
        Vec3f b = { a.x, sZ.y + 60.0f + MAX(sZ.vy, 0.0f), a.z };
        if ((sZ.vy > 0.0f) &&
            BgCheck_EntityLineTest1(&play->colCtx, &a, &b, &hit, &poly, false, true, false, true, &bgId)) {
            sZ.vy = 0.0f;
        }
    }
    sZ.y += sZ.vy;
    // (on the way down: the fall's own pose once the jump's is done)
    if ((sZ.vy < 0.0f) && !sZ.wallSlide && LinkAnimation_OnFrame(&p->skelAnime, p->skelAnime.endFrame)) {
        Anim(play, p, gPlayerAnim_link_normal_fall_wait, 1.0f, -6.0f);
        sZ.flip = false;
    }

    // down: landing, or into water (Link's own swimming takes over)
    f32 floorY = FloorUnder(play, { p->actor.world.pos.x, sZ.y, p->actor.world.pos.z }, 30.0f);
    if ((sZ.vy <= 0.0f) && (floorY > (BGCHECK_Y_MIN + 1.0f)) && (sZ.y <= floorY)) {
        Land(play, p, floorY);
        return;
    }
    if ((p->actor.yDistToWater > 0.0f) || (sZ.y < p->actor.world.pos.y - 500.0f)) {
        sZ.air = false;
        p->stateFlags3 &= ~PLAYER_STATE3_PAUSE_ACTION_FUNC;
        return;
    }
    p->actor.world.pos.y = sZ.y;
}

// The dash: low and fast along the ground; off an edge, into the air with it
void DashUpdate(PlayState* play, Player* p, Input* input) {
    p->stateFlags3 |= PLAYER_STATE3_PAUSE_ACTION_FUNC;
    p->linearVelocity = 0.0f;
    p->actor.speedXZ = 0.0f;
    LinkAnimation_Update(play, &p->skelAnime);
    f32 speed = GdfTune("zwei.dash_speed", 18.0f);
    Face(p, sZ.dashYaw);

    if (CHECK_BTN_ALL(input->press.button, BTN_A)) {
        // the dash jump: the speed carried
        StartJump(play, p, GdfTune("zwei.dash_jump", 13.0f), speed * GdfTune("zwei.dash_jump_carry", 0.75f),
                  sZ.dashYaw, gPlayerAnim_link_normal_run_jump, false);
        sZ.dashJump = true;
        return;
    }
    sZ.wallTouch = false;
    MoveXZ(play, p, Math_SinS(sZ.dashYaw) * speed, Math_CosS(sZ.dashYaw) * speed, p->actor.world.pos.y);
    f32 floorY = FloorUnder(play, p->actor.world.pos, 40.0f);
    if ((floorY <= (BGCHECK_Y_MIN + 1.0f)) || (floorY < p->actor.world.pos.y - 20.0f)) {
        // off the edge: the speed goes with him
        StartJump(play, p, 2.0f, speed * 0.7f, sZ.dashYaw, gPlayerAnim_link_normal_fall_wait, false);
        sZ.dashJump = true;
        return;
    }
    p->actor.world.pos.y = floorY;
    if ((sZ.dashT % 3) == 0) {
        DustPuff(play, p, 3, 10.0f);
        // (a trail of him: sparks where he was)
        Vec3f at = AheadOf(p, 35.0f, -20.0f);
        Spark(play, &at, 200, 200, 255, 600, 6);
    }
    if (--sZ.dashT <= 0 || sZ.wallTouch) {
        p->stateFlags3 &= ~PLAYER_STATE3_PAUSE_ACTION_FUNC;
        p->linearVelocity = speed * 0.5f;
        play->func_11D54(p, play);
        sZ.dashT = 0;
    }
}

// On the ground, nothing else under way: A a jump, L a dash
bool ReadMovement(PlayState* play, Player* p, Input* input, bool aIsJump) {
    if (Busy(play, p) || !Grounded(p)) {
        return false;
    }
    if (sZ.landT < 1000) {
        sZ.landT++;
    }
    if (aIsJump && CHECK_BTN_ALL(input->press.button, BTN_A) && Tune("zwei.jump", 1.0f, 0, 1)) {
        s16 yaw;
        f32 amt;
        bool steer = StickWorld(play, input, &yaw, &amt);
        f32 run = fabsf(p->linearVelocity);
        // jumping again just as he lands: higher each time (the third a spinning one)
        if (sZ.landT <= (s16)Tune("zwei.chain_jump_window", 8.0f, 0, 60)) {
            sZ.jumpChain = (u8)MIN(sZ.jumpChain + 1, 2);
        } else {
            sZ.jumpChain = 0;
        }
        static const f32 kUp[3] = { 13.0f, 16.0f, 20.0f };
        static const char* kKeys[3] = { "zwei.jump1", "zwei.jump2", "zwei.jump3" };
        f32 up = GdfTune(kKeys[sZ.jumpChain], kUp[sZ.jumpChain]);
        const char* anim = (sZ.jumpChain == 2) ? gPlayerAnim_link_fighter_Lrolling_kiru
                           : (sZ.jumpChain == 1) ? gPlayerAnim_link_fighter_front_jump
                                                 : gPlayerAnim_link_normal_jump;
        StartJump(play, p, up, steer ? MAX(run, amt * GdfTune("zwei.air_speed", 10.0f)) : run * 0.5f,
                  steer ? yaw : p->actor.shape.rot.y, anim, sZ.jumpChain == 2);
        sZ.airJumps = 0;
        sZ.dashJump = false;
        input->press.button &= ~BTN_A;
        input->cur.button &= ~BTN_A;
        return true;
    }
    if (CHECK_BTN_ALL(input->press.button, BTN_L) && !CHECK_BTN_ALL(input->cur.button, BTN_B) &&
        Tune("zwei.dash", 1.0f, 0, 1)) {
        s16 yaw;
        f32 amt;
        sZ.dashYaw = StickWorld(play, input, &yaw, &amt) ? yaw : p->actor.shape.rot.y;
        sZ.dashT = (s16)Tune("zwei.dash_frames", 14.0f, 1, 120);
        HandsFree(p);
        Anim(play, p, gPlayerAnim_link_fighter_run, GdfTune("zwei.dash_anim_speed", 2.0f), -2.0f);
        Sfx(p, "run", 1.0f, 0);
        Sfx(p, "whoosh", 0.8f, 0);
        DustPuff(play, p, 8, 20.0f);
        return true;
    }
    return false;
}

// ---- After the fight: a quip ----

// When every foe near him is down (after he's fought them), he says one of these: on screen, and in his voice if
// there's a zwei_sounds/quip_NN.wav for it. Each once before any comes round again
const char* const sQuips[10] = {
    "Hmph. It's already over?",
    "Pathetic! Where's the challenge in this?",
    "I need a smoke...",
    "...Another day in this city.",
    "Tch. Didn't even break a sweat.",
    "Next time, bring friends.",
    "That all you got?",
    "Should've stayed in bed.",
    "Too slow. Way too slow.",
    "Wake me when it gets interesting.",
};

s32 FoesNear(PlayState* play, Player* p) {
    s32 n = 0;
    f32 range = GdfTune("zwei.battle_range", 1200.0f);
    for (s32 cat : { ACTORCAT_ENEMY, ACTORCAT_BOSS }) {
        for (Actor* a = play->actorCtx.actorLists[cat].head; a != nullptr; a = a->next) {
            if (!Hostile(a) || ((cat == ACTORCAT_ENEMY) && (a->colChkInfo.health == 0) &&
                                (a->colChkInfo.damageTable != nullptr))) {
                continue;
            }
            if (Actor_WorldDistXYZToActor(&p->actor, a) < range) {
                n++;
            }
        }
    }
    return n;
}

void SayQuip(Player* p) {
    if ((sZ.quipsUsed & 0x3FF) == 0x3FF) {
        sZ.quipsUsed = 0;
    }
    s32 left[10];
    s32 n = 0;
    for (s32 i = 0; i < 10; i++) {
        if (!(sZ.quipsUsed & (1 << i))) {
            left[n++] = i;
        }
    }
    s32 q = left[(s32)Rand_ZeroFloat((f32)n) % n];
    sZ.quipsUsed |= (u16)(1 << q);
    sZ.quip = (s8)q;
    sZ.quipT = (s16)Tune("zwei.quip_frames", 110.0f, 1, 6000);
    char name[16];
    snprintf(name, sizeof(name), "quip_%02d", q + 1);
    if (!ZweiAudio_PlayEx(name, GdfTune("zwei.voice_volume", 1.0f), 1.0f, 1)) {
        Voice(p, SAY_TAUNT);
    }
    if (q == 2) {
        sZ.puffT = 1; // ("I need a smoke...": a long drag)
    }
}

void UpdateBattle(PlayState* play, Player* p) {
    if (sZ.quipT > 0) {
        sZ.quipT--;
    }
    if (sZ.rankT > 0) {
        sZ.rankT--;
    }
    if (sZ.quipCd > 0) {
        sZ.quipCd--;
    }
    if (sZ.battleT < 30000) {
        sZ.battleT++;
    }
    if (!sZ.inBattle || (GdfTune("zwei.quips", 1.0f) == 0.0f)) {
        return;
    }
    if (FoesNear(play, p) > 0) {
        sZ.clearT = 0;
        // (walked off and left them: not a win)
        if (sZ.battleT > (s16)Tune("zwei.battle_forget", 1200.0f, 60, 30000)) {
            sZ.inBattle = false;
        }
        return;
    }
    if (sZ.clearT == 0) {
        sZ.clearT = (s16)Tune("zwei.quip_delay", 40.0f, 1, 600);
    }
    if (--sZ.clearT == 0) {
        sZ.inBattle = false;
        if ((sZ.quipCd == 0) && !Busy(play, p) && (Rand_ZeroOne() < GdfTune("zwei.quip_chance", 1.0f))) {
            SayQuip(p);
            sZ.quipCd = (s16)Tune("zwei.quip_wait", 600.0f, 0, 30000);
        }
    }
}

// ---- The cigarette ----

void Smoke(PlayState* play, Player* p) {
    if (!Tune("zwei.cigarette", 1.0f, 0, 1) || (p->stateFlags2 & PLAYER_STATE2_UNDERWATER) ||
        (p->stateFlags1 & PLAYER_STATE1_FIRST_PERSON)) {
        return;
    }
    Vec3f tip;
    if (!Zwei_GetCigaretteTip(&tip)) {
        // (Zwei's model off: at Link's mouth)
        Vec3f head = p->bodyPartsPos[PLAYER_BODYPART_HEAD];
        if ((head.y == 0.0f) || (Math_Vec3f_DistXYZ(&head, &p->actor.world.pos) > 200.0f)) {
            return; // (not drawn yet)
        }
        s16 yaw = p->actor.shape.rot.y;
        f32 ahead = GdfTune("zwei.cig_ahead", 9.0f);
        tip = { head.x + Math_SinS(yaw) * ahead, head.y + GdfTune("zwei.cig_up", -4.0f),
                head.z + Math_CosS(yaw) * ahead };
    }

    // the ember, now and then
    if ((play->gameplayFrames % (u32)Tune("zwei.ember_every", 12.0f, 1, 600)) == 0) {
        Spark(play, &tip, 255, 80, 20, (s16)Tune("zwei.ember_scale", 250.0f, 0, 10000), 6);
    }
    if ((sZ.puffT > 0) && (++sZ.puffT < (s16)Tune("zwei.puff_frames", 24.0f, 1, 600))) {
        // after the execution: a long drag, a cloud of it
        static Color_RGBA8 pp = { 200, 200, 205, 255 };
        static Color_RGBA8 pe = { 130, 130, 138, 255 };
        Vec3f v = { Rand_CenteredFloat(0.8f), 0.9f, Rand_CenteredFloat(0.8f) };
        Vec3f a = { 0.0f, 0.03f, 0.0f };
        EffectSsDust_Spawn(play, 0, &tip, &v, &a, &pp, &pe, 30, 10, 30, 0);
        return;
    }
    sZ.puffT = 0;
    if (++sZ.smokeT < (s16)Tune("zwei.smoke_every", 5.0f, 1, 600)) {
        return;
    }
    sZ.smokeT = 0;
    // a wisp: up and away, left behind as he moves
    static Color_RGBA8 prim = { 190, 190, 195, 255 };
    static Color_RGBA8 env = { 120, 120, 128, 255 };
    Vec3f v = { Rand_CenteredFloat(0.3f) - p->actor.velocity.x * 0.2f, GdfTune("zwei.smoke_rise", 0.6f),
                Rand_CenteredFloat(0.3f) - p->actor.velocity.z * 0.2f };
    Vec3f a = { 0.0f, 0.02f, 0.0f };
    EffectSsDust_Spawn(play, 0, &tip, &v, &a, &prim, &env, (s16)Tune("zwei.smoke_scale", 12.0f, 1, 1000),
                       (s16)Tune("zwei.smoke_grow", 4.0f, 0, 1000), (s16)Tune("zwei.smoke_life", 26.0f, 1, 600), 0);
}

void ResetState() {
    sZ.inBattle = false;
    for (s32 i = 0; i < kLaunchSlots; i++) {
        if (sLaunch[i].state != 0) {
            GdfRagdoll_CancelSlot(i + 1);
        }
        sLaunch[i] = Launch();
    }
    for (Push& q : sPush) {
        q = Push();
    }
    for (Bullet& b : sBullets) {
        b.on = false;
        b.armed = false;
    }
    sZ = ZweiState();
}

void RegisterZwei() {
    SuspendGanondorf();
    GameInteractor::Instance->RegisterGameHook<GameInteractor::OnLoadGame>([](int32_t fileNum) {
        (void)fileNum;
        ResetState();
        SuspendGanondorf();
    });
    GameInteractor::Instance->RegisterGameHook<GameInteractor::OnSceneInit>([](int16_t sceneNum) {
        (void)sceneNum;
        ResetState();
        ZweiRig_Reset();
    });
    // After Link's own update: the knee's height, his bullets, his smoke
    GameInteractor::Instance->RegisterGameHook<GameInteractor::OnPlayerUpdate>([]() {
        PlayState* play = gPlayState;
        if (!Zwei_Active() || (play == nullptr)) {
            return;
        }
        Player* p = GET_PLAYER(play);
        if ((p == nullptr) || (p != sZ.player)) {
            return;
        }
        static u32 sDone = 0;
        if (sDone == play->gameplayFrames + 1) {
            return;
        }
        sDone = play->gameplayFrames + 1;
        // (his input not read this frame: a cutscene has him, whatever he was doing is over)
        if ((sFilteredFrame != play->gameplayFrames + 1) && (sZ.move != ZM_NONE)) {
            sZ.move = ZM_NONE;
            sZ.pin = false;
        }
        if (sFilteredFrame != play->gameplayFrames + 1) {
            sZ.air = false;
            sZ.dashT = 0;
        }
        if (sZ.air) {
            p->actor.world.pos.y = sZ.y;
            p->actor.velocity.y = 0.0f;
            p->fallStartHeight = (s16)p->actor.world.pos.y;
            p->fallDistance = 0;
        }
        if (sZ.pin && (sZ.move != ZM_NONE)) {
            p->actor.world.pos.y = sZ.y;
            p->actor.velocity.y = 0.0f;
            p->fallStartHeight = (s16)p->actor.world.pos.y;
            p->fallDistance = 0;
        }
        if (sZ.soft) {
            if (Grounded(p) || (p->stateFlags1 & (PLAYER_STATE1_IN_WATER | PLAYER_STATE1_CLIMBING_LADDER |
                                                   PLAYER_STATE1_HANGING_OFF_LEDGE))) {
                sZ.soft = false;
            } else {
                p->fallStartHeight = (s16)p->actor.world.pos.y;
                p->fallDistance = 0;
            }
        }
        UpdateBullets(play, p);
        UpdateNpcs(play);
        UpdateBattle(play, p);
        if ((sZ.casingT > 0) && (--sZ.casingT == 0)) {
            Sfx(p, "casing", 0.6f, 0);
        }
        // hurt: a grunt of it
        if ((sZ.lastHealth >= 0) && (gSaveContext.health < sZ.lastHealth) && (gSaveContext.health > 0)) {
            Voice(p, SAY_HURT);
        }
        sZ.lastHealth = gSaveContext.health;
        Smoke(play, p);
        // the execution: everything but him all but stopped a while
        if (sZ.slowT > 0) {
            sZ.slowT--;
            if ((play->gameplayFrames % (u32)Tune("zwei.slow_every", 3.0f, 1, 30)) != 0) {
                for (s32 cat : { ACTORCAT_ENEMY, ACTORCAT_BOSS, ACTORCAT_NPC }) {
                    for (Actor* a = play->actorCtx.actorLists[cat].head; a != nullptr; a = a->next) {
                        if ((a->update != nullptr) && !Launched(a)) {
                            a->freezeTimer = MAX(a->freezeTimer, 2);
                        }
                    }
                }
            }
        }
    });
    // the words on screen: the chain's rank, the quip
    GameInteractor::Instance->RegisterGameHook<GameInteractor::OnPlayDrawEnd>([]() {
        PlayState* play = gPlayState;
        if (!Zwei_Active() || (play == nullptr) || ((sZ.rankT <= 0) && (sZ.quipT <= 0))) {
            return;
        }
        static const char* const kRanks[9] = { "", "HIT", "HIT x2", "NICE x3", "SMASH x4",
                                               "BRUTAL x5", "SAVAGE x6", "MERCILESS x7", "EXECUTED!!" };
        const char* rank = ((sZ.rankT > 0) && (sZ.rankStep <= 8)) ? kRanks[sZ.rankStep] : nullptr;
        const char* quip = ((sZ.quipT > 0) && (sZ.quip >= 0)) ? sQuips[sZ.quip] : nullptr;
        Zwei_DrawWords(play, rank, sZ.rankStep, sZ.rankT, quip);
    });
    // ... and the screen red
    GameInteractor::Instance->RegisterGameHook<GameInteractor::OnPlayDrawEnd>([]() {
        PlayState* play = gPlayState;
        if (!Zwei_Active() || (play == nullptr) || (sZ.redT <= 0)) {
            return;
        }
        sZ.redT--;
        f32 k = MIN((f32)sZ.redT / 8.0f, 1.0f);
        Environment_FillScreen(play->state.gfxCtx, 200, 0, 0, (u8)(GdfTune("zwei.red_flash", 110.0f) * k),
                               FILL_SCREEN_XLU);
    });
}

RegisterShipInitFunc initFunc(RegisterZwei, {});

} // namespace

extern "C" s32 Zwei_Active(void) {
    return Enabled() && !GdfLegend_Active();
}

extern "C" void Zwei_FilterInput(PlayState* play, Player* player, Input* input) {
    if (!Zwei_Active() || (player != GET_PLAYER(play))) {
        return;
    }

    if (sZ.player != player) {
        ResetState();
        sZ.player = player;
    }
    sFilteredFrame = play->gameplayFrames + 1;
    if (sZ.moveCd > 0) {
        sZ.moveCd--;
    }
    if (sZ.gunsOutT > 0) {
        sZ.gunsOutT--;
    }
    bool hurt = (player->stateFlags1 & (PLAYER_STATE1_DAMAGED | PLAYER_STATE1_DEAD | PLAYER_STATE1_IN_CUTSCENE |
                                        PLAYER_STATE1_TALKING | PLAYER_STATE1_LOADING)) ||
                (player->stateFlags2 & (PLAYER_STATE2_GRABBED_BY_ENEMY | PLAYER_STATE2_FROZEN)) ||
                (gSaveContext.health <= 0) || (play->transitionTrigger != TRANS_TRIGGER_OFF);
    if (hurt) {
        if (sZ.air || (sZ.dashT > 0)) {
            sZ.air = false;
            sZ.dashT = 0;
            player->stateFlags3 &= ~PLAYER_STATE3_PAUSE_ACTION_FUNC;
        }
        if (sZ.move != ZM_NONE) {
            sZ.move = ZM_NONE;
            sZ.pin = false;
            player->stateFlags3 &= ~PLAYER_STATE3_PAUSE_ACTION_FUNC;
        }
        input->cur.button &= ~(BTN_B | BTN_R | BTN_L);
        input->press.button &= ~(BTN_B | BTN_R | BTN_L);
        return;
    }
    if ((sZ.move == ZM_NONE) && sZ.air) {
        // up in the air: his own physics; B a flying knee, R his pistols
        if (CHECK_BTN_ALL(input->press.button, BTN_B) && (sZ.moveCd == 0)) {
            sZ.air = false;
            StartMove(play, player, ZM_KNEE);
        } else {
            AirUpdate(play, player, input);
            if (CHECK_BTN_ALL(input->cur.button, BTN_R)) {
                Input guns = *input;
                guns.press.button &= BTN_R;
                guns.cur.button &= BTN_R;
                s16 before = sZ.fireCd;
                ReadMoves(play, player, &guns);
                // (a gun's kick: each shot holds his fall a moment)
                if ((sZ.fireCd > before) && (sZ.vy < GdfTune("zwei.gun_hover_cap", 2.0f))) {
                    sZ.vy += GdfTune("zwei.gun_hover", 2.2f);
                }
            }
        }
        input->cur.button = input->press.button = input->rel.button = 0;
        input->cur.stick_x = input->cur.stick_y = input->rel.stick_x = input->rel.stick_y = 0;
        return;
    }
    if ((sZ.move == ZM_NONE) && (sZ.dashT > 0)) {
        if (CHECK_BTN_ALL(input->press.button, BTN_B)) {
            sZ.dashT = 0;
            StartMove(play, player, ZM_SWEEP); // (a slide kick out of the dash)
        } else {
            DashUpdate(play, player, input);
        }
        input->cur.button = input->press.button = input->rel.button = 0;
        input->cur.stick_x = input->cur.stick_y = input->rel.stick_x = input->rel.stick_y = 0;
        return;
    }
    if (sZ.move != ZM_NONE) {
        // a blow under way: B again carries the chain on to the next
        if (CHECK_BTN_ALL(input->press.button, BTN_B)) {
            sZ.queued = true;
        }
        RunMove(play, player);
        input->cur.button = input->press.button = input->rel.button = 0;
        input->cur.stick_x = input->cur.stick_y = input->rel.stick_x = input->rel.stick_y = 0;
        return;
    }
    // A where it would roll or attack: his jump. L tapped: his dash
    {
        u16 doAction = play->interfaceCtx.unk_1F0;
        bool aIsJump = (doAction == DO_ACTION_NONE) || (doAction == DO_ACTION_ATTACK) ||
                       (doAction == DO_ACTION_JUMP) || (doAction == DO_ACTION_PUTAWAY);
        if (ReadMovement(play, player, input, aIsJump)) {
            input->cur.button = input->press.button = input->rel.button = 0;
            input->cur.stick_x = input->cur.stick_y = input->rel.stick_x = input->rel.stick_y = 0;
            return;
        }
        if (aIsJump) {
            input->press.button &= ~BTN_A; // (no roll: the dash is his)
            input->cur.button &= ~BTN_A;
        }
    }
    ReadMoves(play, player, input);
    if (sZ.move != ZM_NONE) {
        RunMove(play, player);
        input->cur.button = input->press.button = input->rel.button = 0;
        input->cur.stick_x = input->cur.stick_y = input->rel.stick_x = input->rel.stick_y = 0;
    }
}

// For his body on Ganondorf's skeleton (z_boss_ganon.c, BossGanon_Player_ZweiPose): the move under way (ZM_*, 0
// none), how far into it, the frame its blow lands and its length
extern "C" s32 Zwei_RigMove(f32* t, f32* hit, f32* len) {
    if (!Zwei_Active() || (sZ.move == ZM_NONE)) {
        return 0;
    }
    *t = (f32)sZ.t;
    *hit = MoveTune(sZ.move, "hit", sMoves[sZ.move].hit);
    *len = MoveTune(sZ.move, "len", sMoves[sZ.move].len);
    return sZ.move;
}
// Each pistol's kick, 1 as it fires down to 0 (0 left, 1 right)
extern "C" f32 Zwei_RigRecoil(s32 hand) {
    if (!Zwei_Active() || (hand < 0) || (hand > 1)) {
        return 0.0f;
    }
    f32 n = GdfTune("zwei.rig.recoil_frames", 7.0f);
    return CLAMP(sZ.recoilT[hand] / MAX(n, 1.0f), 0.0f, 1.0f);
}

// In the air on his own jumps (and how fast he's rising: up +, falling -); 2: a flip
extern "C" s32 Zwei_RigAir(f32* vy) {
    if (!Zwei_Active() || !sZ.air) {
        return 0;
    }
    *vy = sZ.vy;
    return sZ.flip ? 2 : 1;
}

extern "C" s32 Zwei_GunsOut(void) {
    return Zwei_Active() && (sZ.gunsOutT > 0);
}

// Player_PlaySteppingSfx: his boots on dirt (a heavier crunch when he runs)
extern "C" s32 Zwei_Step(Player* player) {
    if (!Zwei_Active() || (gPlayState == nullptr) || (player != GET_PLAYER(gPlayState)) ||
        (player->stateFlags1 & PLAYER_STATE1_IN_WATER)) {
        return false;
    }
    bool run = fabsf(player->linearVelocity) > GdfTune("zwei.run_step_speed", 6.0f);
    return ZweiAudio_Play(run ? "run" : "step", GdfTune("zwei.step_volume", 0.8f) * GdfTune("zwei.sfx_volume", 1.0f));
}

// The words on screen: the chain's rank (top right, bigger down the chain, red at the end), the quip (low, in the
// middle, his colour). The game's own little letters, with a shadow
extern "C" void Zwei_DrawWords(PlayState* play, const char* rank, s32 step, s32 rankT, const char* quip) {
    GraphicsContext* gfxCtx = play->state.gfxCtx;
    GfxPrint printer;
    Gfx* opa;
    Gfx* gfx;

    OPEN_DISPS(gfxCtx);
    opa = POLY_OPA_DISP;
    gfx = Graph_GfxPlusOne(opa);
    gSPDisplayList(OVERLAY_DISP++, gfx);
    GfxPrint_Init(&printer);
    GfxPrint_Open(&printer, gfx);

    if (rank != nullptr) {
        s32 len = (s32)strlen(rank);
        s32 x = 38 - len;
        // (a shake on the big ones, as it lands)
        if ((step >= 5) && (rankT > 60)) {
            x += (rankT & 1) ? 1 : -1;
        }
        u8 a = (u8)MIN(rankT * 8, 255);
        GfxPrint_SetColor(&printer, 0, 0, 0, a);
        GfxPrint_SetPos(&printer, x + 1, 5);
        GfxPrint_Printf(&printer, "%s", rank);
        if (step >= 8) {
            GfxPrint_SetColor(&printer, 255, 30, 30, a);
        } else if (step >= 5) {
            GfxPrint_SetColor(&printer, 255, 120, 40, a);
        } else {
            GfxPrint_SetColor(&printer, 255, 230, 120, a);
        }
        GfxPrint_SetPos(&printer, x, 4);
        GfxPrint_Printf(&printer, "%s", rank);
    }
    if (quip != nullptr) {
        s32 len = (s32)strlen(quip) + 2;
        s32 x = MAX((40 - len) / 2, 0);
        GfxPrint_SetColor(&printer, 0, 0, 0, 255);
        GfxPrint_SetPos(&printer, x + 1, 23);
        GfxPrint_Printf(&printer, "\"%s\"", quip);
        GfxPrint_SetColor(&printer, 235, 225, 210, 255);
        GfxPrint_SetPos(&printer, x, 22);
        GfxPrint_Printf(&printer, "\"%s\"", quip);
    }

    gfx = GfxPrint_Close(&printer);
    GfxPrint_Destroy(&printer);
    gSPEndDisplayList(gfx++);
    Graph_BranchDlist(opa, gfx);
    POLY_OPA_DISP = gfx;
    CLOSE_DISPS(gfxCtx);
}

// SpeedModifiers.cpp: how much faster than Link he runs
extern "C" f32 Zwei_RunSpeedFactor(Player* player) {
    if (!Zwei_Active() || (gPlayState == nullptr) || (player != GET_PLAYER(gPlayState))) {
        return 1.0f;
    }
    // (on his new body: 1.75x Link, a touch under the 2x he had when Ganondorf's 1.5 stacked on his old 1.35)
    return ZweiRig_Active() ? GdfTune("zwei.rig.run_speed", 1.75f) : GdfTune("zwei.run_speed", 1.35f);
}
