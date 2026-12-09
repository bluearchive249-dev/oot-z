# Zwei's sounds (oot-z)

Copy this folder beside the game (`zwei_sounds/` next to soh.exe, or into `mods/`). Every .wav or .ogg here is
loaded at start-up; `name_1`, `name_2`... are variants of `name`, one picked at random each time.

Made by `tools/zwei/make_zwei_sounds.py` (synthesized, no samples): gunshot, casing, reload, step, run, punch,
heavy, gore, whoosh, slam.

## His voice (not included: the author's own, or generated)
A gravelly man's voice. Each name may have variants (`voice_attack_1.wav`, `voice_attack_2.wav`...):

| Name | When |
|---|---|
| `voice_attack` | light blows (now and then) |
| `voice_heavy` | the big blows (uppercut, spin, knee, execution) |
| `voice_jump` | jumps, wall kicks, dashes |
| `voice_hurt` | taking a hit |
| `voice_land` | a hard landing |
| `voice_taunt` | a quip with no recording of its own |
| `quip_01` ... `quip_10` | the quips after a fight (the words are shown on screen either way) |

Quips: 01 "Hmph. It's already over?" 02 "Pathetic! Where's the challenge in this?" 03 "I need a smoke..."
04 "...Another day in this city." 05 "Tch. Didn't even break a sweat." 06 "Next time, bring friends."
07 "That all you got?" 08 "Should've stayed in bed." 09 "Too slow. Way too slow."
10 "Wake me when it gets interesting."

Without voice files, Link's own voice is used, pitched down (`zwei.voice_pitch`).
