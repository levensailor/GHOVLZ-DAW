#!/bin/bash
# Usage: tools/macos/make-dmg.sh <version> [build-dir]
# Packages a Release build tree into "GHOVLZ DAW.app" and <build-dir>/GHOVLZ-DAW-<version>.dmg.
#
# Env (optional unless REQUIRE_SIGNING=1):
#   DEVELOPER_ID_IDENTITY     "Developer ID Application: Name (TEAMID)". Without it the app is ad hoc signed.
#   CODESIGN_KEYCHAIN         keychain that holds the identity
#   APPLE_ID, APPLE_NOTARIZATION_PASSWORD (app-specific password), APPLE_TEAM_ID   notarization
#   BUNDLE_ID                 default com.levensailor.ghovlz-daw
#   BUILD_NUMBER              CFBundleVersion, default 1
#   REQUIRE_SIGNING=1         fail instead of falling back to ad hoc signing or skipping notarization
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
VERSION="${1:?usage: make-dmg.sh <version> [build-dir]}"
VERSION="${VERSION#v}"
BUILD_DIR="$(cd "${2:-$ROOT/build}" && pwd)"

APP_NAME="GHOVLZ DAW"
DISPLAY_NAME="GHOVLZ! DAW"
EXECUTABLE="GHOVLZ DAW"
SCANNER="GhovlzPluginScan"
TEST_PLUGIN="GHOVLZ Test Gain.vst3"
BUNDLE_ID="${BUNDLE_ID:-com.levensailor.ghovlz-daw}"
PLUGIN_ID="$BUNDLE_ID.testgain"
BUILD_NUMBER="${BUILD_NUMBER:-1}"
DMG_BASENAME="GHOVLZ-DAW"
REQUIRE_SIGNING="${REQUIRE_SIGNING:-0}"

BIN_DIR="$BUILD_DIR/bin/RELEASE"
VST3_DIR="$BUILD_DIR/VST3/Release"
STAGE="$BUILD_DIR/dmg"
APP="$STAGE/$APP_NAME.app"
DMG="$BUILD_DIR/$DMG_BASENAME-$VERSION.dmg"
NOTARY_ZIP="$BUILD_DIR/$DMG_BASENAME-$VERSION-notarize.zip"
ENTITLEMENTS="$ROOT/tools/macos/GHOVLZ-DAW.entitlements"
PLIST_TEMPLATE="$ROOT/tools/macos/Info.plist.in"
MIN_MACOS="$(sed -n 's/^CMAKE_OSX_DEPLOYMENT_TARGET:STRING=//p' "$BUILD_DIR/CMakeCache.txt" 2>/dev/null)"
MIN_MACOS="${MIN_MACOS:-11.0}"

log() { echo "==> $*"; }
fail() {
    echo "error: $*" >&2
    exit 1
}

identity="${DEVELOPER_ID_IDENTITY:--}"
auth=()
if [ -n "${APPLE_ID:-}" ] && [ -n "${APPLE_NOTARIZATION_PASSWORD:-}" ] && [ -n "${APPLE_TEAM_ID:-}" ]; then
    auth=(--apple-id "$APPLE_ID" --password "$APPLE_NOTARIZATION_PASSWORD" --team-id "$APPLE_TEAM_ID")
fi
if [ "$REQUIRE_SIGNING" = 1 ]; then
    [ "$identity" != "-" ] || fail "REQUIRE_SIGNING=1 but DEVELOPER_ID_IDENTITY is not set"
    [ ${#auth[@]} -gt 0 ] || fail "REQUIRE_SIGNING=1 but APPLE_ID, APPLE_NOTARIZATION_PASSWORD or APPLE_TEAM_ID is missing"
fi

for built in "$BIN_DIR/$EXECUTABLE" "$BIN_DIR/$SCANNER" "$VST3_DIR/$TEST_PLUGIN"; do
    [ -e "$built" ] || fail "missing $built; build the Release tree first"
done

log "assembling $APP_NAME.app $VERSION ($BUILD_NUMBER), macOS $MIN_MACOS+"
rm -rf "$STAGE" "$DMG" "$NOTARY_ZIP"
mkdir -p "$APP/Contents/MacOS" "$APP/Contents/Resources" "$APP/Contents/PlugIns"
cp "$BIN_DIR/$EXECUTABLE" "$APP/Contents/MacOS/$EXECUTABLE"
cp "$BIN_DIR/$SCANNER" "$APP/Contents/MacOS/$SCANNER"
cp -R "$ROOT/assets" "$APP/Contents/Resources/assets"
cp -R "$VST3_DIR/$TEST_PLUGIN" "$APP/Contents/PlugIns/$TEST_PLUGIN"
sed -e "s|@DISPLAY_NAME@|$DISPLAY_NAME|g" \
    -e "s|@EXECUTABLE@|$EXECUTABLE|g" \
    -e "s|@BUNDLE_ID@|$BUNDLE_ID|g" \
    -e "s|@APP_NAME@|$APP_NAME|g" \
    -e "s|@VERSION@|$VERSION|g" \
    -e "s|@BUILD_NUMBER@|$BUILD_NUMBER|g" \
    -e "s|@MIN_MACOS@|$MIN_MACOS|g" \
    "$PLIST_TEMPLATE" > "$APP/Contents/Info.plist"
plutil -lint "$APP/Contents/Info.plist"
lipo -info "$APP/Contents/MacOS/$EXECUTABLE"

flags=(--force --options runtime --sign "$identity")
if [ "$identity" = "-" ]; then
    flags+=(--timestamp=none)
else
    flags+=(--timestamp)
    [ -f "${CODESIGN_KEYCHAIN:-}" ] && flags+=(--keychain "$CODESIGN_KEYCHAIN")
fi
sign() {
    local attempt
    for attempt in 1 2 3; do
        codesign "$@" && return 0
        [ "$attempt" -eq 3 ] && return 1
        log "codesign failed (attempt $attempt/3); retrying"
        sleep 2
    done
}

xattr -cr "$APP"
log "signing with $([ "$identity" = "-" ] && echo "an ad hoc identity" || echo "$identity")"
# Inside out, and not --deep, so the plug-in does not inherit the app's entitlements.
sign "${flags[@]}" --identifier "$PLUGIN_ID" "$APP/Contents/PlugIns/$TEST_PLUGIN"
sign "${flags[@]}" --entitlements "$ENTITLEMENTS" "$APP/Contents/MacOS/$SCANNER"
sign "${flags[@]}" --entitlements "$ENTITLEMENTS" "$APP"
codesign --verify --deep --strict --verbose=2 "$APP"

# notarize <file-to-submit> <file-to-staple>
notarize() {
    if [ "$identity" = "-" ] || [ ${#auth[@]} -eq 0 ]; then
        log "skipping notarization of $(basename "$1"): identity or credentials not configured"
        return 0
    fi
    log "notarizing $(basename "$1")"
    # The upload can stall before Apple has the file, so only the upload is retried.
    local attempt output id=""
    for attempt in 1 2 3; do
        if output="$(perl -e 'alarm shift; exec @ARGV or die $!' 180 xcrun notarytool submit "$1" "${auth[@]}" --no-wait --output-format json)"; then
            id="$(printf '%s\n' "$output" | sed -n 's/.*"id" *: *"\([^"]*\)".*/\1/p' | head -1)"
            [ -n "$id" ] && break
        fi
        log "upload attempt $attempt of $(basename "$1") did not finish"
        sleep 10
    done
    [ -n "$id" ] || fail "could not upload $(basename "$1") for notarization"
    log "Apple has $(basename "$1") as submission $id"
    xcrun notarytool wait "$id" "${auth[@]}" --timeout 15m || true
    local status
    status="$(xcrun notarytool info "$id" "${auth[@]}" --output-format json | sed -n 's/.*"status" *: *"\([^"]*\)".*/\1/p' | head -1)"
    if [ "$status" != "Accepted" ]; then
        xcrun notarytool log "$id" "${auth[@]}" || true
        fail "notarization of $(basename "$1") finished as ${status:-unknown}"
    fi
    xcrun stapler staple "$2"
    xcrun stapler validate "$2"
}

assess() {
    if [ "$identity" = "-" ] || [ ${#auth[@]} -eq 0 ]; then
        return 0
    fi
    if ! spctl --assess --verbose=2 "$@"; then
        [ "$REQUIRE_SIGNING" = 1 ] && fail "Gatekeeper rejected ${*: -1}"
        log "Gatekeeper rejected ${*: -1}"
    fi
}

if [ "$identity" != "-" ]; then
    ditto -c -k --keepParent "$APP" "$NOTARY_ZIP"
    notarize "$NOTARY_ZIP" "$APP"
    rm -f "$NOTARY_ZIP"
    assess --type execute "$APP"
fi

ln -s /Applications "$STAGE/Applications"
for attempt in 1 2 3; do
    hdiutil create -volname "$DISPLAY_NAME $VERSION" -srcfolder "$STAGE" -ov -format UDZO "$DMG" >/dev/null && break
    [ "$attempt" -eq 3 ] && fail "hdiutil could not create $DMG"
    log "hdiutil failed (attempt $attempt/3); retrying"
    sleep 5
done

if [ "$identity" != "-" ]; then
    dmg_flags=(--force --timestamp --sign "$identity")
    [ -f "${CODESIGN_KEYCHAIN:-}" ] && dmg_flags+=(--keychain "$CODESIGN_KEYCHAIN")
    sign "${dmg_flags[@]}" "$DMG"
    notarize "$DMG" "$DMG"
    assess --type open --context context:primary-signature "$DMG"
fi

log "built $DMG"
[ -n "${GITHUB_OUTPUT:-}" ] && echo "dmg=$DMG" >> "$GITHUB_OUTPUT"
exit 0
