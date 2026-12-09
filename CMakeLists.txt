cmake_minimum_required(VERSION 3.20)
# macOS: universal binary (Apple Silicon + Intel); override with -DCMAKE_OSX_ARCHITECTURES=arm64
if(APPLE AND NOT CMAKE_OSX_ARCHITECTURES)
  set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "")
endif()
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" TONETRACE_VERSION_FILE LIMIT_COUNT 1)
project(Tonetrace VERSION ${TONETRACE_VERSION_FILE} LANGUAGES C CXX)
if(APPLE)
  enable_language(OBJCXX)
endif()
# One version source (VERSION): Info.plist, VST3 class info, UI, logger. The build hash is the git short sha.
execute_process(COMMAND git rev-parse --short HEAD WORKING_DIRECTORY ${CMAKE_SOURCE_DIR} OUTPUT_VARIABLE TONETRACE_BUILD_HASH
                OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
if(NOT TONETRACE_BUILD_HASH)
  set(TONETRACE_BUILD_HASH "nogit")
endif()
configure_file(${CMAKE_SOURCE_DIR}/src/core/Version.h.in ${CMAKE_BINARY_DIR}/generated/core/Version.h @ONLY)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_OBJCXX_STANDARD 17)
set(CMAKE_CXX_VISIBILITY_PRESET hidden)
set(CMAKE_OBJCXX_VISIBILITY_PRESET hidden)
set(CMAKE_VISIBILITY_INLINES_HIDDEN ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
if(APPLE)
  set(CMAKE_OSX_DEPLOYMENT_TARGET "12.0")
endif()
enable_testing()

add_compile_options(-Wall -Wextra -Wno-unused-parameter)
if(APPLE)
  add_compile_options($<$<COMPILE_LANGUAGE:OBJCXX>:-fobjc-arc>)
endif()
if(WIN32)
  add_compile_definitions(UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN _WIN32_WINNT=0x0A00)
endif()

# ---- platform-neutral core (document, player, MuScriptor interface, MIDI, state, kernel) ----
add_library(tonetrace_core STATIC
  src/analysis/WavePeaks.cpp src/analysis/ml/Resampler.cpp src/analysis/ml/MuScriptorEngine.cpp
  src/midi/MidiFileWriter.cpp src/midi/ExportPlanner.cpp
  src/preview/NoteSynth.cpp
  src/state/StateCodec.cpp src/state/UiSettings.cpp src/core/Logger.cpp src/core/Diagnostics.cpp src/core/Platform.cpp
  src/core/Instruments.cpp src/core/GmSoundNames.cpp src/core/SongImport.cpp src/core/SongAudio.cpp
  src/core/TonetraceKernel.cpp src/core/KernelAudio.cpp src/core/KernelJobs.cpp src/core/KernelState.cpp)
target_include_directories(tonetrace_core PUBLIC src ${CMAKE_BINARY_DIR}/generated)
if(APPLE)
  find_library(ACCELERATE Accelerate)
  target_link_libraries(tonetrace_core PUBLIC ${ACCELERATE})
elseif(WIN32)
  target_link_libraries(tonetrace_core PUBLIC shell32 ole32)
else()
  find_package(Threads REQUIRED)
  target_link_libraries(tonetrace_core PUBLIC Threads::Threads)
endif()
set_target_properties(tonetrace_core PROPERTIES POSITION_INDEPENDENT_CODE ON)

# ---- unit tests (every platform) ----
file(GLOB TEST_SOURCES tests/test_*.cpp)
add_executable(tonetrace_tests ${TEST_SOURCES} tests/AllocCounterNew.cpp)
target_link_libraries(tonetrace_tests PRIVATE tonetrace_core)
add_test(NAME tonetrace_tests COMMAND tonetrace_tests)

if(APPLE)
  include(cmake/Mac.cmake)
elseif(WIN32)
  include(cmake/Windows.cmake)
endif()

