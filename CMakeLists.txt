cmake_minimum_required(VERSION 3.22)
# macOS: std::filesystem (NAM) needs 10.15, arm64 starts at 11. Ignored elsewhere.
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
project(DieslAudio VERSION 0.2.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# x86-64-v3 (AVX2 + FMA) lets Eigen vectorise the NAM models; ARM (Apple Silicon) has NEON by default.
if(MSVC)
  set(_diesl_arch "/arch:AVX2")
elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64|amd64" AND NOT CMAKE_OSX_ARCHITECTURES MATCHES "arm64")
  set(_diesl_arch "-march=x86-64-v3")
else()
  set(_diesl_arch "")
endif()
set(DIESL_ARCH_FLAGS "${_diesl_arch}" CACHE STRING "Architecture flags for DSP code")
# -O3 / -w for GCC and Clang; MSVC gets /O2 from the Release configuration.
set(DIESL_OPT_FLAGS "$<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-O3>")
# MSVC: the sources are UTF-8, and the Eigen-heavy files need more object sections than the default.
set(DIESL_MSVC_FLAGS "$<$<CXX_COMPILER_ID:MSVC>:/utf-8;/bigobj>")
# Windows: windows.h must not define the min / max macros, they break std::min( in NAM's resampler headers.
if(WIN32)
  add_compile_definitions(NOMINMAX)
endif()

# Plugin formats; Audio Unit only exists on macOS.
# Plugin formats (2026-11-26: LV2 dropped, Reaper and most hosts take VST3). The stacks (AmpStack, VoxStack) also
# come as standalone apps; the small Diesl plugins are VST3 only. Audio Unit only exists on macOS.
set(DIESL_PLUGIN_FORMATS VST3 Standalone)
set(DIESL_MODULE_FORMATS VST3)
if(APPLE)
  list(APPEND DIESL_PLUGIN_FORMATS AU)
  list(APPEND DIESL_MODULE_FORMATS AU)
endif()

option(DIESL_BUILD_TESTS "Build the test runners" ON)
# Link-time optimisation: a little faster DSP, but every plugin x format link then takes about 2 minutes (the
# full build was ~70 min, #36). Off for day-to-day builds, on for releases (-DDIESL_LTO=ON).
option(DIESL_LTO "Link-time optimisation (release builds)" OFF)
set(DIESL_LTO_FLAGS "")
if(DIESL_LTO)
  set(DIESL_LTO_FLAGS juce::juce_recommended_lto_flags)
endif()

# ccache when it is installed (CI passes its own launcher): a rebuild after a branch switch or in a fresh clone
# then mostly comes from the cache.
find_program(DIESL_CCACHE ccache)
if(DIESL_CCACHE AND NOT CMAKE_CXX_COMPILER_LAUNCHER)
  set(CMAKE_C_COMPILER_LAUNCHER "${DIESL_CCACHE}")
  set(CMAKE_CXX_COMPILER_LAUNCHER "${DIESL_CCACHE}")
endif()

set(DIESL_EXTERNAL "${CMAKE_CURRENT_SOURCE_DIR}/external")

add_subdirectory(external/juce)

# ---------------------------------------------------------------------------
# Neural Amp Modeler core (MIT), built once as a static library
# ---------------------------------------------------------------------------
file(GLOB NAM_SOURCES CONFIGURE_DEPENDS
  "${DIESL_EXTERNAL}/nam-core/NAM/*.cpp"
  "${DIESL_EXTERNAL}/nam-core/NAM/wavenet/*.cpp")
# OBJECT, not STATIC: the model architectures register themselves from static initialisers,
# which a static library would let the linker drop.
add_library(nam_core OBJECT ${NAM_SOURCES})
# Headers and defines for code that calls into NAM.
add_library(nam_headers INTERFACE)
target_include_directories(nam_headers SYSTEM INTERFACE
  "${DIESL_EXTERNAL}/nam-core"
  "${DIESL_EXTERNAL}/nam-core/NAM"
  "${DIESL_EXTERNAL}/nam-core/Dependencies/eigen"
  "${DIESL_EXTERNAL}/nam-core/Dependencies/nlohmann"
  "${DIESL_EXTERNAL}/nam-core/Dependencies/AudioDSPTools/dsp/ResamplingContainer")
target_compile_definitions(nam_headers INTERFACE NAM_SAMPLE_FLOAT NAM_ENABLE_A2_FAST)
target_link_libraries(nam_core PUBLIC nam_headers)
# Hidden like the plugins' own code: NAM's parser registry is a static inside an inline function, which GCC would
# otherwise export as a GNU unique symbol that the loader shares between every plugin with NAM in one host process
# (AmpStack and BassStack), so the second one's registration threw while it loaded.
set_target_properties(nam_core PROPERTIES CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN ON)

# Signalsmith Stretch (MIT, header only) with its FFT library: the spectral candidate in the pitch A/B
# renders (tests/PitchRender.cpp), not in the plugin
add_library(signalsmith_headers INTERFACE)
target_include_directories(signalsmith_headers SYSTEM INTERFACE
  "${DIESL_EXTERNAL}/signalsmith-stretch/include"
  "${DIESL_EXTERNAL}/signalsmith-linear/include")
target_compile_options(nam_core PRIVATE ${DIESL_OPT_FLAGS} ${DIESL_ARCH_FLAGS} ${DIESL_MSVC_FLAGS} $<IF:$<CXX_COMPILER_ID:MSVC>,/w,-w>)

include(shared/DieslShared.cmake)

add_subdirectory(plugins/modules)
add_subdirectory(plugins/voxstack)
add_subdirectory(plugins/bassstack)
add_subdirectory(plugins/ampstack)
