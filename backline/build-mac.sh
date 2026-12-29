#!/usr/bin/env bash
# Builds the Mac plugins, standalone app and installer. Run on a Mac with Xcode, cmake and ninja. Output goes to backline/out/.
set -euo pipefail
cd "$(dirname "$0")/.."
. scripts/deps-mac.sh
root="$PWD"; cd backline
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DJUCE_DIR="$deps/JUCE" -DORT_DIR="$deps/$o" ${BL_TESTS:+-DBL_TESTS=ON}
cmake --build build --target BackLine_AU BackLine_VST3 BackLine_Standalone ${BL_TESTS:+harness}

ver="$(sed -n 's/^project (BackLine VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)"
rel=build/BackLine_artefacts/Release; stage=pkg-mac; rm -rf "$stage" out; mkdir -p "$stage"/{models,au,vst3,app,parts,res} out
cp "$root/models/poly.onnx" "$root/models/f0.onnx" "$stage/models/"; cp "$deps/$o/lib/libonnxruntime.1.20.1.dylib" "$stage/models/llg_ort.dylib"
cp -R "$rel/AU/LLG BackLine.component" "$stage/au/"; cp -R "$rel/VST3/LLG BackLine.vst3" "$stage/vst3/"; cp -R "$rel/Standalone/LLG BackLine.app" "$stage/app/"
# ad-hoc signatures: free, and Apple Silicon won't run code without one. This is not an Apple Developer ID.
codesign --force --sign - "$stage/models/llg_ort.dylib"
for b in "$stage/au/LLG BackLine.component" "$stage/vst3/LLG BackLine.vst3" "$stage/app/LLG BackLine.app"; do
  strip -x "$b/Contents/MacOS/LLG BackLine"; codesign --force --sign - "$b"; codesign --verify --strict "$b"
  lipo "$b/Contents/MacOS/LLG BackLine" -verify_arch arm64 x86_64
done
part() { # name, install location, extra args
  local n="$1" to="$2"; shift 2
  if [ "$n" != models ]; then
    pkgbuild --analyze --root "$stage/$n" "$stage/$n.plist" >/dev/null
    plutil -replace 0.BundleIsRelocatable -bool NO "$stage/$n.plist"; plutil -replace 0.BundleIsVersionChecked -bool NO "$stage/$n.plist"
    set -- --component-plist "$stage/$n.plist" "$@"
  fi
  pkgbuild --root "$stage/$n" --identifier "com.djllg.backline.$n" --version "$ver" --install-location "$to" "$@" "$stage/parts/$n.pkg" >/dev/null
}
part models "/Library/Application Support/LLG BackLine/Models"
part au "/Library/Audio/Plug-Ins/Components" --scripts "$root/installer/mac/scripts"
part vst3 "/Library/Audio/Plug-Ins/VST3"
part app "/Applications"
cp installer/mac/*.html "$stage/res/"; cp "$root/LICENSE" "$stage/res/GPL-3.0.txt"
productbuild --distribution installer/mac/distribution.xml --package-path "$stage/parts" --resources "$stage/res" --version "$ver" out/LLG_BackLine_Setup.pkg
echo "Built backline/out/LLG_BackLine_Setup.pkg $ver"
