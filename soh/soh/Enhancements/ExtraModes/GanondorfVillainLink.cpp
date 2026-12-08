// Copyright (c) 2026 Grimsfrost. All rights reserved. No copying, editing or additions, by people or AI tools, without the author's written consent. See AI-POLICY.md.
// SoH: "Play as Ganondorf", cutscenes with the roles swapped: Link plays the villain's part (z_en_viewer.c draws him in
// Ganondorf's place). Here: what the villain says. Ganondorf's lines become Link's own: no words, just his shouts and
// grunts, in his voice.
#include "soh/Enhancements/game-interactor/GameInteractor.h"
#include "soh/Enhancements/custom-message/CustomMessageManager.h"
#include "GanondorfText.h"
#include "soh/ShipInit.hpp"
#include <string>

extern "C" {
#include "z64.h"
#include "macros.h"
#include "functions.h"
#include "variables.h"
extern PlayState* gPlayState;
s32 GdfVillain_SpeaksAlone(PlayState* play);
s32 GdfVillain_On(PlayState* play);
}

static const struct {
    const char* text;
    u16 sfx;
} sVillainLines[] = {
    { "Hyah!", NA_SE_VO_LI_SWORD_N },
    { "Hup... %rHYAAAH!%w", NA_SE_VO_LI_SWORD_L },
    { "Hmph!", NA_SE_VO_LI_AUTO_JUMP },
    { "...Hah!", NA_SE_VO_LI_SWORD_N },
    { "Hiyaah!", NA_SE_VO_LI_LASH },
    { "Hngh... %rHAAAH!%w", NA_SE_VO_LI_MAGIC_ATTACK },
    { "Hah... hah...", NA_SE_VO_LI_BREATH_REST },
    { "Hrrgh!", NA_SE_VO_LI_PUSH },
    { "Yaaah!", NA_SE_VO_LI_FALL_S },
    { "Hup! Hah! %rHIYAAAH!%w", NA_SE_VO_LI_SWORD_L },
};

// The villain's own lines, scene by scene: each of Ganondorf's lines given Link's shouts in its place, the boxes' timing
// (the cutscene's) kept, and his voice at each box
struct VillainScripted {
    u16 id;
    const char* text;
    u16 sfx[4];   // at each box
    u8 delay[4];  // (frames to the next box, as the text's own)
};
static const VillainScripted sScripted[] = {
    // The Temple of Time, the giant: "Geh heh heh! Excellent work! ... I owe it all to you, kid!"
    { 0x700A,
      "\x1A" "Heh... heh heh... HAH!\x0C<"
      "\x1A" "Hup...!\x01\x05\x41HYAAAAH!\x05\x40\x0CZ"
      "\x1A" "Hngh... hah!\x01Hah! Hah!\x0CP"
      "\x1A" "\x05\x41HIYAAAAAAH!!\x05\x40\x0E" "2",
      { NA_SE_VO_LI_SWORD_N, NA_SE_VO_LI_SWORD_L, NA_SE_VO_LI_LASH, NA_SE_VO_LI_MAGIC_ATTACK },
      { 60, 90, 80, 0 } },
    // Zelda sealed in the crystal
    { 0x7085, "\x1A" "Hmph... heh heh!\x02", { NA_SE_VO_LI_AUTO_JUMP }, { 0 } },
    { 0x7086, "\x1A" "Hah!\x01\x05\x41HIYAAAH!\x05\x40\x02", { NA_SE_VO_LI_SWORD_L }, { 0 } },
    { 0x7087, "\x1A" "Hngh... hup!\x01Hyah! Hyaaah!\x02", { NA_SE_VO_LI_LASH }, { 0 } },
    { 0x7066, "\x1A" "\x05\x41HAAAAAAH!!\x05\x40\x02", { NA_SE_VO_LI_MAGIC_ATTACK }, { 0 } },
    // The ending, sealed away in the void: "CURSE YOU...ZELDA! CURSE YOU...SAGES!!"
    { 0x70DB, "\x1A" "\x05\x41HRRRAAAAGH...!\x05\x40\x01\x05\x41RAAAAAAAAH!!\x05\x40\x0E" "2\x02",
      { NA_SE_VO_LI_DEMO_DAMAGE }, { 0 } },
    { 0x70DC, "\x1A" "\x05\x41HAAAAAAH...\x05\x40\x08\x0F!\x09\x0E\x1E\x02", { NA_SE_VO_LI_FALL_L }, { 0 } },
    { 0x70DD, "\x1A" "Hngh... hngh...\x01Hah... hah...\x0CP\x1A\x05\x41HIYAAAAAAAH!!\x05\x40\x0EP\x02",
      { NA_SE_VO_LI_GROAN, NA_SE_VO_LI_SWORD_L }, { 80, 0 } },
    { 0x70DE, "\x1A" "Hah... hah... hrrgh...!\x0EP\x02", { NA_SE_VO_LI_BREATH_REST }, { 0 } },
};

static s16 sVoiceT = -1;   // a scripted line's later boxes: their voices, in time
static s32 sVoiceIdx = 0;
static const VillainScripted* sVoiceLine = nullptr;

static void PlayVoice(u16 sfx) {
    if (sfx != 0) {
        Audio_PlaySfxGeneral(sfx, &gSfxDefaultPos, 4, &gSfxDefaultFreqAndVolScale, &gSfxDefaultFreqAndVolScale,
                             &gSfxDefaultReverb);
    }
}

static s32 sVillainLine = 0;

static void OnOpenText(uint16_t* textId, bool* loadFromMessageTable) {
    PlayState* play = gPlayState;

    if ((play == NULL) || (play->csCtx.state == CS_STATE_IDLE) || !GdfVillain_On(play)) {
        return;
    }
    // His own lines, scene by scene
    for (const VillainScripted& v : sScripted) {
        if (v.id != *textId) {
            continue;
        }
        std::string text = v.text;
        if (text.back() != '\x02') {
            text += '\x02';
        }
        CustomMessage msg = CustomMessage(text, TEXTBOX_TYPE_BLACK, TEXTBOX_POS_BOTTOM);
        msg.LoadIntoFont();
        *loadFromMessageTable = false;
        PlayVoice(v.sfx[0]);
        sVoiceLine = &v;
        sVoiceIdx = 0;
        sVoiceT = v.delay[0] ? (s16)(v.delay[0] + 20) : (s16)-1;
        return;
    }
    if (!GdfVillain_SpeaksAlone(play)) {
        return;
    }
    // Any other line in these cutscenes is the villain's (Ganondorf's, now Link's)
    s32 i = sVillainLine++ % ARRAY_COUNT(sVillainLines);
    CustomMessage msg = CustomMessage(GdfFitBoxes(sVillainLines[i].text), TEXTBOX_TYPE_BLACK, TEXTBOX_POS_BOTTOM);

    msg.AutoFormat();
    msg.LoadIntoFont();
    *loadFromMessageTable = false;
    PlayVoice(sVillainLines[i].sfx);
}

static void OnFrame() {
    if ((sVoiceT < 0) || (sVoiceLine == nullptr)) {
        return;
    }
    if (--sVoiceT == 0) {
        sVoiceIdx++;
        if ((sVoiceIdx >= 4) || (sVoiceLine->sfx[sVoiceIdx] == 0)) {
            sVoiceT = -1;
            return;
        }
        PlayVoice(sVoiceLine->sfx[sVoiceIdx]);
        sVoiceT = sVoiceLine->delay[sVoiceIdx] ? (s16)(sVoiceLine->delay[sVoiceIdx] + 20) : (s16)-1;
    }
}

static void OnSceneInit(int16_t) {
    sVillainLine = 0;
    sVoiceT = -1;
    sVoiceLine = nullptr;
}

static void RegisterVillainLink() {
    GameInteractor::Instance->RegisterGameHook<GameInteractor::OnOpenText>(OnOpenText);
    GameInteractor::Instance->RegisterGameHook<GameInteractor::OnSceneInit>(OnSceneInit);
    GameInteractor::Instance->RegisterGameHook<GameInteractor::OnGameFrameUpdate>(OnFrame);
}

static RegisterShipInitFunc initFunc(RegisterVillainLink, {});
