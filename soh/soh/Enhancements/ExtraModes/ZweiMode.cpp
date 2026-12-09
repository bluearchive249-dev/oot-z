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

// Ganondorf's own systems off while Zwei is played (this build is Zwei's)
void SuspendGanondorf() {
    if (Enabled() && CVarGetInteger(CVAR_GDF_ENABLED, 1)) {
        CVarSetInteger(CVAR_GDF_ENABLED, 0);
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
    // pistols
    u8 hand = 0;          // 0 left, 1 right: the next to fire
    s16 fireCd = 0;
    s16 rHeld = 0;
    s16 gunsOutT = 0;     // his pistols in his hands a while after a shot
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
    Sound(p, (u16)Tune("zwei.gun_sfx", (f32)NA_SE_IT_SLING_SHOT, 0, 0xFFFF));
    if (Tune("zwei.gun_sfx2", (f32)NA_SE_IT_SHIELD_REFLECT_SW, 0, 0xFFFF) != 0) {
        // (a second layer, for the crack of it)
        Sound(p, (u16)Tune("zwei.gun_sfx2", (f32)NA_SE_IT_SHIELD_REFLECT_SW, 0, 0xFFFF));
    }
}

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
    if (m.voice != 0) {
        Player_PlayVoiceSfx(p, m.voice);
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
    Audio_PlayActorSound2(&p->actor, NA_SE_PL_BODY_HIT);
    if (m.stop >= 4) {
        Audio_PlayActorSound2(&p->actor, NA_SE_IT_HAMMER_HIT);
    }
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
        Sound(p, m.swish);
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
                Audio_PlayActorSound2(&p->actor, NA_SE_IT_BOMB_EXPLOSION);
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
    if (sZ.fireCd > 0) {
        sZ.fireCd--;
    }
    if (rHeld && free) {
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
        if (sZ.move != ZM_NONE) {
            sZ.move = ZM_NONE;
            sZ.pin = false;
            player->stateFlags3 &= ~PLAYER_STATE3_PAUSE_ACTION_FUNC;
        }
        input->cur.button &= ~(BTN_B | BTN_R | BTN_L);
        input->press.button &= ~(BTN_B | BTN_R | BTN_L);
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
    ReadMoves(play, player, input);
    if (sZ.move != ZM_NONE) {
        RunMove(play, player);
        input->cur.button = input->press.button = input->rel.button = 0;
        input->cur.stick_x = input->cur.stick_y = input->rel.stick_x = input->rel.stick_y = 0;
    }
}

extern "C" s32 Zwei_GunsOut(void) {
    return Zwei_Active() && (sZ.gunsOutT > 0);
}
