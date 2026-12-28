#!/usr/bin/env bash
# Bundles an installer with the guide and licences: scripts/zip.sh windows|mac [folder holding the installer]
set -euo pipefail
cd "$(dirname "$0")/.."
case "${1:-}" in windows) f=LLG_MidiRip_Setup.exe; z=LLG_MidiRip_Windows.zip;; mac) f=LLG_MidiRip_Setup.pkg; z=LLG_MidiRip_Mac.zip;; *) echo "Say windows or mac" >&2; exit 1;; esac
from="${2:-out}"; t="$(mktemp -d)"
cp "$from/$f" "docs/LLG MidiRip User Guide.pdf" "docs/READ ME.txt" docs/LICENCES.txt docs/Apache-2.0.txt "$t/"; cp LICENSE "$t/GPL-3.0.txt"
mkdir -p out; rm -f "out/$z"; o="$PWD/out"; (cd "$t" && zip -q9 "$o/$z" *); rm -r "$t"
echo "Built out/$z"
