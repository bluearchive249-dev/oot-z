// Copyright (c) 2026 Grimsfrost. All rights reserved. No copying, editing or additions, by people or AI tools, without the author's written consent. See AI-POLICY.md.
// SoH: "Play as Ganondorf", the final battle with the roles swapped. At the top of Ganon's Tower the tower Ganondorf
// (Boss_Ganon) gives way to the Hero: Dark Link's actor (ovl_En_Torch2, a second Player that a made-up controller
// drives, so he moves with Link's own moveset) in Link's own look: green tunic, Master Sword, Mirror Shield. Dark Link's
// fencing (slashes, combos, rolls, backflips, side hops) is his, and on top of it, here:
//  - his sword arts: spin attacks (held and released) and jump attacks
//  - his bow: Fire, Ice and Light Arrows at range
//  - bombs, lit and thrown
//  - Din's Fire when Ganondorf crowds him, Nayru's Love when he's hurt (nothing gets through it while it lasts)
//  - potions (red: half his health back) and a fairy that brings him back once
//  - his hearts, and double defence (every hit on him halved)
// Beaten at the top of the tower, he isn't done: phase 2's turn (the Game Over screen, his, cracking into light; the
// six Sages' medallions taken into him; the Legendary Hero rising in white; the tower giving way) carries the fight to
// the Light arena. Beaten there, he falls and stays down, and the game ends as after Ganon. Every number is tunable
// (hero.*).
#include "soh/Enhancements/game-interactor/GameInteractor.h"
#include "soh/frame_interpolation.h"
#include "soh/ShipInit.hpp"
#include <vector>
#include "soh/cvar_prefixes.h"
#include <libultraship/bridge/consolevariablebridge.h>

extern "C" {
#include "z64.h"
#include "macros.h"
#include "functions.h"
#include "variables.h"
#include "overlays/actors/ovl_En_Arrow/z_en_arrow.h"
#include "overlays/actors/ovl_En_Bom/z_en_bom.h"
#include "objects/gameplay_field_keep/gameplay_field_keep.h"
#include "overlays/actors/ovl_Magic_Fire/z_magic_fire.h"
#include "objects/gameplay_keep/gameplay_keep.h"
#include "objects/object_link_boy/object_link_boy.h"
#include "assets/objects/object_tw/object_tw.h"
#include "GanondorfTuning.h"
#include "PlayAsGanondorf.h"
#include "GanondorfLightArena.h"
#include "GanondorfDance.h"
#include "GanondorfHeroLink.h"
#include "GanondorfHeroTitle.h"
#include "GanondorfRagdoll.h"
#include "GanondorfLegendLink.h"
#include "GanondorfLegendText.h"
#include "overlays/actors/ovl_En_Ganon_Mant/z_en_ganon_mant.h"
#include "overlays/actors/ovl_End_Title/z_end_title.h"
#include "soh/Enhancements/game-interactor/GameInteractor_Hooks.h"
extern PlayState* gPlayState;
s32 Player_InflictDamage(PlayState* play, s32 damage);
void BossGanon_Player_ResetHeroStates(void);
extern u8 gGdfHeroOrganAlpha;
u8 gGdfVictoryTest = false; // (Malon's quick test of the victory scene: the Legendary Hero one blow from the end)
u8 gGdfHeroFromMalon = false; // the fight was chosen from Malon's menu (GanondorfTravelMalon.cpp): won, back to her
void Player_DrawGameplay(PlayState* play, Player* this_, s32 lod, Gfx* cullDList, OverrideLimbDrawOpa overrideLimbDraw);
Actor* BossGanon_HeroIncomingBall(PlayState* play, Actor* hero, f32 range, s32* big);
void BossGanon_Player_HeroIntroSet(PlayState* play, s32 phase);
void PlayAsGanondorf_StartLevitating(void);
void BossGanon_Player_CsStagger(s16 frames);
void BossGanon_Player_DrawHeroArmor(PlayState* play, MtxF* upper);
void BossGanon_Player_StartTumble(s16 frames);
s32 BossGanon_Player_InDarkAura(void);
s32 BossGanon_Player_MeleeAttacking(void);
s32 BossGanon_Player_BladeSwinging(void);
void BossGanon_Player_Clash(PlayState* play);
extern Vec3f gGdfPoundPos;
void BossGanon_Player_StartFinisherKick(PlayState* play, Vec3f* target);
void BossGanon_Player_CastPose(void);
extern u32 gGdfPoundFrame;
s32 BossGanon2_Player_TailPos(Vec3f* out);
s32 BossGanon2_Player_TailStunned(void);
void BossGanon2_Player_TailStruck(PlayState* play);
s32 BossGanon2_Player_Attacking(Actor* thisx);
s32 PlayAsGanondorf_GanonTailOnly(PlayState* play);
Actor* BossGanon_Player_Actor(void);
f32 BossGanon_Player_PressDarkAura(PlayState* play, f32 shrink);
f32 BossGanon_Player_CrackDarkAura(PlayState* play, f32 amount);
void BossGanon_Player_BreakDarkAura(PlayState* play, s16 lockout);
void BossGanon_Player_StartLightStun(s16 frames);
void BossGanon_Player_StartBallShock(s16 frames);
s32 BossGanon_Player_LightStunned(void);
s32 PlayAsGanondorf_IsLevitating(void);
void PlayAsGanondorf_KnockOutOfAir(void);
void BossGanon_HeroReturnBall(PlayState* play, Actor* ball);
int16_t OTRGetRectDimensionFromLeftEdge(float v);
int16_t OTRGetRectDimensionFromRightEdge(float v);
#include "textures/icon_item_gameover_static/icon_item_gameover_static.h"
#include "textures/icon_item_static/icon_item_static.h"
float OTRGetAspectRatio(void);
}

// (the Hero's hands and sword are adult Link's, the Master Sword's, even with the save a child's)
static void HeroModelGroup(Player* hero, u8 group) {
    s32 age = gSaveContext.linkAge;

    gSaveContext.linkAge = LINK_AGE_ADULT;
    Player_SetModelGroup(hero, group);
    gSaveContext.linkAge = age;
}

static void StunGanondorf(PlayState* play, bool light);

namespace {

enum HeroAct : u8 { HA_NONE, HA_BOW, HA_BOMB, HA_DIN, HA_NAYRU, HA_DRINK, HA_RUSH, HA_BEAM, HA_HOOK,
                    // the Legendary Hero's own (phase 2)
                    HA_ASTRA, HA_AETHER, HA_BIND, HA_FLY, HA_CHUS, HA_HAMMER,
                    HA_HELM, HA_BACKSLICE, HA_MORTAL, HA_FLURRY, HA_TAUNT, HA_CLIMB };

#define HERO_ARROWS 8

struct HeroState {
    u8 act = HA_NONE;
    s16 t = 0;
    s16 arrow = ARROW_LIGHT;
    s8 potions = 2;
    bool fairy = true;
    bool nayruUsed = false;
    s16 nayru = 0;     // frames of Nayru's Love left
    s16 cooldown = 90; // to the next bow or bomb
    s16 dinCd = 200;
    s16 jumpCd = 60;
    s16 spin = 0;      // frames into a held spin attack
    s16 fallenT = 0;
    u8 maxHealth = 48;
    Actor* bomb = nullptr;
    Actor* arrows[HERO_ARROWS] = {};
    s32 arrowNext = 0;
    Actor* din = nullptr;
    // Tennis
    Actor* swingBall = nullptr; // the light ball he's swinging at
    Actor* mirrorBall = nullptr; // (the Legendary Hero: the one he's taking on his Mirror Shield instead)
    Actor* mirrorAsked = nullptr; // (the last one he chose for)
    bool mirrorUp = false;
    bool swingGood = false;     // and whether he hits it
    bool spinForBall = false;   // charging a spin attack for Ganondorf's Big Magic
    bool spinGood = false;
    s16 spinReflectT = 0;       // frames his released spin sends Big Magic back
    f32 bigDist = 9999.0f;      // the nearest Big Magic coming at him
    // The classic rules
    s16 stunT = 0;      // frames Ganondorf lies stunned, open to the sword
    s16 shockT = 0;     // frames Ganondorf hangs shocked by his own light, open to a Light Arrow
    u32 seenFrame = 0;  // the last frame he fought (he's here)
    bool engaged = false;
    s16 strafe = 0;     // his drift along the edge
    s16 closeT = 0;     // frames Ganondorf has been right on him
    // His own arts: the four-fold thrust, the Master Sword's beam, the Longshot up to Ganondorf
    s16 specialCd = 240;
    u8 melee = 0;       // up close: 0 coming in, 1 his combo, 2 stepping round
    s16 meleeT = 0, combo = 0;
    s16 hurtT = 0;      // frames he flashes red, struck (Dark Link's dodges make him untouchable too, but unhurt)
    Vec3f safe = {};    // the last floor he stood on (he's put back there if he ever falls off the arena)
    bool safeOk = false;
    Vec3f from = {}, to = {}; // a thrust's line
    bool struck = false;
    s16 lunge = 0;
    // the beam: where it starts, its way, how far it's reached, how wide it is
    Vec3f beamFrom = {};
    s16 beamYaw = 0, beamPitch = 0;
    f32 beamDist = 0.0f, beamMax = 0.0f, beamScale = 0.0f, beamRoll = 0.0f;
    bool beamOn = false;
    // the Longshot: its tip, and whether it's hooked in him
    Vec3f tip = {};
    bool hookOut = false, hooked = false;
    f32 fallVel = 0.0f;
    // The Legendary Hero's arts: Astra's start, Aether's height, the Sages' bind on Ganondorf
    s16 artYaw = 0;
    bool foeAloft = false;
    f32 artY = 0.0f;
    s16 bindT = 0, bindMax = 1;
    // His flight (Ganondorf's own levitation, borrowed): its speed, his strikes up there, the side he's making for
    f32 flySpeed = 0.0f;
    s16 flyHits = 0, flySwing = 0, flyCd = 0, flyAround = 0, flyBlocked = 0;
    bool flyDown = false;
    // up close on the floor: frames to his next swing
    s16 nextSwing = 0;
    // his Light Aura, up while Ganondorf's Dark Aura is (frames it's been up)
    s16 lightAura = 0;
    // the bombchu barrage's pillar of light (where, and for how long more)
    Vec3f chuPillar = {};
    s16 chuPillarT = 0, chuPillarMax = 1;
    // Flurry Rush: frames of the world slowed, his wait to the next, and whether Ganondorf was swinging last frame
    s16 slowT = 0, flurryCd = 0;
    bool foeSwung = false;
    // the duel: frames to the next clash, of the recoil from one, of his shield held up to a swing
    s16 clashCd = 0, recoil = 0, guardT = 0;
    bool tauntNext = false; // (Ganondorf tumbled out of the air by his flight: the taunt once he's down)
    f32 topY = -99999.0f;   // Ganondorf's Tower: the floor's height (the highest he's stood on there)
    s16 climbCd = 0;        // (just up: not straight into another climb)
    s16 tailRest = 0;       // Ganon: frames he keeps back before going for the tail again
    s16 tailSwings = 0;     // (swings at it this run)
    s8 tailSide = 1;        // (which way round him)
};
HeroState sH;

// (Ganondorf's victory scene over the Legendary Hero: see VicBegin)
#define VIC_SLOT (GDF_RAGDOLL_SLOTS - 1)
struct Victory {
    bool on = false, gone = false, done = false;
    s16 step = 0, t = 0, cam = 0, doneT = 0;
    s16 yaw = 0;          // the kick's way (off the edge)
    Vec3f corpse{}, stand{}, edge{}, eye{}, at{}, side{};
    f32 floorY = 0.0f, edgeD = 0.0f, fov = 60.0f;
    bool overhead = false;
};
static Victory sVic;

// ---- Phase 2's turn: from his Game Over to the Light arena, in time with the author's intro track ----
// (seconds from the light breaking through, "0": the music's first beat; the fight starts as its loop does, at 22)
// frames of Game Over before the light: 2.5 s of it coming in, then "hero.gameover_hold" seconds of it, whole and still,
// to sink in, before it cracks
static s32 TurnPre(void) {
    return 50 + (s32)(GdfTune("hero.gameover_hold", 3.0f) * 20.0f);
}
#define TURN_PRE TurnPre()
struct Turn {
    bool on = false;
    s32 f = 0;          // frames since it began
    f32 sec = -99.0f;   // where it is (the music's own time once it plays)
    s16 cam = 0;
    s16 medal = -1;     // the last medallion taken in
    bool woke = false, stood = false, changed = false, entered = false, arrived = false, title = false;
    bool held = false;  // Ganondorf held, in the arena, till the fight
    f32 arriveSec = 0.0f;
    f32 floorY = 0.0f;
    s16 flash = 0;      // frames of a white flash
    s16 quake = -1;
    u16 shimmer = 0;
    s32 gen = 0;        // which turn (each one's cracks its own)
};
Turn sTurn;
bool sLightHero = false; // the Hero is the Legendary Hero: phase 2
// The fight fought fair: phase 2 reached through the turn at the tower top, not a fight picked from Malon's menu
// (only that win unlocks Legendary Link Mode)
bool sFairFight = false;

// The six Sages' medallions, in the order he takes them in, and their colours
const s16 sMedalGid[6] = { GID_MEDALLION_LIGHT, GID_MEDALLION_FOREST, GID_MEDALLION_FIRE,
                           GID_MEDALLION_WATER, GID_MEDALLION_SHADOW, GID_MEDALLION_SPIRIT };
const Color_RGB8 sMedalColor[6] = { { 255, 255, 150 }, { 60, 255, 60 },  { 255, 80, 30 },
                                    { 60, 120, 255 },  { 180, 60, 255 }, { 255, 150, 40 } };
#define MEDAL_START 3.0f  // the first one
#define MEDAL_EVERY 1.8f  // one after another
#define MEDAL_FALL 1.3f   // from above him into his chest

#define ANIM(name) ((LinkAnimationHeader*)(void*)(name))

bool HeroOn() {
    return CVarGetInteger(CVAR_ENHANCEMENT("PlayAsGanondorf.Enabled"), 1) &&
           CVarGetInteger(CVAR_ENHANCEMENT("PlayAsGanondorf.VillainLink"), 1) &&
           CVarGetInteger(CVAR_ENHANCEMENT("PlayAsGanondorf.HeroBoss"), 1);
}

s32 Tune(const char* key, f32 def, s32 lo, s32 hi) {
    return CLAMP((s32)GdfTune(key, def), lo, hi);
}

bool Classic() {
    return Tune("hero.classic", 1.0f, 0, 1) != 0;
}

// Ganondorf aloft and not stunned: the Hero keeps to the edge, and nothing of his touches him but the rally and the
// Light Arrow
bool GanondorfAloft() {
    PlayState* play = gPlayState;
    bool aloft = PlayAsGanondorf_IsLevitating();

    if (!aloft && (play != nullptr)) {
        // (also floating down, or anywhere well off the floor)
        Player* player = GET_PLAYER(play);
        aloft = !(player->actor.bgCheckFlags & BGCHECKFLAG_GROUND) &&
                (player->actor.world.pos.y - player->actor.floorHeight > GdfTune("hero.aloft_height", 45.0f));
    }
    return Classic() && aloft && (sH.stunT == 0);
}

// (still there, and still the kind of thing it was: a gone actor's memory can be taken by a new one)
bool ActorStillThere(PlayState* play, Actor* a, s32 cat, s16 id = -1) {
    if (a == nullptr) {
        return false;
    }
    for (Actor* it = play->actorCtx.actorLists[cat].head; it != nullptr; it = it->next) {
        if (it == a) {
            return (it->update != nullptr) && ((id < 0) || (it->id == id));
        }
    }
    return false;
}

void Anim(PlayState* play, Player* hero, const char* anim, bool loop, f32 morph = -6.0f) {
    LinkAnimationHeader* a = ANIM(anim);
    LinkAnimation_Change(play, &hero->skelAnime, a, 1.0f, 0.0f, (f32)Animation_GetLastFrame(a),
                         (u8)(loop ? ANIMMODE_LOOP : ANIMMODE_ONCE), morph);
}

void Sparkles(PlayState* play, Vec3f* at, s32 count, u8 r, u8 g, u8 b) {
    static Vec3f accel = { 0.0f, 0.0f, 0.0f };
    Color_RGBA8 prim = { 255, 255, 255, 255 };
    Color_RGBA8 env = { r, g, b, 0 };

    for (s32 i = 0; i < count; i++) {
        Vec3f pos = { at->x + Rand_CenteredFloat(50.0f), at->y + Rand_ZeroFloat(70.0f), at->z + Rand_CenteredFloat(50.0f) };
        Vec3f vel = { 0.0f, 1.0f + Rand_ZeroFloat(1.5f), 0.0f };
        EffectSsKiraKira_SpawnDispersed(play, &pos, &vel, &accel, &prim, &env, 1200, 16);
    }
}

// One sparkle just there (no spread)
void SparkleAt(PlayState* play, Vec3f* at, u8 r, u8 g, u8 b, s16 scale = 900) {
    static Vec3f accel = { 0.0f, 0.0f, 0.0f };
    Color_RGBA8 prim = { 255, 255, 255, 255 };
    Color_RGBA8 env = { r, g, b, 0 };
    Vec3f vel = { Rand_CenteredFloat(1.0f), 0.6f + Rand_ZeroFloat(1.0f), Rand_CenteredFloat(1.0f) };

    EffectSsKiraKira_SpawnDispersed(play, at, &vel, &accel, &prim, &env, scale, 14);
}

// A ring of light spreading out (the game's shockwave ring, in a colour)
void LightRing(PlayState* play, Vec3f at, u8 r, u8 g, u8 b, s16 scale, s16 step, s16 life) {
    static Vec3f zero = { 0.0f, 0.0f, 0.0f };
    Color_RGBA8 prim = { 255, 255, 255, 255 };
    Color_RGBA8 env = { r, g, b, 255 };

    EffectSsBlast_Spawn(play, &at, &zero, &zero, &prim, &env, scale, step, 35, life);
}

// The way he faces: to Ganondorf
void FaceFoe(Player* hero) {
    Math_SmoothStepToS(&hero->actor.shape.rot.y, hero->actor.yawTowardsPlayer, 2, 0x1800, 0x100);
    hero->actor.world.rot.y = hero->yaw = hero->actor.shape.rot.y;
}

Vec3f AheadOf(Player* hero, f32 up, f32 ahead) {
    s16 yaw = hero->actor.shape.rot.y;
    return { hero->actor.world.pos.x + Math_SinS(yaw) * ahead, hero->actor.world.pos.y + up,
             hero->actor.world.pos.z + Math_CosS(yaw) * ahead };
}

void StartAct(PlayState* play, Player* hero, u8 act) {
    sH.act = act;
    sH.t = 0;
    sH.spin = 0;
    hero->meleeWeaponState = 0;
    hero->linearVelocity = 0.0f;
    hero->stateFlags3 |= PLAYER_STATE3_PAUSE_ACTION_FUNC;
}

void EndAct(PlayState* play, Player* hero) {
    if (ActorStillThere(play, sH.bomb, ACTORCAT_EXPLOSIVE, ACTOR_EN_BOM) && (GET_PLAYER(play)->heldActor != sH.bomb)) {
        sH.bomb->velocity.y = 2.0f; // (dropped where he stands, still lit)
    }
    sH.bomb = nullptr;
    if ((sH.act == HA_RUSH) || (sH.act == HA_BEAM) || (sH.act == HA_HOOK) || (sH.act >= HA_ASTRA)) {
        sH.specialCd = (s16)((f32)Tune("hero.special_wait", 360.0f, 30, 5000) + Rand_ZeroFloat(120.0f));
        if (sLightHero) {
            // (the Legendary Hero: his arts far more often, and more still near the end)
            f32 k = GdfTune("hero.phase2_special_wait", 0.2f);
            if (hero->actor.colChkInfo.health * 4 <= sH.maxHealth) {
                k *= GdfTune("hero.phase2_desperate_wait", 0.6f);
            }
            sH.specialCd = (s16)MAX((f32)sH.specialCd * k, 20.0f);
        }
    }
    sH.hookOut = sH.hooked = false;
    if (sH.act == HA_FLURRY) {
        sH.slowT = 0; // (the world back to its pace)
    }
    sH.act = HA_NONE;
    hero->stateFlags3 &= ~PLAYER_STATE3_PAUSE_ACTION_FUNC;
    hero->itemAction = PLAYER_IA_SWORD_MASTER;
    hero->heldItemAction = PLAYER_IA_SWORD_MASTER;
    HeroModelGroup(hero, PLAYER_MODELGROUP_SWORD_AND_SHIELD);
    play->func_11D54(hero, play); // (back to standing ready)
    sH.cooldown = (s16)((f32)Tune("hero.item_wait", 100.0f, 10, 2000) + Rand_ZeroFloat(80.0f));
}

void ShootArrow(PlayState* play, Player* hero) {
    Player* player = GET_PLAYER(play);
    Vec3f from = AheadOf(hero, 52.0f, 22.0f);
    Vec3f to = player->actor.world.pos;
    f32 dx, dy, dz, dxz;
    EnArrow* arrow;

    to.y += 60.0f;
    dx = to.x - from.x;
    dy = to.y - from.y;
    dz = to.z - from.z;
    dxz = sqrtf(SQ(dx) + SQ(dz));
    player->unk_A73 = 4; // (an arrow only leaves the bow while the player has just shot one: see EnArrow_Shoot)
    arrow = (EnArrow*)Actor_Spawn(&play->actorCtx, play, ACTOR_EN_ARROW, from.x, from.y, from.z,
                                  RADF_TO_BINANG(Math_FAtan2F(-dy, dxz)), RADF_TO_BINANG(Math_FAtan2F(dx, dz)), 0,
                                  sH.arrow);
    if (arrow == nullptr) {
        return;
    }
    // His: it hurts Ganondorf, not the enemies
    arrow->collider.base.atFlags = AT_ON | AT_TYPE_ENEMY;
    arrow->collider.info.toucher.damage = (u8)Tune("hero.arrow_damage", 12.0f, 0, 255);
    switch (sH.arrow) {
        case ARROW_FIRE:
            arrow->collider.info.toucher.effect = HIT_SPECIAL_EFFECT_FIRE;
            break;
        case ARROW_ICE:
            arrow->collider.info.toucher.effect =
                Tune("hero.ice_freezes", 1.0f, 0, 1) ? HIT_SPECIAL_EFFECT_ICE : HIT_SPECIAL_EFFECT_NONE;
            break;
        default:
            arrow->collider.info.toucher.effect = HIT_SPECIAL_EFFECT_KNOCKBACK;
            arrow->collider.info.toucher.damage = (u8)Tune("hero.light_arrow_damage", 16.0f, 0, 255);
            break;
    }
    sH.arrows[sH.arrowNext] = &arrow->actor;
    sH.arrowNext = (sH.arrowNext + 1) % HERO_ARROWS;
}

// Is there floor there (not far below where he stands)? The Light arena's edge is open: nothing he does may carry him
// over it
bool FloorAt(PlayState* play, Vec3f at, f32 fromY) {
    CollisionPoly* poly;
    s32 bgId;
    f32 floorY;

    at.y = fromY + 50.0f;
    floorY = BgCheck_EntityRaycastFloor3(&play->colCtx, &poly, &bgId, &at);
    return (floorY > (BGCHECK_Y_MIN + 1.0f)) && (floorY > fromY - GdfTune("hero.max_drop", 120.0f));
}

// Ganondorf's chest (Link, under him, is where he is)
Vec3f GanonChest(PlayState* play) {
    Vec3f at = GET_PLAYER(play)->actor.world.pos;

    at.y += GdfTune("hero.ganon_chest", 70.0f);
    return at;
}

// One of his own arts strikes Ganondorf: a hit he feels even in the air (no stun). Only that hit: its damage, his
// flinch, nothing knocked out of the air and nothing else let through. His cape held up (R) turns it aside if it comes
// at him from the front (true: it struck)
// (Ganon's form: nothing but his tail can be hurt, till he's stunned: the blow glances off)
bool GanonShrugsOff(PlayState* play, Vec3f at) {
    if (!PlayAsGanondorf_GanonTailOnly(play)) {
        return false;
    }
    EffectSsHitMark_SpawnFixedScale(play, 3, &at);
    Audio_PlayActorSound2(&GET_PLAYER(play)->actor, NA_SE_IT_SHIELD_REFLECT_SW);
    return true;
}

bool StrikeGanondorf(PlayState* play, Player* hero, const char* dmgKey, f32 dmgDef) {
    Player* player = GET_PLAYER(play);
    Vec3f at = GanonChest(play);

    if (GanonShrugsOff(play, at)) {
        return false;
    }
    s16 from = (s16)(Math_Vec3f_Yaw(&player->actor.world.pos, &hero->actor.world.pos) - player->actor.shape.rot.y);

    if (PlayAsGanondorf_IsCapeShielding() && (ABS(from) < (s16)Tune("hero.cape_front", 16384.0f, 0, 32767))) {
        EffectSsHitMark_SpawnFixedScale(play, 1, &at);
        Audio_PlayActorSound2(&player->actor, NA_SE_IT_SHIELD_REFLECT_SW);
        return false;
    }
    if (player->invincibilityTimer <= 0) {
        Player_InflictDamage(play, -(s32)Tune(dmgKey, dmgDef, 0, 255));
        player->invincibilityTimer = (s8)Tune("hero.art_flinch", 20.0f, 1, 100); // (his flinch: z_boss_ganon.c sees it)
    }
    EffectSsHitMark_SpawnFixedScale(play, 0, &at);
    Audio_PlayActorSound2(&player->actor, NA_SE_IT_SWORD_STRIKE);
    return true;
}

// On the floor under him (or where he is, if there's none)
void ToFloor(PlayState* play, Player* hero) {
    Vec3f probe = hero->actor.world.pos;
    CollisionPoly* poly;
    s32 bgId;
    f32 floorY;

    probe.y += 60.0f;
    floorY = BgCheck_EntityRaycastFloor3(&play->colCtx, &poly, &bgId, &probe);
    if (floorY > (BGCHECK_Y_MIN + 1.0f)) {
        hero->actor.world.pos.y = floorY;
        hero->actor.velocity.y = 0.0f;
    }
}

// Not through a wall: as far along the way as the room allows
Vec3f ClampToRoom(PlayState* play, Vec3f from, Vec3f to) {
    Vec3f a = from;
    Vec3f b = to;
    Vec3f hit;
    CollisionPoly* poly;
    s32 bgId;

    a.y += 40.0f;
    b.y += 40.0f;
    if (BgCheck_EntityLineTest1(&play->colCtx, &a, &b, &hit, &poly, true, false, false, true, &bgId)) {
        f32 dx = hit.x - from.x;
        f32 dz = hit.z - from.z;
        f32 l = sqrtf(SQ(dx) + SQ(dz));
        f32 back = (l > 30.0f) ? (l - 30.0f) / l : 0.0f;

        to.x = from.x + dx * back;
        to.z = from.z + dz * back;
    }
    return to;
}

// The four-fold thrust: four lunges in a blink, each right through where Ganondorf stands and out the other side,
// criss-crossing the room, his sword thrust out ahead of him
void RunRush(PlayState* play, Player* hero, s16 t) {
    s16 len = (s16)Tune("hero.rush_lunge_frames", 14.0f, 6, 60);
    s16 i = t / len;
    s16 k = t % len;
    s16 dash = (s16)Tune("hero.rush_dash_frames", 5.0f, 2, 30);

    if (i >= (s16)Tune("hero.rush_count", 4.0f, 1, 8)) {
        EndAct(play, hero);
        return;
    }
    if (k == 0) {
        // Through him and on, at a new angle each time
        Vec3f foe = GET_PLAYER(play)->actor.world.pos;
        s16 yaw = Math_Vec3f_Yaw(&hero->actor.world.pos, &foe) + (s16)Rand_CenteredFloat(0x1800);
        f32 past = GdfTune("hero.rush_past", 140.0f);

        sH.from = hero->actor.world.pos;
        sH.to = foe;
        sH.to.x += Math_SinS(yaw) * past;
        sH.to.z += Math_CosS(yaw) * past;
        sH.to = ClampToRoom(play, sH.from, sH.to);
        // (not over the edge: shortened until there's floor where it ends)
        for (s32 n = 0; (n < 8) && !FloorAt(play, sH.to, sH.from.y); n++) {
            sH.to.x = sH.from.x + (sH.to.x - sH.from.x) * 0.7f;
            sH.to.z = sH.from.z + (sH.to.z - sH.from.z) * 0.7f;
        }
        sH.struck = false;
        hero->actor.shape.rot.y = hero->actor.world.rot.y = hero->yaw = yaw;
        Anim(play, hero, gPlayerAnim_link_fighter_pierce_kiru, false, -2.0f);
        Audio_PlayActorSound2(&hero->actor, NA_SE_IT_SWORD_SWING_HARD);
        Audio_PlayActorSound2(&hero->actor, (i == 0) ? NA_SE_VO_LI_SWORD_L : NA_SE_VO_LI_SWORD_N);
    }
    if (k <= dash) {
        f32 u = (f32)k / dash;
        Vec3f was = hero->actor.world.pos;
        Vec3f at = was;

        hero->actor.world.pos.x = sH.from.x + (sH.to.x - sH.from.x) * u;
        hero->actor.world.pos.z = sH.from.z + (sH.to.z - sH.from.z) * u;
        ToFloor(play, hero);
        // (a streak of light behind him)
        at.y += 40.0f;
        Sparkles(play, &at, 2, 255, 255, 170);
        // Through him: struck, once each lunge
        if (!sH.struck) {
            Vec3f foe = GET_PLAYER(play)->actor.world.pos;
            f32 ax = hero->actor.world.pos.x - was.x;
            f32 az = hero->actor.world.pos.z - was.z;
            f32 l2 = SQ(ax) + SQ(az);
            f32 v = (l2 > 0.01f) ? CLAMP(((foe.x - was.x) * ax + (foe.z - was.z) * az) / l2, 0.0f, 1.0f) : 0.0f;
            f32 dx = was.x + ax * v - foe.x;
            f32 dz = was.z + az * v - foe.z;

            if ((SQ(dx) + SQ(dz)) < SQ(GdfTune("hero.rush_reach", 60.0f))) {
                sH.struck = true;
                StrikeGanondorf(play, hero, "hero.rush_damage", 4.0f);
            }
        }
    }
}

// The Master Sword's beam: the blade raised and charged with light, then a beam of it straight at Ganondorf (Koume's
// beam, in the Light Arrow's gold). His cape held up (R) turns it aside; otherwise it strikes him, even in the air
void RunBeam(PlayState* play, Player* hero, s16 t) {
    s16 charge = (s16)Tune("hero.beam_charge", 24.0f, 4, 120);

    if (t == 0) {
        Anim(play, hero, gPlayerAnim_link_fighter_power_kiru_start, false);
        Audio_PlayActorSound2(&hero->actor, NA_SE_IT_SWORD_CHARGE);
    }
    if (t < charge) {
        Vec3f at = AheadOf(hero, 95.0f, 10.0f);

        Sparkles(play, &at, 1, 255, 230, 120);
        return;
    }
    if (t == charge) {
        Vec3f foe = GanonChest(play);
        f32 dx, dy, dz;

        Anim(play, hero, gPlayerAnim_link_fighter_Lpower_jump_kiru_end, false, -2.0f);
        sH.beamFrom = AheadOf(hero, 55.0f, 30.0f);
        dx = foe.x - sH.beamFrom.x;
        dy = foe.y - sH.beamFrom.y;
        dz = foe.z - sH.beamFrom.z;
        sH.beamYaw = RADF_TO_BINANG(Math_FAtan2F(dx, dz));
        sH.beamPitch = RADF_TO_BINANG(Math_FAtan2F(-dy, sqrtf(SQ(dx) + SQ(dz))));
        sH.beamMax = sqrtf(SQ(dx) + SQ(dy) + SQ(dz));
        sH.beamDist = 0.0f;
        sH.beamScale = GdfTune("hero.beam_width", 0.01f);
        sH.beamOn = true;
        sH.struck = false;
        Audio_PlayActorSound2(&hero->actor, NA_SE_EN_TWINROBA_SHOOT_FIRE);
        Audio_PlayActorSound2(&hero->actor, NA_SE_VO_LI_SWORD_L);
    }
    if (sH.beamOn) {
        sH.beamRoll += -0.3f;
        if (!sH.struck) {
            sH.beamDist = MIN(sH.beamDist + GdfTune("hero.beam_speed", 70.0f), sH.beamMax);
            Audio_PlayActorSound2(&hero->actor, NA_SE_EN_TWINROBA_MS_FIRE - SFX_FLAG);
            if (sH.beamDist >= sH.beamMax) {
                // It reaches where he was: still there, it strikes (or his cape turns it)
                Player* player = GET_PLAYER(play);
                Vec3f end = sH.beamFrom;
                Vec3f foe = GanonChest(play);
                f32 cp = Math_CosS(sH.beamPitch);

                end.x += Math_SinS(sH.beamYaw) * cp * sH.beamDist;
                end.y -= Math_SinS(sH.beamPitch) * sH.beamDist;
                end.z += Math_CosS(sH.beamYaw) * cp * sH.beamDist;
                sH.struck = true;
                if (Math_Vec3f_DistXYZ(&end, &foe) < GdfTune("hero.beam_hit_radius", 70.0f)) {
                    if (PlayAsGanondorf_IsCapeShielding()) {
                        EffectSsHitMark_SpawnFixedScale(play, 1, &end);
                        Audio_PlayActorSound2(&player->actor, NA_SE_IT_SHIELD_REFLECT_MG);
                        Sparkles(play, &end, 10, 255, 230, 120);
                    } else {
                        StrikeGanondorf(play, hero, "hero.beam_damage", 12.0f);
                        Audio_PlayActorSound2(&player->actor, NA_SE_IT_EXPLOSION_LIGHT);
                        Sparkles(play, &end, 14, 255, 255, 170);
                    }
                } else {
                    // Missed: on to the wall
                    sH.beamMax = GdfTune("hero.beam_length", 1400.0f);
                    sH.struck = false;
                    sH.beamDist += 1.0f;
                    if (sH.beamDist >= sH.beamMax) {
                        sH.struck = true;
                    }
                }
            }
        } else {
            Math_ApproachF(&sH.beamScale, 0.0f, 1.0f, 0.0008f);
            if (sH.beamScale <= 0.0f) {
                sH.beamOn = false;
            }
        }
        return;
    }
    if (t > charge + 30) {
        EndAct(play, hero);
    }
}

// The Longshot: hooked into Ganondorf where he floats, it pulls him up to him; one slash, and down he drops
void RunHook(PlayState* play, Player* hero, s16 t) {
    Vec3f foe = GanonChest(play);
    Vec3f hand = (hero->unk_3C8.y != 0.0f) ? hero->unk_3C8 : AheadOf(hero, 45.0f, 15.0f);

    if (t == 0) {
        hero->itemAction = hero->heldItemAction = PLAYER_IA_LONGSHOT;
        HeroModelGroup(hero, PLAYER_MODELGROUP_HOOKSHOT);
        Anim(play, hero, gPlayerAnim_link_hook_shot_ready, false);
        Audio_PlayActorSound2(&hero->actor, NA_SE_IT_HOOKSHOT_READY);
        sH.hookOut = sH.hooked = false;
        sH.fallVel = 0.0f;
        sH.struck = false;
        sH.lunge = 0;
        return;
    }
    if (t < 12) {
        return;
    }
    if (t == 12) {
        sH.tip = hand;
        sH.hookOut = true;
        Audio_PlayActorSound2(&hero->actor, NA_SE_IT_HOOKSHOT_CHAIN);
    }
    if (!sH.hooked && !sH.struck && (sH.lunge == 0)) {
        // Out it flies (true to him: he can't dodge a Longshot so close)
        f32 d = Math_Vec3f_DistXYZ(&sH.tip, &foe);
        f32 step = GdfTune("hero.hook_speed", 66.0f);

        Audio_PlayActorSound2(&hero->actor, NA_SE_IT_HOOKSHOT_CHAIN - SFX_FLAG);
        if (d <= step) {
            sH.tip = foe;
            sH.hooked = true;
            Audio_PlayActorSound2(&GET_PLAYER(play)->actor, NA_SE_IT_HOOKSHOT_STICK_OBJ);
            Anim(play, hero, gPlayerAnim_link_hook_fly_start, false);
        } else {
            sH.tip.x += (foe.x - sH.tip.x) / d * step;
            sH.tip.y += (foe.y - sH.tip.y) / d * step;
            sH.tip.z += (foe.z - sH.tip.z) / d * step;
        }
        if (t > 40) {
            EndAct(play, hero); // (out of reach)
            sH.hookOut = false;
        }
        return;
    }
    if (sH.hooked) {
        // Pulled up along the chain to him
        Vec3f pos = hero->actor.world.pos;
        f32 dx = foe.x - pos.x;
        f32 dy = (foe.y - 45.0f) - pos.y;
        f32 dz = foe.z - pos.z;
        f32 d = sqrtf(SQ(dx) + SQ(dy) + SQ(dz));
        f32 step = GdfTune("hero.hook_pull", 26.0f);

        sH.tip = foe;
        hero->actor.velocity.y = 0.0f;
        Audio_PlayActorSound2(&hero->actor, NA_SE_IT_HOOKSHOT_RECEIVE - SFX_FLAG);
        if (d > GdfTune("hero.hook_slash_range", 60.0f)) {
            hero->actor.world.pos.x += dx / d * MIN(step, d);
            hero->actor.world.pos.y += dy / d * MIN(step, d);
            hero->actor.world.pos.z += dz / d * MIN(step, d);
            return;
        }
        // In reach: one slash
        sH.hooked = false;
        sH.hookOut = false;
        sH.struck = true;
        hero->itemAction = hero->heldItemAction = PLAYER_IA_SWORD_MASTER;
        HeroModelGroup(hero, PLAYER_MODELGROUP_SWORD_AND_SHIELD);
        Anim(play, hero, gPlayerAnim_link_fighter_Lpower_jump_kiru_hit, false, -2.0f);
        Audio_PlayActorSound2(&hero->actor, NA_SE_IT_SWORD_SWING_HARD);
        Audio_PlayActorSound2(&hero->actor, NA_SE_VO_LI_SWORD_L);
        StrikeGanondorf(play, hero, "hero.hook_damage", 8.0f);
        sH.fallVel = 2.0f;
        sH.lunge = 2; // (falling)
        return;
    }
    if (sH.lunge == 2) {
        // Down he drops, and lands
        Vec3f probe = hero->actor.world.pos;
        CollisionPoly* poly;
        s32 bgId;
        f32 floorY;

        probe.y += 10.0f;
        floorY = BgCheck_EntityRaycastFloor3(&play->colCtx, &poly, &bgId, &probe);
        sH.fallVel = MAX(sH.fallVel - 1.6f, -30.0f);
        hero->actor.world.pos.y += sH.fallVel;
        hero->actor.velocity.y = 0.0f;
        if ((floorY > (BGCHECK_Y_MIN + 1.0f)) && (hero->actor.world.pos.y <= floorY)) {
            hero->actor.world.pos.y = floorY;
            Audio_PlayActorSound2(&hero->actor, NA_SE_PL_LAND);
            Anim(play, hero, gPlayerAnim_link_fighter_jump_kiru_finsh_end, false, -2.0f);
            sH.lunge = 3;
            sH.beamRoll = 0.0f; // (frames since he landed)
        } else if (sH.t > 200) {
            EndAct(play, hero); // (no floor under him: let the game take him)
        }
        return;
    }
    // Landed: a moment, then on
    sH.beamRoll += 1.0f;
    if (sH.beamRoll > 14.0f) {
        EndAct(play, hero);
    }
}

// ---- The Legendary Hero's arts (phase 2) ----
// Ganondorf brought down out of the air: he drops, and kneels a moment where he lands
void BringDown(PlayState* play) {
    if (GanondorfAloft() && Tune("hero.phase2_grounds", 1.0f, 0, 1)) {
        PlayAsGanondorf_KnockOutOfAir();
        BossGanon_Player_CsStagger((s16)Tune("hero.bring_down_kneel", 45.0f, 0, 600));
    }
}

// Astra: five strikes in a blink, each from another side of Ganondorf (he flashes from one to the next, a burst of
// light where he was), wherever Ganondorf is, up in the air too; the last brings him down
void RunAstra(PlayState* play, Player* hero, s16 t) {
    s16 gap = (s16)Tune("hero.astra_gap", 6.0f, 2, 30);
    s16 count = (s16)Tune("hero.astra_count", 5.0f, 1, 9);
    s16 i = t / gap;
    s16 k = t % gap;
    Vec3f foe = GET_PLAYER(play)->actor.world.pos;

    if (t == 0) {
        sH.artYaw = (s16)Rand_CenteredFloat(65536.0f);
        sH.foeAloft = GanondorfAloft();
        sH.struck = false;
        Audio_PlayActorSound2(&hero->actor, NA_SE_VO_LI_SWORD_L);
    }
    if (i >= count) {
        if (sH.foeAloft) {
            hero->actor.velocity.y = 0.0f; // (he drops down after him)
        }
        EndAct(play, hero);
        return;
    }
    if (sH.foeAloft) {
        hero->actor.world.pos.y = foe.y - 20.0f; // (held up there beside him)
        hero->actor.velocity.y = 0.0f;
    }
    if (k != 0) {
        return;
    }
    {
        Vec3f was = hero->actor.world.pos;
        s16 a = (s16)(sH.artYaw + i * (s16)(0x10000 / MAX(count, 1)) * 2 + (s16)Rand_CenteredFloat(0x1000));
        f32 r = GdfTune("hero.astra_radius", 80.0f);
        Vec3f to = { foe.x + Math_SinS(a) * r, sH.foeAloft ? (foe.y - 20.0f) : was.y, foe.z + Math_CosS(a) * r };

        was.y += 40.0f;
        Sparkles(play, &was, 6, 255, 240, 170); // (where he was: a flash of him)
        if (!sH.foeAloft && !FloorAt(play, to, was.y - 40.0f)) {
            to = hero->actor.world.pos; // (no floor there: from where he is)
        }
        hero->actor.world.pos = hero->actor.prevPos = to;
        if (!sH.foeAloft) {
            ToFloor(play, hero);
        }
        hero->actor.shape.rot.y = hero->actor.world.rot.y = hero->yaw = Math_Vec3f_Yaw(&to, &foe);
        Anim(play, hero, (i % 2) ? gPlayerAnim_link_fighter_Lside_kiru : gPlayerAnim_link_fighter_Rside_kiru, false,
             -1.0f);
        Audio_PlayActorSound2(&hero->actor, NA_SE_IT_SWORD_SWING_HARD);
        Audio_PlayActorSound2(&hero->actor, NA_SE_EV_FAIRY_DASH);
        if (i > 0) {
            Audio_PlayActorSound2(&hero->actor, NA_SE_VO_LI_SWORD_N);
        }
        if (StrikeGanondorf(play, hero, "hero.astra_damage", 4.0f)) {
            sH.struck = true;
        }
        to.y += 40.0f;
        Sparkles(play, &to, 4, 255, 255, 200);
        if ((i == count - 1) && sH.struck) {
            BringDown(play);
        }
    }
}

// Aether: up after his sword into the air above Ganondorf, a moment at the top, then straight down onto him, blade
// first, carrying him down with him, and a ring of light where he lands
void RunAether(PlayState* play, Player* hero, s16 t) {
    s16 rise = (s16)Tune("hero.aether_rise", 14.0f, 4, 60);
    s16 hang = (s16)Tune("hero.aether_hang", 5.0f, 0, 60);
    Vec3f foe = GET_PLAYER(play)->actor.world.pos;

    if (t == 0) {
        sH.from = hero->actor.world.pos;
        sH.struck = false;
        sH.lunge = 0;
        sH.foeAloft = GanondorfAloft();
        Anim(play, hero, gPlayerAnim_link_fighter_Lpower_jump_kiru, false, -2.0f);
        Audio_PlayActorSound2(&hero->actor, NA_SE_VO_LI_SWORD_L);
        Audio_PlayActorSound2(&hero->actor, NA_SE_IT_SWORD_CHARGE);
    }
    if (t <= rise) {
        // up, over him
        f32 u = (f32)t / rise;
        f32 top = MAX(foe.y, sH.from.y) + GdfTune("hero.aether_height", 230.0f);

        hero->actor.world.pos.x = sH.from.x + (foe.x - sH.from.x) * u;
        hero->actor.world.pos.z = sH.from.z + (foe.z - sH.from.z) * u;
        hero->actor.world.pos.y = sH.from.y + (top - sH.from.y) * sinf(u * (f32)M_PI * 0.5f);
        hero->actor.velocity.y = 0.0f;
        hero->actor.shape.rot.y = hero->actor.world.rot.y = hero->yaw = hero->actor.yawTowardsPlayer;
        Vec3f at = hero->actor.world.pos;
        Sparkles(play, &at, 2, 255, 240, 170);
        sH.artY = top;
        return;
    }
    if (t <= rise + hang) {
        hero->actor.world.pos.y = sH.artY;
        hero->actor.velocity.y = 0.0f;
        if (t == rise + hang) {
            Anim(play, hero, gPlayerAnim_link_fighter_Lpower_jump_kiru_hit, false, -1.0f);
            Audio_PlayActorSound2(&hero->actor, NA_SE_IT_SWORD_SWING_HARD);
        }
        return;
    }
    if (sH.lunge == 0) {
        // down, onto him
        Vec3f probe = hero->actor.world.pos;
        CollisionPoly* poly;
        s32 bgId;
        f32 floorY;

        probe.y += 10.0f;
        floorY = BgCheck_EntityRaycastFloor3(&play->colCtx, &poly, &bgId, &probe);
        hero->actor.world.pos.y -= GdfTune("hero.aether_fall", 45.0f);
        hero->actor.velocity.y = 0.0f;
        Vec3f at = hero->actor.world.pos;
        at.y += 30.0f;
        Sparkles(play, &at, 2, 255, 255, 200);
        if (!sH.struck && (Math_Vec3f_DistXYZ(&hero->actor.world.pos, &foe) < GdfTune("hero.aether_reach", 110.0f))) {
            sH.struck = true;
            if (StrikeGanondorf(play, hero, "hero.aether_damage", 10.0f)) {
                BringDown(play);
            }
        }
        if ((floorY > (BGCHECK_Y_MIN + 1.0f)) && (hero->actor.world.pos.y <= floorY)) {
            Vec3f ring;

            hero->actor.world.pos.y = floorY;
            Anim(play, hero, gPlayerAnim_link_fighter_jump_kiru_finsh_end, false, -1.0f);
            Audio_PlayActorSound2(&hero->actor, NA_SE_IT_EXPLOSION_LIGHT);
            Audio_PlayActorSound2(&hero->actor, NA_SE_PL_LAND);
            ring = hero->actor.world.pos;
            ring.y += 5.0f;
            LightRing(play, ring, 255, 220, 80, 20, 40, 14);
            LightRing(play, ring, 255, 255, 230, 10, 25, 10);
            Sparkles(play, &ring, 16, 255, 240, 170);
            // the ring of light strikes him too, standing near
            if (!sH.struck && !GanondorfAloft() &&
                (Math_Vec3f_DistXZ(&hero->actor.world.pos, &foe) < GdfTune("hero.aether_wave", 170.0f))) {
                sH.struck = true;
                StrikeGanondorf(play, hero, "hero.aether_wave_damage", 6.0f);
            }
            sH.lunge = 1;
            sH.beamRoll = 0.0f;
        } else if (t > rise + hang + 60) {
            EndAct(play, hero); // (nothing under him: the game takes him, and he's put back)
        }
        return;
    }
    sH.beamRoll += 1.0f;
    if (sH.beamRoll > 12.0f) {
        EndAct(play, hero);
    }
}

// The Sages' bind: the blade raised, and six beams of light in the Sages' colours come down on Ganondorf from all
// round and hold him: down out of the air, on his knees, for a few seconds. He's free to strike him meanwhile
void RunBind(PlayState* play, Player* hero, s16 t) {
    s16 charge = (s16)Tune("hero.bind_charge", 22.0f, 4, 120);

    if (t == 0) {
        Anim(play, hero, gPlayerAnim_link_fighter_power_kiru_start, false);
        Audio_PlayActorSound2(&hero->actor, NA_SE_IT_SWORD_CHARGE);
        Audio_PlayActorSound2(&hero->actor, NA_SE_VO_LI_SWORD_L);
    }
    if (t < charge) {
        Vec3f at = AheadOf(hero, 95.0f, 10.0f);
        const Color_RGB8& c = sMedalColor[t % 6];

        Sparkles(play, &at, 1, c.r, c.g, c.b);
        return;
    }
    if (t == charge) {
        Player* player = GET_PLAYER(play);
        Vec3f at = GanonChest(play);

        sH.bindMax = sH.bindT = (s16)Tune("hero.bind_frames", 70.0f, 10, 600);
        Audio_PlayActorSound2(&player->actor, NA_SE_EV_TRIFORCE_FLASH);
        Audio_PlayActorSound2(&player->actor, NA_SE_IT_EXPLOSION_LIGHT);
        // (the Sages' power: his cape doesn't turn it)
        if (GanondorfAloft()) {
            PlayAsGanondorf_KnockOutOfAir();
        }
        BossGanon_Player_CsStagger((s16)(sH.bindT + 10));
        if (player->invincibilityTimer <= 0) {
            Player_InflictDamage(play, -(s32)Tune("hero.bind_damage", 4.0f, 0, 255));
            player->invincibilityTimer = (s8)Tune("hero.art_flinch", 20.0f, 1, 100);
        }
        for (s32 i = 0; i < 6; i++) {
            Sparkles(play, &at, 3, sMedalColor[i].r, sMedalColor[i].g, sMedalColor[i].b);
        }
    }
    if (t > charge + 16) {
        EndAct(play, hero);
    }
}

// His Light Aura: the moment Ganondorf raises his Dark Aura, the Legendary Hero's own light flares up round him. It
// keeps the dark off him (nothing of it hurts him), presses it back while he's near, and once it's pressed small
// enough it breaks: Ganondorf is thrown out of it, staggered, and can't raise it again for a while. No camping in it.
void LightAura(PlayState* play, Player* hero) {
    bool up = sLightHero && (sH.fallenT == 0) && !sTurn.on && Tune("hero.light_aura", 1.0f, 0, 1) &&
              BossGanon_Player_InDarkAura();
    Vec3f chest = hero->actor.world.pos;

    chest.y += 40.0f;
    if (!up) {
        sH.lightAura = 0;
        return;
    }
    if (sH.lightAura++ == 0) {
        Audio_PlayActorSound2(&hero->actor, NA_SE_EV_TRIFORCE_FLASH);
        Audio_PlayActorSound2(&hero->actor, NA_SE_VO_LI_SWORD_L);
        Sparkles(play, &chest, 24, 255, 255, 210);
        LightRing(play, chest, 255, 255, 230, 20, 50, 14);
    }
    // (it, round him: rings of light rising off him, sparkles, a hum)
    if ((sH.lightAura % 6) == 0) {
        Vec3f foot = hero->actor.world.pos;
        foot.y += 2.0f;
        LightRing(play, foot, 255, 235, 140, 16, 36, 12);
    }
    Sparkles(play, &chest, 2, 255, 240, 170);
    if ((sH.lightAura % 20) == 1) {
        Audio_PlayActorSound2(&hero->actor, NA_SE_IT_SWORD_CHARGE);
    }
    // It presses the dark back while he's near it
    Player* player = GET_PLAYER(play);
    f32 d = Math_Vec3f_DistXYZ(&hero->actor.world.pos, &player->actor.world.pos);
    if (d < GdfTune("hero.light_aura_reach", 450.0f)) {
        // (cracking it: about three seconds of him near it, by default, before it shatters)
        f32 crack = BossGanon_Player_CrackDarkAura(
            play, 1.0f / MAX(GdfTune("hero.light_aura_crack_frames", 60.0f), 1.0f));

        if ((sH.lightAura % 4) == 0) {
            // (where the two meet: light striking the dark)
            Vec3f mid = { (hero->actor.world.pos.x + player->actor.world.pos.x) * 0.5f, chest.y + 20.0f,
                          (hero->actor.world.pos.z + player->actor.world.pos.z) * 0.5f };
            Sparkles(play, &mid, 3, 255, 255, 230);
            Audio_PlayActorSound2(&player->actor, NA_SE_EN_GANON_HIT_THUNDER);
        }
        if ((sH.lightAura % 12) == 0) {
            // (a beam of his light driven into it)
            Vec3f at = GanonChest(play);
            LightRing(play, at, 255, 250, 200, 10, (s16)(20 + 30 * crack), 10);
        }
        if (crack >= 1.0f) {
            Vec3f at = GanonChest(play);

            BossGanon_Player_BreakDarkAura(play, (s16)Tune("hero.light_aura_lockout", 200.0f, 0, 5000));
            BossGanon_Player_CsStagger((s16)Tune("hero.light_aura_stagger", 40.0f, 0, 600));
            Audio_PlayActorSound2(&player->actor, NA_SE_IT_EXPLOSION_LIGHT);
            LightRing(play, at, 255, 255, 230, 24, 70, 16);
            LightRing(play, at, 255, 220, 90, 14, 45, 20);
            Sparkles(play, &at, 30, 255, 240, 170);
            sH.lightAura = 0;
        }
    }
}

// His flight: Ganondorf's own levitation, borrowed. Ganondorf up in the air is no refuge from the Legendary Hero: he
// rises and flies at him (faster than he can float), round to his back where his cape doesn't guard, cuts at him
// there, and brings him down; then down to the floor after him
void RunFly(PlayState* play, Player* hero, s16 t) {
    Player* player = GET_PLAYER(play);
    Vec3f chest = GanonChest(play);
    Vec3f* pos = &hero->actor.world.pos;
    s16 back = (s16)(player->actor.shape.rot.y + 0x8000);
    f32 r = GdfTune("hero.fly_reach", 65.0f);
    Vec3f to;

    if (t == 0) {
        sH.flySpeed = 6.0f;
        sH.flyHits = 0;
        sH.flySwing = 0;
        sH.flyDown = false;
        sH.flyAround = 0;
        sH.flyBlocked = 0;
        Anim(play, hero, gPlayerAnim_link_normal_fall_wait, true, -4.0f);
        Audio_PlayActorSound2(&hero->actor, NA_SE_VO_LI_SWORD_L);
        Audio_PlayActorSound2(&hero->actor, NA_SE_EV_FAIRY_DASH);
        Vec3f at = *pos;
        LightRing(play, at, 255, 240, 170, 10, 30, 10);
    }
    hero->actor.gravity = 0.0f;
    hero->actor.velocity.y = 0.0f;
    if (!GanondorfAloft() || (t > (s16)Tune("hero.fly_max", 260.0f, 30, 2000))) {
        sH.flyDown = true;
    }
    if (sH.flyDown) {
        // down to the floor after him
        CollisionPoly* poly;
        s32 bgId;
        Vec3f probe = *pos;
        f32 floorY;

        probe.y += 10.0f;
        floorY = BgCheck_EntityRaycastFloor3(&play->colCtx, &poly, &bgId, &probe);
        pos->y -= GdfTune("hero.fly_drop", 22.0f);
        if ((floorY > BGCHECK_Y_MIN + 1.0f) && (pos->y <= floorY)) {
            pos->y = floorY;
            Anim(play, hero, gPlayerAnim_link_fighter_wait_long, true, -6.0f);
            sH.flyCd = (s16)Tune("hero.fly_wait", 30.0f, 0, 600);
            EndAct(play, hero);
            if (sH.tauntNext) {
                sH.tauntNext = false;
                StartAct(play, hero, HA_TAUNT); // ("Ah ah ah.")
            }
        } else if (floorY <= BGCHECK_Y_MIN + 1.0f) {
            // (over nothing: back over the floor first)
            Vec3f home = { 0.0f, pos->y, 0.0f };
            f32 dx = home.x - pos->x, dz = home.z - pos->z, l = sqrtf(SQ(dx) + SQ(dz));
            pos->y += GdfTune("hero.fly_drop", 22.0f);
            if (l > 1.0f) {
                pos->x += dx / l * 25.0f;
                pos->z += dz / l * 25.0f;
            }
        }
        return;
    }
    // where he's making for: beside him at his own height, round at his back; but with Ganondorf turning to keep him in
    // front (Z-targeting him), the back runs away round him as he goes, so after a moment he comes straight at the front
    // instead (and his cape up there, Astra: strikes from every side)
    bool front = (player->focusActor == &hero->actor) || (sH.flyAround > (s16)Tune("hero.fly_round_for", 25.0f, 0, 600));
    if (front) {
        back = Math_Vec3f_Yaw(&chest, pos);
    }
    to.x = chest.x + Math_SinS(back) * r;
    to.z = chest.z + Math_CosS(back) * r;
    to.y = chest.y - 45.0f;
    {
        f32 dx = to.x - pos->x, dy = to.y - pos->y, dz = to.z - pos->z;
        f32 dist = sqrtf(SQ(dx) + SQ(dy) + SQ(dz));
        bool desperate = hero->actor.colChkInfo.health * 4 <= sH.maxHealth;
        f32 top = GdfTune("hero.fly_speed", 26.0f) * (desperate ? 1.25f : 1.0f);

        Math_StepToF(&sH.flySpeed, top, GdfTune("hero.fly_accel", 3.0f));
        if (dist > 1.0f) {
            f32 step = MIN(sH.flySpeed, dist);

            // (round him, not through him: wide of him while he's still in front; always the same way round, so he
            // doesn't dither)
            if (!front && (dist > 90.0f) && (Math_Vec3f_DistXZ(pos, &chest) < 110.0f)) {
                sH.flyAround++;
                if (sH.strafe == 0) {
                    sH.strafe = ((s16)(Math_Vec3f_Yaw(&chest, &to) - Math_Vec3f_Yaw(&chest, pos)) > 0) ? 60 : -60;
                }
                s16 a = (s16)(Math_Vec3f_Yaw(&chest, pos) + ((sH.strafe > 0) ? 0x2000 : -0x2000));
                to.x = chest.x + Math_SinS(a) * 110.0f;
                to.z = chest.z + Math_CosS(a) * 110.0f;
                dx = to.x - pos->x;
                dz = to.z - pos->z;
                dist = MAX(sqrtf(SQ(dx) + SQ(dy) + SQ(dz)), 1.0f);
            }
            pos->x += dx / dist * step;
            pos->y += dy / dist * step;
            pos->z += dz / dist * step;
        }
        hero->actor.shape.rot.y = hero->actor.world.rot.y = hero->yaw = Math_Vec3f_Yaw(pos, &player->actor.world.pos);
        if ((t % 2) == 0) {
            Vec3f at = *pos;
            at.y += 30.0f;
            Sparkles(play, &at, 1, 255, 240, 170); // (his trail of light)
        }
        // there: his blade, again and again, and down Ganondorf goes
        if (dist < GdfTune("hero.fly_strike_from", 45.0f)) {
            if (sH.flySwing <= 0) {
                sH.flySwing = (s16)Tune("hero.fly_gap", 7.0f, 2, 60);
                Anim(play, hero, (sH.flyHits % 2) ? gPlayerAnim_link_fighter_Lside_kiru : gPlayerAnim_link_fighter_Rside_kiru,
                     false, -1.0f);
                Audio_PlayActorSound2(&hero->actor, NA_SE_IT_SWORD_SWING_HARD);
                bool struck = StrikeGanondorf(play, hero, "hero.fly_damage", 3.0f);
                if (!struck && (++sH.flyBlocked >= 2) && Tune("hero.astra", 1.0f, 0, 1)) {
                    StartAct(play, hero, HA_ASTRA); // (the cape turns him from the front: from every side at once, then)
                    return;
                }
                if (struck) {
                    sH.flyHits++;
                    if (sH.flyHits >= (s16)Tune("hero.fly_hits", 1.0f, 1, 20)) {
                        Vec3f at = chest;
                        // struck in mid-air by his flight: Ganondorf tumbles down out of it, stunned; no levitating
                        // again till he's up
                        PlayAsGanondorf_KnockOutOfAir();
                        BossGanon_Player_StartTumble((s16)Tune("hero.tumble_frames", 60.0f, 1, 2000));
                        Audio_PlayActorSound2(&player->actor, NA_SE_IT_EXPLOSION_LIGHT);
                        LightRing(play, at, 255, 230, 120, 14, 40, 12);
                        sH.flyDown = true;
                        sH.tauntNext = Tune("hero.taunt", 1.0f, 0, 1) != 0;
                    }
                }
            }
            sH.flySwing--;
        } else if ((t % 40) == 20) {
            Anim(play, hero, gPlayerAnim_link_normal_fall_wait, true, -4.0f);
        }
    }
}

// ---- The Legendary Hero's items, made overpowering ----
// The bombchu barrage: a score and more of bombchus pour out of a great pillar of light and run at Ganondorf along the
// floor, turning after him (leaping up at him if he's in the air); five of them, at random, are rockets: fire behind
// them, straight at him at an immense speed, turning only a little (a trident lunge gets out of the way)
struct Chu {
    bool on = false;
    bool rocket = false, leaping = false, dropping = false;
    f32 vy = 0.0f;
    Vec3f pos = {}, dir = {};
    s16 yaw = 0, pitch = 0, t = 0, delay = 0;
    f32 speed = 0.0f;
};
Chu sChus[40];

// The Megaton Hammer of Justice: boulders of light out of the ground where it lands, coming for Ganondorf, slowly at
// first and faster every frame, till they strike him or a wall
struct Boulder {
    bool on = false;
    Vec3f pos = {}, dir = {};
    f32 speed = 0.0f, spin = 0.0f;
    s16 t = 0, delay = 0;
    u8 phase = 0;    // 0 rising out of the ground, 1 held in the air over him, 2 off at Ganondorf
    s16 hold = 0;    // frames it's held there
    Vec3f home = {}; // where it's held
};
Boulder sBoulders[8];

void ClearProjectiles() {
    for (Chu& c : sChus) {
        c.on = false;
    }
    for (Boulder& b : sBoulders) {
        b.on = false;
    }
    sH.chuPillarT = 0;
    sH.slowT = 0;
    sH.topY = -99999.0f;
}

void Blast(PlayState* play, Vec3f at, s16 scale) {
    static Vec3f zero = { 0.0f, 0.0f, 0.0f };

    EffectSsBomb2_SpawnLayered(play, &at, &zero, &zero, scale, 19);
    SoundSource_PlaySfxAtFixedWorldPos(play, &at, 20, NA_SE_IT_BOMB_EXPLOSION);
}

// Ganondorf struck by one of them (no cape turns an explosion; a boulder of light it does, from the front)
bool ProjectileHits(PlayState* play, Vec3f from, const char* dmgKey, f32 dmgDef, const char* flinchKey, f32 flinchDef,
                    bool capeGuards) {
    Player* player = GET_PLAYER(play);
    Vec3f at = GanonChest(play);

    if (GanonShrugsOff(play, at)) {
        return false;
    }

    if (capeGuards) {
        s16 side = (s16)(Math_Vec3f_Yaw(&player->actor.world.pos, &from) - player->actor.shape.rot.y);
        if (PlayAsGanondorf_IsCapeShielding() && (ABS(side) < (s16)Tune("hero.cape_front", 16384.0f, 0, 32767))) {
            EffectSsHitMark_SpawnFixedScale(play, 1, &at);
            Audio_PlayActorSound2(&player->actor, NA_SE_IT_SHIELD_REFLECT_SW);
            return false;
        }
    }
    if (player->invincibilityTimer <= 0) {
        Player_InflictDamage(play, -(s32)Tune(dmgKey, dmgDef, 0, 255));
        player->invincibilityTimer = (s8)Tune(flinchKey, flinchDef, 1, 100);
    }
    return true;
}

void UpdateProjectiles(PlayState* play, Player* hero) {
    Player* player = GET_PLAYER(play);
    Vec3f chest = GanonChest(play);
    bool aloft = GanondorfAloft();

    if (sH.chuPillarT > 0) {
        sH.chuPillarT--;
    }
    for (Chu& c : sChus) {
        if (!c.on) {
            continue;
        }
        if (c.delay > 0) {
            c.delay--;
            continue;
        }
        if (c.t++ == 0) {
            // out of the pillar of light: falling out of it, high up, a flash where it comes out
            c.pos.y += c.rocket ? Rand_ZeroFloat(200.0f) + 250.0f : Rand_ZeroFloat(260.0f) + 120.0f;
            c.dropping = !c.rocket;
            c.vy = 0.0f;
            Sparkles(play, &c.pos, 3, 255, 240, 170);
            if ((c.t % 3) == 0) {
                Audio_PlayActorSound2(&hero->actor, NA_SE_IT_BOMBCHU_MOVE);
            }
        }
        bool boom = false, hit = false;
        Vec3f was = c.pos;

        if (c.rocket || c.leaping) {
            // straight at him, turning only a little
            Vec3f want = { chest.x - c.pos.x, chest.y - c.pos.y, chest.z - c.pos.z };
            f32 l = MAX(sqrtf(SQ(want.x) + SQ(want.y) + SQ(want.z)), 1.0f);
            f32 turn = c.rocket ? GdfTune("hero.chu_rocket_turn", 0.06f) : 0.2f;

            c.dir.x += want.x / l * turn;
            c.dir.y += want.y / l * turn;
            c.dir.z += want.z / l * turn;
            l = MAX(sqrtf(SQ(c.dir.x) + SQ(c.dir.y) + SQ(c.dir.z)), 0.001f);
            c.dir.x /= l;
            c.dir.y /= l;
            c.dir.z /= l;
            Math_StepToF(&c.speed, c.rocket ? GdfTune("hero.chu_rocket_speed", 45.0f) : 20.0f, c.rocket ? 8.0f : 3.0f);
            c.pos.x += c.dir.x * c.speed;
            c.pos.y += c.dir.y * c.speed;
            c.pos.z += c.dir.z * c.speed;
            c.yaw = Math_Atan2S(c.dir.z, c.dir.x);
            c.pitch = (s16)-Math_Atan2S(sqrtf(SQ(c.dir.x) + SQ(c.dir.z)), c.dir.y);
            if (c.rocket && ((c.t % 1) == 0)) {
                Vec3f tail = { c.pos.x - c.dir.x * 15.0f, c.pos.y - c.dir.y * 15.0f, c.pos.z - c.dir.z * 15.0f };
                SparkleAt(play, &tail, 255, 110, 20, 1100); // (its rocket's fire)
                if ((c.t % 3) == 0) {
                    Audio_PlayActorSound2(&player->actor, NA_SE_EV_FIRE_PILLAR_S - SFX_FLAG);
                }
            }
            // into a wall or the floor: it goes off there
            {
                Vec3f res;
                CollisionPoly* poly;
                s32 bgId;
                if (BgCheck_EntityLineTest1(&play->colCtx, &was, &c.pos, &res, &poly, true, true, true, true, &bgId)) {
                    c.pos = res;
                    boom = true;
                }
            }
            if (c.t > (c.rocket ? 70 : 90)) {
                boom = true;
            }
        } else if (c.dropping) {
            // falling out of the pillar to the floor, then off after him
            CollisionPoly* poly;
            s32 bgId;
            Vec3f probe = c.pos;
            f32 floorY;

            probe.y += 30.0f;
            floorY = BgCheck_EntityRaycastFloor3(&play->colCtx, &poly, &bgId, &probe);
            c.vy -= 1.6f;
            c.pos.y += c.vy;
            c.pos.x += Math_SinS(c.yaw) * 2.0f;
            c.pos.z += Math_CosS(c.yaw) * 2.0f;
            c.pitch = (s16)CLAMP(-c.vy * 600.0f, 0, 0x3000);
            if ((floorY > BGCHECK_Y_MIN + 1.0f) && (c.pos.y <= floorY)) {
                c.pos.y = floorY;
                c.dropping = false;
                c.pitch = 0;
                LightRing(play, c.pos, 255, 235, 140, 6, 16, 8);
            } else if (c.t > 120) {
                boom = true;
            }
        } else {
            // along the floor, turning after him
            s16 to = Math_Vec3f_Yaw(&c.pos, &player->actor.world.pos);
            Math_SmoothStepToS(&c.yaw, to, 3, (s16)Tune("hero.chu_turn", 1800.0f, 0, 0x8000), 0);
            Math_StepToF(&c.speed, GdfTune("hero.chu_speed", 10.0f), 1.0f);
            c.pos.x += Math_SinS(c.yaw) * c.speed;
            c.pos.z += Math_CosS(c.yaw) * c.speed;
            {
                CollisionPoly* poly;
                s32 bgId;
                Vec3f probe = c.pos;
                probe.y += 30.0f;
                f32 floorY = BgCheck_EntityRaycastFloor3(&play->colCtx, &poly, &bgId, &probe);
                if ((floorY < BGCHECK_Y_MIN + 1.0f) || (floorY > c.pos.y + 25.0f)) {
                    boom = true; // (off the edge, or into a wall)
                } else {
                    c.pos.y = floorY;
                }
            }
            c.pitch = 0;
            // he's above: it leaps up at him
            if (aloft && (Math_Vec3f_DistXZ(&c.pos, &player->actor.world.pos) < 90.0f)) {
                c.leaping = true;
                c.dir = { Math_SinS(c.yaw) * 0.3f, 1.0f, Math_CosS(c.yaw) * 0.3f };
                Audio_PlayActorSound2(&player->actor, NA_SE_IT_BOMBCHU_MOVE);
            }
            if (c.t > (s16)Tune("hero.chu_life", 240.0f, 20, 2000)) {
                boom = true;
            }
        }
        if ((Math_Vec3f_DistXYZ(&c.pos, &chest) < 50.0f) ||
            (!aloft && !c.rocket && !c.leaping && !c.dropping &&
             (Math_Vec3f_DistXZ(&c.pos, &player->actor.world.pos) < 40.0f))) {
            boom = hit = true;
        }
        if (boom) {
            c.on = false;
            Blast(play, c.pos, c.rocket ? 140 : 90);
            if (hit || (Math_Vec3f_DistXYZ(&c.pos, &chest) < 90.0f)) {
                ProjectileHits(play, c.pos, c.rocket ? "hero.chu_rocket_damage" : "hero.chu_damage", c.rocket ? 4.0f : 2.0f,
                               "hero.chu_flinch", 6.0f, false);
            }
        }
    }
    for (Boulder& b : sBoulders) {
        if (!b.on) {
            continue;
        }
        if (b.delay > 0) {
            b.delay--;
            continue;
        }
        if (b.t++ == 0) {
            // (bursting up out of the ground)
            Vec3f g = b.pos;
            g.y += 40.0f;
            Audio_PlayActorSound2(&hero->actor, NA_SE_EV_STONE_BOUND);
            LightRing(play, g, 255, 240, 170, 16, 40, 12);
            EffectSsHahen_SpawnBurst(play, &g, 8.0f, 0, 8, 6, 8, -1, 10, NULL);
        }
        if (b.phase == 0) {
            // rising to where it's held, slowing as it gets there
            Math_ApproachF(&b.pos.y, b.home.y, 0.25f, 40.0f);
            b.spin += 0.15f;
            Sparkles(play, &b.pos, 1, 255, 240, 170);
            if (fabsf(b.pos.y - b.home.y) < 4.0f) {
                b.phase = 1;
            }
            continue;
        }
        if (b.phase == 1) {
            // held there, humming, turning slowly, light gathering in it
            b.pos.y = b.home.y + Math_SinS((s16)(b.t * 0x900)) * 6.0f;
            b.spin += 0.05f;
            if ((b.t % 3) == 0) {
                Sparkles(play, &b.pos, 2, 255, 250, 210);
            }
            if (--b.hold <= 0) {
                // off: straight at him, fast from the start, faster every frame
                Vec3f to = { chest.x - b.pos.x, chest.y - b.pos.y, chest.z - b.pos.z };
                f32 l = MAX(sqrtf(SQ(to.x) + SQ(to.y) + SQ(to.z)), 1.0f);
                b.dir = { to.x / l, to.y / l, to.z / l };
                b.speed = GdfTune("hero.boulder_launch", 12.0f);
                b.phase = 2;
                Audio_PlayActorSound2(&hero->actor, NA_SE_IT_EXPLOSION_LIGHT);
                Audio_PlayActorSound2(&hero->actor, NA_SE_EN_GANON_FIRE); // (its rush)
                LightRing(play, b.pos, 255, 235, 140, 20, 50, 10);
            }
            continue;
        }
        Vec3f was = b.pos;
        Vec3f want = { chest.x - b.pos.x, chest.y - b.pos.y, chest.z - b.pos.z };
        f32 l = MAX(sqrtf(SQ(want.x) + SQ(want.y) + SQ(want.z)), 1.0f);
        f32 turn = GdfTune("hero.boulder_turn", 0.12f);

        b.dir.x += want.x / l * turn;
        b.dir.y += want.y / l * turn;
        b.dir.z += want.z / l * turn;
        l = MAX(sqrtf(SQ(b.dir.x) + SQ(b.dir.y) + SQ(b.dir.z)), 0.001f);
        b.dir.x /= l;
        b.dir.y /= l;
        b.dir.z /= l;
        b.speed += GdfTune("hero.boulder_accel", 0.3f); // (faster every frame)
        b.pos.x += b.dir.x * b.speed;
        b.pos.y += b.dir.y * b.speed;
        b.pos.z += b.dir.z * b.speed;
        b.spin += b.speed * 0.02f;
        Sparkles(play, &b.pos, 2, 255, 240, 170);
        if ((b.t % 8) == 0) {
            Audio_PlayActorSound2(&player->actor, NA_SE_EV_STONE_ROLLING - SFX_FLAG);
        }
        bool shatter = false;
        {
            Vec3f res;
            CollisionPoly* poly;
            s32 bgId;
            if (BgCheck_EntityLineTest1(&play->colCtx, &was, &b.pos, &res, &poly, true, true, true, true, &bgId)) {
                b.pos = res;
                shatter = true;
            }
        }
        if (Math_Vec3f_DistXYZ(&b.pos, &chest) < GdfTune("hero.boulder_reach", 150.0f)) {
            ProjectileHits(play, b.pos, "hero.boulder_damage", 6.0f, "hero.art_flinch", 20.0f, true);
            shatter = true;
        } else if (shatter && (Math_Vec3f_DistXYZ(&b.pos, &chest) < GdfTune("hero.boulder_blast", 220.0f))) {
            // (crashing down next to him: the blast catches him too)
            ProjectileHits(play, b.pos, "hero.boulder_damage", 6.0f, "hero.art_flinch", 20.0f, true);
        }
        if (b.t > 400) {
            shatter = true;
        }
        if (shatter) {
            b.on = false;
            Audio_PlayActorSound2(&player->actor, NA_SE_EV_WALL_BROKEN);
            Audio_PlayActorSound2(&player->actor, NA_SE_IT_EXPLOSION_LIGHT);
            Sparkles(play, &b.pos, 30, 255, 240, 170);
            LightRing(play, b.pos, 255, 230, 120, 30, 80, 14);
            Blast(play, b.pos, 160);
        }
    }
}

// The barrage: he raises his hand, the pillar of light comes down ahead of him, and out of it they pour
void RunChus(PlayState* play, Player* hero, s16 t) {
    Player* player = GET_PLAYER(play);

    if (t == 0) {
        Anim(play, hero, gPlayerAnim_link_fighter_power_kiru_start, false);
        Audio_PlayActorSound2(&hero->actor, NA_SE_VO_LI_SWORD_L);
        sH.chuPillar = AheadOf(hero, 90.0f, 0.0f);
        sH.chuPillarMax = sH.chuPillarT =
            (s16)(Tune("hero.chu_spawn_frames", 70.0f, 1, 600) + Tune("hero.chu_pillar_linger", 30.0f, 0, 600));
        Audio_PlayActorSound2(&hero->actor, NA_SE_EV_TRIFORCE_FLASH);
        LightRing(play, sH.chuPillar, 255, 240, 170, 20, 50, 16);
    }
    if (t == (s16)Tune("hero.chu_pillar_land", 12.0f, 0, 120)) {
        s32 n = (s32)Tune("hero.chu_count", 24.0f, 1, 40);
        f32 spawn = (f32)Tune("hero.chu_spawn_frames", 70.0f, 1, 600);
        s32 rockets = (s32)Tune("hero.chu_rockets", 5.0f, 0, 40);
        s32 slot = 0;
        s16 toward = Math_Vec3f_Yaw(&sH.chuPillar, &player->actor.world.pos);

        for (s32 i = 0; (i < n) && (slot < ARRAY_COUNT(sChus)); i++) {
            while ((slot < ARRAY_COUNT(sChus)) && sChus[slot].on) {
                slot++;
            }
            if (slot >= ARRAY_COUNT(sChus)) {
                break;
            }
            Chu& c = sChus[slot];
            c = Chu();
            c.on = true;
            c.pos = sH.chuPillar;
            c.pos.x += Rand_CenteredFloat(30.0f);
            c.pos.z += Rand_CenteredFloat(30.0f);
            c.yaw = (s16)(toward + (s16)Rand_CenteredFloat(0x8000)); // (out every way, then round after him)
            c.delay = (s16)(((f32)i / (f32)MAX(n, 1)) * spawn); // (pouring out over the pillar's time)
            c.speed = 4.0f;
        }
        // five of them, at random, rockets
        for (s32 k = 0; k < rockets; k++) {
            s32 i = (s32)Rand_ZeroFloat((f32)ARRAY_COUNT(sChus) - 0.01f);
            for (s32 tries = 0; tries < ARRAY_COUNT(sChus); tries++, i = (i + 1) % ARRAY_COUNT(sChus)) {
                if (sChus[i].on && !sChus[i].rocket) {
                    Chu& c = sChus[i];
                    c.rocket = true;
                    c.pos.y += 40.0f;
                    c.dir = { Math_SinS(c.yaw) * 0.4f, 0.6f, Math_CosS(c.yaw) * 0.4f };
                    c.speed = 10.0f;
                    break;
                }
            }
        }
        Audio_PlayActorSound2(&hero->actor, NA_SE_IT_BOMBCHU_MOVE);
        Audio_PlayActorSound2(&hero->actor, NA_SE_IT_EXPLOSION_LIGHT);
        LightRing(play, sH.chuPillar, 255, 235, 140, 30, 70, 18);
    }
    // (his hand up while they pour out, about half of it)
    if (t > (s16)(Tune("hero.chu_pillar_land", 12.0f, 0, 120) + Tune("hero.chu_spawn_frames", 70.0f, 1, 600) / 2)) {
        EndAct(play, hero);
    }
}

// The Megaton Hammer of Justice: up over his head and down, and the boulders of light rise where it lands
void RunHammer(PlayState* play, Player* hero, s16 t) {
    s16 impact = (s16)Tune("hero.hammer_impact", 10.0f, 1, 60);

    if (t == 0) {
        hero->itemAction = hero->heldItemAction = PLAYER_IA_HAMMER;
        HeroModelGroup(hero, PLAYER_MODELGROUP_HAMMER);
        Anim(play, hero, gPlayerAnim_link_hammer_hit, false, -2.0f);
        Audio_PlayActorSound2(&hero->actor, NA_SE_VO_LI_SWORD_L);
    }
    if (t == impact) {
        Player* player = GET_PLAYER(play);
        Vec3f at = AheadOf(hero, 55.0f, 0.0f);
        s32 n = (s32)Tune("hero.hammer_boulders", 4.0f, 1, ARRAY_COUNT(sBoulders));
        s16 toward = Math_Vec3f_Yaw(&at, &player->actor.world.pos);

        Audio_PlayActorSound2(&hero->actor, NA_SE_IT_HAMMER_HIT);
        Audio_PlayActorSound2(&hero->actor, NA_SE_IT_EXPLOSION_LIGHT);
        LightRing(play, at, 255, 235, 140, 24, 60, 14);
        Sparkles(play, &at, 20, 255, 240, 170);
        // The slam: the ground shakes, light bursts out of it in rings, rock flies; and out of the ground round him
        // the boulders of light rise, up over his head, held there in a row, then off at Ganondorf one after another
        (void)toward;
        {
            Vec3f zero = { 0.0f, 0.0f, 0.0f };
            Vec3f ground = at;
            s16 q = Quake_Add(GET_ACTIVE_CAM(play), 3);

            Quake_SetSpeed(q, 24000);
            Quake_SetQuakeValues(q, (s16)Tune("hero.hammer_quake", 10.0f, 0, 60), 0, 0, 0);
            Quake_SetCountdown(q, 18);
            Audio_PlayActorSound2(&hero->actor, NA_SE_EV_BOX_BREAK); // (the ground giving)
            Audio_PlayActorSound2(&hero->actor, NA_SE_IT_BOMB_EXPLOSION);
            LightRing(play, ground, 255, 255, 230, 40, 110, 18);
            LightRing(play, ground, 255, 220, 100, 20, 70, 24);
            EffectSsBlast_SpawnWhiteShockwave(play, &ground, &zero, &zero);
            EffectSsHahen_SpawnBurst(play, &ground, 14.0f, 0, 12, 10, 18, -1, 10, NULL);
            Sparkles(play, &ground, 40, 255, 240, 170);
        }
        {
            f32 side = GdfTuneAt("hero.boulder_hold_at", 0, 120.0f);  // (apart, side by side)
            f32 up = GdfTuneAt("hero.boulder_hold_at", 1, 220.0f);    // (over his head)
            s16 yaw = hero->actor.shape.rot.y;
            for (s32 i = 0, made = 0; (i < ARRAY_COUNT(sBoulders)) && (made < n); i++) {
                if (sBoulders[i].on) {
                    continue;
                }
                Boulder& b = sBoulders[i];
                f32 off = ((f32)made - (f32)(n - 1) * 0.5f) * side;
                f32 lift = up + 40.0f * (1.0f - fabsf(off) / MAX(side * n * 0.5f, 1.0f)); // (the middle ones higher)
                b = Boulder();
                b.on = true;
                b.home = hero->actor.world.pos;
                b.home.x += Math_CosS(yaw) * off - Math_SinS(yaw) * 30.0f;
                b.home.z += -Math_SinS(yaw) * off - Math_CosS(yaw) * 30.0f;
                b.home.y += lift;
                b.pos = b.home;
                b.pos.y = hero->actor.world.pos.y - 40.0f; // (out of the ground under where it'll hang)
                b.phase = 0;
                b.hold = (s16)(Tune("hero.boulder_hold", 20.0f, 0, 600) + made * Tune("hero.boulder_gap", 8.0f, 0, 120));
                b.speed = GdfTune("hero.boulder_speed", 2.0f);
                b.delay = (s16)(made * 2);
                made++;
            }
        }
    }
    if (t > impact + 14) {
        EndAct(play, hero);
    }
}

// ---- The Legendary Hero's sword arts: Helm Splitter, Back Slice, Mortal Draw, Flurry Rush ----
// One of these arts strikes Ganondorf: as StrikeGanondorf, but it can go through his cape (from above, or a blow
// nothing turns), lands even while he's still reeling from the one before (a string of them), and its own flinch
bool StrikeGanondorfEx(PlayState* play, Player* hero, const char* dmgKey, f32 dmgDef, bool throughCape, s8 flinch) {
    Player* player = GET_PLAYER(play);
    Vec3f at = GanonChest(play);

    if (GanonShrugsOff(play, at)) {
        return false;
    }
    s16 from = (s16)(Math_Vec3f_Yaw(&player->actor.world.pos, &hero->actor.world.pos) - player->actor.shape.rot.y);

    if (!throughCape && PlayAsGanondorf_IsCapeShielding() &&
        (ABS(from) < (s16)Tune("hero.cape_front", 16384.0f, 0, 32767))) {
        EffectSsHitMark_SpawnFixedScale(play, 1, &at);
        Audio_PlayActorSound2(&player->actor, NA_SE_IT_SHIELD_REFLECT_SW);
        return false;
    }
    Player_InflictDamage(play, -(s32)Tune(dmgKey, dmgDef, 0, 255));
    player->invincibilityTimer = flinch;
    EffectSsHitMark_SpawnFixedScale(play, 0, &at);
    Audio_PlayActorSound2(&player->actor, NA_SE_IT_SWORD_STRIKE);
    return true;
}

// Where he'd land, kept on the floor: there if there's floor, else where he is
Vec3f LandingAt(PlayState* play, Player* hero, Vec3f want) {
    if (FloorAt(play, want, hero->actor.world.pos.y)) {
        return want;
    }
    return hero->actor.world.pos;
}

// Helm Splitter: a bash of his Mirror Shield that staggers Ganondorf (unless his cape is up), a vault over his head with
// a cut at the top of it, down behind him, and a turning slash into his back
void RunHelm(PlayState* play, Player* hero, s16 t) {
    Player* player = GET_PLAYER(play);
    Vec3f foe = player->actor.world.pos;
    s16 bash = (s16)Tune("hero.helm_bash", 6.0f, 1, 40);
    s16 vault = (s16)Tune("hero.helm_vault", 16.0f, 4, 60);

    if (t == 0) {
        sH.struck = false;
        sH.from = hero->actor.world.pos;
        Anim(play, hero, gPlayerAnim_link_fighter_defense, false, -2.0f);
        Audio_PlayActorSound2(&hero->actor, NA_SE_IT_SHIELD_POSTURE);
        Audio_PlayActorSound2(&hero->actor, NA_SE_VO_LI_SWORD_N);
    }
    if (t < bash) {
        // in behind the shield
        if (hero->actor.xzDistToPlayer > GdfTune("hero.helm_bash_reach", 75.0f)) {
            Vec3f to = AheadOf(hero, 0.0f, GdfTune("hero.helm_bash_speed", 14.0f));
            if (FloorAt(play, to, hero->actor.world.pos.y)) {
                hero->actor.world.pos.x = to.x;
                hero->actor.world.pos.z = to.z;
            }
        }
        return;
    }
    if (t == bash) {
        Vec3f at = AheadOf(hero, 45.0f, 30.0f);

        Audio_PlayActorSound2(&hero->actor, NA_SE_IT_SHIELD_BOUND);
        Sparkles(play, &at, 10, 255, 255, 230);
        if ((hero->actor.xzDistToPlayer < GdfTune("hero.helm_bash_reach", 75.0f) + 40.0f) &&
            StrikeGanondorfEx(play, hero, "hero.helm_bash_damage", 2.0f, false, 4)) {
            BossGanon_Player_CsStagger((s16)Tune("hero.helm_stun", 30.0f, 0, 600)); // (reeling)
        }
        // the vault: from here over his head to as far behind him
        {
            s16 yaw = Math_Vec3f_Yaw(&hero->actor.world.pos, &foe);
            f32 r = GdfTune("hero.helm_land_behind", 90.0f);
            Vec3f land = { foe.x + Math_SinS(yaw) * r, hero->actor.world.pos.y, foe.z + Math_CosS(yaw) * r };

            sH.from = hero->actor.world.pos;
            sH.to = LandingAt(play, hero, land);
            sH.artYaw = yaw;
            sH.artY = MAX(foe.y, sH.from.y) + GdfTune("hero.helm_height", 190.0f);
        }
        Anim(play, hero, gPlayerAnim_link_fighter_front_jump, false, -1.0f);
        Audio_PlayActorSound2(&hero->actor, NA_SE_PL_JUMP);
        Audio_PlayActorSound2(&hero->actor, NA_SE_VO_LI_AUTO_JUMP);
        return;
    }
    if (t <= bash + vault) {
        f32 u = (f32)(t - bash) / vault;

        hero->actor.world.pos.x = sH.from.x + (sH.to.x - sH.from.x) * u;
        hero->actor.world.pos.z = sH.from.z + (sH.to.z - sH.from.z) * u;
        hero->actor.world.pos.y = sH.from.y + (sH.to.y - sH.from.y) * u + (sH.artY - sH.from.y) * sinf(u * (f32)M_PI);
        hero->actor.velocity.y = 0.0f;
        hero->actor.shape.rot.y = hero->actor.world.rot.y = hero->yaw = sH.artYaw; // (facing on, over him)
        {
            Vec3f at = hero->actor.world.pos;
            Sparkles(play, &at, 2, 255, 240, 170);
        }
        // the cut at the top, down into his head (no cape keeps that off)
        if (!sH.struck && (u >= 0.45f)) {
            Vec3f top = GanonChest(play);

            sH.struck = true;
            Anim(play, hero, gPlayerAnim_link_fighter_jump_kiru_finsh, false, -1.0f);
            Audio_PlayActorSound2(&hero->actor, NA_SE_IT_SWORD_SWING_HARD);
            StrikeGanondorfEx(play, hero, "hero.helm_damage", 8.0f, true, 4);
            top.y += 50.0f;
            LightRing(play, top, 255, 245, 200, 12, 30, 10);
            Sparkles(play, &top, 12, 255, 255, 220);
        }
        if (t == bash + vault) {
            ToFloor(play, hero);
            Audio_PlayActorSound2(&hero->actor, NA_SE_PL_LAND);
            // turning, the slash into his back
            hero->actor.shape.rot.y = hero->actor.world.rot.y = hero->yaw = hero->actor.yawTowardsPlayer;
            Anim(play, hero, gPlayerAnim_link_fighter_turn_kiruR, false, -1.0f);
            Audio_PlayActorSound2(&hero->actor, NA_SE_IT_SWORD_SWING_HARD);
            Audio_PlayActorSound2(&hero->actor, NA_SE_VO_LI_SWORD_L);
        }
        return;
    }
    if (t == bash + vault + 4) {
        // (from behind him: his cape only guards his front, so it's turned only if he's spun round already)
        if (hero->actor.xzDistToPlayer < GdfTune("hero.helm_back_reach", 150.0f)) {
            Vec3f at = GanonChest(play);
            if (StrikeGanondorfEx(play, hero, "hero.helm_back_damage", 6.0f, false, 20)) {
                LightRing(play, at, 255, 230, 120, 14, 36, 10);
            }
        }
    }
    if (t > bash + vault + 16) {
        EndAct(play, hero);
    }
}

// Back Slice: rolling round Ganondorf to his back (where his cape doesn't guard), turning the roll into a jumping slice
void RunBackSlice(PlayState* play, Player* hero, s16 t) {
    Player* player = GET_PLAYER(play);
    Vec3f foe = player->actor.world.pos;
    s16 roll = (s16)Tune("hero.backslice_roll", 12.0f, 4, 60);
    s16 jump = (s16)Tune("hero.backslice_jump", 10.0f, 4, 60);

    if (t == 0) {
        // from where he is round to Ganondorf's back, the short way
        s16 a0 = Math_Vec3f_Yaw(&foe, &hero->actor.world.pos);
        s16 a1 = (s16)(player->actor.shape.rot.y + 0x8000);
        s16 da = (s16)(a1 - a0);

        sH.artYaw = a0;
        sH.lunge = da; // (how far round)
        sH.artY = CLAMP(hero->actor.xzDistToPlayer, 70.0f, 120.0f);
        sH.struck = false;
        sH.from = hero->actor.world.pos;
        Anim(play, hero, (da > 0) ? gPlayerAnim_link_fighter_Lside_jump : gPlayerAnim_link_fighter_Rside_jump, false,
             -2.0f);
        Audio_PlayActorSound2(&hero->actor, NA_SE_PL_ROLL);
        Audio_PlayActorSound2(&hero->actor, NA_SE_VO_LI_SWORD_N);
    }
    if (t <= roll) {
        f32 u = (f32)t / roll;
        s16 a = (s16)(sH.artYaw + (s16)(sH.lunge * u));
        Vec3f to = { foe.x + Math_SinS(a) * sH.artY, hero->actor.world.pos.y, foe.z + Math_CosS(a) * sH.artY };

        if (FloorAt(play, to, hero->actor.world.pos.y)) {
            hero->actor.world.pos.x = to.x;
            hero->actor.world.pos.z = to.z;
        }
        hero->actor.shape.rot.y = hero->actor.world.rot.y = hero->yaw = Math_Vec3f_Yaw(&hero->actor.world.pos, &foe);
        if ((t % 2) == 0) {
            Vec3f at = hero->actor.world.pos;
            Sparkles(play, &at, 1, 255, 240, 170);
        }
        if (t == roll) {
            // into the jumping slice
            sH.from = hero->actor.world.pos;
            Anim(play, hero, gPlayerAnim_link_fighter_jump_rollkiru, false, -1.0f);
            Audio_PlayActorSound2(&hero->actor, NA_SE_IT_ROLLING_CUT);
            Audio_PlayActorSound2(&hero->actor, NA_SE_VO_LI_SWORD_L);
        }
        return;
    }
    if (t <= roll + jump) {
        f32 u = (f32)(t - roll) / jump;
        s16 yaw = Math_Vec3f_Yaw(&sH.from, &foe);
        f32 in = MAX(Math_Vec3f_DistXZ(&sH.from, &foe) - 50.0f, 0.0f);

        hero->actor.world.pos.x = sH.from.x + Math_SinS(yaw) * in * u;
        hero->actor.world.pos.z = sH.from.z + Math_CosS(yaw) * in * u;
        hero->actor.world.pos.y = sH.from.y + GdfTune("hero.backslice_hop", 45.0f) * sinf(u * (f32)M_PI);
        hero->actor.velocity.y = 0.0f;
        hero->actor.shape.rot.y = hero->actor.world.rot.y = hero->yaw = yaw;
        if (!sH.struck && (u >= 0.5f)) {
            Vec3f at = GanonChest(play);

            sH.struck = true;
            Audio_PlayActorSound2(&hero->actor, NA_SE_IT_SWORD_SWING_HARD);
            if (StrikeGanondorfEx(play, hero, "hero.backslice_damage", 8.0f, false, 20)) {
                BossGanon_Player_CsStagger((s16)Tune("hero.backslice_stagger", 20.0f, 0, 600));
                LightRing(play, at, 255, 230, 120, 14, 36, 10);
                Sparkles(play, &at, 12, 255, 240, 170);
            }
        }
        if (t == roll + jump) {
            ToFloor(play, hero);
            Audio_PlayActorSound2(&hero->actor, NA_SE_PL_LAND);
        }
        return;
    }
    if (t > roll + jump + 10) {
        EndAct(play, hero);
    }
}

// Mortal Draw: his sword sheathed, standing still and waiting, a glint on the hilt now and then; Ganondorf comes into
// reach (or swings at him): one instant draw, a devastating cut that no cape turns. Nobody comes: he draws again
void RunMortal(PlayState* play, Player* hero, s16 t) {
    Player* player = GET_PLAYER(play);
    s16 wait = (s16)Tune("hero.mortal_wait", 90.0f, 10, 2000);

    if (t == 0) {
        sH.struck = false;
        sH.lunge = 0; // (frames since he drew, 0 not yet)
        hero->itemAction = hero->heldItemAction = PLAYER_IA_NONE;
        HeroModelGroup(hero, PLAYER_MODELGROUP_DEFAULT); // (sheathed)
        Anim(play, hero, gPlayerAnim_link_normal_wait, true, -4.0f);
        Audio_PlayActorSound2(&hero->actor, NA_SE_IT_SWORD_PUTAWAY);
    }
    if (sH.lunge == 0) {
        bool near = hero->actor.xzDistToPlayer < GdfTune("hero.mortal_reach", 150.0f);
        bool swung = BossGanon_Player_MeleeAttacking() && (hero->actor.xzDistToPlayer < 240.0f);

        if ((t % 18) == 9) {
            // (the glint on the hilt: the tell)
            Vec3f hilt = AheadOf(hero, 38.0f, -12.0f);
            Sparkles(play, &hilt, 2, 255, 255, 240);
            Audio_PlayActorSound2(&hero->actor, NA_SE_IT_SWORD_CHARGE);
        }
        if (t > 6 && (near || swung) && !GanondorfAloft()) {
            Vec3f foe = player->actor.world.pos;
            s16 yaw = Math_Vec3f_Yaw(&foe, &hero->actor.world.pos);
            Vec3f to = { foe.x + Math_SinS(yaw) * 55.0f, hero->actor.world.pos.y, foe.z + Math_CosS(yaw) * 55.0f };
            Vec3f was = hero->actor.world.pos;
            Vec3f at = GanonChest(play);

            // the draw: in a blink up to him and through him
            was.y += 40.0f;
            Sparkles(play, &was, 8, 255, 255, 220);
            if (FloorAt(play, to, hero->actor.world.pos.y)) {
                hero->actor.world.pos.x = hero->actor.prevPos.x = to.x;
                hero->actor.world.pos.z = hero->actor.prevPos.z = to.z;
            }
            hero->actor.shape.rot.y = hero->actor.world.rot.y = hero->yaw = (s16)(yaw + 0x8000);
            hero->itemAction = hero->heldItemAction = PLAYER_IA_SWORD_MASTER;
            HeroModelGroup(hero, PLAYER_MODELGROUP_SWORD_AND_SHIELD);
            Anim(play, hero, gPlayerAnim_link_fighter_Lside_kiru, false, 0.0f);
            Audio_PlayActorSound2(&hero->actor, NA_SE_IT_SWORD_PICKOUT);
            Audio_PlayActorSound2(&hero->actor, NA_SE_IT_SWORD_SWING_HARD);
            Audio_PlayActorSound2(&hero->actor, NA_SE_VO_LI_SWORD_L);
            if (StrikeGanondorfEx(play, hero, "hero.mortal_damage", 24.0f, Tune("hero.mortal_pierces", 1.0f, 0, 1) != 0,
                                  20)) {
                BossGanon_Player_CsStagger((s16)Tune("hero.mortal_stagger", 40.0f, 0, 600));
                Audio_PlayActorSound2(&player->actor, NA_SE_IT_EXPLOSION_LIGHT);
                LightRing(play, at, 255, 255, 235, 30, 80, 14);
                LightRing(play, at, 255, 210, 90, 16, 50, 18);
                Sparkles(play, &at, 30, 255, 240, 170);
            }
            sH.lunge = 1;
            return;
        }
        if (t > wait) {
            // nobody came: drawn again, and on
            hero->itemAction = hero->heldItemAction = PLAYER_IA_SWORD_MASTER;
            HeroModelGroup(hero, PLAYER_MODELGROUP_SWORD_AND_SHIELD);
            Audio_PlayActorSound2(&hero->actor, NA_SE_IT_SWORD_PICKOUT);
            EndAct(play, hero);
        }
        return;
    }
    if (++sH.lunge > 16) {
        EndAct(play, hero);
    }
}

// Flurry Rush: Ganondorf swings at him up close; at the last moment he flips back (or hops aside) out of it, and the
// world slows round him (a blue tint, Ganondorf at a crawl) while he darts in for a string of quick slashes from side to
// side, the last bringing Ganondorf down. Untouchable all the while
void RunFlurry(PlayState* play, Player* hero, s16 t) {
    Player* player = GET_PLAYER(play);
    Vec3f foe = player->actor.world.pos;
    s16 dodge = (s16)Tune("hero.flurry_dodge", 8.0f, 2, 40);
    s16 gap = (s16)Tune("hero.flurry_gap", 4.0f, 2, 30);
    s16 count = (s16)Tune("hero.flurry_slashes", 6.0f, 1, 12);

    if (t == 0) {
        bool back = Rand_ZeroOne() < 0.6f;
        s16 away = (s16)(Math_Vec3f_Yaw(&foe, &hero->actor.world.pos) + (back ? 0 : ((Rand_ZeroOne() < 0.5f) ? 0x4000 : -0x4000)));

        sH.artYaw = away;
        sH.struck = false;
        Anim(play, hero, back ? gPlayerAnim_link_fighter_backturn_jump : gPlayerAnim_link_fighter_Lside_jump, false,
             -1.0f);
        Audio_PlayActorSound2(&hero->actor, NA_SE_PL_JUMP);
        Audio_PlayActorSound2(&hero->actor, NA_SE_VO_LI_AUTO_JUMP);
    }
    if (t < dodge) {
        Vec3f to = { hero->actor.world.pos.x + Math_SinS(sH.artYaw) * GdfTune("hero.flurry_dodge_speed", 10.0f),
                     hero->actor.world.pos.y,
                     hero->actor.world.pos.z + Math_CosS(sH.artYaw) * GdfTune("hero.flurry_dodge_speed", 10.0f) };
        if (FloorAt(play, to, hero->actor.world.pos.y)) {
            hero->actor.world.pos.x = to.x;
            hero->actor.world.pos.z = to.z;
        }
        return;
    }
    if (t == dodge) {
        // the perfect dodge: time slows
        Vec3f at = hero->actor.world.pos;

        at.y += 40.0f;
        sH.slowT = (s16)Tune("hero.flurry_slow", 50.0f, 1, 600);
        Audio_PlayActorSound2(&hero->actor, NA_SE_EV_TRIFORCE_FLASH);
        Audio_PlayActorSound2(&hero->actor, NA_SE_IT_SWORD_CHARGE);
        LightRing(play, at, 150, 200, 255, 24, 60, 14);
        Sparkles(play, &at, 16, 160, 210, 255);
        return;
    }
    {
        s16 i = (t - dodge - 1) / gap;
        s16 k = (t - dodge - 1) % gap;

        if (i >= count) {
            if (t - dodge - 1 >= count * gap + 8) {
                sH.slowT = 0;
                EndAct(play, hero);
            }
            return;
        }
        if (k != 0) {
            return;
        }
        // in at him, a slash, and round to the other side for the next
        {
            Vec3f was = hero->actor.world.pos;
            s16 a = (s16)(Math_Vec3f_Yaw(&foe, &hero->actor.world.pos) + ((i % 2) ? 0x2800 : -0x2800));
            f32 r = GdfTune("hero.flurry_radius", 60.0f);
            Vec3f to = { foe.x + Math_SinS(a) * r, was.y, foe.z + Math_CosS(a) * r };
            Vec3f at = GanonChest(play);

            was.y += 40.0f;
            Sparkles(play, &was, 4, 160, 210, 255); // (a flash where he was)
            if (FloorAt(play, to, hero->actor.world.pos.y)) {
                hero->actor.world.pos.x = hero->actor.prevPos.x = to.x;
                hero->actor.world.pos.z = hero->actor.prevPos.z = to.z;
            }
            hero->actor.shape.rot.y = hero->actor.world.rot.y = hero->yaw = Math_Vec3f_Yaw(&to, &foe);
            static const char* sSlashes[4] = { gPlayerAnim_link_fighter_Rside_kiru, gPlayerAnim_link_fighter_Lside_kiru,
                                               gPlayerAnim_link_fighter_normal_kiru, gPlayerAnim_link_fighter_pierce_kiru };
            Anim(play, hero, sSlashes[i % 4], false, -1.0f);
            Audio_PlayActorSound2(&hero->actor, NA_SE_IT_SWORD_SWING_HARD);
            if ((i % 2) == 0) {
                Audio_PlayActorSound2(&hero->actor, NA_SE_VO_LI_SWORD_N);
            }
            // (the rush's cuts: his cape, caught mid-swing, turns none)
            if (StrikeGanondorfEx(play, hero, "hero.flurry_damage", 3.0f, true, 2)) {
                Sparkles(play, &at, 4, 255, 255, 220);
                if (i == count - 1) {
                    Audio_PlayActorSound2(&player->actor, NA_SE_IT_EXPLOSION_LIGHT);
                    LightRing(play, at, 255, 240, 170, 20, 50, 14);
                    BringDown(play);
                    BossGanon_Player_CsStagger((s16)Tune("hero.flurry_stagger", 30.0f, 0, 600));
                }
            }
        }
    }
}

// The world slowed by his Flurry Rush: Ganondorf (Link and his model) updated only one frame in every few
void FlurrySlow(PlayState* play) {
    if (sH.slowT <= 0) {
        return;
    }
    sH.slowT--;
    s32 every = (s32)Tune("hero.flurry_slow_rate", 3.0f, 1, 10);
    if ((every > 1) && ((play->gameplayFrames % (u32)every) != 0)) {
        Player* player = GET_PLAYER(play);
        Actor* dorf = BossGanon_Player_Actor();

        player->actor.freezeTimer = MAX(player->actor.freezeTimer, 2);
        if (dorf != nullptr) {
            dorf->freezeTimer = MAX(dorf->freezeTimer, 2);
        }
    }
}

// ---- The duel: Master Sword against Ganondorf's sword or trident, as Link fences Dark Link ----
// Both swinging at once, facing each other, up close: the blades meet. Sparks and a ring of steel, both thrown back a
// step, neither hurt; then the Hero is straight back in with a counter. And now and then, Ganondorf's swing coming,
// he takes it on his Mirror Shield instead and answers the moment it's spent
void Duel(PlayState* play, Player* hero) {
    Player* player = GET_PLAYER(play);

    if (sH.clashCd > 0) {
        sH.clashCd--;
    }
    // the recoil: both pushed apart a little each frame
    if (sH.recoil > 0) {
        s16 away = Math_Vec3f_Yaw(&player->actor.world.pos, &hero->actor.world.pos);
        f32 push = GdfTune("duel.recoil_push", 6.0f);
        Vec3f h = { hero->actor.world.pos.x + Math_SinS(away) * push, hero->actor.world.pos.y,
                    hero->actor.world.pos.z + Math_CosS(away) * push };
        Vec3f g = { player->actor.world.pos.x - Math_SinS(away) * push, player->actor.world.pos.y,
                    player->actor.world.pos.z - Math_CosS(away) * push };

        sH.recoil--;
        if (FloorAt(play, h, hero->actor.world.pos.y)) {
            hero->actor.world.pos.x = h.x;
            hero->actor.world.pos.z = h.z;
        }
        if (!GanondorfAloft() && FloorAt(play, g, player->actor.world.pos.y)) {
            player->actor.world.pos.x = g.x;
            player->actor.world.pos.z = g.z;
        }
    }
    if (!Tune("duel.on", 1.0f, 0, 1) || (sH.clashCd > 0) || (sH.act != HA_NONE) || (sH.fallenT > 0)) {
        return;
    }
    // both blades out and swinging, face to face, in reach of each other
    if (!BossGanon_Player_BladeSwinging() || (hero->meleeWeaponState == 0) || GanondorfAloft()) {
        return;
    }
    f32 d = hero->actor.xzDistToPlayer;
    s16 heroFace = (s16)(hero->actor.yawTowardsPlayer - hero->actor.shape.rot.y);
    s16 foeFace = (s16)(Math_Vec3f_Yaw(&player->actor.world.pos, &hero->actor.world.pos) - player->actor.shape.rot.y);

    if ((d > GdfTune("duel.clash_range", 170.0f)) || (ABS(heroFace) > 0x3000) || (ABS(foeFace) > 0x3000)) {
        return;
    }
    {
        Vec3f mid = { (hero->actor.world.pos.x + player->actor.world.pos.x) * 0.5f,
                      hero->actor.world.pos.y + GdfTune("duel.clash_height", 55.0f),
                      (hero->actor.world.pos.z + player->actor.world.pos.z) * 0.5f };

        BossGanon_Player_Clash(play);
        hero->meleeWeaponState = 0;
        hero->invincibilityTimer = -12;  // (neither hurt by the exchange; no flashing)
        player->invincibilityTimer = -12;
        EffectSsHitMark_SpawnFixedScale(play, 3, &mid); // (the metal sparks)
        EffectSsHitMark_SpawnFixedScale(play, 0, &mid);
        Audio_PlayActorSound2(&hero->actor, NA_SE_IT_SWORD_STRIKE_HARD);
        Audio_PlayActorSound2(&player->actor, NA_SE_IT_SHIELD_REFLECT_SW);
        Sparkles(play, &mid, 8, 255, 255, 230);
        LightRing(play, mid, 255, 245, 200, 8, 24, 8);
        Anim(play, hero, gPlayerAnim_link_anchor_defense_long_hitL, false, -2.0f);
        sH.recoil = (s16)Tune("duel.recoil_frames", 6.0f, 0, 60);
        sH.clashCd = (s16)Tune("duel.clash_wait", 20.0f, 0, 600);
        // (and straight back in: his counter)
        if (Rand_ZeroOne() < GdfTune("duel.counter_chance", 0.7f)) {
            sH.melee = 1;
            sH.meleeT = 0;
            sH.nextSwing = (s16)(sH.recoil + 2);
            sH.combo = (s16)(2 + (s32)Rand_ZeroFloat(1.99f));
        }
    }
}

// Ganondorf's swing coming at him: now and then the Hero raises his Mirror Shield to it (the Flurry Rush aside)
void DuelGuard(Player* hero) {
    if (!Tune("duel.on", 1.0f, 0, 1) || (sH.act != HA_NONE) || (hero->meleeWeaponState != 0) || GanondorfAloft() ||
        (hero->actor.xzDistToPlayer > GdfTune("duel.guard_range", 200.0f)) ||
        (Rand_ZeroOne() >= GdfTune("duel.guard_chance", 0.4f))) {
        return;
    }
    sH.guardT = (s16)Tune("duel.guard_frames", 16.0f, 1, 120);
}

// After his flight has tumbled Ganondorf out of the air: he stands before him, shaking his head slowly and wagging a
// raised hand at him. "Ah ah ah. No more of that."
void RunTaunt(PlayState* play, Player* hero, s16 t) {
    Player* player = GET_PLAYER(play);
    s16 move = 10;

    if (t == 0) {
        s16 front = player->actor.shape.rot.y;
        f32 r = GdfTune("hero.taunt_distance", 130.0f);
        Vec3f want = { player->actor.world.pos.x + Math_SinS(front) * r, hero->actor.world.pos.y,
                       player->actor.world.pos.z + Math_CosS(front) * r };

        sH.from = hero->actor.world.pos;
        sH.to = FloorAt(play, want, hero->actor.world.pos.y) ? want : hero->actor.world.pos;
        hero->itemAction = hero->heldItemAction = PLAYER_IA_NONE;
        HeroModelGroup(hero, PLAYER_MODELGROUP_DEFAULT); // (the sword away: he doesn't need it for this)
        Audio_PlayActorSound2(&hero->actor, NA_SE_IT_SWORD_PUTAWAY);
    }
    if (t <= move) {
        f32 u = (f32)t / move;

        hero->actor.world.pos.x = sH.from.x + (sH.to.x - sH.from.x) * u;
        hero->actor.world.pos.z = sH.from.z + (sH.to.z - sH.from.z) * u;
        if ((t % 2) == 0) {
            Vec3f at = hero->actor.world.pos;
            Sparkles(play, &at, 1, 255, 240, 170);
        }
        if (t == move) {
            Anim(play, hero, gPlayerAnim_link_demo_look_hand_wait, true, -8.0f);
        }
    }
    hero->actor.shape.rot.y = hero->actor.world.rot.y = hero->yaw = hero->actor.yawTowardsPlayer;
    if (t > move + (s16)Tune("hero.taunt_frames", 50.0f, 1, 600)) {
        Audio_PlayActorSound2(&hero->actor, NA_SE_IT_SWORD_PICKOUT);
        EndAct(play, hero);
    }
}

// The taunt's head shake and hand wag, over the pose (after the game has set his joints for the frame)
void TauntPose(Player* hero) {
    if ((sH.act != HA_TAUNT) || (sH.t <= 12)) {
        return;
    }
    s32 t = sH.t;
    Vec3s* joints = hero->skelAnime.jointTable;
    s16 shake = (s16)(Math_SinS((s16)(t * (s32)Tune("hero.taunt_head_speed", 1400.0f, 0, 0x8000))) *
                      GdfTune("hero.taunt_head_amount", 5000.0f));
    s16 wag = (s16)(Math_SinS((s16)(t * (s32)Tune("hero.taunt_wag_speed", 5000.0f, 0, 0x8000))) *
                    GdfTune("hero.taunt_wag_amount", 4000.0f));
    s32 headAxis = (s32)Tune("hero.taunt_head_axis", 0.0f, 0, 2);
    s32 wagAxis = (s32)Tune("hero.taunt_wag_axis", 2.0f, 0, 2);
    s32 wagLimb = (s32)Tune("hero.taunt_wag_limb", (f32)PLAYER_LIMB_L_HAND, 1, PLAYER_LIMB_MAX - 1);
    s16* head = (headAxis == 0) ? &joints[PLAYER_LIMB_HEAD].x
                : (headAxis == 1) ? &joints[PLAYER_LIMB_HEAD].y
                                  : &joints[PLAYER_LIMB_HEAD].z;
    s16* hand = (wagAxis == 0) ? &joints[wagLimb].x : (wagAxis == 1) ? &joints[wagLimb].y : &joints[wagLimb].z;

    *head += shake;
    *hand += wag;
}

// ---- Ganondorf's Tower: the floor given way under him ----
// The tower's middle pillar: the square of floor left standing in the middle of the room (its collision: 240 across at
// the floor's height, round the room's middle, from the floor below up), "tower.pillar_center" and "tower.pillar_half"
// Fallen through to the floor below: across to the nearest face of the middle pillar, up it hand over hand, and over
// its edge onto its top
void RunClimb(PlayState* play, Player* hero, s16 t) {
    Vec3f* pos = &hero->actor.world.pos;
    f32 half = GdfTune("tower.pillar_half", 120.0f);
    f32 cx = GdfTuneAt("tower.pillar_center", 0, 0.0f);
    f32 cz = GdfTuneAt("tower.pillar_center", 1, 0.0f);

    if (t == 0) {
        // (its face nearest him, and where on it: off its corners)
        f32 dx = pos->x - cx, dz = pos->z - cz;
        f32 out = half + GdfTune("tower.climb_off", 22.0f);
        f32 edge = half - 30.0f;

        if (fabsf(dx) > fabsf(dz)) {
            sH.to = { cx + ((dx > 0.0f) ? out : -out), pos->y, cz + CLAMP(dz, -edge, edge) };
            sH.artYaw = (dx > 0.0f) ? (s16)-0x4000 : (s16)0x4000; // (facing the face: toward -x or +x)
        } else {
            sH.to = { cx + CLAMP(dx, -edge, edge), pos->y, cz + ((dz > 0.0f) ? out : -out) };
            sH.artYaw = (dz > 0.0f) ? (s16)0x8000 : (s16)0;
        }
        sH.lunge = 0; // 0 to the pillar, 1 up it, 2 over the top
        Anim(play, hero, gPlayerAnim_link_normal_run, true, -4.0f);
    }
    hero->actor.velocity.y = 0.0f;
    switch (sH.lunge) {
        case 0: { // across to its foot
            f32 d = Math_Vec3f_DistXZ(pos, &sH.to);
            s16 yaw = Math_Vec3f_Yaw(pos, &sH.to);
            f32 step = MIN(GdfTune("tower.climb_run", 9.0f), d);

            pos->x += Math_SinS(yaw) * step;
            pos->z += Math_CosS(yaw) * step;
            hero->actor.shape.rot.y = hero->actor.world.rot.y = hero->yaw = (d > 1.0f) ? yaw : sH.artYaw;
            if ((d < 2.0f) || (t > 200)) {
                sH.lunge = 1;
                Anim(play, hero, gPlayerAnim_link_normal_Fclimb_startA, false, -4.0f);
                Audio_PlayActorSound2(&hero->actor, NA_SE_PL_CLIMB_CLIFF);
            }
            break;
        }
        case 1: // up its face, hand over hand
            hero->actor.shape.rot.y = hero->actor.world.rot.y = hero->yaw = sH.artYaw;
            pos->y += GdfTune("tower.climb_speed", 5.0f);
            if ((t % 12) == 0) {
                Anim(play, hero, ((t / 12) % 2) ? gPlayerAnim_link_normal_Fclimb_upL : gPlayerAnim_link_normal_Fclimb_upR,
                     false, -3.0f);
                Audio_PlayActorSound2(&hero->actor, NA_SE_PL_CLIMB_CLIFF);
            }
            if (pos->y >= sH.topY - 45.0f) {
                sH.lunge = 2;
                sH.from = *pos;
                sH.beamRoll = 0.0f;
                Anim(play, hero, gPlayerAnim_link_normal_jump_climb_up, false, -2.0f);
            }
            break;
        default: { // over its edge, onto its top (well inside it: there's floor there)
            f32 u = MIN(sH.beamRoll / 12.0f, 1.0f);
            f32 in = GdfTune("tower.climb_over", 55.0f) + GdfTune("tower.climb_off", 22.0f);
            Vec3f land = { sH.from.x + Math_SinS(sH.artYaw) * in, sH.topY, sH.from.z + Math_CosS(sH.artYaw) * in };

            land.x = CLAMP(land.x, cx - half + 20.0f, cx + half - 20.0f);
            land.z = CLAMP(land.z, cz - half + 20.0f, cz + half - 20.0f);
            sH.beamRoll += 1.0f;
            pos->x = sH.from.x + (land.x - sH.from.x) * u;
            pos->z = sH.from.z + (land.z - sH.from.z) * u;
            pos->y = sH.from.y + (land.y - sH.from.y) * u;
            if (sH.beamRoll > 16.0f) {
                // (set down on its top: only if there's floor right there, at the tower's floor height)
                Vec3f probe = *pos;
                CollisionPoly* poly;
                s32 bgId;
                f32 floorY;

                probe.y = sH.topY + 40.0f;
                floorY = BgCheck_EntityRaycastFloor3(&play->colCtx, &poly, &bgId, &probe);
                if ((floorY > BGCHECK_Y_MIN + 1.0f) && (fabsf(floorY - sH.topY) < 60.0f)) {
                    pos->y = floorY;
                } else {
                    pos->y = sH.topY;
                }
                hero->actor.floorHeight = pos->y;
                hero->actor.bgCheckFlags |= BGCHECKFLAG_GROUND;
                sH.climbCd = 40;
                EndAct(play, hero);
            }
            break;
        }
    }
    hero->actor.prevPos = *pos;
}

// His ground pound: the Hero, near it on his feet, blown back off them (further than a plain hurt) and down
void PoundBlow(PlayState* play, Player* hero) {
    static u32 sSeen = 0;

    if ((gGdfPoundFrame == sSeen) || ((u32)(play->gameplayFrames - gGdfPoundFrame) > 1)) {
        return;
    }
    sSeen = gGdfPoundFrame;
    if ((Math_Vec3f_DistXZ(&hero->actor.world.pos, &gGdfPoundPos) > GdfTune("tower.pound_blast", 280.0f)) ||
        (fabsf(hero->actor.world.pos.y - gGdfPoundPos.y) > 80.0f) || (sH.lightAura > 0) || (sH.fallenT > 0) ||
        (sH.act == HA_FLURRY) || (sH.act == HA_HELM) || (sH.act == HA_BACKSLICE) || (sH.act == HA_FLY)) {
        return;
    }
    if (sH.act != HA_NONE) {
        EndAct(play, hero);
    }
    hero->knockbackType = PLAYER_KNOCKBACK_LARGE;
    hero->knockbackRot = Math_Vec3f_Yaw(&gGdfPoundPos, &hero->actor.world.pos);
    hero->knockbackSpeed = GdfTune("tower.pound_knock_speed", 20.0f);
    hero->knockbackYVelocity = GdfTune("tower.pound_knock_up", 14.0f);
    hero->knockbackDamage = (u8)Tune("tower.pound_damage", 4.0f, 0, 255);
}

void RunAct(PlayState* play, Player* hero, Input* input) {
    Player* player = GET_PLAYER(play);
    s16 t = sH.t++;

    hero->stateFlags3 |= PLAYER_STATE3_PAUSE_ACTION_FUNC;
    hero->linearVelocity = 0.0f;
    input->cur.button = input->press.button = input->rel.button = 0;
    input->cur.stick_x = input->cur.stick_y = input->rel.stick_x = input->rel.stick_y = 0;
    FaceFoe(hero);
    LinkAnimation_Update(play, &hero->skelAnime);

    switch (sH.act) {
        case HA_BOW:
            if (t == 0) {
                static const s16 kinds[] = { ARROW_FIRE, ARROW_ICE, ARROW_LIGHT };
                // (at Ganondorf in the air only the Light Arrow will do)
                sH.arrow = (Classic() && (PlayAsGanondorf_IsLevitating() || (sH.shockT > 0))) ? ARROW_LIGHT
                                                                        : kinds[(s32)Rand_ZeroFloat(2.99f)];
                hero->itemAction = hero->heldItemAction = PLAYER_IA_BOW_LIGHT;
                HeroModelGroup(hero, PLAYER_MODELGROUP_BOW_SLINGSHOT);
                Anim(play, hero, gPlayerAnim_link_bow_bow_ready, false);
                Audio_PlayActorSound2(&hero->actor, NA_SE_IT_BOW_DRAW);
            } else if (t == 18) {
                ShootArrow(play, hero);
                Audio_PlayActorSound2(&hero->actor, NA_SE_IT_MAGIC_ARROW_SHOT);
                Anim(play, hero, gPlayerAnim_link_bow_bow_shoot_next, false, -2.0f);
            } else if (t == 32) {
                Anim(play, hero, gPlayerAnim_link_bow_bow_shoot_end, false);
            } else if (t >= 46) {
                EndAct(play, hero);
            }
            break;

        case HA_BOMB:
            if (t == 0) {
                hero->itemAction = hero->heldItemAction = PLAYER_IA_BOMB;
                HeroModelGroup(hero, PLAYER_MODELGROUP_EXPLOSIVES);
                Anim(play, hero, gPlayerAnim_link_normal_light_bom, false);
            } else if (t == 8) {
                Vec3f at = AheadOf(hero, 75.0f, 6.0f);
                EnBom* bomb = (EnBom*)Actor_Spawn(&play->actorCtx, play, ACTOR_EN_BOM, at.x, at.y, at.z, 0,
                                                  hero->actor.shape.rot.y, 0, BOMB_BODY);
                if (bomb != nullptr) {
                    bomb->timer = (s16)Tune("hero.bomb_fuse", 45.0f, 8, 70);
                    sH.bomb = &bomb->actor;
                }
            }
            if ((sH.bomb != nullptr) && (!ActorStillThere(play, sH.bomb, ACTORCAT_EXPLOSIVE, ACTOR_EN_BOM) ||
                                         (player->heldActor == sH.bomb))) {
                sH.bomb = nullptr; // (gone, or Ganondorf took it from him)
            }
            if ((sH.bomb != nullptr) && (t < 24)) {
                // Held up over his head
                sH.bomb->world.pos = AheadOf(hero, 75.0f, 6.0f);
                sH.bomb->velocity.y = 0.0f;
                sH.bomb->speedXZ = 0.0f;
            }
            if (t == 20) {
                Anim(play, hero, gPlayerAnim_link_normal_throw_free, false);
            } else if (t == 24) {
                if (sH.bomb != nullptr) {
                    sH.bomb->world.rot.y = hero->actor.shape.rot.y;
                    sH.bomb->speedXZ = CLAMP(hero->actor.xzDistToPlayer / 20.0f, 5.0f, 16.0f);
                    sH.bomb->velocity.y = 6.0f;
                    sH.bomb = nullptr;
                }
                Audio_PlayActorSound2(&hero->actor, NA_SE_VO_LI_SWORD_N);
                Audio_PlayActorSound2(&hero->actor, NA_SE_PL_THROW);
            } else if (t >= 40) {
                EndAct(play, hero);
            }
            break;

        case HA_DIN:
            if (t == 0) {
                hero->itemAction = hero->heldItemAction = PLAYER_IA_NONE;
                HeroModelGroup(hero, PLAYER_MODELGROUP_DEFAULT);
                Anim(play, hero, gPlayerAnim_link_magic_honoo1, false);
                Audio_PlayActorSound2(&hero->actor, NA_SE_VO_LI_SWORD_L);
            } else if (t == 12) {
                MagicFire* fire = (MagicFire*)Actor_SpawnAsChild(&play->actorCtx, &hero->actor, play,
                                                                 ACTOR_MAGIC_FIRE, hero->actor.world.pos.x,
                                                                 hero->actor.world.pos.y, hero->actor.world.pos.z, 0,
                                                                 0, 0, 0);
                if (fire != nullptr) {
                    fire->collider.base.atFlags = AT_ON | AT_TYPE_ENEMY;
                    fire->collider.info.toucher.effect = HIT_SPECIAL_EFFECT_FIRE;
                    sH.din = &fire->actor;
                }
                Anim(play, hero, gPlayerAnim_link_magic_honoo2, true);
            } else if (t == 54) {
                Anim(play, hero, gPlayerAnim_link_magic_honoo3, false);
            } else if (t >= 72) {
                sH.dinCd = (s16)Tune("hero.din_wait", 900.0f, 30, 5000);
                EndAct(play, hero);
            }
            break;

        case HA_NAYRU:
            if (t == 0) {
                hero->itemAction = hero->heldItemAction = PLAYER_IA_NONE;
                HeroModelGroup(hero, PLAYER_MODELGROUP_DEFAULT);
                Anim(play, hero, gPlayerAnim_link_magic_tamashii1, false);
            } else if (t == 14) {
                sH.nayru = (s16)Tune("hero.nayru_frames", 600.0f, 20, 30000);
                sH.nayruUsed = true;
                Audio_PlayActorSound2(&hero->actor, NA_SE_PL_MAGIC_SOUL_FLASH);
                Anim(play, hero, gPlayerAnim_link_magic_tamashii2, true);
            } else if (t == 40) {
                Anim(play, hero, gPlayerAnim_link_magic_tamashii3, false);
            } else if (t >= 56) {
                EndAct(play, hero);
            }
            break;

        case HA_RUSH:
            RunRush(play, hero, t);
            break;

        case HA_BEAM:
            RunBeam(play, hero, t);
            break;

        case HA_ASTRA:
            RunAstra(play, hero, t);
            break;
        case HA_FLY:
            RunFly(play, hero, t);
            break;
        case HA_CHUS:
            RunChus(play, hero, t);
            break;
        case HA_HAMMER:
            RunHammer(play, hero, t);
            break;
        case HA_HELM:
            RunHelm(play, hero, t);
            break;
        case HA_BACKSLICE:
            RunBackSlice(play, hero, t);
            break;
        case HA_MORTAL:
            RunMortal(play, hero, t);
            break;
        case HA_FLURRY:
            RunFlurry(play, hero, t);
            break;
        case HA_TAUNT:
            RunTaunt(play, hero, t);
            break;
        case HA_CLIMB:
            RunClimb(play, hero, t);
            break;
        case HA_AETHER:
            RunAether(play, hero, t);
            break;
        case HA_BIND:
            RunBind(play, hero, t);
            break;
        case HA_HOOK:
            RunHook(play, hero, t);
            break;

        case HA_DRINK:
            if (t == 0) {
                hero->itemAction = hero->heldItemAction = PLAYER_IA_BOTTLE_POTION_RED;
                HeroModelGroup(hero, PLAYER_MODELGROUP_BOTTLE);
                Anim(play, hero, gPlayerAnim_link_bottle_drink_demo_start, false);
            } else if (t == 18) {
                Anim(play, hero, gPlayerAnim_link_bottle_drink_demo_wait, true);
                Audio_PlayActorSound2(&hero->actor, NA_SE_VO_LI_DRINK);
            } else if (t == 50) {
                s32 heal = (sH.maxHealth * Tune("hero.potion_heal_percent", 50.0f, 0, 100)) / 100;
                Vec3f at = hero->actor.world.pos;

                hero->actor.colChkInfo.health = (u8)MIN(sH.maxHealth, hero->actor.colChkInfo.health + heal);
                sH.potions--;
                Audio_PlayActorSound2(&hero->actor, NA_SE_SY_HP_RECOVER);
                Sparkles(play, &at, 10, 255, 60, 60);
                Anim(play, hero, gPlayerAnim_link_bottle_drink_demo_end, false);
            } else if (t >= 70) {
                EndAct(play, hero);
            }
            break;
    }
}

// The stick, from a way in the world to his controller's (camera-relative, as Dark Link's)
void SetStick(PlayState* play, Input* input, s16 worldYaw, f32 tilt) {
    s16 rel = Play_GetCamera(play, 0)->camDir.y - worldYaw;

    input->cur.stick_x = (s8)(tilt * Math_SinS(rel));
    input->cur.stick_y = (s8)(tilt * Math_CosS(rel));
    PadUtils_UpdateRelXY(input);
    if (CVarGetInteger(CVAR_ENHANCEMENT("MirroredWorld"), 0)) {
        input->rel.stick_x = (s8)-input->rel.stick_x;
    }
}

// The stick that way, unless that way is over the edge (then he holds where he is)
void SafeStick(PlayState* play, Input* input, Player* hero, s16 worldYaw, f32 tilt) {
    Vec3f ahead = hero->actor.world.pos;
    f32 look = GdfTune("hero.edge_look", 90.0f);

    ahead.x += Math_SinS(worldYaw) * look;
    ahead.z += Math_CosS(worldYaw) * look;
    if (FloorAt(play, ahead, hero->actor.world.pos.y)) {
        SetStick(play, input, worldYaw, tilt);
    } else {
        input->cur.stick_x = input->cur.stick_y = 0;
        PadUtils_UpdateRelXY(input);
    }
}

// Spin attacks and jump attacks, on top of Dark Link's fencing
void SwordArts(PlayState* play, Player* hero, Input* input, bool ready) {
    if (sH.spin > 0) {
        s16 hold = (s16)Tune("hero.spin_hold", 34.0f, 12, 120);

        sH.spin++;
        input->cur.stick_x = input->cur.stick_y = 0;
        PadUtils_UpdateRelXY(input);
        // (charged for the Big Magic: let go as it comes in)
        bool keep = sH.spinForBall ? ((sH.bigDist > GdfTune("hero.spin_release_range", 170.0f)) && (sH.spin < 80))
                                   : (sH.spin < hold);
        if (keep) {
            input->cur.button = BTN_B | BTN_Z;
            input->press.button = 0;
            input->rel.button = 0;
            input->prev.button = BTN_B | BTN_Z;
        } else {
            input->cur.button = BTN_Z;
            input->press.button = 0;
            input->rel.button = BTN_B; // let go: the spin
            input->prev.button = BTN_Z;
            sH.spin = 0;
            if (sH.spinForBall) {
                sH.spinForBall = false;
                sH.spinReflectT = 14;
                sH.spinGood = Rand_ZeroOne() < GdfTune("hero.tennis_skill", 0.8f);
                Audio_PlayActorSound2(&hero->actor, NA_SE_VO_LI_SWORD_L);
            }
        }
        return;
    }
    if (!ready) {
        return;
    }
    f32 d = hero->actor.xzDistToPlayer;

    if ((d < 105.0f) && (Rand_ZeroOne() < GdfTune("hero.spin_chance", 0.006f))) {
        sH.spin = 1;
        input->cur.button = BTN_B | BTN_Z;
        input->press.button = BTN_B;
        input->prev.button = BTN_Z;
        return;
    }
    if ((sH.jumpCd == 0) && (d > 130.0f) && (d < 250.0f) && (Rand_ZeroOne() < GdfTune("hero.jump_chance", 0.012f))) {
        sH.jumpCd = (s16)Tune("hero.jump_wait", 150.0f, 10, 3000);
        hero->actor.world.rot.y = hero->actor.shape.rot.y = hero->actor.yawTowardsPlayer;
        input->cur.button = BTN_A | BTN_Z;
        input->press.button = BTN_A;
        input->prev.button = BTN_Z;
        SafeStick(play, input, hero, hero->actor.yawTowardsPlayer, 127.0f);
        Audio_PlayActorSound2(&hero->actor, NA_SE_VO_LI_SWORD_L);
    }
}

// Ganondorf's magic: his light balls sent back with a slash (and back again, if Ganondorf's cape is up, R, as they
// reach him), his Big Magic with a spin attack. True when it took his controller this frame.
// The Legendary Hero's Mirror Shield: now and then, instead of a slash (or a spin for the Big Magic), he plants his feet,
// raises the Mirror Shield to Ganondorf's light and it flies back off its face, faster, in a flash of gold
bool MirrorShield(PlayState* play, Player* hero, Input* input, Actor* ball, s32 big, f32 d) {
    if (!sLightHero || !Tune("hero.mirror", 1.0f, 0, 1)) {
        return false;
    }
    if (sH.mirrorAsked != ball) {
        sH.mirrorAsked = ball;
        sH.mirrorBall = (Rand_ZeroOne() < GdfTune(big ? "hero.mirror_big_chance" : "hero.mirror_chance", big ? 0.35f : 0.45f))
                            ? ball
                            : nullptr;
    }
    if ((sH.mirrorBall != ball) || (sH.spin > 0) || (sH.swingBall == ball)) {
        return false;
    }
    // shield up, square to it
    s16 toBall = Math_Vec3f_Yaw(&hero->actor.world.pos, &ball->world.pos);
    hero->actor.shape.rot.y = hero->actor.world.rot.y = hero->yaw = toBall;
    input->cur.button = BTN_Z | BTN_R;
    input->press.button = (sH.mirrorUp ? 0 : BTN_R);
    input->cur.stick_x = input->cur.stick_y = 0;
    PadUtils_UpdateRelXY(input);
    sH.mirrorUp = true;
    if (d < MAX(GdfTune(big ? "hero.mirror_big_range" : "hero.mirror_range", big ? 140.0f : 105.0f), ball->speedXZ * 2.5f)) {
        Vec3f at = hero->actor.world.pos;

        at.x += Math_SinS(toBall) * 30.0f;
        at.z += Math_CosS(toBall) * 30.0f;
        at.y += 45.0f;
        BossGanon_HeroReturnBall(play, ball);
        if (!big) {
            ball->speedXZ = MIN(ball->speedXZ * GdfTune("hero.mirror_speed", 1.3f), 48.0f);
        }
        SoundSource_PlaySfxAtFixedWorldPos(play, &at, 30, NA_SE_IT_SHIELD_REFLECT_MG);
        EffectSsHitMark_SpawnFixedScale(play, 3, &at);
        for (s32 i = 0; i < 10; i++) {
            SparkleAt(play, &at, 255, 220, 120, 1400);
        }
        LightRing(play, at, 255, 230, 150, 18, 30, 10);
        sH.mirrorBall = nullptr;
        sH.mirrorUp = false;
        return false;
    }
    return true;
}

bool Tennis(PlayState* play, Player* hero, Input* input, u8 attacking) {
    s32 big = false;
    Actor* ball;
    f32 d;

    if (!Tune("hero.tennis", 1.0f, 0, 1)) {
        return false;
    }
    // His released spin: every Big Magic close enough goes back
    if (sH.spinReflectT > 0) {
        sH.spinReflectT--;
        for (s32 i = 0; (i < 5) && sH.spinGood; i++) {
            s32 isBig = false;
            Actor* b = BossGanon_HeroIncomingBall(play, &hero->actor, GdfTune("hero.spin_reflect_range", 230.0f), &isBig);

            if ((b == nullptr) || !isBig) {
                break;
            }
            BossGanon_HeroReturnBall(play, b);
        }
    }
    ball = (sH.act == HA_NONE) ? BossGanon_HeroIncomingBall(play, &hero->actor, 900.0f, &big) : nullptr;
    d = (ball != nullptr) ? Math_Vec3f_DistXYZ(&hero->actor.world.pos, &ball->world.pos) : 9999.0f;
    sH.bigDist = ((ball != nullptr) && big) ? d : 9999.0f;
    if ((ball == nullptr) || !attacking || (hero->knockbackType != 0) || (sH.fallenT > 0)) {
        return false;
    }
    if (MirrorShield(play, hero, input, ball, big, d)) {
        return true;
    }
    if (big) {
        // A spin attack, charged as it comes
        if ((sH.spin == 0) && (d < GdfTune("hero.spin_charge_range", 520.0f)) &&
            (hero->actor.bgCheckFlags & BGCHECKFLAG_GROUND) && (hero->meleeWeaponState == 0)) {
            sH.spin = 1;
            sH.spinForBall = true;
            input->cur.button = BTN_B | BTN_Z;
            input->press.button = BTN_B;
            input->prev.button = BTN_Z;
            return true;
        }
        return false;
    }
    // A light ball: a slash to meet it, and back it goes
    f32 speed = MAX(ball->speedXZ, 10.0f);
    // (how far off it is along the floor, and how high above him: from up there it comes down steeply, and too close
    // under Ganondorf it would pass over his head)
    f32 hd = Math_Vec3f_DistXZ(&hero->actor.world.pos, &ball->world.pos);
    f32 dy = ball->world.pos.y - (hero->actor.world.pos.y + 40.0f);

    if ((sH.swingBall != ball) && (hero->actor.xzDistToPlayer < GdfTune("hero.rally_distance", 380.0f)) &&
        (hd > GdfTune("hero.swing_range", 170.0f)) && (hero->actor.bgCheckFlags & BGCHECKFLAG_GROUND)) {
        // Too close for a rally: he backs away from Ganondorf, facing him, ready, so the ball comes in at a slant he
        // can meet
        hero->actor.shape.rot.y = hero->actor.world.rot.y = hero->yaw = hero->actor.yawTowardsPlayer;
        SafeStick(play, input, hero, (s16)(hero->actor.yawTowardsPlayer + 0x8000), 127.0f);
        input->cur.button = BTN_Z;
        input->press.button = 0;
        return true;
    }
    if ((sH.swingBall != ball) && (hd < MAX(GdfTune("hero.swing_range", 170.0f), speed * 7.0f)) &&
        (dy < GdfTune("hero.swing_height", 160.0f))) {
        sH.swingBall = ball;
        sH.swingGood = Rand_ZeroOne() < GdfTune("hero.tennis_skill", 0.8f);
        sH.spin = 0;
        hero->actor.shape.rot.y = hero->actor.world.rot.y = hero->yaw =
            Math_Vec3f_Yaw(&hero->actor.world.pos, &ball->world.pos);
        input->cur.button = BTN_B;
        input->press.button = BTN_B;
        input->prev.button = 0;
        input->cur.stick_x = input->cur.stick_y = 0;
        PadUtils_UpdateRelXY(input);
        return true;
    }
    if ((sH.swingBall == ball) && sH.swingGood && (hd < MAX(110.0f, speed * 2.5f)) &&
        (fabsf(dy) < GdfTune("hero.swing_height", 160.0f))) {
        BossGanon_HeroReturnBall(play, ball);
        sH.swingBall = nullptr; // (ready for it when it comes back)
        return false;
    }
    // (swinging at it: no bow or bombs until it's dealt with)
    return sH.swingBall == ball;
}

// Ganondorf aloft: away from the middle, out along the edge of the floor, where his bow and his sword's returns do the
// work. (He comes in for the kill when Ganondorf is struck down, and duels him whenever he stands on the floor.)
void KeepToEdge(PlayState* play, Player* hero, Input* input) {
    f32 d = hero->actor.xzDistToPlayer;
    f32 keep = GdfTune("hero.keep_away", 380.0f);
    s16 away = (s16)(hero->actor.yawTowardsPlayer + 0x8000);

    input->cur.button &= (u16) ~(BTN_A | BTN_B);
    input->press.button &= (u16) ~(BTN_A | BTN_B);
    if (sH.spin > 0) {
        return;
    }
    if (d < keep) {
        SafeStick(play, input, hero, away, 127.0f); // back out
    } else {
        // Drifting round the edge, facing him
        if (--sH.strafe <= -90) {
            sH.strafe = 90;
        }
        if (d > keep + 160.0f) {
            input->cur.stick_x = input->cur.stick_y = 0;
            PadUtils_UpdateRelXY(input);
        } else {
            SafeStick(play, input, hero, (s16)(hero->actor.yawTowardsPlayer + ((sH.strafe > 0) ? 0x4000 : -0x4000)), 45.0f);
        }
        input->cur.button |= BTN_Z;
    }
}

// His Light Arrows reaching Ganondorf aloft (whom nothing touches then): struck down
// Where his arrow will be this frame, from where it is: does it reach Ganondorf's body (a column from his feet to his
// head)? (Arrows fly faster than his body is wide, so where it is now isn't enough)
bool ArrowReaches(Actor* a, Player* player) {
    Vec3f from = a->world.pos;
    Vec3f step = a->velocity;
    f32 len2;
    f32 t = 0.0f;
    f32 dx;
    f32 dz;
    f32 y;
    f32 r = GdfTune("hero.arrow_body_radius", 45.0f);

    if ((SQ(step.x) + SQ(step.y) + SQ(step.z)) < 1.0f) {
        f32 cp = Math_CosS(a->world.rot.x);

        step.x = Math_SinS(a->world.rot.y) * cp * a->speedXZ;
        step.y = -Math_SinS(a->world.rot.x) * a->speedXZ;
        step.z = Math_CosS(a->world.rot.y) * cp * a->speedXZ;
    }
    len2 = SQ(step.x) + SQ(step.z);
    if (len2 > 0.0001f) {
        t = ((player->actor.world.pos.x - from.x) * step.x + (player->actor.world.pos.z - from.z) * step.z) / len2;
        t = CLAMP(t, 0.0f, 1.0f);
    }
    dx = from.x + step.x * t - player->actor.world.pos.x;
    dz = from.z + step.z * t - player->actor.world.pos.z;
    y = from.y + step.y * t - player->actor.world.pos.y;
    return (SQ(dx) + SQ(dz) < SQ(r)) && (y > -10.0f) && (y < GdfTune("hero.arrow_body_height", 130.0f));
}

// His arrows at Ganondorf. The cape held up (R) stops every one of them; a Light Arrow stuns him (the classic rules);
// any other arrow, unless he's stunned already, glances off him harmlessly
void LightArrowsReach(PlayState* play) {
    Player* player = GET_PLAYER(play);
    Vec3f chest = player->actor.world.pos;

    chest.y += 60.0f;
    for (Actor*& a : sH.arrows) {
        if ((a == nullptr) || !ActorStillThere(play, a, ACTORCAT_ITEMACTION, ACTOR_EN_ARROW)) {
            a = nullptr;
            continue;
        }
        if (!ArrowReaches(a, player) && (Math_Vec3f_DistXYZ(&a->world.pos, &chest) >= 70.0f)) {
            continue;
        }
        if (PlayAsGanondorf_IsCapeShielding() && (Tune("hero.cape_blocks_arrows", 1.0f, 0, 1) != 0)) {
            // Turned aside by his cape
            Vec3f at = a->world.pos;

            EffectSsHitMark_SpawnFixedScale(play, 1, &at);
            Audio_PlayActorSound2(&player->actor, NA_SE_IT_SHIELD_REFLECT_SW);
            Actor_Kill(a);
            a = nullptr;
            continue;
        }
        if ((a->params != ARROW_LIGHT) && Classic() && (sH.stunT == 0)) {
            // It glances off him: only a stunned Ganondorf can be hurt
            Vec3f at = a->world.pos;

            EffectSsHitMark_SpawnFixedScale(play, 0, &at);
            Audio_PlayActorSound2(&player->actor, NA_SE_IT_SHIELD_BOUND);
            Actor_Kill(a);
            a = nullptr;
            continue;
        }
        if ((a->params == ARROW_LIGHT) && Classic() &&
            ((sH.stunT > 0) || BossGanon_Player_LightStunned() ||
             ((sH.shockT == 0) && (Tune("hero.light_needs_shock", 1.0f, 0, 1) != 0)))) {
            // Only while he hangs shocked by his own light does a Light Arrow bring him down (and not again while he's
            // down): otherwise he turns it aside
            Vec3f at = a->world.pos;

            EffectSsHitMark_SpawnFixedScale(play, 1, &at);
            Audio_PlayActorSound2(&player->actor, NA_SE_IT_SHIELD_REFLECT_SW);
            Actor_Kill(a);
            a = nullptr;
            continue;
        }
        if ((a->params == ARROW_LIGHT) && Classic()) {
            sH.shockT = 0;
            EffectSsHitMark_SpawnFixedScale(play, 3, &chest);
            Audio_PlayActorSound2(&player->actor, NA_SE_IT_EXPLOSION_LIGHT);
            StunGanondorf(play, true);
            Actor_Kill(a);
            a = nullptr;
        }
    }
}

void ResetState() {
    sH = HeroState();
}

s16 sPendingScene = -1; // the Hero is due here
bool sArenaHero = false;  // (and there it's the Light arena: no intro, the fight on at once)

void OnSpawnEntry(bool* should, va_list args) {
    ActorContext* actorCtx = va_arg(args, ActorContext*);
    ActorEntry* entry = va_arg(args, ActorEntry*);
    PlayState* play = va_arg(args, PlayState*);
    Actor** out = va_arg(args, Actor**);

    // (no other Dark Link where the Hero fights: they'd share Dark Link's own state, and both go wrong)
    if (*should && (play != nullptr) && HeroOn() && (entry->id == ACTOR_EN_TORCH2) && (entry->params != GDF_HERO_PARAMS) &&
        ((play->sceneNum == SCENE_GANONDORF_BOSS) || ((play->sceneNum == SCENE_SASATEST) && GdfArena_Active()))) {
        *should = false;
        return;
    }
    if (!*should || (play == nullptr) || (play->sceneNum != SCENE_GANONDORF_BOSS) || (entry->id != ACTOR_BOSS_GANON) ||
        (entry->params >= 0x64) || !HeroOn() || (gSaveContext.gameMode != GAMEMODE_NORMAL)) {
        return; // (the title screen is set in this room too: its Ganondorf stays)
    }
    // The tower Ganondorf's place: the Hero, waiting before the organ (its room, carpet and statues stay)
    *should = false;
    Flags_SetSwitch(play, 0x14);
    gGdfHeroOrganAlpha = 255;
    *out = Actor_Spawn(actorCtx, play, ACTOR_EN_GANON_ORGAN, 0.0f, 0.0f, 0.0f, 0, 0, 0, 2); // (fades as the fight starts)
    // He comes a moment later, once the room is loaded: Dark Link's actor needs an object this room doesn't load, and
    // while a room is loading the game spawns nothing without its object
    sPendingScene = play->sceneNum;
}

// ---- The intro: the tower's own opening with the roles swapped ----
// Ganondorf at the tower's organ, playing, seen as from his organ's close-up camera (the camera of his "ocarina")
// but turned on the room behind him: the Hero walks in up the carpet and stops, "Hero of Time / Link". Ganondorf stops
// playing, stands, and rises into the middle laughing, as the tower Ganondorf does; then the fight.
struct HeroIntro {
    bool active = false;
    bool finished = false; // played to its end: the fight is on
    const void* anim = nullptr; // the animation he's meant to be in (the walk, then standing ready)
    s16 t = 0;
    s16 reachT = -1; // when the Hero stopped
    s16 cam = 0;
    Vec3f linkFrom, linkTo; // where Link (under Ganondorf) is held: the bench, then the middle
};
HeroIntro sIntro;

Vec3f TuneVec(const char* key, f32 x, f32 y, f32 z) {
    return { GdfTuneAt(key, 0, x), GdfTuneAt(key, 1, y), GdfTuneAt(key, 2, z) };
}

void StartIntro(PlayState* play) {
    sIntro = HeroIntro();
    sIntro.active = true;
    sIntro.linkFrom = { 0.0f, 112.0f, -333.0f };
    sIntro.linkTo = TuneVec("hero.intro_rise_to", 0.0f, 110.0f, -80.0f);
    Player_SetCsAction(play, nullptr, 8); // (Link, and so Ganondorf, held for the scene)
    BossGanon_Player_HeroIntroSet(play, 0);
}

// The fight's start, as the game's: the organ fades away and Ganondorf's battle theme strikes up (straight onto the
// main BGM: the game's own call for a fight's music won't replace the tower's)
bool sFightStarted = false;
bool sOrganFading = false;

void StartFight() {
    if (sFightStarted) {
        return;
    }
    sFightStarted = true;
    sOrganFading = true;
    Audio_QueueSeqCmd(SEQ_PLAYER_BGM_MAIN << 24 | (u16)Tune("hero.music", (f32)NA_BGM_GANONDORF_BOSS, 0, 0x7F));
}

void EndIntro(PlayState* play) {
    sIntro.finished = true;
    StartFight();
    if (sIntro.cam != 0) {
        Play_ChangeCameraStatus(play, CAM_ID_MAIN, CAM_STAT_ACTIVE);
        Play_ClearCamera(play, sIntro.cam);
        sIntro.cam = 0;
    }
    BossGanon_Player_HeroIntroSet(play, 3); // (floating as usual, if not already)
    PlayAsGanondorf_StartLevitating();     // (aloft where he rose to)
    Player_SetCsAction(play, nullptr, 7);
    sIntro.active = false;
}

void ShowTitleCard(PlayState* play, bool legendary = false) {
    TitleCardContext* tc = &play->actorCtx.titleCtx;

    tc->texture = legendary ? sGdfHeroTitle2Tex : sGdfHeroTitleTex;
    tc->isBossCard = true;
    tc->hasTranslation = false;
    tc->x = 160;
    tc->y = 180;
    tc->width = GDF_HERO_TITLE_W;
    tc->height = GDF_HERO_TITLE_H;
    tc->durationTimer = 80;
    tc->delayTimer = 0;
}

// ---- Phase 2's turn ----
bool Phase2Due(PlayState* play) {
    return (play->sceneNum == SCENE_GANONDORF_BOSS) && !GdfArena_Active() && (Tune("hero.phase2", 1.0f, 0, 1) != 0);
}

f32 Smooth(f32 k) {
    k = CLAMP(k, 0.0f, 1.0f);
    return k * k * (3.0f - 2.0f * k);
}

void BeginTurn(PlayState* play, Player* hero) {
    static s32 sGen = 0;
    sTurn = Turn();
    sTurn.gen = ++sGen;
    sTurn.on = true;
    sTurn.floorY = hero->actor.world.pos.y;
    Player_SetCsAction(play, nullptr, 8); // (Ganondorf held for it)
    // His Game Over: the game's own Game Over music, the screen going dark
    Audio_QueueSeqCmd(SEQ_PLAYER_BGM_MAIN << 24 | NA_BGM_GAME_OVER);
    GanondorfBossMusic_Preload("phase2");
}

// Each frame, wherever it is (the tower, then the arena): its clock, the music, the HUD hidden, the move to the
// arena, and the fight's start
void TurnUpdate(PlayState* play) {
    if (!sTurn.on) {
        return;
    }
    sTurn.f++;
    sTurn.shimmer += 2;
    if (sTurn.flash > 0) {
        sTurn.flash--;
    }
    f32 prev = sTurn.sec;
    f32 sec = (f32)(sTurn.f - TURN_PRE) / 20.0f;
    if (sTurn.f >= TURN_PRE) {
        GanondorfBossMusic_Keep("phase2");
        f32 music = GanondorfBossMusic_Time();
        if (music >= 0.0f) {
            sec = music; // (in time with the track itself)
        }
    }
    sTurn.sec = MAX(sTurn.sec, sec);
    sec = sTurn.sec;
    Interface_ChangeHudVisibilityMode(HUD_VISIBILITY_NOTHING);

    if (play->sceneNum == SCENE_GANONDORF_BOSS) {
        // 0-3: his Game Over cracks, and the light bursts through
        for (f32 at : { 0.0f, 0.8f, 1.5f }) {
            if ((prev < at) && (sec >= at)) {
                Sfx_PlaySfxCentered(NA_SE_EV_ICE_BROKEN);
            }
        }
        if ((prev < 2.0f) && (sec >= 2.0f)) {
            Sfx_PlaySfxCentered(NA_SE_IT_EXPLOSION_LIGHT);
        }
        // 17-20: the tower gives way
        if ((sec >= 17.0f) && (sTurn.quake < 0) && (sTurn.cam != 0)) {
            sTurn.quake = Quake_Add(Play_GetCamera(play, sTurn.cam), 3);
            Quake_SetSpeed(sTurn.quake, 22000);
            Quake_SetQuakeValues(sTurn.quake, 7, 0, 0, 0);
            Quake_SetCountdown(sTurn.quake, 80);
        }
        if ((sec >= 17.0f) && (sec < 20.0f) && ((sTurn.f % 12) == 0)) {
            Sfx_PlaySfxCentered((sTurn.f % 24) ? NA_SE_EV_TOWER_PARTS_BROKEN : NA_SE_EV_EARTHQUAKE);
        }
        // 20: the Light arena
        // (its fade under the white, so he's there for the title at 20.6)
        if ((sec >= 19.5f) && !sTurn.entered && (play->transitionTrigger == TRANS_TRIGGER_OFF)) {
            sTurn.entered = true;
            GdfArena_Enter(play, true);
        }
        return;
    }
    if ((play->sceneNum != SCENE_SASATEST) || !GdfArena_Active()) {
        sTurn.on = false; // (somewhere else: over)
        return;
    }
    if (!sTurn.arrived) {
        sTurn.arrived = true;
        sTurn.arriveSec = sec;
    }
    Player* player = GET_PLAYER(play);
    if (!sTurn.held && (play->transitionMode == TRANS_MODE_OFF)) {
        sTurn.held = true;
        Player_SetCsAction(play, nullptr, 8);
    }
    // "Legendary Hero / LINK"
    if (!sTurn.title && (sec >= MAX(20.6f, sTurn.arriveSec + 0.4f))) {
        sTurn.title = true;
        ShowTitleCard(play, true);
    }
    // 22: the loop strikes up, and the fight is on
    if (sec >= GdfTune("hero.phase2_fight_at", 22.0f)) {
        sTurn.on = false;
        if (sTurn.held) {
            Player_SetCsAction(play, nullptr, 7);
        }
        Interface_ChangeHudVisibilityMode(HUD_VISIBILITY_ALL);
        StartFight();
    }
    (void)player;
}

// The Hero through it, from his fallen state each frame (the tower)
void TurnHero(PlayState* play, Player* hero) {
    f32 sec = sTurn.sec;
    Vec3f chest = hero->actor.world.pos;

    chest.y += sTurn.stood ? 50.0f : 15.0f;
    // 3-14: the medallions, one by one into him, a twitch at each
    if ((sec >= MEDAL_START) && (sTurn.medal < 5)) {
        s32 i = sTurn.medal + 1;
        if (sec >= MEDAL_START + MEDAL_EVERY * (f32)i + MEDAL_FALL) {
            const Color_RGB8& c = sMedalColor[i];

            sTurn.medal = (s16)i;
            sTurn.flash = 5;
            Anim(play, hero, gPlayerAnim_link_normal_front_downB, false, -2.0f);
            Audio_PlayActorSound2(&hero->actor, (i % 2) ? NA_SE_VO_LI_DAMAGE_S : NA_SE_VO_LI_FREEZE);
            Sfx_PlaySfxCentered(NA_SE_EV_LIGHT_GATHER);
            Sparkles(play, &chest, 20, c.r, c.g, c.b);
            LightRing(play, chest, c.r, c.g, c.b, 10, 30, 12);
        }
    }
    if ((sec >= MEDAL_START) && (sec < 14.0f)) {
        hero->actor.shape.rot.z = ((sTurn.f % 3) == 0) ? (s16)Rand_CenteredFloat(900.0f) : hero->actor.shape.rot.z;
        if ((sTurn.medal >= 0) && ((sTurn.f % 4) == 0)) {
            const Color_RGB8& c = sMedalColor[sTurn.medal];
            Sparkles(play, &chest, 1, c.r, c.g, c.b);
        }
    } else {
        hero->actor.shape.rot.z = 0;
    }
    // 14-17: he rises, the Legendary Hero
    if ((sec >= 14.0f) && !sTurn.woke) {
        sTurn.woke = true;
        Anim(play, hero, gPlayerAnim_link_normal_front_down_wake, false, -4.0f);
        Audio_PlayActorSound2(&hero->actor, NA_SE_VO_LI_HANG);
    }
    if ((sec >= 14.9f) && !sTurn.stood) {
        sTurn.stood = true;
        Anim(play, hero, gPlayerAnim_link_fighter_wait_long, true, -8.0f);
    }
    if (sec >= 14.9f) {
        hero->actor.gravity = 0.0f;
        hero->actor.velocity.y = 0.0f;
        hero->actor.world.pos.y = sTurn.floorY + GdfTune("hero.phase2_rise", 70.0f) * Smooth((sec - 14.9f) / 1.6f);
        hero->actor.shape.rot.y = hero->actor.world.rot.y = hero->actor.yawTowardsPlayer;
    }
    if ((sec >= 15.6f) && !sTurn.changed) {
        sTurn.changed = true;
        sLightHero = true;
        sFairFight = !gGdfHeroFromMalon && !gGdfVictoryTest;
        sTurn.flash = 14;
        hero->actor.colChkInfo.health = (u8)Tune("hero.phase2_health", 64.0f, 1, 255);
        Sfx_PlaySfxCentered(NA_SE_EV_TRIFORCE_FLASH);
        Sfx_PlaySfxCentered(NA_SE_SY_HP_RECOVER);
        Audio_PlayActorSound2(&hero->actor, NA_SE_VO_LI_SWORD_L);
        Sparkles(play, &chest, 40, 255, 255, 200);
        // (rings of light bursting out of him, one after another)
        LightRing(play, chest, 255, 255, 230, 20, 60, 16);
        LightRing(play, chest, 255, 220, 90, 12, 40, 20);
        Vec3f floor = hero->actor.world.pos;
        floor.y = sTurn.floorY + 3.0f;
        LightRing(play, floor, 255, 240, 160, 30, 80, 18);
    }
    // the light gathering on him as he rises: a spiral of it, then a pillar of it from above
    if ((sec >= 14.0f) && (sec < 17.0f)) {
        f32 a = (f32)sTurn.f * 0.9f;
        f32 r = 70.0f * (1.0f - CLAMP((sec - 14.0f) / 1.6f, 0.0f, 1.0f)) + 15.0f;
        for (s32 k = 0; k < 3; k++) {
            Vec3f at = { chest.x + cosf(a + k * 2.094f) * r, chest.y - 30.0f + (f32)((sTurn.f * 4 + k * 20) % 90),
                         chest.z + sinf(a + k * 2.094f) * r };
            SparkleAt(play, &at, 255, 240, 170, 1100);
        }
    }
    if (sTurn.changed && ((sTurn.f % 2) == 0)) {
        Sparkles(play, &chest, 1, 255, 240, 170);
    }
    if (sTurn.changed && (sec < 17.0f) && ((sTurn.f % 6) == 0)) {
        LightRing(play, chest, 255, 240, 170, 8, 24, 10);
    }

    // The camera: round him, low, slowly
    if ((sTurn.cam == 0) && (sec >= -1.0f)) {
        sTurn.cam = Play_CreateSubCamera(play);
        if (sTurn.cam != 0) {
            Play_ChangeCameraStatus(play, CAM_ID_MAIN, CAM_STAT_WAIT);
            Play_ChangeCameraStatus(play, sTurn.cam, CAM_STAT_ACTIVE);
        }
    }
    if (sTurn.cam != 0) {
        f32 a = (f32)((hero->actor.shape.rot.y + 0x6000) * (M_PI / 0x8000)) + MAX(sec, 0.0f) * 0.12f;
        f32 dist = sTurn.stood ? 260.0f : 200.0f - CLAMP(sec - MEDAL_START, 0.0f, 11.0f) * 6.0f;
        Vec3f at = chest;
        Vec3f eye = { at.x + sinf(a) * dist, at.y + (sTurn.stood ? 30.0f : 70.0f), at.z + cosf(a) * dist };

        Play_CameraSetAtEye(play, sTurn.cam, &at, &eye);
        Play_CameraSetFov(play, sTurn.cam, 60.0f);
    }
}

// The medallions, falling into him (drawn with him)
void DrawMedallions(PlayState* play, Player* hero) {
    if (!sTurn.on || (play->sceneNum != SCENE_GANONDORF_BOSS)) {
        return;
    }
    for (s32 i = sTurn.medal + 1; i < 6; i++) {
        f32 start = MEDAL_START + MEDAL_EVERY * (f32)i;
        if (sTurn.sec < start) {
            break;
        }
        f32 k = Smooth((sTurn.sec - start) / MEDAL_FALL);
        f32 a = (f32)i * (2.0f * (f32)M_PI / 6.0f) + sTurn.sec * 2.0f;
        f32 r = 110.0f * (1.0f - k);

        Matrix_Push();
        Matrix_Translate(hero->actor.world.pos.x + sinf(a) * r, hero->actor.world.pos.y + 15.0f + 150.0f * (1.0f - k),
                         hero->actor.world.pos.z + cosf(a) * r, MTXMODE_NEW);
        Matrix_RotateY(sTurn.sec * 4.0f, MTXMODE_APPLY);
        Matrix_Scale(0.5f * (1.0f - 0.6f * k), 0.5f * (1.0f - 0.6f * k), 0.5f * (1.0f - 0.6f * k), MTXMODE_APPLY);
        GetItem_Draw(play, sMedalGid[i]);
        Matrix_Pop();
    }
}

} // namespace (the draw macros below can't be inside it)

// The screen: his Game Over going dark, cracking, the light breaking through; the white flashes; the white the tower
// goes to, and the arena coming out of it
// (drawn as flat triangles over the whole screen, widescreen included: an orthographic view of the screen in the
// game's 320x240, widened to the window's shape)
struct Crack {
    f32 x0, y0, x1, y1, at;
};
// A piece the screen breaks into: of the black, of the page (its texture with it), or of the big letters
struct Shard {
    Vec2f p[3];  // on the screen, as it is before it breaks
    Vec2f uv[3]; // in its texture (pixels)
    u8 col[3][3];
    s8 tex;      // -1 the black, 0..14 a page tile, 15..17 the letters
    Vec2f c;     // its middle
    Vec2f dir;   // away from where the light broke through
    f32 spin;
    f32 at;      // when it falls (chips earlier, the rest at the break)
    bool chip;
};
// The light breaking out with it: bright flecks flung out from the cracks
struct Fleck {
    Vec2f p, v;
    f32 at, size;
};
static std::vector<Crack> sCracks;
static std::vector<Shard> sShards;
static std::vector<Fleck> sFlecks;
static s32 sCracksFor = -1;
static f32 sCracksL = 0.0f, sCracksR = 0.0f;

// The game's Game Over page (the pause screen's save page: kaleido's sGameOverTexs), its fifteen tiles in columns of
// five, and its colours (the vertices' shading, func_80823A0C, page 5: dark at its sides, lighter in the middle)
static const char* sGameOverPage[15] = { gPauseSave00Tex,     gPauseSave01Tex, gPauseSave02Tex, gPauseSave03Tex,
                                         gPauseSave04Tex,     gPauseGameOver10Tex, gPauseSave11Tex, gPauseSave12Tex,
                                         gPauseSave13Tex,     gPauseSave14Tex, gPauseSave20Tex, gPauseSave21Tex,
                                         gPauseSave22Tex,     gPauseSave23Tex, gPauseSave24Tex };
static const u8 sGameOverPageCol[4][3] = { { 80, 40, 30 }, { 140, 60, 60 }, { 140, 60, 60 }, { 80, 40, 30 } };
static const char* sGameOverLetters[3] = { gGameOverP1Tex, gGameOverP2Tex, gGameOverP3Tex };

static f32 OverlayHalfWidth() {
    return 120.0f * OTRGetAspectRatio();
}

// A point of the page (its own units: 240 wide, 160 tall, its middle 0,0) on the screen, the page turned "angle" about
// its middle line as the pause screen turns it in (as kaleido draws it: 0.78 its size, 93.6 back, seen from 64 in
// front, 60 degrees high)
static Vec2f PagePoint(f32 x, f32 y, f32 angle, f32* facing = nullptr) {
    f32 yy = y * cosf(angle) * 0.78f;
    f32 zz = y * sinf(angle) * 0.78f - 93.6f;
    f32 d = MAX(64.0f - zz, 1.0f);
    f32 k = 120.0f / (d * 0.57735f);

    if (facing != nullptr) {
        *facing = cosf(angle);
    }
    return { 160.0f + x * 0.78f * k, 120.0f - yy * k };
}

static void PageColour(f32 x, u8 out[3]) {
    f32 col = CLAMP((x + 120.0f) / 80.0f, 0.0f, 2.9999f);
    s32 c = (s32)col;
    f32 u = col - (f32)c;

    for (s32 i = 0; i < 3; i++) {
        out[i] = (u8)(sGameOverPageCol[c][i] + (sGameOverPageCol[c + 1][i] - sGameOverPageCol[c][i]) * u);
    }
}

#define GO_TEXT_X 64.0f
#define GO_TEXT_Y 66.0f // (where the letters rest above the page, VREG(88))

static void BuildCracks(f32 L, f32 R) {
    // A crack, jagged, out from where it starts, branching now and then; it appears bit by bit from "at"
    struct Walker {
        f32 x, y, a, at;
        s32 steps;
    };
    std::vector<Walker> walk;
    const f32 impact[4][3] = {
        { 160.0f, 118.0f, 0.0f }, { 112.0f, 88.0f, 0.6f }, { 210.0f, 150.0f, 1.1f }, { 190.0f, 70.0f, 1.5f }
    };
    const s32 arms[4] = { 7, 5, 6, 4 };

    sCracks.clear();
    sShards.clear();
    sFlecks.clear();
    for (s32 k = 0; k < 4; k++) {
        for (s32 i = 0; i < arms[k]; i++) {
            walk.push_back({ impact[k][0], impact[k][1],
                             (f32)i * (2.0f * (f32)M_PI / (f32)arms[k]) + Rand_CenteredFloat(0.6f), impact[k][2], 60 });
        }
    }
    for (size_t w = 0; w < walk.size(); w++) {
        Walker c = walk[w];
        for (s32 n = 0; n < c.steps; n++) {
            f32 len = 8.0f + Rand_ZeroFloat(14.0f);
            f32 nx = c.x + cosf(c.a) * len;
            f32 ny = c.y + sinf(c.a) * len;

            sCracks.push_back({ c.x, c.y, nx, ny, c.at });
            c.x = nx;
            c.y = ny;
            c.at += 0.03f;
            c.a += Rand_CenteredFloat(0.9f);
            if ((c.x < L - 20.0f) || (c.x > R + 20.0f) || (c.y < -20.0f) || (c.y > 260.0f)) {
                break;
            }
            if ((walk.size() < 140) && (Rand_ZeroOne() < 0.2f)) {
                walk.push_back({ c.x, c.y, c.a + ((Rand_ZeroOne() < 0.5f) ? 0.9f : -0.9f), c.at,
                                 4 + (s32)Rand_ZeroFloat(9.0f) });
            }
        }
    }
    // Rings round each impact, joining its arms (glass breaks so)
    for (s32 k = 0; k < 4; k++) {
        for (s32 ring = 1; ring <= 2; ring++) {
            f32 rad = 14.0f * ring + Rand_ZeroFloat(6.0f);
            s32 seg = 7 + ring * 3;
            f32 a0 = Rand_ZeroFloat(6.28f);
            for (s32 i = 0; i < seg; i++) {
                if (Rand_ZeroOne() < 0.3f) {
                    continue; // (not all the way round)
                }
                f32 a = a0 + (f32)i * 6.2832f / (f32)seg, b = a0 + (f32)(i + 1) * 6.2832f / (f32)seg;
                f32 r0 = rad + Rand_CenteredFloat(4.0f), r1 = rad + Rand_CenteredFloat(4.0f);
                sCracks.push_back({ impact[k][0] + cosf(a) * r0, impact[k][1] + sinf(a) * r0,
                                    impact[k][0] + cosf(b) * r1, impact[k][1] + sinf(b) * r1,
                                    impact[k][2] + 0.25f * ring });
            }
        }
    }

    auto add = [](Vec2f a, Vec2f b, Vec2f c, s8 tex, Vec2f ua, Vec2f ub, Vec2f uc, const u8 ca[3], const u8 cb[3],
                  const u8 cc[3]) {
        Shard s;
        s.p[0] = a;
        s.p[1] = b;
        s.p[2] = c;
        s.uv[0] = ua;
        s.uv[1] = ub;
        s.uv[2] = uc;
        for (s32 i = 0; i < 3; i++) {
            s.col[0][i] = ca[i];
            s.col[1][i] = cb[i];
            s.col[2][i] = cc[i];
        }
        s.tex = tex;
        s.c.x = (a.x + b.x + c.x) / 3.0f;
        s.c.y = (a.y + b.y + c.y) / 3.0f;
        f32 dx = s.c.x - 160.0f, dy = s.c.y - 118.0f;
        f32 l = MAX(sqrtf(SQ(dx) + SQ(dy)), 1.0f);
        s.dir.x = dx / l;
        s.dir.y = dy / l;
        s.spin = Rand_CenteredFloat(9.0f);
        s.at = 2.0f + l * 0.0012f; // (out from the middle)
        s.chip = false;
        sShards.push_back(s);
    };
    static const u8 kBlack[3] = { 0, 0, 0 };
    static const u8 kWhite[3] = { 255, 255, 255 };
    // The black: a jittered grid over the screen, two triangles a cell
    {
        const s32 cols = 12, rows = 8;
        Vec2f pt[rows + 1][cols + 1];
        for (s32 r = 0; r <= rows; r++) {
            for (s32 c = 0; c <= cols; c++) {
                bool edge = (r == 0) || (r == rows) || (c == 0) || (c == cols);
                pt[r][c].x = L - 4.0f + (R - L + 8.0f) * (f32)c / cols + (edge ? 0.0f : Rand_CenteredFloat(16.0f));
                pt[r][c].y = -4.0f + 248.0f * (f32)r / rows + (edge ? 0.0f : Rand_CenteredFloat(12.0f));
            }
        }
        for (s32 r = 0; r < rows; r++) {
            for (s32 c = 0; c < cols; c++) {
                add(pt[r][c], pt[r][c + 1], pt[r + 1][c], -1, {}, {}, {}, kBlack, kBlack, kBlack);
                add(pt[r][c + 1], pt[r + 1][c + 1], pt[r + 1][c], -1, {}, {}, {}, kBlack, kBlack, kBlack);
            }
        }
    }
    // The page: each of its tiles in eight pieces, its texture and shading with them
    for (s32 c = 0; c < 3; c++) {
        for (s32 r = 0; r < 5; r++) {
            f32 x0 = -120.0f + 80.0f * c, y0 = 80.0f - 32.0f * r;
            // (corners, the middles of its long edges, two points inside)
            Vec2f q[8] = { { x0, y0 },
                           { x0 + 40.0f, y0 },
                           { x0 + 80.0f, y0 },
                           { x0 + 80.0f, y0 - 32.0f },
                           { x0 + 40.0f, y0 - 32.0f },
                           { x0, y0 - 32.0f },
                           { x0 + 18.0f + Rand_ZeroFloat(10.0f), y0 - 8.0f - Rand_ZeroFloat(16.0f) },
                           { x0 + 52.0f + Rand_ZeroFloat(10.0f), y0 - 8.0f - Rand_ZeroFloat(16.0f) } };
            static const s32 tris[8][3] = { { 0, 1, 6 }, { 0, 6, 5 }, { 5, 6, 4 }, { 6, 1, 7 },
                                            { 6, 7, 4 }, { 1, 2, 7 }, { 2, 3, 7 }, { 7, 3, 4 } };
            for (s32 t = 0; t < 8; t++) {
                Vec2f sp[3], uv[3];
                u8 col[3][3];
                for (s32 i = 0; i < 3; i++) {
                    const Vec2f& v = q[tris[t][i]];
                    sp[i] = PagePoint(v.x, v.y, 2.0f * (f32)M_PI);
                    uv[i] = { v.x - x0, y0 - v.y };
                    PageColour(v.x, col[i]);
                }
                add(sp[0], sp[1], sp[2], (s8)(c * 5 + r), uv[0], uv[1], uv[2], col[0], col[1], col[2]);
            }
        }
    }
    // The big letters: each of their three parts in four
    for (s32 k = 0; k < 3; k++) {
        f32 x0 = GO_TEXT_X + 64.0f * k, y0 = GO_TEXT_Y;
        Vec2f q[5] = { { x0, y0 }, { x0 + 64.0f, y0 }, { x0 + 64.0f, y0 + 32.0f }, { x0, y0 + 32.0f },
                       { x0 + 22.0f + Rand_ZeroFloat(20.0f), y0 + 10.0f + Rand_ZeroFloat(12.0f) } };
        static const s32 tris[4][3] = { { 0, 1, 4 }, { 1, 2, 4 }, { 2, 3, 4 }, { 3, 0, 4 } };
        for (s32 t = 0; t < 4; t++) {
            Vec2f sp[3], uv[3];
            for (s32 i = 0; i < 3; i++) {
                sp[i] = q[tris[t][i]];
                uv[i] = { sp[i].x - x0, sp[i].y - y0 };
            }
            add(sp[0], sp[1], sp[2], (s8)(15 + k), uv[0], uv[1], uv[2], kWhite, kWhite, kWhite);
        }
    }
    // Chips: small bits breaking off along the cracks before it all goes
    for (s32 i = 0; i < 40; i++) {
        const Crack& k = sCracks[(size_t)Rand_ZeroFloat((f32)sCracks.size() - 0.01f)];
        f32 sz = 2.0f + Rand_ZeroFloat(5.0f);
        Shard s;
        s.c = { k.x1, k.y1 };
        s.p[0] = { k.x1 - sz, k.y1 - sz * 0.6f };
        s.p[1] = { k.x1 + sz, k.y1 - sz * 0.2f };
        s.p[2] = { k.x1 + Rand_CenteredFloat(sz), k.y1 + sz };
        s.tex = -1;
        s.dir = { Rand_CenteredFloat(0.6f), 1.0f };
        s.spin = Rand_CenteredFloat(14.0f);
        s.at = MAX(k.at, 0.0f) + 0.2f + Rand_ZeroFloat(0.5f);
        s.chip = true;
        // (the colour of what it's of: the page where the page is, else the black)
        Vec2f a = PagePoint(-120.0f, 80.0f, 2.0f * (f32)M_PI), b = PagePoint(120.0f, -80.0f, 2.0f * (f32)M_PI);
        bool onPage = (k.x1 > a.x) && (k.x1 < b.x) && (k.y1 > a.y) && (k.y1 < b.y);
        u8 col[3] = { 0, 0, 0 };
        if (onPage) {
            PageColour((k.x1 - 160.0f) / ((b.x - a.x) / 240.0f), col);
        }
        for (s32 j = 0; j < 3; j++) {
            for (s32 i = 0; i < 3; i++) {
                s.col[j][i] = (u8)(col[i] * 0.6f);
            }
        }
        sShards.push_back(s);
    }
    // The light's flecks: from along the cracks, flung out as it breaks
    for (s32 i = 0; i < 90; i++) {
        const Crack& k = sCracks[(size_t)Rand_ZeroFloat((f32)sCracks.size() - 0.01f)];
        Fleck f;
        f32 dx = k.x1 - 160.0f, dy = k.y1 - 118.0f;
        f32 l = MAX(sqrtf(SQ(dx) + SQ(dy)), 1.0f);
        f32 sp = 80.0f + Rand_ZeroFloat(220.0f);
        f.p = { k.x1, k.y1 };
        f.v = { dx / l * sp + Rand_CenteredFloat(60.0f), dy / l * sp + Rand_CenteredFloat(60.0f) };
        f.at = 2.0f + Rand_ZeroFloat(0.25f);
        f.size = 1.0f + Rand_ZeroFloat(2.5f);
        sFlecks.push_back(f);
    }
    sCracksL = L;
    sCracksR = R;
}

// Triangles, one colour each (or shaded from corner to corner, or textured), through an orthographic view of the
// screen
struct OverlayTris {
    Gfx** gfx;
    GraphicsContext* gfxCtx;

    void Raw(const Vec2f p[3], const Vec2f* uv, const u8 (*col)[3], u8 al) {
        Vtx* v = (Vtx*)Graph_Alloc(gfxCtx, sizeof(Vtx) * 3);
        for (s32 i = 0; i < 3; i++) {
            v[i].v.ob[0] = (s16)CLAMP(p[i].x * 4.0f, -32000.0f, 32000.0f);
            v[i].v.ob[1] = (s16)CLAMP(p[i].y * 4.0f, -32000.0f, 32000.0f);
            v[i].v.ob[2] = 0;
            v[i].v.flag = 0;
            v[i].v.tc[0] = (uv != nullptr) ? (s16)(uv[i].x * 32.0f) : 0; // (s10.5)
            v[i].v.tc[1] = (uv != nullptr) ? (s16)(uv[i].y * 32.0f) : 0;
            v[i].v.cn[0] = col[i][0];
            v[i].v.cn[1] = col[i][1];
            v[i].v.cn[2] = col[i][2];
            v[i].v.cn[3] = al;
        }
        gSPVertex((*gfx)++, (uintptr_t)v, 3, 0);
        gSP1Triangle((*gfx)++, 0, 1, 2, 0);
    }
    void Tri(Vec2f a, Vec2f b, Vec2f c, u8 r, u8 g, u8 bl, u8 al) {
        if (al == 0) {
            return;
        }
        Vec2f p[3] = { a, b, c };
        u8 col[3][3] = { { r, g, bl }, { r, g, bl }, { r, g, bl } };
        Raw(p, nullptr, col, al);
    }
    void Quad(Vec2f a, Vec2f b, Vec2f c, Vec2f d, u8 r, u8 g, u8 bl, u8 al) {
        Tri(a, b, c, r, g, bl, al);
        Tri(a, c, d, r, g, bl, al);
    }
    // a line, w wide
    void Line(f32 x0, f32 y0, f32 x1, f32 y1, f32 w, u8 r, u8 g, u8 bl, u8 al) {
        f32 dx = x1 - x0, dy = y1 - y0;
        f32 l = sqrtf(SQ(dx) + SQ(dy));
        if (l < 0.01f) {
            return;
        }
        f32 nx = -dy / l * w * 0.5f, ny = dx / l * w * 0.5f;
        Quad({ x0 + nx, y0 + ny }, { x1 + nx, y1 + ny }, { x1 - nx, y1 - ny }, { x0 - nx, y0 - ny }, r, g, bl, al);
    }
    // a soft round glow: bright in its middle, nothing at its edge
    void Glow(Vec2f at, f32 rad, u8 r, u8 g, u8 bl, u8 al) {
        if (al == 0) {
            return;
        }
        for (s32 i = 0; i < 12; i++) {
            f32 a0 = (f32)i * 6.2832f / 12.0f, a1 = (f32)(i + 1) * 6.2832f / 12.0f;
            Vtx* v = (Vtx*)Graph_Alloc(gfxCtx, sizeof(Vtx) * 3);
            Vec2f p[3] = { at, { at.x + cosf(a0) * rad, at.y + sinf(a0) * rad },
                           { at.x + cosf(a1) * rad, at.y + sinf(a1) * rad } };
            for (s32 k = 0; k < 3; k++) {
                v[k].v.ob[0] = (s16)CLAMP(p[k].x * 4.0f, -32000.0f, 32000.0f);
                v[k].v.ob[1] = (s16)CLAMP(p[k].y * 4.0f, -32000.0f, 32000.0f);
                v[k].v.ob[2] = 0;
                v[k].v.flag = 0;
                v[k].v.tc[0] = v[k].v.tc[1] = 0;
                v[k].v.cn[0] = r;
                v[k].v.cn[1] = g;
                v[k].v.cn[2] = bl;
                v[k].v.cn[3] = (k == 0) ? al : 0;
            }
            gSPVertex((*gfx)++, (uintptr_t)v, 3, 0);
            gSP1Triangle((*gfx)++, 0, 1, 2, 0);
        }
    }
};

static void OverlayBegin(Gfx** gfx, GraphicsContext* gfxCtx, f32 L, f32 R) {
    Mtx* proj = (Mtx*)Graph_Alloc(gfxCtx, sizeof(Mtx));
    Mtx* view = (Mtx*)Graph_Alloc(gfxCtx, sizeof(Mtx));

    // (the vertices are in quarter pixels.) The game's 320 wide view: the renderer narrows every triangle to 4:3 for
    // widescreen (as it does the game's own views), so what's drawn out to L and R (past 0 and 320, as far as the
    // window's own aspect ratio reaches) lands at the window's edges. (An ortho over L to R was narrowed twice: 4:3.)
    (void)L;
    (void)R;
    guOrtho(proj, 0.0f, (f32)SCREEN_WIDTH * 4.0f, (f32)SCREEN_HEIGHT * 4.0f, 0.0f, -10.0f, 10.0f, 1.0f);
    guMtxIdent(view);
    gDPPipeSync((*gfx)++);
    gDPSetCycleType((*gfx)++, G_CYC_1CYCLE);
    gDPSetRenderMode((*gfx)++, G_RM_XLU_SURF, G_RM_XLU_SURF2);
    gDPSetCombineMode((*gfx)++, G_CC_SHADE, G_CC_SHADE);
    gSPTexture((*gfx)++, 0, 0, 0, G_TX_RENDERTILE, G_OFF);
    gSPClearGeometryMode((*gfx)++, G_ZBUFFER | G_LIGHTING | G_CULL_BOTH | G_FOG | G_TEXTURE_GEN | G_TEXTURE_GEN_LINEAR);
    gSPSetGeometryMode((*gfx)++, G_SHADE | G_SHADING_SMOOTH);
    gSPMatrix((*gfx)++, proj, G_MTX_PROJECTION | G_MTX_LOAD | G_MTX_NOPUSH);
    gSPMatrix((*gfx)++, view, G_MTX_MODELVIEW | G_MTX_LOAD | G_MTX_NOPUSH);
}

// (back to plain shaded triangles, after textured ones)
static void OverlayPlain(Gfx** gfx) {
    gDPPipeSync((*gfx)++);
    gDPSetCycleType((*gfx)++, G_CYC_1CYCLE);
    gDPSetRenderMode((*gfx)++, G_RM_XLU_SURF, G_RM_XLU_SURF2);
    gDPSetCombineMode((*gfx)++, G_CC_SHADE, G_CC_SHADE);
    gSPTexture((*gfx)++, 0, 0, 0, G_TX_RENDERTILE, G_OFF);
}

static void OverlayEnd(Gfx** gfx, PlayState* play) {
    // (the game's own view back for whatever draws after)
    gDPPipeSync((*gfx)++);
    gSPMatrix((*gfx)++, play->view.projectionPtr, G_MTX_PROJECTION | G_MTX_LOAD | G_MTX_NOPUSH);
    gSPMatrix((*gfx)++, play->view.viewingPtr, G_MTX_PROJECTION | G_MTX_MUL | G_MTX_NOPUSH);
}

// Textures for the overlay's triangles: a page tile (its colours times the shading, as kaleido draws the page), or
// one of the big letters' parts (in their colours: dark red, their glow orange)
static void OverlayTexture(Gfx** gfx, s8 tex, u8 alpha) {
    gDPPipeSync((*gfx)++);
    gSPTexture((*gfx)++, 0xFFFF, 0xFFFF, 0, G_TX_RENDERTILE, G_ON);
    if (tex < 15) {
        gDPSetCombineMode((*gfx)++, G_CC_MODULATEIA, G_CC_MODULATEIA);
        gDPLoadTextureBlock((*gfx)++, sGameOverPage[tex], G_IM_FMT_IA, G_IM_SIZ_8b, 80, 32, 0,
                            G_TX_NOMIRROR | G_TX_CLAMP, G_TX_NOMIRROR | G_TX_CLAMP, G_TX_NOMASK, G_TX_NOMASK, G_TX_NOLOD,
                            G_TX_NOLOD);
    } else {
        gDPSetCombineLERP((*gfx)++, PRIMITIVE, ENVIRONMENT, TEXEL0, ENVIRONMENT, TEXEL0, 0, PRIMITIVE, 0, PRIMITIVE,
                          ENVIRONMENT, TEXEL0, ENVIRONMENT, TEXEL0, 0, PRIMITIVE, 0);
        gDPSetPrimColor((*gfx)++, 0, 0, 30, 0, 0, alpha);
        gDPSetEnvColor((*gfx)++, 255, 130, 0, 255);
        gDPLoadTextureBlock((*gfx)++, sGameOverLetters[tex - 15], G_IM_FMT_IA, G_IM_SIZ_8b, 64, 32, 0,
                            G_TX_NOMIRROR | G_TX_CLAMP, G_TX_NOMIRROR | G_TX_CLAMP, G_TX_NOMASK, G_TX_NOMASK, G_TX_NOLOD,
                            G_TX_NOLOD);
    }
}

// The page as the pause screen shows it, turned "angle" (2 pi: facing you): its fifteen tiles, shaded
static void DrawGameOverPage(Gfx** gfx, OverlayTris& o, f32 angle, f32 alpha, f32 dx) {
    u8 a = (u8)(CLAMP(alpha, 0.0f, 1.0f) * 255.0f);
    f32 facing;

    PagePoint(0.0f, 0.0f, angle, &facing);
    if ((a == 0) || (facing <= 0.02f)) {
        return; // (edge on, or its back to you)
    }
    for (s32 c = 0; c < 3; c++) {
        for (s32 r = 0; r < 5; r++) {
            f32 x0 = -120.0f + 80.0f * c, y0 = 80.0f - 32.0f * r;
            Vec2f corner[4] = { { x0, y0 }, { x0 + 80.0f, y0 }, { x0 + 80.0f, y0 - 32.0f }, { x0, y0 - 32.0f } };
            Vec2f sp[4], uv[4] = { { 0, 0 }, { 80, 0 }, { 80, 32 }, { 0, 32 } };
            u8 col[4][3];

            for (s32 i = 0; i < 4; i++) {
                sp[i] = PagePoint(corner[i].x, corner[i].y, angle);
                sp[i].x += dx;
                PageColour(corner[i].x, col[i]);
            }
            OverlayTexture(gfx, (s8)(c * 5 + r), a);
            {
                Vec2f p0[3] = { sp[0], sp[1], sp[2] }, u0[3] = { uv[0], uv[1], uv[2] };
                u8 c0[3][3] = { { col[0][0], col[0][1], col[0][2] },
                                { col[1][0], col[1][1], col[1][2] },
                                { col[2][0], col[2][1], col[2][2] } };
                o.Raw(p0, u0, c0, a);
                Vec2f p1[3] = { sp[0], sp[2], sp[3] }, u1[3] = { uv[0], uv[2], uv[3] };
                u8 c1[3][3] = { { col[0][0], col[0][1], col[0][2] },
                                { col[2][0], col[2][1], col[2][2] },
                                { col[3][0], col[3][1], col[3][2] } };
                o.Raw(p1, u1, c1, a);
            }
        }
    }
    OverlayPlain(gfx);
}

// The big shimmering letters, as kaleido draws them (KaleidoScope_DrawGameOver): their colours going from orange
// over to dark red with an orange glow as they come in ("fade" 0 to 1)
static void DrawGameOverText(Gfx** gfx, PlayState* play, f32 fade, f32 y, s32 shake) {
    f32 k = CLAMP(fade, 0.0f, 1.0f);
    s32 tx = (s32)GO_TEXT_X + shake, ty = (s32)y;

    if (k <= 0.0f) {
        return;
    }
    gDPPipeSync((*gfx)++);
    gDPSetCycleType((*gfx)++, G_CYC_2CYCLE);
    gDPSetRenderMode((*gfx)++, G_RM_PASS, G_RM_XLU_SURF2);
    gDPSetCombineLERP((*gfx)++, TEXEL1, TEXEL0, PRIM_LOD_FRAC, TEXEL0, 0, 0, 0, TEXEL0, PRIMITIVE, ENVIRONMENT, COMBINED,
                      ENVIRONMENT, COMBINED, 0, PRIMITIVE, 0);
    gDPSetPrimColor((*gfx)++, 0, 80, (u8)(255 + (30 - 255) * k), (u8)(130 - 130 * k), 0, (u8)(255.0f * k));
    gDPSetEnvColor((*gfx)++, (u8)(30 + (255 - 30) * k), (u8)(130 * k), 0, 255);
    gDPLoadMultiBlock((*gfx)++, gGameOverP1Tex, 0, 0, G_IM_FMT_IA, G_IM_SIZ_8b, 64, 32, 0, G_TX_WRAP | G_TX_NOMIRROR,
                      G_TX_WRAP | G_TX_NOMIRROR, G_TX_NOMASK, G_TX_NOMASK, G_TX_NOLOD, G_TX_NOLOD);
    gDPLoadMultiBlock((*gfx)++, gGameOverMaskTex, 256, 1, G_IM_FMT_IA, G_IM_SIZ_8b, 64, 32, 0, G_TX_WRAP | G_TX_NOMIRROR,
                      G_TX_WRAP | G_TX_NOMIRROR, G_TX_NOMASK, 5, G_TX_NOLOD, G_TX_NOLOD);
    gDPSetTileSize((*gfx)++, 1, 0, (u16)(-sTurn.shimmer) & 0x7F, 252, ((u16)(-sTurn.shimmer) & 0x7F) + 0x7C);
    gSPTextureRectangle((*gfx)++, tx << 2, ty << 2, (tx + 64) << 2, (ty + 32) << 2, G_TX_RENDERTILE, 0, 0, 1 << 10,
                        1 << 10);
    gDPLoadMultiBlock((*gfx)++, gGameOverP2Tex, 0, 0, G_IM_FMT_IA, G_IM_SIZ_8b, 64, 32, 0, G_TX_NOMIRROR | G_TX_CLAMP,
                      G_TX_NOMIRROR | G_TX_CLAMP, G_TX_NOMASK, G_TX_NOMASK, G_TX_NOLOD, G_TX_NOLOD);
    gSPTextureRectangle((*gfx)++, (tx + 64) << 2, ty << 2, (tx + 128) << 2, (ty + 32) << 2, G_TX_RENDERTILE, 0, 0,
                        1 << 10, 1 << 10);
    gDPLoadMultiBlock((*gfx)++, gGameOverP3Tex, 0, 0, G_IM_FMT_IA, G_IM_SIZ_8b, 64, 32, 0, G_TX_NOMIRROR | G_TX_CLAMP,
                      G_TX_NOMIRROR | G_TX_CLAMP, G_TX_NOMASK, G_TX_NOMASK, G_TX_NOLOD, G_TX_NOLOD);
    gSPTextureRectangle((*gfx)++, (tx + 128) << 2, ty << 2, (tx + 192) << 2, (ty + 32) << 2, G_TX_RENDERTILE, 0, 0,
                        1 << 10, 1 << 10);
}

static Vec2f ShardPoint(const Shard& s, s32 i, f32 u) {
    // turned about its middle, flung out and falling
    f32 ang = s.spin * u * 0.4f;
    f32 dx = s.p[i].x - s.c.x, dy = s.p[i].y - s.c.y;
    f32 k = MAX(1.0f - u * 0.35f, 0.2f);
    f32 ox = s.dir.x * (s.chip ? 10.0f : 70.0f) * u;
    f32 oy = s.dir.y * (s.chip ? 10.0f : 70.0f) * u + 260.0f * u * u;

    return { s.c.x + ox + (dx * cosf(ang) - dy * sinf(ang)) * k, s.c.y + oy + (dx * sinf(ang) + dy * cosf(ang)) * k };
}

static void DrawShard(Gfx** gfx, OverlayTris& o, const Shard& s, f32 u, u8 a, s8* bound) {
    Vec2f p[3] = { ShardPoint(s, 0, u), ShardPoint(s, 1, u), ShardPoint(s, 2, u) };

    if (s.tex >= 0) {
        if (*bound != s.tex) {
            OverlayTexture(gfx, s.tex, a);
            *bound = s.tex;
        } else if (s.tex >= 15) {
            gDPSetPrimColor((*gfx)++, 0, 0, 30, 0, 0, a);
        }
        o.Raw(p, s.uv, s.col, a);
    } else {
        if (*bound != -1) {
            OverlayPlain(gfx);
            *bound = -1;
        }
        o.Raw(p, nullptr, s.col, a);
    }
}

static void DrawTurnOverlay() {
    PlayState* play = gPlayState;

    if (!sTurn.on || (play == nullptr)) {
        return;
    }
    f32 sec = sTurn.sec;
    bool tower = play->sceneNum == SCENE_GANONDORF_BOSS;
    f32 half = OverlayHalfWidth();
    f32 L = 160.0f - half, R = 160.0f + half;
    // As when Link falls (kaleido's Game Over): black, the big letters coming in (orange to dark red), then the page
    // turning in under them as they rise to rest over it
    f32 lead = (f32)TURN_PRE / 20.0f; // (seconds from its start to the cracks)
    f32 black = !tower ? 0.0f : (sec < 0.0f) ? Smooth((sec + lead) / 1.2f) : 1.0f;
    f32 text = !tower ? 0.0f : Smooth((sec + lead - 0.1f) / 1.1f);
    f32 swing = !tower ? 0.0f : CLAMP((sec + lead - 1.5f) / 0.55f, 0.0f, 1.0f);
    f32 angle = 4.34f + (2.0f * (f32)M_PI - 4.34f) * swing;
    f32 textY = 98.0f - (98.0f - GO_TEXT_Y) * swing;
    f32 white = 0.0f;
    s32 shake = ((sec >= 0.0f) && (sec < 2.0f)) ? (s32)Rand_CenteredFloat(1.0f + sec * 2.0f) : 0;

    if (tower) {
        if (sCracksFor != sTurn.gen) {
            sCracksFor = sTurn.gen;
            BuildCracks(L, R);
        }
        if ((sec >= 2.0f) && (sec < 2.6f)) {
            white = 1.0f; // (the light behind it all, as it breaks)
        } else if ((sec >= 2.6f) && (sec < 3.4f)) {
            white = 1.0f - Smooth((sec - 2.6f) / 0.8f);
        }
        if (sec >= 18.5f) {
            white = Smooth((sec - 18.5f) / 1.5f);
        }
    } else if (sTurn.arrived) {
        white = 1.0f - Smooth((sec - sTurn.arriveSec) / 0.6f);
    }
    white = MAX(white, (f32)sTurn.flash / 14.0f * 0.8f);

    OPEN_DISPS(play->state.gfxCtx);
    OverlayTris o = { &OVERLAY_DISP, play->state.gfxCtx };

    if (tower && (black > 0.0f) && (sec < 2.0f)) {
        // His Game Over: black, the big letters, the page; the cracks spreading over it, light in them; chips falling
        // out of it, the light behind
        OverlayBegin(&OVERLAY_DISP, play->state.gfxCtx, L, R);
        o.Quad({ L - 2.0f, -2.0f }, { R + 2.0f, -2.0f }, { R + 2.0f, 242.0f }, { L - 2.0f, 242.0f }, 0, 0, 0,
               (u8)(black * 255.0f));
        DrawGameOverPage(&OVERLAY_DISP, o, angle, swing, (f32)shake);
        OverlayEnd(&OVERLAY_DISP, play);
        DrawGameOverText(&OVERLAY_DISP, play, text, textY, shake);
        if (sec >= 0.0f) {
            OverlayBegin(&OVERLAY_DISP, play->state.gfxCtx, L, R);
            // (the light behind, swelling where it first struck)
            {
                f32 g = CLAMP(sec / 2.0f, 0.0f, 1.0f);
                o.Glow({ 160.0f + shake, 118.0f }, 30.0f + 90.0f * g, 255, 235, 170, (u8)(60 + 150 * g));
                if (sec > 0.6f) {
                    o.Glow({ 112.0f + shake, 88.0f }, 20.0f + 50.0f * g, 255, 235, 170, (u8)(120 * g));
                }
                if (sec > 1.1f) {
                    o.Glow({ 210.0f + shake, 150.0f }, 20.0f + 50.0f * g, 255, 235, 170, (u8)(120 * g));
                }
            }
            for (const Shard& s : sShards) {
                if (!s.chip || (sec < s.at)) {
                    continue;
                }
                f32 u = sec - s.at;
                o.Tri(s.p[0], s.p[1], s.p[2], 255, 250, 225, 255); // (the hole: light through it)
                Vec2f p[3] = { ShardPoint(s, 0, u), ShardPoint(s, 1, u), ShardPoint(s, 2, u) };
                o.Raw(p, nullptr, s.col, (u8)(CLAMP(1.0f - u / 1.2f, 0.0f, 1.0f) * 255.0f));
            }
            for (const Crack& k : sCracks) {
                if (sec < k.at) {
                    continue;
                }
                f32 grow = CLAMP((sec - k.at) / 0.03f, 0.0f, 1.0f);
                f32 x1 = k.x0 + (k.x1 - k.x0) * grow, y1 = k.y0 + (k.y1 - k.y0) * grow;
                f32 age = MIN(sec - k.at, 1.6f);
                f32 w = 0.8f + age * 1.1f;
                f32 x0 = k.x0 + (f32)shake;

                x1 += (f32)shake;
                // (the light seeping through it: a wide soft glow, a gold edge, its white heart)
                o.Line(x0, k.y0, x1, y1, w * 5.0f, 255, 190, 60, (u8)(25 + age * 30.0f));
                o.Line(x0, k.y0, x1, y1, w * 2.2f, 255, 220, 120, (u8)(90 + age * 60.0f));
                o.Line(x0, k.y0, x1, y1, w * 0.9f, 255, 255, 240, 255);
            }
            OverlayEnd(&OVERLAY_DISP, play);
        }
    }
    if (white > 0.0f) {
        OverlayBegin(&OVERLAY_DISP, play->state.gfxCtx, L, R);
        o.Quad({ L - 2.0f, -2.0f }, { R + 2.0f, -2.0f }, { R + 2.0f, 242.0f }, { L - 2.0f, 242.0f }, 255, 255, 255,
               (u8)(MIN(white, 1.0f) * 255.0f));
        OverlayEnd(&OVERLAY_DISP, play);
    }
    if (tower && (sec >= 2.0f) && (sec < 3.6f)) {
        // It breaks: the dark, the page and the letters in pieces, flung out from the middle and falling away in
        // front of the light, their broken edges lit; flecks of the light flung out with them
        OverlayBegin(&OVERLAY_DISP, play->state.gfxCtx, L, R);
        s8 bound = -1;
        for (s32 pass = 0; pass < 3; pass++) {
            // (the black first, the page over it, the letters over that)
            for (const Shard& s : sShards) {
                if (s.chip || ((pass == 0) != (s.tex < 0)) || ((pass == 1) != ((s.tex >= 0) && (s.tex < 15))) ||
                    ((pass == 2) != (s.tex >= 15))) {
                    continue;
                }
                f32 u = MAX(sec - s.at, 0.0f);
                u8 a = (u8)(CLAMP(1.0f - u / 1.3f, 0.0f, 1.0f) * 255.0f);
                DrawShard(&OVERLAY_DISP, o, s, u, a, &bound);
            }
        }
        if (bound != -1) {
            OverlayPlain(&OVERLAY_DISP);
        }
        for (const Shard& s : sShards) {
            if (s.chip) {
                continue;
            }
            f32 u = MAX(sec - s.at, 0.0f);
            u8 a = (u8)(CLAMP(1.0f - u / 1.3f, 0.0f, 1.0f) * 200.0f);
            Vec2f p0 = ShardPoint(s, 0, u), p1 = ShardPoint(s, 1, u), p2 = ShardPoint(s, 2, u);

            o.Line(p0.x, p0.y, p1.x, p1.y, 1.2f, 255, 235, 160, a);
            o.Line(p1.x, p1.y, p2.x, p2.y, 1.2f, 255, 235, 160, a);
            o.Line(p2.x, p2.y, p0.x, p0.y, 1.2f, 255, 235, 160, a);
        }
        for (const Fleck& f : sFlecks) {
            if (sec < f.at) {
                continue;
            }
            f32 u = sec - f.at;
            Vec2f p = { f.p.x + f.v.x * u, f.p.y + f.v.y * u + 40.0f * u * u };
            u8 a = (u8)(CLAMP(1.0f - u / 1.4f, 0.0f, 1.0f) * 255.0f);
            f32 sz = f.size * (1.0f + u);

            o.Glow(p, sz * 3.0f, 255, 220, 120, (u8)(a / 2));
            o.Quad({ p.x, p.y - sz }, { p.x + sz * 0.6f, p.y }, { p.x, p.y + sz }, { p.x - sz * 0.6f, p.y }, 255, 255,
                   235, a);
        }
        OverlayEnd(&OVERLAY_DISP, play);
    }
    CLOSE_DISPS(play->state.gfxCtx);
}

// Flurry Rush: the world slowed, tinted blue round its edges
static void DrawFlurryTint() {
    PlayState* play = gPlayState;

    if ((play == nullptr) || (sH.slowT <= 0)) {
        return;
    }
    f32 half = OverlayHalfWidth();
    f32 L = 160.0f - half, R = 160.0f + half;
    f32 k = MIN((f32)sH.slowT / 8.0f, 1.0f); // (fading as it ends)
    u8 a = (u8)(GdfTune("hero.flurry_tint", 70.0f) * k);

    OPEN_DISPS(play->state.gfxCtx);
    OverlayTris o = { &OVERLAY_DISP, play->state.gfxCtx };
    OverlayBegin(&OVERLAY_DISP, play->state.gfxCtx, L, R);
    o.Quad({ L - 2.0f, -2.0f }, { R + 2.0f, -2.0f }, { R + 2.0f, 242.0f }, { L - 2.0f, 242.0f }, 60, 110, 255, a);
    // (deeper at the top and bottom)
    o.Quad({ L - 2.0f, -2.0f }, { R + 2.0f, -2.0f }, { R + 2.0f, 30.0f }, { L - 2.0f, 30.0f }, 30, 60, 200, a);
    o.Quad({ L - 2.0f, 210.0f }, { R + 2.0f, 210.0f }, { R + 2.0f, 242.0f }, { L - 2.0f, 242.0f }, 30, 60, 200, a);
    OverlayEnd(&OVERLAY_DISP, play);
    CLOSE_DISPS(play->state.gfxCtx);
}

// ---- Legendary Link Mode unlocked: its pop-up after The End, in the Game Over's window ----
// A texture of words (GanondorfLegendText.h), its colour the letters', its edge's colour dark round them; drawn in
// strips of eight rows (each a load the hardware's texture memory holds)
static void DrawWords(Gfx** gfx, const u8* tex, s32 w, s32 h, s32 x, s32 y, u8 r, u8 g, u8 b, u8 a, u8 er, u8 eg,
                      u8 eb) {
    if (a == 0) {
        return;
    }
    gDPPipeSync((*gfx)++);
    gDPSetCycleType((*gfx)++, G_CYC_1CYCLE);
    gDPSetRenderMode((*gfx)++, G_RM_XLU_SURF, G_RM_XLU_SURF2);
    gDPSetCombineLERP((*gfx)++, PRIMITIVE, ENVIRONMENT, TEXEL0, ENVIRONMENT, TEXEL0, 0, PRIMITIVE, 0, PRIMITIVE,
                      ENVIRONMENT, TEXEL0, ENVIRONMENT, TEXEL0, 0, PRIMITIVE, 0);
    gDPSetPrimColor((*gfx)++, 0, 0, r, g, b, a);
    gDPSetEnvColor((*gfx)++, er, eg, eb, 255);
    for (s32 row = 0; row < h; row += 8) {
        gDPLoadTextureBlock((*gfx)++, &tex[row * w], G_IM_FMT_IA, G_IM_SIZ_8b, w, 8, 0, G_TX_NOMIRROR | G_TX_CLAMP,
                            G_TX_NOMIRROR | G_TX_CLAMP, G_TX_NOMASK, G_TX_NOMASK, G_TX_NOLOD, G_TX_NOLOD);
        gSPTextureRectangle((*gfx)++, x << 2, (y + row) << 2, (x + w) << 2, (y + row + 8) << 2, G_TX_RENDERTILE, 0, 0,
                            1 << 10, 1 << 10);
    }
}

static s32 sPopT = -1;   // frames into the pop-up (-1 none yet, -2 closed)
static s32 sPopClose = 0; // frames into its closing
static s32 sEndUp = 0;   // frames The End has been up

static void DrawLegendPopup() {
    PlayState* play = gPlayState;

    if (play == nullptr) {
        return;
    }
    // The End, up in the castle courtyard (the game's last screen)
    EndTitle* end = nullptr;
    for (Actor* a = play->actorCtx.actorLists[ACTORCAT_ITEMACTION].head; a != nullptr; a = a->next) {
        if ((a->id == ACTOR_END_TITLE) && (a->params != 1) && (a->update != nullptr)) {
            end = (EndTitle*)a;
        }
    }
    if (end == nullptr) {
        sPopT = -1;
        sEndUp = 0;
        sPopClose = 0;
        return;
    }
    if (sPopT == -2) {
        return;
    }
    if (sPopT == -1) {
        if (!GdfLegend_PopupDue()) {
            return;
        }
        if (end->endAlpha >= 200) {
            sEndUp++;
        }
        if (sEndUp < Tune("legend.popup_after", 90.0f, 0, 3000)) {
            return;
        }
        sPopT = 0;
        sPopClose = 0;
        Sfx_PlaySfxCentered(NA_SE_SY_CORRECT_CHIME);
    }
    s32 t = sPopT++;
    if (t == 60) {
        GdfLegend_PopupShown(); // (seen: not again)
    }
    if ((t >= 60) && (sPopClose == 0) &&
        CHECK_BTN_ANY(play->state.input[0].press.button, BTN_A | BTN_B | BTN_START)) {
        sPopClose = 1;
        Sfx_PlaySfxCentered(NA_SE_SY_DECIDE);
    }
    f32 close = 1.0f;
    if (sPopClose > 0) {
        close = 1.0f - (f32)sPopClose / 15.0f;
        if (++sPopClose > 15) {
            sPopT = -2;
            return;
        }
    }
    f32 sec = (f32)t / 20.0f;
    f32 black = Smooth(sec / 0.6f) * close;
    f32 swing = CLAMP((sec - 0.3f) / 0.55f, 0.0f, 1.0f);
    f32 angle = 4.34f + (2.0f * (f32)M_PI - 4.34f) * swing;
    f32 title = Smooth((sec - 0.8f) / 0.8f) * close;
    f32 words = Smooth((sec - 1.4f) / 0.8f) * close;
    f32 half = OverlayHalfWidth();
    f32 L = 160.0f - half, R = 160.0f + half;

    OPEN_DISPS(play->state.gfxCtx);
    OverlayTris o = { &OVERLAY_DISP, play->state.gfxCtx };
    OverlayBegin(&OVERLAY_DISP, play->state.gfxCtx, L, R);
    o.Quad({ L - 2.0f, -2.0f }, { R + 2.0f, -2.0f }, { R + 2.0f, 242.0f }, { L - 2.0f, 242.0f }, 0, 0, 0,
           (u8)(black * 160.0f));
    DrawGameOverPage(&OVERLAY_DISP, o, angle, swing * close, 0.0f);
    OverlayBegin(&OVERLAY_DISP, play->state.gfxCtx, L, R);
    // (gold light behind the words, breathing)
    o.Glow({ 160.0f, 82.0f }, 95.0f + 8.0f * sinf(sec * 3.0f), 255, 220, 120, (u8)(110.0f * title));
    OverlayEnd(&OVERLAY_DISP, play);
    DrawWords(&OVERLAY_DISP, sGdfLegendTitleTex, GDF_LEGENDTITLE_W, GDF_LEGENDTITLE_H,
              (SCREEN_WIDTH - GDF_LEGENDTITLE_W) / 2, 62, 255, 225, 120, (u8)(255.0f * title), 70, 30, 0);
    DrawWords(&OVERLAY_DISP, sGdfLegendPageTex, GDF_LEGENDPAGE_W, GDF_LEGENDPAGE_H,
              (SCREEN_WIDTH - GDF_LEGENDPAGE_W) / 2, 124, 255, 250, 230, (u8)(255.0f * words), 40, 20, 10);
    CLOSE_DISPS(play->state.gfxCtx);
}

// ---- The Legendary Hero: his cape of Light, his float, his speed, his sword's light ----
static Vec3f sHeroShoulderL, sHeroShoulderR, sHeroBladeBase, sHeroBladeTip;
static MtxF sHeroUpper;          // his upper body as drawn (for his armour)
static u8 sHeroLimbs = 0;        // drawn this frame: 1 his left shoulder, 2 his right, 4 his blade in hand, 8 his upper body
static Actor* sHeroActor = nullptr;
static u32 sHeroSeen = 0;        // the last frame he was updated

// His limbs as he's drawn (Player_PostLimbDrawGameplay, through LinkGanonCape_RecordLimb)
extern "C" void GdfHero_CapeLimb(PlayState* play, Player* hero, int limbIndex) {
    static Vec3f zero = { 0.0f, 0.0f, 0.0f };

    if (!GdfHero_Is(&hero->actor) && !GdfLegend_IsPlayer(&hero->actor)) {
        return;
    }
    if (limbIndex == PLAYER_LIMB_UPPER) {
        Matrix_Get(&sHeroUpper);
        sHeroLimbs |= 8;
    } else if (limbIndex == PLAYER_LIMB_L_SHOULDER) {
        Matrix_MultVec3f(&zero, &sHeroShoulderL);
        sHeroLimbs |= 1;
    } else if (limbIndex == PLAYER_LIMB_R_SHOULDER) {
        Matrix_MultVec3f(&zero, &sHeroShoulderR);
        sHeroLimbs |= 2;
    } else if ((limbIndex == PLAYER_LIMB_L_HAND) && ((hero->leftHandType == PLAYER_MODELTYPE_LH_SWORD) ||
                                                     (hero->leftHandType == PLAYER_MODELTYPE_LH_SWORD_2))) {
        // (the blade, from its hilt to its tip, as the game measures it for the sword's trail)
        Vec3f base = { 1200.0f, 400.0f, 0.0f };
        Vec3f tip = { 4800.0f, 400.0f, 0.0f };

        Matrix_MultVec3f(&base, &sHeroBladeBase);
        Matrix_MultVec3f(&tip, &sHeroBladeTip);
        sHeroLimbs |= 4;
    }
}

// The cape is his while he's the Legendary Hero, and here
extern "C" s32 GdfHero_CapeKept(EnGanonMant* cape, PlayState* play) {
    // (Legendary Link Mode: the cape of Light is the player's)
    bool legend = GdfLegend_IsPlayer(cape->actor.parent) && Tune("legend.cape", 1.0f, 0, 1);
    return (sLightHero || legend) && (cape->actor.parent != nullptr) && (cape->actor.parent == sHeroActor) &&
           ((u32)(play->gameplayFrames - sHeroSeen) <= 2);
}

// Hung from his shoulders as they're drawn this frame (as Link's own cape is, LinkGanonCape.cpp), long and light
extern "C" s32 GdfHero_CapePrepare(EnGanonMant* cape, PlayState* play) {
    Player* hero = (Player*)cape->actor.parent;
    u8 recorded = sHeroLimbs;
    // The Fire Mantle's own length, breadth and flare (fire.cape_*), brought down to his size (as Link's own cape is to
    // Ganondorf's: 3.5 to 9.5)
    f32 size = GdfTune("hero.cape_size", 3.5f / 9.5f);
    // (Legendary Link Mode as a child: his size)
    if ((hero != nullptr) && GdfLegend_IsPlayer(&hero->actor) && !LINK_IS_ADULT) {
        size *= GdfTune("legend.child_cape_size", 0.68f);
    }
    f32 jointLength = GdfTune("fire.cape_length", 19.0f) * size;
    f32 width = GdfTune("hero.cape_width", 1.15f);
    f32 backOffset = GdfTune("hero.cape_back", 1.5f);
    f32 s = jointLength / 9.5f;

    sHeroLimbs &= ~3;
    if (((recorded & 3) != 3) || (hero == nullptr)) {
        return false;
    }
    Vec3f right = sHeroShoulderR;
    Vec3f left = sHeroShoulderL;
    f32 dx = left.x - right.x;
    f32 dz = left.z - right.z;
    f32 faceX = Math_SinS(hero->actor.shape.rot.y);
    f32 faceZ = Math_CosS(hero->actor.shape.rot.y);

    if ((-dz * faceX) + (dx * faceZ) < 0.0f) {
        Vec3f tmp = right;
        right = left;
        left = tmp;
        dx = -dx;
        dz = -dz;
    }
    Vec3f mid = { (right.x + left.x) * 0.5f, (right.y + left.y) * 0.5f, (right.z + left.z) * 0.5f };
    right.x = mid.x + (right.x - mid.x) * width;
    right.y = mid.y + (right.y - mid.y) * width;
    right.z = mid.z + (right.z - mid.z) * width;
    left.x = mid.x + (left.x - mid.x) * width;
    left.y = mid.y + (left.y - mid.y) * width;
    left.z = mid.z + (left.z - mid.z) * width;
    f32 len = sqrtf(SQ(dx) + SQ(dz));
    if (len > 0.001f) {
        right.x += dz / len * backOffset;
        right.z += -dx / len * backOffset;
        left.x += dz / len * backOffset;
        left.z += -dx / len * backOffset;
    }
    if (!cape->needsReset && (SQ(mid.x - cape->anchor.x) + SQ(mid.y - cape->anchor.y) + SQ(mid.z - cape->anchor.z) >
                              SQ(250.0f))) {
        cape->needsReset = true; // (he flashed somewhere: Astra, a rescue)
    }
    cape->rightShoulderPos = right;
    cape->leftShoulderPos = left;
    cape->jointLength = jointLength;
    cape->widthScale = GdfTune("fire.cape_width", 1.5f);
    cape->hemFlare = 1.6f * GdfTune("fire.cape_hem_flare", 2.5f) * size;
    cape->gravity = GdfTune("hero.cape_gravity", -1.2f) * s;
    cape->backPush = -3.0f * s;
    cape->backSwayMagnitude = 0.35f * s;
    cape->sideSwayMagnitude = -3.0f * s;
    cape->minDist = 20.0f * s;
    cape->velocityClamp = 6.0f * s;
    cape->minY = (hero->actor.floorHeight > BGCHECK_Y_MIN + 1.0f) ? hero->actor.floorHeight + 0.5f : BGCHECK_Y_MIN;
    cape->actor.world.pos = hero->actor.world.pos;
    cape->actor.world.pos.y += hero->actor.shape.yOffset * hero->actor.scale.y; // (where he floats)
    return true;
}

static void GdfHero_KeepCape(Player* hero, PlayState* play) {
    for (Actor* a = play->actorCtx.actorLists[ACTORCAT_CHEST].head; a != nullptr; a = a->next) {
        if ((a->id == ACTOR_EN_GANON_MANT) && (a->params == HERO_LIGHT_CAPE_PARAMS) && (a->update != nullptr)) {
            return;
        }
    }
    if (!sLightHero || !Tune("hero.cape", 1.0f, 0, 1)) {
        return;
    }
    Actor* cape = Actor_Spawn(&play->actorCtx, play, ACTOR_EN_GANON_MANT, hero->actor.world.pos.x,
                              hero->actor.world.pos.y, hero->actor.world.pos.z, 0, 0, 0, HERO_LIGHT_CAPE_PARAMS);
    if (cape != nullptr) {
        cape->parent = &hero->actor;
        cape->room = -1;
        // (drawn after him: his shoulders are where he's just been drawn)
        Actor_ChangeCategory(play, &play->actorCtx, cape, ACTORCAT_CHEST);
    }
}

extern "C" void GdfHero_AfterUpdate(Player* hero, PlayState* play) {
    sHeroActor = &hero->actor;
    sHeroSeen = play->gameplayFrames;
    // (down and beaten, he's nothing; risen as the Legendary Hero in the turn, his cape and sword are already his)
    bool fighting = sH.fallenT == 0;
    static f32 sHover = 0.0f; // (how high he floats this frame, over whatever else lifts him)
    if (!sLightHero || (!fighting && !sTurn.changed)) {
        sHover = 0.0f;
        return;
    }
    GdfHero_KeepCape(hero, play);
    TauntPose(hero);

    // He floats: borrowed from Ganondorf, a hand's breadth over the floor with a slow bob; and he's really up there:
    // his body's hitbox and where he's targeted rise with him (his sword's and shield's follow his model as it's drawn)
    {
        f32 hover = GdfTune("hero.phase2_hover", 30.0f) +
                    GdfTune("hero.phase2_bob", 6.0f) * sinf((f32)play->gameplayFrames * 0.12f);
        f32 target =
            (sTurn.on || !fighting || (sH.act == HA_FLY) || !Tune("hero.phase2_float", 1.0f, 0, 1)) ? 0.0f : hover;

        Math_ApproachF(&sHover, target, 0.3f, 4.0f);
        hero->actor.shape.yOffset += sHover / hero->actor.scale.y;
        hero->cylinder.dim.pos.y += (s16)sHover;
        hero->actor.focus.pos.y += sHover;
    }

    // His speed: everything he covers on foot, more of it
    if (fighting && (sH.act == HA_NONE) && (hero->actor.bgCheckFlags & BGCHECKFLAG_GROUND) &&
        (hero->actor.speedXZ > 1.0f) && !sTurn.on) {
        bool desperate = hero->actor.colChkInfo.health * 4 <= sH.maxHealth;
        f32 mul = GdfTune("hero.phase2_speed", 1.8f) + (desperate ? GdfTune("hero.phase2_desperate_speed", 0.4f) : 0.0f);
        f32 extra = hero->actor.speedXZ * (mul - 1.0f);
        Vec3f to = hero->actor.world.pos;

        to.x += Math_SinS(hero->actor.world.rot.y) * extra;
        to.z += Math_CosS(hero->actor.world.rot.y) * extra;
        to = ClampToRoom(play, hero->actor.world.pos, to);
        if (FloorAt(play, to, hero->actor.world.pos.y)) {
            hero->actor.world.pos.x = to.x;
            hero->actor.world.pos.z = to.z;
        }
        if ((hero->actor.speedXZ * mul > 12.0f) && ((play->gameplayFrames % 2) == 0)) {
            Vec3f at = hero->actor.world.pos;
            at.y += hero->actor.shape.yOffset * hero->actor.scale.y;
            Sparkles(play, &at, 1, 255, 240, 170); // (a streak of light behind him)
        }
    }

    // The Master Sword, alight: its trail in gold and white, and light running up the blade
    EffectBlure* blure = (EffectBlure*)Effect_GetByIndex(hero->meleeWeaponEffectIndex);
    if (blure != nullptr) {
        blure->p1StartColor = { 255, 255, 235, 255 };
        blure->p2StartColor = { 255, 235, 140, 255 };
        blure->p1EndColor = { 255, 225, 90, 0 };
        blure->p2EndColor = { 255, 200, 60, 0 };
    }
    if ((sHeroLimbs & 4) && ((play->gameplayFrames % (u32)Tune("hero.sword_glow_every", 2.0f, 1, 30)) == 0)) {
        f32 u = Rand_ZeroOne();
        Vec3f at = { sHeroBladeBase.x + (sHeroBladeTip.x - sHeroBladeBase.x) * u,
                     sHeroBladeBase.y + (sHeroBladeTip.y - sHeroBladeBase.y) * u,
                     sHeroBladeBase.z + (sHeroBladeTip.z - sHeroBladeBase.z) * u };
        SparkleAt(play, &at, 255, 235, 150, 700);
    }
    sHeroLimbs &= ~4;
}

// The Legendary Hero's white tunic, set as the game sets a tunic's colour
static void SetLightTunic(PlayState* play) {
    OPEN_DISPS(play->state.gfxCtx);
    gDPSetEnvColor(POLY_OPA_DISP++, (u8)GdfTuneAt("hero.phase2_tunic", 0, 235.0f),
                   (u8)GdfTuneAt("hero.phase2_tunic", 1, 238.0f), (u8)GdfTuneAt("hero.phase2_tunic", 2, 250.0f), 0);
    CLOSE_DISPS(play->state.gfxCtx);
}

// ---- Legendary Link Mode (GanondorfLegendLink.cpp): the Legendary Hero's look, on the player ----
// After his update: the cape of Light kept on him, his sword's trail in gold and white, light running up his blade
extern "C" void GdfHero_LegendLook(Player* player, PlayState* play) {
    sHeroActor = &player->actor;
    sHeroSeen = play->gameplayFrames;
    if (Tune("legend.cape", 1.0f, 0, 1)) {
        bool other = false; // (Link's own cape, Ganondorf's, any other: only one of these capes can be at once)
        bool mine = false;
        for (s32 cat = 0; cat < ACTORCAT_MAX; cat++) {
            for (Actor* a = play->actorCtx.actorLists[cat].head; a != nullptr; a = a->next) {
                if ((a->id == ACTOR_EN_GANON_MANT) && (a->update != nullptr)) {
                    if (a->params == HERO_LIGHT_CAPE_PARAMS) {
                        mine = true;
                    } else {
                        other = true;
                    }
                }
            }
        }
        if (!mine && !other) {
            Actor* cape = Actor_Spawn(&play->actorCtx, play, ACTOR_EN_GANON_MANT, player->actor.world.pos.x,
                                      player->actor.world.pos.y, player->actor.world.pos.z, 0, 0, 0,
                                      HERO_LIGHT_CAPE_PARAMS);
            if (cape != nullptr) {
                cape->parent = &player->actor;
                cape->room = -1;
                // (drawn after him: his shoulders are where he's just been drawn)
                Actor_ChangeCategory(play, &play->actorCtx, cape, ACTORCAT_CHEST);
            }
        }
    }
    EffectBlure* blure = (EffectBlure*)Effect_GetByIndex(player->meleeWeaponEffectIndex);
    if ((blure != nullptr) && Tune("legend.sword_light", 1.0f, 0, 1)) {
        blure->p1StartColor = { 255, 255, 235, 255 };
        blure->p2StartColor = { 255, 235, 140, 255 };
        blure->p1EndColor = { 255, 225, 90, 0 };
        blure->p2EndColor = { 255, 200, 60, 0 };
    }
    if ((sHeroLimbs & 4) && Tune("legend.sword_light", 1.0f, 0, 1) &&
        ((play->gameplayFrames % (u32)Tune("hero.sword_glow_every", 2.0f, 1, 30)) == 0)) {
        f32 u = Rand_ZeroOne();
        Vec3f at = { sHeroBladeBase.x + (sHeroBladeTip.x - sHeroBladeBase.x) * u,
                     sHeroBladeBase.y + (sHeroBladeTip.y - sHeroBladeBase.y) * u,
                     sHeroBladeBase.z + (sHeroBladeTip.z - sHeroBladeBase.z) * u };
        SparkleAt(play, &at, 255, 235, 150, 700);
    }
    sHeroLimbs &= ~4;
}

// Player_Draw, before he's drawn: the Light Arrow's gold about him, breathing (blazing, his Light Aura up)
extern "C" s32 GdfHero_LegendFog(PlayState* play, Player* player) {
    if (!GdfLegend_IsPlayer(&player->actor) || !Tune("legend.glow", 1.0f, 0, 1)) {
        return false;
    }
    OPEN_DISPS(play->state.gfxCtx);
    POLY_OPA_DISP = Gfx_SetFog2(POLY_OPA_DISP, 255, 235, 150, 0, 0,
                                (GdfLegend_AuraGlow() ? 3600 : 4600) -
                                    (s32)(Math_CosS((s16)(play->gameplayFrames * 0x400)) * 500.0f));
    CLOSE_DISPS(play->state.gfxCtx);
    return true;
}

// Player_Draw, after he's drawn: his armour over his white tunic (on a child, brought down to his size)
extern "C" void GdfHero_LegendArmor(PlayState* play, Player* player) {
    if (!GdfLegend_IsPlayer(&player->actor)) {
        return;
    }
    if ((sHeroLimbs & 8) && Tune("legend.armor", 1.0f, 0, 1) && (player->unk_6AD == 0)) { // (not in first person)
        MtxF upper = sHeroUpper;
        if (!LINK_IS_ADULT) {
            f32 k = GdfTune("legend.child_armor_scale", 0.72f);
            Matrix_Push();
            Matrix_Put(&sHeroUpper);
            Matrix_Scale(k, k, k, MTXMODE_APPLY);
            Matrix_Get(&upper);
            Matrix_Pop();
        }
        BossGanon_Player_DrawHeroArmor(play, &upper);
    }
    sHeroLimbs &= ~8;
}

namespace {

// A frame of it, from the Hero's update (true while it runs: he's the scene's, not the fight's)
bool IntroFrame(PlayState* play, Player* hero, Input* input) {
    if (!sIntro.active) {
        return false;
    }
    Player* player = GET_PLAYER(play);
    s16 t = sIntro.t++;
    s16 hold = (s16)Tune("hero.intro_hold", 50.0f, 0, 400);

    hero->stateFlags3 |= PLAYER_STATE3_PAUSE_ACTION_FUNC;
    hero->linearVelocity = 0.0f;
    input->cur.button = input->press.button = input->rel.button = 0;
    input->cur.stick_x = input->cur.stick_y = 0;
    LinkAnimation_Update(play, &hero->skelAnime);

    // The Hero: up the carpet toward the organ, then stands ready
    f32 stopZ = GdfTune("hero.intro_stop_z", 90.0f);
    hero->actor.shape.rot.y = hero->actor.world.rot.y = hero->yaw = (s16)0x8000;
    if (sIntro.reachT < 0) {
        // (walking: kept in his walk, whatever his own update would put him in, and on the floor)
        if ((t == 0) || (hero->skelAnime.animation != sIntro.anim)) {
            Anim(play, hero, gPlayerAnim_link_normal_walk, true, (t == 0) ? 0.0f : -3.0f);
            sIntro.anim = hero->skelAnime.animation;
        }
        hero->actor.world.pos.z -= GdfTune("hero.intro_walk_speed", 3.0f);
        if (hero->actor.world.pos.z <= stopZ) {
            hero->actor.world.pos.z = stopZ;
            sIntro.reachT = t;
            Anim(play, hero, gPlayerAnim_link_fighter_wait_long, true, -8.0f);
            sIntro.anim = hero->skelAnime.animation;
            Audio_PlayActorSound2(&hero->actor, NA_SE_VO_LI_SWORD_L);
            ShowTitleCard(play);
        }
    } else if (hero->skelAnime.animation != sIntro.anim) {
        Anim(play, hero, gPlayerAnim_link_fighter_wait_long, true, -3.0f);
        sIntro.anim = hero->skelAnime.animation;
    }
    // (held level with the room's floor, as the game holds Link in its own intro: the floor under the top of the
    // stairs, where he comes in, isn't the room's)
    hero->actor.world.pos.y = GdfTune("hero.intro_y", 0.0f);
    hero->actor.velocity.y = 0.0f;
    hero->actor.bgCheckFlags |= BGCHECKFLAG_GROUND;
    hero->actor.home.pos = hero->actor.world.pos;

    // Ganondorf: playing; stopping; standing up; rising into the middle, laughing
    s16 since = (sIntro.reachT < 0) ? -1 : (s16)(t - sIntro.reachT);
    s32 phase = (since < hold) ? 0 : (since < hold + 25) ? 1 : (since < hold + 60) ? 2 : 3;
    s16 rise = (s16)Tune("hero.intro_rise_frames", 60.0f, 10, 400);
    Vec3f linkAt = sIntro.linkFrom;

    if (phase < 3) {
        BossGanon_Player_HeroIntroSet(play, phase);
    } else {
        f32 k = CLAMP((f32)(since - hold - 60) / (f32)rise, 0.0f, 1.0f);

        if (since == hold + 60) {
            BossGanon_Player_HeroIntroSet(play, 3); // (the laugh)
            PlayAsGanondorf_StartLevitating();
        }
        k = k * k * (3.0f - 2.0f * k);
        linkAt.x = sIntro.linkFrom.x + (sIntro.linkTo.x - sIntro.linkFrom.x) * k;
        linkAt.y = sIntro.linkFrom.y + (sIntro.linkTo.y - sIntro.linkFrom.y) * k;
        linkAt.z = sIntro.linkFrom.z + (sIntro.linkTo.z - sIntro.linkFrom.z) * k;
    }
    player->actor.world.pos = linkAt;
    player->actor.prevPos = linkAt;
    player->actor.velocity.y = 0.0f;
    player->linearVelocity = 0.0f;
    // (his facing at the organ, as the game's own intro has it: the organ animations turn him to the keys)
    player->actor.shape.rot.y = player->actor.world.rot.y =
        (phase < 3) ? (s16)GdfTune("hero.intro_organ_yaw", 0.0f) : (s16)0;

    // The camera
    if (sIntro.cam == 0) {
        sIntro.cam = Play_CreateSubCamera(play);
        if (sIntro.cam != 0) {
            Play_ChangeCameraStatus(play, CAM_ID_MAIN, CAM_STAT_WAIT);
            Play_ChangeCameraStatus(play, sIntro.cam, CAM_STAT_ACTIVE);
        }
    }
    if (sIntro.cam != 0) {
        Vec3f eye, at;

        if (phase < 3) {
            // From beside his head, between him and the keys (the keys start at z -373: further in is inside the organ),
            // turned on the Hero over his shoulder
            eye = TuneVec("hero.intro_eye", -60.0f, 215.0f, -355.0f);
            at = hero->actor.world.pos;
            at.y += 45.0f;
        } else {
            // From over the Hero's shoulder, up at Ganondorf rising
            eye = hero->actor.world.pos;
            eye.x += 55.0f;
            eye.y += 60.0f;
            eye.z += 120.0f;
            at = linkAt;
            at.y += 110.0f;
        }
        Play_CameraSetAtEye(play, sIntro.cam, &at, &eye);
        Play_CameraSetFov(play, sIntro.cam, 60.0f);
    }

    if ((phase == 3) && (since >= hold + 60 + rise + 15)) {
        EndIntro(play);
    }
    return true;
}

void SpawnPendingHero() {
    PlayState* play = gPlayState;

    if ((play == nullptr) || (sPendingScene < 0)) {
        return;
    }
    if ((play->transitionTrigger != TRANS_TRIGGER_OFF) || (play->transitionMode != TRANS_MODE_OFF)) {
        return; // (on the way there)
    }
    if (play->sceneNum != sPendingScene) {
        sPendingScene = -1; // (gone before he came)
        sArenaHero = false;
        return;
    }
    sPendingScene = -1;
    if (sArenaHero) {
        // The Light arena: he stands across from Ganondorf, and the fight is on
        sArenaHero = false;
        Actor* hero = Actor_Spawn(&play->actorCtx, play, ACTOR_EN_TORCH2, GdfTuneAt("arena.hero_start", 0, 0.0f),
                                  GdfTuneAt("arena.hero_start", 1, 20.0f), GdfTuneAt("arena.hero_start", 2, -900.0f),
                                  0, 0, 0, GDF_HERO_PARAMS);
        if (hero != nullptr) {
            sIntro.finished = true;
            if (!sTurn.on) {
                ShowTitleCard(play, true); // (straight here, from Malon's menu: no turn, just his card)
            }
        }
        return;
    }
    bool intro = Tune("hero.intro", 1.0f, 0, 1) != 0;
    Actor* hero = Actor_Spawn(&play->actorCtx, play, ACTOR_EN_TORCH2, 0.0f, 0.0f,
                              intro ? GdfTune("hero.intro_from_z", 430.0f) : GdfTune("hero.start_z", -150.0f), 0,
                              intro ? (s16)0x8000 : (s16)0, 0, GDF_HERO_PARAMS);
    if ((hero != nullptr) && intro) {
        StartIntro(play);
    }
}

void RegisterHeroLink() {
    REGISTER_VB_SHOULD(VB_SPAWN_ACTOR_ENTRY, { OnSpawnEntry(should, args); });
    // The Legendary Hero's tunic: white
    REGISTER_VB_SHOULD(VB_APPLY_TUNIC_COLOR, {
        Actor* actor = va_arg(args, Actor*);
        if (*should && (gPlayState != nullptr) &&
            ((sLightHero && GdfHero_Is(actor)) || (GdfLegend_IsPlayer(actor) && Tune("legend.tunic", 1.0f, 0, 1)))) {
            SetLightTunic(gPlayState);
            *should = false;
        }
    });
    GameInteractor::Instance->RegisterGameHook<GameInteractor::OnPlayDrawEnd>([]() {
        DrawTurnOverlay();
        DrawFlurryTint();
        DrawLegendPopup();
    });
    GameInteractor::Instance->RegisterGameHook<GameInteractor::OnSceneInit>([](int16_t scene) {
        ResetState();
        sFightStarted = false;
        sOrganFading = false;
        gGdfHeroOrganAlpha = 255;
        BossGanon_Player_ResetHeroStates(); // (no stun or shock from the last fight carried into this area)
        if ((scene != SCENE_GANONDORF_BOSS) && (scene != SCENE_SASATEST)) {
            gGdfHeroFromMalon = false;
            sArenaHero = false;
        }
        sIntro = HeroIntro(); // (its camera went with the old scene)
        sTurn.cam = 0;
        ClearProjectiles();
        sTurn.quake = -1;
        if ((scene != SCENE_GANONDORF_BOSS) && (scene != SCENE_SASATEST)) {
            sTurn = Turn();
            sLightHero = false;
            sFairFight = false;
        }
    });
    GameInteractor::Instance->RegisterGameHook<GameInteractor::OnPlayerUpdate>([]() {
        SpawnPendingHero();
        if (gPlayState != nullptr) {
            TurnUpdate(gPlayState);
            // Phase 2's music, kept from here too: the Hero's own update stops while Ganondorf holds him (the grab),
            // and the music, not kept, faded out and started again from its intro
            if (GdfArena_Active() && sFightStarted && (sH.fallenT == 0) && (gPlayState->sceneNum == SCENE_SASATEST)) {
                GanondorfBossMusic_Keep("phase2");
            }
        }
        // (the intro can't outlive him: if he's gone, or it runs far too long, it ends and the fight is on)
        static s32 sIntroFrames = 0;
        PlayState* play = gPlayState;

        if (!sIntro.active || (play == nullptr)) {
            sIntroFrames = 0;
            return;
        }
        sIntroFrames++;
        if (((sIntroFrames > 30) && ((u32)(play->gameplayFrames - sH.seenFrame) > 20)) ||
            (sIntroFrames > Tune("hero.intro_max", 900.0f, 100, 5000))) {
            sIntroFrames = 0;
            EndIntro(play);
        }
    });
}

RegisterShipInitFunc initFunc(RegisterHeroLink, {});

} // namespace

// The Light arena (GanondorfLightArena.cpp): the Hero is to be waiting there
void GdfHero_ArenaArrival(s32 withHero) {
    if (withHero) {
        sPendingScene = SCENE_SASATEST;
        sArenaHero = true;
        sLightHero = true; // (the arena is phase 2's: the Legendary Hero)
        sFairFight = false; // (straight to phase 2: not the whole fight)
    }
}

extern "C" s32 GdfHero_Is(Actor* actor) {
    return (actor != nullptr) && (actor->id == ACTOR_EN_TORCH2) && (actor->params == GDF_HERO_PARAMS);
}

// The victory scene's own camera: left as it's set (not raised for young Ganondorf's cutscene framing)
extern "C" s32 GdfHero_OwnCamera(s16 camId) {
    return sVic.on && (sVic.cam != 0) && (camId == sVic.cam);
}

extern "C" void GdfHero_Init(Player* hero, PlayState* play) {
    ResetState();
    sVic = Victory();
    sH.maxHealth = sLightHero ? (u8)Tune("hero.phase2_health", 64.0f, 1, 255) : (u8)Tune("hero.health", 48.0f, 1, 255);
    sH.potions = (s8)Tune("hero.potions", 2.0f, 0, 9);
    sH.fairy = Tune("hero.fairy", 1.0f, 0, 1) != 0;
    // (Malon's quick test of the victory scene: one blow from the end, no potions, no fairy)
    if (gGdfVictoryTest && sLightHero) {
        sH.maxHealth = 1;
        sH.potions = 0;
        sH.fairy = false;
        sH.nayruUsed = true;
    }
    hero->currentShield = PLAYER_SHIELD_MIRROR;
    hero->currentTunic = PLAYER_TUNIC_KOKIRI;
    hero->currentBoots = PLAYER_BOOTS_KOKIRI;
    HeroModelGroup(hero, PLAYER_MODELGROUP_SWORD_AND_SHIELD);
    hero->actor.colChkInfo.health = sH.maxHealth;
    hero->meleeWeaponQuads[0].info.toucher.damage = hero->meleeWeaponQuads[1].info.toucher.damage =
        (u8)Tune("hero.sword_damage", 8.0f, 0, 255);
    hero->actor.shape.rot.y = hero->actor.world.rot.y = 0;
    hero->actor.naviEnemyId = 0xFF; // (not Dark Link's)
}

// Struck (and not killed): he's back to the fight once he's back on his feet. (Dark Link sinks into the floor and
// comes up elsewhere: not the Hero)
extern "C" s32 GdfHero_Recovered(Player* hero) {
    return !(hero->stateFlags1 & PLAYER_STATE1_DAMAGED) && (hero->actor.bgCheckFlags & BGCHECKFLAG_GROUND) &&
           (hero->knockbackType == 0);
}

extern "C" s32 GdfHero_Engages(Player* hero, PlayState* play) {
    if (sTurn.on) {
        return false; // (phase 2's turn still on: he waits for the music)
    }
    // (straight from his intro: the fight is on, wherever he stands)
    if (!sIntro.finished && (hero->actor.xzDistToPlayer > GdfTune("hero.notice_range", 520.0f))) {
        return false;
    }
    StartFight();
    Audio_PlayActorSound2(&hero->actor, NA_SE_VO_LI_SWORD_L);
    return true;
}

extern "C" u16 GdfHero_Music(void) {
    return (u16)Tune("hero.music", (f32)NA_BGM_GANONDORF_BOSS, 0, 0x7F);
}

extern "C" void GdfHero_Brain(Player* hero, PlayState* play, Input* input, u8 attacking) {
    sH.seenFrame = play->gameplayFrames;
    // Phase 2's own music, the player's (ganondorf_songs/hero/phase2_intro and phase2_loop), while the fight is on in
    // the Light arena; without the files, the game's own
    if (GdfArena_Active() && sFightStarted && (sH.fallenT == 0)) {
        GanondorfBossMusic_Keep("phase2");
    }
    if (sOrganFading && (gGdfHeroOrganAlpha > 0)) {
        gGdfHeroOrganAlpha = (u8)MAX((s32)gGdfHeroOrganAlpha - (s32)Tune("hero.organ_fade", 5.0f, 1, 255), 0);
    }
    // Z-targeting him holds: a long reach (he keeps to the arena's edge while Ganondorf is aloft), and no dropping the
    // lock when he's struck or leaps as Dark Link did; only when he falls for good
    hero->actor.targetMode = (u8)Tune("hero.target_mode", 4, 0, 9);
    if ((sH.fallenT == 0) && (hero->actor.colChkInfo.health > 0)) {
        hero->actor.flags |= ACTOR_FLAG_ATTENTION_ENABLED;
    }
    if (IntroFrame(play, hero, input)) {
        return;
    }
    // Phase 2's turn, in the arena: he stands, facing Ganondorf, in his light, till the fight
    if (sTurn.on && (sH.fallenT == 0)) {
        input->cur.button = input->press.button = input->rel.button = 0;
        input->cur.stick_x = input->cur.stick_y = 0;
        hero->actor.shape.rot.y = hero->actor.world.rot.y = hero->yaw = hero->actor.yawTowardsPlayer;
        if ((play->gameplayFrames % 2) == 0) {
            Vec3f at = hero->actor.world.pos;
            at.y += 50.0f;
            Sparkles(play, &at, 1, 255, 240, 170);
        }
        return;
    }
    if (sLightHero && (sH.fallenT == 0) && ((play->gameplayFrames % 5) == 0)) {
        Vec3f at = hero->actor.world.pos;
        at.y += 40.0f;
        Sparkles(play, &at, 1, 255, 240, 170); // (his light about him)
    }
    sH.closeT = (hero->actor.xzDistToPlayer < 150.0f) ? (s16)MIN(sH.closeT + 1, 3000) : 0;
    sH.engaged = attacking && (sH.fallenT == 0);
    if (sH.stunT > 0) {
        sH.stunT--;
    }
    // (down with the Light Arrow's light on him: his window lasts until he's up again)
    if (BossGanon_Player_LightStunned()) {
        sH.stunT = MAX(sH.stunT, 1);
    }
    if (sH.shockT > 0) {
        sH.shockT--;
    }
    // Never lost over the edge: on his feet, where he stands is noted; fallen far below it, he's put back (in a flash)
    bool tower = (play->sceneNum == SCENE_GANONDORF_BOSS);
    bool grounded = (hero->actor.bgCheckFlags & BGCHECKFLAG_GROUND) && (hero->actor.floorHeight > (BGCHECK_Y_MIN + 1.0f));

    if (sH.climbCd > 0) {
        sH.climbCd--;
    }
    if (tower && grounded && (sH.act != HA_CLIMB)) {
        // (the tower's floor: the highest he's stood on; fallen through it to the floor below, he climbs back up the
        // middle pillar)
        if (hero->actor.world.pos.y > sH.topY) {
            sH.topY = hero->actor.world.pos.y;
        } else if ((hero->actor.world.pos.y < sH.topY - GdfTune("tower.fall_drop", 150.0f)) && (sH.act == HA_NONE) &&
                   (sH.climbCd == 0) &&
                   (sH.fallenT == 0) && (hero->knockbackType == 0) && Tune("tower.climb", 1.0f, 0, 1)) {
            StartAct(play, hero, HA_CLIMB);
        }
    }
    if (grounded) {
        sH.safe = hero->actor.world.pos;
        sH.safeOk = true;
    } else if (sH.safeOk && (sH.act != HA_HOOK) && (sH.act != HA_CLIMB) && !sVic.on && (sH.fallenT == 0) &&
               !(tower && (hero->actor.world.pos.y > sH.topY - GdfTune("tower.abyss", 1500.0f))) &&
               (hero->actor.world.pos.y < sH.safe.y - GdfTune("hero.rescue_drop", 300.0f))) {
        Vec3f at = sH.safe;

        hero->actor.world.pos = hero->actor.prevPos = sH.safe;
        hero->actor.velocity.y = 0.0f;
        hero->linearVelocity = 0.0f;
        Sparkles(play, &at, 12, 255, 255, 170);
        Audio_PlayActorSound2(&hero->actor, NA_SE_EV_FAIRY_DASH);
    }
    if ((sH.din != nullptr) && !ActorStillThere(play, sH.din, ACTORCAT_ITEMACTION, ACTOR_MAGIC_FIRE)) {
        sH.din = nullptr;
    }
    if ((sH.specialCd > 0) && (sH.act == HA_NONE)) {
        sH.specialCd--;
    }
    if (sH.bindT > 0) {
        sH.bindT--;
    }
    if ((sH.flyCd > 0) && (sH.act == HA_NONE)) {
        sH.flyCd--;
    }
    LightAura(play, hero);
    FlurrySlow(play);
    Duel(play, hero);
    PoundBlow(play, hero);
    // His sword on Ganon's tail: counted once a swing (enough of them stun him)
    {
        static bool sCounted = false;
        Vec3f tail;

        if (hero->meleeWeaponState == 0) {
            sCounted = false;
        } else if (!sCounted && PlayAsGanondorf_GanonTailOnly(play) && BossGanon2_Player_TailPos(&tail)) {
            Vec3f blade = AheadOf(hero, 35.0f, 45.0f);

            if ((Math_Vec3f_DistXZ(&blade, &tail) < GdfTune("ganon.tail_reach", 110.0f)) &&
                (fabsf(blade.y - tail.y) < 160.0f)) {
                sCounted = true;
                BossGanon2_Player_TailStruck(play);
                EffectSsHitMark_SpawnFixedScale(play, 0, &tail);
                Audio_PlayActorSound2(&hero->actor, NA_SE_IT_SWORD_STRIKE);
            }
        }
    }
    if ((sH.flurryCd > 0) && (sH.act == HA_NONE)) {
        sH.flurryCd--;
    }
    UpdateProjectiles(play, hero);
    LightArrowsReach(play);
    if (sH.nayru > 0) {
        sH.nayru--;
        if ((sH.nayru % 5) == 0) {
            Vec3f at = hero->actor.world.pos;
            Sparkles(play, &at, 1, 60, 120, 255);
        }
    }
    if (sH.cooldown > 0) {
        sH.cooldown--;
    }
    if (sH.dinCd > 0) {
        sH.dinCd--;
    }
    if (sH.jumpCd > 0) {
        sH.jumpCd--;
    }
    if (sH.fallenT > 0) {
        return;
    }
    if (Tennis(play, hero, input, attacking)) {
        return;
    }
    // Flurry Rush: Ganondorf starts a swing at him up close; the Legendary Hero dodges it at the last moment and the
    // world slows for his rush (dropping whatever he was doing, unless it's an art of its own)
    {
        bool swing = BossGanon_Player_MeleeAttacking();

        if (swing && !sH.foeSwung && sLightHero && attacking && ((sH.act == HA_NONE) || (sH.act < HA_ASTRA)) &&
            (sH.flurryCd == 0) && (hero->knockbackType == 0) && Tune("hero.flurry", 1.0f, 0, 1) &&
            (hero->actor.xzDistToPlayer < GdfTune("hero.flurry_range", 220.0f)) && !GanondorfAloft() &&
            (Rand_ZeroOne() < GdfTune("hero.flurry_chance", 0.7f))) {
            if (sH.act != HA_NONE) {
                EndAct(play, hero);
            }
            sH.flurryCd = (s16)Tune("hero.flurry_wait", 120.0f, 0, 5000);
            StartAct(play, hero, HA_FLURRY);
        } else if (swing && !sH.foeSwung && attacking) {
            DuelGuard(hero);
        }
        sH.foeSwung = swing;
    }
    if (sH.act != HA_NONE) {
        // Struck (or the fight paused): he lets it go
        if (!attacking || (hero->knockbackType != 0) || (hero->stateFlags2 & PLAYER_STATE2_FROZEN)) {
            EndAct(play, hero);
            return;
        }
        RunAct(play, hero, input);
        return;
    }
    if (!attacking) {
        return;
    }

    // (free to act: on his feet, not mid-swing, not knocked back. Not waiting out his flash after a hit: that kept him
    // standing still right in front of Ganondorf, struck again and again by his Dark Aura or his body)
    bool ready = (hero->actor.bgCheckFlags & BGCHECKFLAG_GROUND) && (hero->meleeWeaponState == 0) &&
                 (hero->knockbackType == 0) &&
                 !(hero->stateFlags1 & (PLAYER_STATE1_DAMAGED | PLAYER_STATE1_IN_CUTSCENE)) &&
                 !(hero->stateFlags2 & PLAYER_STATE2_FROZEN) && !(hero->stateFlags3 & PLAYER_STATE3_PAUSE_ACTION_FUNC) &&
                 (sH.spin == 0);
    f32 d = hero->actor.xzDistToPlayer;
    s32 hp = hero->actor.colChkInfo.health;

    // (Ganon's form: his tail or nothing; none of his arts, his bow or his bombs till he's down)
    bool ganonTail = PlayAsGanondorf_GanonTailOnly(play) != 0;

    if (ready && !ganonTail) {
        if ((hp * 4 <= sH.maxHealth) && (sH.potions > 0) && (d > 200.0f)) {
            StartAct(play, hero, HA_DRINK);
            RunAct(play, hero, input);
            return;
        }
        if ((hp * 2 <= sH.maxHealth) && !sH.nayruUsed && Tune("hero.nayru", 1.0f, 0, 1)) {
            StartAct(play, hero, HA_NAYRU);
            RunAct(play, hero, input);
            return;
        }
        if ((d < 150.0f) && (sH.dinCd == 0) && Tune("hero.din", 1.0f, 0, 1) && !GanondorfAloft() &&
            (sH.closeT >= Tune("hero.din_crowded", 75.0f, 0, 2000)) &&
            (Rand_ZeroOne() < GdfTune("hero.din_chance", 0.006f))) {
            StartAct(play, hero, HA_DIN);
            RunAct(play, hero, input);
            return;
        }
        // Back Slice, as the answer to his cape held up in front: round to his back
        if (sLightHero && PlayAsGanondorf_IsCapeShielding() && !GanondorfAloft() && (d < 260.0f) &&
            (sH.specialCd == 0) && Tune("hero.backslice", 1.0f, 0, 1) &&
            (Rand_ZeroOne() < GdfTune("hero.backslice_counter_chance", 0.08f))) {
            StartAct(play, hero, HA_BACKSLICE);
            RunAct(play, hero, input);
            return;
        }
        // The Legendary Hero: Ganondorf up in the air? Up after him (Ganondorf's own levitation, borrowed)
        if (sLightHero && GanondorfAloft() && (sH.flyCd == 0) && (sH.shockT == 0) && Tune("hero.fly", 1.0f, 0, 1) &&
            (Rand_ZeroOne() < GdfTune("hero.fly_chance", 0.25f))) {
            StartAct(play, hero, HA_FLY);
            RunAct(play, hero, input);
            return;
        }
        // Ganondorf hangs shocked by his own light: his chance. The Light Arrow, at once
        if ((sH.shockT > 0) && Tune("hero.bow", 1.0f, 0, 1)) {
            StartAct(play, hero, HA_BOW);
            RunAct(play, hero, input);
            return;
        }
        // His own arts, now and then: the Longshot up to Ganondorf aloft, the sword's beam from afar, and the four-fold
        // thrust when he stands on the floor
        if ((sH.specialCd == 0) && (sH.stunT == 0) && (sH.shockT == 0) && Tune("hero.specials", 1.0f, 0, 1)) {
            u8 art = HA_NONE;
            f32 p2 = GdfTune("hero.phase2_special_chance", 0.08f) *
                     ((hp * 4 <= sH.maxHealth) ? GdfTune("hero.phase2_desperate_rate", 1.5f) : 1.0f);

            if (sLightHero && (Rand_ZeroOne() < p2)) {
                // The Legendary Hero: any of his arts, the ones that bring Ganondorf down the likeliest while he's up
                u8 pick[32];
                s32 n = 0;
                bool aloft = GanondorfAloft();
                bool floorThere = FloorAt(play, GET_PLAYER(play)->actor.world.pos, hero->actor.world.pos.y);

                if (Tune("hero.astra", 1.0f, 0, 1) && (d < 800.0f)) {
                    pick[n++] = HA_ASTRA;
                    if (aloft) {
                        pick[n++] = HA_ASTRA;
                    }
                }
                if (Tune("hero.aether", 1.0f, 0, 1) && floorThere && (d < 700.0f)) {
                    pick[n++] = HA_AETHER;
                    if (aloft) {
                        pick[n++] = HA_AETHER;
                    }
                }
                if (Tune("hero.bind", 1.0f, 0, 1) && (sH.bindT == 0) && aloft) {
                    pick[n++] = HA_BIND;
                }
                if (aloft && (d > 200.0f) && (d < GdfTune("hero.hook_range", 900.0f)) && floorThere) {
                    pick[n++] = HA_HOOK;
                }
                if (!aloft && (d > 150.0f) && (d < 450.0f)) {
                    pick[n++] = HA_RUSH;
                }
                if (d > 220.0f) {
                    pick[n++] = HA_BEAM;
                }
                if (Tune("hero.chus", 1.0f, 0, 1) && (d > 200.0f)) {
                    pick[n++] = HA_CHUS;
                }
                if (Tune("hero.hammer", 1.0f, 0, 1) && (d > 150.0f)) {
                    pick[n++] = HA_HAMMER;
                }
                // (his sword arts: over Ganondorf's head, round to his back, the sheathed blade waiting for him)
                if (Tune("hero.helm", 1.0f, 0, 1) && !aloft && (d < 220.0f)) {
                    pick[n++] = HA_HELM;
                }
                if (Tune("hero.backslice", 1.0f, 0, 1) && !aloft && (d < 300.0f)) {
                    pick[n++] = HA_BACKSLICE;
                    if (PlayAsGanondorf_IsCapeShielding()) {
                        pick[n++] = HA_BACKSLICE;
                        pick[n++] = HA_BACKSLICE;
                    }
                }
                if (Tune("hero.mortal", 1.0f, 0, 1) && !aloft && (d > 100.0f) && (d < 600.0f)) {
                    // (more than one ticket in the draw: it's his rarest art otherwise)
                    for (s32 w = Tune("hero.mortal_weight", 4.0f, 1, 8); (w > 0) && (n < ARRAY_COUNT(pick)); w--) {
                        pick[n++] = HA_MORTAL;
                    }
                }
                if (n > 0) {
                    art = pick[(s32)Rand_ZeroFloat((f32)n - 0.01f)];
                }
            } else if (sLightHero) {
                // (not this frame)
            } else if (GanondorfAloft()) {
                if ((d > 200.0f) && (d < GdfTune("hero.hook_range", 900.0f)) &&
                    FloorAt(play, GET_PLAYER(play)->actor.world.pos, hero->actor.world.pos.y) &&
                    (Rand_ZeroOne() < GdfTune("hero.hook_chance", 0.006f))) {
                    art = HA_HOOK;
                } else if ((d > 220.0f) && (Rand_ZeroOne() < GdfTune("hero.beam_chance", 0.004f))) {
                    art = HA_BEAM;
                }
            } else if ((d > 150.0f) && (d < 450.0f) && (Rand_ZeroOne() < GdfTune("hero.rush_chance", 0.006f))) {
                art = HA_RUSH;
            } else if ((d > 260.0f) && (Rand_ZeroOne() < GdfTune("hero.beam_chance", 0.004f))) {
                art = HA_BEAM;
            }
            if (art != HA_NONE) {
                StartAct(play, hero, art);
                RunAct(play, hero, input);
                return;
            }
        }
        if ((d > GdfTune("hero.ranged_from", 300.0f)) && (sH.cooldown == 0)) {
            bool bomb = (d < 650.0f) && Tune("hero.bombs", 1.0f, 0, 1) && !GanondorfAloft() && (Rand_ZeroOne() < 0.4f);
            if (bomb || Tune("hero.bow", 1.0f, 0, 1)) {
                StartAct(play, hero, bomb ? HA_BOMB : HA_BOW);
                RunAct(play, hero, input);
                return;
            }
        }
    }
    if (GanondorfAloft()) {
        sH.melee = 0;
        KeepToEdge(play, hero, input);
        return;
    }
    // Ganondorf on the floor: the Hero fights him himself. (Dark Link's own fencing is made for a foe his own size: it
    // backflips away whenever it's within 70 and only swings with the foe facing it, so against Ganondorf it ran up and
    // back and hardly struck.) In to his sword's reach, a combo of two to four slashes, a step round to one side, and in
    // again
    {
        f32 reach = GdfTune("hero.sword_range", 100.0f);

        // (none of Dark Link's own buttons: no backflips, no guard; Z held, facing him)
        if (sH.spin == 0) {
            input->cur.button = BTN_Z;
            input->press.button = 0;
        }
        hero->actor.shape.rot.y = hero->actor.yawTowardsPlayer;
        Vec3f tail;
        if (ganonTail && BossGanon2_Player_TailPos(&tail) && (sH.spin == 0)) {
            // Ganon: only his tail can be hurt. He has to work for it: round Ganon's side (not through his sword),
            // a swing or two at it, then back off and wait; Ganon's own attacks drive him away
            Actor* ganon = PlayAsGanondorf_GanonActor(play);
            Vec3f* at = &hero->actor.world.pos;
            Vec3f gpos = (ganon != nullptr) ? ganon->world.pos : GET_PLAYER(play)->actor.world.pos;
            s16 gface = (ganon != nullptr) ? ganon->shape.rot.y : GET_PLAYER(play)->actor.shape.rot.y;
            f32 dg = Math_Vec3f_DistXZ(at, &gpos);
            s16 yg = Math_Vec3f_Yaw(&gpos, at); // (from Ganon to him)
            s16 off = (s16)(yg - gface);        // 0: right in front of Ganon
            f32 keep = GdfTune("ganon.tail_wait_range", 320.0f);
            f32 run = GdfTune("ganon.tail_run", 90.0f);

            input->cur.button = 0;
            sH.meleeT++;
            if (sH.meleeT > 3000) {
                sH.meleeT = sH.nextSwing = 0;
            }
            if ((ganon != nullptr) && BossGanon2_Player_Attacking(ganon) &&
                (dg < GdfTune("ganon.tail_dodge_range", 300.0f))) {
                // Ganon swings or stomps: away from him, shield toward him
                input->cur.button = BTN_Z | BTN_R;
                hero->actor.shape.rot.y = hero->actor.world.rot.y = (s16)(yg + 0x8000);
                SafeStick(play, input, hero, yg, 127.0f);
                sH.tailSwings = 0;
                sH.tailRest = MAX(sH.tailRest, (s16)GdfTune("ganon.tail_dodge_rest", 30.0f));
                return;
            }
            if (sH.tailRest > 0) {
                // keeping back: circling him at a distance, shield up
                sH.tailRest--;
                input->cur.button = BTN_Z;
                hero->actor.shape.rot.y = hero->actor.world.rot.y = (s16)(yg + 0x8000);
                if (dg < keep - 40.0f) {
                    SafeStick(play, input, hero, yg, 100.0f);
                } else if (dg > keep + 60.0f) {
                    SafeStick(play, input, hero, (s16)(yg + 0x8000), 80.0f);
                } else {
                    SafeStick(play, input, hero, (s16)(yg + sH.tailSide * 0x4000), 60.0f);
                }
                return;
            }
            if (ABS(off) < (s16)(GdfTune("ganon.tail_front_arc", 110.0f) * 0x8000 / 180.0f)) {
                // in front of him: round his side (the side he's on), out of his sword's reach
                s16 dir;

                if (off != 0) {
                    sH.tailSide = (off > 0) ? 1 : -1;
                }
                dir = (s16)(yg + sH.tailSide * 0x4000);
                if (dg < GdfTune("ganon.tail_circle_range", 230.0f)) {
                    dir = (s16)(yg + sH.tailSide * 0x2800); // (and further out)
                }
                hero->actor.shape.rot.y = hero->actor.world.rot.y = dir;
                SafeStick(play, input, hero, dir, run);
                return;
            }
            // behind him: at his tail
            {
                f32 dt = Math_Vec3f_DistXZ(at, &tail);
                s16 yt = Math_Vec3f_Yaw(at, &tail);

                hero->actor.shape.rot.y = hero->actor.world.rot.y = yt;
                if (dt > GdfTune("ganon.tail_close", 60.0f)) {
                    SafeStick(play, input, hero, yt, run);
                } else {
                    input->cur.stick_x = input->cur.stick_y = 0;
                    PadUtils_UpdateRelXY(input);
                    if (ready && (sH.meleeT >= sH.nextSwing)) {
                        input->cur.button |= BTN_B;
                        input->press.button |= BTN_B;
                        input->prev.button &= (u16)~BTN_B;
                        sH.nextSwing = (s16)(sH.meleeT + Tune("ganon.tail_swing_gap", 14.0f, 2, 60));
                        if (++sH.tailSwings >= Tune("ganon.tail_swings", 2.0f, 1, 10)) {
                            // that's his chance used: back off till the next one
                            sH.tailSwings = 0;
                            sH.tailRest = (s16)(GdfTuneAt("ganon.tail_rest", 0, 70.0f) +
                                                Rand_ZeroFloat(MAX(GdfTuneAt("ganon.tail_rest", 1, 150.0f) -
                                                                       GdfTuneAt("ganon.tail_rest", 0, 70.0f),
                                                                   0.0f)));
                            sH.tailSide = (Rand_ZeroOne() < 0.5f) ? 1 : -1;
                        }
                    }
                }
            }
            return;
        }
        if ((sH.guardT > 0) && (sH.spin == 0)) {
            // his Mirror Shield up to Ganondorf's swing; the moment it's spent, his answer
            input->cur.button = BTN_Z | BTN_R;
            input->press.button = 0;
            input->cur.stick_x = input->cur.stick_y = 0;
            PadUtils_UpdateRelXY(input);
            sH.guardT--;
            if ((sH.guardT == 0) || !BossGanon_Player_BladeSwinging()) {
                sH.guardT = 0;
                sH.melee = 1;
                sH.meleeT = 0;
                sH.nextSwing = 2;
                sH.combo = (s16)(2 + (s32)Rand_ZeroFloat(1.99f));
            }
            SwordArts(play, hero, input, ready);
            return;
        }
        if (sH.spin == 0) {
            switch (sH.melee) {
                case 0: // in
                    if (d > reach * GdfTune("hero.close_in", 0.8f)) {
                        s16 to = hero->actor.yawTowardsPlayer;

                        if (d < 220.0f) {
                            to += (s16)((sH.strafe > 0) ? 0x1400 : -0x1400); // (in at an angle, round his guard)
                        }
                        SafeStick(play, input, hero, to,
                                  ((d > 250.0f) || sLightHero) ? 127.0f : GdfTune("hero.close_in_speed", 90.0f));
                    } else {
                        input->cur.stick_x = input->cur.stick_y = 0;
                        PadUtils_UpdateRelXY(input);
                        sH.melee = 1;
                        sH.meleeT = 0;
                        sH.nextSwing = 0;
                        if (sLightHero) {
                            f32 lo = GdfTuneAt("hero.phase2_combo", 0, 4.0f);
                            f32 hi = GdfTuneAt("hero.phase2_combo", 1, 6.0f);
                            sH.combo = (s16)MAX(1.0f, lo + Rand_ZeroFloat(MAX(hi - lo, 0.0f) + 0.99f));
                        } else {
                            sH.combo = (s16)(2 + (s32)Rand_ZeroFloat(2.99f));
                        }
                    }
                    break;
                case 1: // the combo
                    input->cur.stick_x = input->cur.stick_y = 0;
                    PadUtils_UpdateRelXY(input);
                    // (each swing as soon as he's free for it and the gap is up: not only on exact frames, which a
                    // swing still finishing would miss, leaving him standing there)
                    if (ready && (sH.meleeT >= sH.nextSwing)) {
                        input->cur.button |= BTN_B;
                        input->press.button |= BTN_B;
                        input->prev.button &= (u16)~BTN_B;
                        sH.combo--;
                        sH.nextSwing = (s16)(sH.meleeT + Tune(sLightHero ? "hero.phase2_combo_gap" : "hero.combo_gap",
                                                              sLightHero ? 4.0f : 9.0f, 2, 60));
                    }
                    sH.meleeT++;
                    if (sH.meleeT > 120) {
                        sH.melee = 2; // (something kept him from swinging: round, and in again)
                        sH.meleeT = 10;
                        sH.strafe = (Rand_ZeroOne() < 0.5f) ? 60 : -60;
                    } else if ((sH.combo <= 0) && ready) {
                        sH.strafe = (Rand_ZeroOne() < 0.5f) ? 60 : -60;
                        if (sLightHero && (Rand_ZeroOne() < GdfTune("hero.phase2_step_skip", 0.5f))) {
                            sH.melee = 0; // (the Legendary Hero: straight into the next combo)
                        } else if (sLightHero) {
                            f32 lo = GdfTuneAt("hero.phase2_step_frames", 0, 4.0f);
                            f32 hi = GdfTuneAt("hero.phase2_step_frames", 1, 10.0f);
                            sH.melee = 2;
                            sH.meleeT = (s16)MAX(1.0f, lo + Rand_ZeroFloat(MAX(hi - lo, 0.0f)));
                        } else {
                            sH.melee = 2;
                            sH.meleeT = (s16)(10 + Rand_ZeroFloat(14.0f));
                        }
                    } else if (d > reach * 1.6f) {
                        sH.melee = 0; // (he got away)
                    }
                    break;
                default: // a step round to one side, then in again
                    SafeStick(play, input, hero, (s16)(hero->actor.yawTowardsPlayer + ((sH.strafe > 0) ? 0x5000 : -0x5000)),
                             sLightHero ? 127.0f : GdfTune("hero.step_speed", 80.0f));
                    if (--sH.meleeT <= 0) {
                        sH.melee = 0;
                    }
                    break;
            }
        }
    }
    SwordArts(play, hero, input, ready);
}

extern "C" s32 GdfHero_TakeHit(Player* hero, PlayState* play) {
    Vec3f at = hero->actor.world.pos;
    s32 dmg = hero->actor.colChkInfo.damage;
    s32 div = Tune("hero.defence", 2.0f, 1, 16);

    if (sH.lightAura > 0) {
        // His Light Aura: the dark doesn't touch him
        hero->actor.colChkInfo.damage = 0;
        return false;
    }
    if ((sH.act == HA_FLURRY) || (sH.act == HA_HELM) || (sH.act == HA_BACKSLICE)) {
        // (in the middle of a dodge, a vault or a roll: nothing lands on him)
        hero->actor.colChkInfo.damage = 0;
        return false;
    }
    if (sH.nayru > 0) {
        // Nayru's Love: nothing gets through
        Audio_PlayActorSound2(&hero->actor, NA_SE_IT_SHIELD_REFLECT_SW);
        Sparkles(play, &at, 6, 60, 120, 255);
        hero->actor.colChkInfo.damage = 0;
        return false;
    }
    if (dmg > 0) {
        dmg = MAX(1, (dmg + div - 1) / div); // double defence
    }
    if ((dmg >= hero->actor.colChkInfo.health) && sH.fairy) {
        // The fairy in his bottle brings him back
        sH.fairy = false;
        hero->actor.colChkInfo.health =
            (u8)MAX(1, (sH.maxHealth * Tune("hero.fairy_heal_percent", 50.0f, 1, 100)) / 100);
        hero->actor.colChkInfo.damage = 0;
        hero->invincibilityTimer = 40;
        Audio_PlayActorSound2(&hero->actor, NA_SE_EV_BUTTERFRY_TO_FAIRY); // (the fairy's heal sound loops)
        Audio_PlayActorSound2(&hero->actor, NA_SE_SY_HP_RECOVER);
        Sparkles(play, &at, 16, 255, 160, 255);
        return false;
    }
    hero->actor.colChkInfo.damage = (u8)dmg;
    if (dmg > 0) {
        sH.hurtT = 20;
    }
    return true;
}

// ---- The Legendary Hero beaten: Ganondorf's victory ----
// Seen from the side and a little low, Ganondorf walks over to Link's body, turns, and kicks it off the edge of the
// platform. From overhead, Link tumbles away into the abyss (a ragdoll); once he's gone, the camera low at Ganondorf's
// feet, looking up, closes in as he raises the Triforce and laughs.

static Vec3f VicDir(s16 yaw) {
    return { Math_SinS(yaw), 0.0f, Math_CosS(yaw) };
}

// How far the floor goes from `from` along `yaw` (to where it drops away), and whether a wall (a pillar) is in the way
static f32 VicEdge(PlayState* play, Vec3f from, s16 yaw, f32 floorY, bool* blocked) {
    Vec3f d = VicDir(yaw);
    CollisionPoly* poly;
    f32 dist = 3000.0f;

    for (f32 x = 40.0f; x < 3000.0f; x += 20.0f) {
        Vec3f probe = { from.x + d.x * x, floorY + 60.0f, from.z + d.z * x };
        f32 y = BgCheck_EntityRaycastFloor1(&play->colCtx, &poly, &probe);

        if ((y < floorY - 100.0f) || (y <= BGCHECK_Y_MIN + 1.0f)) {
            dist = x;
            break;
        }
    }
    {
        Vec3f a = { from.x, floorY + 70.0f, from.z };
        Vec3f b = { from.x + d.x * (dist + 200.0f), floorY + 70.0f, from.z + d.z * (dist + 200.0f) };
        Vec3f hit;
        s32 bgId;

        *blocked = BgCheck_EntityLineTest1(&play->colCtx, &a, &b, &hit, &poly, true, false, false, true, &bgId);
    }
    return dist;
}

// The kick's speed: high enough an arc to sail over the rim, far enough to land past the edge (the ragdoll's own
// gravity and damping, played out)
static Vec3f VicKickVel(f32 reach) {
    f32 maxH = GdfTune("hero.victory_kick_max", 38.0f);
    f32 vy = GdfTune("hero.victory_kick_up", 16.0f);

    for (; vy < 80.0f; vy += 2.0f) {
        f32 x = 0.0f, y = 0.0f, ux = 1.0f, uy = vy;

        for (s32 f = 0; f < 400; f++) {
            ux *= 0.985f;
            uy = uy * 0.985f - 2.0f;
            x += ux;
            y += uy;
            if (y < 0.0f) {
                break;
            }
        }
        if ((reach / MAX(x, 1.0f)) <= maxH) {
            return { reach / MAX(x, 1.0f), vy, 0.0f };
        }
    }
    return { maxH, vy, 0.0f };
}

static void VicCamera(PlayState* play, Vec3f eye, Vec3f at, f32 fov, f32 ease) {
    if (sVic.cam == 0) {
        sVic.cam = Play_CreateSubCamera(play);
        if (sVic.cam == 0) {
            return;
        }
        Play_ChangeCameraStatus(play, CAM_ID_MAIN, CAM_STAT_WAIT);
        Play_ChangeCameraStatus(play, sVic.cam, CAM_STAT_ACTIVE);
        sVic.eye = eye;
        sVic.at = at;
        sVic.fov = fov;
    }
    if (ease >= 1.0f) {
        sVic.eye = eye;
        sVic.at = at;
        sVic.fov = fov;
    } else {
        Math_ApproachF(&sVic.eye.x, eye.x, ease, 60.0f);
        Math_ApproachF(&sVic.eye.y, eye.y, ease, 60.0f);
        Math_ApproachF(&sVic.eye.z, eye.z, ease, 60.0f);
        Math_ApproachF(&sVic.at.x, at.x, ease, 80.0f);
        Math_ApproachF(&sVic.at.y, at.y, ease, 80.0f);
        Math_ApproachF(&sVic.at.z, at.z, ease, 80.0f);
        Math_ApproachF(&sVic.fov, fov, ease, 2.0f);
    }
    Play_CameraSetAtEye(play, sVic.cam, &sVic.at, &sVic.eye);
    Play_CameraSetFov(play, sVic.cam, sVic.fov);
}

static void VicBegin(PlayState* play, Player* hero) {
    Player* pl = GET_PLAYER(play);
    Vec3f c = hero->actor.world.pos;
    s16 yaw;
    f32 best = 99999.0f;
    s16 bestYaw = 0;

    sVic = Victory();
    sVic.on = true;
    sVic.corpse = c;
    sVic.floorY = c.y;
    // Off the nearest edge (away from the middle), turned aside from any pillar in the way
    yaw = ((SQ(c.x) + SQ(c.z)) > SQ(60.0f)) ? Math_Atan2S(c.z, c.x) : Math_Vec3f_Yaw(&pl->actor.world.pos, &c);
    for (s32 k = 0; k < 24; k++) {
        s16 y = (s16)(yaw + ((k % 2) ? 1 : -1) * ((k + 1) / 2) * 0x0555); // (0, +-7.5, +-15 ... degrees)
        bool blocked;
        f32 d = VicEdge(play, c, y, c.y, &blocked);

        if (!blocked && (d + (f32)ABS((s16)(y - yaw)) * 0.02f < best)) {
            best = d + (f32)ABS((s16)(y - yaw)) * 0.02f;
            bestYaw = y;
            sVic.edgeD = d;
        }
    }
    if (best > 90000.0f) {
        bool blocked;
        bestYaw = yaw;
        sVic.edgeD = VicEdge(play, c, yaw, c.y, &blocked);
    }
    sVic.yaw = bestYaw;
    {
        Vec3f d = VicDir(sVic.yaw);
        f32 back = GdfTune("hero.victory_stand", 80.0f);

        sVic.stand = { c.x - d.x * back, c.y, c.z - d.z * back };
        sVic.edge = { c.x + d.x * sVic.edgeD, c.y, c.z + d.z * sVic.edgeD };
        // the side camera: on the side of the kick the camera already is
        Vec3f camEye = Play_GetCamera(play, CAM_ID_MAIN)->eye;
        Vec3f perp = { d.z, 0.0f, -d.x };
        if (((camEye.x - c.x) * perp.x + (camEye.z - c.z) * perp.z) < 0.0f) {
            perp.x = -perp.x;
            perp.z = -perp.z;
        }
        sVic.side = perp;
    }
    Player_SetCsAction(play, nullptr, 8);
}

// One frame of it; true once it's over
static bool VicUpdate(PlayState* play, Player* hero) {
    Player* pl = GET_PLAYER(play);
    Vec3f d = VicDir(sVic.yaw);
    Vec3f* gp = &pl->actor.world.pos;
    s16 t = ++sVic.t;

    Interface_ChangeHudVisibilityMode(HUD_VISIBILITY_NOTHING);
    Letterbox_SetSizeTarget(32);
    if (pl->csAction != 8) {
        Player_SetCsAction(play, nullptr, 8);
    }
    pl->actor.velocity.x = pl->actor.velocity.z = 0.0f;

    switch (sVic.step) {
        case 0: { // he walks over to the body
            f32 dist = Math_Vec3f_DistXZ(gp, &sVic.stand);
            f32 speed = GdfTune("hero.victory_walk", 3.5f);
            s16 to = Math_Vec3f_Yaw(gp, &sVic.stand);

            if ((dist <= speed) || (t > 600)) {
                gp->x = sVic.stand.x;
                gp->z = sVic.stand.z;
                pl->linearVelocity = 0.0f;
                sVic.step = 1;
                sVic.t = 0;
            } else {
                gp->x += Math_SinS(to) * speed;
                gp->z += Math_CosS(to) * speed;
                pl->linearVelocity = speed;
                Math_ScaledStepToS(&pl->actor.shape.rot.y, to, 0x800);
                pl->actor.world.rot.y = pl->yaw = pl->actor.shape.rot.y;
            }
            break;
        }
        case 1: // he turns to the edge, and kicks
            pl->linearVelocity = 0.0f;
            gp->x = sVic.stand.x;
            gp->z = sVic.stand.z;
            Math_ScaledStepToS(&pl->actor.shape.rot.y, sVic.yaw, 0x800);
            pl->actor.world.rot.y = pl->yaw = pl->actor.shape.rot.y;
            if (t == (s16)GdfTune("hero.victory_kick_at", 14.0f)) {
                BossGanon_Player_StartFinisherKick(play, &sVic.corpse);
            }
            if (t == (s16)(GdfTune("hero.victory_kick_at", 14.0f) + GdfTune("hero.victory_kick_impact", 13.0f))) {
                Vec3f v = VicKickVel(sVic.edgeD + GdfTune("hero.victory_kick_past", 260.0f));
                Vec3f vel = { d.x * v.x, v.y, d.z * v.x };
                Vec3f at = sVic.corpse;

                at.y += 30.0f;
                GdfRagdoll_BeginSlot(VIC_SLOT, &hero->actor, &vel);
                Audio_PlayActorSound2(&hero->actor, NA_SE_IT_HAMMER_HIT);
                Audio_PlayActorSound2(&hero->actor, NA_SE_PL_BODY_HIT);
                EffectSsHitMark_SpawnFixedScale(play, 0, &at);
                Actor_RequestQuakeAndRumble(&pl->actor, play, 4, 8);
                sVic.step = 2;
                sVic.t = 0;
            }
            break;
        case 2: { // off he goes, and down
            Vec3f root;

            hero->actor.gravity = 0.0f;
            hero->actor.velocity.y = 0.0f;
            GdfRagdoll_StepSlot(play, VIC_SLOT);
            if (GdfRagdoll_StateSlot(VIC_SLOT, &hero->actor) == 2) {
                GdfRagdoll_AnchorSlot(play, VIC_SLOT, &root);
                hero->actor.world.pos = hero->actor.prevPos = root;
            }
            root = hero->actor.world.pos;
            // over the edge (or falling): the camera overhead, looking down after him
            if (!sVic.overhead && (t > 6) &&
                ((root.y < sVic.floorY - 40.0f) ||
                 (((root.x - sVic.corpse.x) * d.x + (root.z - sVic.corpse.z) * d.z) > sVic.edgeD))) {
                sVic.overhead = true;
            }
            if ((root.y < sVic.floorY - GdfTune("hero.victory_gone_depth", 1800.0f)) ||
                (t > (s16)GdfTune("hero.victory_fall_max", 150.0f)) ||
                ((GdfRagdoll_StateSlot(VIC_SLOT, &hero->actor) == 0) && (t > 30))) {
                // gone into the abyss
                sVic.gone = true;
                GdfRagdoll_CancelSlot(VIC_SLOT);
                hero->actor.world.pos = sVic.corpse;
                hero->actor.world.pos.y -= 5000.0f;
                sVic.step = 3;
                sVic.t = 0;
            }
            break;
        }
        default: // his victory: up close from below, the Triforce raised, his laugh
            pl->linearVelocity = 0.0f;
            if (t == (s16)GdfTune("hero.victory_laugh_at", 12.0f)) {
                BossGanon_Player_CastPose();
            }
            if (t > (s16)GdfTune("hero.victory_laugh_frames", 150.0f)) {
                sVic.done = true;
            }
            break;
    }

    // The camera
    if (sVic.step <= 1 || ((sVic.step == 2) && !sVic.overhead)) {
        // the side, a little low
        Vec3f mid = { (gp->x + sVic.corpse.x) * 0.5f, sVic.floorY, (gp->z + sVic.corpse.z) * 0.5f };
        f32 sd = GdfTune("hero.victory_side_dist", 440.0f);
        Vec3f eye = { mid.x + sVic.side.x * sd, sVic.floorY + GdfTune("hero.victory_side_height", 55.0f),
                      mid.z + sVic.side.z * sd };
        Vec3f at = { mid.x, sVic.floorY + GdfTune("hero.victory_side_at", 105.0f), mid.z };

        VicCamera(play, eye, at, 60.0f, 0.12f);
    } else if (sVic.step == 2) {
        // overhead, above the edge, looking down after him
        Vec3f eye = { sVic.edge.x - d.x * GdfTune("hero.victory_over_back", 160.0f),
                      sVic.floorY + GdfTune("hero.victory_over_height", 650.0f),
                      sVic.edge.z - d.z * GdfTune("hero.victory_over_back", 160.0f) };
        Vec3f at = hero->actor.world.pos;

        VicCamera(play, eye, at, 60.0f, (sVic.t < 3) ? 1.0f : 0.35f);
    } else {
        // low at his feet, in front of him, looking up; closing in
        s16 face = pl->actor.shape.rot.y;
        f32 u = MIN((f32)sVic.t / GdfTune("hero.victory_zoom_frames", 90.0f), 1.0f);
        f32 dist = GdfTune("hero.victory_low_from", 420.0f) + (GdfTune("hero.victory_low_to", 270.0f) -
                                                                GdfTune("hero.victory_low_from", 420.0f)) * u;
        Vec3f eye = { gp->x + Math_SinS(face) * dist, sVic.floorY + GdfTune("hero.victory_low_height", 1.0f),
                      gp->z + Math_CosS(face) * dist };
        Vec3f at = { gp->x, sVic.floorY + GdfTune("hero.victory_low_at", 120.0f), gp->z };

        VicCamera(play, eye, at, GdfTune("hero.victory_low_fov", 55.0f) - GdfTune("hero.victory_low_zoom", 6.0f) * u,
                  (sVic.t < 2) ? 1.0f : 0.5f);
    }
    return sVic.done;
}

static void VicEnd(PlayState* play) {
    if (sVic.cam != 0) {
        Play_ChangeCameraStatus(play, CAM_ID_MAIN, CAM_STAT_ACTIVE);
        Play_ClearCamera(play, sVic.cam);
        sVic.cam = 0;
    }
    GdfRagdoll_CancelSlot(VIC_SLOT);
    Player_SetCsAction(play, nullptr, 7);
    Letterbox_SetSizeTarget(0);
    sVic.on = false;
}

extern "C" s32 GdfHero_Fallen(Player* hero, PlayState* play) {
    s16 t = ++sH.fallenT;
    bool turn = Phase2Due(play); // (beaten in the tower: phase 2's turn, not the end)

    if (sH.act != HA_NONE) {
        sH.act = HA_NONE;
        HeroModelGroup(hero, PLAYER_MODELGROUP_SWORD_AND_SHIELD);
    }
    hero->meleeWeaponQuads[0].base.atFlags &= ~AT_ON;
    hero->meleeWeaponQuads[1].base.atFlags &= ~AT_ON;
    hero->shieldQuad.base.atFlags &= ~AT_ON;
    hero->cylinder.base.acFlags &= ~AC_ON;
    if ((t == 1) && !turn) {
        GameInteractor_ExecuteOnEnemyDefeat(&hero->actor);
    }
    if ((t == 1) && turn) {
        GanondorfBossMusic_Preload("phase2");
    }
    if (t == 26) {
        Anim(play, hero, gPlayerAnim_link_normal_front_downA, false, -4.0f);
        Audio_PlayActorSound2(&hero->actor, NA_SE_VO_LI_DOWN);
    }
    if (t >= 26) {
        hero->stateFlags3 |= PLAYER_STATE3_PAUSE_ACTION_FUNC;
        hero->linearVelocity = 0.0f;
        LinkAnimation_Update(play, &hero->skelAnime);
    }
    if (t == 50) {
        Audio_PlayActorSound2(&GET_PLAYER(play)->actor, NA_SE_EN_GANON_LAUGH);
    }
    if (turn) {
        if ((t == 60) && !sTurn.on) {
            BeginTurn(play, hero);
        }
        if (sTurn.on) {
            TurnHero(play, hero);
        }
        if (t > 30000) {
            sH.fallenT = 100;
        }
        return true;
    }
    if (t == 70) {
        Audio_QueueSeqCmd(SEQ_PLAYER_BGM_MAIN << 24 | NA_BGM_BOSS_CLEAR);
    }
    // The Legendary Hero beaten: Ganondorf's victory over his body, before the ending
    bool victory = sLightHero && Tune("hero.victory", 1.0f, 0, 1);
    if (victory) {
        if ((t == (s16)Tune("hero.victory_start", 60.0f, 27, 2000)) && !sVic.on) {
            VicBegin(play, hero);
        }
        if (sVic.on && !sVic.done) {
            VicUpdate(play, hero);
        }
        if (sVic.on && sVic.done) {
            sVic.doneT++;
            if ((sVic.doneT == (s16)Tune("hero.victory_hold", 30.0f, 0, 600)) && !Tune("hero.ending", 1.0f, 0, 1)) {
                VicEnd(play); // (no ending after it: his game goes on)
            }
        }
        if (t > 30000) {
            sH.fallenT = 100;
        }
    }
    // And the game's ending (as after Ganon: the Chamber of Sages, then the credits)
    if ((victory ? (sVic.on && sVic.done && (sVic.doneT == (s16)Tune("hero.victory_hold", 30.0f, 0, 600)))
                 : (t == (s16)Tune("hero.ending_after", 300.0f, 80, 3000))) &&
        Tune("hero.ending", 1.0f, 0, 1) && (play->transitionTrigger == TRANS_TRIGGER_OFF)) {
        // (a fight from Malon's menu: back to Link's house, the playthrough going on. Ganondorf's age is left as it is)
        gGdfVictoryTest = false;
        if (gGdfHeroFromMalon) {
            play->nextEntranceIndex = ENTR_LINKS_HOUSE_CHILD_SPAWN;
            gSaveContext.nextCutsceneIndex = 0;
        } else {
            play->nextEntranceIndex = ENTR_CHAMBER_OF_THE_SAGES_0;
            gSaveContext.nextCutsceneIndex = 0xFFF2;
            // Won fair and square (the whole fight, from the tower top): Legendary Link Mode unlocked
            if (sFairFight && sLightHero && !gGdfVictoryTest) {
                GdfLegend_Unlock();
            }
        }
        sFairFight = false;
        gGdfHeroFromMalon = false;
        play->transitionTrigger = TRANS_TRIGGER_START;
        play->transitionType = TRANS_TYPE_FADE_WHITE;
    }
    if (t > 30000) {
        sH.fallenT = 100;
    }
    return true;
}

// The beam of light, and the Longshot's chain and tip
// A beam of light from one point to another (Koume's beam, in a colour)
static void DrawLightBeam(PlayState* play, Vec3f* from, Vec3f to, f32 width, u8 r, u8 g, u8 b, u8 a, f32 roll) {
    f32 dx = to.x - from->x, dy = to.y - from->y, dz = to.z - from->z;
    f32 dist = sqrtf(SQ(dx) + SQ(dy) + SQ(dz));

    if ((dist < 1.0f) || (a == 0)) {
        return;
    }
    OPEN_DISPS(play->state.gfxCtx);
    FrameInterpolation_RecordOpenChild(from, 0);
    Gfx_SetupDL_25Xlu(play->state.gfxCtx);
    gSPSegment(POLY_XLU_DISP++, 0xC,
               (uintptr_t)Gfx_TexScrollEx(play->state.gfxCtx, 0, (u8)(play->gameplayFrames * -0xF), 0x20, 0x40, 0,
                                          -0xF));
    gDPSetPrimColor(POLY_XLU_DISP++, 0, 0, 255, 255, 235, a);
    gDPSetEnvColor(POLY_XLU_DISP++, r, g, b, 128);
    Matrix_Translate(from->x, from->y, from->z, MTXMODE_NEW);
    Matrix_RotateY(Math_FAtan2F(dx, dz), MTXMODE_APPLY);
    Matrix_RotateX(Math_FAtan2F(-dy, sqrtf(SQ(dx) + SQ(dz))), MTXMODE_APPLY);
    Matrix_RotateZ(roll, MTXMODE_APPLY);
    Matrix_Scale(width, width, (dist * 0.01f * 98.0f) / 20000.0f, MTXMODE_APPLY);
    gSPMatrix(POLY_XLU_DISP++, MATRIX_NEWMTX(play->state.gfxCtx), G_MTX_LOAD | G_MTX_MODELVIEW | G_MTX_NOPUSH);
    gSPDisplayList(POLY_XLU_DISP++, (Gfx*)gTwinrovaBeamDL);
    FrameInterpolation_RecordCloseChild();
    CLOSE_DISPS(play->state.gfxCtx);
}

static void GdfHero_DrawArts(Player* hero, PlayState* play) {
    // The turn: a pillar of light down onto him as he changes
    if (sTurn.on && (play->sceneNum == SCENE_GANONDORF_BOSS) && (sTurn.sec >= 14.6f) && (sTurn.sec < 17.6f)) {
        static Vec3f sTop;
        f32 k = (sTurn.sec < 15.6f) ? Smooth((sTurn.sec - 14.6f) / 1.0f) : 1.0f - Smooth((sTurn.sec - 16.4f) / 1.2f);
        Vec3f foot = hero->actor.world.pos;

        sTop = foot;
        sTop.y += 1500.0f;
        foot.y = sTurn.floorY - 10.0f;
        DrawLightBeam(play, &sTop, foot, GdfTune("hero.phase2_pillar_width", 0.06f) * (0.4f + 0.6f * k), 255, 220, 90,
                      (u8)(k * 255.0f), (f32)play->gameplayFrames * 0.2f);
    }
    // The Sages' bind: six beams in their colours, from all round and above, down onto Ganondorf
    if (sH.bindT > 0) {
        static Vec3f sFrom[6];
        Vec3f at = GanonChest(play);
        f32 k = MIN((f32)sH.bindT / 10.0f, 1.0f);

        for (s32 i = 0; i < 6; i++) {
            f32 a = (f32)i * (2.0f * (f32)M_PI / 6.0f) + (f32)play->gameplayFrames * 0.03f;
            sFrom[i] = { at.x + sinf(a) * 260.0f, at.y + 320.0f, at.z + cosf(a) * 260.0f };
            DrawLightBeam(play, &sFrom[i], at, 0.012f, sMedalColor[i].r, sMedalColor[i].g, sMedalColor[i].b,
                          (u8)(k * 230.0f), (f32)play->gameplayFrames * 0.3f);
        }
    }
    // The bombchu barrage: its pillar of light, and the bombchus themselves (blinking, the rockets' fire behind them)
    if (sH.chuPillarT > 0) {
        static Vec3f sTop;
        f32 k = MIN((f32)sH.chuPillarT / 12.0f, 1.0f);
        f32 grow = MIN((f32)(sH.chuPillarMax - sH.chuPillarT) / 12.0f, 1.0f); // (coming down)
        Vec3f foot = sH.chuPillar;
        f32 w = GdfTune("hero.chu_pillar_width", 0.07f);

        sTop = foot;
        sTop.y += 1500.0f;
        foot.y = sTop.y - 1500.0f * grow;
        DrawLightBeam(play, &sTop, foot, w * (0.5f + 0.5f * k) * (1.0f + 0.06f * Math_SinS(play->gameplayFrames * 0x1800)),
                      255, 220, 90, (u8)(k * 255.0f), (f32)play->gameplayFrames * 0.25f);
        DrawLightBeam(play, &sTop, foot, w * 0.45f * k, 255, 255, 230, (u8)(k * 255.0f),
                      (f32)play->gameplayFrames * -0.4f);
    }
    {
        bool any = false;
        for (const Chu& c : sChus) {
            any = any || (c.on && (c.delay == 0));
        }
        if (any) {
            u8 blink = (u8)(((play->gameplayFrames % 6) < 3) ? 209 : 60);

            OPEN_DISPS(play->state.gfxCtx);
            Gfx_SetupDL_25Opa(play->state.gfxCtx);
            gDPSetEnvColor(POLY_OPA_DISP++, (u8)(9 + blink), 34, 0, 255);
            for (const Chu& c : sChus) {
                if (!c.on || (c.delay > 0)) {
                    continue;
                }
                Matrix_Translate(c.pos.x, c.pos.y, c.pos.z, MTXMODE_NEW);
                Matrix_RotateY((f32)BINANG_TO_RAD(c.yaw), MTXMODE_APPLY);
                Matrix_RotateX((f32)BINANG_TO_RAD(c.pitch), MTXMODE_APPLY);
                Matrix_Scale(0.01f, 0.01f, 0.01f, MTXMODE_APPLY);
                gSPMatrix(POLY_OPA_DISP++, MATRIX_NEWMTX(play->state.gfxCtx), G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
                gSPDisplayList(POLY_OPA_DISP++, (Gfx*)gBombchuDL);
            }
            CLOSE_DISPS(play->state.gfxCtx);
        }
    }
    // The Megaton Hammer's boulders of light
    {
        bool any = false;
        for (const Boulder& b : sBoulders) {
            any = any || (b.on && (b.delay == 0));
        }
        if (any) {
            OPEN_DISPS(play->state.gfxCtx);
            Gfx_SetupDL_25Opa(play->state.gfxCtx);
            POLY_OPA_DISP = Gfx_SetFog2(POLY_OPA_DISP, 255, 235, 150, 0, 0, 3000);
            for (const Boulder& b : sBoulders) {
                if (!b.on || (b.delay > 0)) {
                    continue;
                }
                f32 sc = GdfTune("hero.boulder_scale", 0.6f);
                Matrix_Translate(b.pos.x, b.pos.y - 25.0f * (sc / 0.12f), b.pos.z, MTXMODE_NEW);
                Matrix_RotateY(b.spin, MTXMODE_APPLY);
                Matrix_RotateX(b.spin * 1.3f, MTXMODE_APPLY);
                Matrix_Scale(sc, sc, sc, MTXMODE_APPLY);
                gSPMatrix(POLY_OPA_DISP++, MATRIX_NEWMTX(play->state.gfxCtx), G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
                gDPSetPrimColor(POLY_OPA_DISP++, 0, 0, 255, 245, 200, 255);
                gSPDisplayList(POLY_OPA_DISP++, (Gfx*)gSilverRockDL);
            }
            POLY_OPA_DISP = Play_SetFog(play, POLY_OPA_DISP);
            CLOSE_DISPS(play->state.gfxCtx);
        }
    }
    if (!sH.beamOn && !sH.hookOut) {
        return;
    }
    OPEN_DISPS(play->state.gfxCtx);
    Matrix_Push();
    if (sH.beamOn && (sH.beamDist > 1.0f)) {
        FrameInterpolation_RecordOpenChild(&sH.beamFrom, 0); // (its own, so the smoothing between frames knows it)
        u8 alpha = (u8)CLAMP(sH.beamScale * 100.0f * 255.0f, 0.0f, 255.0f);

        Gfx_SetupDL_25Xlu(play->state.gfxCtx);
        gSPSegment(POLY_XLU_DISP++, 0xC,
                   (uintptr_t)Gfx_TexScrollEx(play->state.gfxCtx, 0, (u8)(play->gameplayFrames * -0xF), 0x20, 0x40, 0,
                                              -0xF));
        // (the Light Arrow's gold)
        gDPSetPrimColor(POLY_XLU_DISP++, 0, 0, 255, 255, 190, alpha);
        gDPSetEnvColor(POLY_XLU_DISP++, 255, 190, 0, 128);
        Matrix_Translate(sH.beamFrom.x, sH.beamFrom.y, sH.beamFrom.z, MTXMODE_NEW);
        Matrix_RotateY(BINANG_TO_RAD(sH.beamYaw), MTXMODE_APPLY);
        Matrix_RotateX(BINANG_TO_RAD(sH.beamPitch), MTXMODE_APPLY);
        Matrix_RotateZ(sH.beamRoll, MTXMODE_APPLY);
        Matrix_Scale(sH.beamScale, sH.beamScale, (sH.beamDist * 0.01f * 98.0f) / 20000.0f, MTXMODE_APPLY);
        gSPMatrix(POLY_XLU_DISP++, MATRIX_NEWMTX(play->state.gfxCtx), G_MTX_LOAD | G_MTX_MODELVIEW | G_MTX_NOPUSH);
        gSPDisplayList(POLY_XLU_DISP++, (Gfx*)gTwinrovaBeamDL);
        FrameInterpolation_RecordCloseChild();
    }
    if (sH.hookOut) {
        FrameInterpolation_RecordOpenChild(&sH.tip, 0);
        Vec3f hand = (hero->unk_3C8.y != 0.0f) ? hero->unk_3C8 : hero->actor.world.pos;
        f32 dx = hand.x - sH.tip.x;
        f32 dy = hand.y - sH.tip.y;
        f32 dz = hand.z - sH.tip.z;
        f32 xz = sqrtf(SQ(dx) + SQ(dz));

        Gfx_SetupDL_25Opa(play->state.gfxCtx);
        // The tip, pointing along the chain away from him
        Matrix_Translate(sH.tip.x, sH.tip.y, sH.tip.z, MTXMODE_NEW);
        Matrix_RotateY(Math_FAtan2F(-dx, -dz), MTXMODE_APPLY);
        Matrix_RotateX(Math_FAtan2F(dy, xz), MTXMODE_APPLY);
        Matrix_Scale(0.01f, 0.01f, 0.01f, MTXMODE_APPLY);
        gSPMatrix(POLY_OPA_DISP++, MATRIX_NEWMTX(play->state.gfxCtx), G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
        gSPDisplayList(POLY_OPA_DISP++, (Gfx*)gLinkAdultHookshotTipDL);
        // The chain, from the tip back to his hand (as the game's hookshot draws it)
        Matrix_Translate(sH.tip.x, sH.tip.y, sH.tip.z, MTXMODE_NEW);
        Matrix_RotateY(Math_FAtan2F(dx, dz), MTXMODE_APPLY);
        Matrix_RotateX(Math_FAtan2F(-dy, xz), MTXMODE_APPLY);
        Matrix_Scale(0.015f, 0.015f, sqrtf(SQ(dy) + SQ(xz)) * 0.01f, MTXMODE_APPLY);
        gSPMatrix(POLY_OPA_DISP++, MATRIX_NEWMTX(play->state.gfxCtx), G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
        gSPDisplayList(POLY_OPA_DISP++, (Gfx*)gLinkAdultHookshotChainDL);
        FrameInterpolation_RecordCloseChild();
    }
    Matrix_Pop();
    CLOSE_DISPS(play->state.gfxCtx);
}

extern "C" void GdfHero_Draw(Player* hero, PlayState* play) {
    s32 age = gSaveContext.linkAge;
    u8 bItem = gSaveContext.equips.buttonItems[0];
    bool fog = false;

    if (sVic.on && sVic.gone) {
        return; // (gone into the abyss)
    }

    OPEN_DISPS(play->state.gfxCtx);
    func_80093C80(play);
    Gfx_SetupDL_25Xlu(play->state.gfxCtx);
    if (sH.hurtT > 0) {
        sH.hurtT--;
        hero->damageFlickerAnimCounter = (u8)(hero->damageFlickerAnimCounter + CLAMP(30 + sH.hurtT, 8, 40));
        POLY_OPA_DISP = Gfx_SetFog2(POLY_OPA_DISP, 255, 0, 0, 0, 0,
                                    4000 - (s32)(Math_CosS(hero->damageFlickerAnimCounter * 256) * 2000.0f));
        fog = true;
    } else if (sH.nayru > 0) {
        // Nayru's Love: a blue glow
        POLY_OPA_DISP = Gfx_SetFog2(POLY_OPA_DISP, 70, 130, 255, 0, 0,
                                    4300 - (s32)(Math_CosS((s16)(play->gameplayFrames * 0x600)) * 900.0f));
        fog = true;
    } else if (sLightHero) {
        // The Legendary Hero: the Light Arrow's gold about him, breathing (blazing, with his Light Aura up)
        POLY_OPA_DISP = Gfx_SetFog2(POLY_OPA_DISP, 255, 235, 150, 0, 0,
                                    ((sH.lightAura > 0) ? 3600 : 4600) -
                                        (s32)(Math_CosS((s16)(play->gameplayFrames * 0x400)) * 500.0f));
        fog = true;
    }
    func_8002EBCC(&hero->actor, play, 0);
    func_8002ED80(&hero->actor, play, 0);
    gSPClearGeometryMode(POLY_OPA_DISP++, G_CULL_BOTH);
    gSPClearGeometryMode(POLY_XLU_DISP++, G_CULL_BOTH);
    // (adult Link's parts and the Master Sword, whatever the player is and has)
    gSaveContext.linkAge = LINK_AGE_ADULT;
    gSaveContext.equips.buttonItems[0] = ITEM_SWORD_MASTER;
    Player_DrawGameplay(play, hero, 0, gCullBackDList, Player_OverrideLimbDrawGameplayDefault);
    gSaveContext.equips.buttonItems[0] = bItem;
    gSaveContext.linkAge = age;
    if (fog) {
        POLY_OPA_DISP = Play_SetFog(play, POLY_OPA_DISP);
    }
    CLOSE_DISPS(play->state.gfxCtx);
    GdfHero_DrawArts(hero, play);
    DrawMedallions(play, hero);
    // The Legendary Hero's armour over his white tunic
    if (sLightHero && (sHeroLimbs & 8)) {
        BossGanon_Player_DrawHeroArmor(play, &sHeroUpper);
    }
    sHeroLimbs &= ~8;
}

extern "C" s32 GdfHero_OwnsMagic(Actor* magicParent) {
    if (magicParent == nullptr) {
        return false;
    }
    if (GdfHero_Is(magicParent)) {
        return true;
    }
    // (his spell and his arrows, still the things he cast and shot: their memory may be someone else's by now)
    if ((magicParent == sH.din) && (magicParent->id == ACTOR_MAGIC_FIRE) && (magicParent->update != nullptr)) {
        return true;
    }
    if (magicParent->id == ACTOR_EN_ARROW) {
        for (Actor* a : sH.arrows) {
            if ((a == magicParent) && (a->update != nullptr)) {
                return true;
            }
        }
    }
    return false;
}

extern "C" u8 GdfHero_DinDamage(void) {
    return (u8)Tune("hero.din_damage", 16.0f, 0, 255);
}

extern "C" s32 GdfHero_GanondorfStunned(void) {
    PlayState* play = gPlayState;

    return (play != nullptr) && ((u32)(play->gameplayFrames - sH.seenFrame) < 3) && ((sH.stunT > 0) || (sH.shockT > 0));
}

extern "C" s32 GdfHero_ShieldsGanondorf(PlayState* play) {
    return (play != nullptr) && ((u32)(play->gameplayFrames - sH.seenFrame) < 3) && sH.engaged && GanondorfAloft();
}

// Stunned: by a rally he loses or his own Big Magic, down on his knees once he lands; by a Light Arrow, the game's
// light show on him as he sinks to the floor (BossGanon_Player_LightStun), down for longer
static void StunGanondorf(PlayState* play, bool light) {
    Player* player = GET_PLAYER(play);
    Vec3f chest = player->actor.world.pos;

    if (!Classic() || (sH.stunT > 0) || BossGanon_Player_LightStunned()) {
        return;
    }
    chest.y += 60.0f;
    // His own light (a rally lost, his Big Magic returned): as in the game, he hangs there shocked, and only now
    // can a Light Arrow bring him down
    if (!light && (Tune("hero.light_needs_shock", 1.0f, 0, 1) != 0)) {
        if (sH.shockT == 0) {
            sH.shockT = (s16)Tune("hero.shock_frames", 90.0f, 10, 2000);
            EffectSsHitMark_SpawnFixedScale(play, 3, &chest);
            BossGanon_Player_StartBallShock(sH.shockT);
        }
        return;
    }
    EffectSsHitMark_SpawnFixedScale(play, 3, &chest);
    PlayAsGanondorf_KnockOutOfAir();
    if (light && (Tune("hero.light_show", 1.0f, 0, 1) != 0)) {
        s16 down = (s16)Tune("hero.light_stun_frames", 90.0f, 10, 2000); // (panting on the floor)

        // (the Hero's window: the fall, the time down, and the rise)
        sH.stunT = (s16)(down + Tune("hero.light_stun_extra", 100.0f, 0, 2000));
        BossGanon_Player_StartLightStun(down);
        return;
    }
    sH.stunT = (s16)Tune("hero.stun_frames", 170.0f, 20, 2000);
    Audio_PlayActorSound2(&player->actor, NA_SE_EN_GANON_DAMAGE2);
    BossGanon_Player_CsStagger(sH.stunT); // (down on his knees once he lands)
}

extern "C" void GdfHero_StunGanondorf(PlayState* play) {
    StunGanondorf(play, false);
}

extern "C" s32 GdfHero_IntroRunning(void) {
    return sIntro.active;
}
