cmake_minimum_required(VERSION 3.22)
project(DieslAudio VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# x86-64-v3 (AVX2 + FMA) covers every machine this runs on and lets Eigen vectorise the NAM models.
set(DIESL_ARCH_FLAGS "-march=x86-64-v3" CACHE STRING "Architecture flags for DSP code")

option(DIESL_BUILD_TESTS "Build the test runners" ON)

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
target_include_directories(nam_core SYSTEM PUBLIC
  "${DIESL_EXTERNAL}/nam-core"
  "${DIESL_EXTERNAL}/nam-core/NAM"
  "${DIESL_EXTERNAL}/nam-core/Dependencies/eigen"
  "${DIESL_EXTERNAL}/nam-core/Dependencies/nlohmann"
  "${DIESL_EXTERNAL}/nam-core/Dependencies/AudioDSPTools/dsp/ResamplingContainer")
target_compile_definitions(nam_core PUBLIC NAM_SAMPLE_FLOAT NAM_ENABLE_A2_FAST)
target_compile_options(nam_core PRIVATE -O3 ${DIESL_ARCH_FLAGS} -w)

add_subdirectory(plugins/ampstack)
