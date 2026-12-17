cmake_minimum_required(VERSION 3.22)

# Universal binary (Apple Silicon + Intel), macOS 11+
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "")
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "")

project(SEQ_PIG VERSION 1.0.0)

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.4
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

# Mac: the build installs the plugin itself. Windows: build.bat copies it (that folder needs admin rights).
if(APPLE)
    set(SEQP_COPY_AFTER_BUILD TRUE)
else()
    set(SEQP_COPY_AFTER_BUILD FALSE)
endif()

juce_add_plugin(SEQ_PIG
    COMPANY_NAME "SEQ-P"
    PLUGIN_MANUFACTURER_CODE Sqpg
    PLUGIN_CODE Sqpp
    BUNDLE_ID com.seqp.seqp
    PRODUCT_NAME "SEQ-P"
    FORMATS VST3
    IS_SYNTH TRUE                  # loads on a MIDI track in Live
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT TRUE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD ${SEQP_COPY_AFTER_BUILD}   # Mac: installs to ~/Library/Audio/Plug-Ins/VST3
    VST3_CATEGORIES Instrument Generator)

target_sources(SEQ_PIG PRIVATE
    Source/SeqEngine.cpp
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/PresetManager.cpp
    Source/PresetPage.cpp
    Source/MidiLoop.cpp)

target_compile_features(SEQ_PIG PRIVATE cxx_std_17)
target_compile_definitions(SEQ_PIG PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

# Factory presets: every .seqp file in FactoryPresets/ is built into the plugin and installed on first run
file(GLOB SEQP_FACTORY_PRESETS CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/FactoryPresets/*.seqp")
juce_add_binary_data(SEQP_Presets SOURCES ${SEQP_FACTORY_PRESETS})

target_link_libraries(SEQ_PIG
    PRIVATE juce::juce_audio_processors SEQP_Presets
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags)

# Engine unit tests (no JUCE needed): cmake --build build --target engine_tests && ./build/engine_tests
add_executable(engine_tests EXCLUDE_FROM_ALL tests/engine_test.cpp Source/SeqEngine.cpp)
target_compile_features(engine_tests PRIVATE cxx_std_17)
