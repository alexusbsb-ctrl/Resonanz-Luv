cmake_minimum_required(VERSION 3.22)

project(ResonanzLUV VERSION 1.0.0 LANGUAGES C CXX)

option(RESONANZ_BUILD_TESTS "Build standalone C++ DSP verification tests" ON)
option(RESONANZ_DSP_TESTS_ONLY "Build only standalone DSP tests without JUCE VST3 target" OFF)

if(NOT WIN32 AND NOT RESONANZ_DSP_TESTS_ONLY)
    message(FATAL_ERROR "Resonanz LUV VST3 build is configured exclusively for Windows (x64).")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT RESONANZ_DSP_TESTS_ONLY)
    include(FetchContent)

    FetchContent_Declare(
        JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        8.0.6
        GIT_SHALLOW    TRUE
    )
    FetchContent_MakeAvailable(JUCE)

    juce_add_plugin(ResonanzLUV
        COMPANY_NAME "Resonanz Audio"
        COMPANY_WEBSITE "https://resonanz.audio"
        IS_SYNTH FALSE
        NEEDS_MIDI_INPUT FALSE
        NEEDS_MIDI_OUTPUT FALSE
        IS_MIDI_EFFECT FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS FALSE
        COPY_PLUGIN_AFTER_BUILD FALSE
        PLUGIN_MANUFACTURER_CODE Rsnz
        PLUGIN_CODE Rluv
        FORMATS VST3
        PRODUCT_NAME "Resonanz LUV"
        VST3_CATEGORIES "Fx" "Dynamics" "Mastering"
    )

    juce_generate_juce_header(ResonanzLUV)

    target_sources(ResonanzLUV
        PRIVATE
            Source/PluginProcessor.cpp
            Source/PluginProcessor.h
            Source/PluginEditor.cpp
            Source/PluginEditor.h
            Source/ui/ResonanzLookAndFeel.cpp
            Source/ui/ResonanzLookAndFeel.h
            Source/dsp/DenormalNanGuard.h
            Source/dsp/AutoReleaseModel.h
            Source/dsp/PhysicalModelingLimiter.h
            Source/dsp/IdrProcessor.h
            Source/dsp/SafetyClipperLimiter.h
            Source/dsp/ResonanzLuvEngine.h
    )

    target_include_directories(ResonanzLUV
        PRIVATE
            Source
    )

    target_compile_definitions(ResonanzLUV
        PUBLIC
            JUCE_WEB_BROWSER=0
            JUCE_USE_CURL=0
            JUCE_VST3_CAN_REPLACE_VST2=0
            JUCE_DISPLAY_SPLASH_SCREEN=0
            NOMINMAX
            _USE_MATH_DEFINES
    )

    if(MSVC)
        # /fp:precise is mandatory so std::isfinite / std::isnan output guards are never optimized away
        target_compile_options(ResonanzLUV PRIVATE /W4 /fp:precise)
    endif()

    target_link_libraries(ResonanzLUV
        PRIVATE
            juce::juce_audio_utils
            juce::juce_dsp
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags
    )
endif()

if(RESONANZ_BUILD_TESTS)
    add_executable(ResonanzLuvDspTests Tests/DspVerificationTests.cpp)
    target_include_directories(ResonanzLuvDspTests PRIVATE Source)
    target_compile_features(ResonanzLuvDspTests PRIVATE cxx_std_20)
    if(MSVC)
        target_compile_options(ResonanzLuvDspTests PRIVATE /W4 /fp:precise)
    else()
        target_compile_options(ResonanzLuvDspTests PRIVATE -Wall -Wextra -Werror -fno-fast-math)
    endif()
endif()
