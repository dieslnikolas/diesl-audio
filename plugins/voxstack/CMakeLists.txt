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

# The changelog for "What's new", as bytes (MSVC caps a string literal at about 16 KB), like AmpStack's.
file(READ "${CMAKE_SOURCE_DIR}/CHANGELOG.md" VOXSTACK_CHANGELOG HEX)
string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," VOXSTACK_CHANGELOG "${VOXSTACK_CHANGELOG}")
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/generated/ChangelogData.h"
  "#pragma once\ninline const char* ampstackChangelog()\n{\n"
  "    static const unsigned char data[] = { ${VOXSTACK_CHANGELOG} 0 };\n"
  "    return reinterpret_cast<const char*> (data);\n}\n")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/CHANGELOG.md")

target_sources(VoxStack PRIVATE src/VoxStack.cpp ${DIESL_SHARED_SOURCES} ${DIESL_CHAIN_SOURCES})
target_include_directories(VoxStack PRIVATE src "${CMAKE_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_compile_definitions(VoxStack PUBLIC ${DIESL_COMMON_DEFINITIONS} JUCE_MODAL_LOOPS_PERMITTED=0 VOXSTACK_VERSION="${PROJECT_VERSION}")
target_compile_options(VoxStack PRIVATE ${DIESL_OPT_FLAGS} ${DIESL_ARCH_FLAGS} ${DIESL_MSVC_FLAGS})
target_link_libraries(VoxStack
  PRIVATE ${DIESL_JUCE_MODULES}
  PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags)
