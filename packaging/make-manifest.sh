#!/bin/bash
# Writes the update.txt that installed copies read from the latest release.
# make-manifest.sh <version> <download url of the release> <folder with the installers>
set -euo pipefail
version=$1 base=$2 dir=$3
root=$(cd "$(dirname "$0")/.." && pwd)

entry() { # platform file
    [ -f "$dir/$2" ] || { echo "missing $dir/$2" >&2; exit 1; }
    echo "$1_url=$base/$2"
    echo "$1_sha256=$(shasum -a 256 "$dir/$2" | cut -d' ' -f1)"
}

notes=$(awk -v heading="## $version" '$0 == heading { on = 1; next } /^## / { on = 0 } on' "$root/CHANGELOG.md")
[ -n "$notes" ] || { echo "CHANGELOG.md has no section for $version" >&2; exit 1; }

{
    echo "version=$version"
    entry windows "ZenEditor-$version-windows-x64-setup.exe"
    entry macos "ZenEditor-$version-arm64.dmg"
    echo
    echo "$notes"
} > "$dir/update.txt"
