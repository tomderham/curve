#!/bin/bash
# Makes the installer for the Curve FX plug-ins from what scripts/build-curve-fx.sh built: strips and
# signs each plug-in, and puts them in one package where each can be left out, in either format.
#
#   scripts/package-curve-fx.sh             signed, notarized: Curve_FX_Installer.pkg in the repository,
#                                           where prepare_publish.sh looks for it
#   scripts/package-curve-fx.sh --test      signed only, in build-fx/, to try the installer
#
# Needs the Developer ID Application and Developer ID Installer certificates, and the keychain
# profile that prepare_publish.sh notarizes with.

set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BUILD="$ROOT/build-fx"
WORK="$BUILD/package"
APP_IDENTITY="Developer ID Application"
INSTALLER_IDENTITY="Developer ID Installer"
NOTARY_PROFILE="notary-profile"
PKG_NAME="Curve_FX_Installer.pkg"       # the DMG links to this name; see prepare_publish.sh
TEST=0

case "${1:-}" in
    "") ;;
    --test) TEST=1 ;;
    *) echo "Unknown option: $1" >&2; exit 1 ;;
esac

VERSION="$(sed -nE 's/^project\(Curve VERSION ([0-9.]+).*/\1/p' "$ROOT/CMakeLists.txt")"
TABLE="$(sed -nE 's/^curve_fx\("?([^"]+)"? [A-Za-z]+Node ([A-Za-z]{4}) .*/\1/p' "$ROOT/fx/CMakeLists.txt" | sort)"

plain() { tr -cd 'A-Za-z0-9' <<< "$1"; }
lower() { plain "$1" | tr 'A-Z' 'a-z'; }

# Every plug-in in the table has to be there, for both architectures, and at this version
while read -r name; do
    for bundle in "AU/Curve $name.component" "VST3/Curve $name.vst3"; do
        path="$BUILD/CurveFX_$(plain "$name")_artefacts/Release/$bundle"
        [ -f "$path/Contents/MacOS/Curve $name" ] || { echo "Not built: $bundle" >&2; exit 1; }
        [ "$(lipo -archs "$path/Contents/MacOS/Curve $name" | tr ' ' '\n' | sort | xargs)" = "arm64 x86_64" ] || { echo "Not universal: $bundle" >&2; exit 1; }
        built="$(plutil -extract CFBundleShortVersionString raw "$path/Contents/Info.plist")"
        [ "$built" = "$VERSION" ] || { echo "$bundle is version $built, not $VERSION: build it again" >&2; exit 1; }
    done
done <<< "$TABLE"

rm -rf "$WORK"
mkdir -p "$WORK/packages" "$WORK/resources"

# One plug-in in one format: a copy, stripped and signed, in a component package of its own
component() {
    local name="$1" kind="$2" suffix folder id root bundle
    if [ "$kind" = AU ]; then suffix=component; folder=Components; else suffix=vst3; folder=VST3; fi
    id="com.thomasderham.curvefx.$(lower "$name").$(tr 'A-Z' 'a-z' <<< "$kind").pkg"
    root="$WORK/roots/$(plain "$name")-$kind"
    bundle="$root/Curve $name.$suffix"
    mkdir -p "$root"
    ditto "$BUILD/CurveFX_$(plain "$name")_artefacts/Release/$kind/Curve $name.$suffix" "$bundle"
    xattr -cr "$bundle"
    strip -x "$bundle/Contents/MacOS/Curve $name" 2>/dev/null
    codesign --force --options runtime --timestamp --sign "$APP_IDENTITY" "$bundle" 2>/dev/null
    codesign --verify --strict "$bundle"

    # Installed where hosts look, even if there's a copy elsewhere, and over whatever version is there
    pkgbuild --analyze --root "$root" "$root.plist" > /dev/null
    plutil -replace 0.BundleIsRelocatable -bool NO "$root.plist"
    plutil -replace 0.BundleIsVersionChecked -bool NO "$root.plist"
    pkgbuild --root "$root" --component-plist "$root.plist" --identifier "$id" --version "$VERSION" \
             --install-location "/Library/Audio/Plug-Ins/$folder" "$WORK/packages/$id" > /dev/null
}
export -f component plain lower
export BUILD WORK VERSION APP_IDENTITY

echo "Signing and packing $(wc -l <<< "$TABLE" | tr -d ' ') plug-ins, version $VERSION..."
while read -r name; do printf '%s\0AU\0%s\0VST3\0' "$name" "$name"; done <<< "$TABLE" \
    | xargs -0 -n 2 -P 6 bash -euo pipefail -c 'component "$1" "$2" || { echo "Failed: $1 $2" >&2; exit 255; }' _

cat > "$WORK/resources/welcome.html" <<HTML
<html><body style="font-family: -apple-system; font-size: 13px">
<p>This installs Curve's plug-ins, version $VERSION, as Audio Units and VST3s, for use in your DAW.</p>
<p>To leave some out, deselect them in the list before you click Install.</p>
<p>Curve itself already has them: you don't need these to use them there.</p>
</body></html>
HTML
cp "$ROOT/LICENSE" "$WORK/resources/license.txt"

{
    echo '<?xml version="1.0" encoding="utf-8"?>'
    echo '<installer-gui-script minSpecVersion="2">'
    echo "    <title>Curve FX Plug-ins</title>"
    echo '    <welcome file="welcome.html" mime-type="text/html"/>'
    echo '    <license file="license.txt" mime-type="text/plain"/>'
    echo '    <options customize="always" require-scripts="false" hostArchitectures="arm64,x86_64"/>'
    echo '    <domains enable_localSystem="true" enable_currentUserHome="false" enable_anywhere="false"/>'
    echo '    <allowed-os-versions><os-version min="14.2"/></allowed-os-versions>'
    echo '    <choices-outline>'
    for kind in au vst3; do
        echo "        <line choice=\"$kind\">"
        while read -r name; do echo "            <line choice=\"$(lower "$name").$kind\"/>"; done <<< "$TABLE"
        echo '        </line>'
    done
    echo '    </choices-outline>'
    echo '    <choice id="au" title="Audio Units" description="For Logic Pro, GarageBand and most other DAWs on the Mac"/>'
    echo '    <choice id="vst3" title="VST3" description="For Cubase, Bitwig Studio and other DAWs that use VST3"/>'
    while read -r name; do
        for kind in au vst3; do
            id="com.thomasderham.curvefx.$(lower "$name").$kind.pkg"
            echo "    <choice id=\"$(lower "$name").$kind\" title=\"Curve $name\"><pkg-ref id=\"$id\"/></choice>"
            echo "    <pkg-ref id=\"$id\" version=\"$VERSION\">$id</pkg-ref>"
        done
    done <<< "$TABLE"
    echo '</installer-gui-script>'
} > "$WORK/distribution.xml"
xmllint --noout "$WORK/distribution.xml"

OUT="$BUILD/$PKG_NAME"
rm -f "$OUT"
productbuild --distribution "$WORK/distribution.xml" --package-path "$WORK/packages" --resources "$WORK/resources" \
             --timestamp --sign "$INSTALLER_IDENTITY" "$OUT" > /dev/null
pkgutil --check-signature "$OUT" | head -4
rm -rf "$WORK/roots"

if [ "$TEST" = 1 ]; then
    echo "For testing, not notarized: $OUT ($(du -h "$OUT" | cut -f1))"
    exit 0
fi

echo "Submitting to Apple's notary service..."
xcrun notarytool submit "$OUT" --keychain-profile "$NOTARY_PROFILE" --wait
xcrun stapler staple "$OUT"
mv "$OUT" "$ROOT/$PKG_NAME"
echo "SUCCESS: $PKG_NAME ($(du -h "$ROOT/$PKG_NAME" | cut -f1)). Run prepare_publish.sh next, and upload both to the same release."
