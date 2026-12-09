# Cross-build for 64-bit Windows with llvm-mingw (https://github.com/mstorsjo/llvm-mingw, UCRT variant).
#   cmake -S . -B build-win -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/llvm-mingw-x86_64.cmake -DLLVM_MINGW_ROOT=<toolchain>
# On Windows itself, llvm-mingw's bin folder on PATH is enough (LLVM_MINGW_ROOT may stay empty).
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR x86_64)
set(LLVM_MINGW_ROOT "$ENV{LLVM_MINGW_ROOT}" CACHE PATH "llvm-mingw toolchain folder")
if(LLVM_MINGW_ROOT)
  set(_bin "${LLVM_MINGW_ROOT}/bin/")
endif()
set(CMAKE_C_COMPILER "${_bin}x86_64-w64-mingw32-clang")
set(CMAKE_CXX_COMPILER "${_bin}x86_64-w64-mingw32-clang++")
set(CMAKE_RC_COMPILER "${_bin}x86_64-w64-mingw32-windres")
set(CMAKE_AR "${_bin}llvm-ar" CACHE FILEPATH "")
set(CMAKE_RANLIB "${_bin}llvm-ranlib" CACHE FILEPATH "")
if(LLVM_MINGW_ROOT)
  set(CMAKE_FIND_ROOT_PATH "${LLVM_MINGW_ROOT}/x86_64-w64-mingw32")
endif()
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
# Self-contained binaries: libc++ and the unwinder linked in, no llvm-mingw DLLs next to the plug-in.
set(CMAKE_EXE_LINKER_FLAGS_INIT "-static")
set(CMAKE_SHARED_LINKER_FLAGS_INIT "-static")
set(CMAKE_MODULE_LINKER_FLAGS_INIT "-static")
