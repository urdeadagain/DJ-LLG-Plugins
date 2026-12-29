# Sourced by the Mac builds. Downloads pinned tools once and sets $deps and $o. Run from the repository root.
deps="${DEPS_DIR:-$PWD/.deps}"; mkdir -p "$deps"
o=onnxruntime-osx-universal2-1.20.1
[ -f "$deps/$o.tgz" ] || curl -fsSL --retry 3 -o "$deps/$o.tgz" "https://github.com/microsoft/onnxruntime/releases/download/v1.20.1/$o.tgz"
echo "da4349e01a7e997f5034563183c7183d069caadc1d95f499b560961787813efd  $deps/$o.tgz" | shasum -a 256 -c - >/dev/null || { echo "Checksum mismatch: $o" >&2; exit 1; }
[ -d "$deps/$o" ] || tar xzf "$deps/$o.tgz" -C "$deps"
[ -d "$deps/JUCE" ] || git clone -q --depth 1 -b 7.0.12 https://github.com/juce-framework/JUCE "$deps/JUCE"
[ "$(git -C "$deps/JUCE" rev-parse HEAD)" = 4f43011b96eb0636104cb3e433894cda98243626 ] || { echo "Unexpected JUCE commit" >&2; exit 1; }

export MACOSX_DEPLOYMENT_TARGET=13.3   # also reaches the helper tool JUCE builds first
