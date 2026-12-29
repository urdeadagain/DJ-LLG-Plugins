#!/usr/bin/env bash
# Builds the Windows plugin, standalone app and installer on Linux. Output goes to out/.
# Needs: cmake, ninja, a C++ compiler, curl, unzip, git, nsis, and the JUCE Linux headers (see README).
set -euo pipefail
cd "$(dirname "$0")/.."
. scripts/deps-windows.sh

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
