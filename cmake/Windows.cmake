# Windows part of the build (included from CMakeLists.txt): MuScriptor (CPU, x86-64 variants), Media Foundation decoder,
# Win32/Direct2D UI, tools, VST3. Built with llvm-mingw (cmake/toolchains/llvm-mingw-x86_64.cmake), from WSL or Windows.

# ---- MuScriptor engine (muscriptor.cpp MIT + ggml; weights CC BY-NC, downloaded at run time, never bundled) ----
include(ExternalProject)
set(TONETRACE_MS_BUILD "${CMAKE_BINARY_DIR}/muscriptor-win64")
set(TONETRACE_MS_LIB "${TONETRACE_MS_BUILD}/libtonetrace_muscriptor_win64.a")
set(TONETRACE_MS_ARGS -DCMAKE_BUILD_TYPE=Release -DTT_SOURCE_DIR=${CMAKE_SOURCE_DIR})
if(CMAKE_TOOLCHAIN_FILE)
  get_filename_component(TT_TOOLCHAIN "${CMAKE_TOOLCHAIN_FILE}" ABSOLUTE BASE_DIR "${CMAKE_SOURCE_DIR}")  # the sub-build runs elsewhere
  list(APPEND TONETRACE_MS_ARGS -DCMAKE_TOOLCHAIN_FILE=${TT_TOOLCHAIN})
endif()
if(LLVM_MINGW_ROOT)
  list(APPEND TONETRACE_MS_ARGS -DLLVM_MINGW_ROOT=${LLVM_MINGW_ROOT})
endif()
if(CMAKE_MAKE_PROGRAM)
  list(APPEND TONETRACE_MS_ARGS -DCMAKE_MAKE_PROGRAM=${CMAKE_MAKE_PROGRAM})
endif()
# GPU transcription (Vulkan): a Vulkan SDK with include/vulkan and bin/glslc, e.g. the LunarG SDK's x86_64 folder.
set(TONETRACE_VULKAN_SDK "$ENV{VULKAN_SDK}" CACHE PATH "Vulkan SDK for the GPU backend (empty: CPU only)")
if(TONETRACE_VULKAN_SDK)
  list(APPEND TONETRACE_MS_ARGS -DTT_VULKAN_SDK=${TONETRACE_VULKAN_SDK})
  message(STATUS "MuScriptor: Vulkan GPU backend from ${TONETRACE_VULKAN_SDK}")
else()
  message(STATUS "MuScriptor: CPU only (set TONETRACE_VULKAN_SDK for the Vulkan GPU backend)")
endif()
# ggml compiles its shader generator for the build machine; muscriptor.cpp wants CC/CXX in the environment for that.
ExternalProject_Add(muscriptor_win64
  SOURCE_DIR "${CMAKE_SOURCE_DIR}/cmake/muscriptor"
  BINARY_DIR "${TONETRACE_MS_BUILD}"
  CONFIGURE_COMMAND ${CMAKE_COMMAND} -E env CC=cc CXX=c++ ${CMAKE_COMMAND} -G ${CMAKE_GENERATOR} ${TONETRACE_MS_ARGS} <SOURCE_DIR>
  BUILD_COMMAND ${CMAKE_COMMAND} --build <BINARY_DIR> --target merged --parallel
  INSTALL_COMMAND ""
  BUILD_ALWAYS ON
  BUILD_BYPRODUCTS "${TONETRACE_MS_LIB}" "${TONETRACE_MS_BUILD}/libvulkan-1.a")

add_library(tonetrace_ml STATIC src/analysis/ml/MuScriptorTranscriberWin.cpp src/analysis/ml/AudioFileDecoderWin.cpp)
add_dependencies(tonetrace_ml muscriptor_win64)
target_link_libraries(tonetrace_ml PUBLIC tonetrace_core "${TONETRACE_MS_LIB}" winhttp bcrypt mfuuid ole32 shlwapi)
if(TONETRACE_VULKAN_SDK)
  # vulkan-1.dll only when the engine asks for it: without a Vulkan driver the plug-in loads and runs on the CPU.
  target_link_libraries(tonetrace_ml PUBLIC "${TONETRACE_MS_BUILD}/libvulkan-1.a" delayimp)
  target_link_options(tonetrace_ml INTERFACE "-Wl,--delayload=vulkan-1.dll")
endif()

# ---- transcription test with the real model (skips when the model is not downloaded) ----
add_executable(tonetrace_mstest tools/mstest.mm)
set_source_files_properties(tools/mstest.mm PROPERTIES LANGUAGE CXX COMPILE_OPTIONS "-xc++")
target_include_directories(tonetrace_mstest PRIVATE tests)
target_link_libraries(tonetrace_mstest PRIVATE tonetrace_ml)
target_compile_definitions(tonetrace_mstest PRIVATE TONETRACE_MS_FIXTURE="muscriptor-fixture.wav")
add_custom_command(TARGET tonetrace_mstest POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${TONETRACE_MS_BUILD}/_deps/muscriptor-src/testdata/audio/fixture_3chunks_16k.wav"
          "$<TARGET_FILE_DIR:tonetrace_mstest>/muscriptor-fixture.wav")

# ---- model download the way the plug-in does it (tests the downloader; fills the model folder for mstest) ----
add_executable(tonetrace_fetchmodel tools/fetchmodel.cpp)
target_link_libraries(tonetrace_fetchmodel PRIVATE tonetrace_ml)

# ---- Win32 / Direct2D UI ----
file(GLOB UI_WIN_SOURCES src/ui/win/*.cpp)
add_library(tonetrace_ui STATIC ${UI_WIN_SOURCES})
target_include_directories(tonetrace_ui PUBLIC src)
target_link_libraries(tonetrace_ui PUBLIC tonetrace_core tonetrace_ml d2d1 dwrite windowscodecs ole32 oleaut32 uuid shell32 shlwapi comdlg32 user32 gdi32)

# ---- screenshot tool, UI interaction test, benchmark (real view, synthetic events, offscreen Direct2D) ----
foreach(tool uishot uitest)
  add_executable(tonetrace_${tool} tools/win/${tool}_win.cpp)
  target_include_directories(tonetrace_${tool} PRIVATE tests)
  target_link_libraries(tonetrace_${tool} PRIVATE tonetrace_ui)
endforeach()

# ---- VST3: Tonetrace.vst3 bundle, the host test and the validator. Needs the Steinberg VST3 SDK in external/vst3sdk. ----
set(TONETRACE_VST3_SDK_DIR "${CMAKE_SOURCE_DIR}/external/vst3sdk" CACHE PATH "Steinberg VST3 SDK checkout")
if(NOT EXISTS "${TONETRACE_VST3_SDK_DIR}/CMakeLists.txt")
  message(STATUS "VST3 SDK not found in ${TONETRACE_VST3_SDK_DIR}: skipping the VST3 targets")
  return()
endif()
set(SMTG_ENABLE_VSTGUI_SUPPORT OFF CACHE BOOL "" FORCE)
set(SMTG_ENABLE_VST3_PLUGIN_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SMTG_ENABLE_VST3_HOSTING_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SMTG_CREATE_PLUGIN_LINK OFF CACHE BOOL "" FORCE)
set(SMTG_RUN_VST_VALIDATOR OFF CACHE BOOL "" FORCE)
set(SMTG_CREATE_MODULE_INFO OFF CACHE BOOL "" FORCE)
set(SMTG_ADD_VST3_UTILITIES OFF CACHE BOOL "" FORCE)
set(SMTG_CREATE_BUNDLE_FOR_WINDOWS ON CACHE BOOL "" FORCE)
set(SMTG_USE_STATIC_CRT OFF CACHE BOOL "" FORCE)
add_subdirectory("${TONETRACE_VST3_SDK_DIR}" vst3sdk EXCLUDE_FROM_ALL)
# The SDK's data-exchange helper calls std::aligned_alloc, which MinGW's CRT lacks; Tonetrace does not use it.
get_target_property(TT_SDK_SOURCES sdk SOURCES)
list(FILTER TT_SDK_SOURCES EXCLUDE REGEX "utility/dataexchange\\.cpp$")
set_property(TARGET sdk PROPERTY SOURCES ${TT_SDK_SOURCES})
if(TARGET validator)  # its entry point is wmain: MinGW needs -municode for that
  target_link_options(validator PRIVATE -municode)
endif()
set(SDK_ROOT "${TONETRACE_VST3_SDK_DIR}")
set(public_sdk_SOURCE_DIR "${TONETRACE_VST3_SDK_DIR}/public.sdk")
set(SMTG_PACKAGE_ICON_PATH "${CMAKE_SOURCE_DIR}/assets/logo/Tonetrace.ico")
if(NOT CMAKE_HOST_WIN32)
  # The SDK marks the bundle's icon files with `attrib`, which only exists on Windows; when cross-building the
  # installer (install.ps1) sets those attributes instead.
  function(smtg_target_add_folder_icon target icon)
    get_target_property(PLUGIN_PACKAGE_PATH ${target} SMTG_PLUGIN_PACKAGE_PATH)
    add_custom_command(TARGET ${target} POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy ${icon} ${PLUGIN_PACKAGE_PATH}/PlugIn.ico
      COMMAND ${CMAKE_COMMAND} -E copy ${TONETRACE_VST3_SDK_DIR}/cmake/templates/desktop.ini.in ${PLUGIN_PACKAGE_PATH}/desktop.ini)
  endfunction()
endif()

set(VST3_PLUGIN_SOURCES
  src/vst3/TonetraceProcessor.cpp src/vst3/TonetraceController.cpp src/vst3/TonetraceEntry.cpp src/vst3/TonetraceViewWin.cpp)
smtg_add_vst3plugin_with_pkgname(Tonetrace_vst3 Tonetrace SOURCES_LIST ${VST3_PLUGIN_SOURCES})
# The SDK sets the bundle path per configuration only for multi-config generators; Ninja / Makefiles get it here.
get_target_property(TT_PACKAGE_PATH Tonetrace_vst3 SMTG_PLUGIN_PACKAGE_PATH)
set_target_properties(Tonetrace_vst3 PROPERTIES LIBRARY_OUTPUT_DIRECTORY "${TT_PACKAGE_PATH}/Contents/x86_64-win")
target_include_directories(Tonetrace_vst3 PRIVATE src)
target_compile_features(Tonetrace_vst3 PUBLIC cxx_std_17)
target_link_libraries(Tonetrace_vst3 PRIVATE sdk tonetrace_ui tonetrace_ml tonetrace_core)
# Version resource (file properties in Explorer and the DAW's plug-in manager).
configure_file(${CMAKE_SOURCE_DIR}/src/vst3/Tonetrace.rc.in ${CMAKE_BINARY_DIR}/Tonetrace.rc @ONLY)
target_sources(Tonetrace_vst3 PRIVATE ${CMAKE_BINARY_DIR}/Tonetrace.rc)

# ---- headless VST3 host test (SDK hosting classes) ----
set(VST3_SRC "${TONETRACE_VST3_SDK_DIR}/public.sdk/source")
add_executable(tonetrace_hosttest_vst3 tools/hosttest_vst3.mm tools/HostStress.mm
  ${VST3_SRC}/common/memorystream.cpp ${VST3_SRC}/vst/hosting/plugprovider.cpp ${VST3_SRC}/vst/hosting/module_win32.cpp
  ${VST3_SRC}/vst/moduleinfo/moduleinfoparser.cpp)
set_source_files_properties(tools/hosttest_vst3.mm tools/HostStress.mm PROPERTIES LANGUAGE CXX COMPILE_OPTIONS "-xc++")
target_include_directories(tonetrace_hosttest_vst3 PRIVATE tests src ${TONETRACE_VST3_SDK_DIR})
target_compile_features(tonetrace_hosttest_vst3 PRIVATE cxx_std_17)
target_link_libraries(tonetrace_hosttest_vst3 PRIVATE sdk_hosting tonetrace_core ole32 user32 gdi32 shell32)
