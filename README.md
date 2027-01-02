# CabMicIR Spatial

Open-source JUCE plugin that blends up to eight guitar cabinet impulse responses (WAV) on a circular
field. Dragging the "microphone" changes the level and delay of every IR independently.

This is a **creative phase mixer, not a physical microphone model**: the default 12 ms of distance
delay corresponds to about 4 m of air, and a 1 ms difference between two IRs already puts the first
comb-filter notch at 500 Hz. The response graph shows what a position does to the tone.

Formats: VST3 and Standalone (Windows, macOS, Linux), AU on macOS.

## Features

- Eight IR slots on fixed positions; per slot solo, mute, polarity, pan, volume, high-pass, low-pass.
- Distance → gain and distance → delay (0–24 ms), switchable independently.
- Optional onset alignment (delays earlier IRs; files are never modified).
- Frequency response graph: the whole blend and the selected IR, with a cursor readout.
- One colour per IR across the list, field and graph; volume, pan, low cut and high cut knobs per IR.
- Optional "Position sets pan": the side of the field an IR sits on sets its pan.
- Resizable from 1100×700; window size and view switches are saved with the project.
- Phase search: positions where the audible IRs sum most coherently. The deviation in degrees is the
  magnitude-weighted difference between each IR's phase and the phase of the sum, 80 Hz – 5 kHz.
- A/B comparison of the whole setup, stored with the project.
- Export of the current blend as one 32-bit float WAV (slot processing only: no mic strip, dry/wet,
  output gain or bypass).

Filters are fully bypassed at the ends of their ranges (low-pass 20 kHz, high-pass 0 Hz). Mono-in /
stereo-out uses the same balance law as stereo, so a centred source is not attenuated.

## Signal flow

For each slot: convolution → distance/alignment delay and gain → high-pass → low-pass → polarity,
volume, pan, equal share among audible slots. The sum then goes through the mic strip (delay, gain,
pan, polarity), dry/wet (equal power) and output gain. With no IR loaded, or bypassed, the input
passes through untouched (with a short fade when switching).

## Source layout

```text
Source/
  PluginProcessor    host interface, IR ownership, state, A/B, export
  Parameters         parameter layout
  ConvolutionEngine  eight convolvers, lock-free IR hand-over
  IrData             decoded, immutable impulse response
  BlendModel.h       one definition of the mix (audio, export, analysis, UI)
  RadialMixer        field geometry
  FractionalDelay    four-point Lagrange delay
  SlotFilter.h       one-pole filter coefficients
  PhaseAlignmentAnalyzer, Analysis/   response model and background worker
  PluginEditor, GUI/                  interface
Tests/
```

## Threading rules

- The audio thread never locks, waits, allocates or frees.
- A new IR is prepared completely on the calling thread, handed to the audio thread through an atomic
  pointer, crossfaded over 50 ms and handed back for deletion.
- IRs belong to the processor, so a session sounds right without the editor ever being opened.
- All convolvers share one JUCE loader queue, which allows one producer at a time. The control side
  holds a flag while loading; the audio side only tries it (when clearing tails).

## Project state

`IRFilePaths/MicA` holds eight `File` entries (path and angle), one per slot, compatible with 0.10.
A missing file keeps its path. IR audio is not embedded in the project.

## Build

Requirements: CMake 3.22+, a C++20 compiler, Git. JUCE 9.0.7 is fetched by CMake.

Linux (Ubuntu 24.04) packages:

```bash
sudo apt-get install --yes build-essential cmake git \
  libasound2-dev libjack-jackd2-dev ladspa-sdk libfreetype6-dev libfontconfig1-dev \
  libx11-dev libxcomposite-dev libxcursor-dev libxext-dev libxi-dev libxinerama-dev \
  libxrandr-dev libxrender-dev libglu1-mesa-dev mesa-common-dev
```

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

macOS Universal: add `-DCMAKE_OSX_ARCHITECTURES="arm64;x86_64" -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0`.

Geometry and analyzer tests only, without JUCE: add `-DCABMICIR_BUILD_PLUGIN=OFF`.

The processor tests include concurrent-editing stress tests. To check them for data races, build with
`-fsanitize=thread`.

## Licensing

GNU AGPL v3.0 only; see [LICENSE](LICENSE). JUCE 9.0.7 is dual-licensed under AGPLv3 or a commercial
licence: <https://github.com/juce-framework/JUCE/blob/9.0.7/LICENSE.md>.
