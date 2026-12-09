#!/bin/bash
# Tonetrace for Windows: cross-build with llvm-mingw (from WSL or Linux), test on Windows, package. One command.
#   ./build-windows.sh                full run: build, unit tests, transcription test (GPU), UI test, validator, host test,
#                                     screenshots (docs/windows)
#   ./build-windows.sh --no-tests     build only
#   ./build-windows.sh --release-zip  full run, then dist/Tonetrace-<version>-Windows.zip (bundle, Install.cmd, README)
# The tests run the .exe files on Windows itself, so they need WSL; on plain Linux they are skipped.
# Needs: llvm-mingw (LLVM_MINGW_ROOT or ~/opt/llvm-mingw-*), CMake 3.25+, Ninja, the VST3 SDK in external/vst3sdk (see
# README), and for the GPU backend a Vulkan SDK (VULKAN_SDK: include/vulkan, bin/glslc, share/cmake/SPIRV-Headers).
set -euo pipefail
cd "$(dirname "$0")"

VERSION="$(head -n 1 VERSION)"
BUILD=build-win
DO_TESTS=1
DO_ZIP=0
for arg in "$@"; do
  case "$arg" in
    --no-tests) DO_TESTS=0 ;;
    --release-zip) DO_ZIP=1 ;;
    *) echo "unknown option: $arg"; exit 2 ;;
  esac
done
[[ -f external/vst3sdk/CMakeLists.txt ]] || { echo "external/vst3sdk is missing: see README (VST3 SDK holen)"; exit 1; }

if [[ -z "${LLVM_MINGW_ROOT:-}" ]]; then
  LLVM_MINGW_ROOT="$(ls -d "$HOME"/opt/llvm-mingw-*-ucrt-* 2>/dev/null | sort | tail -1 || true)"
fi
[[ -x "${LLVM_MINGW_ROOT:-}/bin/x86_64-w64-mingw32-clang++" ]] || { echo "llvm-mingw not found: set LLVM_MINGW_ROOT"; exit 1; }
export LLVM_MINGW_ROOT
if [[ -z "${VULKAN_SDK:-}" ]]; then
  VULKAN_SDK="$(ls -d "$HOME"/opt/vulkan/*/x86_64 2>/dev/null | sort | tail -1 || true)"
fi
CMAKE="$(command -v cmake)"
[[ -x "$HOME/.local/bin/cmake" ]] && CMAKE="$HOME/.local/bin/cmake"
NINJA="$(command -v ninja || echo "$HOME/.local/bin/ninja")"

step() { printf '\n==> %s\n' "$1"; }
can_run_windows() { [[ -e /proc/sys/fs/binfmt_misc/WSLInterop ]] && command -v cmd.exe >/dev/null; }
win() { tr -d '\r'; }  # Windows line endings in the tools' output

step "Configure + build ($VERSION, $(git rev-parse --short HEAD 2>/dev/null || echo nogit), GPU: ${VULKAN_SDK:-none})"
"$CMAKE" -S . -B "$BUILD" -G Ninja -DCMAKE_MAKE_PROGRAM="$NINJA" -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/llvm-mingw-x86_64.cmake -DTONETRACE_VULKAN_SDK="${VULKAN_SDK:-}" >/dev/null
if ! "$CMAKE" --build "$BUILD" > "$BUILD/build.log" 2>&1; then
  grep -E "error|FAILED|CMake Error" "$BUILD/build.log" | head -20
  echo "the build failed: $BUILD/build.log"
  exit 1
fi
grep -E "(src|tools|tests)/.*warning" "$BUILD/build.log" | grep -v "external/" || true
"$CMAKE" --build "$BUILD" --target validator > "$BUILD/validator-build.log" 2>&1 || { tail -20 "$BUILD/validator-build.log"; exit 1; }
BUNDLE="$BUILD/VST3/Release/Tonetrace.vst3"
DLL="$BUNDLE/Contents/x86_64-win/Tonetrace.vst3"
[[ -f "$DLL" ]] || { echo "the plug-in was not built: $DLL"; exit 1; }
# Nothing but Windows' own DLLs: the C++ runtime is linked in, Media Foundation and Vulkan are loaded at run time.
FOREIGN="$("$LLVM_MINGW_ROOT/bin/llvm-objdump" -p "$DLL" | awk '/DLL Name:/ {print tolower($3)}' |
  grep -vE '^(api-ms-win-.*|kernel32|user32|gdi32|ole32|oleaut32|shell32|advapi32|winhttp|bcrypt|d2d1|dwrite|comdlg32|shlwapi|windowscodecs)\.dll$' || true)"
[[ -z "$FOREIGN" ]] || { echo "the plug-in imports DLLs a plain Windows lacks: $FOREIGN"; exit 1; }
ls -l "$DLL"

if [[ $DO_TESTS -eq 1 ]] && ! can_run_windows; then
  echo "Not on WSL: the Windows tests are skipped."
  DO_TESTS=0
fi
if [[ $DO_TESTS -eq 1 ]]; then
  WIN_BUNDLE="$(wslpath -w "$BUNDLE")"
  step "Unit tests"
  (cd "$BUILD" && ./tonetrace_tests.exe | win | tee unittests.log | tail -1)
  grep -q " 0 failed" "$BUILD/unittests.log"

  step "Transcription test (real model, GPU if there is one; skipped until the plug-in has downloaded the model)"
  (cd "$BUILD" && ./tonetrace_mstest.exe 2>&1 | win | tee mstest.log | tail -4)
  grep -qE "MSTEST (PASSED|SKIPPED)" "$BUILD/mstest.log"

  step "UI interaction test (synthetic mouse, wheel and key events on the real view)"
  (cd "$BUILD" && ./tonetrace_uitest.exe 2>&1 | win | tee uitest.log | tail -3)
  grep -q "UI INTERACTION TEST PASSED" "$BUILD/uitest.log"

  step "Steinberg validator on the bundle"
  (cd "$BUILD" && ./bin/validator.exe "$WIN_BUNDLE" 2>&1 | win > validator.log || true)
  tail -4 "$BUILD/validator.log"
  grep -q "0 tests failed" "$BUILD/validator.log"
  if grep -qiE "warn|\[Failed\]" "$BUILD/validator.log"; then echo "the validator reported warnings"; exit 1; fi

  step "VST3 host test"
  (cd "$BUILD" && ./tonetrace_hosttest_vst3.exe "$WIN_BUNDLE" 2>&1 | win | tee hosttest.log | tail -3)
  grep -q "HOSTTEST VST3 PASSED" "$BUILD/hosttest.log"

  step "UI screenshots (docs/windows)"
  mkdir -p docs/windows
  (cd "$BUILD" && ./tonetrace_uishot.exe "$(wslpath -w ../docs/windows)" 2 | win | tail -1)
fi

if [[ $DO_ZIP -eq 1 ]]; then
  step "Release archive"
  PKG="Tonetrace-$VERSION"
  STAGE="$BUILD/release/$PKG"
  rm -rf "$BUILD/release" && mkdir -p "$STAGE" dist
  cp -r "$BUNDLE" "$STAGE/Tonetrace.vst3"
  crlf() { sed 's/\r*$/\r/' "$1" > "$2"; }  # Notepad-friendly line endings
  crlf tools/release/windows/README.txt "$STAGE/README.txt"
  crlf THIRD_PARTY_LICENSES.md "$STAGE/THIRD_PARTY_LICENSES.md"
  for f in install.ps1 uninstall.ps1 Install.cmd Uninstall.cmd; do crlf "tools/release/windows/$f" "$STAGE/$f"; done
  cp docs/logo.png "$STAGE/Tonetrace-Logo.png"
  ZIP="dist/Tonetrace-$VERSION-Windows.zip"
  rm -f "$ZIP"
  (cd "$BUILD/release" && zip -qr -X "../../$ZIP" "$PKG")
  unzip -l "$ZIP" | tail -14
  echo "Created $ZIP ($(du -h "$ZIP" | cut -f1))"
fi

printf '\nAll steps passed.\n'
