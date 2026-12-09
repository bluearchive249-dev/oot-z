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
    ZM_JAB,
    ZM_CROSS,
    ZM_HOOK,
    ZM_ROUNDHOUSE,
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
    u8 combo = 0;         // the next blow of the jab-cross-hook-roundhouse
    s16 comboWindow = 0;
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

// ---- The kickboxing ----

struct MoveDef {
    const char* anim;
    const char* key;      // its tuning keys: zwei.<key>_damage, _hit (the frame it lands), _len, _reach, _step
    f32 damage;
    s16 hit;
    s16 len;
    f32 reach;
    f32 height;           // where it lands: so high on him
    f32 step;             // how far he steps in, a frame, up to the blow
    u32 dmg;
    u16 voice;
    u16 swish;
};

const MoveDef sMoves[] = {
    {},
    { gPlayerAnim_link_fighter_pierce_kiru, "jab", 1.0f, 3, 10, 45.0f, 45.0f, 4.0f, DMG_SLASH_KOKIRI, 0,
      NA_SE_IT_SWORD_SWING },
    { gPlayerAnim_link_fighter_normal_kiru, "cross", 1.0f, 4, 12, 50.0f, 45.0f, 5.0f, DMG_SLASH_KOKIRI,
      NA_SE_VO_LI_SWORD_N, NA_SE_IT_SWORD_SWING },
    { gPlayerAnim_link_fighter_Lside_kiru, "hook", 2.0f, 5, 14, 50.0f, 45.0f, 4.0f, DMG_SLASH_MASTER, 0,
      NA_SE_IT_SWORD_SWING_HARD },
    { gPlayerAnim_link_fighter_turn_kiruR, "roundhouse", 3.0f, 8, 20, 60.0f, 40.0f, 3.0f, DMG_JUMP_MASTER,
      NA_SE_VO_LI_SWORD_L, NA_SE_IT_HAMMER_SWING },
    { gPlayerAnim_link_fighter_turn_kiruR, "backkick", 4.0f, 10, 22, 60.0f, 40.0f, 2.0f, DMG_JUMP_MASTER,
      NA_SE_VO_LI_SWORD_L, NA_SE_IT_HAMMER_SWING },
    { gPlayerAnim_link_fighter_jump_kiru_finsh, "knee", 4.0f, 6, 24, 50.0f, 35.0f, 9.0f, DMG_JUMP_MASTER,
      NA_SE_VO_LI_SWORD_L, NA_SE_IT_SWORD_SWING_HARD },
    { gPlayerAnim_link_fighter_Rside_kiru, "sweep", 2.0f, 6, 18, 55.0f, 5.0f, 2.0f, DMG_HAMMER_SWING,
      NA_SE_VO_LI_SWORD_N, NA_SE_IT_HAMMER_SWING },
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

void StartMove(PlayState* play, Player* p, u8 move) {
    const MoveDef& m = sMoves[move];

    sZ.move = move;
    sZ.t = 0;
    sZ.struck = false;
    sZ.pin = false;
    sZ.foe = Targeted(p);
    if ((sZ.foe != nullptr) && Hostile(sZ.foe)) {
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
    if (move == ZM_KNEE) {
        // (up and in, knee first)
        sZ.y = p->actor.world.pos.y;
        sZ.vy = MoveTune(move, "lift", 7.0f);
        sZ.pin = true;
    }
}

void EndMove(PlayState* play, Player* p) {
    bool air = (sZ.move == ZM_KNEE);

    sZ.move = ZM_NONE;
    sZ.pin = false;
    sZ.moveCd = (s16)Tune("zwei.move_wait", 2.0f, 0, 600);
    p->stateFlags3 &= ~PLAYER_STATE3_PAUSE_ACTION_FUNC;
    p->actor.velocity.y = 0.0f;
    p->fallStartHeight = (s16)p->actor.world.pos.y;
    p->fallDistance = 0;
    if (air && !Grounded(p)) {
        sZ.soft = true;
    }
    play->func_11D54(p, play); // (back to standing ready)
}

void RunMove(PlayState* play, Player* p) {
    const MoveDef& m = sMoves[sZ.move];
    s16 t = sZ.t++;
    s16 hit = (s16)MoveTune(sZ.move, "hit", m.hit);
    s16 len = (s16)MoveTune(sZ.move, "len", m.len);

    p->stateFlags3 |= PLAYER_STATE3_PAUSE_ACTION_FUNC;
    p->linearVelocity = 0.0f;
    p->actor.speedXZ = 0.0f;
    p->actor.velocity.y = 0.0f;
    LinkAnimation_Update(play, &p->skelAnime);

    // the turn of a kick: the roundhouse a half turn into it and back, the back kick a whole turn
    if (sZ.move == ZM_BACKKICK) {
        f32 u = MIN((f32)t / MAX(hit, (s16)1), 1.0f);
        Face(p, (s16)(sZ.startYaw + (s16)(u * 65535.0f)));
    }
    // stepping in, up to the blow
    if (t < hit) {
        StepForward(play, p, p->actor.shape.rot.y, MoveTune(sZ.move, "step", m.step));
    }
    // the flying knee: his own arc
    if (sZ.move == ZM_KNEE) {
        sZ.vy -= GdfTune("zwei.knee_gravity", 1.0f);
        sZ.y += sZ.vy;
        f32 floorY = FloorUnder(play, p->actor.world.pos, 40.0f);
        if ((sZ.vy < 0.0f) && (floorY > (BGCHECK_Y_MIN + 1.0f)) && (sZ.y <= floorY)) {
            sZ.y = floorY;
            p->actor.world.pos.y = floorY;
            EndMove(play, p);
            return;
        }
        p->actor.world.pos.y = sZ.y;
    }
    if (t == hit - 1) {
        Sound(p, m.swish);
    }
    // the blow: out for a couple of frames, where his fist (or foot, or knee) lands
    s16 active = (s16)Tune("zwei.active_frames", 2.0f, 1, 10);
    if ((t >= hit) && (t < hit + active)) {
        Vec3f at = AheadOf(p, 0.0f, MoveTune(sZ.move, "reach", m.reach));
        f32 h = MoveTune(sZ.move, "height", m.height);
        StrikeAt(play, p, sBlow, at, GdfTune("zwei.blow_radius", 35.0f), 30.0f - MIN(h, 30.0f), h + 40.0f, m.dmg,
                 (u8)CLAMP((s32)MoveTune(sZ.move, "damage", m.damage), 0, 255));
        if ((t == hit) && (sZ.move == ZM_SWEEP)) {
            // (dust where his leg sweeps)
            for (s32 i = 0; i < 6; i++) {
                Color_RGBA8 prim = { 170, 150, 120, 255 };
                Color_RGBA8 env = { 110, 95, 70, 255 };
                Vec3f d = AheadOf(p, 2.0f, 30.0f + Rand_ZeroFloat(30.0f), (s16)Rand_CenteredFloat(0x4000));
                Vec3f v = { Rand_CenteredFloat(1.5f), 0.6f, Rand_CenteredFloat(1.5f) };
                Vec3f a = { 0.0f, 0.05f, 0.0f };
                EffectSsDust_Spawn(play, 0, &d, &v, &a, &prim, &env, 40, 10, 14, 0);
            }
        }
    }
    if (t >= len) {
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

    if (sZ.comboWindow > 0) {
        sZ.comboWindow--;
    } else {
        sZ.combo = 0;
    }

    // the pistols: R, left and right in turn; held, a burst
    if (sZ.gunsOutT > 0) {
        sZ.gunsOutT--;
    }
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
        static const u8 kCombo[] = { ZM_JAB, ZM_CROSS, ZM_HOOK, ZM_ROUNDHOUSE };
        move = kCombo[sZ.combo % 4];
        sZ.combo = (u8)((sZ.combo + 1) % 4);
        sZ.comboWindow = (s16)Tune("zwei.combo_window", 22.0f, 1, 600);
    }
    if (move != ZM_NONE) {
        if (move != ZM_JAB && move != ZM_CROSS && move != ZM_HOOK && move != ZM_ROUNDHOUSE) {
            sZ.combo = 0;
        }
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
        Smoke(play, p);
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
        // a blow under way: B again queues nothing, but R still fires mid-move (it's his other hand)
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
