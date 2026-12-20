# CabMicIR Radial
CabMicIR is an open-source JUCE audio plugin project for position-aware guitar cabinet impulse-response convolution. The intended product is one plugin that ships as VST3 and Standalone on Windows, macOS, and Linux, plus AU on macOS.

> **Current status:** The editor uses one shared circular 2D speaker/IR field with up to eight WAV impulse responses placed at adjustable angles. Mic A and Mic B have separate draggable X/Y markers and independently normalized IR blends. Each microphone has its own convolution engine, depth/manual delay, gain, pan, polarity, enable state, and host automation. Both positions, the shared IR file paths, and per-slot angles are stored in the DAW project state. Depth is controlled per mic and is converted to acoustic travel time at 343 m/s.

## Architecture

There is exactly one plugin declaration and one plugin processor:

```cmake
juce_add_plugin(CabMicIR ...)
```

JUCE creates format-specific build products from that declaration. `PluginProcessor`, `PluginEditor`, `IRLibrary`, `PositionInterpolator`, `ConvolutionEngine`, `FractionalDelay`, and `CabinetView` are internal modules compiled into the same `CabMicIR` target; none is a separate plugin.

## Source layout

```text
CabMicIR/
├── .github/workflows/build.yml
├── Source/
│   ├── PluginProcessor.h/.cpp
│   ├── PluginEditor.h/.cpp
│   ├── IRLibrary.h/.cpp
│   ├── PositionInterpolator.h/.cpp
│   ├── ConvolutionEngine.h/.cpp
│   ├── FractionalDelay.h/.cpp
│   └── GUI/
│       └── CabinetView.h/.cpp
├── Tests/
│   └── PositioningTests.cpp
├── .gitignore
├── CMakeLists.txt
├── LICENSE
└── README.md
```

## Requirements

- CMake 3.22 or newer
- C++20 toolchain
- Git
- Windows: Visual Studio 2022 with the Desktop development with C++ workload
- macOS: Xcode command-line tools
- Linux: GCC or Clang, ALSA/JACK, FreeType, X11 and OpenGL development packages

JUCE 9.0.7 is fetched and pinned by CMake FetchContent. No JUCE submodule checkout is required.

### Linux packages (Ubuntu 24.04)

```bash
sudo apt-get update
sudo apt-get install --yes \
  build-essential cmake git \
  libasound2-dev libjack-jackd2-dev ladspa-sdk \
  libfreetype6-dev libfontconfig1-dev \
  libx11-dev libxcomposite-dev libxcursor-dev libxext-dev \
  libxinerama-dev libxrandr-dev libxrender-dev \
  libglu1-mesa-dev mesa-common-dev
```

## Build

Full plugin build (fetches JUCE 9.0.7):

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

Run the standalone positioning tests without downloading JUCE:

```bash
cmake -S . -B build-tests -DCABMICIR_BUILD_PLUGIN=OFF -DBUILD_TESTING=ON
cmake --build build-tests --parallel
ctest --test-dir build-tests --output-on-failure
```

On macOS, the CI workflow builds a Universal binary:

```bash
cmake -S . -B build \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64" \
  -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0
cmake --build build --config Release --parallel
```

Build products are written beneath `build/CabMicIR_artefacts/Release/`.

## IR filename parsing and interpolation

The default parser accepts WAV filenames such as `OD-M212-P50-DYN-57-P05-10-L.wav` (including uppercase `.WAV` and absolute paths). Other extensions are rejected. Its regex uses capture groups for amp family, cabinet, speaker, microphone, X, Y, and an optional suffix. Coordinates are parsed as numeric values; the `L` suffix is stored as a variant label and has no assumed acoustic meaning.

Interpolation filters out disabled, excluded, and non-finite coordinate nodes, rejects invalid query coordinates and invalid coordinate tolerances, then applies the selected variant policy (`Exact`, `Prefer`, or `Ignore`). A complete four-corner cell uses bilinear weights. If any corner is absent, the implementation falls back to the configured K nearest nodes using Shepard IDW with power 2–4. Linear and square-root/equal-power weight curves are available; both are normalized to sum to one. A matching coordinate returns a single unit-weight node, while an unavailable microphone model returns `NoData`.

## Convolution and depth delay (Step 3)

`FractionalDelay` provides per-channel delay with four-point Lagrange interpolation and smoothed delay/gain changes. Its delay is specified in samples or milliseconds and is clamped to the prepared maximum. Prepare it before audio processing; `process()` performs no buffer resizing.

`ConvolutionEngine` owns a fixed pool of up to eight JUCE partitioned convolvers. IR audio is supplied as in-memory buffers, so changing a selected IR set does not require disk access in the audio callback. The supplied non-negative blend weights are normalized; each slot's weight is sample-smoothed during transitions, while JUCE handles replacement of an IR inside an individual convolver. Dry/wet is smoothed, and bypass leaves the input untouched. Call `setImpulseResponses()` from a non-audio thread, not from `process()`.

Depth-to-delay follows the requested acoustic path-length mapping (343 m/s):

`delay_ms = (delta_Y / Y_units_per_meter) / 343.0 * 1000.0 + manual_trim_ms`

A positive `delta_Y` means the microphone moved backward and therefore adds delay. The function returns the trim unchanged for invalid scale/coordinate inputs. The engine accepts mono or stereo IR buffers and supports mono or stereo processing. The dual-microphone processor integration is described below.

## Processor integration (Step 4)

`PluginProcessor` now owns two independent microphone paths. Each path has its own convolution pool and fractional delay, then applies smoothed gain, polarity, and pan before the two microphone signals are summed. The global dry/wet control uses an equal-power crossfade; output-gain changes are smoothed. Bypass is transparent. Until at least one microphone has an IR assigned, the processor also remains a transparent pass-through.

The processor supports mono-in/mono-out, mono-in/stereo-out, and stereo-in/stereo-out. A mono input is duplicated for stereo processing; mono IRs can be used on either mono or stereo buses. The host parameter tree contains: `bypass`, `dryWet`, `outputGainDb`, plus `micA` and `micB` groups (`Enabled`, `X`, `Y`, `DepthCm`, `GainDb`, `Pan`, `Polarity`, `DelayMs`, `UseDepthDelay`). Both microphones' position and audio parameters are host-automatable and saved in the project state. Each mic position independently drives its own weights against the shared IR map, including when the editor is closed.

IR blends are assigned through `setMicImpulseResponses(microphoneIndex, responses)` from a control/message thread. Up to eight weighted IRs are accepted per microphone. Their buffers are retained so the engine can rebuild after a sample-rate or bus-layout change. The project state serializes APVTS parameters, a state-version marker, and the per-microphone WAV file paths. The editor attempts to restore existing files when opened; missing paths are retained and reported so they can be relinked.

Depth delay uses centimeters behind the cabinet reference plane and adds the acoustic travel-time offset at 343 m/s. Both depth and manual delay are non-negative, matching the causal delay line. Manual delay is limited to 0–20 ms; depth is limited to 0–100 cm.

## GitHub Actions

The workflow runs a JUCE-independent positioning-test job on every push and pull request, then builds Windows x64, macOS Universal, and Linux x64. The platform jobs upload the generated plugin products as workflow artifacts. The independent test job can still run when JUCE download or a platform plugin build fails.

## Licensing

CabMicIR is licensed under the GNU Affero General Public License v3.0 only; see [LICENSE](LICENSE). JUCE 9.0.7 itself is separately dual-licensed under AGPLv3 or the commercial JUCE licence. If the project is distributed or used in a way that does not comply with the AGPLv3 option, a commercial JUCE licence may be required. Review the JUCE licence terms before distributing binaries: <https://github.com/juce-framework/JUCE/blob/9.0.7/LICENSE.md>.

## Roadmap

1. Repository structure, single-target CMake, CI workflow.
2. IR filename parser, coordinate/variant model, sparse-grid bilinear + IDW interpolation, unit tests.
3. Fractional delay, convolution engine, crossfading, and depth-to-delay mapping. (Implemented.)
4. Processor routing, single/dual-mic parameters, pan, polarity, delay, and state persistence. (Implemented.)
5. Cabinet view, draggable microphones, active IR weights, automatic position interpolation, and manual IR map editor.
6. Edge cases, CPU optimisation, documentation, and polish. (Source implementation complete; full JUCE build still requires CI or a network-enabled build host.)

## Step 5 — cabinet view and IR assignment UI

The current editor presents one circular speaker field. Up to eight WAV impulse responses can be loaded into independent slots; each occupied IR appears as a draggable anchor on the circumference and can be moved to any angle. Mic A and Mic B have independently draggable markers inside the field and update their own host-automatable X/Y parameters. Each mic receives a separate distance-based normalized blend from the same spatial IR set; the two weight distributions are visible separately on the IR anchors. The IR list supports adding, replacing, and clearing individual files. Gain, pan, depth, manual delay, polarity inversion, depth-to-delay enable, and microphone enable controls are available independently for both mics.

To keep convolution replacement safe, the audio callback uses a non-blocking lock around the shared convolution engines. If an IR set is being replaced, that short processing chunk passes through rather than waiting on the message thread. This avoids blocking the real-time thread, at the cost of a brief transparent pass-through during a load or weight update.

IR file paths are serialized per microphone. When the editor is recreated, existing files are reloaded; missing files are reported and their paths remain in the saved state for manual relinking.


## Step 6 — interpolation, persistence, and hardening

Dragging either microphone now updates its independent radial distance blend in real time, both with the editor open and from host automation while the editor is closed. The separate metadata-based filename/grid interpolator remains available in the core library for exact, bilinear, or sparse K-nearest maps. The circular editor's current shared spatial IR map uses normalized inverse-distance weighting and never guesses a filename-derived grid when the filenames are ambiguous.

Interpolation updates the convolver slots' atomic target weights directly. It does not reload impulse responses or allocate memory in the audio callback. Weight transitions are smoothed by the convolution engine. Manual row sliders use the same lightweight weight-update path.

The host state now stores each microphone's WAV paths in a versioned `IRFilePaths` subtree. When an editor is created, it reloads paths that still exist. Missing paths are reported and retained in the state so users can relink the source files. IR sample data remains cached in memory during the processor lifetime and is rebuilt for a new sample rate or bus layout.

The WAV reader now requests the complete destination sample count (rather than the channel count), preventing truncated IR reads. Positioning tests, source-path checks, workflow YAML parsing, and the single-plugin-target check pass locally. The complete JUCE VST3/Standalone build has not been verified in this offline environment; CI on a network-enabled runner remains the authoritative full-build check.


## Build configuration

`CABMICIR_BUILD_PLUGIN` defaults to `ON` and controls whether CMake fetches JUCE and configures the plugin target. Set it to `OFF` to configure only the JUCE-independent C++ tests. The test executable is not a plugin target; the project still has exactly one `juce_add_plugin(CabMicIR ...)` declaration.


## Step 9 — input validation and numeric hardening

The IR filename parser now accepts only `.wav`/`.WAV` files, while still supporting absolute paths. It rejects unsupported extensions and coordinate strings that overflow numeric conversion. The convolution engine accumulates target blend weights in double precision before normalization, avoiding overflow when several large finite float weights are supplied. Added parser regression tests cover absolute paths, uppercase extensions, unsupported formats, and numeric overflow.


## Per-IR radial processing (0.2.0)

Each loaded impulse now receives its own distance-derived gain and delay for Mic A and Mic B independently. The two mode switches are separate:

- **Distance → Gain** applies the radial proximity gain curve to each impulse. Turning it off sets that per-IR gain to unity without disabling its distance delay.
- **Distance → Delay** applies an individual 0–12 ms radial delay to each impulse. Turning it off sets the per-IR delay to zero without disabling its distance gain.

Each IR slot has independent **Solo** and **Mute** controls. Multiple Solo slots can remain active together; Mute always takes precedence. A muted point is red, a soloed point is yellow, and the audio mix follows the same state even when the editor is closed.

Hovering an occupied perimeter point displays its current distance-derived gain and delay for both microphones. **Randomize** gives all loaded points a randomized, non-overlapping distribution around the perimeter. **Evenly space** arranges only the loaded points at equal angular intervals. Both arrangements are saved with the project state.

Per-IR processing occurs after each IR's convolution and before summation, so its delay and gain cannot inadvertently affect the other impulse responses. The existing per-microphone depth delay, level, pan and polarity controls remain independent.


## Independent per-IR pan

Every loaded IR slot has its own host-automatable pan control from full left (-1) through centre (0) to full right (+1). The setting is applied to that impulse's stereo convolution output before it is summed with the other impulses. It is independent of Mic A/Mic B pan, so each impulse can occupy its own stereo position within either microphone's spatial blend. The centre position preserves both channel levels; moving left or right smoothly attenuates the opposite channel. Per-slot pan values are stored in the DAW project state.


**Blend behavior clarification:** Distance-derived gain is not applied twice. Audible IRs have equal normalized base blend weights (after Solo/Mute gating). The radial distance affects only the separate per-IR gain and delay controls, so disabling distance gain truly leaves only distance-derived delay changes; disabling distance delay truly leaves only distance-derived gain changes.
