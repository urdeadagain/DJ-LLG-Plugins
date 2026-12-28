#!/usr/bin/env bash
# Builds the Mac plugins, standalone app and installer. Run on a Mac with Xcode, cmake and ninja. Output goes to out/.
set -euo pipefail
cd "$(dirname "$0")/.."
deps="${DEPS_DIR:-$PWD/.deps}"; mkdir -p "$deps"
o=onnxruntime-osx-universal2-1.20.1
[ -f "$deps/$o.tgz" ] || curl -fsSL --retry 3 -o "$deps/$o.tgz" "https://github.com/microsoft/onnxruntime/releases/download/v1.20.1/$o.tgz"
echo "da4349e01a7e997f5034563183c7183d069caadc1d95f499b560961787813efd  $deps/$o.tgz" | shasum -a 256 -c - >/dev/null || { echo "Checksum mismatch: $o" >&2; exit 1; }
[ -d "$deps/$o" ] || tar xzf "$deps/$o.tgz" -C "$deps"
[ -d "$deps/JUCE" ] || git clone -q --depth 1 -b 7.0.12 https://github.com/juce-framework/JUCE "$deps/JUCE"
[ "$(git -C "$deps/JUCE" rev-parse HEAD)" = 4f43011b96eb0636104cb3e433894cda98243626 ] || { echo "Unexpected JUCE commit" >&2; exit 1; }

export MACOSX_DEPLOYMENT_TARGET=13.3   # also reaches the helper tool JUCE builds first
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
