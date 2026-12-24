#!/bin/sh
# Draws the guide's pictures of Curve's windows into docs/guide/images, or a folder given, from the
# code as last built by scripts/build.sh. Nothing is shown on screen, and the Curve you use, its
# presets and its settings are left alone.
#
#   sh scripts/guide-pictures/run.sh [folder]
set -eu

root="$(cd "$(dirname "$0")/../.." && pwd)"
app="$root/build-dev"
build="$app/guide-pictures"
out="${1:-$root/docs/guide/images}"
flags="$app/CMakeFiles/Curve.dir/flags.make"
link="$app/CMakeFiles/Curve.dir/link.txt"
[ -f "$link" ] || { echo "Build Curve first, with scripts/build.sh"; exit 1; }
mkdir -p "$build" "$out"
out="$(cd "$out" && pwd)"

value() { sed -n "s/^$1 = //p" "$flags"; }

# shellcheck disable=SC2046
c++ -x objective-c++ $(value CXX_DEFINES) $(value CXX_INCLUDES) -I"$root/Source" -std=gnu++17 -O1 -w \
    -arch "$(uname -m)" -mmacosx-version-min=14.2 -c "$root/scripts/guide-pictures/GuidePictures.mm" -o "$build/GuidePictures.o"

# As the app is linked, with this in place of its startup and its panel
cd "$app"
sh -c "$(sed -e "s#[^ ]*/HostStartup.cpp.o#$build/GuidePictures.o#" -e 's#[^ ]*/MenuBarPanel.mm.o##' \
             -e "s#-o [^ ]*#-o $build/GuidePictures#" "$link")"

home="$(cd "$(mktemp -d)" && pwd)"
trap 'rm -rf "$home"' EXIT
mkdir -p "$home/Library/Preferences" "$home/Library/Application Support"
CFFIXED_USER_HOME="$home" HOME="$home" "$build/GuidePictures" "$out" "$home"
