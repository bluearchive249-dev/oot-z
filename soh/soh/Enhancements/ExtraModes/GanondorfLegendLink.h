// Copyright (c) 2026 Grimsfrost. All rights reserved. No copying, editing or additions, by people or AI tools, without the author's written consent. See AI-POLICY.md.
#pragma once

// "Play as Ganondorf": Legendary Link Mode, the New Game+ unlock. Beating the Legendary Hero fair and square (the
// whole fight, not one picked from Malon's menu) unlocks it; a file named Link then plays as the Legendary Hero (Link,
// not Ganondorf: white tunic, armour, the cape of Light; his levitation, sword arts and specials).
// Include after z64.h.

#ifdef __cplusplus
extern "C" {
#endif

// The unlock (kept with the settings, for every file)
s32 GdfLegend_Unlocked(void);
void GdfLegend_Unlock(void);          // the fair win (GanondorfHeroLink.cpp, at the ending)
s32 GdfLegend_PopupDue(void);         // the "Unlocked!" pop-up not shown yet
void GdfLegend_PopupShown(void);

// A file named Link, with the mode unlocked (the save's own name, as loaded or as just typed in)
s32 GdfLegend_NameIsLink(void);
// A Legendary file is being played (Ganondorf's own systems are off for it)
s32 GdfLegend_Active(void);
s32 GdfLegend_IsPlayer(Actor* actor);
// Player_Update, with the input Link is about to act on: his sword arts, specials and levitation
void GdfLegend_FilterInput(PlayState* play, Player* player, Input* input);
// His Light Aura blazing (his glow brighter)
s32 GdfLegend_AuraGlow(void);
// Back on the file select: Ganondorf's systems back on, if a Legendary file had them off
void GdfLegend_Restore(void);
// The file select: the line under its menu, once it's unlocked
void GdfLegend_DrawFileSelectHint(GraphicsContext* gfxCtx, u8 alpha);

// GanondorfHeroLink.cpp: the Legendary Hero's look, on the player
void GdfHero_LegendLook(Player* player, PlayState* play);
s32 GdfHero_LegendFog(PlayState* play, Player* player);
void GdfHero_LegendArmor(PlayState* play, Player* player);

#ifdef __cplusplus
}
#endif
