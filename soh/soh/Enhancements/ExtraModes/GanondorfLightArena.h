// Copyright (c) 2026 Grimsfrost. All rights reserved. No copying, editing or additions, by people or AI tools, without the author's written consent. See AI-POLICY.md.
#pragma once
// SoH: "Play as Ganondorf", the Light arena: where the Hero's second phase is fought. The Chamber of Sages' platform
// spread five times as wide (not taller), a ring of the Temple of Time's pillars round its rim, under the Chamber's
// sky. Built in the blank area (SCENE_SASATEST, as the Map Editor's custom areas) from the game's own models and
// collision. See GanondorfLightArena.cpp.

#ifdef __cplusplus
extern "C" {
#endif

s32 GdfArena_Active(void);                       // the blank area is (or is about to be) the Light arena
void GdfArena_Enter(PlayState* play, s32 hero); // there, with the Hero (1) or without
void GdfArena_MakeCollision(CollisionHeader* header); // (as the area loads) its ground and daises: the Chamber's, spread out

#ifdef __cplusplus
}
#endif
