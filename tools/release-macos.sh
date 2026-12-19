#!/usr/bin/env bash
# Builds the macOS download: Sixteen and Sixteen FX (Standalone, VST3, AU) plus the OpenUI Gallery, signed with a
# Developer ID Application certificate, notarised by Apple, stapled, and packed into one signed, notarised .dmg.
#
# Needs, once per Mac (see docs/install.md):
#   - a "Developer ID Application" identity in the login keychain;
#   - a notarytool keychain profile:  xcrun notarytool store-credentials <profile> ...
#
# Usage:  tools/release-macos.sh
#   SIGN_IDENTITY   codesign identity      (default: the first "Developer ID Application" identity found)
#   NOTARY_PROFILE  notarytool profile     (default: sixteen-notary)
#   SKIP_NOTARY=1   sign and package only  (for a local check; the result will not pass Gatekeeper)
set -euo pipefail

root="$(cd "$(dirname "$0")/.." && pwd)"
cd "$root"

profile="${NOTARY_PROFILE:-sixteen-notary}"
identity="${SIGN_IDENTITY:-$(security find-identity -v -p codesigning \
    | sed -n 's/.*"\(Developer ID Application: [^"]*\)".*/\1/p' | head -1)}"
[[ -n "$identity" ]] || { echo "No Developer ID Application identity in the keychain." >&2; exit 1; }

version="$(sed -n 's/^project(openui_juce VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)"
build="$root/build/release"
dist="$build/dist"
stage="$dist/stage"
dmg="$dist/Sixteen-$version-macOS.dmg"

echo "== Release build $version"
cmake --preset release
cmake --build --preset release --target Sixteen_All SixteenFX_All OpenUIGallery

sixteen="$build/apps/sixteen"
apps=(
    "$sixteen/Sixteen_artefacts/Release/Standalone/Sixteen.app"
    "$sixteen/SixteenFX_artefacts/Release/Standalone/Sixteen FX.app"
    "$build/apps/gallery/OpenUIGallery_artefacts/Release/OpenUI Gallery.app"
)
plugins=(
    "$sixteen/Sixteen_artefacts/Release/VST3/Sixteen.vst3"
    "$sixteen/Sixteen_artefacts/Release/AU/Sixteen.component"
    "$sixteen/SixteenFX_artefacts/Release/VST3/Sixteen FX.vst3"
    "$sixteen/SixteenFX_artefacts/Release/AU/Sixteen FX.component"
)

# JUCE writes each target's entitlements next to its generated code; Ninja builds do not apply them, so we do. A missing file
# stops the release: an app signed under the hardened runtime without them (Sixteen FX without audio-input) fails at run time.
entitlements_for() {
    local name="$1" found   # e.g. Sixteen_Standalone
    found="$(find "$build/apps" -name "$name.entitlements" -print -quit)"
    [[ -n "$found" ]] || { echo "No $name.entitlements under $build/apps: not signing without it." >&2; return 1; }
    echo "$found"
}

sign() {
    local bundle="$1" ent="$2"
    local args=(--force --options runtime --timestamp --sign "$identity")
    [[ -n "$ent" ]] && args+=(--entitlements "$ent")
    codesign "${args[@]}" "$bundle"
    codesign --verify --strict --deep "$bundle"
}

notarise() {
    local file="$1"
    [[ "${SKIP_NOTARY:-0}" == 1 ]] && { echo "   (notarisation skipped)"; return; }
    local out status
    out="$(xcrun notarytool submit "$file" --keychain-profile "$profile" --wait --output-format json)"
    status="$(printf '%s' "$out" | python3 -c 'import json,sys; print(json.load(sys.stdin).get("status",""))')"
    if [[ "$status" != "Accepted" ]]; then
        echo "Notarisation status: ${status:-unknown}" >&2
        local id; id="$(printf '%s' "$out" | python3 -c 'import json,sys; print(json.load(sys.stdin).get("id",""))')"
        [[ -n "$id" ]] && xcrun notarytool log "$id" --keychain-profile "$profile" >&2
        exit 1
    fi
}

echo "== Signing as: $identity"
# Assigned first: set -e stops on a failed assignment, not on a failed substitution inside another command's arguments.
ent="$(entitlements_for Sixteen_Standalone)";   sign "${apps[0]}" "$ent"
ent="$(entitlements_for SixteenFX_Standalone)"; sign "${apps[1]}" "$ent"
ent="$(entitlements_for OpenUIGallery)";        sign "${apps[2]}" "$ent"
for p in "${plugins[@]}"; do sign "$p" ""; done

rm -rf "$dist"; mkdir -p "$stage/Plugins"
for a in "${apps[@]}"; do ditto "$a" "$stage/$(basename "$a")"; done
for p in "${plugins[@]}"; do ditto "$p" "$stage/Plugins/$(basename "$p")"; done
cp "$root/LICENSE" "$stage/LICENSE.txt"
cat > "$stage/Read me.txt" <<'TXT'
Sixteen and the OpenUI Gallery

Apps: drag Sixteen, Sixteen FX and OpenUI Gallery into Applications.
Plugins: copy the files in Plugins to
  VST3: ~/Library/Audio/Plug-Ins/VST3
  AU:   ~/Library/Audio/Plug-Ins/Components
Replay mode plays the recorded requests with no network and no API key.
Source, install guide and licence (AGPLv3): see the project README.
TXT

echo "== Notarising the apps and plugins"
ditto -c -k --keepParent "$stage" "$dist/stage.zip"
notarise "$dist/stage.zip"
rm -f "$dist/stage.zip"
if [[ "${SKIP_NOTARY:-0}" != 1 ]]; then
    for b in "$stage"/*.app "$stage"/Plugins/*; do xcrun stapler staple -q "$b"; done
fi

echo "== Building the disk image"
ln -s /Applications "$stage/Applications"
hdiutil create -quiet -volname "Sixteen $version" -srcfolder "$stage" -ov -format UDZO "$dmg"
codesign --force --timestamp --sign "$identity" "$dmg"
notarise "$dmg"
if [[ "${SKIP_NOTARY:-0}" != 1 ]]; then
    xcrun stapler staple -q "$dmg"
    xcrun stapler validate -q "$dmg"
    spctl --assess --type open --context context:primary-signature -v "$dmg"
    for a in "$stage"/*.app; do spctl --assess --type execute -v "$a"; done
fi

shasum -a 256 "$dmg"
echo "== Done: $dmg"
