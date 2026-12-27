#!/usr/bin/env bash
# Builds the Windows plugin, standalone app and installer on Linux. Output goes to out/.
# Needs: cmake, ninja, a C++ compiler, curl, unzip, git, nsis, and the JUCE Linux headers (see README).
set -euo pipefail
cd "$(dirname "$0")/.."
deps="${DEPS_DIR:-$PWD/.deps}"; mkdir -p "$deps"
fetch() { # url sha256 file
  [ -f "$deps/$3" ] || curl -fsSL --retry 3 -o "$deps/$3" "$1"
  echo "$2  $deps/$3" | sha256sum -c - >/dev/null || { echo "Checksum mismatch: $3" >&2; rm -f "$deps/$3"; exit 1; }
}
fetch https://github.com/mstorsjo/llvm-mingw/releases/download/20250114/llvm-mingw-20250114-ucrt-ubuntu-20.04-x86_64.tar.xz a16f52dee819797248e6c7d63b8b1e50a92119f45767ecd8e9633d1733b896e2 llvm-mingw.tar.xz
fetch https://github.com/microsoft/onnxruntime/releases/download/v1.20.1/onnxruntime-win-x64-1.20.1.zip 78d447051e48bd2e1e778bba378bec4ece11191c9e538cf7b2c4a4565e8f5581 onnxruntime.zip
[ -d "$deps/llvm-mingw" ] || { mkdir "$deps/llvm-mingw"; tar xf "$deps/llvm-mingw.tar.xz" -C "$deps/llvm-mingw" --strip-components=1; }
[ -d "$deps/onnxruntime-win-x64-1.20.1" ] || unzip -q "$deps/onnxruntime.zip" -d "$deps"
[ -d "$deps/JUCE" ] || git clone -q --depth 1 -b 7.0.12 https://github.com/juce-framework/JUCE "$deps/JUCE"
[ "$(git -C "$deps/JUCE" rev-parse HEAD)" = 4f43011b96eb0636104cb3e433894cda98243626 ] || { echo "Unexpected JUCE commit" >&2; exit 1; }
export LLVM_MINGW="$deps/llvm-mingw"
# JUCE calls the Windows-only 'attrib' to set a folder icon; it does nothing useful here
mkdir -p "$deps/shim"; printf '#!/bin/sh\nexit 0\n' > "$deps/shim/attrib"; chmod +x "$deps/shim/attrib"; export PATH="$deps/shim:$PATH"

cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE="$PWD/win.cmake" -DJUCE_DIR="$deps/JUCE" -DORT_DIR="$deps/onnxruntime-win-x64-1.20.1"
cmake --build build --target MidiRip_VST3 MidiRip_Standalone

app="pkg/LLG MidiRip"; plug="$app/LLG MidiRip.vst3/Contents"; rel="build/MidiRip_artefacts/Release"
rm -rf pkg out; mkdir -p "$plug/Resources" "$plug/x86_64-win" out
cp "$rel/VST3/LLG MidiRip.vst3/Contents/x86_64-win/LLG MidiRip.vst3" "$plug/x86_64-win/"
cp "$rel/Standalone/LLG MidiRip.exe" "$app/"
"$LLVM_MINGW/bin/x86_64-w64-mingw32-strip" "$app/LLG MidiRip.exe" "$plug/x86_64-win/LLG MidiRip.vst3"
cp models/* "$plug/Resources/"
cp "$deps/onnxruntime-win-x64-1.20.1/lib/onnxruntime.dll" "$plug/Resources/llg_ort.dll"
cp "docs/LLG MidiRip User Guide.pdf" "docs/READ ME.txt" docs/LICENCES.txt docs/Apache-2.0.txt "$app/"; cp LICENSE "$app/GPL-3.0.txt"
(cd installer && "${MAKENSIS:-makensis}" -V2 midirip.nsi)
echo "Built out/LLG_MidiRip_Setup.exe"
