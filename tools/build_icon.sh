#!/usr/bin/env bash
# Renders the app icon, plugin/resources/icon.svg, into the files the builds use. Run it after changing the SVG and
# commit the results:
#   icon.png      1024 px: JUCE makes the Windows .exe icon and the macOS .icns from it (ICON_BIG in CMakeLists.txt)
#   icon-256.png  for Linux menus that don't take the SVG
#   icon.ico      for the Windows installer (256, 48, 32 and 16 px)
# Needs Google Chrome or Chromium, which renders the SVG, and python3.
set -euo pipefail

root=$(cd "$(dirname "$0")/.." && pwd)
res=$root/plugin/resources
chrome=$(command -v google-chrome || command -v chromium || command -v chromium-browser) || {
	echo "needs google-chrome or chromium" >&2
	exit 1
}

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cp "$res/icon.svg" "$work/"

render() {    # <size> <out.png>
	printf '<html><body style="margin:0"><img src="icon.svg" width="%s" height="%s"></body></html>' "$1" "$1" > "$work/page.html"
	"$chrome" --headless --disable-gpu --hide-scrollbars --default-background-color=00000000 \
		--window-size="$1,$1" --screenshot="$2" "file://$work/page.html" > /dev/null 2>&1
	[ -s "$2" ] || { echo "rendering $1 px failed" >&2; exit 1; }
}

render 1024 "$res/icon.png"
render 256 "$res/icon-256.png"
for s in 48 32 16; do render $s "$work/$s.png"; done

# an .ico may hold PNG images as they are (Windows Vista and later); a size of 256 is written as 0
python3 - "$res/icon.ico" "$res/icon-256.png" "$work/48.png" "$work/32.png" "$work/16.png" <<'EOF'
import struct, sys
out, *pngs = sys.argv[1:]
images = [open(p, 'rb').read() for p in pngs]
header = struct.pack('<HHH', 0, 1, len(images))
offset = len(header) + 16 * len(images)
entries = b''
for data in images:
	w, h = struct.unpack('>II', data[16:24])
	entries += struct.pack('<BBBBHHII', w % 256, h % 256, 0, 0, 1, 32, len(data), offset)
	offset += len(data)
open(out, 'wb').write(header + entries + b''.join(images))
EOF

echo "icons written to $res"
