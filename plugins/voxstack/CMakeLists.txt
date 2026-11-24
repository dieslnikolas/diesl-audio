# VoxStack: the vocal chain, made of the shared modules (issue #12).
juce_add_plugin(VoxStack
  VERSION ${PROJECT_VERSION}
  PRODUCT_NAME "VoxStack"
  COMPANY_NAME "Diesl Audio"
  COMPANY_WEBSITE "https://music.dieslnikolas.cz"
  BUNDLE_ID "cz.dieslnikolas.voxstack"
  PLUGIN_MANUFACTURER_CODE Dsla
  PLUGIN_CODE Voxs
  FORMATS ${DIESL_PLUGIN_FORMATS}
  LV2URI "https://music.dieslnikolas.cz/plugins/voxstack"
  IS_SYNTH FALSE
  NEEDS_MIDI_INPUT FALSE
  NEEDS_MIDI_OUTPUT FALSE
  IS_MIDI_EFFECT FALSE
  VST3_CATEGORIES Fx Dynamics
  COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(VoxStack PRIVATE src/VoxStack.cpp ${DIESL_SHARED_SOURCES} ${DIESL_CHAIN_SOURCES})
target_include_directories(VoxStack PRIVATE src "${CMAKE_SOURCE_DIR}")
target_compile_definitions(VoxStack PUBLIC ${DIESL_COMMON_DEFINITIONS} JUCE_MODAL_LOOPS_PERMITTED=0)
target_compile_options(VoxStack PRIVATE ${DIESL_OPT_FLAGS} ${DIESL_ARCH_FLAGS} ${DIESL_MSVC_FLAGS})
target_link_libraries(VoxStack
  PRIVATE ${DIESL_JUCE_MODULES}
  PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags)
