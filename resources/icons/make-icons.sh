#!/bin/bash
# Regenerates zeneditor.icns and zeneditor.ico from zeneditor.svg (run on macOS).
set -euo pipefail
cd "$(dirname "$0")"
tmp=$(mktemp -d); set_dir="$tmp/zeneditor.iconset"; mkdir "$set_dir"
for s in 16 32 128 256 512; do
  swift render.swift "$set_dir/icon_${s}x${s}.png" $s zeneditor.svg
  swift render.swift "$set_dir/icon_${s}x${s}@2x.png" $((s*2)) zeneditor.svg
done
iconutil -c icns "$set_dir" -o zeneditor.icns
for s in 16 24 32 48 64 128 256; do swift render.swift "$tmp/$s.png" $s zeneditor.svg; done
python3 -I make-ico.py zeneditor.ico "$tmp"/{16,24,32,48,64,128,256}.png
rm -rf "$tmp"
