#!/bin/bash
# Still — Stage C2: signed installer + zips + final verification (steps 4-7,
# resumed after the AAX ticket-propagation pause).
set -euo pipefail

INST_CERT="0BA1FB2A11E15E5DB58511B1CEA18E8DFE4C2C8F"     # Developer ID Installer
PROFILE="carbonator-notary"
ROOT="$HOME/Desktop/Still"
REL="$ROOT/build/Still_artefacts/Release"
AAX="$REL/AAX/Still.aaxplugin"

echo "▸ 4/7 Rebuilding installer from the signed bundles…"
cd "$ROOT"
bash installer/build-installer.sh

echo "▸ 5/7 productsign + notarize + staple the PKG…"
UNSIGNED="$ROOT/dist/Still-v1.0.0-Installer-UNSIGNED.pkg"
SIGNED="$ROOT/dist/Still-v1.0.0-Installer.pkg"
productsign --sign "$INST_CERT" "$UNSIGNED" "$SIGNED"
xcrun notarytool submit "$SIGNED" --keychain-profile "$PROFILE" --wait
xcrun stapler staple "$SIGNED"
rm -f "$UNSIGNED"

echo "▸ 6/7 Refreshing dist zips with signed bundles…"
cd "$REL"
rm -f "$ROOT"/dist/Still-v1.0.0-{VST3,AU,AAX}.zip
zip -qry "$ROOT/dist/Still-v1.0.0-VST3.zip" VST3/Still.vst3
zip -qry "$ROOT/dist/Still-v1.0.0-AU.zip"   AU/Still.component
zip -qry "$ROOT/dist/Still-v1.0.0-AAX.zip"  AAX/Still.aaxplugin

echo "▸ 7/7 Final verification…"
echo "--- AAX spctl (re-check after propagation) ---"
spctl -a -vv -t install "$AAX" || echo "AAX-SPCTL-STILL-PENDING"
echo "--- VST3 / AU ---"
spctl -a -t install "$REL/VST3/Still.vst3" && echo "VST3: accepted"
spctl -a -t install "$REL/AU/Still.component" && echo "AU: accepted"
echo "--- PKG ---"
pkgutil --check-signature "$SIGNED" | head -4
spctl -a -vv -t install "$SIGNED"
echo "--- dist ---"
ls -la "$ROOT/dist/"
echo ""
echo "✅ Stage C2 complete."
