// Copyright (c) 2026 Grimsfrost. All rights reserved. No copying, editing or additions, by people or AI tools, without the author's written consent. See AI-POLICY.md.
#pragma once

// oot-z, "Zwei mode": this build plays as Zwei, a gunslinger and kickboxer (the author's own character). Link's body
// for now (his model comes later), Ganondorf's systems off, and Zwei's moveset in place of the sword and shield:
//   B, B, B...    an eight-blow chain, as far as B is pressed: jab, cross, hook, uppercut, spinning roundhouse,
//                 pistol-whip (both barrels point blank), flying knee, the execution. On monsters and NPCs alike:
//                 blood, hit-stop, the screen shaking; NPCs knocked back, launched, ragdolled
//   Z + back + B  spinning back kick (targeting, the stick pulled away from the foe)
//   B in the air  flying knee
//   L + B         sweep
//   R             his pistols, left and right in turn; held, a rapid burst. Targeting, aimed at the foe
//   A             a jump (held: higher; again on landing: double, triple); in the air a flip; on a wall, a kick
//   L (tapped)    a dash (A in it: a dash jump; B in it: a slide kick)
// A cigarette in his mouth, always: smoke curling off it. Every number is tunable (zwei.* in ganondorf_tuning.json).
// Include after z64.h.

#ifdef __cplusplus
extern "C" {
#endif

// Zwei mode is on (this build: always, unless turned off in the settings)
s32 Zwei_Active(void);
// Player_Update, with the input Link is about to act on: Zwei's moves in place of the sword and shield
void Zwei_FilterInput(PlayState* play, Player* player, Input* input);
// His pistols are in his hands (he's shooting, or just was)
s32 Zwei_GunsOut(void);

// ZweiModel.cpp: Zwei's look, built on Link's limbs (Player_PostLimbDrawGameplay, each limb)
void Zwei_PostLimbDraw(PlayState* play, Player* player, s32 limbIndex);
// The cigarette's tip as drawn this frame (false: not drawn)
s32 Zwei_GetCigaretteTip(Vec3f* out);
// A pistol's muzzle as drawn this frame (0 left, 1 right; false: not in his hands)
s32 Zwei_GetMuzzle(s32 hand, Vec3f* out);

// The move under way for his body on Ganondorf's skeleton (ZM_*: 1 jab .. 8 execution, 9 back kick, 10 knee,
// 11 sweep; 0 none), how far into it, when its blow lands, its length
s32 Zwei_RigMove(f32* t, f32* hit, f32* len);
// Each pistol's kick, 1 as it fires down to 0
f32 Zwei_RigRecoil(s32 hand);
// On his own jumps (1, 2 a flip; 0 not), how fast he's rising
s32 Zwei_RigAir(f32* vy);

// ZweiRig.cpp: Zwei on Ganondorf's skeleton (Ganondorf's mode underneath, his model and cape not drawn)
s32 ZweiRig_Active(void);
// BossGanon_OverrideLimbDraw: his own bone lengths
void ZweiRig_LimbPos(s32 limbIndex, Vec3f* pos);
// After Ganondorf's skeleton has run (not drawn): Zwei, on its limbs (sGdfLimbWorld)
void ZweiRig_Draw(PlayState* play, Actor* actor, MtxF* limbWorld, f32 floorY, s32 grounded);
void ZweiRig_Reset(void);
// For BossGanon_Player_ZweiWalk: his own idle (26 x 3, root translation first), the clips' average turns (pelvis,
// chest, head on chest: 3 x 3 x 3), his toes' direction in each foot's space
const s16* ZweiRig_OwnJoints(void);
const f32* ZweiRig_ClipMean(s32 sprint);
const f32* ZweiRig_ToeDir(s32 right);
// His bone lengths (each limb's place on its parent, 0 where it's Ganondorf's own)
const f32* ZweiRig_LimbPosTable(void);
// His pistols' muzzles and his cigarette's tip as drawn this frame (false: not drawn)
s32 ZweiRig_GetMuzzle(s32 hand, Vec3f* out);
s32 ZweiRig_GetCigaretteTip(Vec3f* out);

// ZweiAudio.cpp: his own sounds (zwei_sounds/: "gunshot" plays gunshot_1, gunshot_2... at random). False: no file
s32 ZweiAudio_Has(const char* name);
s32 ZweiAudio_Play(const char* name, f32 vol);
s32 ZweiAudio_PlayEx(const char* name, f32 vol, f32 pitch, s32 group);
void ZweiAudio_Mix(int16_t* samples, uint32_t frames);
// Player_PlaySteppingSfx: his boots (true: played, Link's own step sound not wanted)
s32 Zwei_Step(Player* player);
// SpeedModifiers.cpp: his run, faster than Link's
f32 Zwei_RunSpeedFactor(Player* player);

#ifdef __cplusplus
}
#endif
