set(AMPSTACK_SOURCES
  src/PluginProcessor.cpp
  src/PluginEditor.cpp
  src/Parameters.cpp
  src/PresetManager.cpp
  src/Library.cpp
  src/Tone3000.cpp
  src/Storage.cpp
  src/dsp/NamAmp.cpp
  src/ui/ChainStrip.cpp
  src/ui/ModulePanel.cpp
  src/ui/LibraryPanel.cpp
  src/ui/HeaderBar.cpp
  src/ui/TunerPanel.cpp
  src/ui/KitPanel.cpp
  src/ui/Tone3000Panel.cpp
  ${DIESL_SHARED_SOURCES})

# The changelog is compiled in for the "What's new" window. Written as a byte array, because MSVC caps a
# string literal at about 16 KB.
file(READ "${CMAKE_SOURCE_DIR}/CHANGELOG.md" AMPSTACK_CHANGELOG HEX)
string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," AMPSTACK_CHANGELOG "${AMPSTACK_CHANGELOG}")
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/generated/ChangelogData.h"
  "#pragma once\ninline const char* ampstackChangelog()\n{\n"
  "    static const unsigned char data[] = { ${AMPSTACK_CHANGELOG} 0 };\n"
  "    return reinterpret_cast<const char*> (data);\n}\n")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/CHANGELOG.md")

# TONE3000 talks HTTPS: on Linux via libcurl, loaded lazily (the headers are needed to build). AMPSTACK_T3K_CLIENT_ID
# builds in the publishable key of a TONE3000 API app (safe to ship); without one the user pastes their own.
set(AMPSTACK_T3K_CLIENT_ID "" CACHE STRING "Publishable key (client id) of the TONE3000 API app")
set(AMPSTACK_COMMON_DEFINITIONS ${DIESL_COMMON_DEFINITIONS})
list(REMOVE_ITEM AMPSTACK_COMMON_DEFINITIONS JUCE_USE_CURL=0)
set(AMPSTACK_DEFINITIONS AMPSTACK_VERSION="${PROJECT_VERSION}" ${AMPSTACK_COMMON_DEFINITIONS}
  JUCE_USE_CURL=1 JUCE_LOAD_CURL_SYMBOLS_LAZILY=1 AMPSTACK_T3K_CLIENT_ID="${AMPSTACK_T3K_CLIENT_ID}")
set(AMPSTACK_JUCE_MODULES ${DIESL_JUCE_MODULES})

juce_add_plugin(AmpStack
  VERSION ${PROJECT_VERSION}
  PRODUCT_NAME "AmpStack"
  COMPANY_NAME "Diesl Audio"
  COMPANY_WEBSITE "https://diesl.cz"
  BUNDLE_ID "cz.dieslnikolas.ampstack"
  PLUGIN_MANUFACTURER_CODE Dsla
  PLUGIN_CODE Amps
  FORMATS ${DIESL_PLUGIN_FORMATS}
  LV2URI "https://music.dieslnikolas.cz/plugins/ampstack"
  IS_SYNTH FALSE
  NEEDS_MIDI_INPUT FALSE
  NEEDS_MIDI_OUTPUT FALSE
  IS_MIDI_EFFECT FALSE
  EDITOR_WANTS_KEYBOARD_FOCUS TRUE
  VST3_CATEGORIES Fx Distortion
  COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(AmpStack PRIVATE ${AMPSTACK_SOURCES})
target_include_directories(AmpStack PRIVATE src "${CMAKE_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_compile_definitions(AmpStack PUBLIC ${AMPSTACK_DEFINITIONS} JUCE_MODAL_LOOPS_PERMITTED=0)
target_compile_options(AmpStack PRIVATE ${DIESL_OPT_FLAGS} ${DIESL_ARCH_FLAGS} ${DIESL_MSVC_FLAGS})
target_link_libraries(AmpStack
  PRIVATE ${AMPSTACK_JUCE_MODULES} nam_headers
  PUBLIC juce::juce_recommended_config_flags ${DIESL_LTO_FLAGS})

# NAM's model architectures register themselves from static initialisers. JUCE puts the plugin code into
# a static library, from which the linker would drop those objects, so the NAM objects go straight into
# every format binary.
foreach(format IN LISTS DIESL_PLUGIN_FORMATS)
  target_sources(AmpStack_${format} PRIVATE $<TARGET_OBJECTS:nam_core>)
endforeach()

if(DIESL_BUILD_TESTS)
  juce_add_console_app(AmpStackTests PRODUCT_NAME "ampstack-tests")
  target_sources(AmpStackTests PRIVATE ${AMPSTACK_SOURCES} ${DIESL_SHARED_PLUGIN_SOURCES} ${DIESL_SHARED_TEST_SOURCES} ${DIESL_CHAIN_SOURCES} ${DIESL_SYNTH_SOURCES} ${DIESL_DRUMS_SOURCES}
    tests/TestMain.cpp tests/DspTests.cpp tests/PluginTests.cpp tests/PitchRender.cpp tests/VoxStackTests.cpp tests/Tone3000Tests.cpp tests/StorageTests.cpp tests/BassStackTests.cpp ${BASSSTACK_SOURCES})
  target_include_directories(AmpStackTests PRIVATE src tests "${CMAKE_SOURCE_DIR}/plugins/voxstack/src" "${CMAKE_SOURCE_DIR}/plugins/bassstack/src" "${CMAKE_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/generated")
  target_compile_definitions(AmpStackTests PRIVATE ${AMPSTACK_DEFINITIONS}
    JUCE_MODAL_LOOPS_PERMITTED=1
    JUCE_PLUGINHOST_VST3=1
    AMPSTACK_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}"
    NAM_EXAMPLE_MODELS="${DIESL_EXTERNAL}/nam-core/example_models"
    AMPSTACK_BUILT_VST3="${CMAKE_CURRENT_BINARY_DIR}/AmpStack_artefacts/$<CONFIG>/VST3/AmpStack.vst3"
    DIESL_MODULES_BUILD_DIR="${CMAKE_BINARY_DIR}/plugins/modules"
    VOXSTACK_BUILT_VST3="${CMAKE_BINARY_DIR}/plugins/voxstack/VoxStack_artefacts/$<CONFIG>/VST3/VoxStack.vst3"
    BASSSTACK_BUILT_VST3="${CMAKE_BINARY_DIR}/plugins/bassstack/BassStack_artefacts/$<CONFIG>/VST3/BassStack.vst3"
    DIESL_BUILD_CONFIG="$<CONFIG>")
  target_compile_options(AmpStackTests PRIVATE ${DIESL_ARCH_FLAGS} ${DIESL_MSVC_FLAGS})
  target_sources(AmpStackTests PRIVATE $<TARGET_OBJECTS:nam_core>)
  add_dependencies(AmpStackTests AmpStack_VST3 DieslGate_VST3 DieslComp_VST3 DieslEQ_VST3
    DieslDoubler_VST3 DieslDelay_VST3 DieslReverb_VST3 DieslPitch_VST3 DieslDeesser_VST3 DieslTune_VST3 DieslVocoder_VST3 DieslSaturation_VST3 DieslTuner_VST3 DieslKey_VST3 DieslSynth_VST3 DieslDrums_VST3 VoxStack_VST3 BassStack_VST3)
  target_link_libraries(AmpStackTests
    PRIVATE ${AMPSTACK_JUCE_MODULES} nam_headers signalsmith_headers juce::juce_recommended_config_flags)
endif()
