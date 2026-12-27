#!/usr/bin/env bash
# Bundles the installer with the guide and licences: scripts/zip.sh [folder holding LLG_MidiRip_Setup.exe]
set -euo pipefail
cd "$(dirname "$0")/.."; from="${1:-out}"; t="$(mktemp -d)"
cp "$from/LLG_MidiRip_Setup.exe" "docs/LLG MidiRip User Guide.pdf" "docs/READ ME.txt" docs/LICENCES.txt docs/Apache-2.0.txt "$t/"; cp LICENSE "$t/GPL-3.0.txt"
mkdir -p out; rm -f out/LLG_MidiRip_Windows.zip; o="$PWD/out"; (cd "$t" && zip -q9 "$o/LLG_MidiRip_Windows.zip" *); rm -r "$t"
(cd out && sha256sum LLG_MidiRip_Windows.zip | tee SHA256.txt)
