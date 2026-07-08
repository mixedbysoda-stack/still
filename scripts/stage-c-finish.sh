#!/bin/bash
# Still — Stage C: post-wrap finish. Re-sign wrapped AAX → notarize + staple →
# signed installer (productsign + notarize + staple) → refresh dist zips → verify.
set -euo pipefail

APP_CERT="45C26CF1655F48EBC8A21802BDA053514719E1F0"      # Developer ID Application
INST_CERT="0BA1FB2A11E15E5DB58511B1CEA18E8DFE4C2C8F"     # Developer ID Installer
PROFILE="carbonator-notary"
ROOT="$HOME/Desktop/Still"
REL="$ROOT/build/Still_artefacts/Release"
AAX="$REL/AAX/Still.aaxplugin"

echo "▸ 1/7 Re-signing the WRAPPED AAX (Dev ID, hardened runtime)…"
codesign --force --deep --options runtime --timestamp --sign "$APP_CERT" "$AAX"
codesign --verify --deep --strict --verbose=2 "$AAX"

echo "▸ 2/7 Notarizing AAX…"
ditto -c -k --keepParent "$AAX" /tmp/Still.aaxplugin.zip
xcrun notarytool submit /tmp/Still.aaxplugin.zip --keychain-profile "$PROFILE" --wait

echo "▸ 3/7 Stapling AAX…"
xcrun stapler staple "$AAX"
spctl -a -vv -t install "$AAX"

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
echo "--- AAX ---";  codesign -dv "$AAX" 2>&1 | grep -E "Authority|TeamIdentifier|flags" | head -3 || true
spctl -a -vv -t install "$AAX" || true
echo "--- PKG ---";  pkgutil --check-signature "$SIGNED" | head -4
spctl -a -vv -t install "$SIGNED" || true
echo "--- dist ---"; ls -la "$ROOT/dist/"
echo ""
echo "✅ Stage C complete — all formats signed, notarized, stapled; signed installer in dist/."
