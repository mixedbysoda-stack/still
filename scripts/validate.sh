#!/bin/bash
# Validate Still's VST3 + AU. Run from repo root after a Release build.
set -euo pipefail

PLUGINVAL="/tmp/pluginval.app/Contents/MacOS/pluginval"
if [ ! -x "$PLUGINVAL" ]; then
    echo "Downloading pluginval..."
    curl -L -o /tmp/pluginval_macOS.zip \
      "https://github.com/Tracktion/pluginval/releases/latest/download/pluginval_macOS.zip"
    unzip -oq /tmp/pluginval_macOS.zip -d /tmp
fi

echo "=== pluginval (VST3, strictness 8) ==="
"$PLUGINVAL" --strictness-level 8 --validate \
    "build/Still_artefacts/Release/VST3/Still.vst3"

echo "=== auval ==="
# COPY_PLUGIN_AFTER_BUILD installed the AU; force a component re-scan first
killall -9 AudioComponentRegistrar 2>/dev/null || true
auval -v aufx Stil CbAu

echo "ALL VALIDATION PASSED"
