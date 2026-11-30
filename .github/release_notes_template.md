<!--
The body of every GitHub release, with {{TAG}} substituted when the release is cut.
-->
## Prince of Persia: The Sands of Time — PS Vita {{TAG}}

A native PS Vita port of Gameloft's *Prince of Persia: The Sands of Time* (2003, J2ME, Nokia
Series 60): the original game's own code translated to C++, presented on the Vita's 960x544 screen.
All eight levels, the sand powers, the menus, sound and saving work.

### Getting it running

1. Download `pop_sot_vita.vpk` below and install it with VitaShell (TITLE_ID `POPS00001`).
2. Copy your own copy of the Series 60 (176x208, MIDlet 1.1.0) `.jar` to `ux0:data/PoPSOT/`.
3. Start **Prince of Persia SoT** from the LiveArea.

Without a `.jar` the port shows *Game data not found* and writes the reason to
`ux0:data/PoPSOT/pop.log`.

### This download does not include the game

It cannot: the game belongs to its rights holders. You supply your own copy.

### What's in it

- 960x544 full screen, 16:9, with the PC port's wider view (366 game columns instead of 176);
  nothing is stretched.
- The original 12.5 logic steps a second, no interpolation.
- Sound: the phone's ringing tones and MIDI music parsed and synthesized in software to
  SceAudioOut (48 kHz stereo), one source at a time, honouring the game's Sound: On/Off setting.
- D-Pad or left stick, Cross/Circle jump, Square sword, Triangle `*`, Select `#`, L/R soft keys,
  Start `0`, Select+Start quits.

### Notes

- Saves live in `ux0:data/PoPSOT/saves/`. The port's log is `ux0:data/PoPSOT/pop.log`.
- No complete human playthrough on the console has been recorded; please report anything that goes
  wrong at https://github.com/LokiDSx/Prince-of-Persia-TheSandsofTime-PSVita/issues.

*Prince of Persia* is a trademark of Ubisoft; the J2ME game was made by Gameloft. This project is
not affiliated with or endorsed by either.
