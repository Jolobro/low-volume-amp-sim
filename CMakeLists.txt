cmake_minimum_required(VERSION 3.22)

# Universal binary (Apple Silicon + Intel). Must be set before project().
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Build architectures")
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")

# Windows: build the C++ runtime in, so the plugin loads on PCs that don't have
# Microsoft's redistributable installed. Must also be set before project().
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

project(LowVolumeAmpSim VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# An Audio Unit on the Mac, a VST3 on Windows (which has no Audio Units).
if(APPLE)
    set(PLUGIN_FORMATS AU Standalone)
    set(INSTALL_AFTER_BUILD TRUE)      # installs the AU to ~/Library/Audio/Plug-Ins/Components
else()
    set(PLUGIN_FORMATS VST3 Standalone)
    set(INSTALL_AFTER_BUILD FALSE)     # the VST3 folder needs administrator rights
endif()

add_subdirectory(JUCE)

juce_add_plugin(LowVolumeAmpSim
    COMPANY_NAME "Jonah Audio"       # the folder Logic lists it under
    PRODUCT_NAME "Jonah's Amp Simulator"
    # The IDs date from its old name, Low Volume Amp Sim. Don't change the two codes:
    # saved Logic projects find the plugin by them.
    BUNDLE_ID "com.lowvolumeamps.lowvolumeampsim"
    PLUGIN_MANUFACTURER_CODE Lvam      # 4 chars, at least one uppercase
    PLUGIN_CODE Lva1                   # 4 chars, unique per plugin
    FORMATS ${PLUGIN_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    AU_MAIN_TYPE kAudioUnitType_Effect
    VST3_CATEGORIES Fx Distortion
    COPY_PLUGIN_AFTER_BUILD ${INSTALL_AFTER_BUILD})

target_sources(LowVolumeAmpSim
    PRIVATE
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp
        Source/AmpLook.cpp
        Source/Scenes.cpp
        Source/GenreScenes.cpp
        Source/WeirdScenes.cpp
        Source/EqView.cpp
        Source/SpectrumAnalyser.cpp
        Source/VoiceCurve.cpp
        Source/CutFilter.cpp
        Source/ToneStack.cpp
        Source/Artifacts.cpp
        Source/DriveCurves.cpp
        Source/Drive.cpp
        Source/Vibrato.cpp
        Source/Chorus.cpp
        Source/Reverb.cpp
        Source/Tremolo.cpp
        Source/Special.cpp
        Source/AmpModel.cpp
        Source/BuiltInAmps.cpp
        Source/AmpEngine.cpp)

# Amp data (voice curves etc.) is compiled into the plugin. Any JSON file added
# to Amps/ is picked up the next time CMake configures.
file(GLOB AMP_FILES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/Amps/*.json")
juce_add_binary_data(LowVolumeAmpData SOURCES ${AMP_FILES})

target_compile_definitions(LowVolumeAmpSim
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(LowVolumeAmpSim
    PRIVATE
        LowVolumeAmpData
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)
if(NOT MSVC) # there the plugin is no faster for it, and takes much longer to build
    target_link_libraries(LowVolumeAmpSim PUBLIC juce::juce_recommended_lto_flags)
endif()

# ---- AmpTool: offline response tests and helpers (see Tests/AmpTool.cpp) ----
juce_add_console_app(AmpTool PRODUCT_NAME "AmpTool")
target_sources(AmpTool PRIVATE Tests/AmpTool.cpp Source/VoiceCurve.cpp Source/CutFilter.cpp Source/ToneStack.cpp Source/Artifacts.cpp Source/DriveCurves.cpp Source/Drive.cpp Source/Vibrato.cpp Source/Chorus.cpp Source/Reverb.cpp Source/Tremolo.cpp Source/Special.cpp Source/AmpModel.cpp Source/AmpEngine.cpp)
target_compile_definitions(AmpTool PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(AmpTool
    PRIVATE
        juce::juce_audio_formats
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)

# ---- PluginTest: the plugin's parameters, amp switching and saving ----
# Links the plugin's own code, so it's built with the plugin's own settings.
add_executable(PluginTest Tests/PluginTest.cpp)
target_include_directories(PluginTest PRIVATE $<TARGET_PROPERTY:LowVolumeAmpSim,INCLUDE_DIRECTORIES>)
target_compile_definitions(PluginTest PRIVATE $<TARGET_PROPERTY:LowVolumeAmpSim,COMPILE_DEFINITIONS>)
target_link_libraries(PluginTest PRIVATE LowVolumeAmpSim)
if(MSVC) # it keeps whole plugins on the stack, which is 8 MB on the Mac but 1 MB here
    target_link_options(PluginTest PRIVATE /STACK:8388608)
endif()

# ---- Tests: "ctest --test-dir build -C Release -j 6" runs every check, named CHECK.AMP ----
enable_testing()
add_test(NAME plugin COMMAND PluginTest)
add_test(NAME playing COMMAND AmpTool playing)
add_test(NAME engine COMMAND AmpTool engine ${AMP_FILES})
foreach(check test cuts tone artifacts drive rolloff vibrato chorus reverb tremolo special channels speakers cabinet)
    foreach(amp ${AMP_FILES})
        get_filename_component(id "${amp}" NAME_WE)
        add_test(NAME ${check}.${id} COMMAND AmpTool ${check} "${amp}")
    endforeach()
endforeach()
