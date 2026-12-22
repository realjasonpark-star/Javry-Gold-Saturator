cmake_minimum_required(VERSION 3.22)

project(Javry_Gold_Saturator VERSION 1.0.0 LANGUAGES C CXX)

# ---------------------------------------------------------------------------
# Build settings
# ---------------------------------------------------------------------------
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# ---------------------------------------------------------------------------
# JUCE 8 (official repository, stable tag 8.0.4)
# ---------------------------------------------------------------------------
include(FetchContent)

FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        8.0.4
    GIT_SHALLOW    TRUE
    GIT_PROGRESS   TRUE
)

FetchContent_MakeAvailable(JUCE)

# ---------------------------------------------------------------------------
# Embedded resources (1U brushed-gold faceplate, 2048 x 256 design grid):
#   - panel_bg.png : retouched brushed-gold Javry Gold Saturator front panel
#                    (rack ears / slots / hex screws / black bezels / printed
#                     LED scale + labels / green backlit LCD glass / gunmetal
#                     rotary knob body; all live elements are drawn by the editor)
# ---------------------------------------------------------------------------
juce_add_binary_data(JavryGoldData
    SOURCES
        Resources/panel_bg.png
)

# ---------------------------------------------------------------------------
# Plugin target: Javry Gold Saturator  (build target: Javry_Gold_Saturator_VST3)
# ---------------------------------------------------------------------------
juce_add_plugin(Javry_Gold_Saturator
    COMPANY_NAME             "JasonPark Audio"
    PRODUCT_NAME             "Javry Gold Saturator"
    VERSION                  1.0.0
    BUNDLE_ID                com.jasonparkaudio.javrygoldsaturator
    PLUGIN_MANUFACTURER_CODE Jprk
    PLUGIN_CODE              Jgsa
    DESCRIPTION              "Master analog saturation converter - discrete Class-A, transformer flux, Lavry Gold style soft saturation, 8x half-band FIR oversampling, ISO 226 equal-loudness auto-gain"
    IS_SYNTH                 FALSE
    NEEDS_MIDI_INPUT         FALSE
    NEEDS_MIDI_OUTPUT        FALSE
    IS_MIDI_EFFECT           FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD  FALSE
    FORMATS                  VST3 Standalone
    VST3_CATEGORIES          Fx
)

target_sources(Javry_Gold_Saturator
    PRIVATE
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp
        Source/PluginProcessor.h
        Source/PluginEditor.h
        Source/JavryGoldDsp.h
)

target_compile_features(Javry_Gold_Saturator PUBLIC cxx_std_20)

if(MSVC)
    # Source files are UTF-8 (Korean comments / captions); tell MSVC so.
    target_compile_options(Javry_Gold_Saturator PRIVATE /utf-8)
endif()

target_compile_definitions(Javry_Gold_Saturator
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_STRICT_REFCOUNTEDPOINTER=1
)

target_link_libraries(Javry_Gold_Saturator
    PRIVATE
        JavryGoldData
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
)

# ---------------------------------------------------------------------------
# Optional: numeric DSP verification (pure C++, no JUCE needed)
#   cmake -B build -DJAVRY_BUILD_TESTS=ON && cmake --build build --target JavryGoldDspTest
#   ctest --test-dir build -R JavryGoldDspTest --output-on-failure
# ---------------------------------------------------------------------------
option(JAVRY_BUILD_TESTS "Build the Javry Gold Saturator DSP numeric verification test" OFF)
if(JAVRY_BUILD_TESTS)
    enable_testing()
    add_executable(JavryGoldDspTest tests/dsp_test.cpp)
    target_include_directories(JavryGoldDspTest PRIVATE Source)
    target_compile_features(JavryGoldDspTest PRIVATE cxx_std_20)
    add_test(NAME JavryGoldDspTest COMMAND JavryGoldDspTest)
endif()
