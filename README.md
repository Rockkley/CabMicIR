# CabMicIR Spatial 0.2.0

A two-microphone, position-aware guitar cabinet impulse-response processor built with JUCE 9.

## Features

- Circular speaker field with two draggable microphone markers.
- Independent horizontal position and front/back depth for Mic A and Mic B.
- Four-neighbour inverse-distance IR interpolation, recalculated as a mic moves.
- Depth-derived propagation delay (about 2.915 ms per metre), plus an independent manual delay per mic.
- Per-mic level, pan, polarity inversion and enable controls.
- Wet/dry mix and output level.
- IR paths persist in the DAW project state. Imported IRs are copied to the user's application-data folder.
- Distinct VST3 identity: CabMicIR Spatial, plugin code CmS2, allowing it to coexist with an older CabMicIR build.

## Loading an IR set

Use LOAD IR SET for Mic A or Mic B and select one or more WAV/AIFF files. Add normalized position tags to filenames:

- SM57_x-1.0_d0.0.wav — far left, at the grille.
- SM57_x0.0_d0.5.wav — cone centre, 50 cm depth.
- SM57_x1.0_d1.0.wav — far right, 100 cm depth.

x is horizontal position from -1 (left) to +1 (right). d is depth from 0 (grille plane) to 1 (one metre from the grille). Tags are optional; untagged files selected together are distributed along the horizontal axis.

The plugin blends the four nearest measured IRs using normalized inverse-distance weights. Use IRs with consistent recording gain, sample rate and polarity. A single IR remains a fixed tonal response, while depth continues to change propagation delay.

## Delay model

Total delay = manual delay + depth in metres × 1000 / 343. Manual delay is adjustable from 0 to 20 ms.

## Build and install

Requires CMake 3.22+, C++20 and JUCE 9.0.7. On Windows:

    cmake -S . -B build -A x64 -DCABMICIR_BUILD_PLUGIN=ON -DBUILD_TESTING=ON
    cmake --build build --config Release --target CabMicIR_VST3 --parallel
    ctest --test-dir build -C Release --output-on-failure

The VST3 bundle is generated at build/CabMicIR_artefacts/Release/VST3/CabMicIR Spatial.vst3.
Copy the complete .vst3 folder to C:\Program Files\Common Files\VST3 and rescan plugins in the DAW.
