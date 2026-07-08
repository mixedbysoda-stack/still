#!/bin/bash
# Still — Stage A: Dev ID sign + notarize VST3/AU, pre-sign AAX (pre-wrap).
# Follows the FIZZFUEL/Shipping Playbook recipe. PACE wrap (Stage B) is run
# by Stan interactively; Stage C (finish) resumes after the wrap.
set -euo pipefail

CERT="45C26CF1655F48EBC8A21802BDA053514719E1F0"   # Developer ID Application: Miguel Silverio (K7FRP77ZZK)
PROFILE="carbonator-notary"                        # existing notarytool keychain profile (website-distribution)
REL="$HOME/Desktop/Still/build/Still_artefacts/Release"
VST3="$REL/VST3/Still.vst3"
AU="$REL/AU/Still.component"
AAX="$REL/AAX/Still.aaxplugin"

echo "▸ 1/6 Signing VST3 + AU (Dev ID, hardened runtime, timestamp)…"
codesign --force --deep --options runtime --timestamp --sign "$CERT" "$VST3"
codesign --force --deep --options runtime --timestamp --sign "$CERT" "$AU"
codesign --verify --deep --strict "$VST3"
codesign --verify --deep --strict "$AU"

echo "▸ 2/6 Pre-signing UNWRAPPED AAX (required BEFORE PACE wrap — playbook order)…"
codesign --force --deep --options runtime --timestamp --sign "$CERT" "$AAX"

echo "▸ 3/6 Zipping VST3 + AU for notarization…"
ditto -c -k --keepParent "$VST3" /tmp/Still.vst3.zip
ditto -c -k --keepParent "$AU"  /tmp/Still.component.zip

echo "▸ 4/6 Notarizing VST3 (waits for Apple)…"
xcrun notarytool submit /tmp/Still.vst3.zip --keychain-profile "$PROFILE" --wait

echo "▸ 5/6 Notarizing AU (waits for Apple)…"
xcrun notarytool submit /tmp/Still.component.zip --keychain-profile "$PROFILE" --wait

echo "▸ 6/6 Stapling tickets…"
xcrun stapler staple "$VST3"
xcrun stapler staple "$AU"

echo ""
echo "— Gatekeeper checks —"
spctl -a -vv -t install "$VST3"
spctl -a -vv -t install "$AU"
echo ""
echo "✅ Stage A complete. VST3 + AU signed/notarized/stapled; AAX pre-signed and ready for PACE wrap (Stage B)."
