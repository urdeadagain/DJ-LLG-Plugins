#!/usr/bin/env bash
# Builds the Mac plugins, standalone app and installer. Run on a Mac with Xcode, cmake and ninja. Output goes to out/.
set -euo pipefail
cd "$(dirname "$0")/.."
. scripts/deps-mac.sh
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DJUCE_DIR="$deps/JUCE" -DORT_DIR="$deps/$o" ${RIP_TESTS:+-DRIP_TESTS=ON}
cmake --build build --target MidiRip_AU MidiRip_VST3 MidiRip_Standalone ${RIP_TESTS:+harness}

ver="$(sed -n 's/^project (MidiRip VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)"
rel=build/MidiRip_artefacts/Release; stage=pkg-mac; rm -rf "$stage" out; mkdir -p "$stage"/{models,au,vst3,app,parts,res} out
cp models/* "$stage/models/"; cp "$deps/$o/lib/libonnxruntime.1.20.1.dylib" "$stage/models/llg_ort.dylib"
cp -R "$rel/AU/LLG MidiRip.component" "$stage/au/"; cp -R "$rel/VST3/LLG MidiRip.vst3" "$stage/vst3/"; cp -R "$rel/Standalone/LLG MidiRip.app" "$stage/app/"
# ad-hoc signatures: free, and Apple Silicon won't run code without one. This is not an Apple Developer ID.
codesign --force --sign - "$stage/models/llg_ort.dylib"
for b in "$stage/au/LLG MidiRip.component" "$stage/vst3/LLG MidiRip.vst3" "$stage/app/LLG MidiRip.app"; do
  strip -x "$b/Contents/MacOS/LLG MidiRip"; codesign --force --sign - "$b"; codesign --verify --strict "$b"
  lipo "$b/Contents/MacOS/LLG MidiRip" -verify_arch arm64 x86_64
done
part() { # name, install location, extra args
  local n="$1" to="$2"; shift 2
  if [ "$n" != models ]; then
    pkgbuild --analyze --root "$stage/$n" "$stage/$n.plist" >/dev/null
    plutil -replace 0.BundleIsRelocatable -bool NO "$stage/$n.plist"; plutil -replace 0.BundleIsVersionChecked -bool NO "$stage/$n.plist"
    set -- --component-plist "$stage/$n.plist" "$@"
  fi
  pkgbuild --root "$stage/$n" --identifier "com.djllg.midirip.$n" --version "$ver" --install-location "$to" "$@" "$stage/parts/$n.pkg" >/dev/null
}
part models "/Library/Application Support/LLG MidiRip/Models"
part au "/Library/Audio/Plug-Ins/Components" --scripts installer/mac/scripts
part vst3 "/Library/Audio/Plug-Ins/VST3"
part app "/Applications"
cp installer/mac/*.html "$stage/res/"; cp LICENSE "$stage/res/GPL-3.0.txt"
productbuild --distribution installer/mac/distribution.xml --package-path "$stage/parts" --resources "$stage/res" --version "$ver" out/LLG_MidiRip_Setup.pkg
echo "Built out/LLG_MidiRip_Setup.pkg $ver"
