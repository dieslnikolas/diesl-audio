# Shared Diesl code: DSP helpers, widgets and the effect modules that are both AmpStack blocks and plugins
# of their own. Compiled into each target that uses it (JUCE's per-target config makes a library awkward).

set(DIESL_SHARED_DIR "${CMAKE_CURRENT_LIST_DIR}")

set(DIESL_SHARED_SOURCES
  "${DIESL_SHARED_DIR}/ui/LookAndFeel.cpp"
  "${DIESL_SHARED_DIR}/presets/BlockPresets.cpp"
  "${DIESL_SHARED_DIR}/presets/BlockPresetBar.cpp"
  "${DIESL_SHARED_DIR}/modules/gate/GateModule.cpp"
  "${DIESL_SHARED_DIR}/modules/comp/CompModule.cpp"
  "${DIESL_SHARED_DIR}/modules/eq/EqModule.cpp"
  "${DIESL_SHARED_DIR}/modules/doubler/DoublerModule.cpp"
  "${DIESL_SHARED_DIR}/modules/delay/DelayModule.cpp"
  "${DIESL_SHARED_DIR}/modules/reverb/ReverbModule.cpp"
  "${DIESL_SHARED_DIR}/modules/reverb/SpaceReverb.cpp"
  "${DIESL_SHARED_DIR}/modules/pitch/PitchModule.cpp"
  "${DIESL_SHARED_DIR}/modules/pitch/PitchShifter.cpp"
  "${DIESL_SHARED_DIR}/modules/deesser/DeesserModule.cpp"
  "${DIESL_SHARED_DIR}/modules/tune/TuneModule.cpp"
  "${DIESL_SHARED_DIR}/modules/vocoder/VocoderModule.cpp"
  "${DIESL_SHARED_DIR}/modules/saturation/SaturationModule.cpp"
  "${DIESL_SHARED_DIR}/modules/limiter/LimiterModule.cpp"
  "${DIESL_SHARED_DIR}/modules/tuner/TunerModule.cpp"
  "${DIESL_SHARED_DIR}/modules/key/KeyModule.cpp"
  "${DIESL_SHARED_DIR}/modules/chorus/ChorusModule.cpp"
  "${DIESL_SHARED_DIR}/modules/bitcrush/BitcrushModule.cpp"
  "${DIESL_SHARED_DIR}/modules/tape/TapeModule.cpp"
  "${DIESL_SHARED_DIR}/modules/mix/MixModule.cpp"
  "${DIESL_SHARED_DIR}/modules/drumbus/DrumBusModule.cpp")

# Diesl Synth, the one instrument: only in its own plugin (and the tests), not in every target.
set(DIESL_SYNTH_SOURCES
  "${DIESL_SHARED_DIR}/modules/synth/SynthEngine.cpp"
  "${DIESL_SHARED_DIR}/modules/synth/SynthModule.cpp")

# A chain of modules as one plugin (VoxStack).
set(DIESL_CHAIN_SOURCES
  "${DIESL_SHARED_DIR}/chain/ChainProcessor.cpp"
  "${DIESL_SHARED_DIR}/chain/ChainEditor.cpp")

set(DIESL_SHARED_PLUGIN_SOURCES "${DIESL_SHARED_DIR}/plugin/ModuleProcessor.cpp")

set(DIESL_SHARED_TEST_SOURCES
  "${DIESL_SHARED_DIR}/modules/gate/GateTests.cpp"
  "${DIESL_SHARED_DIR}/modules/comp/CompTests.cpp"
  "${DIESL_SHARED_DIR}/modules/eq/EqTests.cpp"
  "${DIESL_SHARED_DIR}/modules/TimeModuleTests.cpp"
  "${DIESL_SHARED_DIR}/modules/deesser/DeesserTests.cpp"
  "${DIESL_SHARED_DIR}/modules/tune/VoiceModuleTests.cpp"
  "${DIESL_SHARED_DIR}/modules/saturation/SaturationTests.cpp"
  "${DIESL_SHARED_DIR}/modules/key/KeyTests.cpp"
  "${DIESL_SHARED_DIR}/modules/LofiTests.cpp"
  "${DIESL_SHARED_DIR}/modules/mix/MixTests.cpp"
  "${DIESL_SHARED_DIR}/modules/drumbus/DrumBusTests.cpp"
  "${DIESL_SHARED_DIR}/plugin/ModuleTests.cpp"
  "${DIESL_SHARED_DIR}/modules/synth/SynthTests.cpp"
  "${DIESL_SHARED_DIR}/presets/BlockPresetTests.cpp"
  "${DIESL_SHARED_DIR}/core/InstanceRegistryTests.cpp"
  "${DIESL_SHARED_DIR}/tests/AllocationCounter.cpp")

set(DIESL_COMMON_DEFINITIONS
  JUCE_WEB_BROWSER=0
  JUCE_USE_CURL=0
  JUCE_VST3_CAN_REPLACE_VST2=0
  JUCE_DISPLAY_SPLASH_SCREEN=0
  JUCE_REPORT_APP_USAGE=0
  DONT_SET_USING_JUCE_NAMESPACE=1)

set(DIESL_JUCE_MODULES
  juce::juce_audio_utils
  juce::juce_audio_processors
  juce::juce_dsp
  juce::juce_gui_extra)

# Wraps one shared module into a plugin of its own (VST3, AU on macOS):
#   diesl_add_module_plugin(DieslEQ NAME "Diesl EQ" MODULE diesl::EqModule HEADER modules/eq/EqModule.h
#                           CODE Deqz CATEGORIES Fx EQ)
# INSTRUMENT makes it a synth (MIDI in, no audio in); SOURCES adds files only this plugin needs.
function(diesl_add_module_plugin target)
  cmake_parse_arguments(ARG "INSTRUMENT" "NAME;MODULE;HEADER;CODE" "CATEGORIES;SOURCES" ${ARGN})
  string(TOLOWER "${target}" _lower)
  set(_synth FALSE)
  if(ARG_INSTRUMENT)
    set(_synth TRUE)
  endif()

  juce_add_plugin(${target}
    VERSION ${PROJECT_VERSION}
    PRODUCT_NAME "${ARG_NAME}"
    COMPANY_NAME "Diesl Audio"
    COMPANY_WEBSITE "https://music.dieslnikolas.cz"
    BUNDLE_ID "cz.dieslnikolas.${_lower}"
    PLUGIN_MANUFACTURER_CODE Dsla
    PLUGIN_CODE ${ARG_CODE}
    FORMATS ${DIESL_MODULE_FORMATS}
    LV2URI "https://music.dieslnikolas.cz/plugins/${_lower}"
    IS_SYNTH ${_synth}
    NEEDS_MIDI_INPUT ${_synth}
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    VST3_CATEGORIES ${ARG_CATEGORIES}
    COPY_PLUGIN_AFTER_BUILD FALSE)

  set(_entry "${CMAKE_CURRENT_BINARY_DIR}/generated/${target}Entry.cpp")
  file(WRITE "${_entry}.in"
    "#include \"shared/plugin/ModuleProcessor.h\"\n#include \"shared/${ARG_HEADER}\"\n\n"
    "juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new diesl::ModuleProcessor (std::make_unique<${ARG_MODULE}>()); }\n")
  configure_file("${_entry}.in" "${_entry}" COPYONLY)

  target_sources(${target} PRIVATE ${DIESL_SHARED_SOURCES} ${DIESL_SHARED_PLUGIN_SOURCES} ${ARG_SOURCES} "${_entry}")
  target_include_directories(${target} PRIVATE "${CMAKE_SOURCE_DIR}")
  target_compile_definitions(${target} PUBLIC ${DIESL_COMMON_DEFINITIONS} JUCE_MODAL_LOOPS_PERMITTED=0)
  target_compile_options(${target} PRIVATE ${DIESL_OPT_FLAGS} ${DIESL_ARCH_FLAGS} ${DIESL_MSVC_FLAGS})
  target_link_libraries(${target}
    PRIVATE ${DIESL_JUCE_MODULES}
    PUBLIC juce::juce_recommended_config_flags ${DIESL_LTO_FLAGS})
endfunction()
