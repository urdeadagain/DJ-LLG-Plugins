#!/usr/bin/env bash
# Builds the Windows plugin, standalone app and installer on Linux into backline/out. Same requirements as scripts/build.sh.
set -euo pipefail
cd "$(dirname "$0")/.."
. scripts/deps-windows.sh
root="$PWD"; ort="$deps/onnxruntime-win-x64-1.20.1"; cd backline
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE="$root/win.cmake" -DJUCE_DIR="$deps/JUCE" -DORT_DIR="$ort" ${BL_TESTS:+-DBL_TESTS=ON}
cmake --build build --target BackLine_VST3 BackLine_Standalone ${BL_TESTS:+harness}
app="pkg/LLG BackLine"; plug="$app/LLG BackLine.vst3/Contents"; rel="build/BackLine_artefacts/Release"
rm -rf pkg out; mkdir -p "$plug/Resources" "$plug/x86_64-win" out
cp "$rel/VST3/LLG BackLine.vst3/Contents/x86_64-win/LLG BackLine.vst3" "$plug/x86_64-win/"; cp "$rel/Standalone/LLG BackLine.exe" "$app/"
"$LLVM_MINGW/bin/x86_64-w64-mingw32-strip" "$app/LLG BackLine.exe" "$plug/x86_64-win/LLG BackLine.vst3"
cp "$root/models/poly.onnx" "$root/models/f0.onnx" "$plug/Resources/"; cp "$ort/lib/onnxruntime.dll" "$plug/Resources/llg_ort.dll"
cp "docs/LLG BackLine User Guide.pdf" "docs/READ ME.txt" docs/LICENCES.txt "$root/docs/Apache-2.0.txt" "$app/"; cp "$root/LICENSE" "$app/GPL-3.0.txt"
(cd installer && "${MAKENSIS:-makensis}" -V2 backline.nsi)
echo "Built backline/out/LLG_BackLine_Setup.exe"
