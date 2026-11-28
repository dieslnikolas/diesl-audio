# BassStack: the bass rig (DI, NAM bass amp, cab, comp, drive, octave), made of the shared modules like VoxStack.
juce_add_plugin(BassStack
  VERSION ${PROJECT_VERSION}
  PRODUCT_NAME "BassStack"
  COMPANY_NAME "Diesl Audio"
  COMPANY_WEBSITE "https://music.dieslnikolas.cz"
  BUNDLE_ID "cz.dieslnikolas.bassstack"
  PLUGIN_MANUFACTURER_CODE Dsla
  PLUGIN_CODE Bass
  FORMATS ${DIESL_PLUGIN_FORMATS}
  IS_SYNTH FALSE
  NEEDS_MIDI_INPUT FALSE
  NEEDS_MIDI_OUTPUT FALSE
  IS_MIDI_EFFECT FALSE
  VST3_CATEGORIES Fx Distortion
  COPY_PLUGIN_AFTER_BUILD FALSE)

# The changelog for "What's new", as bytes (MSVC caps a string literal at about 16 KB), like AmpStack's.
file(READ "${CMAKE_SOURCE_DIR}/CHANGELOG.md" BASSSTACK_CHANGELOG HEX)
string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," BASSSTACK_CHANGELOG "${BASSSTACK_CHANGELOG}")
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/generated/ChangelogData.h"
  "#pragma once\ninline const char* ampstackChangelog()\n{\n"
  "    static const unsigned char data[] = { ${BASSSTACK_CHANGELOG} 0 };\n"
  "    return reinterpret_cast<const char*> (data);\n}\n")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/CHANGELOG.md")

# The modules of its own; the NAM wrapper comes from AmpStack (plugins/ampstack/src/dsp). The tests build them too.
set(BASSSTACK_SOURCES
  "${CMAKE_CURRENT_SOURCE_DIR}/src/BassDriveModule.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/BassAmpModule.cpp")
set(BASSSTACK_SOURCES "${BASSSTACK_SOURCES}" PARENT_SCOPE)

target_sources(BassStack PRIVATE src/BassStack.cpp ${BASSSTACK_SOURCES} "${CMAKE_SOURCE_DIR}/plugins/ampstack/src/dsp/NamAmp.cpp" ${DIESL_SHARED_SOURCES} ${DIESL_CHAIN_SOURCES})
target_include_directories(BassStack PRIVATE src "${CMAKE_SOURCE_DIR}/plugins/ampstack/src" "${CMAKE_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_compile_definitions(BassStack PUBLIC ${DIESL_COMMON_DEFINITIONS} JUCE_MODAL_LOOPS_PERMITTED=0 BASSSTACK_VERSION="${PROJECT_VERSION}")
target_compile_options(BassStack PRIVATE ${DIESL_OPT_FLAGS} ${DIESL_ARCH_FLAGS} ${DIESL_MSVC_FLAGS})
target_link_libraries(BassStack
  PRIVATE ${DIESL_JUCE_MODULES} nam_headers
  PUBLIC juce::juce_recommended_config_flags ${DIESL_LTO_FLAGS})

# NAM's architectures register from static initialisers: the objects go straight into every format (as AmpStack).
foreach(format IN LISTS DIESL_PLUGIN_FORMATS)
  target_sources(BassStack_${format} PRIVATE $<TARGET_OBJECTS:nam_core>)
endforeach()
