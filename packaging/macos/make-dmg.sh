#!/bin/bash
# Builds build/ZenEditor-<version>-arm64.dmg from an already built tree.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
build=${1:-$root/build}
version=$(plutil -extract CFBundleShortVersionString raw "$build/ZenEditor.app/Contents/Info.plist")
stage=$(mktemp -d)
trap 'rm -rf "$stage"' EXIT

cp -R "$build/ZenEditor.app" "$stage/"
strip -x "$stage/ZenEditor.app/Contents/MacOS/ZenEditor"
# Ad-hoc signature: required to run on Apple Silicon, not a trusted identity.
codesign --force --sign - "$stage/ZenEditor.app"
codesign --verify --strict "$stage/ZenEditor.app"
ln -s /Applications "$stage/Applications"

out="$build/ZenEditor-$version-arm64.dmg"
rm -f "$out"
hdiutil create -quiet -volname ZenEditor -srcfolder "$stage" -format UDZO "$out"
echo "$out"
