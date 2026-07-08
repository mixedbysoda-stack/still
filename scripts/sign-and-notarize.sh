#!/bin/bash
# ============================================================================
#  Still by Carbonated Audio — one-shot Dev ID sign + PACE wrap + notarize
#  ---------------------------------------------------------------------------
#  HUMAN-GATED: run this YOURSELF (signing is Tier 3 in autonomy.md — agents
#  refuse it). Everything is pre-wired; usage:
#
#      STILL_WCGUID=<GUID> ./scripts/sign-and-notarize.sh
#
#  One-time prerequisites (script checks and tells you if missing):
#    1. PACE wrap config for Still — create on PACE Central (Sign Only,
#       like On Tap/Tonic), pass its GUID as STILL_WCGUID.
#    2. Notary credentials:
#       xcrun notarytool store-credentials AC_NOTARY \
#         --apple-id <appleid> --team-id K7FRP77ZZK --password <app-specific-pw>
#    3. PACE_ACCOUNT=<iLok account id> in env (only needed for the AAX wrap).
#
#  Order per Shipping Playbook / Alex Gallo 2026-05-21: pre-sign the UNWRAPPED
#  AAX FIRST, then wrap, then re-sign, then notarize. Re-run after EVERY
#  rebuild — a fresh build strips PACE and Pro Tools silently rejects it.
# ============================================================================
set -euo pipefail

cd "$(dirname "$0")/.."

CERT="45C26CF1655F48EBC8A21802BDA053514719E1F0"   # Developer ID Application: Miguel Silverio (K7FRP77ZZK)
INSTALLER_CERT="0BA1FB2A11E15E5DB58511B1CEA18E8DFE4C2C8F"  # Developer ID Installer: Miguel Silverio (K7FRP77ZZK)
WRAP="/Applications/PACEAntiPiracy/Eden/Fusion/Versions/5/bin/wraptool"
NOTARY_PROFILE="${NOTARY_PROFILE:-AC_NOTARY}"
VERSION=$(sed -n 's/^project(Still VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)
ART="build/Still_artefacts/Release"

VST3="$ART/VST3/Still.vst3"
AU="$ART/AU/Still.component"
AAX="$ART/AAX/Still.aaxplugin"
APP="$ART/Standalone/Still.app"

for b in "$VST3" "$AU" "$AAX" "$APP"; do
  [ -d "$b" ] || { echo "MISSING $b — build Release first: cmake --build build --config Release"; exit 1; }
done

# --- preflight: notary credentials ---
if ! xcrun notarytool history --keychain-profile "$NOTARY_PROFILE" >/dev/null 2>&1; then
  echo "NO NOTARY PROFILE '$NOTARY_PROFILE'. One-time setup:"
  echo "  xcrun notarytool store-credentials $NOTARY_PROFILE --apple-id <appleid> --team-id K7FRP77ZZK --password <app-specific-pw>"
  exit 1
fi

echo "▸ 1/6  Signing VST3 + AU + Standalone (Dev ID, hardened runtime)…"
for b in "$VST3" "$AU" "$APP"; do
  codesign --force --deep --options runtime --timestamp --sign "$CERT" "$b"
  codesign --verify --deep --strict --verbose=2 "$b"
done

echo "▸ 2/6  AAX: pre-sign UNWRAPPED bundle (Dev ID) BEFORE wrap…"
codesign --force --deep --options runtime --timestamp --sign "$CERT" "$AAX"

if [ -n "${STILL_WCGUID:-}" ]; then
  : "${PACE_ACCOUNT:?set PACE_ACCOUNT=<your iLok/PACE account id> to run the wrap}"
  echo "▸ 3/6  PACE wrap (sign-only config $STILL_WCGUID) via wraptool…"
  "$WRAP" sign \
    --verbose \
    --account "$PACE_ACCOUNT" \
    --wcguid "$STILL_WCGUID" \
    --signid "$CERT" \
    --in  "$AAX" \
    --out "$AAX"
  echo "▸ 3b   Re-signing wrapped AAX (Dev ID, hardened runtime)…"
  codesign --force --deep --options runtime --timestamp --sign "$CERT" "$AAX"
  codesign --verify --deep --strict --verbose=2 "$AAX"
else
  echo "▸ 3/6  SKIPPED PACE wrap — no STILL_WCGUID set."
  echo "        Create a Sign-Only wrap config for Still on PACE Central, then re-run:"
  echo "        STILL_WCGUID=<GUID> PACE_ACCOUNT=<ilok id> ./scripts/sign-and-notarize.sh"
  echo "        (Unwrapped AAX will NOT load in release Pro Tools.)"
fi

echo "▸ 4/6  Notarize plugin bundles (zip batch) + staple…"
NZIP="$(mktemp -d)/Still-bundles.zip"
ditto -c -k --keepParent "$VST3" "$NZIP"
# Submit each bundle separately so stapling works per-bundle.
for b in "$VST3" "$AU" "$AAX" "$APP"; do
  Z="$(mktemp -d)/$(basename "$b").zip"
  ditto -c -k --keepParent "$b" "$Z"
  xcrun notarytool submit "$Z" --keychain-profile "$NOTARY_PROFILE" --wait
  xcrun stapler staple "$b" || echo "  (staple skipped/failed for $(basename "$b") — VST3/AU/AAX tickets still validate online)"
done

echo "▸ 5/6  Rebuild installer from SIGNED artefacts, productsign, notarize, staple…"
bash installer/build-installer.sh   # produces dist/Still-v${VERSION}-Installer-UNSIGNED.pkg
productsign --sign "$INSTALLER_CERT" \
  "dist/Still-v${VERSION}-Installer-UNSIGNED.pkg" \
  "dist/Still-v${VERSION}-Installer.pkg"
xcrun notarytool submit "dist/Still-v${VERSION}-Installer.pkg" --keychain-profile "$NOTARY_PROFILE" --wait
xcrun stapler staple "dist/Still-v${VERSION}-Installer.pkg"

echo "▸ 6/6  Refresh format zips from signed artefacts + Gatekeeper check…"
rm -f "dist/Still-v${VERSION}-VST3.zip" "dist/Still-v${VERSION}-AU.zip" "dist/Still-v${VERSION}-AAX.zip"
(cd "$ART" && \
  zip -qry "../../../dist/Still-v${VERSION}-VST3.zip" VST3/Still.vst3 && \
  zip -qry "../../../dist/Still-v${VERSION}-AU.zip"   AU/Still.component && \
  zip -qry "../../../dist/Still-v${VERSION}-AAX.zip"  AAX/Still.aaxplugin)
spctl -a -vv -t install "dist/Still-v${VERSION}-Installer.pkg" \
  && echo "Gatekeeper: ACCEPTED" \
  || { echo "Gatekeeper REJECTED the signed pkg — investigate before shipping"; exit 1; }

echo ""
echo "DONE. Ship: dist/Still-v${VERSION}-Installer.pkg (+ refreshed zips)."
echo "Delete the -UNSIGNED pkg before uploading anywhere public."
