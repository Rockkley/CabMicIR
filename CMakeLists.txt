cmake_minimum_required(VERSION 3.22)

project(CabMicIR VERSION 0.10.1 LANGUAGES C CXX)

# Keep the language baseline explicit and consistent across all plugin formats.
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(CABMICIR_BUILD_PLUGIN "Build the JUCE VST3/AU/Standalone plugin" ON)

if(CABMICIR_BUILD_PLUGIN)
    include(FetchContent)

    # Pin JUCE to a stable release. Do not track master/develop in reproducible builds.
    set(JUCE_BUILD_EXTRAS OFF CACHE BOOL "Disable JUCE extras" FORCE)
    set(JUCE_BUILD_EXAMPLES OFF CACHE BOOL "Disable JUCE examples" FORCE)
    set(JUCE_ENABLE_MODULE_SOURCE_GROUPS ON)

    FetchContent_Declare(
        JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        9.0.7
        GIT_SHALLOW    TRUE
    )
    FetchContent_MakeAvailable(JUCE)

    # AU is an Apple-only format. The plugin itself remains a single JUCE target.
    set(CABMICIR_FORMATS VST3 Standalone)
    if(APPLE)
        list(APPEND CABMICIR_FORMATS AU)
    endif()

    juce_add_binary_data(CabMicIRAssets
        SOURCES
            Assets/amp_dual_speaker.png
            Assets/mic_broadcast.png
            Assets/mic_condenser_stand.png
            Assets/mic_dynamic_ball.png
            Assets/mic_large_condenser.png
            Assets/mic_unknown.png
    )

    juce_add_plugin(CabMicIR
        COMPANY_NAME                "CabMicIR"
        BUNDLE_ID                   "org.cabmicir.spatial.plugin"
        PLUGIN_MANUFACTURER_CODE    CmIr
        PLUGIN_CODE                 CbS2
        PRODUCT_NAME                "CabMicIR Spatial"
        DESCRIPTION                 "Single-microphone spatial guitar cabinet impulse response convolution"
        FORMATS                     ${CABMICIR_FORMATS}
        IS_SYNTH                    FALSE
        NEEDS_MIDI_INPUT            FALSE
        NEEDS_MIDI_OUTPUT           FALSE
        IS_MIDI_EFFECT              FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS FALSE
        COPY_PLUGIN_AFTER_BUILD     FALSE
        VST3_CATEGORIES             Fx
        AU_MAIN_TYPE                kAudioUnitType_Effect
    )

    juce_generate_juce_header(CabMicIR)

    target_sources(CabMicIR
        PRIVATE
            Source/PluginProcessor.cpp
            Source/PluginProcessor.h
            Source/PluginEditor.cpp
            Source/PluginEditor.h
            Source/IRLibrary.cpp
            Source/IRLibrary.h
            Source/PositionInterpolator.cpp
            Source/PositionInterpolator.h
            Source/ConvolutionEngine.cpp
            Source/ConvolutionEngine.h
            Source/RadialMixer.cpp
            Source/RadialMixer.h
            Source/PhaseAlignmentAnalyzer.cpp
            Source/PhaseAlignmentAnalyzer.h
            Source/FractionalDelay.cpp
            Source/FractionalDelay.h
            Source/GUI/CabinetView.cpp
            Source/GUI/CabinetView.h
    )

    target_compile_definitions(CabMicIR
        PUBLIC
            JUCE_WEB_BROWSER=0
            JUCE_USE_CURL=0
            JUCE_VST3_CAN_REPLACE_VST2=0
    )

    target_link_libraries(CabMicIR
        PRIVATE
            CabMicIRAssets
            juce::juce_audio_utils
            juce::juce_dsp
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_lto_flags
            juce::juce_recommended_warning_flags
    )

    if(MSVC)
        target_compile_options(CabMicIR PRIVATE /W4 /permissive-)
    else()
        target_compile_options(CabMicIR PRIVATE -Wall -Wextra -Wpedantic)
    endif()

    # Place the main target in a predictable IDE folder. JUCE creates format-specific
    # build targets internally from this one juce_add_plugin() declaration.
    set_target_properties(CabMicIR PROPERTIES FOLDER "CabMicIR")
endif()

# The plugin remains a single juce_add_plugin() target. This optional plain-C++
# executable is only a test runner and has no plugin format or JUCE dependency.
include(CTest)
if(BUILD_TESTING)
    add_executable(CabMicIRPositioningTests
        Tests/PositioningTests.cpp
        Source/RadialMixer.cpp
        Source/IRLibrary.cpp
        Source/PositionInterpolator.cpp
    )
    target_include_directories(CabMicIRPositioningTests PRIVATE Source)
    target_compile_features(CabMicIRPositioningTests PRIVATE cxx_std_20)
    if(MSVC)
        target_compile_options(CabMicIRPositioningTests PRIVATE /W4 /permissive-)
    else()
        target_compile_options(CabMicIRPositioningTests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME CabMicIR.Positioning COMMAND CabMicIRPositioningTests)

    add_executable(CabMicIRRadialMixerTests
        Tests/RadialMixerTests.cpp
        Source/RadialMixer.cpp
    )
    target_include_directories(CabMicIRRadialMixerTests PRIVATE Source)
    target_compile_features(CabMicIRRadialMixerTests PRIVATE cxx_std_20)
    if(MSVC)
        target_compile_options(CabMicIRRadialMixerTests PRIVATE /W4 /permissive-)
    else()
        target_compile_options(CabMicIRRadialMixerTests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME CabMicIR.RadialMixer COMMAND CabMicIRRadialMixerTests)
    add_executable(CabMicIRPhaseAlignmentTests
        Tests/PhaseAlignmentTests.cpp
        Source/PhaseAlignmentAnalyzer.cpp
    )
    target_include_directories(CabMicIRPhaseAlignmentTests PRIVATE Source)
    target_compile_features(CabMicIRPhaseAlignmentTests PRIVATE cxx_std_20)
    if(MSVC)
        target_compile_options(CabMicIRPhaseAlignmentTests PRIVATE /W4 /permissive-)
    else()
        target_compile_options(CabMicIRPhaseAlignmentTests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME CabMicIR.PhaseAlignment COMMAND CabMicIRPhaseAlignmentTests)


    # Exercise the actual processor code against JUCE, including host-state recall,
    # sample-rate changes, IR blend persistence, finite audio output and bypass.
    if(CABMICIR_BUILD_PLUGIN)
        add_executable(CabMicIRProcessorSmokeTests
            Tests/ProcessorSmokeTests.cpp
        )
        target_include_directories(CabMicIRProcessorSmokeTests PRIVATE Source)
        target_compile_features(CabMicIRProcessorSmokeTests PRIVATE cxx_std_20)
        target_compile_definitions(CabMicIRProcessorSmokeTests PRIVATE
            JUCE_WEB_BROWSER=0
            JUCE_USE_CURL=0
            JUCE_VST3_CAN_REPLACE_VST2=0
            JucePlugin_Name="CabMicIR Spatial"
        )
        target_link_libraries(CabMicIRProcessorSmokeTests PRIVATE
            CabMicIR
            juce::juce_audio_utils
            juce::juce_dsp
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags
        )
        add_test(NAME CabMicIR.ProcessorSmoke COMMAND CabMicIRProcessorSmokeTests)
        set_tests_properties(CabMicIR.ProcessorSmoke PROPERTIES TIMEOUT 60)
    endif()
endif()
