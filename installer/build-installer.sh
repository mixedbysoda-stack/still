#!/bin/bash
# Still by Carbonated Audio — macOS installer, productbuild wizard w/ branded sidebar (CA standard).
# Still is a free product: no licensing/demo/activation build modes. This script always
# packages the plain Release artefacts and produces an UNSIGNED pkg.
# Signing (productsign) + notarization + stapling are human-gated steps — NOT run here.
# Usage: ./installer/build-installer.sh
set -euo pipefail

cd "$(dirname "$0")/.."
VERSION=$(sed -n 's/^project(Still VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)

ART="build/Still_artefacts/Release"
OUT="dist/Still-v${VERSION}-Installer-UNSIGNED.pkg"

[ -f installer/Resources/sidebar.png ] || { echo "MISSING installer/Resources/sidebar.png (portrait crop ~420x700)"; exit 1; }

mkdir -p dist

pkgbuild --component "$ART/VST3/Still.vst3" \
         --install-location "/Library/Audio/Plug-Ins/VST3" \
         --identifier "com.carbonatedaudio.still.vst3" \
         --version "$VERSION" \
         dist/Still-VST3.pkg

pkgbuild --component "$ART/AU/Still.component" \
         --install-location "/Library/Audio/Plug-Ins/Components" \
         --identifier "com.carbonatedaudio.still.au" \
         --version "$VERSION" \
         dist/Still-AU.pkg

pkgbuild --component "$ART/AAX/Still.aaxplugin" \
         --install-location "/Library/Application Support/Avid/Audio/Plug-Ins" \
         --identifier "com.carbonatedaudio.still.aax" \
         --version "$VERSION" \
         dist/Still-AAX.pkg

productbuild --distribution installer/distribution.xml \
             --resources installer/Resources \
             --package-path dist \
             "$OUT"

rm -f dist/Still-VST3.pkg dist/Still-AU.pkg dist/Still-AAX.pkg
echo "Built: $OUT (UNSIGNED)"
echo "Next (human-gated): productsign --sign 'Developer ID Installer: ...' + notarytool submit + stapler staple"
