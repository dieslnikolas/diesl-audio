set(AMPSTACK_SOURCES
  src/PluginProcessor.cpp
  src/PluginEditor.cpp
  src/Parameters.cpp
  src/PresetManager.cpp
  src/Library.cpp
  src/dsp/NamAmp.cpp
  src/dsp/BandShifter.cpp
  src/ui/LookAndFeel.cpp
  src/ui/ChainStrip.cpp
  src/ui/ModulePanel.cpp
  src/ui/LibraryPanel.cpp
  src/ui/HeaderBar.cpp
  src/ui/TunerPanel.cpp)

set(AMPSTACK_DEFINITIONS
  JUCE_WEB_BROWSER=0
  JUCE_USE_CURL=0
  JUCE_VST3_CAN_REPLACE_VST2=0
  JUCE_DISPLAY_SPLASH_SCREEN=0
  JUCE_REPORT_APP_USAGE=0
  DONT_SET_USING_JUCE_NAMESPACE=1)

set(AMPSTACK_JUCE_MODULES
  juce::juce_audio_utils
  juce::juce_audio_processors
  juce::juce_dsp
  juce::juce_gui_extra)

juce_add_plugin(AmpStack
  PRODUCT_NAME "AmpStack"
  COMPANY_NAME "Diesl Audio"
  COMPANY_WEBSITE "https://music.dieslnikolas.cz"
  BUNDLE_ID "cz.dieslnikolas.ampstack"
  PLUGIN_MANUFACTURER_CODE Dsla
  PLUGIN_CODE Amps
  FORMATS VST3 LV2 Standalone
  LV2URI "https://music.dieslnikolas.cz/plugins/ampstack"
  IS_SYNTH FALSE
  NEEDS_MIDI_INPUT FALSE
  NEEDS_MIDI_OUTPUT FALSE
  IS_MIDI_EFFECT FALSE
  EDITOR_WANTS_KEYBOARD_FOCUS TRUE
  VST3_CATEGORIES Fx Distortion
  COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(AmpStack PRIVATE ${AMPSTACK_SOURCES})
target_include_directories(AmpStack PRIVATE src)
target_compile_definitions(AmpStack PUBLIC ${AMPSTACK_DEFINITIONS} JUCE_MODAL_LOOPS_PERMITTED=0)
target_compile_options(AmpStack PRIVATE -O3 ${DIESL_ARCH_FLAGS})
target_link_libraries(AmpStack
  PRIVATE ${AMPSTACK_JUCE_MODULES} nam_core
  PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags)

if(DIESL_BUILD_TESTS)
  juce_add_console_app(AmpStackTests PRODUCT_NAME "ampstack-tests")
  target_sources(AmpStackTests PRIVATE ${AMPSTACK_SOURCES} tests/TestMain.cpp tests/DspTests.cpp tests/PluginTests.cpp)
  target_include_directories(AmpStackTests PRIVATE src)
  target_compile_definitions(AmpStackTests PRIVATE ${AMPSTACK_DEFINITIONS}
    JUCE_MODAL_LOOPS_PERMITTED=1
    AMPSTACK_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}"
    NAM_EXAMPLE_MODELS="${DIESL_EXTERNAL}/nam-core/example_models")
  target_compile_options(AmpStackTests PRIVATE -O2 ${DIESL_ARCH_FLAGS})
  target_link_libraries(AmpStackTests
    PRIVATE ${AMPSTACK_JUCE_MODULES} nam_core juce::juce_recommended_config_flags)
endif()
