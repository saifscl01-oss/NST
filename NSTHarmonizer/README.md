# NSTHarmonizer

A vocal harmonizer plugin (Audio Unit for Logic Pro, plus VST3 and Standalone). One lead vocal goes in and up to 8 harmony voices come out. Each voice has its own pitch correction, formant ("gender") control, humanize and doubling.

Status: **v0.1**. The DSP engine and the plugin are built and tested on Linux. The AU still needs a build on a Mac (steps below).

## Features

| Area | What it does |
|---|---|
| Harmony modes | **Scale** (diatonic intervals in the key), **Chord** (Nth chord tone above/below the lead, with the chord set by hand, from MIDI, or from a progression that follows the song position), **MIDI** (voices sing the notes you play), **Fixed** (strict semitone transposition) |
| Per-voice tuning | Retune speed (0 ms = hard snap), tuning strength (100% = locked to the note, 0% = keeps the lead's natural pitch movement) |
| Per-voice character | Gender/formant ±12 st, vibrato, humanize (random pitch drift and timing), Double (adds a second singer panned opposite), level, pan, mute, solo |
| Lead | Optional pitch correction of the lead itself, level and pan |
| Quality | **Track** has 12.5 ms latency, for singing through it live. **Mix** has 50 ms latency for cleaner pitch tracking; Logic compensates for it automatically. |
| Presets | 20 factory presets that change the voices but **never the key**, so you can click through them safely. User presets save as `.nsthpreset` files in `~/Music/NSTHarmonizer/Presets`. Factory presets also show up in Logic's preset menu. |

## Building on the Mac (Logic AU)

Requirements: Xcode (with its command-line tools) and CMake 3.22 or newer (`brew install cmake`).

```bash
cd NSTHarmonizer
cmake -B build-mac -G Xcode -DNSTH_BUILD_TESTS=ON
cmake --build build-mac --config Release --target NSTHarmonizer_AU
# install for Logic:
cp -R build-mac/NSTHarmonizer_artefacts/Release/AU/NSTHarmonizer.component ~/Library/Audio/Plug-Ins/Components/
# validate like Logic does:
auval -v aumf Nsth Nstx
```

JUCE 8.0.4 is downloaded automatically the first time you configure. To build offline, point `-DNSTH_JUCE_DIR=/path/to/JUCE` at a local copy.

If Logic doesn't list the plugin, run `killall -9 AudioComponentRegistrar` and reopen Logic, or rescan it in Logic's Plug-in Manager.

### Using it in Logic

* Insert it on a mono or stereo vocal track. It appears under **Audio FX → NST → NSTHarmonizer**.
* **MIDI mode / chord from MIDI:** create a Software Instrument track to play or draw the chords on. In the NSTHarmonizer window, use the **Side Chain** MIDI menu at the top right to pick that track. This works because the AU is registered as a *MIDI-controlled effect* (`aumf`).
* **Chord progression:** switch to Chord mode, turn on *Follow progression*, and set up to 8 chords with their lengths in beats. The progression loops along with Logic's song position.
* Use **Track** quality while recording and **Mix** for playback and bouncing.

## Linux / CI build (development)

```bash
sudo apt install libasound2-dev libx11-dev libxinerama-dev libxrandr-dev libxcursor-dev \
                 libfreetype-dev libfontconfig1-dev libgl1-mesa-dev
cmake -B build -G Ninja
cmake --build build
./build/nsth_tests                       # DSP test suite
./build/nsth_hosttest_artefacts/Release/nsth_hosttest \
    build/NSTHarmonizer_artefacts/Release/VST3/NSTHarmonizer.vst3   # loads the VST3 like a DAW (needs a display or Xvfb)
```

DSP only (no JUCE, very fast to build): `cmake -B build-tests -DNSTH_BUILD_PLUGIN=OFF`.

Run a real vocal through a preset offline:

```bash
./build-tests/nsth_tests --list-presets
./build-tests/nsth_tests --render vocal.wav out.wav <preset> <key 0-11> <scale 0-11>
```

## How it works

```
lead in ─► YIN pitch tracker (FFT, every 5 ms)
        ─► pitch marks: one per vocal-cord cycle, aligned by waveform similarity
        ─► for each of 8 voices (+ its optional double):
              target note (Scale / Chord / MIDI / Fixed)
              → pitch correction (retune speed, strength)
              → humanize (drift, vibrato, timing, detune)
              → TD-PSOLA: re-space the grains to set pitch, resample them to set formant
        ─► constant-power pan and mix, plus the dry (or tuned) lead
```

* **PSOLA** (pitch-synchronous overlap-add) keeps the singer's formants by design. A 5th down doesn't turn muddy and a 3rd up doesn't go chipmunk unless you move the Gender knob. A test checks this.
* Unvoiced sounds (s, t, breaths) are copied into the harmonies at the **Consonants** level. Lower it to avoid stacked "s" sounds.
* The engine (`Source/dsp`) is plain C++17 with no JUCE dependency and does no allocation in `process()`.

## Code map

```
Source/dsp/       PitchDetector (YIN), Harmony (scales/chords), HarmonizerEngine (PSOLA voices),
                  FactoryPresets, EngineParams
Source/plugin/    JUCE processor (MIDI, progression, state, presets), parameters, editor, look & feel
tests/            EngineTests (accuracy, levels, formants, latency, performance), HostTest (loads VST3)
```

## Test results (Linux, 48 kHz, synthetic singer)

* Harmony pitch accuracy: 2–4 cents median error, worst note under 7 cents, in all modes and both quality settings.
* Output level stays within 2 dB from −12 to +12 semitones.
* Dry lead is sample-aligned with the reported latency in both modes.
* All 8 voices doubled plus a tuned lead use about **4% of one CPU core**.
* VST3 checks: mono→stereo and stereo→stereo layouts; 44.1, 48 and 96 kHz; block sizes 32, 333 and 1024; MIDI note handling; state recall; random automation; editor opens and closes.

## Roadmap / next steps

1. Build the AU on the Mac, run `auval`, and test in Logic (MIDI side-chain, latency compensation, automation).
2. Tune by ear on real vocals (male/female, breathy/belted) and compare against reference renders.
3. Possible additions: multi-output (each voice on its own Logic aux), key/chord detection from audio, a per-voice pitch graph, a resizable UI, and a smarter MIDI voicing option (keeping voices near the lead).

## Licence note

The plugin is built on JUCE. JUCE is free under AGPLv3, which means the source must be published if you distribute the plugin. Closed-source sales need a JUCE commercial licence.
