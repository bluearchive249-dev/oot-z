// Copyright (c) 2026 Grimsfrost. All rights reserved. No copying, editing or additions, by people or AI tools, without the author's written consent. See AI-POLICY.md.
// SoH: "Play as Ganondorf", Legendary Link Mode: the New Game+ unlock.
//
// Beating the Legendary Hero fair and square (the whole fight, from the tower top; not a fight picked from Malon's
// menu) unlocks it (GanondorfHeroLink.cpp, at the ending; its pop-up there too, after The End). It's kept with the
// settings, for every file. A file named Link then plays as the Legendary Hero himself: Link, not Ganondorf
// (Ganondorf's own systems are off while it's played, and back on when it's left), in the Legendary Hero's look (his
// white tunic, his armour, the cape of Light, his gold glow: GanondorfHeroLink.cpp) and with his moveset on top of
// Link's own:
//  - levitation (borrowed from Ganondorf): L held rises, Z sinks, the stick glides, A lets go (floating down, no fall
//    damage). B in the air: a slash
//  - his sword arts:
//      Aether        L + B: up into the air over the foe, and down on him blade first, a ring of light where he lands
//      Astra         Z-targeting, L + B: five strikes in a blink, each from another side of him
//      Helm Splitter Z-targeting, R + B: a shield bash, a vault over his head with a cut at the top, a slash in his back
//      Back Slice    Z-targeting, a side hop, B while in it: round to his back, a jumping slice into it
//      Mortal Draw   sword sheathed, standing still, a foe in reach, B: one blow, drawn and struck (most fall to it)
//      Flurry Rush   a back flip or side hop just as a foe nearby attacks: the world slows, a flurry of blows
//  - his specials (each its own wait, no magic needed):
//      D-pad Up      Light Aura: light bursting out of him (it hurts everything round him), his glow blazing
//      D-pad Down    Hammer of Justice: a slam into the ground (from the air too), and boulders of light rising out
//                    of it, off at the foes round him one after another
//      D-pad Left    a bombchu barrage, out in a fan
//      D-pad Right   the Sages' bind: six beams of light in the Sages' colours hold the foe (and those by him) still
// His blows are his own strikes (Link's own kind: enemies take them as they take his sword, his jump attack, his
// hammer, his Light Arrows), so every enemy reacts as the game has it. Every number is tunable (legend.*).
#include "soh/Enhancements/game-interactor/GameInteractor.h"
#include "soh/ShipInit.hpp"
#include "soh/cvar_prefixes.h"
#include <libultraship/bridge/consolevariablebridge.h>
#include <ship/Context.h>
#include <ship/window/Window.h>
#include <ship/window/gui/GuiWindow.h>
#include <cctype>
#include <cmath>
#include <string>

extern "C" {
#include "z64.h"
#include "macros.h"
#include "functions.h"
#include "variables.h"
#include "objects/gameplay_keep/gameplay_keep.h"
#include "GanondorfTuning.h"
#include "GanondorfLegendLink.h"
#include "GanondorfLegendText.h"
extern PlayState* gPlayState;
void Player_PlayVoiceSfx(Player* player, u16 sfxId);
}

// soh/Enhancements/debugger/debugSaveEditor.cpp: a name's letter, in the save's own lettering
char decodePlayerNameChar(uint8_t code, uint8_t language);

#define CVAR_LEGEND(v) CVAR_ENHANCEMENT("PlayAsGanondorf.Legend" v)
#define CVAR_GDF_ENABLED CVAR_ENHANCEMENT("PlayAsGanondorf.Enabled")
#define ANIM(name) ((LinkAnimationHeader*)(void*)(name))

namespace {

void SaveCVars() {
    Ship::Context::GetRawInstance()->GetWindow()->GetGui()->SaveConsoleVariablesNextFrame();
}

s32 Tune(const char* key, f32 def, s32 lo, s32 hi) {
    return CLAMP((s32)GdfTune(key, def), lo, hi);
}

bool sLegendFile = false; // the file being played is a Legendary one (decided as it's loaded)
u32 sFilteredFrame = 0;   // the last frame his input was read (none: a cutscene has him, nothing of his runs)

enum LegendArt : u8 {
    LA_NONE,
    LA_AETHER,
    LA_ASTRA,
    LA_HELM,
    LA_BACKSLICE,
    LA_MORTAL,
    LA_FLURRY,
    LA_AIRSLASH,
    LA_AURA,
    LA_HAMMER,
    LA_CHUS,
    LA_BIND,
};

enum Special : u8 { SP_AURA, SP_HAMMER, SP_CHUS, SP_BIND, SP_COUNT };

struct LegendState {
    Player* player = nullptr; // (the player these are for: a new scene, a new one)
    u8 art = LA_NONE;
    s16 t = 0;
    Actor* foe = nullptr;
    Vec3f foePos = { 0.0f, 0.0f, 0.0f }; // (where he was, if he's gone)
    Vec3f from = { 0.0f, 0.0f, 0.0f };
    Vec3f to = { 0.0f, 0.0f, 0.0f };
    f32 artY = 0.0f;
    s16 artYaw = 0;
    s32 artTurn = 0;
    bool struck = false;
    bool aloft = false;   // (the art began in the air)
    bool pin = false;     // his height held where the art puts him, after the game's own physics
    f32 pinY = 0.0f;
    s16 artCd = 0;
    s16 cd[SP_COUNT] = {};
    // levitation
    bool levitating = false;
    bool soft = false;    // floating down after it (or after an art in the air): no fall damage
    bool needFreshL = false;
    s16 lHeld = 0;
    f32 levY = 0.0f;
    f32 levSpeed = 0.0f;
    s16 moveYaw = 0;
    // reading his moves
    s16 still = 0;        // frames standing still, sword away
    s16 hopWindow = 0;    // a side hop under way (B in it: Back Slice)
    bool wasHopping = false;
    // the arts' after-effects
    s16 auraT = 0;        // his glow blazing
    s16 slowT = 0;        // Flurry Rush: the world slowed
    s16 bindT = 0;
};
LegendState sL;

u32 sThreatFrame = 0;     // the last frame a foe near him attacked (a strike of its own out, near him)
Actor* sThreat = nullptr;

// ---- Little things ----

void Anim(PlayState* play, Player* p, const char* anim, bool loop, f32 morph = -6.0f) {
    LinkAnimationHeader* a = ANIM(anim);
    LinkAnimation_Change(play, &p->skelAnime, a, 1.0f, 0.0f, (f32)Animation_GetLastFrame(a),
                         (u8)(loop ? ANIMMODE_LOOP : ANIMMODE_ONCE), morph);
}

void Sound(Player* p, u16 sfx) {
    Audio_PlayActorSound2(&p->actor, sfx);
}

void Voice(Player* p, u16 sfx) {
    Player_PlayVoiceSfx(p, sfx);
}

void Sparkles(PlayState* play, Vec3f* at, s32 count, u8 r, u8 g, u8 b, f32 spread = 50.0f) {
    static Vec3f accel = { 0.0f, 0.0f, 0.0f };
    Color_RGBA8 prim = { 255, 255, 255, 255 };
    Color_RGBA8 env = { r, g, b, 0 };

    for (s32 i = 0; i < count; i++) {
        Vec3f pos = { at->x + Rand_CenteredFloat(spread), at->y + Rand_ZeroFloat(spread * 1.4f),
                      at->z + Rand_CenteredFloat(spread) };
        Vec3f vel = { 0.0f, 1.0f + Rand_ZeroFloat(1.5f), 0.0f };
        EffectSsKiraKira_SpawnDispersed(play, &pos, &vel, &accel, &prim, &env, 1200, 16);
    }
}

void SparkleAt(PlayState* play, Vec3f* at, u8 r, u8 g, u8 b, s16 scale = 900) {
    static Vec3f accel = { 0.0f, 0.0f, 0.0f };
    Color_RGBA8 prim = { 255, 255, 255, 255 };
    Color_RGBA8 env = { r, g, b, 0 };
    Vec3f vel = { Rand_CenteredFloat(1.0f), 0.6f + Rand_ZeroFloat(1.0f), Rand_CenteredFloat(1.0f) };

    EffectSsKiraKira_SpawnDispersed(play, at, &vel, &accel, &prim, &env, scale, 14);
}

void LightRing(PlayState* play, Vec3f at, u8 r, u8 g, u8 b, s16 scale, s16 step, s16 life) {
    static Vec3f zero = { 0.0f, 0.0f, 0.0f };
    Color_RGBA8 prim = { 255, 255, 255, 255 };
    Color_RGBA8 env = { r, g, b, 255 };

    EffectSsBlast_Spawn(play, &at, &zero, &zero, &prim, &env, scale, step, 35, life);
}

const Color_RGB8 sSageColor[6] = { { 255, 255, 150 }, { 60, 255, 60 },  { 255, 80, 30 },
                                   { 60, 120, 255 },  { 200, 60, 255 }, { 255, 160, 40 } };

Vec3f AheadOf(Player* p, f32 up, f32 ahead) {
    s16 yaw = p->actor.shape.rot.y;
    return { p->actor.world.pos.x + Math_SinS(yaw) * ahead, p->actor.world.pos.y + up,
             p->actor.world.pos.z + Math_CosS(yaw) * ahead };
}

void Face(Player* p, s16 yaw) {
    p->actor.shape.rot.y = p->actor.world.rot.y = p->yaw = yaw;
}

f32 FloorUnder(PlayState* play, Vec3f at, f32 up = 60.0f) {
    CollisionPoly* poly;
    s32 bgId;

    at.y += up;
    return BgCheck_EntityRaycastFloor3(&play->colCtx, &poly, &bgId, &at);
}

// Is there floor there, not far below? (nothing he does carries him off a ledge or into a void)
bool FloorAt(PlayState* play, Vec3f at, f32 fromY) {
    at.y = fromY;
    f32 floorY = FloorUnder(play, at, 50.0f);
    return (floorY > (BGCHECK_Y_MIN + 1.0f)) && (floorY > fromY - GdfTune("legend.max_drop", 120.0f));
}

// Not through a wall: as far along the way as the room allows
Vec3f ClampToRoom(PlayState* play, Vec3f from, Vec3f to) {
    CollisionPoly* poly;
    s32 bgId;
    Vec3f hit;
    Vec3f a = from, b = to;

    a.y += 30.0f;
    b.y += 30.0f;
    if (BgCheck_EntityLineTest1(&play->colCtx, &a, &b, &hit, &poly, true, false, false, true, &bgId)) {
        f32 d = Math_Vec3f_DistXZ(&a, &hit);
        f32 all = MAX(Math_Vec3f_DistXZ(&a, &b), 0.001f);
        f32 u = MAX((d - 20.0f) / all, 0.0f);
        return { from.x + (to.x - from.x) * u, to.y, from.z + (to.z - from.z) * u };
    }
    return to;
}

bool ToFloor(PlayState* play, Player* p) {
    f32 floorY = FloorUnder(play, p->actor.world.pos, 60.0f);

    if (floorY > (BGCHECK_Y_MIN + 1.0f)) {
        p->actor.world.pos.y = floorY;
        p->actor.velocity.y = 0.0f;
        return true;
    }
    return false;
}

// ---- His foes ----

bool Hostile(Actor* a) {
    return (a != nullptr) && (a->update != nullptr) &&
           ((a->category == ACTORCAT_ENEMY) || (a->category == ACTORCAT_BOSS)) &&
           !((a->category == ACTORCAT_ENEMY) && (a->colChkInfo.health == 0) && (a->colChkInfo.damageTable != nullptr));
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

// (locked on: the game keeps its lock-on actor only while he's locked on to it)
Actor* Targeted(Player* p) {
    Actor* f = p->focusActor;
    return Hostile(f) ? f : nullptr;
}

// The one he means: the one he's targeting, or the nearest in reach (those in front first)
Actor* FindFoe(PlayState* play, Player* p, f32 range) {
    Actor* f = Targeted(p);
    if ((f != nullptr) && (Actor_WorldDistXYZToActor(&p->actor, f) < range * 1.5f)) {
        return f;
    }
    Actor* best = nullptr;
    f32 bestScore = FLT_MAX;
    for (s32 cat : { ACTORCAT_ENEMY, ACTORCAT_BOSS }) {
        for (Actor* a = play->actorCtx.actorLists[cat].head; a != nullptr; a = a->next) {
            if (!Hostile(a)) {
                continue;
            }
            f32 d = Actor_WorldDistXYZToActor(&p->actor, a);
            if (d > range) {
                continue;
            }
            s16 off = (s16)(Actor_WorldYawTowardActor(&p->actor, a) - p->actor.shape.rot.y);
            f32 score = d * ((ABS(off) < 0x3000) ? 1.0f : 1.6f);
            if (score < bestScore) {
                bestScore = score;
                best = a;
            }
        }
    }
    return best;
}

// Where he is (his middle), or where he was
Vec3f FoeAt(PlayState* play) {
    if (StillThere(play, sL.foe)) {
        sL.foePos = sL.foe->world.pos;
    } else {
        sL.foe = nullptr;
    }
    return sL.foePos;
}

f32 FoeMid() {
    if (sL.foe == nullptr) {
        return 35.0f;
    }
    return CLAMP((sL.foe->focus.pos.y - sL.foe->world.pos.y), 15.0f, 120.0f);
}

// ---- His blows ----

struct Strike {
    ColliderCylinder col;
    bool made = false;
};
Strike sBlade, sWave, sOrbHit[6];

ColliderCylinderInit sStrikeInit = {
    { COLTYPE_NONE, AT_ON | AT_TYPE_PLAYER, AC_NONE, OC1_NONE, OC2_NONE, COLSHAPE_CYLINDER },
    { ELEMTYPE_UNK2, { DMG_SLASH_MASTER, 0x00, 0x02 }, { 0x00000000, 0x00, 0x00 }, TOUCH_ON | TOUCH_SFX_NORMAL,
      BUMP_NONE, OCELEM_NONE },
    { 40, 60, 0, { 0, 0, 0 } },
};

// A blow of his: everything in it this frame takes it (as it takes the kind of blow it is: dmg)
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

// One of his sword's blows at the foe (where he is, or the point he struck at)
void StrikeFoe(PlayState* play, Player* p, const char* dmgKey, f32 dmgDef, u32 dmg) {
    Vec3f at = (sL.foe != nullptr) ? FoeAt(play) : AheadOf(p, 0.0f, 55.0f);
    f32 r = GdfTune("legend.strike_radius", 55.0f);

    StrikeAt(play, p, sBlade, at, r, 30.0f, 90.0f, dmg, (u8)Tune(dmgKey, dmgDef, 0, 255));
    at.y += FoeMid();
    Sparkles(play, &at, 8, 255, 240, 170, 30.0f);
}

const u32 kSword = DMG_SLASH_MASTER;
const u32 kJump = DMG_JUMP_MASTER;
const u32 kLight = DMG_ARROW_LIGHT;

// The sword in his hand (whichever he has on B)
s32 SwordAction() {
    switch (gSaveContext.equips.buttonItems[0]) {
        case ITEM_SWORD_KOKIRI:
            return PLAYER_IA_SWORD_KOKIRI;
        case ITEM_SWORD_MASTER:
            return PLAYER_IA_SWORD_MASTER;
        case ITEM_SWORD_BGS:
        case ITEM_SWORD_KNIFE:
            return PLAYER_IA_SWORD_BIGGORON;
        default:
            return PLAYER_IA_NONE;
    }
}

void SwordInHand(Player* p) {
    s32 ia = SwordAction();
    if ((ia == PLAYER_IA_NONE) || (p->heldItemAction == ia)) {
        return;
    }
    p->itemAction = p->heldItemAction = (s8)ia;
    Player_SetModelGroup(p, Player_ActionToModelGroup(p, ia));
}

// ---- When he may ----

bool Busy(PlayState* play, Player* p) {
    return (p->stateFlags1 &
            (PLAYER_STATE1_LOADING | PLAYER_STATE1_TALKING | PLAYER_STATE1_DEAD | PLAYER_STATE1_GETTING_ITEM |
             PLAYER_STATE1_CARRYING_ACTOR | PLAYER_STATE1_CHARGING_SPIN_ATTACK | PLAYER_STATE1_HANGING_OFF_LEDGE |
             PLAYER_STATE1_CLIMBING_LEDGE | PLAYER_STATE1_FIRST_PERSON | PLAYER_STATE1_CLIMBING_LADDER |
             PLAYER_STATE1_ON_HORSE | PLAYER_STATE1_USING_BOOMERANG | PLAYER_STATE1_DAMAGED | PLAYER_STATE1_IN_WATER |
             PLAYER_STATE1_IN_ITEM_CS | PLAYER_STATE1_IN_CUTSCENE | PLAYER_STATE1_HOOKSHOT_FALLING |
             PLAYER_STATE1_READY_TO_FIRE | PLAYER_STATE1_SWINGING_BOTTLE)) ||
           (p->stateFlags2 & (PLAYER_STATE2_GRABBED_BY_ENEMY | PLAYER_STATE2_FROZEN | PLAYER_STATE2_CRAWLING |
                              PLAYER_STATE2_UNDERWATER | PLAYER_STATE2_OCARINA_PLAYING)) ||
           (p->stateFlags3 & PLAYER_STATE3_FLYING_WITH_HOOKSHOT) || (p->heldActor != nullptr) || (p->unk_6AD != 0) ||
           (p->csAction != 0) || (gSaveContext.health <= 0) || Player_InCsMode(play) ||
           (play->transitionTrigger != TRANS_TRIGGER_OFF) || (play->msgCtx.msgMode != MSGMODE_NONE) ||
           (p->actor.parent != nullptr);
}

// His sword arts: a sword on B, and his hands free of anything else
bool CanArt(PlayState* play, Player* p) {
    return !Busy(play, p) && (SwordAction() != PLAYER_IA_NONE) && (sL.artCd == 0) &&
           ((p->heldItemAction == PLAYER_IA_NONE) || (Player_GetMeleeWeaponHeld(p) != 0));
}

bool Grounded(Player* p) {
    return (p->actor.bgCheckFlags & BGCHECKFLAG_GROUND) != 0;
}

// ---- The arts ----

void StartArt(PlayState* play, Player* p, u8 art, Actor* foe) {
    sL.art = art;
    sL.t = 0;
    sL.foe = foe;
    sL.foePos = (foe != nullptr) ? foe->world.pos : AheadOf(p, 0.0f, 90.0f);
    sL.struck = false;
    sL.pin = false;
    sL.aloft = !Grounded(p) || sL.levitating;
    sL.from = p->actor.world.pos;
    p->linearVelocity = 0.0f;
    p->actor.speedXZ = 0.0f;
    p->meleeWeaponState = 0;
    p->stateFlags1 &= ~(PLAYER_STATE1_SHIELDING | PLAYER_STATE1_JUMPING | PLAYER_STATE1_FREEFALL);
    p->stateFlags2 &= ~(PLAYER_STATE2_HOPPING | PLAYER_STATE2_SPIN_ATTACKING | PLAYER_STATE2_SWORD_LUNGE);
    p->stateFlags3 |= PLAYER_STATE3_PAUSE_ACTION_FUNC;
    if ((art != LA_CHUS) && (art != LA_AURA) && (art != LA_BIND)) {
        SwordInHand(p);
    }
}

void EndArt(PlayState* play, Player* p) {
    u8 art = sL.art;

    sL.art = LA_NONE;
    sL.pin = false;
    sL.artCd = (s16)Tune("legend.art_wait", 8.0f, 0, 600);
    if (art == LA_FLURRY) {
        sL.slowT = MIN(sL.slowT, (s16)8); // (the world back to its pace)
    }
    p->actor.velocity.y = 0.0f;
    if (sL.levitating) {
        sL.levY = p->actor.world.pos.y; // (still up: he hovers on where the art left him)
        Anim(play, p, gPlayerAnim_link_fighter_wait_long, true, -6.0f);
        return;
    }
    p->stateFlags3 &= ~PLAYER_STATE3_PAUSE_ACTION_FUNC;
    if (!Grounded(p) && (p->actor.world.pos.y - p->actor.floorHeight > 5.0f)) {
        sL.soft = true; // (left up in the air: he floats down)
    }
    p->fallStartHeight = (s16)p->actor.world.pos.y;
    p->fallDistance = 0;
    play->func_11D54(p, play); // (back to standing ready)
}

// Aether: up after his sword into the air over the foe, a moment at the top, then straight down onto him, blade
// first, and a ring of light where he lands
void RunAether(PlayState* play, Player* p, s16 t) {
    s16 rise = (s16)Tune("legend.aether_rise", 14.0f, 4, 60);
    s16 hang = (s16)Tune("legend.aether_hang", 5.0f, 0, 60);
    Vec3f foe = FoeAt(play);

    if (t == 0) {
        Anim(play, p, gPlayerAnim_link_fighter_Lpower_jump_kiru, false, -2.0f);
        Voice(p, NA_SE_VO_LI_SWORD_L);
        Sound(p, NA_SE_IT_SWORD_CHARGE);
        sL.to = ClampToRoom(play, sL.from, foe);
        sL.artY = MAX(foe.y, sL.from.y) + GdfTune("legend.aether_height", 200.0f);
        sL.artTurn = 0;
    }
    if (t <= rise) {
        f32 u = (f32)t / rise;
        p->actor.world.pos.x = sL.from.x + (sL.to.x - sL.from.x) * u;
        p->actor.world.pos.z = sL.from.z + (sL.to.z - sL.from.z) * u;
        p->actor.world.pos.y = sL.from.y + (sL.artY - sL.from.y) * sinf(u * (f32)M_PI * 0.5f);
        Face(p, Math_Vec3f_Yaw(&sL.from, &sL.to));
        sL.pin = true;
        sL.pinY = p->actor.world.pos.y;
        Vec3f at = p->actor.world.pos;
        Sparkles(play, &at, 2, 255, 240, 170, 30.0f);
        return;
    }
    if (t <= rise + hang) {
        sL.pinY = sL.artY;
        if (t == rise + hang) {
            Anim(play, p, gPlayerAnim_link_fighter_Lpower_jump_kiru_hit, false, -1.0f);
            Sound(p, NA_SE_IT_SWORD_SWING_HARD);
        }
        return;
    }
    if (sL.artTurn == 0) {
        // down, onto him
        f32 floorY = FloorUnder(play, p->actor.world.pos, 10.0f);

        p->actor.world.pos.y -= GdfTune("legend.aether_fall", 40.0f);
        sL.pinY = p->actor.world.pos.y;
        Vec3f at = p->actor.world.pos;
        at.y += 30.0f;
        Sparkles(play, &at, 2, 255, 255, 200, 30.0f);
        if (!sL.struck && (sL.foe != nullptr) &&
            (Math_Vec3f_DistXYZ(&p->actor.world.pos, &foe) < GdfTune("legend.aether_reach", 110.0f))) {
            sL.struck = true;
            StrikeFoe(play, p, "legend.aether_damage", 4.0f, kJump);
        }
        if ((floorY > (BGCHECK_Y_MIN + 1.0f)) && (p->actor.world.pos.y <= floorY)) {
            Vec3f ring = p->actor.world.pos;

            p->actor.world.pos.y = floorY;
            sL.pin = false;
            Anim(play, p, gPlayerAnim_link_fighter_jump_kiru_finsh_end, false, -1.0f);
            Sound(p, NA_SE_IT_EXPLOSION_LIGHT);
            Sound(p, NA_SE_PL_LAND);
            ring.y = floorY + 5.0f;
            LightRing(play, ring, 255, 220, 80, 20, 40, 14);
            LightRing(play, ring, 255, 255, 230, 10, 25, 10);
            Sparkles(play, &ring, 16, 255, 240, 170);
            // the ring of light strikes all round where he lands
            StrikeAt(play, p, sWave, ring, GdfTune("legend.aether_wave", 140.0f), 20.0f, 80.0f, kLight,
                     (u8)Tune("legend.aether_wave_damage", 2.0f, 0, 255));
            sL.artTurn = 1;
            sL.artY = 0.0f;
        } else if (t > rise + hang + 60) {
            EndArt(play, p); // (nothing under him)
        }
        return;
    }
    sL.artY += 1.0f;
    if (sL.artY > 12.0f) {
        EndArt(play, p);
    }
}

// Astra: five strikes in a blink, each from another side of the foe (he flashes from one to the next, a burst of
// light where he was)
void RunAstra(PlayState* play, Player* p, s16 t) {
    s16 gap = (s16)Tune("legend.astra_gap", 6.0f, 2, 30);
    s16 count = (s16)Tune("legend.astra_count", 5.0f, 1, 9);
    s16 i = t / gap;
    s16 k = t % gap;
    Vec3f foe = FoeAt(play);

    if (t == 0) {
        sL.artYaw = (s16)Rand_CenteredFloat(65536.0f);
        Voice(p, NA_SE_VO_LI_SWORD_L);
    }
    if (i >= count) {
        EndArt(play, p);
        return;
    }
    if (sL.aloft) {
        sL.pin = true;
        sL.pinY = foe.y;
    }
    if (k != 0) {
        return;
    }
    Vec3f was = p->actor.world.pos;
    s16 a = (s16)(sL.artYaw + i * (s16)(0x10000 / MAX(count, 1)) * 2 + (s16)Rand_CenteredFloat(0x1000));
    f32 r = GdfTune("legend.astra_radius", 70.0f);
    Vec3f to = { foe.x + Math_SinS(a) * r, sL.aloft ? foe.y : was.y, foe.z + Math_CosS(a) * r };

    was.y += 40.0f;
    Sparkles(play, &was, 6, 255, 240, 170);
    if (!sL.aloft && !FloorAt(play, to, foe.y + 20.0f)) {
        to = p->actor.world.pos; // (no floor there: from where he is)
    }
    to = ClampToRoom(play, foe, to);
    p->actor.world.pos = p->actor.prevPos = to;
    if (!sL.aloft) {
        ToFloor(play, p);
    }
    Face(p, Math_Vec3f_Yaw(&to, &foe));
    Anim(play, p, (i % 2) ? gPlayerAnim_link_fighter_Lside_kiru : gPlayerAnim_link_fighter_Rside_kiru, false, -1.0f);
    Sound(p, NA_SE_IT_SWORD_SWING_HARD);
    Sound(p, NA_SE_EV_FAIRY_DASH);
    if (i > 0) {
        Voice(p, NA_SE_VO_LI_SWORD_N);
    }
    StrikeFoe(play, p, "legend.astra_damage", 2.0f, kSword);
    to.y += 40.0f;
    Sparkles(play, &to, 4, 255, 255, 200);
}

// Helm Splitter: a bash of his shield, a vault over the foe's head with a cut at the top, down behind him, and a
// turning slash into his back
void RunHelm(PlayState* play, Player* p, s16 t) {
    s16 bash = (s16)Tune("legend.helm_bash", 6.0f, 1, 40);
    s16 vault = (s16)Tune("legend.helm_vault", 16.0f, 4, 60);
    Vec3f foe = FoeAt(play);
    f32 d = Math_Vec3f_DistXZ(&p->actor.world.pos, &foe);

    if (t == 0) {
        Anim(play, p, gPlayerAnim_link_fighter_defense, false, -2.0f);
        Sound(p, NA_SE_IT_SHIELD_POSTURE);
        Voice(p, NA_SE_VO_LI_SWORD_N);
    }
    if (t < bash) {
        Face(p, Math_Vec3f_Yaw(&p->actor.world.pos, &foe));
        if (d > GdfTune("legend.helm_bash_reach", 60.0f)) {
            Vec3f to = AheadOf(p, 0.0f, GdfTune("legend.helm_bash_speed", 14.0f));
            if (FloorAt(play, to, p->actor.world.pos.y)) {
                to = ClampToRoom(play, p->actor.world.pos, to);
                p->actor.world.pos.x = to.x;
                p->actor.world.pos.z = to.z;
            }
        }
        return;
    }
    if (t == bash) {
        Vec3f at = AheadOf(p, 30.0f, 45.0f);

        Sound(p, NA_SE_IT_SHIELD_BOUND);
        Sparkles(play, &at, 10, 255, 255, 230);
        if (d < GdfTune("legend.helm_bash_reach", 60.0f) + 50.0f) {
            StrikeAt(play, p, sBlade, AheadOf(p, 0.0f, 45.0f), 45.0f, 20.0f, 80.0f, DMG_SHIELD,
                     (u8)Tune("legend.helm_bash_damage", 0.0f, 0, 255));
        }
        // the vault: from here over his head to as far behind him
        s16 yaw = Math_Vec3f_Yaw(&p->actor.world.pos, &foe);
        f32 r = GdfTune("legend.helm_land_behind", 80.0f);
        Vec3f land = { foe.x + Math_SinS(yaw) * r, p->actor.world.pos.y, foe.z + Math_CosS(yaw) * r };

        sL.from = p->actor.world.pos;
        sL.to = FloorAt(play, land, p->actor.world.pos.y) ? ClampToRoom(play, foe, land) : sL.from;
        sL.artYaw = yaw;
        sL.artY = MAX(foe.y, sL.from.y) + GdfTune("legend.helm_height", 160.0f);
        Anim(play, p, gPlayerAnim_link_fighter_front_jump, false, -1.0f);
        Sound(p, NA_SE_PL_JUMP);
        Voice(p, NA_SE_VO_LI_AUTO_JUMP);
        return;
    }
    if (t <= bash + vault) {
        f32 u = (f32)(t - bash) / vault;

        p->actor.world.pos.x = sL.from.x + (sL.to.x - sL.from.x) * u;
        p->actor.world.pos.z = sL.from.z + (sL.to.z - sL.from.z) * u;
        p->actor.world.pos.y = sL.from.y + (sL.to.y - sL.from.y) * u + (sL.artY - sL.from.y) * sinf(u * (f32)M_PI);
        sL.pin = true;
        sL.pinY = p->actor.world.pos.y;
        Face(p, sL.artYaw);
        Vec3f at = p->actor.world.pos;
        Sparkles(play, &at, 2, 255, 240, 170, 30.0f);
        // the cut at the top, down into his head
        if (!sL.struck && (u >= 0.45f)) {
            sL.struck = true;
            Anim(play, p, gPlayerAnim_link_fighter_jump_kiru_finsh, false, -1.0f);
            Sound(p, NA_SE_IT_SWORD_SWING_HARD);
            StrikeFoe(play, p, "legend.helm_damage", 4.0f, kJump);
            Vec3f top = foe;
            top.y += FoeMid() + 40.0f;
            LightRing(play, top, 255, 245, 200, 12, 30, 10);
        }
        if (t == bash + vault) {
            sL.pin = false;
            ToFloor(play, p);
            Sound(p, NA_SE_PL_LAND);
            // turning, the slash into his back
            Face(p, Math_Vec3f_Yaw(&p->actor.world.pos, &foe));
            Anim(play, p, gPlayerAnim_link_fighter_turn_kiruR, false, -1.0f);
            Sound(p, NA_SE_IT_SWORD_SWING_HARD);
            Voice(p, NA_SE_VO_LI_SWORD_L);
        }
        return;
    }
    if (t == bash + vault + 4) {
        if (d < GdfTune("legend.helm_back_reach", 130.0f)) {
            StrikeFoe(play, p, "legend.helm_back_damage", 2.0f, kSword);
        }
    }
    if (t > bash + vault + 16) {
        EndArt(play, p);
    }
}

// Back Slice: round the foe to his back, turning it into a jumping slice
void RunBackSlice(PlayState* play, Player* p, s16 t) {
    s16 roll = (s16)Tune("legend.backslice_roll", 12.0f, 4, 60);
    s16 jump = (s16)Tune("legend.backslice_jump", 10.0f, 4, 60);
    Vec3f foe = FoeAt(play);

    if (t == 0) {
        // from where he is round to the foe's back, the short way
        s16 a0 = Math_Vec3f_Yaw(&foe, &p->actor.world.pos);
        s16 a1 = (sL.foe != nullptr) ? (s16)(sL.foe->shape.rot.y + 0x8000) : (s16)(a0 + 0x8000);
        sL.artYaw = a0;
        sL.artTurn = (s16)(a1 - a0);
        sL.artY = CLAMP(Math_Vec3f_DistXZ(&foe, &p->actor.world.pos), 60.0f, 110.0f);
        ToFloor(play, p);
        Anim(play, p, (sL.artTurn > 0) ? gPlayerAnim_link_fighter_Lside_jump : gPlayerAnim_link_fighter_Rside_jump,
             false, -2.0f);
        Sound(p, NA_SE_PL_ROLL);
        Voice(p, NA_SE_VO_LI_SWORD_N);
    }
    if (t <= roll) {
        f32 u = (f32)t / roll;
        s16 a = (s16)(sL.artYaw + (s32)(sL.artTurn * u));
        Vec3f to = { foe.x + Math_SinS(a) * sL.artY, p->actor.world.pos.y, foe.z + Math_CosS(a) * sL.artY };

        if (FloorAt(play, to, p->actor.world.pos.y)) {
            to = ClampToRoom(play, p->actor.world.pos, to);
            p->actor.world.pos.x = to.x;
            p->actor.world.pos.z = to.z;
        }
        Face(p, Math_Vec3f_Yaw(&p->actor.world.pos, &foe));
        if ((t % 2) == 0) {
            Vec3f at = p->actor.world.pos;
            Sparkles(play, &at, 1, 255, 240, 170, 30.0f);
        }
        if (t == roll) {
            sL.from = p->actor.world.pos;
            Anim(play, p, gPlayerAnim_link_fighter_jump_rollkiru, false, -1.0f);
            Sound(p, NA_SE_IT_ROLLING_CUT);
            Voice(p, NA_SE_VO_LI_SWORD_L);
        }
        return;
    }
    if (t <= roll + jump) {
        f32 u = (f32)(t - roll) / jump;
        s16 yaw = Math_Vec3f_Yaw(&sL.from, &foe);
        f32 in = MAX(Math_Vec3f_DistXZ(&sL.from, &foe) - 45.0f, 0.0f);
        Vec3f to = { sL.from.x + Math_SinS(yaw) * in * u, sL.from.y, sL.from.z + Math_CosS(yaw) * in * u };

        to = ClampToRoom(play, sL.from, to);
        p->actor.world.pos.x = to.x;
        p->actor.world.pos.z = to.z;
        p->actor.world.pos.y = sL.from.y + GdfTune("legend.backslice_hop", 40.0f) * sinf(u * (f32)M_PI);
        sL.pin = true;
        sL.pinY = p->actor.world.pos.y;
        Face(p, yaw);
        if (!sL.struck && (u >= 0.5f)) {
            sL.struck = true;
            Sound(p, NA_SE_IT_SWORD_SWING_HARD);
            StrikeFoe(play, p, "legend.backslice_damage", 4.0f, kJump);
        }
        if (t == roll + jump) {
            sL.pin = false;
            ToFloor(play, p);
            Sound(p, NA_SE_PL_LAND);
        }
        return;
    }
    if (t > roll + jump + 8) {
        EndArt(play, p);
    }
}

// Mortal Draw: still, his sword away; then in one movement it's out and through the foe, and back
void RunMortal(PlayState* play, Player* p, s16 t) {
    Vec3f foe = FoeAt(play);

    if (t == 0) {
        Sound(p, NA_SE_IT_SWORD_CHARGE);
        Face(p, Math_Vec3f_Yaw(&p->actor.world.pos, &foe));
        // in, to where his blade reaches him
        f32 d = Math_Vec3f_DistXZ(&p->actor.world.pos, &foe);
        f32 in = MAX(d - GdfTune("legend.mortal_stand", 50.0f), 0.0f);
        Vec3f to = AheadOf(p, 0.0f, in);
        if (FloorAt(play, to, p->actor.world.pos.y)) {
            to = ClampToRoom(play, p->actor.world.pos, to);
            Vec3f was = p->actor.world.pos;
            was.y += 40.0f;
            Sparkles(play, &was, 6, 255, 240, 170, 30.0f);
            p->actor.world.pos.x = to.x;
            p->actor.world.pos.z = to.z;
        }
        SwordInHand(p);
        Anim(play, p, gPlayerAnim_link_fighter_Lside_kiru, false, 0.0f);
        Sound(p, NA_SE_IT_SWORD_PICKOUT);
        Sound(p, NA_SE_IT_SWORD_SWING_HARD);
        Voice(p, NA_SE_VO_LI_SWORD_L);
    }
    if (t == 2) {
        // (most fall to it at once: an enemy's last of its health, whatever it is, is in this blow)
        if ((sL.foe != nullptr) && (sL.foe->category == ACTORCAT_ENEMY) &&
            Tune("legend.mortal_lethal", 1.0f, 0, 1) && (sL.foe->colChkInfo.health > 1)) {
            sL.foe->colChkInfo.health = 1;
        }
        StrikeFoe(play, p, "legend.mortal_damage", 8.0f, DMG_JUMP_GIANT);
        Vec3f at = foe;
        at.y += FoeMid();
        LightRing(play, at, 255, 240, 170, 14, 36, 12);
        Sparkles(play, &at, 20, 255, 255, 220);
        Sound(p, NA_SE_IT_EXPLOSION_LIGHT);
    }
    if (t == (s16)Tune("legend.mortal_hold", 16.0f, 4, 120)) {
        Sound(p, NA_SE_IT_SWORD_PUTAWAY);
    }
    if (t > (s16)Tune("legend.mortal_hold", 16.0f, 4, 120) + 4) {
        EndArt(play, p);
    }
}

// Flurry Rush: as the foe attacks, he's out of the way, the world slows, and he's at him with a flurry of blows
void RunFlurry(PlayState* play, Player* p, s16 t) {
    s16 dodge = (s16)Tune("legend.flurry_dodge", 8.0f, 2, 40);
    s16 count = (s16)Tune("legend.flurry_count", 8.0f, 1, 20);
    s16 gap = (s16)Tune("legend.flurry_gap", 3.0f, 1, 20);
    Vec3f foe = FoeAt(play);

    if (t == 0) {
        sL.slowT = (s16)Tune("legend.flurry_slow", 70.0f, 0, 600);
        Sound(p, NA_SE_EV_TRIFORCE_FLASH);
        Sound(p, NA_SE_IT_SWORD_CHARGE);
        ToFloor(play, p);
        Anim(play, p, gPlayerAnim_link_fighter_Lside_jump, false, -1.0f);
        sL.artYaw = Math_Vec3f_Yaw(&foe, &p->actor.world.pos);
    }
    if (t < dodge) {
        return; // (the dodge, the world going slow)
    }
    s16 k = t - dodge;
    s16 i = k / gap;
    if (i >= count) {
        if (k >= count * gap + 8) {
            EndArt(play, p);
        }
        return;
    }
    if ((k % gap) != 0) {
        return;
    }
    // round him a little each blow, in close
    static const char* sSlashes[4] = { gPlayerAnim_link_fighter_Rside_kiru, gPlayerAnim_link_fighter_Lside_kiru,
                                       gPlayerAnim_link_fighter_normal_kiru, gPlayerAnim_link_fighter_pierce_kiru };
    s16 a = (s16)(sL.artYaw + ((i % 2) ? 0x1400 : -0x1400) * ((i + 1) / 2 % 3));
    Vec3f to = { foe.x + Math_SinS(a) * 50.0f, p->actor.world.pos.y, foe.z + Math_CosS(a) * 50.0f };
    if (FloorAt(play, to, p->actor.world.pos.y)) {
        to = ClampToRoom(play, foe, to);
        p->actor.world.pos.x = to.x;
        p->actor.world.pos.z = to.z;
    }
    Face(p, Math_Vec3f_Yaw(&p->actor.world.pos, &foe));
    Anim(play, p, sSlashes[i % 4], false, -1.0f);
    Sound(p, NA_SE_IT_SWORD_SWING_HARD);
    if ((i % 3) == 0) {
        Voice(p, NA_SE_VO_LI_SWORD_N);
    }
    StrikeFoe(play, p, "legend.flurry_damage", 1.0f, kSword);
    if (i == count - 1) {
        Voice(p, NA_SE_VO_LI_SWORD_L);
        Vec3f at = foe;
        at.y += FoeMid();
        LightRing(play, at, 255, 240, 170, 14, 36, 12);
    }
}

// A slash in the air, levitating
void RunAirSlash(PlayState* play, Player* p, s16 t) {
    if (t == 0) {
        Anim(play, p, (Rand_ZeroOne() < 0.5f) ? gPlayerAnim_link_fighter_Lside_kiru : gPlayerAnim_link_fighter_Rside_kiru,
             false, -1.0f);
        Sound(p, NA_SE_IT_SWORD_SWING_HARD);
        Voice(p, NA_SE_VO_LI_SWORD_N);
    }
    if (t == 3) {
        Vec3f at = AheadOf(p, 0.0f, 50.0f);
        StrikeAt(play, p, sBlade, at, 50.0f, 40.0f, 80.0f, kSword, (u8)Tune("legend.air_damage", 2.0f, 0, 255));
        at.y += 30.0f;
        Sparkles(play, &at, 4, 255, 240, 170, 30.0f);
    }
    if (t > 12) {
        EndArt(play, p);
    }
}

// ---- The specials ----

// Light Aura: light bursting out of him, hurting everything round him, his glow blazing a while after
void RunAura(PlayState* play, Player* p, s16 t) {
    if (t == 0) {
        Anim(play, p, gPlayerAnim_link_magic_tame, false, -2.0f);
        Voice(p, NA_SE_VO_LI_SWORD_L);
        Sound(p, NA_SE_EV_TRIFORCE_FLASH);
    }
    if (t == 8) {
        Vec3f at = p->actor.world.pos;

        sL.auraT = (s16)Tune("legend.aura_glow", 90.0f, 0, 2000);
        Sound(p, NA_SE_IT_EXPLOSION_LIGHT);
        at.y += 40.0f;
        LightRing(play, at, 255, 255, 230, 30, 90, 16);
        LightRing(play, at, 255, 220, 100, 20, 60, 22);
        Sparkles(play, &at, 30, 255, 240, 170, 80.0f);
        StrikeAt(play, p, sWave, p->actor.world.pos, GdfTune("legend.aura_radius", 160.0f), 40.0f, 140.0f, kLight,
                 (u8)Tune("legend.aura_damage", 2.0f, 0, 255));
    }
    if (t > 22) {
        EndArt(play, p);
    }
}

// The Hammer of Justice: up, and down into the ground (from the air: straight down), the ground shaking, light
// bursting out of it; and boulders of light rising round him, held over his head, then off at his foes one by one
struct Orb {
    bool on = false;
    Vec3f pos = { 0.0f, 0.0f, 0.0f };
    Vec3f home = { 0.0f, 0.0f, 0.0f };
    Actor* target = nullptr;
    s16 t = 0;
    s16 hold = 0;
    s16 flying = 0;
};
Orb sOrbs[6];

void LaunchOrbs(PlayState* play, Player* p) {
    s32 n = Tune("legend.hammer_boulders", 4.0f, 1, ARRAY_COUNT(sOrbs));
    f32 side = GdfTuneAt("legend.boulder_hold_at", 0, 70.0f);
    f32 up = GdfTuneAt("legend.boulder_hold_at", 1, 130.0f);
    s16 yaw = p->actor.shape.rot.y;

    for (s32 i = 0, made = 0; (i < ARRAY_COUNT(sOrbs)) && (made < n); i++) {
        if (sOrbs[i].on) {
            continue;
        }
        Orb& b = sOrbs[i];
        f32 off = ((f32)made - (f32)(n - 1) * 0.5f) * side;
        b = Orb();
        b.on = true;
        b.home = p->actor.world.pos;
        b.home.x += Math_CosS(yaw) * off - Math_SinS(yaw) * 20.0f;
        b.home.z += -Math_SinS(yaw) * off - Math_CosS(yaw) * 20.0f;
        b.home.y += up + 25.0f * (1.0f - fabsf(off) / MAX(side * n * 0.5f, 1.0f));
        b.pos = b.home;
        b.pos.y = p->actor.world.pos.y - 30.0f; // (out of the ground under where it'll hang)
        b.hold = (s16)(Tune("legend.boulder_hold", 20.0f, 0, 600) + made * Tune("legend.boulder_gap", 8.0f, 0, 120));
        made++;
    }
}

void UpdateOrbs(PlayState* play, Player* p) {
    for (s32 i = 0; i < ARRAY_COUNT(sOrbs); i++) {
        Orb& b = sOrbs[i];
        if (!b.on) {
            continue;
        }
        b.t++;
        if (b.t <= b.hold) {
            // up out of the ground, and held there
            Math_ApproachF(&b.pos.x, b.home.x, 0.3f, 20.0f);
            Math_ApproachF(&b.pos.y, b.home.y, 0.25f, 20.0f);
            Math_ApproachF(&b.pos.z, b.home.z, 0.3f, 20.0f);
            if (b.t == b.hold) {
                b.target = FindFoe(play, p, GdfTune("legend.boulder_range", 700.0f));
                Sound(p, NA_SE_IT_SWORD_SWING_HARD);
                if (b.target == nullptr) {
                    // (no one: off ahead of him)
                    Vec3f ahead = AheadOf(p, 30.0f, 400.0f);
                    b.home = ahead;
                }
            }
        } else {
            Vec3f goal = b.home;
            if (StillThere(play, b.target)) {
                goal = b.target->focus.pos;
            } else {
                b.target = nullptr;
            }
            f32 speed = GdfTune("legend.boulder_speed", 16.0f);
            f32 d = Math_Vec3f_DistXYZ(&b.pos, &goal);
            b.flying++;
            if (d > 0.001f) {
                f32 step = MIN(speed, d);
                b.pos.x += (goal.x - b.pos.x) / d * step;
                b.pos.y += (goal.y - b.pos.y) / d * step;
                b.pos.z += (goal.z - b.pos.z) / d * step;
            }
            f32 floorY = FloorUnder(play, b.pos, 20.0f);
            bool ground = (floorY > BGCHECK_Y_MIN + 1.0f) && (b.pos.y <= floorY + 5.0f);
            if ((d < 30.0f) || ground || (b.flying > 90)) {
                // it bursts: a ring of light, and everything in it takes it
                Vec3f at = b.pos;
                LightRing(play, at, 255, 235, 140, 20, 50, 14);
                Sparkles(play, &at, 14, 255, 240, 170, 40.0f);
                Audio_PlayActorSound2(&p->actor, NA_SE_IT_EXPLOSION_LIGHT);
                StrikeAt(play, p, sOrbHit[i], at, GdfTune("legend.boulder_blast", 70.0f), 50.0f, 50.0f, kLight,
                         (u8)Tune("legend.boulder_damage", 2.0f, 0, 255));
                b.on = false;
                continue;
            }
        }
        // the boulder of light itself: a bright knot of sparkles, a trail behind it when it flies
        SparkleAt(play, &b.pos, 255, 245, 190, 2200);
        SparkleAt(play, &b.pos, 255, 220, 120, 1600);
        if ((b.t % 2) == 0) {
            Vec3f at = b.pos;
            at.y -= 15.0f;
            Sparkles(play, &at, 1, 255, 240, 170, 20.0f);
        }
    }
}

void RunHammer(PlayState* play, Player* p, s16 t) {
    s16 rise = (s16)Tune("legend.hammer_rise", 10.0f, 2, 60);

    if (t == 0) {
        Anim(play, p, gPlayerAnim_link_fighter_Lpower_jump_kiru, false, -2.0f);
        Voice(p, NA_SE_VO_LI_SWORD_L);
        Sound(p, NA_SE_IT_SWORD_CHARGE);
        sL.artY = sL.from.y + (sL.aloft ? 20.0f : GdfTune("legend.hammer_height", 80.0f));
        sL.artTurn = 0;
    }
    if (sL.artTurn == 0) {
        if (t <= rise) {
            f32 u = (f32)t / rise;
            p->actor.world.pos.y = sL.from.y + (sL.artY - sL.from.y) * sinf(u * (f32)M_PI * 0.5f);
            sL.pin = true;
            sL.pinY = p->actor.world.pos.y;
            if (t == rise) {
                Anim(play, p, gPlayerAnim_link_fighter_Lpower_jump_kiru_hit, false, -1.0f);
                Sound(p, NA_SE_IT_SWORD_SWING_HARD);
            }
            return;
        }
        // down, into the ground
        f32 floorY = FloorUnder(play, p->actor.world.pos, 10.0f);
        p->actor.world.pos.y -= GdfTune("legend.hammer_fall", 30.0f);
        sL.pinY = p->actor.world.pos.y;
        if ((floorY > (BGCHECK_Y_MIN + 1.0f)) && (p->actor.world.pos.y <= floorY)) {
            static Vec3f zero = { 0.0f, 0.0f, 0.0f };
            Vec3f ground = p->actor.world.pos;

            p->actor.world.pos.y = ground.y = floorY;
            sL.pin = false;
            if (sL.levitating) {
                sL.levitating = false; // (down out of the air with it: on his feet)
                sL.needFreshL = true;
            }
            Anim(play, p, gPlayerAnim_link_fighter_jump_kiru_finsh_end, false, -1.0f);
            Sound(p, NA_SE_IT_HAMMER_HIT);
            Sound(p, NA_SE_IT_BOMB_EXPLOSION);
            Sound(p, NA_SE_EV_BOX_BREAK);
            s16 q = Quake_Add(GET_ACTIVE_CAM(play), 3);
            Quake_SetSpeed(q, 24000);
            Quake_SetQuakeValues(q, (s16)Tune("legend.hammer_quake", 8.0f, 0, 60), 0, 0, 0);
            Quake_SetCountdown(q, 18);
            ground.y += 3.0f;
            LightRing(play, ground, 255, 255, 230, 40, 110, 18);
            LightRing(play, ground, 255, 220, 100, 20, 70, 24);
            EffectSsBlast_SpawnWhiteShockwave(play, &ground, &zero, &zero);
            EffectSsHahen_SpawnBurst(play, &ground, 14.0f, 0, 12, 10, 18, -1, 10, NULL);
            Sparkles(play, &ground, 40, 255, 240, 170, 80.0f);
            StrikeAt(play, p, sWave, ground, GdfTune("legend.hammer_radius", 150.0f), 20.0f, 90.0f, DMG_HAMMER_JUMP,
                     (u8)Tune("legend.hammer_damage", 4.0f, 0, 255));
            LaunchOrbs(play, p);
            sL.artTurn = 1;
            sL.t = (s16)(rise + 100); // (from here: the landing)
        } else if (t > rise + 60) {
            EndArt(play, p); // (nothing under him)
        }
        return;
    }
    if (t > rise + 100 + 14) {
        EndArt(play, p);
    }
}

// The bombchu barrage: he turns through a fan, letting one go each step (the game's own bombchus, off along the
// ground and up the walls)
void RunChus(PlayState* play, Player* p, s16 t) {
    s16 n = (s16)Tune("legend.chu_count", 6.0f, 1, 12);
    s16 gap = (s16)Tune("legend.chu_gap", 4.0f, 1, 30);
    s16 fan = (s16)(GdfTune("legend.chu_fan", 80.0f) * (0x8000 / 180.0f));

    if (t == 0) {
        sL.artYaw = p->actor.shape.rot.y;
        Anim(play, p, gPlayerAnim_link_normal_light_bom, false, -2.0f);
        Voice(p, NA_SE_VO_LI_SWORD_N);
    }
    if (((t % gap) == 0) && (t / gap < n)) {
        s16 i = t / gap;
        f32 u = (n > 1) ? ((f32)i / (f32)(n - 1) - 0.5f) : 0.0f;
        s16 yaw = (s16)(sL.artYaw + (s16)(fan * u));

        // (a bombchu let go takes the way he faces as it's let go: he turns to each)
        Face(p, yaw);
        Actor_Spawn(&play->actorCtx, play, ACTOR_EN_BOM_CHU, p->actor.world.pos.x, p->actor.world.pos.y,
                    p->actor.world.pos.z, 0, yaw, 0, 0);
        Sound(p, NA_SE_IT_BOMBCHU_MOVE);
        Vec3f at = AheadOf(p, 10.0f, 30.0f);
        Sparkles(play, &at, 3, 255, 240, 170, 20.0f);
    }
    if (t > n * gap + 6) {
        Face(p, sL.artYaw);
        EndArt(play, p);
    }
}

// The Sages' bind: his blade raised, and six beams of light in the Sages' colours come down on the foe from all
// round and hold him (and those near him) still a while
void RunBind(PlayState* play, Player* p, s16 t) {
    s16 charge = (s16)Tune("legend.bind_charge", 18.0f, 4, 120);
    Vec3f foe = FoeAt(play);

    if (t == 0) {
        SwordInHand(p);
        Anim(play, p, gPlayerAnim_link_fighter_power_kiru_start, false);
        Sound(p, NA_SE_IT_SWORD_CHARGE);
        Voice(p, NA_SE_VO_LI_SWORD_L);
        Face(p, Math_Vec3f_Yaw(&p->actor.world.pos, &foe));
    }
    if (t <= charge) {
        // the six beams coming down on him from all round
        f32 u = (f32)t / charge;
        for (s32 k = 0; k < 6; k++) {
            s16 a = (s16)(k * 0x10000 / 6 + t * 0x300);
            f32 r = 120.0f * (1.0f - u);
            Vec3f at = { foe.x + Math_SinS(a) * r, foe.y + 200.0f * (1.0f - u) + FoeMid(), foe.z + Math_CosS(a) * r };
            SparkleAt(play, &at, sSageColor[k].r, sSageColor[k].g, sSageColor[k].b, 1600);
        }
        if (t < charge) {
            return;
        }
        s16 frames = (s16)Tune("legend.bind_frames", 90.0f, 10, 255);
        f32 reach = GdfTune("legend.bind_reach", 120.0f);
        Vec3f at = foe;
        at.y += FoeMid();
        Sound(p, NA_SE_EV_TRIFORCE_FLASH);
        Sound(p, NA_SE_IT_EXPLOSION_LIGHT);
        for (s32 k = 0; k < 6; k++) {
            Sparkles(play, &at, 3, sSageColor[k].r, sSageColor[k].g, sSageColor[k].b, 40.0f);
        }
        LightRing(play, at, 255, 255, 200, 14, 40, 14);
        for (s32 cat : { ACTORCAT_ENEMY, ACTORCAT_BOSS }) {
            for (Actor* a = play->actorCtx.actorLists[cat].head; a != nullptr; a = a->next) {
                if (!Hostile(a) || (Math_Vec3f_DistXYZ(&a->world.pos, &foe) > reach)) {
                    continue;
                }
                if ((cat == ACTORCAT_BOSS) && !Tune("legend.bind_bosses", 0.0f, 0, 1)) {
                    continue; // (bosses shrug it off, unless set)
                }
                a->freezeTimer = MAX(a->freezeTimer, frames);
                Actor_SetColorFilter(a, -0x8000, -0x7F01, 0, frames); // (0x8000: grey; 0x80FF: full, and no sound)
            }
        }
        sL.bindT = frames;
        StrikeAt(play, p, sWave, foe, reach, 30.0f, 120.0f, kLight, (u8)Tune("legend.bind_damage", 1.0f, 0, 255));
    }
    if (t > charge + 14) {
        EndArt(play, p);
    }
}

void RunArt(PlayState* play, Player* p) {
    s16 t = sL.t++;

    p->stateFlags3 |= PLAYER_STATE3_PAUSE_ACTION_FUNC;
    p->linearVelocity = 0.0f;
    p->actor.speedXZ = 0.0f;
    p->actor.velocity.y = 0.0f;
    LinkAnimation_Update(play, &p->skelAnime);
    switch (sL.art) {
        case LA_AETHER:
            RunAether(play, p, t);
            break;
        case LA_ASTRA:
            RunAstra(play, p, t);
            break;
        case LA_HELM:
            RunHelm(play, p, t);
            break;
        case LA_BACKSLICE:
            RunBackSlice(play, p, t);
            break;
        case LA_MORTAL:
            RunMortal(play, p, t);
            break;
        case LA_FLURRY:
            RunFlurry(play, p, t);
            break;
        case LA_AIRSLASH:
            RunAirSlash(play, p, t);
            break;
        case LA_AURA:
            RunAura(play, p, t);
            break;
        case LA_HAMMER:
            RunHammer(play, p, t);
            break;
        case LA_CHUS:
            RunChus(play, p, t);
            break;
        case LA_BIND:
            RunBind(play, p, t);
            break;
        default:
            EndArt(play, p);
            break;
    }
    if (sL.art == LA_NONE) {
        return;
    }
    // (no art runs on for ever, whatever it waits on)
    if (sL.t > 400) {
        EndArt(play, p);
    }
}

// ---- Levitation (as Ganondorf's: L rises, Z sinks, the stick glides) ----

bool CanLevitate(PlayState* play, Player* p) {
    return !Busy(play, p) && Tune("legend.levitate", 1.0f, 0, 1);
}

void StopLevitating(PlayState* play, Player* p) {
    if (!sL.levitating) {
        return;
    }
    sL.levitating = false;
    sL.soft = true;
    sL.needFreshL = true;
    p->stateFlags3 &= ~PLAYER_STATE3_PAUSE_ACTION_FUNC;
    p->fallStartHeight = (s16)p->actor.world.pos.y;
    p->fallDistance = 0;
    play->func_11D54(p, play);
}

void StartLevitating(PlayState* play, Player* p) {
    sL.levitating = true;
    sL.soft = false;
    sL.levY = p->actor.world.pos.y;
    sL.levSpeed = p->linearVelocity;
    sL.moveYaw = p->actor.shape.rot.y;
    p->stateFlags1 &= ~(PLAYER_STATE1_SHIELDING | PLAYER_STATE1_JUMPING | PLAYER_STATE1_FREEFALL);
    p->stateFlags2 &= ~PLAYER_STATE2_HOPPING;
    p->stateFlags3 |= PLAYER_STATE3_PAUSE_ACTION_FUNC;
    SwordInHand(p);
    Anim(play, p, gPlayerAnim_link_fighter_wait_long, true, -8.0f);
    Sound(p, NA_SE_EV_FAIRY_DASH);
    Vec3f at = p->actor.world.pos;
    Sparkles(play, &at, 10, 255, 240, 170);
}

// Before Link's own update: what L, Z and the stick ask of him
void LevitateInput(PlayState* play, Player* p, Input* input) {
    p->stateFlags3 |= PLAYER_STATE3_PAUSE_ACTION_FUNC;
    p->linearVelocity = 0.0f;
    p->actor.speedXZ = 0.0f;
    p->actor.velocity.y = 0.0f;
    if (sL.art == LA_NONE) {
        LinkAnimation_Update(play, &p->skelAnime);
    }
    bool up = CHECK_BTN_ALL(input->cur.button, BTN_L);
    bool down = CHECK_BTN_ALL(input->cur.button, BTN_Z);
    f32 speed = GdfTune("legend.levitate_rise", 6.0f);

    if ((sL.art == LA_NONE) && CHECK_BTN_ALL(input->press.button, BTN_A)) {
        StopLevitating(play, p); // (let go: he floats down)
        return;
    }
    if (up && !down) {
        sL.levY += speed;
    } else if (down && !up) {
        sL.levY -= speed;
        if ((p->actor.floorHeight > BGCHECK_Y_MIN + 1.0f) && (sL.levY <= p->actor.floorHeight)) {
            p->actor.world.pos.y = p->actor.floorHeight;
            sL.levY = p->actor.floorHeight;
            StopLevitating(play, p); // (down: on his feet again)
            sL.soft = false;
            return;
        }
    }
    // around, like running: the stick, camera-relative
    f32 mag;
    s16 angle;
    func_80077D10(&mag, &angle, input);
    if ((mag < 8.0f) || (sL.art != LA_NONE)) {
        mag = 0.0f;
    }
    f32 target = (mag / 60.0f) * ((f32)R_RUN_SPEED_LIMIT / 100.0f) * GdfTune("legend.levitate_speed", 1.0f);
    Math_StepToF(&sL.levSpeed, target, (target > sL.levSpeed) ? 1.5f : 2.0f);
    Actor* focus = Targeted(p);
    if (sL.art == LA_NONE) {
        if (focus != nullptr) {
            // (locked on: facing him, gliding whichever way the stick points)
            Math_ScaledStepToS(&p->actor.shape.rot.y, Actor_WorldYawTowardActor(&p->actor, focus), 0x1800);
            if (mag > 0.0f) {
                sL.moveYaw = (s16)(Camera_GetInputDirYaw(GET_ACTIVE_CAM(play)) + angle);
            }
        } else {
            if (mag > 0.0f) {
                s16 worldYaw = (s16)(Camera_GetInputDirYaw(GET_ACTIVE_CAM(play)) + angle);
                Math_ScaledStepToS(&p->actor.shape.rot.y, worldYaw, 0x1800);
            }
            sL.moveYaw = p->actor.shape.rot.y;
        }
        p->yaw = p->actor.world.rot.y = p->actor.shape.rot.y;
    }
}

// After Link's own update: where he is (over his falling, every frame)
void LevitateApply(PlayState* play, Player* p) {
    if (sL.art == LA_NONE) {
        p->actor.world.pos.x += Math_SinS(sL.moveYaw) * sL.levSpeed;
        p->actor.world.pos.z += Math_CosS(sL.moveYaw) * sL.levSpeed;
    }
    p->actor.world.pos.y = sL.pin ? sL.pinY : sL.levY; // (an art's own height, while it runs)
    p->actor.velocity.y = 0.0f;
    // (walls and ceilings still stop him)
    Actor_UpdateBgCheckInfo(play, &p->actor, 26.0f, 18.0f, Player_GetHeight(p), 1 | 2);
    if (!sL.pin) {
        sL.levY = p->actor.world.pos.y;
    }
    p->fallStartHeight = (s16)p->actor.world.pos.y;
    p->fallDistance = 0;
    // a little gold under him, now and then
    if ((play->gameplayFrames % 4) == 0) {
        Vec3f at = p->actor.world.pos;
        at.y -= 5.0f;
        Sparkles(play, &at, 1, 255, 240, 170, 25.0f);
    }
}

// ---- Reading his moves ----

void StartSpecial(PlayState* play, Player* p, Special sp) {
    static const char* keys[SP_COUNT] = { "legend.aura_wait", "legend.hammer_wait", "legend.chu_wait",
                                          "legend.bind_wait" };
    static const f32 defs[SP_COUNT] = { 300.0f, 450.0f, 360.0f, 420.0f };
    Actor* foe = nullptr;

    if ((sL.cd[sp] > 0) || (sL.art != LA_NONE) || Busy(play, p) || !Tune("legend.specials", 1.0f, 0, 1)) {
        Sfx_PlaySfxCentered(NA_SE_SY_ERROR);
        return;
    }
    switch (sp) {
        case SP_AURA:
            StartArt(play, p, LA_AURA, nullptr);
            break;
        case SP_HAMMER:
            if (SwordAction() == PLAYER_IA_NONE) {
                Sfx_PlaySfxCentered(NA_SE_SY_ERROR);
                return;
            }
            StartArt(play, p, LA_HAMMER, nullptr);
            break;
        case SP_CHUS:
            if (!Grounded(p) || sL.levitating) {
                Sfx_PlaySfxCentered(NA_SE_SY_ERROR); // (bombchus want the ground)
                return;
            }
            StartArt(play, p, LA_CHUS, nullptr);
            break;
        case SP_BIND:
            foe = FindFoe(play, p, GdfTune("legend.bind_range", 600.0f));
            if ((foe == nullptr) || (SwordAction() == PLAYER_IA_NONE)) {
                Sfx_PlaySfxCentered(NA_SE_SY_ERROR); // (no one to bind)
                return;
            }
            StartArt(play, p, LA_BIND, foe);
            break;
        default:
            return;
    }
    sL.cd[sp] = (s16)Tune(keys[sp], defs[sp], 0, 30000);
}

void ReadMoves(PlayState* play, Player* p, Input* input) {
    u16 press = input->press.button;
    bool bPress = CHECK_BTN_ALL(press, BTN_B);
    bool lHeld = CHECK_BTN_ALL(input->cur.button, BTN_L);
    bool rHeld = CHECK_BTN_ALL(input->cur.button, BTN_R);
    Actor* focus = Targeted(p);

    // the specials, on the D-pad (taken from whatever else the D-pad does, here)
    {
        u16 dpad = press & (BTN_DUP | BTN_DDOWN | BTN_DLEFT | BTN_DRIGHT);
        if (dpad && Tune("legend.specials", 1.0f, 0, 1) && !Busy(play, p)) {
            input->press.button &= ~(BTN_DUP | BTN_DDOWN | BTN_DLEFT | BTN_DRIGHT);
            input->cur.button &= ~(BTN_DUP | BTN_DDOWN | BTN_DLEFT | BTN_DRIGHT);
            if (dpad & BTN_DUP) {
                StartSpecial(play, p, SP_AURA);
            } else if (dpad & BTN_DDOWN) {
                StartSpecial(play, p, SP_HAMMER);
            } else if (dpad & BTN_DLEFT) {
                StartSpecial(play, p, SP_CHUS);
            } else if (dpad & BTN_DRIGHT) {
                StartSpecial(play, p, SP_BIND);
            }
            if (sL.art != LA_NONE) {
                return;
            }
        }
    }

    // L held: his levitation, once it's held a moment without B (L with B is Aether or Astra)
    if (!lHeld) {
        sL.lHeld = 0;
        sL.needFreshL = false;
    } else if (sL.lHeld < 1000) {
        sL.lHeld++;
    }

    // a hop, as it starts: Flurry Rush if a foe near him is attacking just then; a side hop with a foe targeted
    // opens the Back Slice (B in it)
    bool hopping = (p->stateFlags2 & PLAYER_STATE2_HOPPING) != 0;
    if (hopping && !sL.wasHopping && CanArt(play, p)) {
        s16 rel = (s16)(p->yaw - p->actor.shape.rot.y); // (the hop's way: a quarter turn each side, half back)
        bool side = (ABS(rel) > 0x2000) && (ABS(rel) < 0x6000);
        bool threat = ((u32)(play->gameplayFrames - sThreatFrame) <= (u32)Tune("legend.flurry_window", 6.0f, 0, 60));
        Actor* foe = (threat && StillThere(play, sThreat)) ? sThreat : focus;

        if (threat && (foe != nullptr) && Tune("legend.flurry", 1.0f, 0, 1) &&
            (Actor_WorldDistXZToActor(&p->actor, foe) < GdfTune("legend.flurry_range", 220.0f))) {
            sL.wasHopping = true;
            StartArt(play, p, LA_FLURRY, foe);
            return;
        }
        if (side && (focus != nullptr)) {
            sL.hopWindow = (s16)Tune("legend.backslice_window", 18.0f, 1, 60);
        }
    }
    sL.wasHopping = hopping;
    if (sL.hopWindow > 0) {
        sL.hopWindow--;
    }

    // standing still, his sword away: Mortal Draw's readiness
    if (Grounded(p) && (fabsf(p->linearVelocity) < 0.5f) && (Player_GetMeleeWeaponHeld(p) == 0) &&
        !(p->stateFlags1 & PLAYER_STATE1_SHIELDING)) {
        if (sL.still < 1000) {
            sL.still++;
        }
    } else {
        sL.still = 0;
    }

    if (bPress && CanArt(play, p)) {
        Actor* foe = nullptr;
        u8 art = LA_NONE;

        if (lHeld && (focus != nullptr) && Tune("legend.astra", 1.0f, 0, 1)) {
            art = LA_ASTRA;
            foe = focus;
        } else if (lHeld && Tune("legend.aether", 1.0f, 0, 1)) {
            art = LA_AETHER;
            foe = FindFoe(play, p, GdfTune("legend.aether_range", 300.0f));
        } else if (rHeld && (focus != nullptr) && Grounded(p) && Tune("legend.helm", 1.0f, 0, 1)) {
            art = LA_HELM;
            foe = focus;
        } else if ((sL.hopWindow > 0) && (focus != nullptr) && Tune("legend.backslice", 1.0f, 0, 1)) {
            art = LA_BACKSLICE;
            foe = focus;
        } else if ((sL.still >= (s16)Tune("legend.mortal_still", 20.0f, 0, 600)) && Grounded(p) &&
                   Tune("legend.mortal", 1.0f, 0, 1)) {
            foe = FindFoe(play, p, GdfTune("legend.mortal_reach", 140.0f));
            if (foe != nullptr) {
                art = LA_MORTAL;
            }
        }
        if (art != LA_NONE) {
            input->press.button &= ~BTN_B;
            input->cur.button &= ~BTN_B;
            sL.lHeld = 0;
            sL.needFreshL = true; // (L with B was the art's: no levitating from it after)
            sL.hopWindow = 0;
            sL.still = 0;
            StartArt(play, p, art, foe);
            return;
        }
    }

    // levitation, once L's held a moment (and it's a fresh hold)
    if (lHeld && !sL.needFreshL && (sL.lHeld >= (s16)Tune("legend.levitate_hold", 10.0f, 1, 120)) &&
        CanLevitate(play, p)) {
        StartLevitating(play, p);
    }
}

// ---- The world slowed (Flurry Rush) and held (the bind) ----

void Slow(PlayState* play, Player* p) {
    if (sL.slowT <= 0) {
        return;
    }
    sL.slowT--;
    // (everything hostile round him all but stopped: a frame in every few)
    u32 every = (u32)Tune("legend.flurry_slow_every", 4.0f, 1, 30);
    if ((play->gameplayFrames % every) == 0) {
        return;
    }
    for (s32 cat : { ACTORCAT_ENEMY, ACTORCAT_BOSS }) {
        for (Actor* a = play->actorCtx.actorLists[cat].head; a != nullptr; a = a->next) {
            if ((a->update != nullptr) && (Actor_WorldDistXYZToActor(&p->actor, a) < 600.0f)) {
                a->freezeTimer = MAX(a->freezeTimer, 2); // (counted down before its update: 2, to miss one)
            }
        }
    }
}

// (keepWaits: a new scene, a new player actor; the specials' waits go on)
void ResetState(bool keepWaits = false) {
    s16 cd[SP_COUNT];
    for (s32 i = 0; i < SP_COUNT; i++) {
        cd[i] = sL.cd[i];
    }
    for (Orb& b : sOrbs) {
        b.on = false;
    }
    sL = LegendState();
    sThreat = nullptr;
    sThreatFrame = 0;
    if (keepWaits) {
        for (s32 i = 0; i < SP_COUNT; i++) {
            sL.cd[i] = cd[i];
        }
    }
}

// ---- The unlock, and the files it's for ----

bool NameIsLink() {
    std::string name;
    for (s32 i = 0; i < 8; i++) {
        name += (char)tolower((unsigned char)decodePlayerNameChar(gSaveContext.playerName[i],
                                                                  gSaveContext.ship.filenameLanguage));
    }
    while (!name.empty() && (name.back() == ' ')) {
        name.pop_back();
    }
    while (!name.empty() && (name.front() == ' ')) {
        name.erase(name.begin());
    }
    return name == "link";
}

// Ganondorf's systems off for a Legendary file (remembered, to be put back)
void Suspend() {
    if (CVarGetInteger(CVAR_GDF_ENABLED, 1)) {
        CVarSetInteger(CVAR_GDF_ENABLED, 0);
        CVarSetInteger(CVAR_LEGEND("Suspended"), 1);
        SaveCVars();
    }
}

void OnLoadGame(int32_t fileNum) {
    (void)fileNum;
    ResetState();
    if (GdfLegend_Unlocked() && NameIsLink()) {
        sLegendFile = true;
        Suspend();
    } else {
        GdfLegend_Restore(); // (another file after a Legendary one, without the file select between)
    }
}

void OnExitGame(int32_t fileNum) {
    (void)fileNum;
    ResetState();
    GdfLegend_Restore();
}

void Restore(bool save) {
    if (CVarGetInteger(CVAR_LEGEND("Suspended"), 0)) {
        CVarSetInteger(CVAR_LEGEND("Suspended"), 0);
        CVarSetInteger(CVAR_GDF_ENABLED, 1);
        if (save) {
            SaveCVars();
        }
    }
}

void RegisterLegendLink() {
    // (left off by a Legendary file the game was closed in: back on; saved with the settings next time they are)
    Restore(false);
    GameInteractor::Instance->RegisterGameHook<GameInteractor::OnLoadGame>(OnLoadGame);
    GameInteractor::Instance->RegisterGameHook<GameInteractor::OnExitGame>(OnExitGame);
    GameInteractor::Instance->RegisterGameHook<GameInteractor::OnSceneInit>([](int16_t sceneNum) {
        (void)sceneNum;
        ResetState(true); // (a new scene: nothing carried over but the waits)
    });
    // After Link's own update: his levitation's height, an art's, his look
    GameInteractor::Instance->RegisterGameHook<GameInteractor::OnPlayerUpdate>([]() {
        PlayState* play = gPlayState;
        if (!GdfLegend_Active() || (play == nullptr)) {
            return;
        }
        Player* p = GET_PLAYER(play);
        if ((p == nullptr) || (p != sL.player)) {
            return;
        }
        // (once a frame: Dark Link's own update runs this hook too)
        static u32 sDone = 0;
        if (sDone == play->gameplayFrames + 1) {
            return;
        }
        sDone = play->gameplayFrames + 1;
        // (his input not read this frame: a cutscene or the like has him. Whatever of his was under way is over)
        if (sFilteredFrame != play->gameplayFrames + 1) {
            if ((sL.art != LA_NONE) || sL.levitating) {
                sL.art = LA_NONE;
                sL.pin = false;
                if (sL.levitating) {
                    sL.levitating = false;
                    sL.soft = true;
                }
            }
            sL.slowT = 0;
        }
        if (sL.levitating) {
            LevitateApply(play, p);
        } else if (sL.pin && (sL.art != LA_NONE)) {
            p->actor.world.pos.y = sL.pinY;
            p->actor.velocity.y = 0.0f;
            p->fallStartHeight = (s16)p->actor.world.pos.y;
            p->fallDistance = 0;
        }
        if (sL.soft) {
            if (Grounded(p) || (p->stateFlags1 & (PLAYER_STATE1_IN_WATER | PLAYER_STATE1_CLIMBING_LADDER |
                                                   PLAYER_STATE1_HANGING_OFF_LEDGE))) {
                sL.soft = false;
            } else {
                p->fallStartHeight = (s16)p->actor.world.pos.y;
                p->fallDistance = 0;
            }
        }
        UpdateOrbs(play, p);
        Slow(play, p);
        GdfHero_LegendLook(p, play);
    });
    // A foe near him attacking (its strike out this frame, near him): for Flurry Rush
    GameInteractor::Instance->RegisterGameHook<GameInteractor::OnGameFrameUpdate>([]() {
        PlayState* play = gPlayState;
        if (!GdfLegend_Active() || (play == nullptr)) {
            return;
        }
        Player* p = GET_PLAYER(play);
        if (p == nullptr) {
            return;
        }
        f32 range = GdfTune("legend.flurry_range", 220.0f);
        CollisionCheckContext* col = &play->colChkCtx;
        for (s32 i = 0; i < col->colATCount; i++) {
            Collider* c = col->colAT[i];
            Actor* a = (c != nullptr) ? c->actor : nullptr;
            if ((a != nullptr) && (a != &p->actor) && Hostile(a) && (Actor_WorldDistXZToActor(&p->actor, a) < range)) {
                sThreat = a;
                sThreatFrame = play->gameplayFrames;
                break;
            }
        }
    });
    // The world slowed: tinted blue (Flurry Rush)
    GameInteractor::Instance->RegisterGameHook<GameInteractor::OnPlayDrawEnd>([]() {
        PlayState* play = gPlayState;
        if (!GdfLegend_Active() || (play == nullptr) || (sL.slowT <= 0)) {
            return;
        }
        f32 k = MIN((f32)sL.slowT / 8.0f, 1.0f);
        Environment_FillScreen(play->state.gfxCtx, 60, 110, 255, (u8)(GdfTune("legend.flurry_tint", 60.0f) * k),
                               FILL_SCREEN_XLU);
    });
}

RegisterShipInitFunc initFunc(RegisterLegendLink, {});

} // namespace

// ---- Outside ----

extern "C" s32 GdfLegend_Unlocked(void) {
    return CVarGetInteger(CVAR_LEGEND("Unlocked"), 0) != 0;
}

extern "C" void GdfLegend_Unlock(void) {
    if (!GdfLegend_Unlocked()) {
        CVarSetInteger(CVAR_LEGEND("New"), 1); // (its pop-up, after The End)
    }
    CVarSetInteger(CVAR_LEGEND("Unlocked"), 1);
    SaveCVars();
}

extern "C" s32 GdfLegend_PopupDue(void) {
    return CVarGetInteger(CVAR_LEGEND("New"), 0) != 0;
}

extern "C" void GdfLegend_PopupShown(void) {
    CVarSetInteger(CVAR_LEGEND("New"), 0);
    SaveCVars();
}

extern "C" s32 GdfLegend_NameIsLink(void) {
    return GdfLegend_Unlocked() && NameIsLink();
}

extern "C" s32 GdfLegend_Active(void) {
    return sLegendFile && (gPlayState != nullptr);
}

extern "C" s32 GdfLegend_IsPlayer(Actor* actor) {
    return GdfLegend_Active() && (actor != nullptr) && (actor == &GET_PLAYER(gPlayState)->actor);
}

extern "C" s32 GdfLegend_AuraGlow(void) {
    return GdfLegend_Active() && (sL.auraT > 0);
}

extern "C" void GdfLegend_Restore(void) {
    sLegendFile = false;
    Restore(true);
}

extern "C" void GdfLegend_FilterInput(PlayState* play, Player* player, Input* input) {
    if (!GdfLegend_Active() || (player != GET_PLAYER(play))) {
        return;
    }
    if (sL.player != player) {
        ResetState(true);
        sL.player = player;
    }
    sFilteredFrame = play->gameplayFrames + 1;
    for (s32 i = 0; i < SP_COUNT; i++) {
        if (sL.cd[i] > 0) {
            sL.cd[i]--;
        }
    }
    if (sL.artCd > 0) {
        sL.artCd--;
    }
    if (sL.auraT > 0) {
        sL.auraT--;
    }
    if (sL.bindT > 0) {
        sL.bindT--;
    }
    // (caught by something mid-way: a cutscene, a grab, a hit that knocks him down, the end of him)
    bool hurt = (player->stateFlags1 & (PLAYER_STATE1_DAMAGED | PLAYER_STATE1_DEAD | PLAYER_STATE1_IN_CUTSCENE |
                                        PLAYER_STATE1_TALKING | PLAYER_STATE1_LOADING)) ||
                (player->stateFlags2 & (PLAYER_STATE2_GRABBED_BY_ENEMY | PLAYER_STATE2_FROZEN)) ||
                (gSaveContext.health <= 0) || (play->transitionTrigger != TRANS_TRIGGER_OFF);
    if (hurt) {
        if (sL.art != LA_NONE) {
            sL.art = LA_NONE;
            sL.pin = false;
            player->stateFlags3 &= ~PLAYER_STATE3_PAUSE_ACTION_FUNC;
        }
        if (sL.levitating) {
            sL.levitating = false;
            sL.soft = true;
            player->stateFlags3 &= ~PLAYER_STATE3_PAUSE_ACTION_FUNC;
        }
        return;
    }
    if (sL.levitating && (Busy(play, player) || !Tune("legend.levitate", 1.0f, 0, 1))) {
        StopLevitating(play, player);
    }
    if (sL.art != LA_NONE) {
        RunArt(play, player);
        if (sL.levitating) {
            LevitateInput(play, player, input);
        }
        input->cur.button = input->press.button = input->rel.button = 0;
        input->cur.stick_x = input->cur.stick_y = input->rel.stick_x = input->rel.stick_y = 0;
        return;
    }
    if (sL.levitating) {
        // in the air: B a slash, the D-pad his specials; nothing else of Link's
        if (CHECK_BTN_ALL(input->press.button, BTN_B) && (SwordAction() != PLAYER_IA_NONE) && (sL.artCd == 0)) {
            StartArt(play, player, LA_AIRSLASH, nullptr);
        } else if (input->press.button & (BTN_DUP | BTN_DDOWN | BTN_DLEFT | BTN_DRIGHT)) {
            u16 d = input->press.button;
            StartSpecial(play, player, (d & BTN_DUP) ? SP_AURA : (d & BTN_DDOWN) ? SP_HAMMER
                                                             : (d & BTN_DLEFT) ? SP_CHUS : SP_BIND);
        }
        if (sL.levitating) {
            LevitateInput(play, player, input);
        }
        u16 keepZ = input->cur.button & BTN_Z; // (Z: targeting, as on the ground)
        input->press.button &= BTN_Z;
        input->cur.button = keepZ;
        input->rel.button &= BTN_Z;
        input->cur.stick_x = input->cur.stick_y = input->rel.stick_x = input->rel.stick_y = 0;
        return;
    }
    ReadMoves(play, player, input);
    if (sL.art != LA_NONE) {
        RunArt(play, player);
        input->cur.button = input->press.button = input->rel.button = 0;
        input->cur.stick_x = input->cur.stick_y = input->rel.stick_x = input->rel.stick_y = 0;
    }
}

// The file select's line under its menu (once Legendary Link Mode is unlocked), in gold
extern "C" void GdfLegend_DrawFileSelectHint(GraphicsContext* gfxCtx, u8 alpha) {
    if (!GdfLegend_Unlocked() || (alpha == 0)) {
        return;
    }
    const s32 w = GDF_LEGENDHINT_W, h = GDF_LEGENDHINT_H;
    s32 x = (SCREEN_WIDTH - w) / 2;
    s32 y = (s32)GdfTune("legend.hint_y", 222.0f);

    OPEN_DISPS(gfxCtx);
    gDPPipeSync(POLY_OPA_DISP++);
    gDPSetCombineLERP(POLY_OPA_DISP++, PRIMITIVE, ENVIRONMENT, TEXEL0, ENVIRONMENT, TEXEL0, 0, PRIMITIVE, 0, PRIMITIVE,
                      ENVIRONMENT, TEXEL0, ENVIRONMENT, TEXEL0, 0, PRIMITIVE, 0);
    gDPSetPrimColor(POLY_OPA_DISP++, 0, 0, 255, 230, 140, alpha);
    gDPSetEnvColor(POLY_OPA_DISP++, 40, 20, 0, 255);
    // (in strips of eight rows: each a load the hardware's texture memory holds)
    for (s32 row = 0; row < h; row += 8) {
        gDPLoadTextureBlock(POLY_OPA_DISP++, &sGdfLegendHintTex[row * w], G_IM_FMT_IA, G_IM_SIZ_8b, w, 8, 0,
                            G_TX_NOMIRROR | G_TX_CLAMP, G_TX_NOMIRROR | G_TX_CLAMP, G_TX_NOMASK, G_TX_NOMASK,
                            G_TX_NOLOD, G_TX_NOLOD);
        gSPTextureRectangle(POLY_OPA_DISP++, x << 2, (y + row) << 2, (x + w) << 2, (y + row + 8) << 2,
                            G_TX_RENDERTILE, 0, 0, 1 << 10, 1 << 10);
    }
    CLOSE_DISPS(gfxCtx);
}
