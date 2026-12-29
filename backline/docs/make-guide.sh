#!/usr/bin/env bash
# Rebuilds the PDF guide with Chrome
cd "$(dirname "$0")"; google-chrome --headless --no-sandbox --disable-gpu --no-pdf-header-footer --print-to-pdf="LLG BackLine User Guide.pdf" "file://$PWD/user-guide.html"
