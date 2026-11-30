# Prince of Persia: The Sands of Time — PS Vita

![Prince of Persia: The Sands of Time Remastered](.github/social-preview.jpg)

A native PS Vita port of *Prince of Persia: The Sands of Time*, Gameloft's 2003 side-scrolling
*Prince of Persia* made for J2ME (mobile Java) phones. It is the original game's own code,
decompiled and translated to C++, not emulated: the engine is the one from the
[Windows remastered port](https://github.com/samioan/pop-sot-j2me-remastered), and this repository
replaces its Win32 host with a Vita host on vita2d.

**Status: 1.0.0.** All eight levels, the sand powers, the menus, sound and saving work. At the
original 176-pixel width the engine matches the original game's code field for field across tens
of thousands of fuzzed ticks in every level. A complete human playthrough on the console has not
been recorded, so please [open an issue](https://github.com/LokiDSx/Prince-of-Persia-TheSandsofTime-PSVita/issues)
if anything goes wrong; `ux0:data/PoPSOT/pop.log` records what the port did.

| Original | This port | You supply |
|---|---|---|
| Nokia Series 60 build, 176x208, MIDlet 1.1.0 | `pop_sot_vita.vpk` (TITLE_ID `POPS00001`) | `PrinceOfPersia-TheSandsOfTime.jar` (that build) |

## Download and install

**The game is not included.** It belongs to its rights holders, so you need your own copy of the
Series 60 `.jar` (SHA-256 `40e7115a...`). Other builds with the same layout are loaded with a
warning in the log and are untested.

1. Download `pop_sot_vita.vpk` from the
   [Releases page](https://github.com/LokiDSx/Prince-of-Persia-TheSandsofTime-PSVita/releases) and install it with
   VitaShell, or copy it to the memory card and install it from there.
2. Copy your `.jar` into `ux0:data/PoPSOT/` (create the folder if it is not there yet).
3. Start **Prince of Persia SoT** from the LiveArea.

The VPK contains only the game executable and its bubble artwork. Without a `.jar` the port starts,
shows *Game data not found*, writes the reason to `pop.log` and exits.

## What the port adds

| | |
|---|---|
| Screen | 960x544, full screen, 16:9 |
| View | 366 game columns instead of 176, the same widescreen view the PC port shows; sprites and the HUD are not stretched |
| Game speed | The original 12.5 logic steps a second; no interpolation, the engine's frames are drawn as it makes them |
| Sound | Ringing tones and MIDI music parsed as on the phone and synthesized in software to SceAudioOut (48 kHz stereo); WAVs are resampled. One source at a time, as on the handsets, and the game's **Sound: On/Off** setting is respected |
| Controls | Buttons and the left stick |
| Saving | In `ux0:data/PoPSOT/saves/`, the same save format as the desktop port |

### Controls

| Vita | Game |
|---|---|
| D-Pad, left stick | Move, menu navigation |
| Cross, Circle | Jump in play (the game's Up key); confirm in menus and prompts |
| Square | Sword (the game's Fire key) |
| Triangle | `*` |
| Select | `#` |
| L, R | Soft keys |
| Start | `0` |
| Select + Start | Quit to the LiveArea |

## Troubleshooting

The music and sound effects are the phone's ringing tones turned into note events and played by a
small square-wave synthesizer, so they sound different from the phone; that is expected.

Everything the port reads and writes is in `ux0:data/PoPSOT/`:

| Path | Contents |
|---|---|
| `*.jar` | Your game copy; the first `.jar` in the folder is used |
| `data/` | An extracted JAR may be used instead of a `.jar` |
| `saves/` | Save games |
| `pop.log` | Log: JAR hash, resource count, audio port, errors (appended on every run) |

## How it was made

The JAR is plain JVM bytecode with obfuscated names, so
[Vineflower](https://github.com/Vineflower/vineflower) recovers close-to-original Java. The classes
were renamed (Game, Actor, Prince, Level, Sprite), decompiler artifacts were checked against the
original bytecode (`tools/check_narrowing.py`), and the result compile-checks.

The port is translated mechanically: `tools/j2cpp` turns that Java into C++ on a small hand-written
Java/MIDP runtime. Desktop changes (widescreen, the options screen, interpolation markers, the input
buffer) are exact-text patches applied during translation (`tools/port_patches.py`,
`tools/port_java`), so the reference Java stays a plain decompile. Every patch returns the original
value in the original configuration, and `tools/check_engine.py` runs the original class files on a
JVM beside the built engine and fails on the first tick whose state differs.

The Vita build reuses that engine unchanged: `sot/port/vita/host_vita.cpp` implements the same host
hooks the Win32 host does on top of vita2d (presentation, input, files), `audio_vita.cpp` feeds
SceAudioOut from the portable ringing-tone/MIDI parsers, and `font_atlas.cpp` draws the port's own
messages with a bitmap font. The Windows host, launcher and installer are not part of this target.

## Repository layout

| Path | Contents |
|---|---|
| `sot/decompiled/` | Raw Vineflower output (generated) |
| `sot/src/` | Renamed reference Java with bytecode-verified fixes (generated) |
| `sot/docs/` | [ROADMAP.md](sot/docs/ROADMAP.md), [NATIVE_ENGINE.md](sot/docs/NATIVE_ENGINE.md), `names.map` |
| `sot/port/gen/` | The reference Java translated to C++ (generated, tracked) |
| `sot/port/engine/` | Java/MIDP runtime, glue, the Win32 host and the portable tone/MIDI parsers |
| `sot/port/vita/` | The PS Vita host, audio, font atlas, bubble artwork (`sce_sys/`) and its CMake build |
| `tools/` | Pipeline and checks; see [tools/README.md](tools/README.md) |
| `roms/`, `sot/extracted/` | Your JAR and its contents (gitignored, never commit) |

## Building from source

The VPK is cross-compiled with [VitaSDK](https://vitasdk.org/); the engine checks still run on
Windows, where the reference workflow lives. You need VitaSDK, CMake 3.16+, Ninja and, for the
checks, Python 3.10+ and a JDK 17+.

```bash
export VITASDK=/c/vitasdk
export PATH="$VITASDK/bin:$PATH"
cmake -S sot/port/vita -B sot/port/vita/build -G Ninja \
      -DCMAKE_TOOLCHAIN_FILE=sot/port/vita/toolchain.cmake \
      -DCMAKE_BUILD_TYPE=Release
cmake --build sot/port/vita/build
```

The result is `sot/port/vita/build/pop_sot_vita.vpk` (TITLE_ID `POPS00001`, version `01.00`),
built from `sot/port/gen` plus the Vita host. `pop_sot_probe` is a headless executable built by the
same project; it proves the engine links and ticks on the console.

To validate the engine against the original game's bytecode, or to regenerate the translated C++:

```powershell
.\setup.ps1 -Jar <PrinceOfPersia-TheSandsOfTime.jar>   # once: tools, reference Java, C++, build, check
python tools/gen_port.py              # regenerate sot/port/gen after Java or patch changes
python tools/check_engine.py          # original bytecode vs. the built engine (also --levels)
```

CI builds the Windows target without any game data; the Vita build is made from the same sources.

## Releases

Releases carry the VPK as their only asset. The version is the tag (`v1.0.0`).

## Legal

This project is not affiliated with, endorsed by, or supported by Ubisoft, Gameloft, or the game's
original developers and publishers. *Prince of Persia* is a trademark of Ubisoft. See
[NOTICE.md](NOTICE.md) for attribution.
