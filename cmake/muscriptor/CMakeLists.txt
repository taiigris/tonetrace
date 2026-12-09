# MuScriptor sub-build: muscriptor.cpp (MIT, pinned commit) + ggml, wrapped by MuScriptorBridge.cpp (C++23), merged into
# one static archive. Built as an ExternalProject by the main CMakeLists.
#   macOS: arm64 only (Metal); the main build lipo's it with the x86_64 stub.
#   Windows: x86_64 with one ggml-cpu per instruction-set level (SSE4.2 / AVX+F16C / AVX2+FMA), picked at run time.
cmake_minimum_required(VERSION 3.25)
project(tonetrace_muscriptor LANGUAGES C CXX)

include(FetchContent)
set(MUSCRIPTOR_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(MUSCRIPTOR_BUILD_BENCH OFF CACHE BOOL "" FORCE)
set(MUSCRIPTOR_GGML_FP32_ACCUM OFF CACHE BOOL "" FORCE)
set(MUSCRIPTOR_METAL_PRECOMPILED OFF CACHE BOOL "" FORCE)  # shaders compile at first use; no Metal toolchain needed
if(WIN32)
  set(MUSCRIPTOR_CPU_VARIANTS ON CACHE BOOL "" FORCE)  # runs on every x86-64 CPU, uses AVX2 where there is one
  # GPU through Vulkan when a Vulkan SDK is given (include/vulkan, bin/glslc). vulkan-1.dll is delay-loaded by the
  # plug-in, so it still loads (and runs on the CPU) on a machine without a Vulkan driver.
  if(TT_VULKAN_SDK)
    set(Vulkan_INCLUDE_DIR "${TT_VULKAN_SDK}/include" CACHE PATH "" FORCE)
    find_program(TT_GLSLC glslc HINTS "${TT_VULKAN_SDK}/bin" NO_DEFAULT_PATH)
    set(Vulkan_GLSLC_EXECUTABLE "${TT_GLSLC}" CACHE FILEPATH "" FORCE)
    get_filename_component(TT_TOOL_DIR "${CMAKE_AR}" DIRECTORY)
    find_program(TT_DLLTOOL NAMES llvm-dlltool x86_64-w64-mingw32-dlltool dlltool HINTS "${TT_TOOL_DIR}")
    set(TT_VULKAN_IMPLIB "${CMAKE_BINARY_DIR}/libvulkan-1.a")
    execute_process(COMMAND "${TT_DLLTOOL}" -m i386:x86-64 -d "${TT_SOURCE_DIR}/cmake/vulkan/vulkan-1.def" -l "${TT_VULKAN_IMPLIB}"
                    RESULT_VARIABLE TT_DLLTOOL_RESULT)
    if(NOT TT_DLLTOOL_RESULT EQUAL 0)
      message(FATAL_ERROR "cannot create the Vulkan import library with ${TT_DLLTOOL}")
    endif()
    set(Vulkan_LIBRARY "${TT_VULKAN_IMPLIB}" CACHE FILEPATH "" FORCE)
    set(SPIRV-Headers_DIR "${TT_VULKAN_SDK}/share/cmake/SPIRV-Headers" CACHE PATH "" FORCE)  # SDK layout, or Khronos' install
    set(MUSCRIPTOR_VULKAN ON CACHE BOOL "" FORCE)
  else()
    set(MUSCRIPTOR_VULKAN OFF CACHE BOOL "" FORCE)
  endif()
endif()
set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
FetchContent_Declare(muscriptor
  GIT_REPOSITORY https://github.com/DamRsn/muscriptor.cpp.git
  GIT_TAG 34a01513f3edfacf21fba7849859b703a6e2a9df
  SOURCE_SUBDIR cpp)
FetchContent_MakeAvailable(muscriptor)

add_library(tonetrace_msbridge STATIC ${TT_SOURCE_DIR}/src/analysis/ml/muscriptor/MuScriptorBridge.cpp)
target_include_directories(tonetrace_msbridge PRIVATE ${TT_SOURCE_DIR}/src)
target_compile_features(tonetrace_msbridge PRIVATE cxx_std_23)
target_link_libraries(tonetrace_msbridge PRIVATE muscriptor_ggml)

# One archive with everything the bridge needs (the main build cannot see this tree's targets).
if(WIN32)
  set(MERGED ${CMAKE_BINARY_DIR}/libtonetrace_muscriptor_win64.a)
  get_target_property(TT_CPU_LIBS muscriptor_ggml_cpu LINK_LIBRARIES)
  list(FILTER TT_CPU_LIBS INCLUDE REGEX "ggml-cpu-")
  set(TT_ARCHIVES $<TARGET_FILE:tonetrace_msbridge> $<TARGET_FILE:muscriptor_ggml> $<TARGET_FILE:pffft> $<TARGET_FILE:ggml>
                  $<TARGET_FILE:ggml-base> $<TARGET_FILE:muscriptor_ggml_cpu> ${TT_CPU_LIBS})
  set(TT_DEPENDS tonetrace_msbridge muscriptor_ggml pffft ggml ggml-base muscriptor_ggml_cpu)
  if(TARGET ggml-vulkan)
    list(APPEND TT_ARCHIVES $<TARGET_FILE:ggml-vulkan>)
    list(APPEND TT_DEPENDS ggml-vulkan)
    file(WRITE "${CMAKE_BINARY_DIR}/has_vulkan.txt" "1")  # the main build links the import library and delay-loads it
  else()
    file(REMOVE "${CMAKE_BINARY_DIR}/has_vulkan.txt")
  endif()
  add_custom_command(OUTPUT ${MERGED}
    COMMAND ${CMAKE_COMMAND} -DOUTPUT=${MERGED} -DAR=${CMAKE_AR} "-DINPUTS=${TT_ARCHIVES}" -P ${CMAKE_CURRENT_SOURCE_DIR}/merge_archives.cmake
    DEPENDS ${TT_DEPENDS}
    COMMENT "Merging the MuScriptor archives" VERBATIM)
  add_custom_target(merged ALL DEPENDS ${MERGED})
  return()
endif()
set(MERGED ${CMAKE_BINARY_DIR}/libtonetrace_muscriptor_arm64.a)
add_custom_command(OUTPUT ${MERGED}
  COMMAND libtool -static -o ${MERGED}
    $<TARGET_FILE:tonetrace_msbridge> $<TARGET_FILE:muscriptor_ggml> $<TARGET_FILE:pffft>
    $<TARGET_FILE:ggml> $<TARGET_FILE:ggml-base> $<TARGET_FILE:ggml-cpu> $<TARGET_FILE:ggml-metal>
  DEPENDS tonetrace_msbridge muscriptor_ggml pffft ggml ggml-base ggml-cpu ggml-metal
  COMMENT "Merging the MuScriptor archives")
add_custom_target(merged ALL DEPENDS ${MERGED})
