# microKORG XL+ (personal recreation)

A software copy of the Korg microKORG XL+ for personal use: the real faceplate photo with working
controls, the hardware's menus and display, and a sound engine that follows the manual's signal path.
One codebase builds a VST3 plugin and a standalone Mac app.

![screenshot](docs/screenshot.png)

## Build

Needs Xcode's command line tools, CMake and Ninja. JUCE is downloaded into `build/` on the first run.

```bash
cmake -S . -B build -G Ninja -DXL_INSTALL_PLUGIN=ON
```

```bash
cmake --build build
```

`XL_INSTALL_PLUGIN=ON` copies the plugin to `~/Library/Audio/Plug-Ins/VST3/microKORG XL+.vst3`.
The standalone app is `build/MicroKorgXLPlus_artefacts/Release/Standalone/microKORG XL+.app`.

## Loading it in FL Studio

1. Open FL Studio, then Options > Manage plugins, and press "Find installed plugins".
2. In the Channel rack press "+", choose "More plugins...", and pick "microKORG XL+".

## Using it

Everything works where it sits on the photo.

- Knobs: drag up and down. They have end stops like the real pots.
- PROGRAM GENRE, PROGRAM CATEGORY and the function dial: drag up and down to step through the detents.
- Buttons: click. BANK SELECT: click to flip it, or drag it up or down.
- OCTAVE and TIMBRE SELECT: click the left or right half. They spring back like the real levers; the LEDs show the setting.
- Keys and wheels: click and drag. Playing lower on a key plays it harder.
- Letter keys play the keyboard chromatically from the lowest C: Z X C V B N M , . / then A to ', then Q to ],
  then 1 to 4. The window needs to be clicked first so it has the keyboard.
- Holding EXIT/SHIFT while doing something else: hold the computer's Shift key, since a mouse has one finger.

## Checking it without opening a window

```bash
./build/xl_snapshot_artefacts/Release/xl_snapshot snapshots
```

writes pictures of the panel in a few states and short WAV renders of 24 programs.

## Matching patches to recordings

`tools/fit/fit.py` fits one program to a monophonic demo clip: it works out which notes were played, then
searches patch values until the engine playing those notes has the same harmonics and the same note attack
and tail. Results land in `patches/fitted/`; `tools/fit/embed.py` then builds them into the plugin.

```bash
python tools/fit/fit.py A53 reference/clips/03_0053.0s_A53_8VESAW_synth.wav
```

It needs librosa, soundfile, cma and scipy. So far the 16 lead programs are fitted, from an average of 9 dB
off per harmonic to 3 dB. That is a match by measurement of tone and envelope only: effects, modulation and
anything polyphonic are not fitted yet.

## Layout

- `src/model`: the front panel as a state machine (menus, display text, LEDs, programs). No audio, no windows.
- `src/engine`: the synth voices, arpeggiator and 17 master effects.
- `src/plugin`, `src/ui`: the JUCE plugin, the photo faceplate and the LCD.
- `assets/layout.json`: where each control sits on the photo. `tools/retouch_faceplate.py` uses it to make
  `assets/generated/` (the photo with LEDs and LCD switched off, and the sprites for lit and moving parts).

## What is real and what is guessed

From the manual: every menu page, parameter name, range and display format, the button flows, the factory
program names, the effect list.

Guessed, and marked as such in the code:

- The sound of every factory program that is not yet fitted (all but the 16 leads). Korg publishes names
  only, so each of those is a stand-in built from its genre, category and name.
- Every curve that turns a 0 to 127 value into hertz, seconds or decibels.
- The PCM and DWGS oscillator waves, which are synthetic stand-ins.
- The play-mode display layout, INIT PROGRAM values, knob sweep (300 degrees), TEMPO range (20 to 300 BPM),
  the lowest key (C3), and which LEDs blink during a write.

Not built yet: the vocoder (those programs play their carrier dry), audio input, the CC MAP page, demo songs,
MIDI data dump, and scales other than equal temperament. Written programs live in the plugin's saved state.
