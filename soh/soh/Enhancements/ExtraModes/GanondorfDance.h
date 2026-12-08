#pragma once

// Play as Ganondorf: the dance emote and its song. The song is a .wav or .ogg the player puts in the ganondorf_songs folder
// (it isn't shipped); it's mixed into the game's sound output while he dances.

#ifdef __cplusplus
extern "C" {
#endif
#include <stdint.h>

// The menu asked for the dance (taken once, by him, when he's free to start it)
void GanondorfDance_Request(void);
int32_t GanondorfDance_TakeRequest(void);
// The song from the top (looping), with the area music faded down under it; and stopped, the area music back
void GanondorfDance_Start(void);
void GanondorfDance_Stop(void);
// Seconds into the song as it's heard, or -1 without one (no song file, or still loading)
float GanondorfDance_Time(void);
// He struts this frame (the "Strut Walk" at walking pace): strut.wav (or .ogg) plays on from where it last stopped, and fades out
// once the calls stop
void GanondorfStrut_Strutting(void);
// A boss fight's own music (the player's files in ganondorf_songs/hero: <name>_intro and <name>_loop, .ogg or .wav):
// keep calling it each frame while the fight is on (the intro once, then the loop over and over, the game's music
// silenced under it); once the calls stop it fades out and the game's music comes back. False while there's none
// (no such files: the game's own music stays)
int32_t GanondorfBossMusic_Keep(const char* name);
void GanondorfBossMusic_Preload(const char* name); // its files read ahead, so it starts the moment it's first kept
float GanondorfBossMusic_Time(void);               // seconds into it as heard (from its intro's top), -1 when not playing
// The audio thread: the song added into the game's mix (32 kHz stereo)
void GanondorfDance_Mix(int16_t* samples, uint32_t frames);

#ifdef __cplusplus
}
#endif
