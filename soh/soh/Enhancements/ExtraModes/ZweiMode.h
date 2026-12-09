// Copyright (c) 2026 Grimsfrost. All rights reserved. No copying, editing or additions, by people or AI tools, without the author's written consent. See AI-POLICY.md.
#pragma once

// oot-z, "Zwei mode": this build plays as Zwei, a gunslinger and kickboxer (the author's own character). Link's body
// for now (his model comes later), Ganondorf's systems off, and Zwei's moveset in place of the sword and shield:
//   B             kickboxing: jab, cross, hook, roundhouse (pressed in a row)
//   Z + back + B  spinning back kick (targeting, the stick pulled away from the foe)
//   B in the air  flying knee
//   L + B         sweep
//   R             his pistols, left and right in turn; held, a rapid burst. Targeting, aimed at the foe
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

#ifdef __cplusplus
}
#endif
